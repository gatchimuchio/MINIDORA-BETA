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
process = "Material" + token
j_process = "試料" + token
reason = "heating rearranges its crystal lattice"
j_reason = "温度が上がって結晶構造が変わった"
chain_subject = "Crystal" + token
new_topic = "Sensor" + token
event_subject = "Explorer" + token
event_recipient = "Archivist" + token
event_conflict = "Surveyor" + token
event_other = "Keeper" + token
j_event_subject = "計測員" + token
j_event_recipient = "記録員" + token
j_event_other = "保管員" + token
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
        extra = []
        if j_event_subject in query:
            result = {"title": j_event_subject, "url": "https://example.org/ja/event/a/" + token,
                      "content": f"{j_event_subject}は{j_event_recipient}に銅製羅針盤を渡した。"}
            extra = [{"title": j_event_subject, "url": "https://example.org/ja/event/b/" + token,
                      "content": f"{j_event_recipient}は{j_event_subject}から銅製羅針盤を受け取った。"},
                     {"title": j_event_subject, "url": "https://example.org/ja/event/conditional/" + token,
                      "content": f"もし{j_event_subject}が{j_event_other}に銅製羅針盤を渡したなら成功した。"}]
        elif event_subject in query:
            result = {"title": event_subject, "url": "https://example.org/event/a/" + token,
                      "content": f"{event_subject} gave {event_recipient} a copper compass. A window opened."}
            extra = [{"title": event_subject, "url": "https://example.org/event/b/" + token,
                      "content": f"{event_subject} gave a copper compass to {event_recipient}."},
                     {"title": event_subject, "url": "https://example.org/event/truncated/" + token,
                      "content": f"{event_subject} gave {event_other} a copper compass..."}]
        elif event_conflict in query:
            result = {"title": event_conflict, "url": "https://example.org/conflict/a/" + token,
                      "content": f"{event_conflict} gave {event_recipient} a copper compass."}
            extra = [{"title": event_conflict, "url": "https://example.org/conflict/b/" + token,
                      "content": f"{event_conflict} gave a copper compass to {event_other}."}]
        elif new_topic in query:
            result = {"title": new_topic, "url": "https://example.org/definition/" + token,
                      "content": f"{new_topic} is an acoustic monitoring instrument. Unrelated device is a bicycle."}
            extra = [{"title": new_topic, "url": "https://example.org/function/" + token,
                      "content": f"{new_topic} uses vibration signals to identify changes. {new_topic}'s mass is 17 kg."}]
        elif chain_subject in query:
            result = {"title": chain_subject, "url": "https://example.org/chain/a/" + token,
                      "content": f"{chain_subject} changes color because the structure of {chain_subject} changes."}
            extra = [{"title": chain_subject, "url": "https://example.org/chain/b/" + token,
                      "content": f"The structure of {chain_subject} changes because the temperature of {chain_subject} rises."}]
        elif process in query:
            result = {"title": process, "url": "https://example.org/reason/" + token,
                      "content": f"An unrelated window opens because the wind blows. {process} changes color because {reason}."}
        elif j_process in query:
            result = {"title": j_process, "url": "https://example.org/ja/reason/" + token,
                      "content": f"{j_reason}ので、{j_process}の色が変わる。"}
        elif subject in query:
            result = {"title": subject, "url": "https://example.org/" + token,
                      "content": f"{subject}'s mass is {value}."}
        elif j_subject in query:
            result = {"title": j_subject, "url": "https://example.org/ja/" + token,
                      "content": f"{j_subject}の質量は{value}。"}
        else:
            self.send_error(400)
            return
        data = json.dumps({"results": [result] + extra}, ensure_ascii=False).encode("utf-8")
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
    # A causal explanation is selected from the actual source relation.
    # An unrelated causal sentence in the same source must not be adopted.
    for question, expected in (
        (f"Why does {process} change color?", reason),
        (f"なぜ{j_process}の色が変わるの？", j_reason),
    ):
        out = run("--search-endpoint", endpoint, "--trace", "--once", question)
        assert expected in out and "https://example.org/" in out and "resolved=true" in out, out
        assert "An unrelated window opens" not in out, out
        assert seen[-1] == ("/search", {"format": ["json"], "q": [question]}), seen
    out = run("--search-endpoint", endpoint, "--trace", "--once", f"Why does {chain_subject} change color?")
    assert "temperature of " + chain_subject + " rises" in out and "/chain/a/" in out and "/chain/b/" in out and "resolved=true" in out, out
    assert "web_searches=1 web_sources=2" in out, out
    out = run("--search-endpoint", endpoint, "--trace", "--once", f"Why does {process} shrink?")
    assert "resolved=false" in out and "do not establish" in out, out
    for question in (f"Describe {new_topic}.", f"Write an article about {new_topic}.", f"Write a paragraph about {new_topic}.", f"I would like a short text about {new_topic}."):
        out = run("--search-endpoint", endpoint, "--trace", "--once", question)
        assert "acoustic monitoring instrument" in out and "vibration signals" in out and "17 kg" in out, out
        assert "/definition/" in out and "/function/" in out and "bicycle" not in out and "resolved=true" in out, out
        assert "web_searches=1 web_sources=2" in out, out
    # A role question uses the same fully accounted source graph as
    # supplied-document reading. A truncated conflicting snippet is not
    # a direct observation, and distinct source URLs are retained.
    event_question = f"Who did {event_subject} give a copper compass to?"
    for question in (event_question, f"To whom did {event_subject} give a copper compass?",
                     f"Search for {event_question}"):
        before = len(seen)
        out = run("--search-endpoint", endpoint, "--trace", "--once", question)
        assert "resolved=true" in out and "web_searches=1 web_sources=3" in out, out
        assert event_recipient in out and "/event/a/" in out and "/event/b/" in out, out
        assert event_other not in out and "/event/truncated/" not in out and "A window opened" not in out, out
        assert len(seen) == before + 1 and seen[-1][1]["q"][0].lower().startswith(("who ", "to whom ")), seen
    out = run("--search-endpoint", endpoint, "--trace", "--once",
              f"Who did {event_conflict} give a copper compass to?")
    assert "resolved=false" in out and "Conflicting" in out and "/conflict/a/" in out and "/conflict/b/" in out, out
    before = len(seen)
    out = run("--search-endpoint", endpoint, "--trace", "--once",
              event_question + " Then write a report based on the result.")
    assert "## Step 2" in out and event_subject in out and event_recipient in out and "/event/a/" in out, out
    report = out.split("## Step 2", 1)[1]
    body, proof = report.split("## Source statements", 1)
    assert "Recorded events and actions" in body and body.count("copper compass") == 1, report
    assert "[S1.1] [S1.2]" in body and "/event/a/" in proof and "/event/b/" in proof, report
    assert "Retrieved answer to" not in body and "Answer:" not in body, report
    assert "resolved=true" in out and "web_searches=1 web_sources=3" in out and len(seen) == before + 1, out
    # Japanese clauses, inverse transfer perspective, source isolation
    # and authoring all traverse the same role/evidence graph.
    j_event_question = f"{j_event_subject}は誰に銅製羅針盤を渡したの？"
    before = len(seen)
    out = run("--search-endpoint", endpoint, "--trace", "--once", j_event_question)
    assert "resolved=true" in out and "web_searches=1 web_sources=3" in out, out
    assert j_event_recipient in out and "/ja/event/a/" in out and "/ja/event/b/" in out, out
    assert j_event_other not in out and "/ja/event/conditional/" not in out and len(seen) == before + 1, out
    assert seen[-1][1]["q"] == [j_event_question], seen
    before = len(seen)
    out = run("--search-endpoint", endpoint, "--trace", "--once", j_event_question + "次に、その結果を報告書にして")
    assert "## 工程 2" in out and "resolved=true" in out and "web_searches=1 web_sources=3" in out, out
    report = out.split("## 工程 2", 1)[1]
    body, proof = report.split("## 根拠となる資料記述", 1)
    assert "銅製羅針盤" in body and body.count("銅製羅針盤") == 1 and "[S1.1] [S1.2]" in body, report
    assert "/ja/event/a/" in proof and "/ja/event/b/" in proof and len(seen) == before + 1, report
    # Compose a new artifact from the accepted public answer, without a
    # second lookup or forwarding the answer/previous document to WebRun.
    before = len(seen)
    out = run("--search-endpoint", endpoint, "--trace", "--once",
              f"What is the mass of {subject}? Then write a report based on the result.")
    assert "## Step 2" in out and value in out and "https://example.org/" in out and "resolved=true" in out, out
    assert "web_searches=1 web_sources=1" in out and len(seen) == before + 1, out
    assert seen[-1] == ("/search", {"format": ["json"], "q": [subject + " mass"]}), seen
    out = run("--search-endpoint", endpoint, "--trace", "--once", f"Prepare a field memo about {new_topic}.")
    assert "field memo" in out and "acoustic monitoring instrument" in out and "vibration signals" in out, out
    assert "web_searches=1 web_sources=2" in out and "resolved=true" in out, out
    before = len(seen)
    for command in (
        ("--offline", "--once", f"What is the mass of {subject}?"),
        ("--once", "What is my password?"),
        ("--once", "3kmは何m？"),
        ("--once", "なぜ私はそんな失敗をするの？"),
        ("--once", "Write an article about my private experiment."),
        ("--once", "I would like a paragraph about my private experiment."),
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
