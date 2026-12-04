import argparse
from pathlib import Path
import shutil
import subprocess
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


def expected_output(record, rows):
    lines = [f"{label}: {record.get(key, '')}" for label, key in BASIC_LABELS]
    for row in rows:
        values = row.split(";")
        for i in (1, 2, 3, 4, 5, 6, 9):
            values[i] = f"{float(values[i]):.3f}"
        lines.append(" ".join(f"{key}: {value}" for key, value in zip(DETAIL_LABELS, values)))
    return ("\n".join(lines) + "\n").encode("utf-8")


def make_fixture(directory, records, detail_rows, eol="\n"):
    directory.mkdir()
    detail = directory / "detail"
    detail.mkdir()
    blocks = [eol.join(f"{field}:{value}" for field, value in record.items()) for record in records]
    (directory / "stocks.txt").write_bytes((eol + "#" + eol).join(blocks).encode("utf-8"))
    for code, rows in detail_rows.items():
        (detail / f"{code}.txt").write_bytes(eol.join(rows).encode("utf-8"))


def run_query(binary, directory, pos):
    (directory / "input.txt").write_text(f"{pos}\n", encoding="utf-8")
    return subprocess.run([binary], cwd=directory, capture_output=True, encoding="utf-8")


def check_output(binary, directory, pos, expected):
    result = run_query(binary, directory, pos)
    assert (result.returncode, result.stdout, result.stderr) == (0, "", ""), result
    output = (directory / "result.txt").read_bytes()
    assert output == expected, f"{directory.name} pos={pos} 输出与预期不同"


def check_error(binary, directory, diagnostic):
    result = run_query(binary, directory, 1)
    assert result.returncode == 1 and not result.stdout, result
    assert diagnostic in result.stderr and len(result.stderr.splitlines()) == 1, result
    assert not (directory / "result.txt").is_file(), directory
    print(result.stderr.strip())


def test_original(binary, inspector, data_dir, directory):
    directory.mkdir()
    shutil.copyfile(data_dir / "stocks.txt", directory / "stocks.txt")
    shutil.copytree(data_dir / "detail", directory / "detail")

    basic_text = (directory / "stocks.txt").read_text(encoding="utf-8")
    records = [dict(line.split(":", 1) for line in block.splitlines())
               for block in basic_text.split("\n#\n") if block.strip()]
    all_rows = []
    for record in records:
        path = directory / "detail" / f'{record["CODE"]}.txt'
        all_rows.append(path.read_text(encoding="utf-8").splitlines())

    inspected = subprocess.run([inspector], cwd=directory, capture_output=True, encoding="utf-8")
    assert inspected.returncode == 0 and not inspected.stderr, inspected
    counts = inspected.stdout.splitlines()
    assert counts[0] == "12\t540", counts[0]
    assert counts[1:] == [f'{record["CODE"]}\t{len(rows)}' for record, rows in zip(records, all_rows)]
    print("合成数据 12 支股票、540 条行情，股票顺序和各自的行情条数一致")

    cases = (
        (1, "demo_001", "样例星桥", "Demo Starbridge", 45),
        (12, "demo_012", "样例浮舟", "Demo Sundrift", 45),
    )
    for pos, code, name, english_name, count in cases:
        record, rows = records[pos - 1], all_rows[pos - 1]
        assert (record["CODE"], record["股票简称"], record["英文名"], len(rows)) == (
            code, name, english_name, count
        ), record
        check_output(binary, directory, pos, expected_output(record, rows))
        print(f"pos={pos} {code} {name} / {english_name}，{count} 条行情，输出逐字节一致")

    for pos in (-1, 0, 13):
        check_output(binary, directory, pos, b"")
    print("非法位置 -1、0、13 均生成空 result.txt")


def test_fixtures(binary, root):
    first = {"CODE": "test_first", "城市": "上海市", "股票简称": "测试 一"}
    last = {
        "英文名": "Project: Research and Design", "CODE": "test_last",
        "上市日期": "2008-08-28 00:00:00", "网址": "https://example.test:8080/path",
        "经营范围": " 许可项目:研究 #7；一般项目:开发。 ",
    }
    days = [
        "20261010;1.25;1.5;2;1;135792468;9876543210.5; 01.50% ;+2.500%;-0.125",
        "20261009;2;1.625;2.5;1;0;5e2;;-01.00%;0",
    ]
    for label, eol in (("LF", "\n"), ("CRLF", "\r\n")):
        directory = root / label
        make_fixture(directory, [first, last], {"test_first": days[:1], "test_last": days}, eol)
        check_output(binary, directory, 1, expected_output(first, days[:1]))
        check_output(binary, directory, 2, expected_output(last, days))
        print(f"{label} 末记录无 # 和末尾换行，字段顺序变化、空格、额外冒号和行情文本均通过")

    capacity = 5000
    filled = [first] * (capacity - 1) + [last]
    directory = root / "at-capacity"
    make_fixture(directory, filled, {"test_first": [], "test_last": days})
    check_output(binary, directory, capacity, expected_output(last, days))
    print(f"容量边界 {capacity} 可查询最后一个槽位")
    directory = root / "over-capacity"
    make_fixture(directory, filled + [first], {"test_first": [], "test_last": days})
    check_error(binary, directory, "超过顺序表容量")

    directory = root / "missing-detail"
    make_fixture(directory, [first, last], {"test_first": days})
    check_error(binary, directory, "无法打开行情文件 detail/test_last.txt")

    directory = root / "read-error"
    make_fixture(directory, [first, last], {"test_first": days})
    (directory / "detail" / "test_last.txt").mkdir()
    check_error(binary, directory, "detail/test_last.txt")

    directory = root / "bad-detail"
    make_fixture(directory, [first, last], {"test_first": days, "test_last": [days[0], days[1] + ";"]})
    check_error(binary, directory, "detail/test_last.txt 第 2 行行情格式错误")

    directory = root / "bad-output"
    make_fixture(directory, [first], {"test_first": days})
    (directory / "result.txt").mkdir()
    check_error(binary, directory, "无法打开输出文件 result.txt")


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("data_dir", type=Path, help="包含 stocks.txt 和 detail 的原始数据目录")
    parser.add_argument("--sanitize", action="store_true", help="启用地址和未定义行为检查")
    args = parser.parse_args()
    flags = ["-std=c++17", "-Wall", "-Wextra", "-Wpedantic", "-Wconversion", "-Wshadow", "-Werror"]
    if args.sanitize:
        flags += ["-g", "-O1", "-fsanitize=address,undefined", "-fno-omit-frame-pointer",
                  "-fno-sanitize-recover=all"]

    with tempfile.TemporaryDirectory(prefix="stock-storage-test-") as temp:
        root = Path(temp)
        binary = root / "stock_storage"
        inspector = root / "inspect_storage"
        subprocess.run(["c++", *flags, STAGE / "股票基本信息的存储.cpp", "-o", binary], check=True)
        subprocess.run(["c++", *flags, STAGE / "tests/inspect_storage.cpp", "-o", inspector], check=True)
        print("C++17 编译通过，警告按错误处理")
        test_original(binary, inspector, args.data_dir, root / "original")
        test_fixtures(binary, root)
        print("全部测试通过")


if __name__ == "__main__":
    main()
