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
NOT_FOUND = "修改失败\n".encode("utf-8")


def read_records(path):
    records, current = [], {}
    for line in path.read_text(encoding="utf-8").split("\n"):
        if line == "#":
            assert current, path
            records.append(current)
            current = {}
        elif line:
            key, value = line.split(":", 1)
            assert key not in current, (path, key)
            current[key] = value
    if current:
        records.append(current)
    return records


def expected_print(record, days):
    lines = [f"{label}: {record.get(key, '')}" for label, key in BASIC_LABELS]
    for day in days:
        values = day.split(";")
        assert len(values) == len(DETAIL_LABELS), day
        for index in (1, 2, 3, 4, 5, 6, 9):
            values[index] = f"{float(values[index]):.3f}"
        lines.append(" ".join(f"{label}: {value}" for label, value in zip(DETAIL_LABELS, values)))
    return ("\n".join(lines) + "\n").encode("utf-8")


def source_hashes(directory):
    paths = [directory / "stocks.txt", *sorted((directory / "detail").glob("*.txt"))]
    return {path.relative_to(directory): hashlib.sha256(path.read_bytes()).hexdigest() for path in paths}


def run(arguments, directory, env):
    return subprocess.run(arguments, cwd=directory, env=env, capture_output=True, encoding="utf-8")


def verify_inventory(inspector, directory, filename, expected, env):
    result = run([inspector, filename, "detail"], directory, env)
    assert result.returncode == 0 and not result.stderr, result
    counts = [line.split("\t") for line in result.stdout.splitlines()]
    actual = [(code, int(count)) for code, count in counts]
    assert actual == expected, f"{filename}: 股票代码、顺序或行情数量有差异"
    return len(actual), sum(count for _, count in actual)


def write_input(directory, name, company, eol="\n", final="\n"):
    (directory / "input.txt").write_bytes((name + eol + company + final).encode("utf-8"))


def check_result(binary, directory, expected, env):
    result = run([binary], directory, env)
    assert (result.returncode, result.stdout, result.stderr) == (0, "", ""), result
    assert (directory / "result.txt").read_bytes() == expected, f"{directory.name}: result.txt 内容有差异"


def check_error(binary, directory, diagnostic, env):
    result = run([binary], directory, env)
    assert result.returncode == 1 and not result.stdout, result
    assert diagnostic in result.stderr and len(result.stderr.splitlines()) == 1, result
    print(f"{directory.name} 错误路径通过（{result.stderr.strip()}）")


def check_heap(inspector, directory, expected_exit, env):
    result = run([inspector, "--heap", str(expected_exit)], directory, env)
    assert result.returncode == 0 and "heap stable:" in result.stdout, result
    assert "Sanitizer" not in result.stderr and "runtime error:" not in result.stderr, result
    print(f"{directory.name} {result.stdout.strip()}")


def test_original(binary, inspector, source, directory, env, sanitize):
    before = source_hashes(source)
    directory.mkdir()
    shutil.copyfile(source / "stocks.txt", directory / "stocks.txt")
    shutil.copytree(source / "detail", directory / "detail")
    assert source_hashes(directory) == before

    data = read_records(directory / "stocks.txt")
    rows = {}
    for record in data:
        code = record["CODE"]
        path = directory / "detail" / f"{code}.txt"
        rows[code] = [line for line in path.read_text(encoding="utf-8").splitlines() if line]
    counts = [(record["CODE"], len(rows[record["CODE"]])) for record in data]
    assert verify_inventory(inspector, directory, "stocks.txt", counts, env) == (12, 540)
    assert len(rows) == 12
    print("原始数据 12 支股票、540 条行情")

    write_input(directory, "不存在的简称", "示例机构股份有限公司")
    check_result(binary, directory, NOT_FOUND, env)
    saved_file = directory / "new_stocks.txt"
    assert not saved_file.exists()

    public = next(index for index, record in enumerate(data) if record["CODE"] == "demo_005")
    cases = (
        (0, "  新企业: Research and Design #1  "),
        (len(data) // 2, "验收公司: 中间记录"),
        (len(data) - 1, "验收公司: 末位记录"),
        (public, "样例新能源股份有限公司"),
    )
    for index, company in cases:
        old = data[index]
        assert old["机构名称"] != company
        updated = {**old, "机构名称": company}
        write_input(directory, old["股票简称"], company)
        check_result(binary, directory, expected_print(updated, rows[old["CODE"]]), env)
        expected = data.copy()
        expected[index] = updated
        assert read_records(saved_file) == expected, "保存的字段或顺序有差异"
        assert verify_inventory(inspector, directory, saved_file.name, counts, env) == (12, 540)
        print(f"第 {index + 1} 支 {old['股票简称']}（{len(rows[old['CODE']])} 条行情）"
              "输出逐字节吻合，重读核对仅机构名称改变")

    saved = saved_file.read_bytes()
    write_input(directory, "不存在的 股票: #9", "无影响公司")
    check_result(binary, directory, NOT_FOUND, env)
    assert saved_file.read_bytes() == saved
    print("未命中返回修改失败，既有保存文件保持原内容")
    if sanitize:
        write_input(directory, data[0]["股票简称"], cases[0][1])
        check_heap(inspector, directory, 0, env)
    assert source_hashes(directory) == source_hashes(source) == before
    print("原始及副本的 stocks.txt、12 个行情文件 SHA-256 前后一致")


def make_fixture(directory, records, days, eol="\n"):
    directory.mkdir()
    detail_dir = directory / "detail"
    detail_dir.mkdir()
    blocks = [eol.join(f"{key}:{value}" for key, value in record.items()) for record in records]
    (directory / "stocks.txt").write_bytes((eol + "#" + eol).join(blocks).encode("utf-8"))
    for code, rows in days.items():
        (detail_dir / f"{code}.txt").write_bytes(eol.join(rows).encode("utf-8"))


def test_fixtures(binary, inspector, root, env, sanitize):
    keep = {"CODE": "first", "股票简称": "首项", "机构名称": "保持: First #1"}
    target = {"英文名": "Lab: Research and Design", "CODE": "last", "股票简称": " 待改 股票:二  ",
              "机构名称": "原公司", "上市日期": "2008-08-28 00:00:00", "经营范围": "研发 #5: 设计"}
    days = ["20261124;1.25;1.5;2;1;135792468;9876543210.5; 01.50% ;+2.500%;-0.125",
            "20261123;2;1.625;2.5;1;0;5e2;;-01.00%;0"]
    rows = {"first": [], "last": days}
    for label, eol in (("LF", "\n"), ("CRLF", "\r\n")):
        directory = root / label
        company = "  研发中心: Example #8  "
        make_fixture(directory, [keep, target], rows, eol)
        write_input(directory, target["股票简称"], company, eol=eol, final="" if label == "LF" else eol)
        updated = {**target, "机构名称": company}
        check_result(binary, directory, expected_print(updated, days), env)
        expected = [{key: record.get(key, "") for _, key in BASIC_LABELS} for record in (keep, updated)]
        assert read_records(directory / "new_stocks.txt") == expected
        assert verify_inventory(inspector, directory, "new_stocks.txt", [("first", 0), ("last", 2)], env) == (2, 2)
        print(f"{label} 保留两行输入中的空格与冒号，末条无分隔符和换行可读取")

    singleton = root / "singleton"
    make_fixture(singleton, [keep], {"first": []})
    write_input(singleton, "首项", "")
    check_result(binary, singleton, expected_print({**keep, "机构名称": ""}, []), env)
    assert read_records(singleton / "new_stocks.txt")[0]["机构名称"] == ""
    print("单元素表的一行空白新名称与缺少第二行可区分")

    empty = root / "empty"
    make_fixture(empty, [], {})
    write_input(empty, "首项", "新公司")
    check_result(binary, empty, NOT_FOUND, env)
    assert not (empty / "new_stocks.txt").exists()

    failures = (
        ("missing-input", "input.txt"), ("missing-second-line", "两行"),
        ("missing-stocks", "stocks.txt"), ("missing-detail", "last.txt"),
        ("read-detail", "读取行情文件失败"), ("malformed-detail", "第 2 行行情格式错误"),
        ("blocked-result", "result.txt"), ("blocked-save", "new_stocks.txt"),
    )
    for case, diagnostic in failures:
        directory = root / case
        make_fixture(directory, [keep, target], rows)
        write_input(directory, target["股票简称"], "新公司")
        path = directory / "detail" / "last.txt"
        if case in ("missing-input", "missing-stocks"):
            (directory / diagnostic).unlink()
        elif case == "missing-second-line":
            (directory / "input.txt").write_text(target["股票简称"] + "\n", encoding="utf-8")
        elif case in ("missing-detail", "read-detail"):
            path.unlink()
            if case == "read-detail":
                path.mkdir()
        elif case == "malformed-detail":
            path.write_text("\n".join([days[0], days[1] + ";"]), encoding="utf-8")
        else:
            (directory / diagnostic).mkdir()
        check_error(binary, directory, diagnostic, env)
        if case.startswith("blocked-"):
            if sanitize:
                check_heap(inspector, directory, 1, env)
        else:
            assert not (directory / "result.txt").exists() and not (directory / "new_stocks.txt").exists()

    over_capacity = root / "over-capacity"
    make_fixture(over_capacity, [keep] * 5001, {"first": []})
    write_input(over_capacity, "首项", "新公司")
    check_error(binary, over_capacity, "5000", env)


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("data_dir", type=Path, help="包含 stocks.txt 和 detail 的原始数据目录")
    parser.add_argument("--compiler", default="c++", help="用于测试的 C++ 编译器")
    parser.add_argument("--sanitize", action="store_true", help="启用 ASan/UBSan 和活跃堆内存检查")
    args = parser.parse_args()
    flags = ["-std=c++17", "-Wall", "-Wextra", "-Wpedantic", "-Wconversion", "-Wshadow", "-Werror"]
    inspector_flags = []
    env = os.environ.copy()
    if args.sanitize:
        flags += ["-g", "-O1", "-fsanitize=address,undefined", "-fno-omit-frame-pointer",
                  "-fno-sanitize-recover=all"]
        inspector_flags = ["-DMODIFY_TEST_ASAN"]
        asan_options = "detect_leaks=0:exitcode=99" if sys.platform == "darwin" else "exitcode=99"
        env.setdefault("ASAN_OPTIONS", asan_options)
        env.setdefault("UBSAN_OPTIONS", "halt_on_error=1")

    with tempfile.TemporaryDirectory(prefix="stock-modify-test-") as temp:
        root = Path(temp)
        binary, inspector = root / "stock_modify", root / "inspect_modify"
        subprocess.run([args.compiler, *flags, STAGE / "股票基本信息的修改.cpp", "-o", binary], check=True)
        subprocess.run([args.compiler, *flags, *inspector_flags, STAGE / "tests/inspect_modify.cpp",
                        "-o", inspector], check=True)
        print("C++17 -Werror 编译通过" + ("（ASan/UBSan 构建）" if args.sanitize else "（普通构建）"))
        unit = run([inspector], root, env)
        assert unit.returncode == 0 and not unit.stderr, unit
        print(unit.stdout.strip())
        test_original(binary, inspector, args.data_dir.resolve(), root / "original", env, args.sanitize)
        test_fixtures(binary, inspector, root, env, args.sanitize)
        print("全部修改测试通过")


if __name__ == "__main__":
    main()
