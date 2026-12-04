import argparse
from hashlib import sha256
import os
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile


STAGE = Path(__file__).resolve().parent.parent
SOURCE = STAGE / "基于堆排序的股票成交量统计.cpp"
BASIC_LABELS = (
    ("股票代码", "CODE"), ("股票简称", "股票简称"), ("行业编码", "行业编码"),
    ("一级门类", "行业大类"), ("二级门类", "行业二级类"), ("公司全称", "机构名称"),
)


def read_data(directory):
    blocks = (directory / "stocks.txt").read_text(encoding="utf-8-sig").split("\n#\n")
    stocks = [dict(line.split(":", 1) for line in block.splitlines() if line)
              for block in blocks if block.strip()]
    histories = [(directory / "detail" / f"{stock['CODE']}.txt").read_text(
        encoding="utf-8").splitlines() for stock in stocks]
    return stocks, histories


def reference_top3(records):
    heap = records.copy()
    comparisons = moves = 0

    def sift(root):
        nonlocal comparisons, moves
        # 用零起始交换模拟下沉。实际填洞每下降一级只上移一条记录。
        moves += 2
        while (left := 2 * root + 1) < len(heap):
            child = left
            right = left + 1
            if right < len(heap):
                comparisons += 1
                if heap[right][0] > heap[left][0]:
                    child = right
            comparisons += 1
            if heap[root][0] >= heap[child][0]:
                break
            heap[root], heap[child] = heap[child], heap[root]
            moves += 1
            root = child

    for root in reversed(range(len(heap) // 2)):
        sift(root)
    result = []
    for _ in range(min(3, len(records))):
        result.append(heap[0])
        last = heap.pop()
        if heap:
            heap[0] = last
            sift(0)
    return result, comparisons, moves


def expected_result(stocks, histories, industry, date):
    selected = []
    for stock, history in zip(stocks, histories):
        if stock.get("行业编码") != industry:
            continue
        row = next((row for row in history if row.startswith(date + ";")), None)
        if row is not None:
            selected.append((float(row.split(";")[5]), stock))

    ordered, kcn, rmn = reference_top3(selected)
    assert [vol for vol, _ in ordered] == sorted((vol for vol, _ in selected), reverse=True)[:3]
    lines = []
    for volume, stock in ordered:
        lines.extend(f"{label}: {stock.get(field, '')}" for label, field in BASIC_LABELS)
        lines.append(f"日期: {date} 成交量: {int(volume)}")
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


def output_codes(data):
    return [line.split(": ", 1)[1] for line in data.decode("utf-8").splitlines()
            if line.startswith("股票代码: ")]


def test_course_data(binary, source, directory, env):
    before = hashes(source)
    directory.mkdir()
    shutil.copyfile(source / "stocks.txt", directory / "stocks.txt")
    shutil.copytree(source / "detail", directory / "detail")
    stocks, histories = read_data(directory)
    assert (len(stocks), sum(map(len, histories))) == (12, 540)
    cases = {
        ("C32", "20251022"): (3, 3, 7),
        ("C36", "20251022"): (3, 3, 7),
        ("C36", "20250915"): (3, 3, 8),
        ("I65", "20251021"): (3, 3, 7),
        ("C40", "20251114"): (3, 3, 8),
        ("C32", "20251025"): (0, 0, 0),
        ("C3", "20251022"): (0, 0, 0),
    }
    samples = {
        "C32": ["demo_005", "demo_006", "demo_004"],
        "C36": ["demo_009", "demo_007", "demo_008"],
    }
    for (industry, date), known in cases.items():
        expected, counts = expected_result(stocks, histories, industry, date)
        assert counts == known, (industry, date, counts)
        if date == "20251022" and industry in samples:
            assert output_codes(expected) == samples[industry]
        check_output(binary, directory, f"{industry}\n{date}\n", expected, env)
        matched, kcn, rmn = counts
        print(f"{industry} {date} 匹配 {matched} 支，输出 {min(matched, 3)} 支逐字节吻合，KCN={kcn}，RMN={rmn}")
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
              for code, group in zip("abcdefg", ["C32"] * 5 + ["C3", "C32"])]
    date = "20251022"
    histories = [
        [row(date, "7.25"), row("20251020", 0)],
        [row("20251021", "-0.0"), row(date, 0), row("20251020", "5.125")],
        [row(date, "5.875"), row(date, 100), row("20251020", "5.875")],
        [row(date, "5.875"), row("20251020", 9)],
        [row(date, "5.875")], [row(date, "999.125")], [],
    ]
    cases = [
        ("C32", date, (5, 9, 12), list("aed")),
        ("C32", "20251020", (4, 7, 15), list("dcb")),
        ("C32", "20251021", (1, 0, 0), ["b"]),
        ("C3", date, (1, 0, 0), ["f"]),
        ("C32", "20251025", (0, 0, 0), []),
    ]
    for name, ending in (("LF", "\n"), ("CRLF", "\r\n")):
        directory = root / name
        make_fixture(directory, stocks, histories, ending, bom=name == "CRLF")
        for industry, day, known, codes in cases:
            expected, counts = expected_result(stocks, histories, industry, day)
            assert counts == known and output_codes(expected) == codes, (industry, day, counts)
            check_output(binary, directory, f"  {industry}\t{day}" + (ending if name == "CRLF" else ""),
                         expected, env)
    directory = root / "empty"
    make_fixture(directory, [], [], "\n")
    check_output(binary, directory, f"C32 {date}\n", expected_result([], [], "C32", date)[0], env)
    print("行业编码精确匹配、同量顺序、小数和零成交量、空表、LF/CRLF 和 BOM 回归通过")

    for case, diagnostic in (
        ("missing-input", "input.txt"), ("missing-date", "读取行业编码和日期"),
        ("missing-stocks", "stocks.txt"), ("missing-detail", "detail/c.txt"),
        ("bad-volume", "第 2 行行情格式错误"), ("blocked-output", "result.txt"),
    ):
        directory = root / case
        make_fixture(directory, stocks, histories, "\n")
        if case != "missing-input":
            text = "C32\n" if case == "missing-date" else f"C32 {date}\n"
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
    parser = argparse.ArgumentParser(description="第 13 关本地回归")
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
    with tempfile.TemporaryDirectory(prefix="stock-heap-sort-") as work:
        root = Path(work)
        binary, inspector = root / "stock_heap_sort", root / "inspect_heap"
        for code, executable in ((SOURCE, binary), (STAGE / "tests" / "inspect_heap.cpp", inspector)):
            subprocess.run([env.get("CXX", "c++"), *flags, code, "-o", executable], check=True, env=env)
        checked = run(inspector, root, env)
        assert checked.returncode == 0 and not checked.stderr, checked
        print(checked.stdout, end="")
        test_course_data(binary, source, root / "course", env)
        test_fixtures(binary, root / "fixtures", env)
    print(f"{'ASan/UBSan' if options.sanitize else '普通'} C++17 回归通过")


if __name__ == "__main__":
    main()
