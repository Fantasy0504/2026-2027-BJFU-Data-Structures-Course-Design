"""Run the original Stock Analytics question API for the animation workbench."""

import http.client
import json
import os
from pathlib import Path
import socket
import subprocess
import time
from urllib.request import getproxies, proxy_bypass


class NativeQA:
    def __init__(self, repository, dataset, work_dir):
        self.repository = repository
        self.dataset = dataset
        self.work_dir = work_dir
        self.process = None
        self.port = None

    def start(self):
        env = os.environ.copy()
        build = self.repository / "gui/build"
        path_args = (self.dataset, self.work_dir, self.work_dir / "static")
        if os.name == "nt":
            runtime = Path(env["LOCALAPPDATA"]) / "StockAnalytics/msys64/usr/bin"
            env["PATH"] = str(runtime) + os.pathsep + env.get("PATH", "")
            env["LC_ALL"] = "C.UTF-8"
            env["MSYS"] = "winsymlinks:sys"
            if not proxy_bypass("api.deepseek.com"):
                proxy = getproxies().get("https")
                if proxy:
                    env.setdefault("HTTPS_PROXY", proxy)
            executable = build / "backend-windows/stock_gui.exe"
            path_args = subprocess.run(
                [runtime / "cygpath.exe", "-au", *map(str, path_args)], env=env, check=True,
                capture_output=True, encoding="utf-8", timeout=5,
            ).stdout.splitlines()
        else:
            executable = build / "backend/stock_gui"

        self.work_dir.mkdir(parents=True, exist_ok=True)
        data, work, frontend = path_args
        log = self.work_dir / "native-qa.log"
        for _ in range(3):
            with socket.socket() as reservation:
                reservation.bind(("127.0.0.1", 0))
                port = reservation.getsockname()[1]
            with log.open("wb") as output:
                self.process = subprocess.Popen(
                    [executable, "--port", str(port), "--data-dir", data,
                     "--work-dir", work, "--frontend-dir", frontend],
                    cwd=self.repository, env=env, stdout=output, stderr=subprocess.STDOUT,
                )
            ready = f"Stock Analytics listening on http://127.0.0.1:{port}".encode()
            deadline = time.monotonic() + 5
            while self.process.poll() is None and time.monotonic() < deadline:
                if ready in log.read_bytes().splitlines():
                    self.port = port
                    return
                time.sleep(0.05)
            self.close()
        raise OSError("无法启动原项目的第 21 关服务")

    def close(self):
        self.port = None
        process, self.process = self.process, None
        if process is None:
            return
        try:
            process.wait(timeout=0.4)
        except subprocess.TimeoutExpired:
            process.terminate()
            try:
                process.wait(timeout=5)
            except subprocess.TimeoutExpired:
                process.kill()
                process.wait()

    def _request(self, path, question=None):
        port, process = self.port, self.process
        if port is None or process is None or process.poll() is not None:
            raise OSError("原项目问答服务不可用")
        connection = http.client.HTTPConnection("127.0.0.1", port, timeout=135 if question is not None else 4)
        try:
            if question is None:
                connection.request("GET", path)
            else:
                body = json.dumps({"question": question}, ensure_ascii=False).encode("utf-8")
                connection.request("POST", path, body, {"Content-Type": "application/json"})
            return json.load(connection.getresponse())
        finally:
            connection.close()

    def status(self):
        return self._request("/api/qa/status")["data"]

    def ask(self, question):
        return self._request("/api/qa", question)
