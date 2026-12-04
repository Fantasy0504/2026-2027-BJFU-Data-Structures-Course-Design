"""本地服务器：打开网页、读取关卡代码、编译运行代码。关闭本窗口即停止。

网页只能运行关卡文件夹里已有的代码文件，不能提交任意代码；服务只监听本机。
"""
import collections
import functools
import hashlib
import html
import http.server
import json
import os
import pathlib
import re
import shutil
import subprocess
import sys
import tempfile
import threading
import time
import urllib.parse
import urllib.error
import urllib.request
import webbrowser

here = pathlib.Path(__file__).resolve().parent
config = json.loads((here / "config.json").read_text(encoding="utf-8-sig")) if (here / "config.json").exists() else {}
ENV_KEYS = {"LLM_PROVIDER": "llm_provider", "GEMINI_API_KEY": "gemini_api_key", "GEMINI_MODEL": "gemini_model",
            "DEEPSEEK_API_KEY": "deepseek_api_key", "DEEPSEEK_MODEL": "deepseek_model", "DEEPSEEK_BASE_URL": "deepseek_base_url"}


def load_env(path):
    """读 .env（KEY=VALUE，# 开头是注释）；只认 ENV_KEYS 里的项，空值不覆盖"""
    if not path.exists():
        return
    for line in path.read_text(encoding="utf-8-sig").splitlines():
        line = line.strip()
        if not line or line.startswith("#") or "=" not in line:
            continue
        k, v = line.split("=", 1)
        k, v = k.strip().upper(), v.strip().strip('"').strip("'")
        if k in ENV_KEYS and v:
            config[ENV_KEYS[k]] = v


load_env(here / ".env")
def default_tasks_dir():
    """没填 tasks_dir 时，在上一级找放课设程序的文件夹（Code，或名字以 tasks 开头的）"""
    for folder in [here.parent / "Code", *sorted(here.parent.glob("tasks*"))]:
        if folder.is_dir() and any(folder.glob("task01*.cpp")):
            return folder
    return here / "code"


tasks_dir = (here / config["tasks_dir"]).resolve() if config.get("tasks_dir") else default_tasks_dir()      # 相对路径从本文件所在目录算起
FRONTEND = here.parent / "Frontend" if (here.parent / "Frontend" / "index.html").is_file() else here      # 网页文件
workspace = pathlib.Path(tempfile.gettempdir()) / "stock_web"      # 编译和运行都在这里，不改动课设文件夹
SOURCE = re.compile(r"[^/\\:]+\.(c|h|cpp|cc|cxx|hpp|py|java|js|ts)", re.IGNORECASE)
DATA_FILES = ["stocks.txt", "entity.txt", "relation.txt"]
RUN_LOCKS = {}                       # 关卡编号 → 锁
RUN_LOCKS_GUARD = threading.Lock()


def run_lock(level):
    with RUN_LOCKS_GUARD:
        return RUN_LOCKS.setdefault(level, threading.Lock())


def code_dir():
    return tasks_dir if tasks_dir.is_dir() else here / "code"


WEB_TASKS = here / "web_tasks"      # 网页工程自己维护的程序（如第 15 关的 CPU 模拟版），不放进课设的 tasks/


def code_file(name):
    """先找课设 tasks/，再找网页工程的 web_tasks/"""
    for folder in (code_dir(), WEB_TASKS):
        if folder.is_dir() and (folder / name).is_file():
            return folder / name
    return None


def find_compiler():
    for name in config.get("compiler", []) + ["g++"]:
        found = shutil.which(name)
        if found:
            return found
    return None


def copy_if_changed(source, target):
    a = source.stat()
    if target.exists():
        b = target.stat()
        if a.st_size == b.st_size and int(a.st_mtime) == int(b.st_mtime):
            return
    shutil.copy2(source, target)


def prepare_data(folder):
    folder.mkdir(parents=True, exist_ok=True)
    for name in DATA_FILES:
        if (tasks_dir / name).is_file():
            copy_if_changed(tasks_dir / name, folder / name)
    if (tasks_dir / "detail").is_dir():
        (folder / "detail").mkdir(exist_ok=True)
        for file in (tasks_dir / "detail").iterdir():
            if file.is_file():
                copy_if_changed(file, folder / "detail" / file.name)


def read_text(path, limit=2_000_000):
    data = path.read_bytes()[:limit]
    try:
        return data.decode("utf-8")
    except UnicodeDecodeError:
        return data.decode("gbk", errors="replace")


RESULT_CACHE = collections.OrderedDict()   # (关卡, 程序, 输入, 数据) → 上次的运行结果
RESULT_GUARD = threading.Lock()
CACHE_FILE = workspace / "result_cache.json"     # 存盘，服务重开后还能用
WARM_FILE = workspace / "warm_jobs.json"         # 功能展示的默认查询，服务启动时先跑一遍
_save_timer = None


def _cache_key_text(key):
    return json.dumps([key[0], key[1], key[2], [list(x) for x in key[3]]], ensure_ascii=False)


def load_cache():
    try:
        rows = json.loads(CACHE_FILE.read_text(encoding="utf-8"))
    except (OSError, ValueError):
        return
    with RESULT_GUARD:
        for text, value in rows:
            k = json.loads(text)
            RESULT_CACHE[(k[0], k[1], k[2], tuple(tuple(x) for x in k[3]))] = value


def save_cache_soon():
    """有新结果时，2 秒后把缓存写到磁盘（太大的结果不存，最多存 200 条）"""
    global _save_timer
    def save():
        with RESULT_GUARD:
            rows = [(_cache_key_text(k), v) for k, v in RESULT_CACHE.items() if len(v.get("result") or "") < 3_000_000][-200:]
        try:
            workspace.mkdir(parents=True, exist_ok=True)
            tmp = CACHE_FILE.with_suffix(".tmp")
            tmp.write_text(json.dumps(rows, ensure_ascii=False), encoding="utf-8")
            tmp.replace(CACHE_FILE)
        except OSError:
            pass
    if _save_timer:
        _save_timer.cancel()
    _save_timer = threading.Timer(2, save)
    _save_timer.daemon = True
    _save_timer.start()


def source_for(level):
    for folder in (code_dir(), WEB_TASKS):
        if folder.is_dir():
            for f in sorted(folder.glob(f"task{level:02d}*.cpp")):
                return f
    return None


def run_jobs(jobs):
    """在后台按顺序跑一组查询，已经缓存的会立刻跳过；同一关正在运行时等它跑完"""
    for level, text in jobs:
        source = source_for(level)
        if source is None:
            continue
        with run_lock(level):
            try:
                run_level(level, source.name, text)
            except OSError:
                pass


def data_signature(level):
    """课程数据的大小和修改时间；数据一改，缓存的结果就不再用"""
    sig = []
    for name in DATA_FILES:
        f = tasks_dir / name
        if f.is_file():
            st = f.stat()
            sig.append((name, st.st_size, int(st.st_mtime)))
    detail = tasks_dir / "detail"
    if detail.is_dir():
        stats = [f.stat() for f in detail.iterdir() if f.is_file()]
        sig.append(("detail", len(stats), sum(x.st_size for x in stats), max((int(x.st_mtime) for x in stats), default=0)))
    if level in (15, 16):
        for f in (tasks_dir / "trades.txt", tasks_dir.parent / "data" / "raw" / "华为平台并行计算股票数据" / "trades.txt"):
            if f.is_file():
                st = f.stat()
                sig.append(("trades", st.st_size, int(st.st_mtime)))
                break
    return tuple(sig)


def build_program(level, source, compiler, env):
    """代码没变就直接用上次编译好的程序；返回 (程序路径, 编译信息)，编译失败时程序路径为 None"""
    build = workspace / "build"
    build.mkdir(parents=True, exist_ok=True)
    code = source.read_bytes()
    key = hashlib.sha1(code + compiler.encode()).hexdigest()[:16]
    program = build / f"L{level:02d}_{key}.exe"
    result = {"compiled": False, "compile_ms": 0, "compile_log": ""}
    result["_key"] = key

    if not program.exists():                                  # 代码没变就直接用上次编译好的程序
        (build / f"L{level:02d}.cpp").write_bytes(code)       # 换成英文文件名，避免编译器读不了中文路径
        started = time.perf_counter()
        try:
            done = subprocess.run([compiler, "-std=c++17", "-O1", "-finput-charset=UTF-8", "-fexec-charset=UTF-8",
                                   "-static", f"L{level:02d}.cpp", "-o", program.name],
                                  cwd=build, env=env, capture_output=True, timeout=90)
        except subprocess.TimeoutExpired:
            return None, {**result, "error": "编译超过 90 秒，已停止"}
        result["compile_ms"] = round((time.perf_counter() - started) * 1000)
        result["compile_log"] = done.stderr.decode("utf-8", errors="replace")[:20000]
        if done.returncode != 0:
            program.unlink(missing_ok=True)
            return None, {**result, "error": "编译失败"}
        result["compiled"] = True
    return program, result


def run_level(level, name, stdin_text):
    source = code_file(name) if SOURCE.fullmatch(name) else None
    if source is None:
        return {"error": "找不到代码文件"}
    if source.suffix.lower() not in (".cpp", ".cc", ".cxx"):
        return {"error": "目前只支持运行 C++ 文件"}
    compiler = find_compiler()
    if not compiler:
        return {"error": "没有找到 g++ 编译器，请在 config.json 里填写路径"}

    env = {**os.environ, "PATH": str(pathlib.Path(compiler).parent) + os.pathsep + os.environ.get("PATH", "")}
    program, result = build_program(level, source, compiler, env)
    key = result.pop("_key")
    if program is None:
        return result
    # 同一份程序、同样的输入、同样的数据，结果一定一样：直接给上次的结果，展示时不用再等
    cache_key = (level, key, stdin_text, data_signature(level))
    with RESULT_GUARD:
        hit = RESULT_CACHE.get(cache_key)
        if hit:
            RESULT_CACHE.move_to_end(cache_key)
            return {**hit, "compiled": False, "compile_ms": 0, "compile_log": "", "cached": True}

    work = workspace / f"L{level:02d}"
    prepare_data(work)
    if level in (15, 16):                                     # 第 15、16 关的成交记录很大（约 190 MB），只给这两关准备
        trades = tasks_dir / "trades.txt"
        if not trades.is_file():
            trades = tasks_dir.parent / "data" / "raw" / "华为平台并行计算股票数据" / "trades.txt"
        if trades.is_file():
            copy_if_changed(trades, work / "trades.txt")
    for old in ("result.txt", "new_stocks.txt"):
        (work / old).unlink(missing_ok=True)
    (work / "input.txt").write_text(stdin_text, encoding="utf-8")
    started = time.perf_counter()
    try:
        done = subprocess.run([str(program)], cwd=work, env=env, input=stdin_text.encode("utf-8"),
                              capture_output=True, timeout=30)
    except subprocess.TimeoutExpired:
        return {**result, "error": "运行超过 30 秒，已停止（可能有死循环）"}
    result["run_ms"] = round((time.perf_counter() - started) * 1000)
    result["exit"] = done.returncode
    result["stdout"] = done.stdout[:100_000].decode("utf-8", errors="replace")
    result["stderr"] = done.stderr[:20_000].decode("utf-8", errors="replace")
    output = work / "result.txt"
    result["result"] = read_text(output, 16_000_000) if output.is_file() else None      # 前缀查找可能输出很多支股票
    with RESULT_GUARD:
        RESULT_CACHE[cache_key] = {k: v for k, v in result.items() if k not in ("compiled", "compile_ms", "compile_log")}
        while len(RESULT_CACHE) > 400:
            RESULT_CACHE.popitem(last=False)
    save_cache_soon()
    return result


def warm_up():
    """启动时在后台把所有关卡先编译好，第一次点运行就不用等编译"""
    compiler = find_compiler()
    if not compiler:
        return
    env = {**os.environ, "PATH": str(pathlib.Path(compiler).parent) + os.pathsep + os.environ.get("PATH", "")}
    done = 0
    for folder in (code_dir(), WEB_TASKS):
        if not folder.is_dir():
            continue
        for source in sorted(folder.glob("task*.cpp")):
            m = re.match(r"task(\d+)", source.name)
            if not m:
                continue
            level = int(m.group(1))
            with run_lock(level):
                try:
                    program, info = build_program(level, source, compiler, env)
                    done += program is not None
                except OSError:
                    pass
    print(f"预编译完成：{done} 个关卡")
    try:                                               # 再把上次记下的功能展示默认查询跑一遍，打开功能展示时直接有结果
        jobs = json.loads(WARM_FILE.read_text(encoding="utf-8"))
    except (OSError, ValueError):
        jobs = []
    run_jobs([(int(l), str(t)) for l, t in jobs])
    print(f"预热完成：{len(jobs)} 个查询")


def stock_list():
    path = tasks_dir / "stocks.txt"
    if not path.is_file():
        return []
    stocks = []
    for block in re.split(r"^#\s*$", read_text(path, 20_000_000), flags=re.MULTILINE):
        fields = dict(line.split(":", 1) for line in block.splitlines() if ":" in line)
        if fields.get("CODE"):
            stocks.append([fields[key].strip() if key in fields else "" for key in ("CODE", "股票简称", "英文名", "机构名称", "城市", "行业编码")])
    return stocks


def detail_rows(code):
    """一支股票的每日交易记录 [(日期, 成交量)]，和 C++ 里 >> 读 10 个字段的写法一致，读不出的行跳过"""
    path = tasks_dir / "detail" / f"{code}.txt"
    rows = []
    if path.is_file():
        for line in read_text(path).splitlines():
            parts = line.replace(";", " ").split()
            if len(parts) >= 10:
                try:
                    [float(x) for x in parts[1:7]]
                    float(parts[9])
                except ValueError:
                    continue
                rows.append((parts[0], float(parts[5])))
    return rows


def day_volumes(date):
    """第 11～13 关：指定日期每支股票的成交量，按 stocks.txt 的顺序，[股票序号, 成交量]"""
    out = []
    for i, s in enumerate(stock_list()):
        for d, v in detail_rows(s[0]):
            if d == date:
                out.append([i, v])
                break
    return out


def industry_days(ind):
    """第 14 关：指定行业按日期累加的成交量，日期按第一次出现的顺序，和 C++ 的顺序表一致"""
    total, order, count = {}, [], 0
    for s in stock_list():
        if s[5] != ind:
            continue
        count += 1
        for d, v in detail_rows(s[0]):
            if d not in total:
                total[d] = 0.0
                order.append(d)
            total[d] += v
    return {"stocks": count, "days": [[d, total[d]] for d in order]}


def graph_data():
    """第 19、20 关的实体和三元组，按 C++ 里 >> 的读法逐行取前几个词"""
    def rows(name, size):
        path = tasks_dir / name
        if not path.is_file():
            return []
        return [parts[:size] for parts in (line.split() for line in read_text(path, 20_000_000).splitlines()) if len(parts) >= size]
    return {"entities": rows("entity.txt", 2), "relations": rows("relation.txt", 3)}


GRAPH_TYPES = ["股票简称", "机构", "上市交易所", "行业编码", "行业大类", "行业二级类", "省份", "城市", "地址", "主营业务"]
GRAPH_RELS = ["所属机构", "上市于", "具有行业编码", "属于行业大类", "属于行业二级类", "位于省份", "位于城市", "具有注册地址", "主营业务为"]
REL_LABEL = dict(zip(GRAPH_RELS, ["机构名称", "上市交易所", "行业编码", "行业大类", "行业二级类", "省份", "城市", "注册地址", "主营业务"]))
REL_WORDS = [("主营", "主营业务为"), ("业务", "主营业务为"), ("做什么", "主营业务为"), ("地址", "具有注册地址"), ("注册", "具有注册地址"), ("在哪里", "具有注册地址"), ("总部", "具有注册地址"),
             ("城市", "位于城市"), ("哪个市", "位于城市"), ("省份", "位于省份"), ("哪个省", "位于省份"), ("二级", "属于行业二级类"), ("大类", "属于行业大类"),
             ("编码", "具有行业编码"), ("交易所", "上市于"), ("上市", "上市于"), ("机构", "所属机构"), ("公司", "所属机构"), ("全称", "所属机构")]
_graph_cache = {"key": None}


def graph_index():
    """实体表和双向邻接表，文件没变就复用"""
    files = [tasks_dir / "entity.txt", tasks_dir / "relation.txt"]
    key = tuple(f.stat().st_mtime if f.is_file() else 0 for f in files)
    if _graph_cache["key"] != key:
        data = graph_data()
        kind, order, links = {}, {}, {}
        for i, (name, typ) in enumerate(data["entities"]):
            kind.setdefault(name, typ)
            order.setdefault(name, i)
        for h, r, t in data["relations"]:
            if h in kind and t in kind and r in GRAPH_RELS:
                links.setdefault(h, []).append((r, t, 1))
                links.setdefault(t, []).append((r, h, -1))
        _graph_cache.update(key=key, kind=kind, order=order, links=links)
    return _graph_cache["kind"], _graph_cache["order"], _graph_cache["links"]


def qa_retrieve(question):
    """在问题里找知识图谱中的实体（长的优先，不重叠），再取出和它直接相连的三元组"""
    kind, order, links = graph_index()
    names = sorted((n for n in kind if len(n) >= 2 and n in question), key=len, reverse=True)
    used, picked = [False] * len(question), []
    for n in names:
        at = question.find(n)
        while at >= 0 and any(used[at:at + len(n)]):
            at = question.find(n, at + 1)
        if at >= 0:
            used[at:at + len(n)] = [True] * len(n)
            picked.append((at, n))
    wanted = {r for word, r in REL_WORDS if word in question}
    facts = []
    for _, n in sorted(picked):
        typ, around = kind[n], links.get(n, [])
        if typ == "股票简称":
            triples = [[n, r, t] for r, t, d in around if d == 1]
            narrow = [x for x in triples if x[1] in wanted]
            triples = narrow or triples
        else:
            triples = sorted(([h, r, n] for r, h, d in around if d == -1), key=lambda x: order.get(x[0], 0))
        facts.append({"entity": n, "type": typ, "triples": triples})
    return facts


def qa_steps(facts, online):
    steps = [("识别实体", "在问题里找到 " + "、".join(f"「{f['entity']}」（{f['type']}）" for f in facts) if facts else "问题里没有找到知识图谱中的实体")]
    for f in facts:
        k = len(f["triples"])
        steps.append(("检索知识图谱", f"定位顶点「{f['entity']}」，沿邻接表取出 {k} 条关系" if f["type"] == "股票简称"
                      else f"定位顶点「{f['entity']}」，沿它的边找到 {k} 支直接相连的股票"))
    total = sum(len(f["triples"]) for f in facts)
    if not total:
        steps.append(("组织回答", "没有检索到依据，按要求回答“知识图谱中无相关内容”"))
    elif online:
        steps.append(("组织回答", f"把检索到的 {total} 个三元组作为上下文交给 {gemini_model()}，要求只依据这些内容回答"))
    else:
        steps.append(("组织回答", f"还没有配置 API key，直接根据检索到的 {total} 个三元组整理回答"))
    return steps


def qa_local(facts):
    parts = []
    for f in facts:
        n, tri = f["entity"], f["triples"]
        if not tri:
            continue
        if f["type"] == "股票简称":
            if len(tri) == 1:
                parts.append(f"根据知识图谱，**{n}** 的{REL_LABEL[tri[0][1]]}是 **{tri[0][2]}**。")
            else:
                parts.append(f"根据知识图谱，**{n}** 的相关信息如下：\n" + "\n".join(f"- **{REL_LABEL[r]}**：{t}" for _, r, t in tri))
        else:
            parts.append(f"根据知识图谱，{REL_LABEL[tri[0][1]]}为 **{n}** 的股票共有 {len(tri)} 支：\n" + "\n".join(f"- {h}" for h, _, _ in tri))
    return "\n\n".join(parts) or "知识图谱中无相关内容"


# 问答用哪家的大模型：config.json 或 .env 里的 llm_provider 填 gemini 或 deepseek
PROVIDERS = {
    "gemini": {"name": "Gemini", "key": "gemini_api_key", "model": "gemini_model", "fallbacks": "gemini_fallbacks", "default": "gemini-3-flash-preview"},
    "deepseek": {"name": "DeepSeek", "key": "deepseek_api_key", "model": "deepseek_model", "fallbacks": "deepseek_fallbacks", "default": "deepseek-chat"},
}
CN_ONLY = "无论用户用什么语言提问，都只用简体中文回答（专有名词、代码、股票英文名可以保留原文）。思考摘要也用简体中文。\n\n"


def llm_provider():
    name = str(config.get("llm_provider") or "gemini").strip().lower()
    return name if name in PROVIDERS else "gemini"


def llm_name():
    return PROVIDERS[llm_provider()]["name"]


def llm_key():
    return str(config.get(PROVIDERS[llm_provider()]["key"]) or "").strip()


def gemini_model():
    info = PROVIDERS[llm_provider()]
    return config.get(info["model"]) or info["default"]


def deepseek_url():
    return (config.get("deepseek_base_url") or "https://api.deepseek.com").rstrip("/") + "/chat/completions"


def deepseek_messages(question, history, system, limit):
    msgs = [{"role": "system", "content": system}]
    msgs += [{"role": "assistant" if m.get("role") == "model" else "user", "content": str(m.get("text", ""))[:limit]} for m in history[-8:]]
    msgs.append({"role": "user", "content": question})
    return msgs


def deepseek_stream(question, history, system, emit, model):
    """调用 DeepSeek（和 OpenAI 一样的接口），reasoning_content 当思考摘要，content 当回答"""
    body = {"model": model, "messages": deepseek_messages(question, history, CN_ONLY + system, 4000), "stream": True}
    request = urllib.request.Request(deepseek_url(), data=json.dumps(body).encode("utf-8"), method="POST",
                                     headers={"Content-Type": "application/json", "Authorization": f"Bearer {llm_key()}"})
    with urllib.request.urlopen(request, timeout=30) as reply:
        for raw in reply:
            line = raw.decode("utf-8", errors="replace").strip()
            if not line.startswith("data:"):
                continue
            data = line[5:].strip()
            if data == "[DONE]":
                break
            delta = (json.loads(data).get("choices") or [{}])[0].get("delta") or {}
            if delta.get("reasoning_content"):
                emit("thought", delta["reasoning_content"])
            if delta.get("content"):
                emit("text", delta["content"])


def gemini_stream(question, history, system, emit, model):
    """调用大模型，逐段把思考摘要（thought）和回答（text）交给 emit；system 是这一类问题专用的提示词和依据"""
    if llm_provider() == "deepseek":
        return deepseek_stream(question, history, system, emit, model)
    contents = [{"role": "model" if m.get("role") == "model" else "user", "parts": [{"text": str(m.get("text", ""))[:4000]}]} for m in history[-8:]]
    contents.append({"role": "user", "parts": [{"text": question}]})
    system = CN_ONLY + system
    body = {"systemInstruction": {"parts": [{"text": system}]}, "contents": contents,
            "generationConfig": {"thinkingConfig": {"includeThoughts": True}}}
    url = f"https://generativelanguage.googleapis.com/v1beta/models/{urllib.parse.quote(model)}:streamGenerateContent?alt=sse"
    request = urllib.request.Request(url, data=json.dumps(body).encode("utf-8"), method="POST",
                                     headers={"Content-Type": "application/json", "x-goog-api-key": llm_key()})
    with urllib.request.urlopen(request, timeout=30) as reply:        # 30 秒没有任何回复就算超时
        for raw in reply:
            line = raw.decode("utf-8", errors="replace").strip()
            if not line.startswith("data:"):
                continue
            chunk = json.loads(line[5:])
            for part in (chunk.get("candidates") or [{}])[0].get("content", {}).get("parts", []):
                if part.get("text"):
                    emit("thought" if part.get("thought") else "text", part["text"])


RETRY_CODES = {429, 500, 502, 503, 504}
GIVE_UP_CODES = {400, 401, 402, 403}                            # key 或请求本身有问题，换模型也没用
ERROR_WORDS = {429: "请求太频繁或额度用完", 500: "服务出错", 502: "网关出错", 503: "模型繁忙", 504: "服务超时", 400: "请求有误", 401: "key 无效", 402: "账户余额不足", 403: "key 没有权限", 404: "没有这个模型"}


GEMINI_BLOCK = {}          # 模型 -> (到什么时候, 原因)；额度用完或地区不支持时暂停调用，免得每次都白等
GEMINI_LAST = {"why": ""}  # 最近一次调用失败的原因，本地回答时说明


def gemini_why(error):
    """读出 HTTPError 的具体原因；额度用完、地区不支持时记下暂停时间。返回 (说明, 是否别再重试)"""
    try:
        detail = error.read().decode("utf8", "replace")
    except Exception:
        detail = ""
    if error.code == 402:
        return "账户余额不足，请到 DeepSeek 开放平台充值后再用", 1800
    if error.code == 401:
        return f"{llm_name()} 的 API key 无效，请检查 config.json 或 .env 里填的 key", 0
    if "location is not supported" in detail:
        return "当前网络（代理节点）所在地区不支持 Gemini，请把代理切换到美国、日本、新加坡等地区的节点", 600
    if error.code == 429 and "quota" in detail.lower():
        per_day = "PerDay" in detail or "per day" in detail.lower() or "per_day" in detail.lower()
        m = re.search(r'"retryDelay":\s*"(\d+)', detail)
        hm = re.search(r"retry in (?:(\d+)h)?(?:(\d+)m)?(\d+(?:\.\d+)?)s", detail)   # 例如 “Please retry in 19h17m5.7s”
        later = int(hm.group(1) or 0) * 3600 + int(hm.group(2) or 0) * 60 + float(hm.group(3)) if hm else 0
        wait = int(later or (int(m.group(1)) if m else (1800 if per_day else 120))) + 5
        when = f"约 {wait // 3600} 小时 {wait % 3600 // 60} 分钟后恢复" if wait >= 3600 else f"约 {max(1, wait // 60)} 分钟后恢复"
        return (f"今天的免费额度已经用完（每个模型每天有请求次数上限），{when}" if per_day
                else f"免费额度暂时用完，{when}"), wait
    return f"{ERROR_WORDS.get(error.code, '请求失败')}（HTTP {error.code}）", 0


def gemini_block(model, why, wait):
    if wait:
        GEMINI_BLOCK[model] = (time.time() + wait, why)
    GEMINI_LAST["why"] = why


def gemini_ready():
    """还能调用的模型；都暂停时返回 []"""
    now = time.time()
    return [m for m in gemini_models() if GEMINI_BLOCK.get(m, (0, ""))[0] <= now]


def gemini_models():
    first = gemini_model()
    rest = config.get(PROVIDERS[llm_provider()]["fallbacks"], [])
    return [first] + [m for m in rest if m and m != first]


def gemini_try(question, history, system, emit, fallback="直接整理查询结果回答"):
    """依次试主模型和备用模型；繁忙或超时时等一会儿重试。成功返回 True"""
    deadline, reason = time.time() + 90, "没有可用的模型"
    models = gemini_ready()
    if not models:
        reason = "；".join(dict.fromkeys(f"{m}：{w}" for m, (_, w) in GEMINI_BLOCK.items())) or GEMINI_LAST["why"] or "暂时不能调用"
        emit("step", f"**暂不调用 {llm_name()}**　{reason}，改为{fallback}")
        return False
    for index, model in enumerate(models):
        if index:
            emit("step", f"**换用备用模型**　{model}（上一个：{reason}）")
        for attempt in range(3):
            sent = []
            def relay(kind, text):
                sent.append(kind)
                emit(kind, text)
            try:
                gemini_stream(question, history, system, relay, model)
                return True
            except urllib.error.HTTPError as error:
                code, retry = error.code, error.code in RETRY_CODES
                reason, wait = gemini_why(error)
                gemini_block(model, reason, wait)
                if wait:                                     # 额度用完、地区不支持：重试没用，直接换下一个模型
                    code, retry = 0, False
            except (TimeoutError, OSError) as error:         # 连不上、读超时
                code, retry = 0, attempt == 0                  # 网络问题只重试一次，再不行就暂停两分钟，免得每个问题都等很久
                reason = "等待回复超时" if isinstance(error, TimeoutError) or "timed out" in str(error) else f"网络连接失败（{str(error)[:80]}）"
                if not retry:
                    gemini_block(model, reason + "，两分钟内先不调用", 120)
            except Exception as error:
                code, retry, reason = 0, False, f"返回内容读不出来（{str(error)[:80]}）"
            if "text" in sent:                              # 回答已经出了一半，不能再重来
                emit("text", f"\n\n（回答中断：{reason}）")
                return True
            if code in GIVE_UP_CODES:
                GEMINI_LAST["why"] = reason
                emit("step", f"**调用 {llm_name()} 失败**　{reason}，改为{fallback}")
                return False
            wait = 2 * (attempt + 1)
            if not retry or attempt == 2 or time.time() + wait > deadline:
                break
            emit("step", f"**{llm_name()} 暂时没有回应**　{model} {reason}，{wait} 秒后重试（第 {attempt + 1} 次）")
            time.sleep(wait)
        if time.time() > deadline:
            break
    GEMINI_LAST["why"] = reason
    emit("step", f"**调用 {llm_name()} 失败**　{reason}，改为{fallback}")
    return False


# ==================== 问答扩展：普通对话、知识图谱查询、课设数据查询，以及多轮追问 ====================
# 大模型只负责理解问题（给出查询参数）和组织回答；参数由后端校验，具体数值、排名一律来自课程程序的实际输出。
CN_NUM = {"一": 1, "两": 2, "二": 2, "三": 3, "四": 4, "五": 5, "六": 6, "七": 7, "八": 8, "九": 9, "十": 10}
METRIC_WORDS = [("收盘价", "收盘价"), ("收盘", "收盘价"), ("开盘价", "开盘价"), ("开盘", "开盘价"), ("最高价", "最高价"), ("最低价", "最低价"),
                ("成交额", "成交额"), ("成交量", "成交量"), ("换手率", "换手率"), ("涨跌幅", "涨跌幅"), ("涨幅", "涨跌幅"), ("跌幅", "涨跌幅"), ("涨跌额", "涨跌额")]
DAILY_FIELDS = ["开盘价", "收盘价", "最高价", "最低价", "成交量", "成交额", "换手率", "涨跌幅", "涨跌额"]
PROFILE_FIELDS = [("全称", "公司全称"), ("公司名", "公司全称"), ("上市日期", "上市日期"), ("什么时候上市", "上市日期"), ("法人", "法人"), ("网址", "网址"), ("官网", "网址"),
                  ("邮箱", "邮箱"), ("电话", "电话"), ("经营范围", "经营范围"), ("英文名", "英文名"), ("股票代码", "股票代码"), ("代码", "股票代码"), ("档案", "")]
UNIT = {"开盘价": "元", "收盘价": "元", "最高价": "元", "最低价": "元", "成交量": "股", "成交额": "元", "换手率": "%", "涨跌幅": "%", "涨跌额": "元"}
DATA_INTENTS = ("profile", "daily", "rank")
_dates_cache = {"key": None, "dates": []}


def trading_dates():
    """课设行情数据实际覆盖的全部交易日（升序），数据没变就复用"""
    key = data_signature(0)
    if _dates_cache["key"] != key:
        seen = set()
        for s in stock_list():
            seen.update(d for d, _ in detail_rows(s[0]))
        _dates_cache.update(key=key, dates=sorted(d for d in seen if re.fullmatch(r"\d{8}", d)))
    return _dates_cache["dates"]


def show_date(d):
    return f"{d[:4]} 年 {int(d[4:6])} 月 {int(d[6:])} 日" if d and len(d) == 8 else str(d)


def fmt_amount(v, unit):
    if unit in ("股", "元") and v >= 1e4:
        big = f"{v / 1e8:.2f} 亿" if v >= 1e8 else f"{v / 1e4:.2f} 万"
        return f"{v:,.0f} {unit}（约 {big}{unit}）"
    return f"{v:g} {unit}" if unit != "%" else f"{v:g}%"


def find_date(q):
    if re.search(r"最近一个交易日|最新(的|一个)?交易日|最后一个交易日|最近的交易日|最近交易日|最新一天|最后一天", q):
        return "latest"
    m = re.search(r"(20\d\d)\s*[年\-./]\s*(\d{1,2})\s*[月\-./]\s*(\d{1,2})", q) or re.search(r"(?<!\d)(20\d\d)(\d\d)(\d\d)(?!\d)", q)
    if m:
        return f"{m.group(1)}{int(m.group(2)):02d}{int(m.group(3)):02d}"
    m = re.search(r"(\d{1,2})\s*月\s*(\d{1,2})\s*[日号]", q)
    if m:
        dates = trading_dates()
        year = dates[-1][:4] if dates else "2025"
        return f"{year}{int(m.group(1)):02d}{int(m.group(2)):02d}"
    return None


def find_top(q):
    m = re.search(r"(?:前|top\s*|TOP\s*|Top\s*)(\d+|[一两二三四五六七八九十])", q) or re.search(r"(\d+|[一两二三四五六七八九十])\s*(?:只|支|个|名)", q)
    if m:
        t = m.group(1)
        return int(t) if t.isdigit() else CN_NUM.get(t)
    return None


def find_city(q):
    cities = sorted({s[4] for s in stock_list() if s[4]}, key=len, reverse=True)
    for c in cities:
        if c in q:
            return c
    for c in cities:
        short = c[:-1] if c.endswith("市") else c
        if len(short) >= 2 and short in q:
            return c
    return None


def find_industry(q):
    m = re.search(r"(?<![A-Za-z])([A-Z]\d{2})(?!\d)", q)
    return m.group(1) if m else None


def find_stock(q):
    stocks = stock_list()
    for s in sorted(stocks, key=lambda s: len(s[1]), reverse=True):
        if s[1] and s[1] in q:
            return s
    m = re.search(r"(?:cn_)?(?<!\d)(\d{6})(?!\d)", q)
    if m:
        for s in stocks:
            if s[0].endswith(m.group(1)):
                return s
    low = q.lower()
    for s in stocks:
        if s[2] and len(s[2]) >= 6 and s[2].lower() in low:
            return s
    return None


def find_metrics(q):
    out = []
    for word, name in METRIC_WORDS:
        if word in q and name not in out:
            out.append(name)
    return out


def rule_plan(q, history=(), depth=0):
    """不用大模型也能用的规则解析：判断问题类型并取出条件；追问时从上文补齐没说的条件"""
    stock, date, city, ind, top, metrics = find_stock(q), find_date(q), find_city(q), find_industry(q), find_top(q), find_metrics(q)
    rankish = bool(re.search(r"最高|最多|最大|最低|最少|最小|排名|排行|前\s*\d|前[一二三四五六七八九十]|top|哪只|哪几只|哪些", q, re.I))
    order = "asc" if re.search(r"最低|最少|最小", q) else "desc"
    plan = {"intent": "chat", "stock": stock[1] if stock else None, "date": date, "city": city, "industry": ind, "top": top, "order": order, "metrics": metrics}
    pronoun = bool(re.search(r"这只|这支|该股|它的|它在|这家|这个公司|这只股票", q))
    profile_hit = [f for w, f in PROFILE_FIELDS if w in q]
    if metrics and rankish and not stock:
        plan["intent"] = "rank"
    elif metrics and (stock or pronoun):
        plan["intent"] = "daily"
    elif profile_hit and (stock or pronoun):
        plan["intent"] = "profile"
        plan["fields"] = [f for f in profile_hit if f]
    elif (stock or city or ind) and qa_retrieve(q) and re.search(r"哪些|哪几|有什么|是什么|属于|在哪|位于|上市|主营|多少支|几支|业务|地址|行业", q):
        plan["intent"] = "graph"
    elif re.search(r"成交量", q) and rankish:
        plan["intent"] = "rank"
    # 追问：这次没说清楚类型（比如“那上海呢”），或者说了“这只股票”，就沿用上文最近一次查询的类型和条件
    followup = plan["intent"] == "chat" and (re.match(r"^(那|那么|换成|改成|再看|再查|如果是|看看)", q) or len(q) <= 10) and (stock or date or city or ind or top or metrics)
    if depth == 0 and (followup or pronoun):
        prev = previous_plan(history)
        if prev:
            if followup:
                plan["intent"] = prev["intent"]
                if prev["intent"] == "graph":
                    plan["graph_from"] = prev
            if plan["intent"] == prev["intent"] or followup or pronoun:
                for k in ("stock", "date", "city", "industry", "top", "order", "metrics", "fields"):
                    if not plan.get(k) and prev.get(k):
                        if k in ("city", "industry") and (plan.get("city") or plan.get("industry")):
                            continue                         # 换了范围就不再带上一次的另一种范围
                        if k == "stock" and plan["intent"] == "rank":
                            continue
                        plan[k] = prev[k]
    return plan


def previous_plan(history):
    """上文里最近一次查数据或查图谱的问题，以及它的条件"""
    users = [str(m.get("text", "")) for m in history if m.get("role") != "model"]
    for i in range(len(users) - 1, -1, -1):
        p = rule_plan(users[i], history[:0], depth=1)
        if p["intent"] in DATA_INTENTS or p["intent"] == "graph":
            p["question"] = users[i]
            older = previous_plan([{"role": "user", "text": u} for u in users[:i]])   # 那一次如果也是追问，继续往前补条件
            if older:
                if not p.get("stock") and older.get("stock") and p["intent"] != "rank":
                    p["stock"] = older["stock"]
                if older["intent"] == p["intent"]:
                    for k in ("date", "city", "industry", "top", "metrics"):
                        if not p.get(k) and older.get(k) and not (k in ("city", "industry") and (p.get("city") or p.get("industry"))):
                            p[k] = older[k]
            return p
    return None


PLAN_PROMPT = """你是股票课设问答系统的查询规划器。根据对话上下文，判断最后一个问题该怎么查，只输出一个 JSON 对象，不要任何别的文字。
字段：
- intent：chat（打招呼、闲聊、感谢、解释概念，不涉及课设里具体某支股票的数值）、graph（知识图谱里的关系：某城市、行业、交易所有哪些股票，某股票的主营业务、所属机构、上市交易所、城市、地址等）、profile（某支股票档案里的字段：公司全称、上市日期、法人、网址、邮箱、电话、经营范围、英文名、股票代码）、daily（某支股票某个交易日的行情：开盘价、收盘价、最高价、最低价、成交量、成交额、换手率、涨跌幅、涨跌额）、rank（按交易日、城市或行业统计成交量的排名）、clarify（缺少必要条件，需要先反问）
- stock：股票简称或 6 位代码；date：交易日 YYYYMMDD，用户说“数据里最近一个交易日”这类说法时写 latest；city：城市（如 北京市）；industry：行业编码（如 C39）；top：取前几名（整数）；order：desc 或 asc；metrics：行情指标列表；fields：档案字段列表；ask：intent 为 clarify 时要问用户的话
规则：成交量排名缺交易日时用 clarify 反问日期；追问时（如“那上海呢”）沿用上文的日期、指标、范围和名次，只替换这次给出的新条件；“这只股票”指上文最近提到的股票。课设行情数据覆盖 {first} 到 {last}，排名只支持成交量。"""


def llm_plan(question, history):
    """请大模型根据上下文给出查询参数（JSON）；失败返回 None，由规则解析兜底"""
    dates = trading_dates()
    system = PLAN_PROMPT.format(first=dates[0] if dates else "?", last=dates[-1] if dates else "?")
    contents = [{"role": "model" if m.get("role") == "model" else "user", "parts": [{"text": str(m.get("text", ""))[:1500]}]} for m in history[-8:]]
    contents.append({"role": "user", "parts": [{"text": question}]})
    body = {"systemInstruction": {"parts": [{"text": system}]}, "contents": contents, "generationConfig": {"responseMimeType": "application/json", "temperature": 0}}
    deepseek = llm_provider() == "deepseek"
    for model in gemini_ready()[:2]:
        if deepseek:
            url, headers = deepseek_url(), {"Content-Type": "application/json", "Authorization": f"Bearer {llm_key()}"}
            payload = {"model": model, "messages": deepseek_messages(question, history, system, 1500), "temperature": 0, "stream": False}
            if "reasoner" not in model:                       # 推理模型不支持 JSON 模式
                payload["response_format"] = {"type": "json_object"}
        else:
            url = f"https://generativelanguage.googleapis.com/v1beta/models/{urllib.parse.quote(model)}:generateContent"
            headers, payload = {"Content-Type": "application/json", "x-goog-api-key": llm_key()}, body
        request = urllib.request.Request(url, data=json.dumps(payload).encode("utf-8"), method="POST", headers=headers)
        try:
            with urllib.request.urlopen(request, timeout=20) as reply:
                data = json.loads(reply.read())
            if deepseek:
                text = data["choices"][0]["message"]["content"] or ""
            else:
                text = "".join(p.get("text", "") for p in data["candidates"][0]["content"]["parts"] if not p.get("thought"))
            plan = json.loads(text[text.find("{"):text.rfind("}") + 1])
            if isinstance(plan, dict) and plan.get("intent") in ("chat", "graph", "profile", "daily", "rank", "clarify"):
                return plan
        except urllib.error.HTTPError as error:
            gemini_block(model, *gemini_why(error))
        except Exception:
            continue
    return None


def settle_plan(question, history, online):
    """合并大模型和规则的结果，并由后端校验每个条件；返回 (plan, 来源说明)"""
    rule = rule_plan(question, history)
    small_talk = rule["intent"] == "chat" and re.search(r"你好|您好|hello|hi\b|嗨|在吗|谢谢|感谢|多谢|thank|再见|拜拜", question, re.I)
    sure = rule["intent"] in ("graph", "profile", "daily") or rule["intent"] == "rank" and rule.get("date") or small_talk
    if sure:
        return rule, "规则解析"
    got = llm_plan(question, history) if online else None
    if not got:
        return rule, "规则解析"
    plan = dict(rule)
    intent = got["intent"]
    if intent == "chat" and rule["intent"] in DATA_INTENTS + ("graph",):
        intent = rule["intent"]                               # 问到课设里具体的数据时，不当闲聊处理
    plan["intent"] = intent
    if got.get("stock"):
        s = find_stock(str(got["stock"]))
        if s:
            plan["stock"] = s[1]
    if got.get("date"):
        d = "latest" if str(got["date"]).lower() == "latest" else find_date(str(got["date"]))
        if d:
            plan["date"] = d
    for key, finder in (("city", find_city), ("industry", find_industry)):
        if got.get(key):
            v = finder(str(got[key]))
            if v:
                plan[key] = v
                other = "industry" if key == "city" else "city"
                if not got.get(other) and not (find_city(question) if other == "city" else find_industry(question)):
                    plan[other] = None
    if isinstance(got.get("top"), int) and 1 <= got["top"] <= 50:
        plan["top"] = got["top"]
    if got.get("order") in ("asc", "desc"):
        plan["order"] = got["order"]
    if isinstance(got.get("metrics"), list):
        ms = [m for m in got["metrics"] if m in DAILY_FIELDS]
        if ms:
            plan["metrics"] = ms
    if isinstance(got.get("fields"), list):
        plan["fields"] = [f for f in got["fields"] if f in [x for _, x in PROFILE_FIELDS if x]]
    if intent == "clarify":
        plan["ask"] = str(got.get("ask") or "")
        ready = {"rank": plan.get("date"), "daily": plan.get("stock") and plan.get("date"), "profile": plan.get("stock")}
        if rule["intent"] in DATA_INTENTS and ready.get(rule["intent"]):
            plan["intent"] = rule["intent"]                   # 条件其实都齐了，就直接查
    return plan, f"{gemini_model()} 理解问题，后端校验参数"


def run_course(level, text):
    source = source_for(level)
    if source is None:
        return {"error": f"找不到第 {level} 关的程序"}
    with run_lock(level):
        return run_level(level, source.name, text)


def parse_blocks(result):
    """第 11～13 关的输出：每支股票一段（字段: 值），段之间用一行减号隔开；每段里有一行“日期: … 成交量: …”"""
    rows = []
    for block in re.split(r"^-{5,}\s*$", result or "", flags=re.M):
        info = {}
        for line in block.splitlines():
            line = line.strip()
            m = re.match(r"^日期:\s*(\d{8})\s+成交量:\s*([\d.]+)", line)
            if m:
                info["日期"], info["成交量"] = m.group(1), float(m.group(2))
            elif ":" in line and not line.startswith("日期"):
                k, _, v = line.partition(":")
                info.setdefault(k.strip(), v.strip())
        if info.get("股票简称") and "成交量" in info:
            rows.append(info)
    return rows


def query_data(plan):
    """按计划调用课程程序，返回 (标题, 依据行, 给模型的依据文字, 步骤说明) 或 (None, None, 反问或说明, 步骤说明)"""
    dates = trading_dates()
    span = f"课设行情数据覆盖 {show_date(dates[0])} 到 {show_date(dates[-1])}" if dates else "没有找到课设行情数据"
    intent, date = plan["intent"], plan.get("date")
    if date == "latest" and dates:
        date = dates[-1]
    if intent == "rank":
        metric = (plan.get("metrics") or ["成交量"])[0]
        if metric != "成交量":
            return None, None, f"课程程序只统计成交量排名，暂不支持按{metric}排名。可以问某一天的成交量排名，比如“{show_date(dates[-1]) if dates else '某日'}全市场成交量最高的是哪只股票”。", "排名只支持成交量"
        if not date:
            return None, None, f"要按哪一个交易日统计成交量？{span}。也可以说“数据里最近一个交易日”。", "缺少交易日，先反问"
        if dates and date not in dates:
            return None, None, f"{show_date(date)} 没有交易记录。{span}，请换一个交易日。", "交易日没有记录"
        top, order, city, ind = plan.get("top") or 1, plan.get("order") or "desc", plan.get("city"), plan.get("industry")
        if city:
            level, text, scope = 12, f"{date} {city}", f"{city}的股票"
        elif ind and order == "desc" and top <= 3:
            level, text, scope = 13, f"{ind} {date}", f"行业 {ind} 的股票"
        else:
            level, text, scope = 11, date, "全市场（课设的 300 支股票）"
        res = run_course(level, text)
        if res.get("error"):
            return None, None, f"调用第 {level} 关程序出错：{res['error']}", f"第 {level} 关程序出错"
        rows = parse_blocks(res.get("result"))
        if ind and level != 13:
            rows = [r for r in rows if r.get("行业编码") == ind]
            scope = f"{city + '、' if city else ''}行业 {ind} 的股票"
        if level != 13:                                      # 第 11、12 关按成交量从小到大输出
            rows = rows[::-1] if order == "desc" else rows
        picked = rows[:top]
        if not picked:
            return None, None, f"{show_date(date)}{scope}没有成交记录。", "没有符合条件的记录"
        head = f"{show_date(date)} {scope}成交量{'最高' if order == 'desc' else '最低'}的{'前 ' + str(top) + ' 支' if top > 1 else '一支'}"
        lines = [f"第 {i + 1} 名：{r['股票简称']}（{r.get('股票代码', '')}，{r.get('城市', '')}），成交量 {fmt_amount(r['成交量'], '股')}" for i, r in enumerate(picked)]
        evidence = f"查询：{head}\n数据来源：课设数据，第 {level} 关课程程序的实际输出（输入 {text}），符合条件的股票共 {len(rows)} 支\n" + "\n".join(lines) + "\n成交量单位：股"
        triples = [[r["股票简称"], "成交量", fmt_amount(r["成交量"], "股")] for r in picked]
        note = f"调用第 {level} 关程序（输入 {text}），从 {len(rows)} 支股票的实际输出里按成交量{'从高到低' if order == 'desc' else '从低到高'}取前 {top}"
        return head, triples, evidence, note
    stock = find_stock(plan.get("stock") or "")
    if not stock:
        name = plan.get("stock")
        return None, None, (f"课设的 300 支股票里没有「{name}」。" if name else "要查哪一支股票？可以说股票简称、6 位代码或英文名。"), "股票不在课设数据里" if name else "缺少股票，先反问"
    pos = stock_list().index(stock) + 1
    res = run_course(1, str(pos))
    if res.get("error"):
        return None, None, f"调用第 1 关程序出错：{res['error']}", "第 1 关程序出错"
    out = res.get("result") or ""
    profile = {}
    for line in out.splitlines():
        if line.startswith("日期:"):
            break
        k, _, v = line.partition(":")
        if v:
            profile[k.strip()] = v.strip()
    name = profile.get("股票简称") or stock[1]
    if intent == "profile":
        fields = plan.get("fields") or ["公司全称", "股票代码", "上市交易所", "城市", "上市日期", "主营业务"]
        got = [(f, profile.get(f)) for f in fields if profile.get(f)]
        if not got:
            return None, None, f"{name} 的档案里没有{'、'.join(fields)}这一项。", "档案里没有这一项"
        evidence = f"查询：{name} 的股票档案\n数据来源：课设数据，第 1 关课程程序读出的 stocks.txt 档案（顺序表第 {pos} 位）\n" + "\n".join(f"{f}：{v}" for f, v in got)
        return f"{name} 的股票档案", [[name, f, v] for f, v in got], evidence, f"调用第 1 关程序读出顺序表第 {pos} 位的档案"
    # daily
    days = {}
    for m in re.finditer(r"^日期:\s*(\d{8})(.*)$", out, re.M):
        vals = dict(re.findall(r"(\S+?):\s*(-?[\d.]+)", m.group(2)))
        days[m.group(1)] = vals
    stock_dates = sorted(days)
    if not date:
        return None, None, f"要查 {name} 哪一个交易日的行情？它在课设数据里有 {show_date(stock_dates[0])} 到 {show_date(stock_dates[-1])} 的记录。" if stock_dates else f"{name} 在课设数据里没有行情记录。", "缺少交易日，先反问"
    if date not in days:
        near = [d for d in stock_dates if d <= date]
        return None, None, f"{name} 在 {show_date(date)} 没有交易记录（可能停牌或不是交易日）。" + (f"它在这之前最近的交易日是 {show_date(near[-1])}。" if near else ""), "这一天没有记录"
    metrics = plan.get("metrics") or ["收盘价", "成交量"]
    got = [(f, float(days[date][f])) for f in metrics if f in days[date]]
    evidence = f"查询：{name}（{stock[0]}）在 {show_date(date)} 的行情\n数据来源：课设数据，第 1 关课程程序读出的 detail/{stock[0]}.txt\n" + "\n".join(f"{f}：{fmt_amount(v, UNIT[f])}" for f, v in got)
    return f"{name} {show_date(date)} 的行情", [[name, f, fmt_amount(v, UNIT[f])] for f, v in got], evidence, f"调用第 1 关程序读出 {name} 的每日行情，取 {date} 这一天"


CHAT_PROMPT = ("你是股票信息管理与智能分析系统（数据结构课设网站）里的助手 Gemini。用简体中文自然、简洁地交流，可以打招呼、闲聊、解释金融或数据结构概念。"
               "回答里只写给用户的最终答案，不要写思考过程或“思考”之类的标题。不要编造课设里某支股票的具体数值、排名或档案；"
               "如果用户想知道这些，告诉他可以直接问，比如“2025 年 10 月 17 日全市场成交量最高的是哪只股票”“北京市有哪些股票”。")
GRAPH_PROMPT = ("你是股票知识图谱问答助手。请用简体中文思考和回答。回答里只写给用户的最终答案，不要写思考过程、思考摘要或“思考”之类的标题。"
                "只能依据下面给出的知识图谱三元组回答，不得编造知识图谱中不存在的股票信息。如果这些三元组不能回答问题，说明查询的范围，并回答：知识图谱中无相关内容\n\n知识图谱三元组：\n")
DATA_PROMPT = ("你是股票课设数据查询助手。请用简体中文回答。回答里只写给用户的最终答案，不要写思考过程或“思考”之类的标题。"
               "具体的股票名称、代码、数值和排名只能来自下面的查询结果，不得改动、四舍五入后当作原值或补充结果里没有的数据；"
               "回答要写明交易日、统计范围和单位，并说明数据来自课设数据。可以用简短的列表。\n\n查询结果：\n")


def chat_local(question, online=False):
    q = question.strip()
    if re.search(r"你好|您好|hello|hi\b|嗨|在吗", q, re.I):
        return "你好！我可以陪你聊天，也可以查课设里的股票数据和知识图谱，比如“北京市有哪些股票”“2025 年 10 月 17 日全市场成交量最高的是哪只股票”。"
    if re.search(r"谢谢|感谢|多谢|thank", q, re.I):
        return "不客气！还想查什么随时问我。"
    if "VWAP" in q.upper():
        return "VWAP（成交量加权平均价）= 一段时间内的成交额之和 ÷ 成交量之和，表示按成交量加权后的平均成交价格。课设第 15、16 关就是用它评价一笔交易：成交价高于 VWAP 判为“投资成功”。"
    why = "现在没有配置大模型的 API key" if not online else f"这次没能调用 {llm_name()}（{GEMINI_LAST['why'] or '暂时连不上'}）"
    return why + "，闲聊和概念解释我只能简单回答。课设里的股票数据和知识图谱可以直接问我，比如“乐鑫科技的公司全称是什么”“北京市有哪些股票”。"


def qa_answer(question, history, emit):
    online = bool(llm_key())
    plan, how = settle_plan(question, history, online)
    names = {"chat": "普通对话", "graph": "知识图谱查询", "profile": "课设数据：股票档案", "daily": "课设数据：每日行情", "rank": "课设数据：成交量统计", "clarify": "需要先确认条件"}
    emit("step", f"**判断问题类型**　{names.get(plan['intent'], plan['intent'])}（{how}）")
    time.sleep(.25)
    intent = plan["intent"]

    def speak(text):
        for i in range(0, len(text), 6):                       # 和模型一样一段段吐出来
            emit("text", text[i:i + 6])
            time.sleep(.02)

    if intent == "clarify" and not (plan.get("ask") and plan.get("ask").strip()):
        intent = "rank" if plan.get("metrics") or "成交" in question else "chat"
    if intent == "clarify":
        emit("facts", "[]")
        return speak(plan["ask"])
    if intent == "chat":
        emit("facts", "[]")
        emit("step", "**组织回答**　" + (f"按对话上下文交给 {gemini_model()} 回答" if online else "还没有配置 API key，按常用回答整理"))
        if online and gemini_try(question, history, CHAT_PROMPT.replace("助手 Gemini", f"助手 {llm_name()}"), emit, "简单回答"):
            return
        return speak(chat_local(question, online))
    if intent == "graph":
        ask = question
        prev = plan.get("graph_from")
        if prev and plan.get("city") and prev.get("city"):     # “那上海呢”：把上一个图谱问题里的城市换掉
            ask = prev["question"].replace(prev["city"], plan["city"]).replace(prev["city"].rstrip("市"), plan["city"].rstrip("市"))
        facts = qa_retrieve(ask)
        emit("facts", json.dumps(facts, ensure_ascii=False))
        for title, text in qa_steps(facts, online):
            emit("step", f"**{title}**　{text}")
            time.sleep(.3)
        context = "\n".join(f"{h} {r} {t}" for f in facts for h, r, t in f["triples"]) or "（没有检索到相关三元组）"
        if online and gemini_try(ask, history, GRAPH_PROMPT + context, emit, "直接根据知识图谱回答"):
            return
        return speak(qa_local(facts))
    # 课设数据查询
    title, triples, evidence, note = query_data(plan)
    emit("step", f"**查询课设数据**　{note}")
    if title is None:                                          # 条件不足、日期无记录、暂不支持：按实际情况说明
        emit("facts", "[]")
        return speak(evidence)
    emit("facts", json.dumps([{"entity": title, "type": "课设数据", "triples": triples}], ensure_ascii=False))
    emit("step", "**组织回答**　" + (f"把查询结果交给 {gemini_model()}，要求数值、排名都以查询结果为准" if online else "还没有配置 API key，直接根据查询结果整理回答"))
    if online and gemini_try(question, history, DATA_PROMPT + evidence, emit):
        return
    body = evidence.split("\n", 2)
    speak(f"{body[0].replace('查询：', '')}（{body[1].replace('数据来源：', '')}）：\n\n" + "\n".join(f"- {l}" for l in body[2].splitlines()))


class Handler(http.server.SimpleHTTPRequestHandler):
    extensions_map = {**http.server.SimpleHTTPRequestHandler.extensions_map,
                      ".mjs": "text/javascript", ".js": "text/javascript", ".wasm": "application/wasm"}

    def end_headers(self):            # 不让浏览器沿用旧页面，改完刷新就是最新的
        self.send_header("Cache-Control", "no-cache")
        super().end_headers()

    def local_only(self):
        """只接受本机网页的请求"""
        port = self.server.server_address[1]
        hosts = {f"localhost:{port}", f"127.0.0.1:{port}"}
        origin = self.headers.get("Origin")
        return self.headers.get("Host") in hosts and (origin is None or urllib.parse.urlparse(origin).netloc in hosts)

    def send_body(self, body, content_type, status=200):
        self.send_response(status)
        self.send_header("Content-Type", content_type)
        self.send_header("Content-Length", str(len(body)))
        self.end_headers()
        self.wfile.write(body)

    def send_json(self, value, status=200):
        self.send_body(json.dumps(value, ensure_ascii=False).encode("utf-8"), "application/json; charset=utf-8", status)

    def do_GET(self):
        if not self.local_only():
            return self.send_error(403)
        path = urllib.parse.unquote(urllib.parse.urlsplit(self.path).path)
        if path == "/api/stocks":
            return self.send_json(stock_list())
        if path == "/api/graph":
            return self.send_json(graph_data())
        query = urllib.parse.parse_qs(urllib.parse.urlsplit(self.path).query)
        if path == "/api/day":
            return self.send_json(day_volumes(query.get("date", [""])[0].strip()))
        if path == "/api/industry":
            return self.send_json(industry_days(query.get("ind", [""])[0].strip()))
        if path == "/api/newtable":
            try:
                level = int(query.get("level", ["0"])[0])
            except ValueError:
                level = 0
            table = workspace / f"L{level:02d}" / "new_stocks.txt"
            if level not in (2, 3) or not table.is_file():
                return self.send_json({"exists": False})
            text = read_text(table, 20_000_000)
            return self.send_json({"exists": True, "count": len(re.findall(r"^CODE\s*:", text, re.MULTILINE)), "bytes": table.stat().st_size})
        if path == "/api/qa/status":
            return self.send_json({"provider": llm_provider(), "name": llm_name(), "model": gemini_model(), "online": bool(llm_key())})
        if path.startswith("/code/"):                          # 关卡代码直接从课设的 tasks 文件夹读取
            name = path[len("/code/"):]
            if not name:
                names = sorted({f.name for folder in (code_dir(), WEB_TASKS) if folder.is_dir() for f in folder.iterdir() if f.is_file() and SOURCE.fullmatch(f.name)})
                links = "".join(f'<a href="{urllib.parse.quote(n)}">{html.escape(n)}</a>\n' for n in names)
                return self.send_body(links.encode("utf-8"), "text/html; charset=utf-8")
            found = code_file(name) if SOURCE.fullmatch(name) else None
            if found:
                return self.send_body(found.read_bytes(), "text/plain")
            return self.send_error(404)
        super().do_GET()

    def do_POST(self):
        # 自定义请求头让别的网站无法在你不知情时调用这个接口
        if not self.local_only() or self.headers.get("X-Stock-Run") != "1" or self.path not in ("/api/run", "/api/qa", "/api/warm"):
            return self.send_error(403)
        if self.path == "/api/qa":
            return self.answer_question()
        if self.path == "/api/warm":
            try:
                length = int(self.headers.get("Content-Length", 0))
                jobs = [(int(l), str(t)) for l, t in json.loads(self.rfile.read(length))["jobs"]][:40] if 0 < length <= 20000 else []
            except (ValueError, KeyError, TypeError):
                return self.send_json({"error": "请求格式不对"}, 400)
            try:
                workspace.mkdir(parents=True, exist_ok=True)
                WARM_FILE.write_text(json.dumps(jobs, ensure_ascii=False), encoding="utf-8")
            except OSError:
                pass
            threading.Thread(target=run_jobs, args=(jobs,), daemon=True).start()
            return self.send_json({"ok": True, "jobs": len(jobs)})
        try:
            length = int(self.headers.get("Content-Length", 0))
            if not 0 < length <= 20000:
                return self.send_json({"error": "输入内容太长"}, 400)
            body = json.loads(self.rfile.read(length))
            level, name, text = int(body["level"]), str(body["file"]), str(body["input"])
        except (ValueError, KeyError, TypeError):
            return self.send_json({"error": "请求格式不对"}, 400)
        lock = run_lock(level)
        if not lock.acquire(blocking=False):
            return self.send_json({"error": "上一次运行还没结束"}, 409)
        try:
            self.send_json(run_level(level, name, text))
        except OSError as error:
            self.send_json({"error": f"运行出错：{error}"}, 500)
        finally:
            lock.release()


    def answer_question(self):
        """第 21 关：一行一个 JSON，依次是思考步骤（step）、模型思路（thought）、回答（text）"""
        try:
            length = int(self.headers.get("Content-Length", 0))
            if not 0 < length <= 200000:
                return self.send_json({"error": "问题太长"}, 400)
            body = json.loads(self.rfile.read(length))
            question, history = str(body["question"]).strip()[:2000], list(body.get("history") or [])
        except (ValueError, KeyError, TypeError):
            return self.send_json({"error": "请求格式不对"}, 400)
        self.send_response(200)
        self.send_header("Content-Type", "application/x-ndjson; charset=utf-8")
        self.end_headers()
        def emit(kind, text):
            self.wfile.write((json.dumps({"type": kind, "text": text}, ensure_ascii=False) + "\n").encode("utf-8"))
            self.wfile.flush()
        try:
            qa_answer(question, history, emit)
            emit("done", "")
        except (BrokenPipeError, ConnectionResetError):
            pass
        except Exception as error:
            try:
                emit("error", f"回答出错：{error}")
            except OSError:
                pass


class Server(http.server.ThreadingHTTPServer):
    allow_reuse_address = os.name != "nt"      # Windows 上开启它会让两个服务抢同一个端口，请求跑到旧窗口里


def open_page(url):
    """优先用谷歌浏览器打开，没装才用系统默认浏览器（config.json 里的 browser 可指定路径）"""
    places = [config.get("browser", "")]
    places += [os.path.join(os.environ[name], "Google", "Chrome", "Application", "chrome.exe")
               for name in ("PROGRAMFILES", "PROGRAMFILES(X86)", "LOCALAPPDATA") if os.environ.get(name)]
    for program in places:
        if program and os.path.isfile(program):
            subprocess.Popen([program, url])
            return
    print("没有找到谷歌浏览器，改用系统默认浏览器")
    webbrowser.open(url)


for port in range(8000, 8020):
    try:
        server = Server(("127.0.0.1", port), functools.partial(Handler, directory=str(FRONTEND)))
        break
    except OSError:
        continue
else:
    raise SystemExit("8000-8019 端口都被占用")

page = sys.argv[1] if len(sys.argv) > 1 else "index.html"      # 可指定打开哪个页面
url = f"http://localhost:{port}/{page}"
print("页面地址:", url)
print("代码和数据:", code_dir())
print("演示时请保持此窗口打开，按 Ctrl+C 或关闭窗口停止")
load_cache()
threading.Thread(target=warm_up, daemon=True).start()
threading.Timer(0.8, open_page, args=[url]).start()
server.serve_forever()
