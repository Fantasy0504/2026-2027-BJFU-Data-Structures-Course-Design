#!/usr/bin/env python3
"""Exercise the compiled GUI server against the untouched teacher data."""

import argparse
from concurrent.futures import ThreadPoolExecutor
from contextlib import contextmanager
from hashlib import file_digest, sha256
import json
from pathlib import Path
import re
from shlex import quote
import shutil
import socket
import subprocess
import tempfile
import time
from urllib.error import HTTPError, URLError
from urllib.parse import urlencode
from urllib.request import ProxyHandler, Request, build_opener


GUI = Path(__file__).resolve().parents[1]
DATA = GUI.parent / "demo-data"
OPENER = build_opener(ProxyHandler({}))
STOCK_KEYS = (
    "code", "shortName", "englishName", "industryCode", "industry",
    "subIndustry", "exchange", "companyName", "listingDate", "province",
    "city", "legalRepresentative", "address", "website", "email", "phone",
    "mainBusiness", "businessScope",
)
HISTORY_KEYS = (
    "date", "open", "close", "high", "low", "volume", "turnover",
    "turnoverRate", "changePercent", "change",
)


def request(url, route, method="GET", body=None, timeout=15, extra_headers=None):
    payload = None if body is None else json.dumps(body).encode()
    headers = {} if payload is None else {"Content-Type": "application/json"}
    headers.update(extra_headers or {})
    message = Request(url + route, data=payload, headers=headers, method=method)
    try:
        response = OPENER.open(message, timeout=timeout)
    except HTTPError as error:
        response = error
    with response:
        assert response.headers.get_content_type() == "application/json", (
            route, response.status, response.headers.get("Content-Type"), response.read(256),
        )
        envelope = json.load(response)
        assert {"success", "data", "error", "metrics"} <= envelope.keys(), envelope
        assert envelope["success"] == (200 <= response.status < 300), envelope
        return response.status, envelope


def ok(url, route, method="GET", body=None, stage=None):
    status, envelope = request(url, route, method, body)
    assert status == 200 and envelope["error"] is None, (route, status, envelope)
    if stage is not None:
        metrics = envelope["metrics"]
        assert metrics["stage"] == stage and metrics["exitCode"] == 0, envelope
        assert metrics["durationMs"] >= 0, envelope
    return envelope["data"]


def rejected(url, route, status, code, method="GET", body=None):
    actual, envelope = request(url, route, method, body)
    assert (actual, envelope["error"]["code"]) == (status, code), (route, actual, envelope)
    assert envelope["data"] is None, envelope
    return envelope


def free_port():
    with socket.socket() as listener:
        listener.bind(("127.0.0.1", 0))
        return listener.getsockname()[1]


@contextmanager
def serve(binary, work, data=DATA, timeout_ms=10000, backend_options=()):
    port = free_port()
    endpoint = f"http://127.0.0.1:{port}"
    arguments = [
        binary, "--port", str(port), "--data-dir", data, "--work-dir", work,
        "--frontend-dir", GUI / "frontend/dist", "--algorithm-timeout-ms", str(timeout_ms), *backend_options,
    ]
    with subprocess.Popen(arguments, stdout=subprocess.PIPE, stderr=subprocess.STDOUT) as process:
        try:
            for _ in range(100):
                if process.poll() is not None:
                    raise AssertionError(process.communicate()[0].decode(errors="replace"))
                try:
                    if ok(endpoint, "/api/health")["status"] == "ok":
                        break
                except URLError:
                    time.sleep(0.05)
            else:
                raise AssertionError("Server did not become ready")
            yield endpoint
        finally:
            if process.poll() is None:
                process.terminate()
                try:
                    process.wait(timeout=5)
                except subprocess.TimeoutExpired:
                    process.kill()
                    process.wait()


def file_hashes(directory):
    paths = sorted(path for path in directory.rglob("*") if path.is_file())
    hashes = {}
    for path in paths:
        with path.open("rb") as file:
            hashes[path.relative_to(directory)] = file_digest(file, "sha256").hexdigest()
    return hashes


def stock_records(path):
    text = path.read_text(encoding="utf-8")
    return [dict(line.split(":", 1) for line in block.splitlines() if line)
            for block in text.split("\n#\n") if block.strip()]


def history_point(values):
    date = values[0]
    return dict(zip(HISTORY_KEYS, (
        f"{date[:4]}-{date[4:6]}-{date[6:8]}",
        *(float(value) for value in values[1:7]),
        *values[7:9], float(values[9]),
    )))


def course_position(binary, data, directory, position):
    (directory / "input.txt").write_text(f"{position}\n", encoding="ascii")
    subprocess.run([binary], cwd=directory, check=True, capture_output=True, timeout=15)
    lines = (directory / "result.txt").read_text(encoding="utf-8").splitlines()
    labels = re.compile(r"(?:^| )(?:日期|开盘价|收盘价|最高价|最低价|成交量|成交额|换手率|涨跌幅|涨跌额): ")
    stock = dict(zip(STOCK_KEYS, (line.split(": ", 1)[1] for line in lines[:len(STOCK_KEYS)])))
    history = [history_point(labels.split(line)[1:]) for line in lines[len(STOCK_KEYS):]]
    assert stock["code"] == stock_records(data / "stocks.txt")[position - 1]["CODE"]
    return stock, history


def check_inventory_and_history(endpoint, direct_query):
    info = ok(endpoint, "/api/system/info")
    assert info["summary"] == {
        "stockCount": 12, "historyCount": 540,
        "completedStageCount": 21, "webModuleCount": 21,
    }, info
    assert {item["stage"] for item in ok(endpoint, "/api/system/modules")["items"]
            if item["status"] == "connected"} == set(range(1, 22))
    first_page = ok(endpoint, "/api/stocks?page=1&pageSize=2")
    assert [row["code"] for row in first_page["items"]] == ["demo_001", "demo_002"]
    last_page = ok(endpoint, "/api/stocks?page=6&pageSize=2")
    assert last_page["items"][-1]["code"] == "demo_012" and last_page["total"] == 12
    first = first_page["items"][0]
    criteria = {field: first[field] for field in ("city", "industry", "exchange")}
    filtered = ok(endpoint, "/api/stocks?" + urlencode(criteria))
    assert 0 < filtered["total"] < 12
    assert all(all(row[field] == value for field, value in criteria.items()) for row in filtered["items"])
    assert ok(endpoint, "/api/stocks?" + urlencode({"q": "Demo Starbridge"}))["total"] == 1

    for pos in (1, 2, 12):
        expected_stock, expected_history = direct_query(pos)
        actual = ok(endpoint, f"/api/stocks/position/{pos}", stage=1)
        assert actual["position"] == pos
        assert {key: actual[key] for key in STOCK_KEYS} == expected_stock
        assert actual["historyCount"] == len(expected_history)
        assert actual["history"]["items"] == expected_history
        print(f"Stage 1 position {pos} matches the original executable (18 fields and {len(expected_history)} rows)")
    for position in ("0", "abc", "-1"):
        rejected(endpoint, f"/api/stocks/position/{position}", 400, "INVALID_PARAMETER")
    rejected(endpoint, "/api/stocks/position/13", 404, "STOCK_NOT_FOUND")
    rejected(endpoint, "/api/stocks/demo_999", 404, "STOCK_NOT_FOUND")
    rejected(endpoint, "/api/stocks/demo_999/history", 404, "STOCK_NOT_FOUND")
    rejected(endpoint, "/api/stocks?page=0", 400, "INVALID_PARAMETER")
    rejected(endpoint, "/api/stocks/demo_001/history?from=2025-02-31", 400, "INVALID_PARAMETER")
    rejected(endpoint, "/api/stocks/demo_001/history?from=2025-10-23&to=2025-10-22",
             400, "INVALID_PARAMETER")

    days = ok(endpoint, "/api/stocks/demo_001/history?from=2025-10-21&to=2025-10-22")
    raw_rows = (DATA / "detail/demo_001.txt").read_text(encoding="utf-8").splitlines()
    assert days["total"] == 2
    assert {point["date"]: point for point in days["items"]} == {
        point["date"]: point for point in (history_point(line.split(";")) for line in raw_rows
                                          if line.startswith(("20251021;", "20251022;")))
    }
    page = ok(endpoint, "/api/stocks/demo_001/history?from=2025-10-21&to=2025-10-22&page=2&pageSize=1")
    assert page["items"] == days["items"][1:] and page["total"] == 2
    empty = ok(endpoint, "/api/stocks/demo_001/history?to=2025-09-14")
    assert empty["total"] == 0 and not empty["items"]


def check_writes(work, endpoint):
    company = "样例星桥 测试公司 : Stock Analytics"
    base = "/api/stocks/"
    rejected(endpoint, base + "demo_001", 400, "INVALID_PARAMETER", "PATCH",
             {"companyName": "多行\n不可写"})
    with ThreadPoolExecutor(max_workers=2) as clients:
        update = clients.submit(ok, endpoint, base + "demo_001", "PATCH", {"companyName": company}, 3)
        delete = clients.submit(ok, endpoint, base + "demo_002", "DELETE", None, 2)
        assert update.result()["companyName"] == company
        assert delete.result()["code"] == "demo_002"
    assert ok(endpoint, base + "demo_001")["companyName"] == company
    rejected(endpoint, base + "demo_002", 404, "STOCK_NOT_FOUND", "DELETE")
    assert ok(endpoint, "/api/stocks")["total"] == 11
    status, blocked_reset = request(endpoint, "/api/system/reset-data", "POST",
                                    extra_headers={"Origin": "https://other.example"})
    assert (status, blocked_reset["error"]["code"]) == (403, "INVALID_ORIGIN")
    working = stock_records(work / "stocks.txt")
    original = stock_records(DATA / "stocks.txt")
    expected = [row for row in original if row["CODE"] != "demo_002"]
    expected[0] = {**expected[0], "机构名称": company}
    assert working == expected
    return company


def check_faults(binary, temp):
    test_bin = temp / "fault-bin"
    test_bin.mkdir()
    server = test_bin / binary.name
    shutil.copy2(binary, server)
    stage = test_bin / "gui_stage_01"
    for name in ("gui_algorithm_launch", "gui_stage_02", "gui_stage_03"):
        shutil.copy2(binary.parent / name, test_bin / name)

    stage.write_text("#!/bin/sh\nprintf 'deliberate test failure\\n' >&2\nexit 42\n", encoding="utf-8")
    stage.chmod(0o700)
    with serve(server, temp / "fail-work") as url:
        failure = rejected(url, "/api/stocks/position/1", 502, "ALGORITHM_FAILED")
        assert failure["metrics"]["exitCode"] == 42, failure
        assert (temp / "fail-work/stocks.txt").read_bytes() == (DATA / "stocks.txt").read_bytes()

    stage.write_text("#!/bin/sh\nexec sleep 10\n", encoding="utf-8")
    with serve(server, temp / "timeout-work", timeout_ms=1200) as url:
        with ThreadPoolExecutor(max_workers=1) as client:
            timeout = client.submit(rejected, url, "/api/stocks/position/1", 504, "ALGORITHM_TIMEOUT")
            time.sleep(0.25)
            assert ok(url, "/api/health")["status"] == "ok" and not timeout.done()
            assert timeout.result()["metrics"]["durationMs"] >= 1000
        assert (temp / "timeout-work/stocks.txt").read_bytes() == (DATA / "stocks.txt").read_bytes()
        assert not list((temp / "timeout-work").glob("run.*"))

    stage.write_text("#!/bin/sh\nexec /usr/bin/yes 'deliberate oversized output'\n", encoding="utf-8")
    with serve(server, temp / "limit-work") as url:
        rejected(url, "/api/stocks/position/1", 502, "ALGORITHM_OUTPUT_LIMIT")

    modify = test_bin / "gui_stage_03"
    original_executable = test_bin / "modify-original"
    modify.rename(original_executable)
    modify.write_text(f"#!/bin/sh\n{quote(str(original_executable))} || exit $?\n"
                      "cp stocks.txt new_stocks.txt\n", encoding="utf-8")
    modify.chmod(0o700)
    with serve(server, temp / "bad-output-work") as url:
        cause = rejected(url, "/api/stocks/demo_001", 502, "ALGORITHM_FAILED", "PATCH",
                         {"companyName": "不应写入的公司名称"})
        assert cause["metrics"]["exitCode"] == 0
        assert (temp / "bad-output-work/stocks.txt").read_bytes() == (DATA / "stocks.txt").read_bytes()


def check_ambiguous_name(binary, temp):
    fixture = temp / "duplicate-short-name"
    fixture.mkdir()
    source = (DATA / "stocks.txt").read_text(encoding="utf-8").split("\n#\n")
    duplicate = source[1].replace("股票简称:样例青帆", "股票简称:样例星桥", 1)
    (fixture / "stocks.txt").write_text(f"{source[0]}\n#\n{duplicate}\n", encoding="utf-8")
    (fixture / "detail").symlink_to(DATA / "detail")
    with serve(binary, temp / "duplicate-work", data=fixture) as url:
        rejected(url, "/api/stocks/demo_002", 409, "AMBIGUOUS_SHORT_NAME", "DELETE")
        rejected(url, "/api/stocks/demo_002", 409, "AMBIGUOUS_SHORT_NAME", "PATCH", {"companyName": "别名"})
        assert (temp / "duplicate-work/stocks.txt").read_bytes() == (fixture / "stocks.txt").read_bytes()


def check_missing_detail(binary, temp):
    data = temp / "partial-data"
    data.mkdir()
    (data / "detail").mkdir()
    shutil.copyfile(DATA / "stocks.txt", data / "stocks.txt")
    with serve(binary, temp / "partial-work", data=data) as url:
        assert ok(url, "/api/stocks")["total"] == 12
        rejected(url, "/api/stocks/demo_001/history", 503, "DATA_UNAVAILABLE")
        rejected(url, "/api/stocks/position/1", 503, "DATA_UNAVAILABLE")


def main():
    cli = argparse.ArgumentParser(description=__doc__)
    cli.add_argument("--binary", type=Path, default=GUI / "build/backend/stock_gui")
    binary = cli.parse_args().binary.resolve(strict=True)
    assert sha256((DATA / "stocks.txt").read_bytes()).hexdigest() == (
        "d1e3c86cb6facb06ce253023b98f985fa57ecfad4fe52ee8e4e67108ed6d9930"
    ), "The bundled synthetic stocks.txt is required for this test"
    before = file_hashes(DATA)

    with tempfile.TemporaryDirectory(prefix="stock-gui-api-", dir=binary.parent.parent) as root:
        temp = Path(root)
        direct = temp / "direct"
        direct.mkdir()
        for input_path in ("stocks.txt", "detail"):
            (direct / input_path).symlink_to(DATA / input_path)
        work = temp / "work"
        with serve(binary, work) as url:
            check_inventory_and_history(url, lambda pos: course_position(
                binary.parent / "gui_stage_01", DATA, direct, pos,
            ))
            company = check_writes(work, url)
        with serve(binary, work) as url:
            assert ok(url, "/api/stocks/demo_001")["companyName"] == company
            assert ok(url, "/api/stocks")["total"] == 11
            assert ok(url, "/api/system/reset-data", "POST")["stockCount"] == 12
            assert ok(url, "/api/stocks")["total"] == 12
            assert (work / "stocks.txt").read_bytes() == (DATA / "stocks.txt").read_bytes()
        missing = temp / "missing-data"
        missing.mkdir()
        with serve(binary, temp / "missing-work", data=missing) as url:
            rejected(url, "/api/stocks", 503, "DATA_UNAVAILABLE")
            rejected(url, "/api/system/reset-data", 503, "DATA_UNAVAILABLE", "POST")
        check_missing_detail(binary, temp)
        check_ambiguous_name(binary, temp)
        check_faults(binary, temp)
    assert before == file_hashes(DATA), "Original data was modified"
    print("API integration passed: course data, raw history, concurrent writes, restart and reset, "
          "missing data, ambiguous name, child failure, timeout, output limits and invalid candidate.")


if __name__ == "__main__":
    main()
