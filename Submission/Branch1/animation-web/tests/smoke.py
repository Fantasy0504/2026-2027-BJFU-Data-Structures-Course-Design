"""Exercise all 21 course stages through the animation workbench's HTTP routes."""

from functools import partial
import http.client
import json
import os
from pathlib import Path
import sys
from tempfile import TemporaryDirectory
from threading import Thread
from unittest.mock import patch


ROOT = Path(__file__).resolve().parents[2]
ANIMATION = ROOT / "animation-web"
sys.path[:0] = [str(ANIMATION), str(ROOT / "gui/tests")]

import serve
from native_qa import NativeQA
from qa_provider import ATTRIBUTES, FAKE_KEY, MODEL, provider


SEARCH = ("Demo Starbridge", "样例星桥")
CASES = {
    1: ("1", "股票简称: 样例星桥"),
    2: ("样例星桥", "样例星桥"),
    3: ("样例星桥\n样例星桥（演示工作副本）", "样例星桥"),
    4: SEARCH,
    5: SEARCH,
    6: SEARCH,
    7: SEARCH,
    8: ("Demo ", "样例澄岩"),
    9: SEARCH,
    10: SEARCH,
    11: ("20251022", "股票代码: demo_"),
    12: ("20251022 上海市", "股票代码: demo_"),
    13: ("C32 20251022", "股票代码: demo_"),
    14: ("C36", "20251022"),
    15: ("900000001", "VWAP: 20.40725000"),
    16: ("900000001", "VWAP: 20.40725000"),
    17: ("在***上市\n先在上交所上市，再在深交所上市。后来又在上交所上市。", "上交所\n深交所\n上交所"),
    18: ("甲公司\n武汉市\n甲公司位于武汉市。甲公司总部在武汉市。", "甲公司-具有注册地址-武汉市"),
    19: ("", "样例星桥"),
    20: ("C40", "样例云汀->具有行业编码->C40"),
}


def request(port, path, body=None):
    client = http.client.HTTPConnection("127.0.0.1", port, timeout=150)
    try:
        if body is None:
            client.request("GET", path)
        else:
            client.request("POST", path, json.dumps(body), {
                "Content-Type": "application/json", "X-Stock-Run": "1",
            })
        response = client.getresponse()
        contents = response.read().decode("utf-8")
        assert response.status == 200, (path, response.status)
        return contents
    finally:
        client.close()


def run_stages(port):
    data = serve.tasks_dir
    assert len(json.loads(request(port, "/api/stocks"))) == 12
    graph = json.loads(request(port, "/api/graph"))
    assert (len(graph["entities"]), len(graph["relations"])) == (71, 108)
    assert 'href="interface.css"' in request(port, "/index.html")
    assert ".gm-evidence" in request(port, "/interface.css")

    for stage, (input_text, marker) in CASES.items():
        name = serve.source_for(stage)
        assert name, stage
        result = json.loads(request(port, "/api/run", {"level": stage, "file": name, "input": input_text}))
        assert result.get("exit") == 0, (stage, result.get("error"), result.get("compile_log") or result.get("stderr"))
        output = result["result"]
        assert output and marker in output, (stage, marker, str(output)[:350])
        if stage in (2, 3):
            table = json.loads(request(port, f"/api/newtable?level={stage}"))
            assert table["count"] == (11 if stage == 2 else 12), (stage, table)
        elif stage == 19:
            assert len(output.splitlines()) == 216
        print(f"Stage {stage:02d}: passed", flush=True)

    assert json.loads(request(port, "/api/qa/status"))["online"]
    events = [json.loads(line) for line in request(port, "/api/qa", {"question": ATTRIBUTES}).splitlines()]
    result = next(event for event in events if event["type"] == "answer")
    answer = result["answer"]
    assert result["metrics"]["stage"] == 21 and answer["mode"] == "model" and not answer["warning"], answer
    citations = {sentence["citationId"] for sentence in answer["sentences"]}
    assert citations == {"E2", "E9"}
    relations = (data / "relation.txt").read_text(encoding="utf-8-sig").splitlines()
    assert {row["id"] for row in answer["evidence"]} == citations
    for row in answer["evidence"]:
        assert relations[int(row["id"][1:]) - 1] == f'{row["head"]}\t{row["relation"]}\t{row["tail"]}'
    assert len(answer["timings"]["modelCalls"]) == 2
    print("Stage 21: passed with the loopback model and exact synthetic evidence", flush=True)


def main():
    with TemporaryDirectory(prefix="stock-workbench-test-") as name, provider() as model:
        runtime = Path(name)
        env = {
            "LLM_BASE_URL": f"http://127.0.0.1:{model.server_port}/v1",
            "LLM_API_KEY": FAKE_KEY,
            "LLM_MODEL": MODEL,
            "NO_PROXY": "127.0.0.1,localhost",
        }
        with patch.dict(os.environ, env), patch.multiple(
            serve, workspace=runtime / "workbench", build_root=runtime / "build", save_cache_soon=lambda: None,
        ), serve.Server(("127.0.0.1", 0), partial(serve.Handler, directory=str(ANIMATION))) as web:
            web.native_qa = NativeQA(ROOT, serve.tasks_dir, runtime / "qa")
            web.native_qa.start()
            thread = Thread(target=web.serve_forever, daemon=True)
            thread.start()
            try:
                run_stages(web.server_port)
                assert not model.invalid.is_set()
            finally:
                web.shutdown()
                thread.join()
                web.native_qa.close()


if __name__ == "__main__":
    main()
