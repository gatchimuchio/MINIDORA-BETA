# Dialogue and writing observations

These are external observations only, not acceptance requirements, training
data, target scores or regression gates. Development requirements are ordinary
natural-language dialogue and text creation. No benchmark question, answer,
rubric or response is embedded in the runtime or product tests. No LLM is used
by the runtime.

## Fixed baseline, 2026-12-23 JST

Product revision: `28c2e2964fdba17fc3f93c32f48b01eee9f83d3a` (implementation
`d4c79cbe6f507e7561da0833d5c50504ff06453e`). Native C17 `WEB=0`, fresh
session per task, same session across both MT-Bench turns, original UTF-8
prompt, no external references, no retries, no prompt or response repair.
The driver invokes the ordinary public `md_chat_turn` API.

| Public dataset | Tasks | Turns | Nonempty replies | API rejected | Internal closure |
|---|---:|---:|---:|---:|---:|
| [WritingBench](https://github.com/X-PLUG/WritingBench) | 1000 | 1000 | 674 | 326 | 61 |
| [MT-Bench](https://github.com/lm-sys/FastChat) English | 80 | 160 | 160 | 0 | 16 |
| [Japanese MT-Bench](https://github.com/Stability-AI/FastChat) full | 80 | 160 | 160 | 0 | 53 |

**None of the above numbers is a writing-quality score or a benchmark
official score.** Internal closure only reports the runtime's decision
status, not correctness. All 326 WritingBench rejections exceeded the
previous API input limit of 8,192 bytes. Japanese MT-bench++ full original
dataset was not located; this run uses the distinct original Japanese
MT-Bench full set instead. WritingBench includes 555 English and 445 Chinese
requests; the latter is outside the currently supported bilingual focus.

Official WritingBench and MT-Bench quality scoring uses external LLM
judges. No evaluation API credential was configured. No official score is
claimed; the runner exports candidate responses for separate grading.
Data and raw responses are not committed to the product. The full execution
counts and dataset, binary, vocabulary and response hashes are recorded in
[evidence/dialogue-writing-baseline](evidence/dialogue-writing-baseline).

## Reproduce (offline product, separate evaluator)

Build the selected Git revision using `make -C c-beta WEB=0`. Build the
test-only driver against that revision's libraries:

```sh
cc -O2 -std=c17 -Wall -Wextra -Wpedantic -Werror -Ic-beta/include \
  c-beta/tests/benchmark_driver.c c-beta/build/libminidora-chat.a \
  c-beta/build/libminidora-decision.a -lm -o /tmp/minidora-bench
```

Acquire the specified public data outside the product checkout:

- WritingBench: `X-PLUG/WritingBench@ae2d5176449b7b769815482641d35926f26793eb`,
  `benchmark_query/benchmark_all.jsonl`, kind `writing`.
- English MT-Bench: `lm-sys/FastChat@587d5cfa1609a43d192cedb8441cac3c17db105d`,
  `fastchat/llm_judge/data/mt_bench/question.jsonl`, kind `en`.
- Japanese MT-Bench: `Stability-AI/FastChat@e37eb28ee490480f6f4989274ed47c55f7dfce82`,
  `fastchat/llm_judge/data/japanese_mt_bench/question_full.jsonl`, kind `ja`.

```sh
python3 c-beta/tests/benchmark_execute.py --driver /tmp/minidora-bench \
  --knowledge c-beta/data/knowledge.tsv --vocabulary c-beta/data/vocabulary.tsv \
  --dataset /path/to/original.jsonl --kind en --out /tmp/minidora-observation \
  --revision "$(git rev-parse HEAD)" --dataset-revision DATASET_COMMIT
```

The runner emits per-turn raw responses, an evaluator-format answer file, and
aggregate status observations. `official_quality_score` is null by design.

## Follow-up observation after document-module implementation

Published implementation [`8e1ae4b`](https://github.com/gatchimuchio/MINIDORA-BETA/commit/8e1ae4b71f682ebe9cde591db11d675f8f836d6d);
the local build revision `c3007499ca3717d515e628ab439bc97978ac877f` and
published commit have the identical source tree
`c06ac0efec06c21494be1d85db59ece3e83cfdc2`. All original inputs were
re-executed without modification, external retrieval, answer data, or grading
feedback. The implementation was committed before examining quality samples.

| Scope | Turns | Baseline returned | Follow-up returned | Baseline internal closure | Follow-up internal closure |
|---|---:|---:|---:|---:|---:|
| WritingBench | 1000 | 674 | 1000 | 61 | 82 |
| English MT-Bench | 160 | 160 | 160 | 16 | 16 |
| Japanese MT-Bench full | 160 | 160 | 160 | 53 | 53 |
| WildBench v2 (single-turn subset) | 748 | 734 | 748 | 48 | 50 |

Total 2,068 original turns per version, no transport errors. Input
rejections were 340 before and zero after. This primarily observes expansion
of input admission; it does **not** establish writing quality or unrestricted
conversation. The full measured records are under
[evidence/dialogue-writing-followup](evidence/dialogue-writing-followup).

WildBench v2 uses the public
[allenai/WildBench dataset](https://huggingface.co/datasets/allenai/WildBench/tree/bf27997/v2)
at revision `bf27997`, file `v2/test-00000-of-00001.parquet`, SHA-256
`e1fbdc5d46deca34e77f92991c23b0476860e26adf2bf28379a3bb3bf00d3ed6`.
Of 1,024 tasks, 748 contain exactly one user message. Those original
user messages were extracted losslessly to the runner's `en` schema,
with the primary tag as category and original task ID. The 276 tasks
with supplied assistant history are excluded because the current public
chat interface cannot inject an externally supplied assistant transcript
as the original role-distinguished context. This is not the full WildBench
score or WB-Score. Reproduce the subset with:

```python
import json
import pyarrow.parquet as pq
rows = pq.read_table("test-00000-of-00001.parquet").to_pylist()
with open("wildbench-single.jsonl", "w", encoding="utf-8") as out:
    for row in rows:
        messages = row["conversation_input"]
        if [m["role"] for m in messages] == ["user"]:
            print(json.dumps({"question_id": row["id"],
                              "category": row["primary_tag"],
                              "turns": [messages[0]["content"]]},
                             ensure_ascii=True), file=out)
```

### Small independent quality review (not official judge results)

After the product changes were fixed, ChatGPT examined a deterministic sample
using Python `random.Random(20261223)`. The official grading API was not
configured. These are qualitative audit scores on the upstream 1–10 scale,
not an official benchmark-wide estimate. The sample was limited to the
writing focus for MT-Bench and WildBench, and to one WritingBench entry
per English/Chinese × original input size (above/below 8,192 bytes)
stratum, sampled in that order. No case was selected by its response.
For each selected case, the reviewed responses from both versions were
compared with user requests and benchmark criteria. A complete failure to
provide the requested artifact receives the minimum score, 1. Rejected calls
are unscored rather than assigned a fictitious official zero.

| Sample | IDs | Baseline quality | Follow-up quality |
|---|---|---|---|
| WritingBench (four cases) | 741, 965, 456, 709 | 1/10 on 2 returned; 2 rejected | 1/10 on 4 returned |
| English MT-Bench writing (four two-turn cases) | 82, 89, 90, 81 | 1/10 on 8 turns | 1/10 on 8 turns |
| Japanese MT-Bench writing (four two-turn cases) | 72, 73, 75, 78 | 1/10 on 8 turns | 1/10 on 8 turns |
| WildBench creative writing/editing (two per category; fresh seed) | 1cc96734723f4953, d4b08bb19ab34d04, 57a9d2de91a64c33, 5517d4e7ad8941b1 | 1/10 on 4 returned | 1/10 on 4 returned |

The WritingBench returned cases were at the floor of each of five
case-specific criteria: no requested document was produced. MT-Bench and
WildBench samples gave generic dialogue, insufficient-evidence responses or
unsupported requests instead of requested artifacts or revisions.
The sampled results are not representative estimates of aggregate performance.
The quality gap remains; expanded input capacity alone did not improve these
sampled writing tasks. No benchmark case, rubric or answer is part of the
implementation, and these observations are not development targets.

Native verification of the source tree: 827 test turns (816 retained,
11 added), Linux and Windows C17 and sanitizer CI
[51167747800](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51167747800),
live WebRun CI
[51167747731](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51167747731),
all jobs successful.
