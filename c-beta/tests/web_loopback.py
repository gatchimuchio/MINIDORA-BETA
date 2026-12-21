"""Native CLI HTTP integration test. Test service only; runtime remains C."""
import argparse
import json
import os
import pathlib
import re
import subprocess
import sys
import threading
import tempfile
import uuid
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from urllib.parse import parse_qs, urlsplit

sys.stdout.reconfigure(encoding="utf-8")
sys.stderr.reconfigure(encoding="utf-8")
p = argparse.ArgumentParser()
p.add_argument("cli", type=pathlib.Path)
p.add_argument("--portable", action="store_true")
args = p.parse_args()
cli = args.cli.resolve()
token = uuid.uuid4().hex[:10]
subject = "Object" + token
j_subject = "試験物体" + token
value = "17 kg"
seen = []

class Handler(BaseHTTPRequestHandler):
    def log_message(self, *_):
        pass

    def do_GET(self):
        url = urlsplit(self.path)
        q = parse_qs(url.query)
        seen.append((url.path, q))
        if url.path == "/denied":
            self.send_error(403)
            return
        if url.path != "/search" or q.get("format") != ["json"]:
            self.send_error(400)
            return
        query = q.get("q", [""])[0]
        if subject in query:
            result = {"title": subject, "url": "https://example.org/" + token,
                      "content": f"{subject}'s mass is {value}."}
        elif j_subject in query:
            result = {"title": j_subject, "url": "https://example.org/ja/" + token,
                      "content": f"{j_subject}の質量は{value}。"}
        else:
            self.send_error(400)
            return
        data = json.dumps({"results": [result]}, ensure_ascii=False).encode("utf-8")
        self.send_response(200)
        self.send_header("Content-Type", "application/json; charset=utf-8")
        self.send_header("Content-Length", str(len(data)))
        self.end_headers()
        self.wfile.write(data)

env = dict(os.environ)
env.pop("MINIDORA_SEARCH_ENDPOINT", None)
server = ThreadingHTTPServer(("127.0.0.1", 0), Handler)
thread = threading.Thread(target=server.serve_forever, daemon=True)
thread.start()
endpoint = f"http://127.0.0.1:{server.server_port}/search"
portable_dir = tempfile.TemporaryDirectory(prefix="ミニドラ試験") if args.portable else None

def run(*argv):
    r = subprocess.run([str(cli), *argv], capture_output=True, env=env,
                       encoding="utf-8", errors="strict", timeout=25,
                       cwd=portable_dir.name if portable_dir else None)
    out = r.stdout + r.stderr
    print(out, end="")
    assert r.returncode == 0, r
    return out

try:
    for question, expected_query in (
        (f"What is the mass of {subject}?", subject + " mass"),
        (f"{j_subject}の質量は？", j_subject + " 質量"),
    ):
        out = run("--search-endpoint", endpoint, "--trace", "--once", question)
        assert value in out and "https://example.org/" in out, out
        assert re.search(r"resolved=true .*web_searches=1 web_sources=1 web_failures=0 .*web_configured=1 transport=(winhttp|libcurl)", out), out
        assert seen[-1] == ("/search", {"format": ["json"], "q": [expected_query]}), seen
    before = len(seen)
    for command in (
        ("--offline", "--once", f"What is the mass of {subject}?"),
        ("--once", "What is my password?"),
        ("--once", "3kmは何m？"),
    ):
        assert "web_searches=0 web_sources=0 web_failures=0" in run("--search-endpoint", endpoint, "--trace", *command)
    assert len(seen) == before, seen
    out = run("--search-endpoint", endpoint.replace("/search", "/denied"),
              "--trace", "--once", f"What is the mass of {subject}?")
    assert "resolved=false" in out and "web_searches=1 web_sources=0 web_failures=1" in out and "HTTP 403" in out
    if portable_dir:
        memory = pathlib.Path(portable_dir.name) / "記憶.tsv"
        assert "記憶しました" in run("--offline", "--memory", str(memory), "--once", "覚えて: 私の色は青")
        assert "青" in run("--offline", "--memory", str(memory), "--once", "私の色は何？")
        assert "1" in run("--offline", "--memory", str(memory), "--once", "忘れて: 私の色")
    print("Native local HTTP/UTF-8/decision/proxy-isolation controls passed.")
finally:
    server.shutdown()
    server.server_close()
    thread.join()
    if portable_dir:
        portable_dir.cleanup()
