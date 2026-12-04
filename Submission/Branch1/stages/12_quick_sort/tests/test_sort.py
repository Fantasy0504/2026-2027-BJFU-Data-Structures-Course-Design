import argparse
from hashlib import sha256
import os
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile


STAGE = Path(__file__).resolve().parent.parent
SOURCE = STAGE / "基于快速排序的股票交易量统计.cpp"
BASIC_LABELS = (
    ("股票代码", "CODE"), ("股票简称", "股票简称"), ("英文名", "英文名"),
    ("行业编码", "行业编码"), ("一级门类", "行业大类"), ("二级门类", "行业二级类"),
    ("上市交易所", "上市交易所"), ("公司全称", "机构名称"), ("上市日期", "上市日期"),
    ("省份", "省份"), ("城市", "城市"), ("法人", "法人"), ("地址", "地址"),
    ("网址", "网址"), ("邮箱", "邮箱"), ("电话", "电话"), ("主营业务", "主营业务"),
    ("经营范围", "经营范围"),
)


def read_data(directory):
    blocks = (directory / "stocks.txt").read_text(encoding="utf-8-sig").split("\n#\n")
    stocks = [dict(line.split(":", 1) for line in block.splitlines() if line)
              for block in blocks if block.strip()]
    histories = [(directory / "detail" / f"{stock['CODE']}.txt").read_text(
        encoding="utf-8").splitlines() for stock in stocks]
    return stocks, histories


def reference_quick_sort(items):
    if len(items) < 2:
        return items, 0, 0

    # 枢轴随交换占据当前空位。每对交换在填坑实现中对应两次赋值。
    records = items.copy()
    pivot = records[0]
    key = pivot[0]
    low, high = 0, len(records) - 1
    comparisons = cycles = 0
    while low < high:
        cycles += 1
        for cursor in range(high, low, -1):
            comparisons += 1
            if records[cursor][0] < key:
                break
        else:
            cursor = low
        high = cursor
        records[low], records[high] = records[high], records[low]

        for cursor in range(low, high):
            comparisons += 1
            if records[cursor][0] > key:
                break
        else:
            cursor = high
        low = cursor
        records[low], records[high] = records[high], records[low]

    assert records[low] is pivot
    left, left_kcn, left_rmn = reference_quick_sort(records[:low])
    right, right_kcn, right_rmn = reference_quick_sort(records[low + 1:])
    return (left + [pivot] + right, comparisons + left_kcn + right_kcn,
            2 + 2 * cycles + left_rmn + right_rmn)


def expected_result(stocks, histories, date, city):
    selected = []
    for stock, history in zip(stocks, histories):
        if stock.get("城市") != city:
            continue
        row = next((row for row in history if row.startswith(date + ";")), None)
        if row is not None:
            selected.append((float(row.split(";")[5]), stock))

    ordered, kcn, rmn = reference_quick_sort(selected)
    assert [volume for volume, _ in ordered] == sorted(volume for volume, _ in selected)
    lines = []
    for volume, stock in ordered:
        lines.extend(f"{label}: {stock.get(field, '')}" for label, field in BASIC_LABELS)
        lines.append(f"日期: {date} 成交量: {volume:.3f}")
        lines.append("----------------------------")
    lines.extend((f"总的关键字比较次数KCN为：{kcn}", f"总的记录移动次数RMN为：{rmn}"))
    return ("\n".join(lines) + "\n").encode("utf-8"), (len(selected), kcn, rmn)


def run(binary, directory, env):
    return subprocess.run([binary], cwd=directory, env=env, capture_output=True,
                          encoding="utf-8", timeout=30)


def check_output(binary, directory, inputs, expected, env):
    (directory / "input.txt").write_bytes(inputs.encode("utf-8"))
    result = run(binary, directory, env)
    assert (result.returncode, result.stdout, result.stderr) == (0, "", ""), result
    actual = (directory / "result.txt").read_bytes()
    if actual != expected:
        raise AssertionError(f"{inputs.strip()} 输出不同。实际末两行 {actual.decode().splitlines()[-2:]}"
                             f"，期望末两行 {expected.decode().splitlines()[-2:]}")


def hashes(directory):
    paths = [directory / "stocks.txt", *(directory / "detail").glob("*.txt")]
    return {path.relative_to(directory): sha256(path.read_bytes()).hexdigest() for path in paths}


def test_course_data(binary, source, directory, env):
    before = hashes(source)
    directory.mkdir()
    shutil.copyfile(source / "stocks.txt", directory / "stocks.txt")
    shutil.copytree(source / "detail", directory / "detail")
    stocks, histories = read_data(directory)
    assert (len(stocks), sum(map(len, histories))) == (12, 540)
    cases = {
        ("20251022", "上海市"): (4, 7, 12),
        ("20251022", "深圳市"): (2, 2, 4),
        ("20250915", "上海市"): (4, 6, 12),
        ("20251021", "北京市"): (2, 1, 4),
        ("20251025", "上海市"): (0, 0, 0),
        ("20251022", "上海"): (0, 0, 0),
    }
    first_codes = {"上海市": "demo_001", "深圳市": "demo_011"}
    for (date, city), known in cases.items():
        expected, counts = expected_result(stocks, histories, date, city)
        assert counts == known, (date, city, counts)
        if date == "20251022" and city in first_codes:
            assert expected.startswith(f"股票代码: {first_codes[city]}\n".encode())
        check_output(binary, directory, f"{date} {city}\n", expected, env)
        matched, kcn, rmn = counts
        print(f"{date} {city} 的 {matched} 条股票输出逐字节一致，KCN={kcn}，RMN={rmn}")
    assert hashes(directory) == before == hashes(source)


def make_fixture(directory, stocks, histories, ending, bom=False):
    detail = directory / "detail"
    detail.mkdir(parents=True)
    blocks = [ending.join(f"{key}:{value}" for key, value in stock.items()) for stock in stocks]
    text = ("\ufeff" if bom else "") + (ending + "#" + ending).join(blocks)
    (directory / "stocks.txt").write_bytes(text.encode("utf-8"))
    for stock, rows in zip(stocks, histories):
        (detail / f"{stock['CODE']}.txt").write_bytes(ending.join(rows).encode("utf-8"))


def test_fixtures(binary, root, env):
    def row(date, volume):
        return f"{date};1;1.25;1.25;1;{volume};25;0.75%;-1.25%;0.25"

    stocks = [{"CODE": code, "城市": city, "英文名": f"  Equity: {code} #8  "}
              for code, city in zip("abcdefg", ["上海市"] * 4 + ["深圳市", "上海市", "上海"])]
    date = "20251022"
    histories = [
        [row(date, 7), row("20251020", 0)],
        [row("20251021", 1), row(date, 0), row("20251020", 2)],
        [row(date, "5.125"), row(date, 100), row("20251020", 2)],
        [row(date, "5.125"), row("20251020", 9)],
        [row(date, 8)], [], [row(date, 999)],
    ]
    cases = [
        (date, "上海市", (4, 7, 8)), ("20251020", "上海市", (4, 6, 12)),
        ("20251021", "上海市", (1, 0, 0)), (date, "深圳市", (1, 0, 0)),
        (date, "上海", (1, 0, 0)), ("20251025", "上海市", (0, 0, 0)),
    ]
    for name, ending in (("LF", "\n"), ("CRLF", "\r\n")):
        directory = root / name
        make_fixture(directory, stocks, histories, ending, bom=name == "CRLF")
        for day, city, known in cases:
            expected, counts = expected_result(stocks, histories, day, city)
            assert counts == known, (day, city, counts)
            if day == date and city == "上海市":
                assert expected.index("股票代码: d\n".encode()) < expected.index("股票代码: c\n".encode())
            check_output(binary, directory, f"  {day}\t{city}" + (ending if name == "CRLF" else ""),
                         expected, env)

    directory = root / "empty"
    make_fixture(directory, [], [], "\n")
    check_output(binary, directory, f"{date} 上海市\n", expected_result([], [], date, "上海市")[0], env)
    print("城市精确匹配、同量次序、零成交量、无对应日期、空表、单条记录、LF/CRLF 和 BOM 回归通过")

    for case, diagnostic in (
        ("missing-input", "input.txt"), ("missing-city", "读取日期和城市"),
        ("missing-stocks", "stocks.txt"), ("missing-detail", "detail/c.txt"),
        ("bad-volume", "第 2 行行情格式错误"), ("blocked-output", "result.txt"),
    ):
        directory = root / case
        make_fixture(directory, stocks, histories, "\n")
        if case != "missing-input":
            text = date + "\n" if case == "missing-city" else f"{date} 上海市\n"
            (directory / "input.txt").write_text(text, encoding="utf-8")
        if case == "missing-stocks":
            (directory / "stocks.txt").unlink()
        if case == "missing-detail":
            (directory / "detail" / "c.txt").unlink()
        if case == "bad-volume":
            (directory / "detail" / "c.txt").write_text(row(date, 1) + "\n" + row(date, "nan"),
                                                        encoding="utf-8")
        if case == "blocked-output":
            (directory / "result.txt").mkdir()
        result = run(binary, directory, env)
        assert result.returncode == 1 and not result.stdout, result
        assert diagnostic in result.stderr and len(result.stderr.splitlines()) == 1, result
    print("6 个文件读写和输入错误路径回归通过")


def main():
    parser = argparse.ArgumentParser(description="第 12 关本地回归")
    parser.add_argument("data_dir", type=Path)
    parser.add_argument("--sanitize", action="store_true")
    options = parser.parse_args()
    source = options.data_dir.resolve(strict=True)
    flags = ["-std=c++17", "-Wall", "-Wextra", "-Wpedantic", "-Wconversion", "-Wshadow", "-Werror"]
    env = os.environ.copy()
    if options.sanitize:
        flags += ["-O1", "-g", "-fsanitize=address,undefined", "-fno-omit-frame-pointer",
                  "-fno-sanitize-recover=all"]
        if sys.platform == "darwin":
            env.setdefault("ASAN_OPTIONS", "detect_leaks=0:halt_on_error=1")
        env.setdefault("UBSAN_OPTIONS", "halt_on_error=1")
    with tempfile.TemporaryDirectory(prefix="stock-quick-sort-") as work:
        root = Path(work)
        binary, inspector = root / "stock_quick_sort", root / "inspect_sort"
        for code, executable in ((SOURCE, binary), (STAGE / "tests" / "inspect_sort.cpp", inspector)):
            subprocess.run([env.get("CXX", "c++"), *flags, code, "-o", executable], check=True, env=env)
        checked = run(inspector, root, env)
        assert checked.returncode == 0 and not checked.stderr, checked
        print(checked.stdout, end="")
        test_course_data(binary, source, root / "course", env)
        test_fixtures(binary, root / "fixtures", env)
    print(f"{'ASan/UBSan' if options.sanitize else '普通'} C++17 回归通过")


if __name__ == "__main__":
    main()
