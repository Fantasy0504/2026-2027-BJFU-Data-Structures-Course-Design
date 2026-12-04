import argparse
from collections import defaultdict
from hashlib import sha256
from math import fsum
import os
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile


STAGE = Path(__file__).resolve().parent.parent
SOURCE = STAGE / "基于归并排序的股票成交量统计.cpp"


def read_data(directory):
    blocks = (directory / "stocks.txt").read_text(encoding="utf-8-sig").split("\n#\n")
    stocks = [dict(line.split(":", 1) for line in block.splitlines() if line)
              for block in blocks if block.strip()]
    histories = [(directory / "detail" / f"{stock['CODE']}.txt").read_text(
        encoding="utf-8").splitlines() for stock in stocks]
    return stocks, histories


def reference_counts(records):
    if len(records) < 2:
        return 0, 0

    half = (len(records) + 1) // 2
    left_kcn, left_rmn = reference_counts(records[:half])
    right_kcn, right_rmn = reference_counts(records[half:])
    ordered = sorted(enumerate(records), key=lambda item: item[1][1])
    # 比较持续到一侧耗尽，比较次数是先耗尽的一侧末项的输出位次。
    left_end = max(rank for rank, (index, _) in enumerate(ordered, 1) if index < half)
    right_end = max(rank for rank, (index, _) in enumerate(ordered, 1) if index >= half)
    return left_kcn + right_kcn + min(left_end, right_end), left_rmn + right_rmn + len(records)


def expected_result(stocks, histories, industry):
    volumes_by_date = defaultdict(list)
    matched = source_rows = 0
    for stock, history in zip(stocks, histories):
        if stock.get("行业编码") != industry:
            continue
        matched += 1
        for row in history:
            if row:
                fields = row.split(";")
                volumes_by_date[fields[0]].append(float(fields[5]))
                source_rows += 1
    totals = [(date, fsum(volumes)) for date, volumes in volumes_by_date.items()]
    kcn, rmn = reference_counts(totals)
    lines = [f"总的关键字比较次数KCN为：{kcn}", f"总的记录移动次数RMN为：{rmn}"]
    lines.extend(f"{date} {volume:.3f}" for date, volume in sorted(totals, key=lambda row: row[1]))
    return ("\n".join(lines) + "\n").encode("utf-8"), (matched, source_rows, len(totals), kcn, rmn)


def run(binary, directory, env):
    return subprocess.run([binary], cwd=directory, env=env, capture_output=True,
                          encoding="utf-8", timeout=30)


def check_output(binary, directory, inputs, expected, env):
    (directory / "input.txt").write_bytes(inputs.encode("utf-8"))
    result = run(binary, directory, env)
    assert (result.returncode, result.stdout, result.stderr) == (0, "", ""), result
    actual = (directory / "result.txt").read_bytes()
    if actual != expected:
        raise AssertionError(f"{inputs.strip()} 输出不同。实际前四行 {actual.decode().splitlines()[:4]}"
                             f"，期望前四行 {expected.decode().splitlines()[:4]}")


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
        "C36": (3, 135, 45, 191, 251),
        "C32": (3, 135, 45, 188, 251),
        "C40": (3, 135, 45, 197, 251),
        "I65": (3, 135, 45, 192, 251),
        "C3": (0, 0, 0, 0, 0),
    }
    endpoints = {
        "C36": ("20251104 2571382.000", "20251105 5224671.000"),
        "C32": ("20250922 1832218.000", "20250929 4701330.000"),
        "C40": ("20250919 1699601.000", "20250917 4084250.000"),
    }
    for industry, known in cases.items():
        expected, counts = expected_result(stocks, histories, industry)
        assert counts == known, (industry, counts)
        if industry in endpoints:
            lines = expected.decode("utf-8").splitlines()
            assert (lines[2], lines[-1]) == endpoints[industry]
        check_output(binary, directory, f"{industry}\n", expected, env)
        matched, rows, days, kcn, rmn = counts
        print(f"{industry} 的 {matched} 支股票、{rows} 条行情汇总为 {days} 日，"
              f"输出逐字节吻合，KCN={kcn}，RMN={rmn}")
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

    stocks = [{"CODE": code, "行业编码": group, "机构名称": f"Equity: {code} #8"}
              for code, group in zip("abcd", ["C36", "C36", "C3", "A03"])]
    histories = [
        [row("20251022", "1.25"), row("20251017", "4.5"),
         row("20251022", "0.25"), row("20251016", 0)],
        [row("20251021", "1.5"), row("20251022", "1.5"),
         row("20251017", "0.5"), row("20251020", 3), row("20251016", "-0.0")],
        [row("20251022", "10.25")], [],
    ]
    cases = {"C36": (2, 9, 5, 7, 12), "C3": (1, 1, 1, 0, 0),
             "A03": (1, 0, 0, 0, 0), "c36": (0, 0, 0, 0, 0)}
    for name, ending in (("LF", "\n"), ("CRLF", "\r\n")):
        directory = root / name
        make_fixture(directory, stocks, histories, ending, bom=name == "CRLF")
        for industry, known in cases.items():
            expected, counts = expected_result(stocks, histories, industry)
            assert counts == known, (industry, counts)
            if industry == "C36":
                assert expected.decode("utf-8").splitlines()[2:] == [
                    "20251016 0.000", "20251021 1.500", "20251022 3.000",
                    "20251020 3.000", "20251017 5.000",
                ]
            check_output(binary, directory, f"  {industry}" + (ending if name == "CRLF" else ""),
                         expected, env)
    directory = root / "empty"
    make_fixture(directory, [], [], "\n")
    check_output(binary, directory, "C36\n", expected_result([], [], "C36")[0], env)
    print("多股和重复日期累加、零和小数成交量、稳定同量排序、空表、LF/CRLF 和 BOM 回归通过")

    for case, diagnostic in (
        ("missing-input", "input.txt"), ("empty-input", "读取行业编码"),
        ("missing-stocks", "stocks.txt"), ("missing-detail", "detail/b.txt"),
        ("bad-volume", "第 2 行行情格式错误"), ("total-overflow", "行业成交量汇总超出范围"),
        ("blocked-output", "result.txt"),
    ):
        directory = root / case
        make_fixture(directory, stocks, histories, "\n")
        if case != "missing-input":
            text = " \n" if case == "empty-input" else "C36\n"
            (directory / "input.txt").write_text(text, encoding="utf-8")
        if case == "missing-stocks":
            (directory / "stocks.txt").unlink()
        if case == "missing-detail":
            (directory / "detail" / "b.txt").unlink()
        if case == "bad-volume":
            (directory / "detail" / "b.txt").write_text(
                row("20251022", 1) + "\n" + row("20251022", "nan"), encoding="utf-8")
        if case == "total-overflow":
            (directory / "detail" / "b.txt").write_text(
                (row("20251022", "1e308") + "\n") * 2, encoding="utf-8")
        if case == "blocked-output":
            (directory / "result.txt").mkdir()
        result = run(binary, directory, env)
        assert result.returncode == 1 and not result.stdout, result
        assert diagnostic in result.stderr and len(result.stderr.splitlines()) == 1, result
    print("7 个文件、输入和数值错误路径回归通过")


def main():
    parser = argparse.ArgumentParser(description="第 14 关本地回归")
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
    with tempfile.TemporaryDirectory(prefix="stock-merge-sort-") as work:
        root = Path(work)
        binary, inspector = root / "stock_merge_sort", root / "inspect_merge"
        for code, executable in ((SOURCE, binary), (STAGE / "tests" / "inspect_merge.cpp", inspector)):
            subprocess.run([env.get("CXX", "c++"), *flags, code, "-o", executable], check=True, env=env)
        checked = run(inspector, root, env)
        assert checked.returncode == 0 and not checked.stderr, checked
        print(checked.stdout, end="")
        test_course_data(binary, source, root / "course", env)
        test_fixtures(binary, root / "fixtures", env)
    print(f"{'ASan/UBSan' if options.sanitize else '普通'} C++17 回归通过")


if __name__ == "__main__":
    main()
