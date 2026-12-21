"""Verify native WinHTTP over external HTTPS; run installed CLI from unrelated cwd."""
import os
import pathlib
import re
import subprocess
import sys
import tempfile

sys.stdout.reconfigure(encoding="utf-8")
sys.stderr.reconfigure(encoding="utf-8")
cli = pathlib.Path(sys.argv[1]).resolve()
env = dict(os.environ)
env.pop("MINIDORA_SEARCH_ENDPOINT", None)
with tempfile.TemporaryDirectory(prefix="ミニドラ外部試験") as cwd:
    cases = (
        ("What is the capital of Iceland?", "https://en.wikipedia.org/?curid="),
        ("アイスランドの首都は？", "https://ja.wikipedia.org/?curid="),
    )
    general = "--general" in sys.argv[2:]
    if general:
        cases = (("search for WinHttpOpen Microsoft Learn", "learn.microsoft.com"),)
    for text, source in cases:
        provider = ["--search-provider", "general"] if general else []
        r = subprocess.run([str(cli), *provider, "--trace", "--once", text],
                           cwd=cwd, env=env, encoding="utf-8",
                           capture_output=True, timeout=45)
        out = r.stdout + r.stderr
        print(out, end="")
        assert r.returncode == 0 and source in out, out
        assert re.search(r"resolved=true .*web_searches=1 web_sources=[1-9]\d* web_failures=0 .*transport=winhttp", out), out
print("Native Windows general-index retrieval passed." if general else "Native Windows external HTTPS and decision closure passed.")
