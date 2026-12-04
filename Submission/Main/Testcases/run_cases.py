# -*- coding: utf-8 -*-
"""回归测试：用 Testcases/cases/taskNN/input.txt 运行课设程序，和 expected.txt 逐行比对。

用法（在仓库根目录运行）：
    python Testcases/run_cases.py            # 全部关卡
    python Testcases/run_cases.py 11 14      # 只跑指定关卡

- 1～14、17～20 关：程序取自 Code/
- 15、16 关：程序取自 Backend/web_tasks/，需要 Data/raw/华为平台并行计算股票数据/trades.txt
- 21 关是问答，没有课程程序，跳过
- 编译器路径读取 Backend/config.json 的 compiler 列表，找不到时用系统 PATH 里的 g++
"""
import json, os, shutil, subprocess, sys, tempfile, glob

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
TASKS = next((p for p in [os.path.join(ROOT, "Code"), *sorted(glob.glob(os.path.join(ROOT, "tasks*")))] if glob.glob(os.path.join(p, "task01*.cpp"))), os.path.join(ROOT, "Code"))
WEB_TASKS = os.path.join(ROOT, "Backend", "web_tasks")
TRADES = os.path.join(ROOT, "Data", "raw", "华为平台并行计算股票数据", "trades.txt")
CASES = os.path.join(os.path.dirname(os.path.abspath(__file__)), "cases")
DATA = ["stocks.txt", "entity.txt", "relation.txt", "detail"]


def compiler():
    cfg = os.path.join(ROOT, "Backend", "config.json")
    candidates = []
    if os.path.isfile(cfg):
        with open(cfg, encoding="utf-8") as f:
            candidates = json.load(f).get("compiler", [])
    for name in candidates + ["g++"]:
        if os.path.isfile(name) or shutil.which(name):
            return name
    raise SystemExit("找不到 g++，请在 config.json 的 compiler 里填写路径")


def source_of(level):
    if level in (15, 16):
        return glob.glob(os.path.join(WEB_TASKS, f"task{level:02d}_*.cpp"))[0]
    return glob.glob(os.path.join(TASKS, f"task{level:02d}_*.cpp"))[0]


def norm(text):
    # 去掉行尾空白；耗时（微秒）每次运行都不同，不参与比对
    lines = [line.rstrip() for line in text.replace("\r\n", "\n").split("\n") if "耗时" not in line]
    return "\n".join(lines).strip("\n")


def run_level(level, cc, work):
    src = source_of(level)
    exe = os.path.join(work, f"task{level:02d}.exe")
    env = dict(os.environ)
    if os.path.isabs(cc) or "/" in cc or "\\" in cc:                    # 编译器要能找到自己的 DLL，把它所在目录放进 PATH
        env["PATH"] = os.path.dirname(os.path.abspath(cc)) + os.pathsep + env.get("PATH", "")
    build = subprocess.run([cc, "-std=c++17", "-O1", "-finput-charset=UTF-8", "-fexec-charset=UTF-8", "-o", exe, src],
                           capture_output=True, env=env)
    if build.returncode:
        return False, "编译失败：" + build.stderr.decode("utf-8", "replace")[:300]
    case = os.path.join(CASES, f"task{level:02d}")
    with open(os.path.join(case, "input.txt"), encoding="utf-8", newline="") as f:
        stdin_text = f.read()
    with open(os.path.join(case, "expected.txt"), encoding="utf-8") as f:
        expected = norm(f.read())
    run_dir = os.path.join(work, f"L{level:02d}")
    os.makedirs(run_dir, exist_ok=True)
    for name in DATA:
        p = os.path.join(TASKS, name)
        if os.path.isdir(p):
            dst = os.path.join(run_dir, name)
            if not os.path.isdir(dst):
                shutil.copytree(p, dst)
        elif os.path.isfile(p):
            shutil.copy(p, run_dir)
    if level in (15, 16):
        shutil.copy(TRADES, run_dir)
    with open(os.path.join(run_dir, "input.txt"), "w", encoding="utf-8", newline="") as f:
        f.write(stdin_text)
    result = os.path.join(run_dir, "result.txt")
    if os.path.exists(result):
        os.remove(result)
    subprocess.run([exe], cwd=run_dir, input=stdin_text.encode("utf-8"), capture_output=True, timeout=120, env=env)
    if not os.path.exists(result):
        return False, "没有生成 result.txt"
    with open(result, encoding="utf-8", errors="replace") as f:
        actual = norm(f.read())
    if actual == expected:
        return True, f"通过（{len(actual.splitlines())} 行）"
    a, e = actual.split("\n"), expected.split("\n")
    for i, (x, y) in enumerate(zip(a, e), 1):
        if x != y:
            return False, f"第 {i} 行不一致\n      期望：{y[:100]}\n      实际：{x[:100]}"
    return False, f"行数不一致：期望 {len(e)} 行，实际 {len(a)} 行"


def main(argv):
    levels = [int(x) for x in argv] or list(range(1, 21))
    cc = compiler()
    work = tempfile.mkdtemp(prefix="stock_cases_")
    failed = 0
    for level in levels:
        if level == 21 or not os.path.isdir(os.path.join(CASES, f"task{level:02d}")):
            print(f"第 {level:2d} 关  跳过")
            continue
        if level in (15, 16) and not os.path.isfile(TRADES):
            print(f"第 {level:2d} 关  跳过（缺少 trades.txt）")
            continue
        ok, msg = run_level(level, cc, work)
        failed += 0 if ok else 1
        print(f"第 {level:2d} 关  {'✔' if ok else '✘'} {msg}")
    shutil.rmtree(work, ignore_errors=True)
    print("全部通过" if not failed else f"{failed} 关未通过")
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
