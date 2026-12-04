import argparse
from hashlib import sha256
import os
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile


STAGE = Path(__file__).resolve().parent.parent
SOURCE = STAGE / "基于直接插入排序的股票成交量统计.cpp"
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


def expected_result(stocks, histories, date):
    selected = []
    for stock, history in zip(stocks, histories):
        match = next((row for row in history if row.startswith(date + ";")), None)
        if match is not None:
            selected.append((float(match.split(";")[5]), stock))

    # 用逆序对和每轮的停步条件独立计算统计值。
    right_shifts = [sum(earlier > key for earlier, _ in selected[:i])
                    for i, (key, _) in enumerate(selected)]
    kcn = sum(right_shifts) + sum(shifts < i for i, shifts in enumerate(right_shifts))
    rmn = sum(right_shifts) + 2 * max(0, len(selected) - 1)

    lines = []
    for volume, stock in sorted(selected, key=lambda record: record[0]):
        lines.extend(f"{label}: {stock.get(key, '')}" for label, key in BASIC_LABELS)
        lines.append(f"日期: {date} 成交量: {volume:.3f}")
        lines.append("----------------------------")
    lines.extend((f"总的关键字比较次数KCN为：{kcn}", f"总的记录移动次数RMN为：{rmn}"))
    return ("\n".join(lines) + "\n").encode("utf-8"), (len(selected), kcn, rmn)


def run(binary, directory, env):
    return subprocess.run([binary], cwd=directory, env=env, capture_output=True,
                          encoding="utf-8", timeout=30)


def check_output(binary, directory, date, expected, env, input_text=None):
    (directory / "input.txt").write_bytes((date + "\n" if input_text is None else input_text).encode())
    result = run(binary, directory, env)
    assert (result.returncode, result.stdout, result.stderr) == (0, "", ""), result
    actual = (directory / "result.txt").read_bytes()
    if actual != expected:
        raise AssertionError(f"{date} 输出不同。实际末两行 {actual.decode().splitlines()[-2:]}"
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
    days = {
        "20250915": (12, 19, 31),
        "20251021": (12, 23, 35),
        "20251022": (12, 39, 50),
        "20251114": (12, 28, 39),
        "20251025": (0, 0, 0),
    }
    for date, known_counts in days.items():
        expected, counts = expected_result(stocks, histories, date)
        assert counts == known_counts, (date, counts)
        if date == "20251022":
            assert expected.startswith("股票代码: demo_001\n".encode())
            assert "日期: 20251022 成交量: 206170.000\n".encode() in expected
        check_output(binary, directory, date, expected, env)
        matched, kcn, rmn = counts
        print(f"{date} 的 {matched} 条股票输出逐字节一致，KCN={kcn}，RMN={rmn}")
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

    stocks = [{"CODE": code, "英文名": f"  Equity: {code} #8  "} for code in "abcdef"]
    date = "20251022"
    histories = [
        [row(date, 7), row("20251020", 0)],
        [row("20251021", 1), row(date, 0), row("20251020", 2)],
        [row(date, "5.125"), row(date, 100), row("20251020", 2)],
        [row(date, "5.125"), row("20251020", 9)],
        [row("20251019", 3)], [],
    ]
    for name, ending in (("LF", "\n"), ("CRLF", "\r\n")):
        directory = root / name
        make_fixture(directory, stocks, histories, ending, bom=name == "CRLF")
        for query, counts in ((date, (4, 5, 9)), ("20251020", (4, 3, 6)),
                              ("20251021", (1, 0, 0)), ("20251025", (0, 0, 0))):
            expected, reference_counts = expected_result(stocks, histories, query)
            assert reference_counts == counts, reference_counts
            check_output(binary, directory, query, expected, env, f"  {query}" + (ending if name == "CRLF" else ""))

    directory = root / "empty"
    make_fixture(directory, [], [], "\n")
    check_output(binary, directory, date, expected_result([], [], date)[0], env)
    print("并列成交量、零成交量、无对应日期、空表、单条记录、LF/CRLF 和 BOM 回归通过")

    for label, diagnostic in (
        ("missing-input", "input.txt"), ("empty-input", "读取日期"),
        ("missing-stocks", "stocks.txt"), ("missing-detail", "detail/c.txt"),
        ("bad-volume", "第 2 行行情格式错误"), ("blocked-output", "result.txt"),
    ):
        directory = root / label
        make_fixture(directory, stocks, histories, "\n")
        if label != "missing-input":
            query = " \n" if label == "empty-input" else date + "\n"
            (directory / "input.txt").write_text(query, encoding="utf-8")
        if label == "missing-stocks":
            (directory / "stocks.txt").unlink()
        if label == "missing-detail":
            (directory / "detail" / "c.txt").unlink()
        if label == "bad-volume":
            (directory / "detail" / "c.txt").write_text(row(date, 1) + "\n" + row(date, "nan"),
                                                        encoding="utf-8")
        if label == "blocked-output":
            (directory / "result.txt").mkdir()
        result = run(binary, directory, env)
        assert result.returncode == 1 and not result.stdout, result
        assert diagnostic in result.stderr and len(result.stderr.splitlines()) == 1, result
    print("6 个文件读写和输入错误路径回归通过")


def main():
    parser = argparse.ArgumentParser(description="第 11 关本地回归")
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
    compiler = env.get("CXX", "c++")
    with tempfile.TemporaryDirectory(prefix="stock-insertion-") as work:
        root = Path(work)
        binary, inspector = root / "stock_insertion", root / "inspect_sort"
        for code, executable in ((SOURCE, binary), (STAGE / "tests" / "inspect_sort.cpp", inspector)):
            subprocess.run([compiler, *flags, code, "-o", executable], check=True, env=env)
        checked = run(inspector, root, env)
        assert checked.returncode == 0 and not checked.stderr, checked
        print(checked.stdout, end="")
        test_course_data(binary, source, root / "course", env)
        test_fixtures(binary, root / "fixtures", env)
    print(f"{'ASan/UBSan' if options.sanitize else '普通'} C++17 回归通过")


if __name__ == "__main__":
    main()
