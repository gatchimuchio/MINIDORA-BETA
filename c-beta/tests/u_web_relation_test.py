"""Known mutable public coordinates must still traverse WebRun when enabled."""
import json
import pathlib
import re
import subprocess
import sys
import threading
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from urllib.parse import parse_qs, urlsplit

cli = pathlib.Path(sys.argv[1]).resolve()
seen = []
class Handler(BaseHTTPRequestHandler):
    def log_message(self, *_):
        pass
    def do_GET(self):
        q = parse_qs(urlsplit(self.path).query).get("q", [""])[0]
        seen.append(q)
        if urlsplit(self.path).path=="/denied":
            self.send_error(403)
            return
        if "ノルウェー" not in q or "首都" not in q:
            self.send_error(400)
            return
        record = {"results": [{"title": "ノルウェー",
                               "url": "https://example.org/verified-geography",
                               "content": "ノルウェーの首都はオスロです。"}]}
        data = json.dumps(record, ensure_ascii=False).encode("utf-8")
        self.send_response(200)
        self.send_header("Content-Type", "application/json; charset=utf-8")
        self.send_header("Content-Length", str(len(data)))
        self.end_headers()
        self.wfile.write(data)

with ThreadingHTTPServer(("127.0.0.1", 0), Handler) as server:
    t = threading.Thread(target=server.serve_forever, daemon=True)
    t.start()
    endpoint = f"http://127.0.0.1:{server.server_port}/search"
    def run(question, *extra):
        r = subprocess.run([str(cli), "--trace", "--search-endpoint", endpoint,
                            *extra, "--once", question], capture_output=True,
                           encoding="utf-8", timeout=30)
        return r.returncode, r.stdout + r.stderr
    rc, out = run("ノルウェーの首都は？", "--web")
    assert rc == 0 and "オスロ" in out and "https://example.org/verified-geography" in out, out
    assert re.search(r"resolved=true .*web_searches=1 web_sources=[1-9]\d* web_failures=0", out), out
    assert len(seen) == 1, seen
    rc, out = run("ノルウェーの首都は？", "--offline")
    assert rc == 0 and "オスロ" in out and "web_searches=0" in out and len(seen) == 1, out
    rc, out = run("私の住所は？", "--web")
    assert "web_searches=0" in out and len(seen) == 1, out
    rc, out = run("フランスの首都は？", "--web")
    assert rc == 0 and "パリ" in out and "web_searches=0" in out and len(seen) == 1, out
    rc, out = run("ノルウェーの首都は？", "--web", "--search-endpoint", endpoint.replace("/search", "/denied"))
    assert rc == 0 and "オスロ" in out and "未確認" in out and "web_failures=1" in out and len(seen) == 2, out
    server.shutdown()
print("public-relation online/offline/private/curated/fallback: 5/5")
