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
