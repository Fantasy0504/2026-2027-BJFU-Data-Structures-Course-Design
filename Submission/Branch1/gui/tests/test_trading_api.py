#!/usr/bin/env python3
"""Compare the trading API with the unmodified course executables for stages 11–14."""

import argparse
from pathlib import Path
import re
import shutil
import subprocess
import tempfile
from urllib.parse import urlencode

from test_api import DATA, GUI, STOCK_KEYS, file_hashes, ok, rejected, serve, stock_records
from test_search_api import STOCK_LABELS


KCN = "总的关键字比较次数KCN为："
RMN = "总的记录移动次数RMN为："
FIELD_KEYS = dict(zip(STOCK_LABELS, STOCK_KEYS))
SEPARATOR = "----------------------------"


def route(stage, filters, **pagination):
    return "/api/trading?" + urlencode({"stage": stage, **filters, **pagination})


def course_result(binary, directory, stage, input_text):
    (directory / "input.txt").write_text(input_text + "\n", encoding="utf-8")
    completed = subprocess.run([binary.parent / f"gui_stage_{stage}"], cwd=directory,
                               capture_output=True, timeout=15)
    assert (completed.returncode, completed.stdout, completed.stderr) == (0, b"", b""), completed
    lines = (directory / "result.txt").read_text(encoding="utf-8").splitlines()
    counters = lines[:2] if stage == 14 else lines[-2:]
    assert counters[0].startswith(KCN) and counters[1].startswith(RMN), counters
    kcn, rmn = int(counters[0][len(KCN):]), int(counters[1][len(RMN):])

    records = []
    if stage == 14:
        for line in lines[2:]:
            day, volume = line.split()
            records.append((day, volume, None))
    elif len(lines) > 2:
        assert lines[-3] == SEPARATOR
        groups = "\n".join(lines[:-3]).split(f"\n{SEPARATOR}\n")
        for group in groups:
            fields = group.splitlines()
            match = re.fullmatch(r"日期: (\d{8}) 成交量: (.+)", fields[-1])
            assert match, fields[-1]
            day, volume = match.groups()
            stock = {}
            for line in fields[:-1]:
                label, value = line.split(": ", 1)
                stock[FIELD_KEYS[label]] = value
            assert len(stock) == (6 if stage == 13 else 18), stock
            records.append((day, volume, stock))
    return records, kcn, rmn


def compare(endpoint, binary, direct, stage, filters, original_input, expected=None, *, size=100, all_pages=True):
    rows, kcn, rmn = course_result(binary, direct, stage, original_input)
    if expected is not None:
        assert (len(rows), kcn, rmn) == expected, (stage, original_input)
    date = filters.get("date", "")
    normalized = dict(filters)
    if len(date) == 8:
        normalized["date"] = f"{date[:4]}-{date[4:6]}-{date[6:]}"
    stock_data = {
        row["CODE"]: (position, row) for position, row in enumerate(stock_records(direct / "stocks.txt"), 1)
    }
    pages = range(1, max(1, (len(rows) + size - 1) // size) + 2) if all_pages and len(rows) > size else (1,)
    for page in pages:
        result = ok(endpoint, route(stage, filters, page=page, pageSize=size), stage=stage)
        assert result["stage"] == stage and result["name"]
        assert result["query"] == normalized
        assert result["order"] == ("descending" if stage == 13 else "ascending")
        assert result["mode"] == ("daily" if stage == 14 else "stock")
        assert (result["total"], result["kcn"], result["rmn"]) == (len(rows), kcn, rmn)
        assert (result["page"], result["pageSize"]) == (page, size)
        start = (page - 1) * size
        expected_rows = rows[start:start + size]
        assert len(result["items"]) == len(expected_rows)
        for rank, (actual, (day, volume, stock)) in enumerate(zip(result["items"], expected_rows), start + 1):
            assert actual["rank"] == rank and actual["date"] == f"{day[:4]}-{day[4:6]}-{day[6:]}"
            assert actual["volumeText"] == volume and actual["volume"] == float(volume), actual
            if stock is None:
                assert "stock" not in actual
            else:
                assert {key: actual["stock"][key] for key in stock} == stock
                position, record = stock_data[stock["code"]]
                assert actual["stock"]["position"] == position
                assert actual["stock"]["englishName"] == record["英文名"]
    return rows


def scenarios(endpoint, binary, direct):
    options = ok(endpoint, "/api/trading/options")
    records = stock_records(direct / "stocks.txt")
    assert set(options["cities"]) == {row["城市"] for row in records if row["城市"]}
    assert set(options["industryCodes"]) == {row["行业编码"] for row in records if row["行业编码"]}
    cases = (
        (11, {"date": "2025-10-22"}, "20251022", (12, 39, 50)),
        (11, {"date": "20251022"}, "20251022", (12, 39, 50)),
        (11, {"date": "2025-10-25"}, "20251025", (0, 0, 0)),
        (12, {"date": "2025-10-22", "city": "上海市"}, "20251022 上海市", (4, 7, 12)),
        (12, {"date": "2025-10-22", "city": "深圳市"}, "20251022 深圳市", (2, 2, 4)),
        (12, {"date": "2025-10-22", "city": "上海"}, "20251022 上海", (0, 0, 0)),
        (13, {"date": "2025-10-22", "industryCode": "C32"}, "C32 20251022", (3, 3, 7)),
        (13, {"date": "2025-10-22", "industryCode": "C18"}, "C18 20251022", (0, 0, 0)),
        (13, {"date": "2025-10-22", "industryCode": "A03"}, "A03 20251022", (0, 0, 0)),
        (13, {"date": "2025-10-22", "industryCode": "c32"}, "c32 20251022", (0, 0, 0)),
        (14, {"industryCode": "C36"}, "C36", (45, 191, 251)),
        (14, {"industryCode": "C32"}, "C32", (45, 188, 251)),
        (14, {"industryCode": "C3"}, "C3", (0, 0, 0)),
    )
    for stage, filters, original_input, expected in cases:
        compare(endpoint, binary, direct, stage, filters, original_input, expected,
                size=7 if stage == 12 else 100, all_pages=filters.get("date") != "20251022")
        print(f"Stage {stage} {original_input}: {expected[0]} rows, KCN {expected[1]}, RMN {expected[2]}")

    for invalid in (
        "/api/trading",
        route(10, {"date": "2025-10-22"}),
        route(15, {"date": "2025-10-22"}),
        route(11, {"date": "2025-02-29"}),
        route(11, {"date": "20251301"}),
        route(11, {"date": "2025-10-22", "city": "上海市"}),
        route(12, {"date": "2025-10-22"}),
        route(12, {"date": "2025-10-22", "city": "上海 市"}),
        route(13, {"date": "2025-10-22", "industryCode": "C32\ninput"}),
        route(13, {"industryCode": "C32"}),
        route(14, {"industryCode": "C36", "date": "2025-10-22"}),
        route(14, {"industryCode": ""}),
        route(14, {"industryCode": "C36"}, page=0),
        route(14, {"industryCode": "C36"}, pageSize=101),
    ):
        error = rejected(endpoint, invalid, 400, "INVALID_PARAMETER")
        assert error["metrics"] is None
    rejected(endpoint, route(14, {"industryCode": "C36"}), 405, "METHOD_NOT_ALLOWED", "POST")
    rejected(endpoint, "/api/trading/options", 405, "METHOD_NOT_ALLOWED", "DELETE")


def connect_direct(directory, stock_path, detail_path):
    directory.mkdir()
    (directory / "stocks.txt").symlink_to(stock_path)
    (directory / "detail").symlink_to(detail_path)


def check_working_data(binary, temp):
    work = temp / "work"
    direct = temp / "direct"
    connect_direct(direct, work / "stocks.txt", DATA / "detail")
    with serve(binary, work) as endpoint:
        initial = file_hashes(work)
        scenarios(endpoint, binary, direct)
        assert file_hashes(work) == initial

        company = "新公司全称: Course API"
        ok(endpoint, "/api/stocks/demo_001", "PATCH", {"companyName": company}, stage=3)
        ok(endpoint, "/api/stocks/demo_002", "DELETE", stage=2)
        changed = file_hashes(work)
        rows = compare(endpoint, binary, direct, 11, {"date": "2025-10-22"}, "20251022", size=100)
        stocks = {row[2]["code"]: row[2] for row in rows}
        assert stocks["demo_001"]["companyName"] == company and "demo_002" not in stocks
        assert file_hashes(work) == changed
    with serve(binary, work) as endpoint:
        compare(endpoint, binary, direct, 11, {"date": "2025-10-22"}, "20251022", all_pages=False)
        assert file_hashes(work) == changed
        assert ok(endpoint, "/api/system/reset-data", "POST")["stockCount"] == 12
        compare(endpoint, binary, direct, 11, {"date": "2025-10-22"}, "20251022",
                (12, 39, 50), all_pages=False)
        assert file_hashes(work) == initial


def check_fractional_and_tied_results(binary, temp):
    fixture = temp / "fixture"
    details = fixture / "detail"
    details.mkdir(parents=True)
    blocks = []
    for code, volume in zip(("sample_a", "sample_b", "sample_c", "sample_d"),
                            ("529.125", "529.875", "20.125", "20.125")):
        blocks.append(f"CODE:{code}\n股票简称:测试 {code}\n英文名:Course: Trading Volume\n"
                      "机构名称:课程测试\n行业编码:C-TEST\n城市:样例市")
        dates = [("20251022", volume)]
        if code == "sample_a":
            dates.extend((("20251022", "2.500"), ("20251025", "10"), ("20251021", "10")))
        (details / f"{code}.txt").write_text(
            "".join(f"{day};1;1;1;1;{value};1;0;0;0\n" for day, value in dates), encoding="utf-8",
        )
    (fixture / "stocks.txt").write_text("\n#\n".join(blocks) + "\n", encoding="utf-8")
    before = file_hashes(fixture)
    direct = temp / "direct-fixture"
    connect_direct(direct, fixture / "stocks.txt", details)
    with serve(binary, temp / "fixture-work", data=fixture) as endpoint:
        date = {"date": "2025-10-22"}
        industry = {"industryCode": "C-TEST"}
        exact = compare(endpoint, binary, direct, 11, date, "20251022")
        assert [row[2]["code"] for row in exact] == ["sample_c", "sample_d", "sample_a", "sample_b"]
        compare(endpoint, binary, direct, 12, {**date, "city": "样例市"}, "20251022 样例市")
        heap = compare(endpoint, binary, direct, 13, {**date, **industry}, "C-TEST 20251022")
        assert [(row[2]["code"], row[1]) for row in heap[:2]] == [("sample_b", "529"), ("sample_a", "529")]
        merged = compare(endpoint, binary, direct, 14, industry, "C-TEST")
        assert [(row[0], row[1]) for row in merged] == [
            ("20251025", "10.000"), ("20251021", "10.000"), ("20251022", "1101.750"),
        ]
    assert file_hashes(fixture) == before
    print("Isolated fixtures match native output for fractions, ties, integer truncation and duplicate-day aggregation")


def check_failures(binary, temp):
    missing = temp / "missing-detail"
    (missing / "detail").mkdir(parents=True)
    shutil.copyfile(DATA / "stocks.txt", missing / "stocks.txt")
    query = route(11, {"date": "2025-10-22"})
    with serve(binary, temp / "missing-work", data=missing) as endpoint:
        rejected(endpoint, query, 503, "DATA_UNAVAILABLE")
    fake_bin = temp / "fake-bin"
    fake_bin.mkdir()
    server = fake_bin / binary.name
    shutil.copy2(binary, server)
    shutil.copy2(binary.parent / "gui_algorithm_launch", fake_bin)
    stage = fake_bin / "gui_stage_11"
    stage.write_text("#!/bin/sh\nexit 42\n", encoding="utf-8")
    stage.chmod(0o700)
    with serve(server, temp / "fault-work") as endpoint:
        error = rejected(endpoint, query, 502, "ALGORITHM_FAILED")
        assert error["metrics"]["exitCode"] == 42
    stage.write_text("#!/bin/sh\nprintf 'invalid result\\n' > result.txt\n", encoding="utf-8")
    with serve(server, temp / "invalid-output-work") as endpoint:
        error = rejected(endpoint, query, 502, "ALGORITHM_FAILED")
        assert error["metrics"]["exitCode"] == 0
    stage.write_text("#!/bin/sh\nexec sleep 10\n", encoding="utf-8")
    work = temp / "timeout-work"
    with serve(server, work, timeout_ms=500) as endpoint:
        error = rejected(endpoint, query, 504, "ALGORITHM_TIMEOUT")
        assert error["metrics"]["stage"] == 11 and error["metrics"]["durationMs"] >= 500
        assert not list(work.glob("run.*"))


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--binary", type=Path, default=GUI / "build/backend/stock_gui")
    binary = parser.parse_args().binary.resolve(strict=True)
    before = file_hashes(DATA)
    with tempfile.TemporaryDirectory(prefix="stock-trading-api-", dir=binary.parent.parent) as directory:
        temp = Path(directory)
        check_working_data(binary, temp)
        check_fractional_and_tied_results(binary, temp)
        check_failures(binary, temp)
    assert file_hashes(DATA) == before, "Original course data changed"
    print("Trading API integration passed against the original stages 11–14")


if __name__ == "__main__":
    main()
