#!/usr/bin/env python3
"""Compare the search lab API against independent invocations of course stages 4–10."""

import argparse
from itertools import islice
from pathlib import Path
import re
import shutil
import subprocess
import tempfile
from urllib.parse import urlencode

from test_api import DATA, GUI, STOCK_KEYS, check_writes, file_hashes, ok, rejected, serve, stock_records


EXACT_STAGES = (4, 5, 6, 7, 9, 10)
COURSE_ASL = {4: "6.50", 5: "3.08", 6: "3.33", 7: "2.58", 8: "14.33", 9: "1.00", 10: "1.00"}
STOCK_LABELS = (
    "股票代码", "股票简称", "英文名", "行业编码", "一级门类", "二级门类", "上市交易所",
    "公司全称", "上市日期", "省份", "城市", "法人", "地址", "网址", "邮箱",
    "电话", "主营业务", "经营范围",
)


def search_route(stage, query, **parameters):
    return "/api/search?" + urlencode({"stage": stage, "q": query, **parameters})


def raw_search(binaries, run, stage, query):
    (run / "input.txt").write_bytes((query + "\n").encode("utf-8"))
    program = binaries / f"gui_stage_{stage:02d}"
    result = subprocess.run([program], cwd=run, capture_output=True, timeout=15)
    assert (result.returncode, result.stdout, result.stderr) == (0, b"", b""), result
    lines = (run / "result.txt").read_text(encoding="utf-8").splitlines()
    if lines == ["查找失败"]:
        return None, []

    asl = re.fullmatch(r"ASL为：([0-9]+\.[0-9]{2})", lines[-1])
    assert asl, lines[-1]
    content = iter(lines[:-1])
    results = []
    for line in content:
        if line.startswith("日期: "):
            assert results, line
            results[-1]["historyCount"] += 1
            continue
        block = [line, *islice(content, len(STOCK_KEYS) - 1)]
        assert len(block) == len(STOCK_KEYS), block
        item = {}
        for key, label, field in zip(STOCK_KEYS, STOCK_LABELS, block):
            assert field.startswith(label + ": "), (label, field)
            item[key] = field[len(label) + 2:]
        item["historyCount"] = 0
        results.append(item)
    assert results, "Course program emitted an ASL without stock results"
    return asl[1], results


def compare_query(url, binaries, run, stage, query, known_asl=None, **parameters):
    raw_asl, results = raw_search(binaries, run, stage, query)
    if known_asl is not None:
        assert raw_asl == known_asl, (stage, query, raw_asl)
    positions = {stock["CODE"]: pos for pos, stock in enumerate(stock_records(run / "stocks.txt"), 1)}
    page = parameters.get("page", 1)
    size = parameters.get("pageSize", 20)
    start = (page - 1) * size
    expected = {
        "stage": stage,
        "mode": "prefix" if stage == 8 else "exact",
        "query": query,
        "matched": bool(results),
        "asl": None if raw_asl is None else float(raw_asl),
        "aslText": raw_asl,
        "page": page,
        "pageSize": size,
        "total": len(results),
        "items": [{**item, "position": positions[item["code"]]} for item in results[start:start + size]],
    }
    actual = ok(url, search_route(stage, query, **parameters), stage=stage)
    assert isinstance(actual["name"], str) and actual["name"]
    for field, value in expected.items():
        assert actual[field] == value, (stage, query, field, actual[field], value)
    return actual


def check_exact(url, binaries, run):
    for stage in EXACT_STAGES:
        result = compare_query(url, binaries, run, stage, "Demo Starbridge", COURSE_ASL[stage])
        assert result["items"][0]["code"] == "demo_001"
        assert result["items"][0]["shortName"] == "样例星桥"
        assert result["items"][0]["englishName"] == "Demo Starbridge"
        for variant in ("Starbridge", "demo Starbridge", " Demo Starbridge", "Demo Starbridge ", "样例星桥", ""):
            assert not compare_query(url, binaries, run, stage, variant)["matched"], (stage, variant)
        print(f"Stage {stage}: original exact result, ASL {COURSE_ASL[stage]}, and six no-match cases agree")

    final_stock = compare_query(url, binaries, run, 4, "Demo Sundrift", COURSE_ASL[4])
    assert final_stock["items"][0]["code"] == "demo_012"


def check_trie(url, binaries, run):
    for query in ("Demo", "Demo "):
        result = compare_query(url, binaries, run, 8, query, COURSE_ASL[8])
        assert result["total"] == 12
    exact_prefix = compare_query(url, binaries, run, 8, "Demo Cloud", COURSE_ASL[8])
    assert [row["code"] for row in exact_prefix["items"]] == ["demo_003"]
    for variant in ("demo", "Demo  ", "Starbridge", "样例星桥"):
        assert not compare_query(url, binaries, run, 8, variant)["matched"], variant

    # A blank input line searches the entire tree. Each page is compared with the C++ output in its own order.
    for page, size, length in ((1, 5, 5), (2, 5, 5), (3, 5, 2), (4, 5, 0)):
        result = compare_query(url, binaries, run, 8, "", COURSE_ASL[8], page=page, pageSize=size)
        assert result["matched"] and result["total"] == 12 and len(result["items"]) == length
        names = [item["englishName"].encode("ascii") for item in result["items"]]
        assert names == sorted(names)
    second_match = compare_query(url, binaries, run, 8, "Demo", COURSE_ASL[8], page=2, pageSize=1)
    assert second_match["items"][0]["code"] == "demo_003"
    print("Stage 8: prefix, ASCII order, case, spaces, empty prefix and pagination agree")


def check_validation(url):
    bad_routes = (
        "/api/search?q=Starbridge",
        "/api/search?stage=4",
        search_route(3, "Demo Starbridge"),
        search_route(11, "Demo Starbridge"),
        search_route("8x", "Demo"),
        search_route(8, "", page=0),
        search_route(8, "", pageSize=101),
        search_route(8, "Demo\nInjected line"),
        "/api/search?stage=8&q=bad%00query",
        "/api/search?stage=8&q=%FF",
        "/api/search?stage=8&q=x&q=y",
    )
    for route in bad_routes:
        envelope = rejected(url, route, 400, "INVALID_PARAMETER")
        assert envelope["metrics"] is None
    rejected(url, search_route(8, ""), 405, "METHOD_NOT_ALLOWED", "POST")


def check_working_copy(binary, temp, direct):
    work = temp / "work"
    with serve(binary, work) as url:
        before_search = file_hashes(work)
        check_exact(url, binary.parent, direct)
        check_trie(url, binary.parent, direct)
        check_validation(url)
        assert file_hashes(work) == before_search

        company = check_writes(work, url)
        after_writes = file_hashes(work)
        renamed = compare_query(url, binary.parent, direct, 4, "Demo Starbridge")
        assert renamed["items"][0]["companyName"] == company
        assert not compare_query(url, binary.parent, direct, 5, "Demo Green Sail")["matched"]
        assert compare_query(url, binary.parent, direct, 8, "")["total"] == 11
        assert file_hashes(work) == after_writes

    with serve(binary, work) as url:
        assert not compare_query(url, binary.parent, direct, 9, "Demo Green Sail")["matched"]
        renamed = compare_query(url, binary.parent, direct, 10, "Demo Starbridge")
        assert renamed["items"][0]["companyName"] == company
        assert ok(url, "/api/system/reset-data", "POST")["stockCount"] == 12
        restored = compare_query(url, binary.parent, direct, 5, "Demo Green Sail", COURSE_ASL[5])
        assert restored["items"][0]["code"] == "demo_002"
        assert file_hashes(work) == before_search
    print("Search reads the modified and deleted work snapshot across restart and reset, without writing it")


def check_failures(binary, temp):
    missing = temp / "missing-data"
    missing.mkdir()
    with serve(binary, temp / "missing-work", data=missing) as url:
        rejected(url, search_route(4, "Demo Starbridge"), 503, "DATA_UNAVAILABLE")

    fake_bin = temp / "test-programs"
    fake_bin.mkdir()
    server = fake_bin / binary.name
    shutil.copy2(binary, server)
    shutil.copy2(binary.parent / "gui_algorithm_launch", fake_bin)
    stage = fake_bin / "gui_stage_08"
    stage.write_text("#!/bin/sh\nexit 42\n", encoding="utf-8")
    stage.chmod(0o700)
    with serve(server, temp / "failure-work") as url:
        failure = rejected(url, search_route(8, "Demo"), 502, "ALGORITHM_FAILED")
        assert failure["metrics"]["stage"] == 8 and failure["metrics"]["exitCode"] == 42

    stage.write_text("#!/bin/sh\nexec sleep 10\n", encoding="utf-8")
    with serve(server, temp / "timeout-work", timeout_ms=500) as url:
        failure = rejected(url, search_route(8, "Demo"), 504, "ALGORITHM_TIMEOUT")
        assert failure["metrics"]["stage"] == 8 and failure["metrics"]["durationMs"] >= 500
        assert not list((temp / "timeout-work").glob("run.*"))
    print("Search errors, missing data, failed process and timeout are reported and cleaned up")


def check_horizontal_tab(binary, temp):
    data = temp / "tab-data"
    detail = data / "detail"
    detail.mkdir(parents=True)
    (data / "stocks.txt").write_text(
        "CODE:space\n股票简称:空格名称\n英文名:Tab Stock\n#\n"
        "CODE:tab\n股票简称:制表符名称\n英文名:Tab\tStock\n",
        encoding="utf-8",
    )
    for code in ("space", "tab"):
        (detail / f"{code}.txt").touch()
    work = temp / "tab-work"
    direct = temp / "tab-course-run"
    direct.mkdir()
    (direct / "stocks.txt").symlink_to(work / "stocks.txt")
    (direct / "detail").symlink_to(detail)
    with serve(binary, work, data=data) as url:
        exact = compare_query(url, binary.parent, direct, 4, "Tab\tStock")
        assert exact["items"][0]["code"] == "tab"
        spaced = compare_query(url, binary.parent, direct, 4, "Tab Stock")
        assert spaced["items"][0]["code"] == "space"
        trie = compare_query(url, binary.parent, direct, 8, "Tab\t")
        assert [item["code"] for item in trie["items"]] == ["tab"]
        sorted_prefix = compare_query(url, binary.parent, direct, 8, "Tab")
        assert [item["code"] for item in sorted_prefix["items"]] == ["tab", "space"]
    print("A synthetic two-record fixture confirms horizontal tabs are significant in exact and prefix input")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--binary", type=Path, default=GUI / "build/backend/stock_gui")
    binary = parser.parse_args().binary.resolve(strict=True)
    before = file_hashes(DATA)
    with tempfile.TemporaryDirectory(prefix="stock-search-api-", dir=binary.parent.parent) as directory:
        temp = Path(directory)
        direct = temp / "course-run"
        direct.mkdir()
        (direct / "stocks.txt").symlink_to(temp / "work/stocks.txt")
        (direct / "detail").symlink_to(DATA / "detail")
        check_working_copy(binary, temp, direct)
        check_failures(binary, temp)
        check_horizontal_tab(binary, temp)
    assert file_hashes(DATA) == before, "Original course files changed during the search acceptance tests"
    print("Search API integration passed against original stages 4–10")


if __name__ == "__main__":
    main()
