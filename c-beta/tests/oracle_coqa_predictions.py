# SPDX-License-Identifier: Apache-2.0
"""Convert exact runtime replies to the upstream CoQA prediction schema."""
import argparse
import json
from pathlib import Path

p = argparse.ArgumentParser()
p.add_argument("--responses", required=True)
p.add_argument("--out", required=True)
a = p.parse_args()
with Path(a.responses).open(encoding="utf-8") as f:
    rows = [json.loads(line) for line in f]
predictions = [
    {"id": row["id"], "turn_id": turn, "answer": reply["answer"]}
    for row in rows
    for turn, reply in zip(row["turn_ids"], row["replies"], strict=True)
]
Path(a.out).write_text(json.dumps(predictions, ensure_ascii=True) + "\n", encoding="utf-8")
