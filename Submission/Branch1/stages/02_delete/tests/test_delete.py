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


def read_records(path):
    records = []
    record = {}
    for line in path.read_text(encoding="utf-8").splitlines():
        if line == "#":
            assert record, f"{path}: unexpected empty record"
            records.append(record)
            record = {}
        elif line:
            name, value = line.split(":", 1)
            assert name not in record, f"{path}: repeated field {name!r}"
            record[name] = value
    if record:
        records.append(record)
    return records


def expected_print(record, rows):
    lines = [f"{label}: {record.get(field, '')}" for label, field in BASIC_LABELS]
    for row in rows:
        fields = row.split(";")
        assert len(fields) == len(DETAIL_LABELS), row
        for index in (1, 2, 3, 4, 5, 6, 9):
            fields[index] = f"{float(fields[index]):.3f}"
        lines.append(" ".join(f"{label}: {value}" for label, value in zip(DETAIL_LABELS, fields)))
    return ("\n".join(lines) + "\n").encode("utf-8")


def source_hashes(directory):
    paths = [directory / "stocks.txt", *sorted((directory / "detail").glob("*.txt"))]
    return {path.relative_to(directory): hashlib.sha256(path.read_bytes()).hexdigest() for path in paths}


def run(arguments, directory, env):
    return subprocess.run(arguments, cwd=directory, env=env, capture_output=True, encoding="utf-8")


def require_clean_success(result):
    assert result.returncode == 0 and not result.stderr, result


def inspect(inspector, directory, filename, expected, env):
    result = run([inspector, filename, "detail"], directory, env)
    require_clean_success(result)
    actual = [(code, int(count)) for code, count in (line.split("\t") for line in result.stdout.splitlines())]
    assert actual == expected, f"{filename}: 股票代码、顺序或行情条数有差异"
    return len(actual), sum(count for _, count in actual)


def write_input(directory, name, ending="\n"):
    (directory / "input.txt").write_bytes((name + ending).encode("utf-8"))


def check_delete(binary, directory, expected_result, env):
    result = run([binary], directory, env)
    require_clean_success(result)
    assert not result.stdout, result
    assert (directory / "result.txt").read_bytes() == expected_result, f"{directory.name}: result.txt 内容有差异"
    assert not (directory / "new_detail").exists(), directory


def check_error(binary, directory, diagnostic, env):
    result = run([binary], directory, env)
    assert result.returncode == 1 and not result.stdout, result
    assert diagnostic in result.stderr and len(result.stderr.splitlines()) == 1, result
    assert not (directory / "new_detail").exists(), directory
    print(f"{directory.name} 错误路径通过（{result.stderr.strip()}）")


def check_heap(inspector, directory, expected_exit, env):
    result = run([inspector, "--heap", str(expected_exit)], directory, env)
    assert result.returncode == 0 and result.stdout.strip(), result
    assert "Sanitizer" not in result.stderr and "runtime error:" not in result.stderr, result
    print(f"{directory.name} {result.stdout.strip()}")


def test_original(binary, inspector, data_dir, directory, env, sanitize):
    before = source_hashes(data_dir)
    directory.mkdir()
    shutil.copyfile(data_dir / "stocks.txt", directory / "stocks.txt")
    shutil.copytree(data_dir / "detail", directory / "detail")
    assert source_hashes(directory) == before, "临时副本与原始数据有差异"

    records = read_records(directory / "stocks.txt")
    details = {}
    for record in records:
        code = record["CODE"]
        rows = (directory / "detail" / f"{code}.txt").read_text(encoding="utf-8").splitlines()
        details[code] = [row for row in rows if row]
    original_counts = [(record["CODE"], len(details[record["CODE"]])) for record in records]
    assert inspect(inspector, directory, "stocks.txt", original_counts, env) == (12, 540)
    assert len(details) == 12
    print("原始数据核验通过（12 支股票，540 条行情）")

    write_input(directory, "不存在的股票: 待验收")
    check_delete(binary, directory, "删除失败\n".encode("utf-8"), env)
    assert not (directory / "new_stocks.txt").exists()
    print("删除不存在的股票返回删除失败，未生成 new_stocks.txt")

    assert records[0]["股票简称"] == "样例星桥"
    assert records[-1]["股票简称"] == "样例浮舟"
    cases = (0, len(records) // 2, len(records) - 1)
    for index in cases:
        removed = records[index]
        removed_rows = details[removed["CODE"]]
        write_input(directory, removed["股票简称"])
        check_delete(binary, directory, expected_print(removed, removed_rows), env)
        remainder = records[:index] + records[index + 1:]
        assert read_records(directory / "new_stocks.txt") == remainder, "保存的股票字段或顺序有差异"
        expected_counts = original_counts[:index] + original_counts[index + 1:]
        assert inspect(inspector, directory, "new_stocks.txt", expected_counts, env) == (
            11, 540 - len(removed_rows)
        )
        print(f"删除第 {index + 1} 支 {removed['股票简称']}，移除 {len(removed_rows)} 条行情，"
              f"剩余 11 支及 {540 - len(removed_rows):,} 条行情，输出和保存内容通过")

    saved = (directory / "new_stocks.txt").read_bytes()
    write_input(directory, "不存在的股票: 待验收")
    check_delete(binary, directory, "删除失败\n".encode("utf-8"), env)
    assert (directory / "new_stocks.txt").read_bytes() == saved, "查找失败后改动了已有保存文件"
    if sanitize:
        write_input(directory, records[0]["股票简称"])
        check_heap(inspector, directory, 0, env)
    assert source_hashes(directory) == before, "临时副本中的输入数据被改动"
    assert source_hashes(data_dir) == before, "原始数据被改动"
    print("原始 stocks.txt 和 12 个 detail 文件 SHA-256 测试前后一致")


def make_fixture(directory, records, details, eol="\n"):
    directory.mkdir()
    (directory / "detail").mkdir()
    blocks = [eol.join(f"{field}:{value}" for field, value in record.items()) for record in records]
    (directory / "stocks.txt").write_bytes((eol + "#" + eol).join(blocks).encode("utf-8"))
    for code, rows in details.items():
        (directory / "detail" / f"{code}.txt").write_bytes(eol.join(rows).encode("utf-8"))


def test_fixtures(binary, inspector, root, env, sanitize):
    keep = {"CODE": "first", "城市": "上海 市", "股票简称": "保留 一", "经营范围": "研发:技术 #7"}
    target = {"英文名": "Lab: Design and Research", "CODE": "last", "股票简称": "待删 股票:二  ",
              "上市日期": "2008-08-28 00:00:00", "网址": "https://example.test:8080/path"}
    days = ["20261010;1.25;1.5;2;1;135792468;9876543210.5; 01.50% ;+2.500%;-0.125",
            "20261009;2;1.625;2.5;1;0;5e2;;-01.00%;0"]
    day_rows = {"first": days[:1], "last": days}
    for label, eol in (("LF", "\n"), ("CRLF", "\r\n")):
        directory = root / label
        make_fixture(directory, [keep, target], day_rows, eol)
        write_input(directory, target["股票简称"], eol if label == "CRLF" else "")
        check_delete(binary, directory, expected_print(target, days), env)
        expected_fields = {field: keep.get(field, "") for _, field in BASIC_LABELS}
        assert read_records(directory / "new_stocks.txt") == [expected_fields]
        assert inspect(inspector, directory, "new_stocks.txt", [("first", 1)], env) == (1, 1)
        print(f"{label} 正确保留空格和冒号，成功读取无尾部分隔符与换行的记录")

    directory = root / "singleton"
    make_fixture(directory, [target], {"last": days})
    write_input(directory, target["股票简称"])
    check_delete(binary, directory, expected_print(target, days), env)
    assert (directory / "new_stocks.txt").read_bytes() == b""
    assert inspect(inspector, directory, "new_stocks.txt", [], env) == (0, 0)
    print("删除独苗后保存空顺序表，且可重新读取")

    directory = root / "empty"
    make_fixture(directory, [], {})
    write_input(directory, target["股票简称"])
    check_delete(binary, directory, "删除失败\n".encode("utf-8"), env)
    assert not (directory / "new_stocks.txt").exists()
    print("空顺序表删除失败，未生成 new_stocks.txt")

    failures = (
        ("missing-input", "input.txt"), ("missing-stocks", "stocks.txt"),
        ("missing-detail", "last.txt"), ("read-detail", "last.txt"),
        ("malformed-detail", "last.txt"), ("blocked-result", "result.txt"),
        ("blocked-save", "new_stocks.txt"),
    )
    for case, diagnostic in failures:
        directory = root / case
        make_fixture(directory, [keep, target], day_rows)
        write_input(directory, target["股票简称"])
        detail_path = directory / "detail" / "last.txt"
        if case in ("missing-input", "missing-stocks"):
            (directory / diagnostic).unlink()
        elif case in ("missing-detail", "read-detail"):
            detail_path.unlink()
            if case == "read-detail":
                detail_path.mkdir()
        elif case == "malformed-detail":
            detail_path.write_text("\n".join([days[0], days[1] + ";"]), encoding="utf-8")
        else:
            (directory / diagnostic).mkdir()
        check_error(binary, directory, diagnostic, env)
        if not case.startswith("blocked-"):
            assert not (directory / "result.txt").exists() and not (directory / "new_stocks.txt").exists()
        elif sanitize:
            check_heap(inspector, directory, 1, env)

    directory = root / "over-capacity"
    make_fixture(directory, [keep] * 5001, {"first": []})
    write_input(directory, keep["股票简称"])
    check_error(binary, directory, "5000", env)


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("data_dir", type=Path, help="包含 stocks.txt 和 detail 的原始数据目录")
    parser.add_argument("--compiler", default="c++", help="用于测试的 C++ 编译器")
    parser.add_argument("--sanitize", action="store_true", help="启用地址、未定义行为及活跃堆内存检查")
    args = parser.parse_args()
    flags = ["-std=c++17", "-Wall", "-Wextra", "-Wpedantic", "-Wconversion", "-Wshadow", "-Werror"]
    inspector_flags = []
    env = os.environ.copy()
    if args.sanitize:
        flags += ["-g", "-O1", "-fsanitize=address,undefined", "-fno-omit-frame-pointer",
                  "-fno-sanitize-recover=all"]
        inspector_flags.append("-DDELETE_TEST_ASAN")
        asan_options = "detect_leaks=0:exitcode=99" if sys.platform == "darwin" else "exitcode=99"
        env.setdefault("ASAN_OPTIONS", asan_options)
        env.setdefault("UBSAN_OPTIONS", "halt_on_error=1")

    with tempfile.TemporaryDirectory(prefix="stock-delete-test-") as temp:
        root = Path(temp)
        binary = root / "stock_delete"
        inspector = root / "inspect_delete"
        subprocess.run([args.compiler, *flags, STAGE / "股票基本信息的删除.cpp", "-o", binary], check=True)
        subprocess.run([args.compiler, *flags, *inspector_flags, STAGE / "tests/inspect_delete.cpp",
                        "-o", inspector], check=True)
        print("C++17 -Werror 编译通过" + ("（ASan/UBSan 构建）" if args.sanitize else "（普通构建）"))
        units = run([inspector], root, env)
        require_clean_success(units)
        print(units.stdout.strip())
        test_original(binary, inspector, args.data_dir.resolve(), root / "original", env, args.sanitize)
        test_fixtures(binary, inspector, root, env, args.sanitize)
        print("全部删除测试通过")


if __name__ == "__main__":
    main()
