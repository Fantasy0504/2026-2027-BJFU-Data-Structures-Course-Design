#!/usr/bin/env python3
"""Check live CPU results and archived NPU results against the course artifacts."""

import argparse
from concurrent.futures import ThreadPoolExecutor
from csv import DictReader
from decimal import Decimal
from pathlib import Path
import shutil
import subprocess
import tempfile
import time
from urllib.parse import urlencode

from test_api import DATA, GUI, file_hashes, ok, rejected, serve


HEADER = "trade_id stockcode date time volume_t price turnover_t\n"


def route(stage, trade_id):
    return "/api/parallel?" + urlencode({"stage": stage, "tradeId": trade_id})


def trade_result(record, stage):
    return {
        "volumeShares": record["volume_sum"],
        "turnoverRaw": record["turnover_sum"],
        "turnoverUsd": f'{Decimal(record["turnover_sum"]).scaleb(-4):.4f}',
        "vwapUsd": record["vwap"],
        "decision": record["decision"],
        "prefixTrades": int(record["n"]) if stage == 15 else int(record["target_position"]) + 1,
        "inputTrades": int(record["n"]),
        "paddedLeaves": None if stage == 15 else int(record["padded_leaves"]),
    }


def native_result(binary, data, stage, trade_id, directory):
    output = directory / f"native-{stage}-{trade_id}.csv"
    completed = subprocess.run(
        [binary, "--data", data, "--trade-id", str(trade_id), "--csv", output, "--diagnostic"],
        check=True, capture_output=True, encoding="utf-8", timeout=20,
    )
    assert "[PHASES_US] read=" in completed.stderr
    if completed.stdout.strip() == "查找失败":
        assert not output.exists()
        return None
    with output.open(encoding="utf-8", newline="") as file:
        row, = DictReader(file)
    assert row["status"] == "PASS" and row["decision"] == completed.stdout.strip()
    return trade_result(row, stage)


def check_archives(endpoint):
    for stage in (15, 16):
        archive = ok(endpoint, f"/api/parallel/evidence?stage={stage}")
        assert archive == {"stage": stage, "mode": "archived-npu", "items": []}


def check_cpu(server, native_binaries, temp):
    work = temp / "cpu-work"
    with serve(server, work) as endpoint:
        before = file_hashes(work)
        check_archives(endpoint)
        for stage, requested in ((15, "+0900000001"), (16, "900000001"), (16, "899999997"), (15, "-1"), (16, "-1")):
            trade_id = int(requested)
            result = ok(endpoint, route(stage, requested), stage=stage)
            expected = native_result(native_binaries[stage], DATA / "trades.txt", stage, trade_id, temp)
            assert result["stage"] == stage and result["tradeId"] == trade_id and result["mode"] == "local-cpu"
            assert result["found"] == bool(expected) and result["result"] == expected
            timing = result["timings"]
            assert (timing["warmup"], timing["repeat"]) == (2, 10)
            assert timing["readUs"] > 0 and timing["filterUs"] >= 0
            if expected is None:
                assert timing["computeAverageUs"] is None and timing["serialAverageUs"] is None
            else:
                assert timing["computeAverageUs"] >= 0
                assert (timing["serialAverageUs"] >= 0 if stage == 16 else timing["serialAverageUs"] is None)
            if trade_id == 900000001:
                assert expected["volumeShares"] == "1000" and expected["turnoverUsd"] == "20407.2500"
                assert expected["vwapUsd"] == "20.40725000" and expected["decision"] == "投资成功"
            if trade_id == 899999997:
                assert expected["vwapUsd"] == "20.30000000" and expected["decision"] == "投资失败"
            print(f"Stage {stage} CPU trade {trade_id} matches direct native output")
        for invalid in (
            "/api/parallel",
            "/api/parallel?stage=15",
            route(14, 900000001),
            route(17, 900000001),
            route(15, "2147483648"),
            route(16, "-2147483649"),
            route(15, "6.5"),
            route(15, "+-1"),
            route(15, "900000001\n1"),
            "/api/parallel/evidence?stage=13",
        ):
            rejected(endpoint, invalid, 400, "INVALID_PARAMETER")
        rejected(endpoint, route(15, 900000001), 405, "METHOD_NOT_ALLOWED", "POST")
        assert file_hashes(work) == before


def write_fixture(folder, records):
    folder.mkdir()
    content = [
        f"{identifier} TEST 20191230 {clock} {volume} {price} {volume * price}\n"
        for identifier, (clock, volume, price) in enumerate(records, 1)
    ]
    (folder / "trades.txt").write_text(HEADER + "".join(content), encoding="utf-8")


def check_precision_and_range(server, temp):
    wide = temp / "wide"
    write_fixture(wide, [(30, 1, 1_999_999_999), (20, 2_000_000_000, 2_000_000_000), (10, 2_000_000_000, 2_000_000_000)])
    before = file_hashes(wide)
    with serve(server, temp / "wide-work", data=wide) as endpoint:
        for stage in (15, 16):
            result = ok(endpoint, route(stage, 3), stage=stage)["result"]
            assert result["volumeShares"] == "4000000001"
            assert result["turnoverRaw"] == "8000000001999999999"
            assert result["turnoverUsd"] == "800000000199999.9999"
            assert result["vwapUsd"] == "200000.00000000" and result["decision"] == "投资成功"
    assert file_hashes(wide) == before
    overflow = temp / "overflow"
    write_fixture(overflow, [(i, 2_147_483_647, 2_147_483_647) for i in range(3)])
    with serve(server, temp / "overflow-work", data=overflow) as endpoint:
        for stage in (15, 16):
            failure = rejected(endpoint, route(stage, 3), 422, "TURNOVER_OUT_OF_RANGE")
            assert failure["metrics"]["exitCode"] == 1


def check_faults(server, temp):
    unavailable = temp / "unavailable"
    unavailable.mkdir()
    with serve(server, temp / "unavailable-work", data=unavailable) as endpoint:
        rejected(endpoint, route(15, 900000001), 503, "DATA_UNAVAILABLE")
        assert len(ok(endpoint, "/api/parallel/evidence?stage=15")["items"]) == 0

    test_bin = temp / "test-binaries"
    test_bin.mkdir()
    fake_server = test_bin / server.name
    shutil.copy2(server, fake_server)
    shutil.copy2(server.parent / "gui_algorithm_launch", test_bin)
    stage = test_bin / "gui_stage_15"
    stage.write_text("#!/bin/sh\nexit 42\n", encoding="utf-8")
    stage.chmod(0o700)
    with serve(fake_server, temp / "fault-work") as endpoint:
        failure = rejected(endpoint, route(15, 900000001), 502, "ALGORITHM_FAILED")
        assert failure["metrics"]["exitCode"] == 42

    stage.write_text("#!/bin/sh\nexec sleep 10\n", encoding="utf-8")
    work = temp / "timeout-work"
    with serve(fake_server, work, timeout_ms=1200) as endpoint:
        with ThreadPoolExecutor(max_workers=1) as pool:
            pending = pool.submit(rejected, endpoint, route(15, 900000001), 504, "ALGORITHM_TIMEOUT")
            for _ in range(80):
                if list(work.glob("run.*/input.txt")):
                    break
                time.sleep(0.01)
            else:
                raise AssertionError("Slow CPU request did not begin")
            assert ok(endpoint, "/api/health")["status"] == "ok"
            rejected(endpoint, route(16, 900000001), 503, "SERVER_BUSY")
            assert pending.result()["metrics"]["durationMs"] >= 1200
        assert not list(work.glob("run.*"))


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--binary", type=Path, default=GUI / "build/backend/stock_gui")
    parser.add_argument("--course-builds", type=Path,
                        help="Optional parent of independent course-level15 and course-level16 builds")
    args = parser.parse_args()
    server = args.binary.resolve(strict=True)
    native_binaries = {
        stage: (args.course_builds / f"course-level{stage}" / "stock_vwap_cpu"
                if args.course_builds else server.parent / f"gui_stage_{stage}").resolve(strict=True)
        for stage in (15, 16)
    }
    before = file_hashes(DATA)
    with tempfile.TemporaryDirectory(prefix="parallel-api-", dir=server.parent.parent) as name:
        temp = Path(name)
        check_cpu(server, native_binaries, temp)
        check_precision_and_range(server, temp)
        check_faults(server, temp)
    assert file_hashes(DATA) == before, "Original course data changed"
    print("Parallel API integration passed with real CPU runs, exact wide amounts, and immutable NPU evidence")


if __name__ == "__main__":
    main()
