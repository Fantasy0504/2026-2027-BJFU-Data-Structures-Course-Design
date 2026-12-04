#!/usr/bin/env python3
"""Verify the production entry point, runtime data boundary and credential isolation."""

import argparse
import json
import os
from pathlib import Path
import re
import shlex
import shutil
import signal
import socket
import subprocess
from tempfile import TemporaryDirectory
import time
from urllib.error import HTTPError, URLError
from urllib.request import Request

from test_api import DATA, GUI, OPENER, file_hashes, ok, request


CONFIG = {
    "LLM_BASE_URL": "http://127.0.0.1:9/v1",
    "LLM_MODEL": "phase07-local-release-test",
    "LLM_API_KEY": "phase07-synthetic-credential-only",
}
PAGES = ("/", "/stocks", "/stocks/demo_001", "/stocks/search-lab", "/trading", "/parallel",
         "/knowledge-graph", "/ai", "/system")


def executable(path, args, *, configured=False):
    checks = [f'[ "${{{name}:-}}" = {shlex.quote(value)} ] || exit 91' if configured
              else f'[ -z "${{{name}+present}}" ] || exit 92' for name, value in CONFIG.items()]
    path.write_text("#!/bin/sh\n" + "\n".join(checks) + "\nexec " + shlex.join(map(str, args)) + ' "$@"\n',
                    encoding="utf-8")
    path.chmod(0o700)


def private(content, *, course_source=False):
    assert all(value.encode() not in content for value in CONFIG.values()), "A test value reached the public surface"
    if not course_source:
        assert b"LLM_API_KEY" not in content, "A credential identifier reached the public surface"


def wait_for_gui(process, endpoint, log):
    for _ in range(900):
        if process.poll() is not None:
            raise AssertionError(f"Production command exited before starting; see {log}")
        try:
            if ok(endpoint, "/api/health") == {"status": "ok"}:
                return
        except URLError:
            time.sleep(0.1)
    raise AssertionError(f"Production command did not become ready; see {log}")


def check_pages(endpoint):
    assets = set()
    for route in PAGES:
        with OPENER.open(endpoint + route, timeout=5) as response:
            assert response.headers.get_content_type() == "text/html", route
            content = response.read()
            assert b'<div id="root">' in content, route
            private(content)
            assets.update(re.findall(rb'/assets/[^" ]+\.(?:js|css)', content))
    assert assets
    for path in (GUI / "frontend/dist").rglob("*"):
        if path.is_file():
            # The built-in source viewer includes the C++ environment variable declaration.
            course_source = path.name.startswith("course-source-") and path.suffix == ".txt"
            private(path.read_bytes(), course_source=course_source)
    for asset in assets:
        with OPENER.open(endpoint + asset.decode(), timeout=5) as response:
            assert response.read() == (GUI / "frontend/dist" / asset.decode().lstrip("/")).read_bytes()
    for file in ("/.env", "/.env.deepseek", "/.env.example"):
        try:
            response = OPENER.open(endpoint + file, timeout=5)
        except HTTPError as error:
            response = error
        with response:
            assert response.status in (403, 404), file
            private(response.read())
    blocked, envelope = request(endpoint, "/api/health", extra_headers={"Host": "elsewhere.example"})
    assert blocked == 403 and envelope["error"]["code"] == "INVALID_HOST"
    print(f"{len(PAGES)} production page routes, built assets, local Host enforcement and private-file checks passed")


def check_runtime(endpoint, work):
    info = ok(endpoint, "/api/system/info")
    assert info["summary"] == {"stockCount": 12, "historyCount": 540, "webModuleCount": 21, "completedStageCount": 21}
    modules = ok(endpoint, "/api/system/modules")["items"]
    assert [row["stage"] for row in modules if row["status"] == "connected"] == list(range(1, 22))
    qa = ok(endpoint, "/api/qa/status")
    assert qa == {"configuration": "ready", "algorithmReady": True, "graphReady": True}
    for value in (info, modules, qa):
        private(json.dumps(value).encode())
    assert (work / "stocks.txt").read_bytes() == (DATA / "stocks.txt").read_bytes()
    assert ok(endpoint, "/api/stocks/position/1?pageSize=1", stage=1)["code"] == "demo_001"
    result = ok(endpoint, "/api/qa", "POST", {"question": "样例星桥的实时股价是多少？"}, stage=21)
    assert result["mode"] == "no-content" and result["timings"]["modelCalls"] == []
    private(json.dumps(result).encode())
    print("Production loaded 12 stocks and 21 native stages; stage 1 has no QA configuration and stage 21 receives it")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--port", type=int, default=8080)
    args = parser.parse_args()
    endpoint = f"http://127.0.0.1:{args.port}"
    with socket.socket() as listener:
        listener.bind(("127.0.0.1", args.port))
    output = GUI / "build/phase07"
    output.mkdir(parents=True, exist_ok=True)
    log_path = output / "production.log"
    npm = shutil.which("npm")
    assert npm, "npm is required for the production build"
    original = file_hashes(DATA)
    with TemporaryDirectory(prefix="production-", dir=output) as name:
        folder = Path(name)
        tools = folder / "tools"
        tools.mkdir()
        algorithms = folder / "algorithms"
        algorithms.mkdir()
        executable(tools / "npm", [npm])
        for stage in range(1, 22):
            target = f"gui_stage_{stage:02d}"
            original_program = GUI / "build/backend" / target
            if stage in (1, 21):
                executable(algorithms / target, [original_program], configured=stage == 21)
            else:
                (algorithms / target).symlink_to(original_program)
        env = dict(os.environ, **CONFIG)
        env["PATH"] = str(tools) + os.pathsep + env["PATH"]
        if args.port == 8080:
            env.pop("GUI_BACKEND_PORT", None)
        else:
            env["GUI_BACKEND_PORT"] = str(args.port)
        work = folder / "work"
        with log_path.open("w", encoding="utf-8") as log, subprocess.Popen(
            [GUI / "scripts/run.sh", "production", "--work-dir", work, "--algorithm-dir", algorithms],
            cwd=GUI.parent, env=env, stdout=log, stderr=subprocess.STDOUT, start_new_session=True,
        ) as process:
            try:
                wait_for_gui(process, endpoint, log_path)
                check_pages(endpoint)
                check_runtime(endpoint, work)
            finally:
                if process.poll() is None:
                    os.killpg(process.pid, signal.SIGTERM)
                    try:
                        process.wait(timeout=6)
                    except subprocess.TimeoutExpired:
                        os.killpg(process.pid, signal.SIGKILL)
                        process.wait(timeout=5)
    assert f"Stock Analytics listening on {endpoint}" in log_path.read_text(encoding="utf-8")
    assert file_hashes(DATA) == original, "Original course data changed"
    print(f"One-command production and data-isolation checks passed at {endpoint}")


if __name__ == "__main__":
    main()
