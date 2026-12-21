"""Verify native WinHTTP over external HTTPS; run installed CLI from unrelated cwd."""
import os
import pathlib
import re
import subprocess
import sys
import tempfile

cli = pathlib.Path(sys.argv[1]).resolve()
env = dict(os.environ)
env.pop("MINIDORA_SEARCH_ENDPOINT", None)
with tempfile.TemporaryDirectory(prefix="ミニドラ外部試験") as cwd:
    for text, source in (
        ("What is the capital of Iceland?", "https://en.wikipedia.org/?curid="),
        ("アイスランドの首都は？", "https://ja.wikipedia.org/?curid="),
    ):
        r = subprocess.run([str(cli), "--trace", "--once", text],
                           cwd=cwd, env=env, encoding="utf-8",
                           capture_output=True, timeout=45)
        out = r.stdout + r.stderr
        print(out, end="")
        assert r.returncode == 0 and source in out, out
        assert re.search(r"resolved=true .*web_searches=1 web_sources=[1-9]\d* web_failures=0 .*transport=winhttp", out), out
print("Native Windows external HTTPS and decision closure passed.")
