#!/usr/bin/env python3
"""Exercise the original C++ QA executable through the GUI API."""

import argparse
from concurrent.futures import ThreadPoolExecutor
import json
from pathlib import Path
import shutil
import subprocess
from tempfile import TemporaryDirectory

from qa_provider import ATTRIBUTES, AUTH, COUNT, FAKE_KEY, FALLBACK, LIMIT, LIST, MODEL, RECOMMEND, RETRY, SLOW, UNKNOWN, provider
from test_api import DATA, GUI, file_hashes, ok, rejected, request, serve


READY = {"configuration": "ready", "graphReady": True, "algorithmReady": True}
OUT_OF_SCOPE = "样例星桥的实时股价是多少？"


def ask(endpoint, question):
    return ok(endpoint, "/api/qa", "POST", {"question": question}, stage=21)


def write_configuration(path, port):
    base = f"http://127.0.0.1:{port}/v1"
    text = f'export LLM_BASE_URL="{base}" # loopback fixture\r\nLLM_API_KEY=\'{FAKE_KEY}\'\r\nLLM_MODEL={MODEL}\r\n'
    path.write_bytes(b"\xef\xbb\xbf" + text.encode())
    path.chmod(0o600)
    return {"LLM_BASE_URL": base, "LLM_API_KEY": FAKE_KEY, "LLM_MODEL": MODEL}


def check_private(value, environment):
    output = json.dumps(value, ensure_ascii=False)
    assert all(secret not in output for secret in environment.values()), "Configuration value escaped backend"


def check_course_evidence(result, relation_rows):
    ids = {}
    for row in result["evidence"]:
        native_row = relation_rows[int(row["id"][1:]) - 1]
        assert native_row == f'{row["head"]}\t{row["relation"]}\t{row["tail"]}'
        ids[row["id"]] = row
    for sentence in result["sentences"]:
        assert sentence["citationId"] in ids or result["result"]["id"] == sentence["citationId"]
    if result["result"]:
        for row in result["result"]["stocks"]:
            assert all(reference in ids for reference in row["evidenceIds"])
    return ids


def check_success(endpoint, server, native, environment):
    relations = (DATA / "relation.txt").read_text(encoding="utf-8-sig").splitlines()
    assert ok(endpoint, "/api/qa/status") == READY
    check_private(ok(endpoint, "/api/system/info"), environment)
    for question in (ATTRIBUTES, COUNT, LIST, RECOMMEND):
        result = ask(endpoint, question)
        assert result["mode"] == "model" and result["warning"] is None
        assert result["timings"]["retrievalMs"] >= 0
        assert [(call["phase"], call["attempt"]) for call in result["timings"]["modelCalls"]] == [
            ("analysis", 1), ("generation", 1),
        ]
        assert all(call["durationMs"] >= 0 for call in result["timings"]["modelCalls"])
        course = subprocess.run([native, "--data-dir", DATA, "--debug"], input=f"{question}\n", text=True,
                                encoding="utf-8", env=environment, capture_output=True, check=True, timeout=10)
        assert course.stdout == f'【模型生成】{result["text"]}\n'
        check_private(result, environment)
        evidence = check_course_evidence(result, relations)
        if question == ATTRIBUTES:
            assert set(evidence) == {"E2", "E9"}
            assert evidence["E2"]["tail"] == "上交所" and result["result"] is None
        else:
            matches = result["result"]
            assert matches["id"] == "R1" and matches["stockCount"] == len(matches["stocks"])
            assert "[R1]" in result["text"]
            if question == COUNT:
                assert matches["stockCount"] == 12 and not evidence
            if question == LIST:
                assert [item["name"] for item in matches["stocks"]] == [
                    "样例星桥", "样例青帆", "样例云汀",
                ]
                assert len(evidence) == 3
            if question == RECOMMEND:
                assert matches["stockCount"] > 1 and "样例星桥" not in {item["name"] for item in matches["stocks"]}
                assert all(row["relation"] == "位于城市" and row["tail"] == "上海市" for row in evidence.values())
    fallback = ask(endpoint, FALLBACK)
    assert fallback["mode"] == "fallback" and fallback["warning"]["code"] == "QA_PROVIDER_SERVER"
    assert fallback["evidence"][0]["tail"] == "样例星桥股份有限公司"
    check_private(fallback, environment)
    unknown = ask(endpoint, UNKNOWN)
    assert unknown["mode"] == "no-content" and unknown["text"] == "知识图谱中无相关内容"
    assert len(unknown["timings"]["modelCalls"]) == 1 and unknown["evidence"] == []
    before = len(server.calls)
    assert ask(endpoint, OUT_OF_SCOPE)["mode"] == "no-content"
    assert len(server.calls) == before, "Out-of-scope question contacted the fixture"
    retried = ask(endpoint, RETRY)
    assert retried["mode"] == "model"
    assert [(call["phase"], call["attempt"]) for call in retried["timings"]["modelCalls"]] == [
        ("analysis", 1), ("analysis", 2), ("generation", 1),
    ]
    for question, status, code in ((LIMIT, 429, "QA_PROVIDER_RATE_LIMIT"), (AUTH, 502, "QA_PROVIDER_AUTH")):
        error = rejected(endpoint, "/api/qa", status, code, "POST", {"question": question})
        assert error["metrics"]["exitCode"] == 2 and error["metrics"]["stage"] == 21
        check_private(error, environment)
    for invalid in ({}, None, {"question": None}, {"question": "\t exit "}, {"question": "  "},
                    {"question": "上交所\nexit"}, {"question": "A\x00B"}, {"question": "x" * 4097}):
        rejected(endpoint, "/api/qa", 400, "INVALID_PARAMETER", "POST", invalid)
    rejected(endpoint, "/api/qa", 405, "METHOD_NOT_ALLOWED")
    rejected(endpoint, "/api/qa/status", 405, "METHOD_NOT_ALLOWED", "POST")
    cross_site_status, envelope = request(endpoint, "/api/qa", "POST", {"question": ATTRIBUTES},
                                          extra_headers={"Origin": "https://elsewhere.example"})
    assert cross_site_status == 403 and envelope["error"]["code"] == "INVALID_ORIGIN"
    print("QA modes, native-answer parity, source evidence, timings, upstream errors and input validation passed")

    ok(endpoint, "/api/stocks/demo_001", "PATCH", {"companyName": "问答隔离测试"}, stage=3)
    assert ask(endpoint, FALLBACK)["evidence"] == fallback["evidence"]
    ok(endpoint, "/api/stocks/demo_001", "DELETE", stage=2)
    assert {row["id"] for row in ask(endpoint, ATTRIBUTES)["evidence"]} == {"E2", "E9"}
    print("Stage 21 reads the original graph after GUI stock modifications")


def check_faults(binary, temp, config, server):
    missing = temp / "missing.env"
    missing.write_text("", encoding="utf-8")
    question = {"question": ATTRIBUTES}
    with serve(binary, temp / "missing-work", backend_options=("--qa-env", missing)) as endpoint:
        assert ok(endpoint, "/api/qa/status")["configuration"] == "missing"
        error = rejected(endpoint, "/api/qa", 503, "QA_CONFIG_MISSING", "POST", question)
        assert error["metrics"] is None
    malformed = temp / "invalid.env"
    malformed.write_text('LLM_API_KEY="unterminated\n', encoding="utf-8")
    with serve(binary, temp / "invalid-work", backend_options=("--qa-env", malformed)) as endpoint:
        assert ok(endpoint, "/api/qa/status")["configuration"] == "invalid"
        rejected(endpoint, "/api/qa", 503, "QA_CONFIG_INVALID", "POST", question)
    native_invalid = temp / "native-invalid.env"
    native_invalid.write_text("LLM_BASE_URL=http://example.invalid\nLLM_API_KEY=testonly\nLLM_MODEL=invalid\n",
                              encoding="utf-8")
    with serve(binary, temp / "native-invalid-work", backend_options=("--qa-env", native_invalid)) as endpoint:
        error = rejected(endpoint, "/api/qa", 503, "QA_CONFIG_INVALID", "POST", question)
        assert error["metrics"]["exitCode"] == 1
    data = temp / "empty-data"
    data.mkdir()
    with serve(binary, temp / "no-graph-work", data=data, backend_options=("--qa-env", config)) as endpoint:
        assert ok(endpoint, "/api/qa/status")["graphReady"] is False
        rejected(endpoint, "/api/qa", 503, "DATA_UNAVAILABLE", "POST", question)
    binaries = temp / "without-qa"
    binaries.mkdir()
    shutil.copy2(binary, binaries / binary.name)
    shutil.copy2(binary.parent / "gui_algorithm_launch", binaries)
    with serve(binaries / binary.name, temp / "no-program-work", backend_options=("--qa-env", config)) as endpoint:
        assert ok(endpoint, "/api/qa/status")["algorithmReady"] is False
        rejected(endpoint, "/api/qa", 503, "QA_PROGRAM_UNAVAILABLE", "POST", question)

    work = temp / "timeout-work"
    with serve(binary, work, backend_options=("--qa-env", config, "--qa-timeout-ms", "900")) as endpoint:
        with ThreadPoolExecutor(max_workers=1) as pool:
            pending = pool.submit(rejected, endpoint, "/api/qa", 504, "ALGORITHM_TIMEOUT", "POST", {"question": SLOW})
            assert server.slow_started.wait(2), "Native client did not reach the slow fixture"
            assert ok(endpoint, "/api/health") == {"status": "ok"}
            rejected(endpoint, "/api/qa", 503, "QA_BUSY", "POST", question)
            assert pending.result()["metrics"]["durationMs"] >= 900
        assert not list(work.glob("run.*"))
    print("Missing configuration/data/program, invalid configuration, executor timeout and responsive health passed")


def live_smoke(binary, temp):
    with serve(binary, temp / "live-work") as endpoint:
        assert ok(endpoint, "/api/qa/status") == READY
        status, response = request(endpoint, "/api/qa", "POST", {"question": ATTRIBUTES}, timeout=130)
        assert status == 200 and response["data"]["mode"] == "model", (
            status, response["error"] or response["data"]["warning"], response["metrics"],
        )
        result = response["data"]
        relations = (DATA / "relation.txt").read_text(encoding="utf-8-sig").splitlines()
        assert set(check_course_evidence(result, relations)) == {"E2", "E9"}
        assert response["metrics"]["stage"] == 21 and response["metrics"]["exitCode"] == 0
        print("Live model answer verified against E2 and E9")
        print("Process time (ms):", response["metrics"]["durationMs"])
        print("Native phase timings (ms):", result["timings"])


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--binary", type=Path, default=GUI / "build/backend/stock_gui")
    parser.add_argument("--live", action="store_true", help="Submit the course sample using the configured provider")
    args = parser.parse_args()
    binary = args.binary.resolve(strict=True)
    before = file_hashes(DATA)
    with TemporaryDirectory(prefix="qa-api-", dir=binary.parent.parent) as name:
        temp = Path(name)
        if args.live:
            live_smoke(binary, temp)
        else:
            with provider() as server:
                config = temp / "test.env"
                environment = write_configuration(config, server.server_port)
                with serve(binary, temp / "work", backend_options=("--qa-env", config)) as endpoint:
                    check_success(endpoint, server, binary.parent / "gui_stage_21", environment)
                check_faults(binary, temp, config, server)
                assert not server.invalid.is_set(), "The native client sent an invalid fixture request"
    assert file_hashes(DATA) == before, "Original course data changed"
    print("QA API checks passed and course data hashes match")


if __name__ == "__main__":
    main()
