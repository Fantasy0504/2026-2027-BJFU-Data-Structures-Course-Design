"""本地服务器：打开网页、读取关卡代码、编译运行代码。关闭本窗口即停止。

网页只能运行关卡文件夹里已有的代码文件，不能提交任意代码；服务只监听本机。
"""
import collections
import functools
import hashlib
import html
import http.client
import http.server
import json
import os
import pathlib
import platform
import re
import shutil
import subprocess
import sys
import threading
import time
import urllib.parse
import webbrowser

from native_qa import NativeQA

here = pathlib.Path(__file__).resolve().parent
config = json.loads((here / "config.json").read_text(encoding="utf-8-sig")) if (here / "config.json").exists() else {}
tasks_dir = (here / (config.get("tasks_dir") or "code")).resolve()
build_root = here / "build"
dataset_id = hashlib.sha256(os.fsencode(tasks_dir)).hexdigest()[:16]
workspace = build_root / f"data-{dataset_id}"
QA_TRANSPORT_ERRORS = (OSError, http.client.HTTPException, ValueError, KeyError, TypeError)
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


COURSE_SOURCES = {
    name: (here / path).resolve()
    for name, path in config.get("course_sources", {}).items()
    if SOURCE.fullmatch(name)
}


def source_files():
    """Return public filenames and their actual source paths in lookup order."""
    sources = {name: path for name, path in COURSE_SOURCES.items() if path.is_file()}
    for folder in (code_dir(), WEB_TASKS):
        if folder.is_dir():
            for path in sorted(folder.iterdir()):
                if path.is_file() and SOURCE.fullmatch(path.name):
                    sources.setdefault(path.name, path)
    return sources


def code_file(name):
    return source_files().get(name)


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
        return data.decode("utf-8-sig")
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
    return next(
        (name for name in source_files() if name.startswith(f"task{level:02d}") and name.endswith(".cpp")),
        None,
    )


def run_jobs(jobs):
    """在后台按顺序跑一组查询，已经缓存的会立刻跳过；同一关正在运行时等它跑完"""
    for level, text in jobs:
        source = source_for(level)
        if source is None:
            continue
        with run_lock(level):
            try:
                run_level(level, source, text)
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
        trades = tasks_dir / "trades.txt"
        if trades.is_file():
            st = trades.stat()
            sig.append(("trades", st.st_size, int(st.st_mtime)))
    return tuple(sig)


def build_program(level, source, compiler, env):
    """代码没变就直接用上次编译好的程序；返回 (程序路径, 编译信息)，编译失败时程序路径为 None"""
    build = build_root / "build"
    build.mkdir(parents=True, exist_ok=True)
    code = source.read_bytes()
    flags = ["-std=c++17", "-O1"]
    if os.name == "nt":
        flags.extend(("-finput-charset=UTF-8", "-fexec-charset=UTF-8", "-static"))
    compiler_target = "\0".join((compiler, sys.platform, platform.machine(), *flags))
    key = hashlib.sha1(code + compiler_target.encode()).hexdigest()[:16]
    suffix = ".exe" if os.name == "nt" else ""
    program = build / f"L{level:02d}_{key}{suffix}"
    result = {"compiled": False, "compile_ms": 0, "compile_log": ""}
    result["_key"] = key

    if not program.exists():                                  # 代码没变就直接用上次编译好的程序
        (build / f"L{level:02d}.cpp").write_bytes(code)       # 换成英文文件名，避免编译器读不了中文路径
        started = time.perf_counter()
        try:
            done = subprocess.run([compiler, *flags, f"L{level:02d}.cpp", "-o", program.name],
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
    if level == 3 and name in COURSE_SOURCES and len(stdin_text.strip().splitlines()) == 1:
        fields = stdin_text.split(maxsplit=1)
        if len(fields) == 2:
            stdin_text = "\n".join(fields) + "\n"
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
        hit = RESULT_CACHE.get(cache_key) if level not in (2, 3) else None
        if hit:
            RESULT_CACHE.move_to_end(cache_key)
            return {**hit, "compiled": False, "compile_ms": 0, "compile_log": "", "cached": True}

    work = workspace / f"L{level:02d}"
    prepare_data(work)
    if level in (15, 16):                                     # 第 15、16 关的成交记录很大（约 190 MB），只给这两关准备
        trades = tasks_dir / "trades.txt"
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
    if level not in (2, 3):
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
    for name, source in source_files().items():
        match = re.fullmatch(r"task(\d+).*\.cpp", name)
        if not match:
            continue
        level = int(match.group(1))
        with run_lock(level):
            try:
                program, _ = build_program(level, source, compiler, env)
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
    """Read graph records, preserving spaces inside tab-separated fields."""
    def rows(name, size):
        path = tasks_dir / name
        if not path.is_file():
            return []
        result = []
        for line in read_text(path, 20_000_000).splitlines():
            fields = [field.strip() for field in line.split("\t")]
            if len(fields) == size and all(fields):
                result.append(fields)
            else:
                words = line.split()
                if len(words) >= size:
                    result.append(words[:size])
        return result
    return {"entities": rows("entity.txt", 2), "relations": rows("relation.txt", 3)}


class Handler(http.server.SimpleHTTPRequestHandler):
    extensions_map = {**http.server.SimpleHTTPRequestHandler.extensions_map,
                      ".mjs": "text/javascript", ".js": "text/javascript", ".wasm": "application/wasm"}

    static_files = {"/", "/index.html", "/interface.css"} | {
        f"/vendor/{name}" for name in (
            "hand_landmarker.task", "vision_bundle.mjs",
            "vision_wasm_internal.js", "vision_wasm_internal.wasm",
        )
    }

    def send_head(self):
        if not self.local_only():
            return self.send_error(403)
        path = urllib.parse.unquote(urllib.parse.urlsplit(self.path).path)
        if path not in self.static_files:
            return self.send_error(404)
        return super().send_head()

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
            try:
                status = self.server.native_qa.status()
            except QA_TRANSPORT_ERRORS:
                status = {"configuration": "unavailable", "algorithmReady": False, "graphReady": False}
            online = status["configuration"] == "ready" and status["algorithmReady"] and status["graphReady"]
            return self.send_json({"provider": "deepseek", "name": "DeepSeek", "online": online, **status})
        if path.startswith("/code/"):                          # 关卡代码直接从课设的 tasks 文件夹读取
            name = path[len("/code/"):]
            if not name:
                names = sorted(source_files())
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
        """第 21 关由原项目问答服务返回结构化回答与图谱引用。"""
        try:
            length = int(self.headers.get("Content-Length", 0))
            if not 0 < length <= 50000:
                return self.send_json({"error": "问题太长"}, 400)
            question = json.loads(self.rfile.read(length))["question"]
            if not isinstance(question, str):
                raise TypeError
        except (ValueError, KeyError, TypeError):
            return self.send_json({"error": "请求格式不对"}, 400)
        self.send_response(200)
        self.send_header("Content-Type", "application/x-ndjson; charset=utf-8")
        self.send_header("X-Content-Type-Options", "nosniff")
        self.end_headers()

        def emit(kind, **data):
            self.wfile.write((json.dumps({"type": kind, **data}, ensure_ascii=False) + "\n").encode("utf-8"))
            self.wfile.flush()

        try:
            emit("step", text="正在运行第 21 关的原生问答")
            try:
                response = self.server.native_qa.ask(question)
            except TimeoutError:
                emit("error", text="原项目问答服务请求超时", code="NATIVE_QA_TIMEOUT")
            except QA_TRANSPORT_ERRORS:
                emit("error", text="无法连接原项目问答服务，请检查 Windows 后端并重启工作台", code="NATIVE_QA_UNAVAILABLE")
            else:
                if response["success"]:
                    answer = response["data"]
                    emit("answer", answer=answer, metrics=response["metrics"])
                    emit("text", text=answer["text"])
                else:
                    error = response["error"]
                    emit("error", text=error["message"], code=error["code"])
            emit("done")
        except (BrokenPipeError, ConnectionResetError, ConnectionAbortedError):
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


def main():
    for port in range(8000, 8020):
        try:
            server = Server(("127.0.0.1", port), functools.partial(Handler, directory=str(here)))
            break
        except OSError:
            continue
    else:
        raise SystemExit("8000-8019 端口都被占用")

    page = sys.argv[1] if len(sys.argv) > 1 else "index.html"
    url = f"http://localhost:{port}/{page}"
    native_qa = server.native_qa = NativeQA(here.parent, tasks_dir, workspace / f"native-qa-{port}")
    try:
        try:
            native_qa.start()
        except (OSError, subprocess.SubprocessError):
            native_qa.close()
            print("原项目第 21 关服务未启动，请检查已编译的原生后端")
        print("页面地址:", url)
        print("代码和数据:", code_dir())
        print("演示时请保持此窗口打开，按 Ctrl+C 或关闭窗口停止")
        load_cache()
        threading.Thread(target=warm_up, daemon=True).start()
        threading.Timer(0.8, open_page, args=[url]).start()
        server.serve_forever()
    except KeyboardInterrupt:
        pass
    finally:
        server.server_close()
        native_qa.close()


if __name__ == "__main__":
    main()
