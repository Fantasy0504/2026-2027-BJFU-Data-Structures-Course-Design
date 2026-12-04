#!/usr/bin/env python3
"""A loopback Chat Completions fixture for the GUI's native QA integration."""

import argparse
from contextlib import contextmanager
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
import json
from threading import Event, Thread
import time


FAKE_KEY = "gui-qa-loopback-test-only"
MODEL = "gui-qa-fixture"
ATTRIBUTES = "样例星桥的上市交易所和主营业务是什么？"
COUNT = "知识图谱收录了多少支股票？"
RECOMMEND = "有哪些股票与样例星桥位于同一城市？"
LIST = "行业编码 C40 有哪些股票？"
FALLBACK = "样例星桥的公司全称是什么？"
UNKNOWN = "火星市有哪些股票？"
LIMIT = "样例星桥在哪个交易所上市？（限流场景）"
AUTH = "样例星桥在哪个交易所上市？（鉴权场景）"
RETRY = "样例星桥在哪里上市？"
SLOW = "样例星桥在哪个交易所上市？（慢请求）"


def attributes(*relations):
    return {"intent": "attributes", "stock": "样例星桥", "relations": list(relations)}


def completion(obj):
    return {"choices": [{"message": {"content": json.dumps(obj, ensure_ascii=False)}}]}


class Handler(BaseHTTPRequestHandler):
    def log_message(self, *_):
        pass

    def reply(self, status, body):
        payload = json.dumps(body).encode()
        self.send_response(status)
        self.send_header("Content-Type", "application/json")
        self.send_header("Content-Length", str(len(payload)))
        self.end_headers()
        try:
            self.wfile.write(payload)
        except (BrokenPipeError, ConnectionResetError):
            pass

    def do_GET(self):
        self.reply(200 if self.path == "/health" else 404, {})

    def do_POST(self):
        try:
            assert self.path == "/v1/chat/completions"
            assert self.headers["Authorization"] == f"Bearer {FAKE_KEY}"
            request = json.loads(self.rfile.read(int(self.headers["Content-Length"])))
            assert request["model"] == MODEL and request["stream"] is False
            assert FAKE_KEY not in json.dumps(request)
            system, user = request["messages"]
            assert system["role"] == "system" and user["role"] == "user"
            content = json.loads(user["content"])
            if "question" in content:
                assert set(content) == {"question"} and "查询计划" in system["content"]
                status, body = self.plan(content["question"])
            else:
                assert "只使用" in system["content"]
                self.server.calls.append(("generation", content["intent"]))
                status, body = self.answer(content)
        except (AssertionError, KeyError, ValueError, TypeError):
            self.server.invalid.set()
            status, body = 500, {"error": "invalid fixture request"}
        self.reply(status, body)

    def plan(self, question):
        self.server.calls.append(("analysis", question))
        if question in (LIMIT, AUTH):
            return (429 if question == LIMIT else 401), {"error": FAKE_KEY}
        if question == SLOW:
            self.server.slow_started.set()
            time.sleep(1.5)
        if question == RETRY and self.server.calls.count(("analysis", RETRY)) == 1:
            return 200, {"choices": []}
        options = {
            ATTRIBUTES: attributes("上市于", "主营业务为"),
            COUNT: {"intent": "count", "filters": []},
            RECOMMEND: {"intent": "recommend", "stock": "样例星桥", "relations": ["位于城市"], "filters": []},
            LIST: {"intent": "list", "filters": [{"relation": "具有行业编码", "entity": "C40"}]},
            FALLBACK: attributes("所属机构"),
            UNKNOWN: {"intent": "list", "filters": [{"relation": "位于城市", "entity": "火星市"}]},
            RETRY: attributes("上市于"),
            SLOW: attributes("上市于"),
        }
        return 200, completion(options[question])

    def answer(self, content):
        if content["intent"] == "attributes":
            if any(item["relation"] == "所属机构" for item in content["evidence"]):
                return 503, {"error": FAKE_KEY}
            records = content["evidence"]
        else:
            records = [content["result"]]
        return 200, completion({
            "sentences": [{"text": row["forms"][0], "evidence_ids": [row["id"]]} for row in records]
        })


def create_server(port):
    server = ThreadingHTTPServer(("127.0.0.1", port), Handler)
    server.calls = []
    server.invalid = Event()
    server.slow_started = Event()
    return server


@contextmanager
def provider():
    with create_server(0) as server:
        thread = Thread(target=server.serve_forever, kwargs={"poll_interval": 0.05}, daemon=True)
        thread.start()
        try:
            yield server
        finally:
            server.shutdown()
            thread.join()


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--port", type=int, required=True)
    with create_server(parser.parse_args().port) as fixture:
        fixture.serve_forever()
