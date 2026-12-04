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


def expected_hit(record, days, asl):
    lines = [f"{label}: {record.get(key, '')}" for label, key in BASIC_LABELS]
    for day in days:
        fields = day.split(";")
        assert len(fields) == len(DETAIL_LABELS), day
        for i in (1, 2, 3, 4, 5, 6, 9):
            fields[i] = f"{float(fields[i]):.3f}"
        lines.append(" ".join(f"{label}: {value}" for label, value in zip(DETAIL_LABELS, fields)))
    lines.append(f"ASL为：{asl}")
    return ("\n".join(lines) + "\n").encode("utf-8")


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


def reference_chains(records):
    chains = [[] for _ in range(400)]
    assert len({record["英文名"] for record in records}) == len(records)
    for record in records:
        name = record["英文名"].encode("ascii")
        bucket = sum(index ** 2 * code for index, code in enumerate(name)) % 397
        chains[bucket].append(record["CODE"])
    return chains


def reference_comparisons(chains):
    return sum(len(chain) * (len(chain) + 1) // 2 for chain in chains)


def test_original(binary, inspector, source, directory, env):
    before = source_hashes(source)
    directory.mkdir()
    shutil.copyfile(source / "stocks.txt", directory / "stocks.txt")
    shutil.copytree(source / "detail", directory / "detail")
    assert source_hashes(directory) == before

    records = read_records(directory / "stocks.txt")
    days = {record["CODE"]: read_days(directory, record) for record in records}
    assert (len(records), sum(map(len, days.values()))) == (12, 540)
    chains = reference_chains(records)
    assert (reference_comparisons(chains), sum(bool(chain) for chain in chains), max(map(len, chains))) == (12, 12, 1)
    check = run([inspector, "stocks.txt", "detail"], directory, env)
    assert check.returncode == 0 and not check.stderr, check
    inventory = []
    locations = {}
    for bucket, chain in enumerate(chains):
        for position, code in enumerate(chain, 1):
            inventory.append(f"{code}\t{bucket}\t{position}\t{len(days[code])}")
            locations[code] = (bucket, position)
    assert check.stdout.splitlines() == inventory

    for pos in (1, 2, 6, 12):
        record = records[pos - 1]
        code = record["CODE"]
        rows = days[code]
        bucket, position = locations[code]
        check_search(binary, directory, record["英文名"], expected_hit(record, rows, "1.00"), env)
        print(f"原始第 {pos} 支 {record['英文名']}，桶 {bucket}，链内第 {position}，输出逐字节一致")

    for query in ("Unlisted Example", "demo starbridge", "Demo", "样例星桥", "demo_001", "", "~"):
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
    asl = f"{reference_comparisons(reference_chains([first, last])) / 2:.2f}"
    for label, ending in (("LF", "\n"), ("CRLF", "\r\n")):
        directory = root / label
        make_fixture(directory, [first, last], days, ending)
        query = last["英文名"]
        check_search(binary, directory, query, expected_hit(last, rows, asl), env,
                     ending="" if label == "LF" else ending)
        check_search(binary, directory, query.strip(), NOT_FOUND, env, ending=ending)

    directory = root / "singleton"
    make_fixture(directory, [first], {"first": []})
    check_search(binary, directory, first["英文名"], expected_hit(first, [], "1.00"), env)

    directory = root / "empty"
    make_fixture(directory, [], {})
    check_search(binary, directory, first["英文名"], NOT_FOUND, env)

    directory = root / "collisions"
    collided = [{"CODE": f"collision{i}", "英文名": f"{prefix}dJ"} for i, prefix in enumerate("ABCD")]
    duplicate = {**collided[0], "CODE": "duplicate"}
    matched_days = {record["CODE"]: rows[:1] for record in [*collided, duplicate]}
    make_fixture(directory, [*collided, duplicate], matched_days)
    check_search(binary, directory, "DdJ", expected_hit(collided[-1], rows[:1], "2.50"), env)
    check_search(binary, directory, "AdJ", expected_hit(collided[0], rows[:1], "2.50"), env)
    check_search(binary, directory, "EdJ", NOT_FOUND, env)

    directory = root / "more-than-buckets"
    many = [{"CODE": f"market{i}", "英文名": f"Market {i}"} for i in range(401)]
    make_fixture(directory, many, {record["CODE"]: [] for record in many})
    asl = f"{reference_comparisons(reference_chains(many)) / len(many):.2f}"
    check_search(binary, directory, many[-1]["英文名"], expected_hit(many[-1], [], asl), env)
    print("空表、哨兵、链尾命中、同桶未命中、同名首条、401 条建表、LF/CRLF 回归通过")

    errors = (
        ("missing-input", "input.txt"), ("empty-input", "读取股票英文名"),
        ("missing-stocks", "stocks.txt"), ("missing-detail", "last.txt"),
        ("malformed-detail", "第 2 行行情格式错误"), ("blocked-result", "result.txt"),
    )
    for case, diagnostic in errors:
        directory = root / case
        make_fixture(directory, [first, last], {**days, "first": rows[:1]})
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
    print("输入缺失、行情读错及输出打不开等 6 个错误路径回归通过")


def main():
    parser = argparse.ArgumentParser(description="第 10 关本地回归")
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
    with tempfile.TemporaryDirectory(prefix="stock-chaining-") as work:
        directory = Path(work)
        binary, inspector = directory / "stock_chaining", directory / "inspect_search"
        compiler = env.get("CXX", "c++")
        for source, executable in ((STAGE / "基于链地址法的股票信息散列查找.cpp", binary),
                                   (STAGE / "tests" / "inspect_search.cpp", inspector)):
            subprocess.run([compiler, *flags, source, "-o", executable], check=True, env=env)
        test_original(binary, inspector, data_dir, directory / "original", env)
        test_fixtures(binary, directory / "fixtures", env)
    print(f"{'ASan/UBSan' if options.sanitize else '普通'} C++17 回归通过")


if __name__ == "__main__":
    main()
