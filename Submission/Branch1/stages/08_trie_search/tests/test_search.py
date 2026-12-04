import argparse
import hashlib
import os
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile


STAGE = Path(__file__).resolve().parent.parent
BASIC_LABELS = (
    ("股票代码", "CODE"), ("股票简称", "股票简称"), ("英文名", "英文名"),
    ("行业编码", "行业编码"), ("一级门类", "行业大类"), ("二级门类", "行业二级类"),
    ("上市交易所", "上市交易所"), ("公司全称", "机构名称"), ("上市日期", "上市日期"),
    ("省份", "省份"), ("城市", "城市"), ("法人", "法人"), ("地址", "地址"),
    ("网址", "网址"), ("邮箱", "邮箱"), ("电话", "电话"), ("主营业务", "主营业务"),
    ("经营范围", "经营范围"),
)
DETAIL_LABELS = (
    "日期", "开盘价", "收盘价", "最高价", "最低价", "成交量", "成交额",
    "换手率", "涨跌幅", "涨跌额",
)
NOT_FOUND = "查找失败\n".encode("utf-8")


def read_records(path):
    blocks = path.read_text(encoding="utf-8").split("\n#\n")
    return [dict(line.split(":", 1) for line in block.splitlines() if line) for block in blocks if block.strip()]


def read_days(directory, record):
    path = directory / "detail" / f"{record['CODE']}.txt"
    return [line for line in path.read_text(encoding="utf-8").splitlines() if line]


def expected_stock(record, days):
    lines = [f"{label}: {record.get(key, '')}" for label, key in BASIC_LABELS]
    for day in days:
        fields = day.split(";")
        assert len(fields) == len(DETAIL_LABELS), day
        for i in (1, 2, 3, 4, 5, 6, 9):
            fields[i] = f"{float(fields[i]):.3f}"
        lines.append(" ".join(f"{label}: {value}" for label, value in zip(DETAIL_LABELS, fields)))
    return ("\n".join(lines) + "\n").encode("utf-8")


def expected_hits(records, days, asl):
    stocks = b"".join(expected_stock(record, days[record["CODE"]]) for record in records)
    return stocks + f"ASL为：{asl}\n".encode("utf-8")


def source_hashes(directory):
    files = [directory / "stocks.txt", *sorted((directory / "detail").glob("*.txt"))]
    return {path.relative_to(directory): hashlib.sha256(path.read_bytes()).hexdigest() for path in files}


def run(args, directory, env):
    return subprocess.run(args, cwd=directory, env=env, capture_output=True, encoding="utf-8", timeout=30)


def check_search(binary, directory, query, expected, env, ending="\n"):
    (directory / "input.txt").write_bytes((query + ending).encode("utf-8"))
    result = run([binary], directory, env)
    assert (result.returncode, result.stdout, result.stderr) == (0, "", ""), result
    assert (directory / "result.txt").read_bytes() == expected, (directory, query)


def test_original(binary, inspector, source, directory, env):
    before = source_hashes(source)
    directory.mkdir()
    shutil.copyfile(source / "stocks.txt", directory / "stocks.txt")
    shutil.copytree(source / "detail", directory / "detail")
    assert source_hashes(directory) == before

    records = read_records(directory / "stocks.txt")
    days = {record["CODE"]: read_days(directory, record) for record in records}
    assert (len(records), sum(map(len, days.values()))) == (12, 540)
    ordered = sorted(records, key=lambda record: record["英文名"].encode("ascii"))
    names = [record["英文名"] for record in ordered]
    assert (len(set(names)), sum(map(len, names)), max(map(len, names))) == (12, 172, 16)
    check = run([inspector, "stocks.txt", "detail"], directory, env)
    assert check.returncode == 0 and not check.stderr, check
    inventory = [
        f"{rec['CODE']}\t{rec['英文名']}\t{len(rec['英文名'])}\t{len(days[rec['CODE']])}"
        for rec in ordered
    ]
    assert check.stdout.splitlines() == inventory

    queries = ("Demo", "Demo ", "Demo Starbridge", "Demo Cloudbank", "Demo S")
    for query in queries:
        matches = [record for record in ordered if record["英文名"].startswith(query)]
        assert matches, query
        check_search(binary, directory, query, expected_hits(matches, days, "14.33"), env)
        print(f"{query!r} 匹配 {len(matches)} 支，输出逐字节一致")

    for query in ("No Match", "demo", "Demo  ", "Starbridge", "样例星桥", "demo_001"):
        check_search(binary, directory, query, NOT_FOUND, env)
    assert source_hashes(directory) == source_hashes(source) == before
    assert not (directory / "new_stocks.txt").exists()
    print("未命中输出正确，原始和副本数据的 SHA-256 一致")


def make_fixture(directory, records, days, ending="\n"):
    detail = directory / "detail"
    detail.mkdir(parents=True)
    blocks = [ending.join(f"{key}:{value}" for key, value in entry.items()) for entry in records]
    (directory / "stocks.txt").write_bytes((ending + "#" + ending).join(blocks).encode("utf-8"))
    for code, rows in days.items():
        (detail / f"{code}.txt").write_bytes(ending.join(rows).encode("utf-8"))


def test_fixtures(binary, root, env):
    first = {"CODE": "first", "英文名": "First Company", "股票简称": "首项"}
    last = {"CODE": "last", "英文名": "  Lab: Research & Design #8  ", "上市日期": "2025-01-02 00:00:00"}
    rows = ["20251022;1.25;1.5;2;1;135792468;9876543210.5; 01.50% ;+2.500%;-0.125",
            "20251021;2;1.625;2.5;1;0;5e2;;-01.00%;0"]
    days = {"first": [], "last": rows}
    asl = f"{(len(first['英文名']) + len(last['英文名'])) / 2:.2f}"
    for label, ending in (("LF", "\n"), ("CRLF", "\r\n")):
        directory = root / label
        make_fixture(directory, [first, last], days, ending)
        query = last["英文名"]
        check_search(binary, directory, query, expected_hits([last], days, asl), env,
                     ending="" if label == "LF" else ending)
        check_search(binary, directory, query.strip(), NOT_FOUND, env, ending=ending)

    directory = root / "singleton"
    make_fixture(directory, [first], {"first": []})
    check_search(binary, directory, "First", expected_hits([first], days, "13.00"), env)

    directory = root / "empty"
    make_fixture(directory, [], {})
    check_search(binary, directory, first["英文名"], NOT_FOUND, env)
    check_search(binary, directory, "", NOT_FOUND, env)

    directory = root / "prefix-order"
    stem = {"CODE": "stem", "英文名": "Lab"}
    space = {"CODE": "space", "英文名": "Lab 2"}
    dash = {"CODE": "dash", "英文名": "Lab-1"}
    under = {"CODE": "under", "英文名": "Lab_3"}
    duplicate = {"CODE": "duplicate", "英文名": "Lab"}
    entries = [dash, stem, under, space, duplicate]
    prefix_days = {entry["CODE"]: [] for entry in entries}
    make_fixture(directory, entries, prefix_days)
    expected = expected_hits([stem, space, dash, under], prefix_days, "4.20")
    check_search(binary, directory, "Lab", expected, env)
    check_search(binary, directory, "", expected, env)
    check_search(binary, directory, "Lab ", expected_hits([space], prefix_days, "4.20"), env)

    directory = root / "prefix-100"
    long_name = {"CODE": "limit", "英文名": "Q" * 99 + "1"}
    limit_days = {"limit": []}
    make_fixture(directory, [long_name], limit_days)
    check_search(binary, directory, long_name["英文名"], expected_hits([long_name], limit_days, "100.00"), env)
    check_search(binary, directory, "Q" * 100, NOT_FOUND, env)
    print("空前缀、空表、同名、ASCII 顺序、100 字符边界和 LF/CRLF 回归通过")

    errors = (
        ("missing-input", "input.txt"), ("empty-input", "读取股票英文名前缀"),
        ("missing-stocks", "stocks.txt"), ("missing-detail", "last.txt"),
        ("malformed-detail", "第 2 行行情格式错误"), ("blocked-result", "result.txt"),
        ("non-ascii-name", "非 ASCII 字符"),
    )
    for case, diagnostic in errors:
        directory = root / case
        last_record = {**last, "英文名": "Valid prefix 丙"} if case == "non-ascii-name" else last
        make_fixture(directory, [first, last_record], {**days, "first": rows[:1]})
        if case != "missing-input":
            query = "" if case == "empty-input" else first["英文名"] + "\n"
            (directory / "input.txt").write_text(query, encoding="utf-8")
        if case == "missing-stocks":
            (directory / "stocks.txt").unlink()
        if case == "missing-detail":
            (directory / "detail" / "last.txt").unlink()
        if case == "malformed-detail":
            (directory / "detail" / "last.txt").write_text(rows[0] + "\ninvalid", encoding="utf-8")
        if case == "blocked-result":
            (directory / "result.txt").mkdir()
        result = run([binary], directory, env)
        assert result.returncode == 1 and not result.stdout, result
        assert diagnostic in result.stderr and len(result.stderr.splitlines()) == 1, result
    print("输入缺失、行情读错、输出打不开和非 ASCII 英文名等 7 个错误路径回归通过")


def main():
    parser = argparse.ArgumentParser(description="第 8 关本地回归")
    parser.add_argument("data_dir", type=Path)
    parser.add_argument("--sanitize", action="store_true")
    options = parser.parse_args()
    data_dir = options.data_dir.resolve(strict=True)

    flags = ["-std=c++17", "-Wall", "-Wextra", "-Wpedantic", "-Wconversion", "-Wshadow", "-Werror"]
    env = os.environ.copy()
    if options.sanitize:
        flags += ["-O1", "-g", "-fsanitize=address,undefined", "-fno-omit-frame-pointer",
                  "-fno-sanitize-recover=all"]
        if sys.platform == "darwin":
            env.setdefault("ASAN_OPTIONS", "detect_leaks=0")
    with tempfile.TemporaryDirectory(prefix="stock-trie-search-") as work:
        directory = Path(work)
        binary, inspector = directory / "stock_trie_search", directory / "inspect_search"
        compiler = env.get("CXX", "c++")
        for source, executable in ((STAGE / "基于字典树的股票信息查找.cpp", binary),
                                   (STAGE / "tests" / "inspect_search.cpp", inspector)):
            subprocess.run([compiler, *flags, source, "-o", executable], check=True, env=env)
        test_original(binary, inspector, data_dir, directory / "original", env)
        test_fixtures(binary, directory / "fixtures", env)
    print(f"{'ASan/UBSan' if options.sanitize else '普通'} C++17 回归通过")


if __name__ == "__main__":
    main()
