# Dialogue and writing observations

Development follows benchmark task requirements directly to acquire reusable
capabilities, then uses official scoring at suitable intervals as a scale
of current capability. Scores are not the product objective. Historical
verification records below preserve their original context. No benchmark
question, answer, rubric or response is embedded in the runtime or product
tests. No LLM is used by the runtime.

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

## Independent code-checked observations — 2026-12-23 JST

The owner replaced externally LLM-judged observations with public benchmark
checkers and fixed reference data. The following are measured on the already
published implementation `8e1ae4b71f682ebe9cde591db11d675f8f836d6d`,
before subsequent reference-document feature additions. Runtime is native
C17, offline, fresh session per task, retained session across turns. The
unchanged prior driver SHA-256 is
`42197aca64f04fc10aaf71a95953a45d9f5a802cd1475b82ae221e712b1ba0f1`.

| Public evaluation | Scope | Measured score |
|---|---|---|
| CoQA | 500 development-set conversations, 7,983 questions | Official F1 0.6%, EM 0.0% (rounded by upstream) |
| Multi-IF | 4,501 conversations, 13,447 present turns; 32,070 checks | Pooled prompt strict 7.63%, instruction strict 26.06%, prompt loose 7.98%, instruction loose 26.35%, pooled four-metric mean 17.00% |
| COLLIE | 2,080 released data instances, 1,435 unique prompts | Single-response pass 102/2,080 = 4.90% |

All 23,510 inputs returned a native reply, with zero transport/API rejections
and zero external queries. Reply existence is not correctness. No reference
answers, constraints or labels were passed to the product. No LLM judge was
used. Scores are local observations according to the public checker, not
certified leaderboard submissions or general measures of arbitrary writing
quality. CoQA's EM/F1 compare reference strings; Multi-IF/COLLIE measure
verifiable stated constraints, not whether every semantic goal is fulfilled.

Multi-IF per-turn four-metric means (upstream checker and aggregation):
23.13%, 17.21%, and 11.62%. English-only pooled mean is 13.96%
(2,714 turns); Japanese is not included in this public dataset. Other
languages are reported in the machine-readable result, not treated as
currently supported product languages. The actual released CSV has 56
missing third turns; the upstream evaluator skips absent prompts.
Do not impute 13,503 executed turns. The upstream statistical language
detector was seeded (0), and Python's random generator seeded (0);
no semantic judge was substituted. All checkers executed with zero
exceptions. The COLLIE sanity check accepted every provided example; the
repeated prompt texts in the released instances produced identical native
answers across instances. No retry, best-of-N or selective filtering was used.

### Reproduction

Input data, checker code and evaluated outputs are separate from the
product. Do not incorporate the data, prompts or check metadata into the
implementation or acceptance tests. Reproduction harness:
`tests/oracle_benchmark_execute.py`, `tests/oracle_benchmark_score.py`,
`tests/oracle_coqa_predictions.py`. Use the native framed driver described
above, at the measured revision (do not use a newer product binary).

- CoQA: [Stanford public development data](https://downloads.cs.stanford.edu/nlp/data/coqa/coqa-dev-v1.0.json)
  and [official evaluator](https://downloads.cs.stanford.edu/nlp/data/coqa/evaluate-v1.0.py).
  Dataset SHA-256 `dfa367a9733ce53222918d0231d9b3bedc2b8ee831a2845f62dfc70701f2540a`;
  evaluator SHA-256 `d42f70d686abc724a9169947a487f4509087ee69804277cc73950682cb700b4d`.
  The first user turn is `Passage: <source>\nQuestion: <first question>`;
  subsequent user questions are verbatim, with the real previous model
  answers in session state, no reference-answer history. Pass the entire
  emitted answer to the original scorer without answer extraction.
- Multi-IF: [source](https://github.com/facebookresearch/Multi-IF)
  checker commit `1cdb53ed18499ad729e0766e5d3099dd5344406f` and
  [public CSV](https://huggingface.co/datasets/facebook/Multi-IF/blob/main/multiIF_20241018.csv)
  SHA-256 `6c588af031fe67b17c535b9ba0ccc14a1b9d77b4faf88c294f83aaa5a3000018`.
  Pass each present original user message directly, with the prior generated
  replies retained. Use its unmodified `gen_acc_strict`, `gen_acc_loose` and
  `parse_result`; pooled figures combine turns and explicitly differ from
  any vendor's generation settings or aggregation protocol.
- COLLIE: [original released repository](https://github.com/princeton-nlp/Collie)
  commit `efce1c882e995cca65e1244545167a95dba72df9`, `data/all_data.dill`
  SHA-256 `d8cf6e5447eea9457d7691c89a773ce5b512f3da1417f3480497997cab541009`.
  Use the dataset's original prompt and `constraint.check(response,targets)`
  on the exact answer. The shipped file contains 2,080 instances (other paper
  revisions may describe smaller configurations). This is a one-response
  instance-weighted observation on that file, not the original sampled
  20-trial experiment.

Python checker dependencies only (not product dependencies): dill 0.3.8,
rich 13.9.4, NLTK 3.9.1 (punkt and punkt_tab data), langdetect 1.0.9,
pythainlp 5.1.2, emoji 2.14.1, NumPy, SciPy, pandas.
Set PYTHONPATH to the external evaluator checkouts and dependencies and
NLTK_DATA to the downloaded resources. These are CPU-only checkers.

```sh
python3 c-beta/tests/oracle_benchmark_execute.py \
 --kind multi-if --data /external/multiIF_20241018.csv \
 --driver /tmp/minidora-bench --knowledge c-beta/data/knowledge.tsv \
 --vocabulary c-beta/data/vocabulary.tsv --out /tmp/multi-if \
 --revision 8e1ae4b71f682ebe9cde591db11d675f8f836d6d
python3 c-beta/tests/oracle_benchmark_score.py --kind multi-if \
 --data /external/multiIF_20241018.csv --responses /tmp/multi-if/responses.jsonl \
 --out /tmp/multi-if/score.json
# For coqa: execute with --kind coqa and the original dev JSON, then:
python3 c-beta/tests/oracle_coqa_predictions.py \
 --responses /tmp/coqa/responses.jsonl --out /tmp/coqa/predictions.json
python3 /external/evaluate-v1.0.py --data-file /external/coqa-dev-v1.0.json \
 --pred-file /tmp/coqa/predictions.json
# For COLLIE: use --kind collie with the original all_data.dill in both scripts.
```

[evidence/oracle-observation-20261223](evidence/oracle-observation-20261223)
contains aggregate scores, full execution counts and source/output hashes.
Raw requests, predictions and reference data are intentionally not committed.
The historical observations do not determine implementation design. The
additional owner-directed gate is recorded below.


## Official scoring feasibility audit — 2026-12-23 JST

The owner's instruction is to seek full marks without treating a benchmark
as the product purpose. Multi-IF and COLLIE retain 100% as the requested
target. CoQA's unchanged official evaluator averages the maximum match over
the other references after excluding each individual reference. For any turn
with multiple references and no duplicate normalized answer, the EM score
of any single response is at most (n-1)/n. F1 has the corresponding
non-perfect condition when normalized token multisets have no duplicate.
An aggregate-only audit of the released development references establishes:

- 7,983 turns; 499 turns cannot yield EM 100% for any single answer.
- Exact theoretical aggregate EM ceiling: **98.4373042715771%**.
- 497 turns cannot yield F1 100% for any single answer.

This is a limitation of the scoring rule, not of the product. It does not
excuse any gap below the ceiling. No references, questions, answer strings,
or scoring labels from the audit are used for implementation; the checker
and dataset are unchanged. No altered scoring is called an official score.

## Follow-up — integrated source composition, reading and format contracts

Implementation [65fc7db](https://github.com/gatchimuchio/MINIDORA-BETA/commit/65fc7dbfd636b9e4ea17edc62b5c43328bdb801a)
and local tested revision `eada6532a80bf40aeb88ea4ec46ce616e80f8fd8` share
the exact source tree `aa8f1557f031304cb0b5276c7eca2e54fbb4ddb2`.
The native public API was evaluated on the same complete public released
datasets, with the same driver source, official checkers, inputs and
seeds, no external retrieval, no answer repair, and no reference history.

| Evaluation | Prior | Current | Difference |
|---|---:|---:|---:|
| CoQA EM | 0.0% | 0.1% | +0.1 pp |
| CoQA F1 | 0.6% | 0.5% | -0.1 pp |
| Multi-IF pooled four-metric mean | 17.0042% | 17.0042% | 0 pp |
| COLLIE pass | 102/2080 (4.9038%) | 102/2080 (4.9038%) | 0 |

All 23,510 turns produced replies; no transport rejects or WebRun calls.
CoQA publishes metrics rounded to one decimal. This implementation has
not achieved the requested benchmark results: the official CoQA F1
decreased slightly despite additional local reading functionality, while
the other evaluations are unchanged. The reading implementation handles
explicit attribute/event coordinates, not arbitrary source narratives;
bilingual generation and finite contract solving are far short of diverse
multilingual and general constraint satisfaction. The observed failure is
retained rather than redefining the scores, switching evaluators, or adding
benchmark-specific paths. The functional completion ledger remains open.

[Aggregate reproducibility records](evidence/oracle-observation-20261223-source-composition)
include the unchanged data hashes, exact driver and output hashes, counts,
scores and aggregate scoring ceiling. Neither raw requests nor references
nor model replies are committed.

## Follow-up — integrated authorship and document semantics (2026-12-23 JST)

Implementation [d31b0104](https://github.com/gatchimuchio/MINIDORA-BETA/commit/d31b0104fc30e86cee66182cf21393b17db0d0bd)
has the exact content tree `46ea30e613f1bde1c0a3de2b4a600326a9fad504`
used by measurement revision `8c3d503c39a81e50d4d22811579cd03f649997a8`.
The unchanged official checkers observed the exact public API replies:
no external AI, answer repair, WebRun, or benchmark-specific processing.

| Official evaluation | Previous | Current |
|---|---:|---:|
| CoQA EM | 0.1% | 0.1% |
| CoQA F1 | 0.5% | 0.5% |
| Multi-IF pooled four-metric mean | 17.0042% | 17.0042% |
| COLLIE | 102/2080 (4.9038%) | 102/2080 (4.9038%) |

All 23,510 turns returned without transport errors. CoQA internal decision
closure increased from 48 to 52 of 7,983 turns; this is not official accuracy.
There is no increase in reported official scores. Native independent dialogue
acceptance increased from 989 to 1,026 turns, all passing locally. The
fundamental gap is broad semantic comprehension and productive content
realization under combined constraints, not a need to match test wording.
No target score is met; CoQA's mathematical EM ceiling remains 98.4373042715771%.
The product remains in progress.

[Aggregate reproducibility records](evidence/oracle-observation-20261223-author-reading)
contain the data, driver and output hashes, execution counts and exact scores.
No evaluation content or answer keys were incorporated into implementation.

## Follow-up — unified output adoption and form realization (2026-12-23 JST)

Implementation [033336949](https://github.com/gatchimuchio/MINIDORA-BETA/commit/0333369492e290cd9eed6237ab08b98559877d62)
has the exact content tree `504c147631522bc5388a02c881db29610f9f228e`
used by measurement revision `f24db63e61fd2356740f9e34849f6c51a4d25646`.
The unchanged checkers evaluated the exact public native API replies, with
no external AI, WebRun, answer repair, or benchmark-specific implementation.

| Official evaluation | Previous | Current |
|---|---:|---:|
| CoQA EM | 0.1% | 0.1% |
| CoQA F1 | 0.5% | 0.5% |
| Multi-IF pooled four-metric mean | 17.0042% | 17.0042% |
| COLLIE | 102/2080 (4.9038%) | 102/2080 (4.9038%) |

All 23,510 inputs returned replies without transport errors. Internal decision
closures also remain 52/7,983, 1,231/13,447 and 0/2,080 respectively.
These are not scores. The changes address output-contract propagation,
source ownership, constrained partitioning, selection among equivalent
author surfaces and Unicode measurement. Independent dialogue acceptance
increased from 1,026 to 1,044 cases, all passing locally, with additional
pure-form checks. The unchanged official metrics show that expanding
realization alone does not solve the substantive content/meaning gap.
No target is achieved. Do not redefine the task, replace the evaluators,
or encode benchmark material; retain the requirements-led completion gate.

[Aggregate evidence and hashes](evidence/oracle-observation-20261223-form-realization)
include all counts and official scores; the CoQA reference-agreement
ceiling is unchanged. Evaluation text and references are not committed.

## Follow-up — lexical clause graph (2026-12-23 JST)

Implementation [797e2b526](https://github.com/gatchimuchio/MINIDORA-BETA/commit/797e2b526f7070bbc4bf136d21ecf23fe5ce34c9)
has the exact content tree `adb9b780c8de70bab12814885630f98eeea58982`
used by measurement revision `eac8936eec8c49b923f471308db6f6c85bdef9cb`.
All evaluation inputs, official checkers and transport were unchanged.
No external AI, answer repair, WebRun or benchmark-specific implementation
participated in these closed-material/output-contract evaluations.

| Official evaluation | Previous | Current |
|---|---:|---:|
| CoQA EM | 0.1% | 0.5% |
| CoQA F1 | 0.5% | 0.9% |
| Multi-IF pooled four-metric mean | 17.0042% | 17.0042% |
| COLLIE | 102/2080 (4.9038%) | 102/2080 (4.9038%) |

All 23,510 inputs returned replies without transport errors. Internal
decision closures were 99/7,983 (previously 52), 1,231/13,447 and 0/2,080.
Closure is not accuracy. The general English inflection candidate table
and source-local clause graph extend the actual document-reading
mechanism; they do not constitute a general language understanding
system. CoQA improves, but all requested maximum-score gates remain
unmet (CoQA official EM has an inherent 98.4373042715771% ceiling).
Multilingual comprehension, discourse, productive generation and
constructive realization of compound requirements remain open.

[Aggregate evidence and hashes](evidence/oracle-observation-20261223-clause-graph)
contain the exact official scores, execution counts and data/driver/output
hashes. No evaluation material or reference answers are committed.

## Follow-up — bidirectional clause realization and integrated event content (2026-12-23 JST)

Implementation [557bcc5f](https://github.com/gatchimuchio/MINIDORA-BETA/commit/557bcc5f041c0ef2cd5bc6a0625a9c1210980b73)
has exact content tree `086bec17a4539b7b445095159f146642533b7902`
used by measurement revision `d8e9a986149c1ae2d7f2988816d76ee4ea812e8f`.
The unchanged official checkers evaluated unaltered public native API
replies. No evaluation examples, reference answers, external AI, WebRun
or answer repair were used in the implementation or scoring.

| Official evaluation | Previous | Current |
|---|---:|---:|
| CoQA EM | 0.5% | 0.4% |
| CoQA F1 | 0.9% | 0.8% |
| Multi-IF pooled four-metric mean | 17.0042% | 17.0042% |
| COLLIE | 102/2080 (4.9038%) | 102/2080 (4.9038%) |

All 23,510 inputs returned without transport errors. Internal
decision closures were 92/7,983 (previously 99), 1,233/13,447
(previously 1,231), and 0/2,080. Closure is not correctness.
The CoQA score decreased by 0.1 percentage point on both metrics;
Multi-IF and COLLIE are unchanged. This regression is retained,
not replaced by a local measure. Changes to clause grammar and
aspect matching affect which readings can be adopted, but a causal
attribution of the aggregate regression to a particular change
has not been established. Independent functional acceptance
increased from 1,065 to 1,091 cases, all passing locally.
All requested maximum scores remain unmet; the CoQA official EM
ceiling is 98.4373042715771%. Neither the benchmark observation
nor local acceptance closes the product requirements.

[Aggregate evidence and hashes](evidence/oracle-observation-20261223-meaning-realization)
record the original input checksums, driver and reply hashes,
execution counts and official aggregate scores.


## Follow-up — dimensioned writing and scoped generation (2026-12-23 JST)

Implementation [3fe2eb83](https://github.com/gatchimuchio/MINIDORA-BETA/commit/3fe2eb83d513cba36d7dc880074f6b62a6a359b5)
was compiled directly at that exact commit using the ordinary framed
driver in [independent benchmark CI 51247080569](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51247080569).
The evaluator-only workflow was placed on a separate branch, not merged
into main. All dataset hashes were checked against the previously fixed
values, and the original public checkers and seeds were retained. No
benchmark inputs or reference answers entered implementation or product
tests, and no candidate output was altered.

| Official evaluation | Previous | Current |
|---|---:|---:|
| CoQA EM | 0.4% | 0.4% |
| CoQA F1 | 0.8% | 0.8% |
| Multi-IF pooled four-metric mean | 17.004165946948664% | 17.00104776796519% |
| COLLIE | 102/2080 (4.9038%) | 102/2080 (4.9038%) |

All 23,510 responses returned; zero rejected, zero transport errors,
zero runtime WebRun calls. Internal closures: 92/7,983, 1,233/13,447,
0/2,080. The Multi-IF decrease is approximately 0.0031 percentage
point; no causal attribution to a specific code change is established.
The independent functional acceptance suite passed all 1,103 cases,
but the actual maximum-score and product-readiness requirements remain
unmet. CoQA official EM mathematical ceiling remains 98.4373042715771%.

[Aggregate observation records](evidence/oracle-observation-20261223-dimensioned-writer)
contain execution counts/hashes and aggregate scores extracted from the
CI logs. Complete original aggregate score files are retained as the
[CoQA artifact 17626157669](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51247080569/artifacts/17626157669),
[Multi-IF artifact 17626237744](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51247080569/artifacts/17626237744),
and [COLLIE artifact 17626766902](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51247080569/artifacts/17626766902).
No raw prompts or answers are included in those artifacts or the repository.


## Follow-up — coordinated source discourse (2026-12-23 JST)

The identical product commit
[7f1f0dad](https://github.com/gatchimuchio/MINIDORA-BETA/commit/7f1f0dad69dd89966a2ff2221a9716ac389b4249) was measured in
[independent benchmark CI 51248660810](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51248660810)
with the same original data hashes, checkers, seeds and public API.
The evaluator-only branch selects that exact implementation; no
benchmark inputs or checker metadata enter the product implementation.

| Official evaluation | Previous | Current |
|---|---:|---:|
| CoQA EM | 0.4% | 0.4% |
| CoQA F1 | 0.8% | 0.9% |
| Multi-IF pooled four-metric mean | 17.00104776796519% | 17.00104776796519% |
| COLLIE | 102/2080 (4.9038%) | 102/2080 (4.9038%) |

All 23,510 turns returned exact replies with no rejection, transport
error or WebRun calls. Internal closures: 100/7,983 (previous 92),
1,233/13,447, 0/2,080. The original scorer is not modified; the CoQA EM
ceiling remains 98.4373042715771%. Neither the small score movement
nor the 1,112 passing native test turns establishes product completion.
Maximum score requirements remain unmet.

[Aggregate observation records](evidence/oracle-observation-20261223-discourse-groups)
contain the execution records and aggregate scores from CI logs.
Full score artifacts: [CoQA 17627323382](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51248660810/artifacts/17627323382),
[Multi-IF 17627219021](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51248660810/artifacts/17627219021),
[COLLIE 17628125536](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51248660810/artifacts/17628125536).
No prompts or reference answers are committed.


## Follow-up — owned workflow results (2026-12-23 JST)

Exact implementation [6f25d8af](https://github.com/gatchimuchio/MINIDORA-BETA/commit/6f25d8af98e7b65659b73fb53247afd5ac424e0c)
was measured in [independent CI 51251309890](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51251309890)
with identical verified public data hashes, original checkers,
ordinary public API and original seeds. The evaluator-only workflow
is isolated from main and the product implementation.

| Official evaluation | Previous | Current |
|---|---:|---:|
| CoQA EM | 0.4% | 0.4% |
| CoQA F1 | 0.9% | 0.9% |
| Multi-IF pooled four-metric mean | 17.00104776796519% | 17.00104776796519% |
| COLLIE | 102/2080 (4.9038%) | 102/2080 (4.9038%) |

All 23,510 turns returned unmodified outputs with zero rejected turns,
transport errors or runtime WebRun calls. Internal closures: 100/7,983,
1,233/13,447 and 0/2,080. Maximum-score requirements are still unmet,
even though 1,134 requirements/regression cases pass. Neither score nor
local acceptance closes product requirements. CoQA official EM ceiling
remains 98.4373042715771%.

[Aggregate observations](evidence/oracle-observation-20261223-workflow-owners)
record execution counts and hashes and aggregate scores from successful
job logs. Full score artifacts: [CoQA 17628583015](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51251309890/artifacts/17628583015),
[Multi-IF 17628511634](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51251309890/artifacts/17628511634),
[COLLIE 17628767266](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51251309890/artifacts/17628767266).
No benchmark questions or reference answers entered implementation.


## Follow-up — conditional workflow execution (2026-12-23 JST)

Implementation [4977bee4](https://github.com/gatchimuchio/MINIDORA-BETA/commit/4977bee40518ec8bcb02af8a48c2e189dbd78622) measured in
[independent CI 51252568111](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51252568111) using the exact same
fixed-checker, unchanged public data, seed, and ordinary API.

| Official evaluation | Previous | Current |
|---|---:|---:|
| CoQA EM | 0.4% | 0.4% |
| CoQA F1 | 0.9% | 0.9% |
| Multi-IF pooled four-metric mean | 17.00104776796519% | 17.00104776796519% |
| COLLIE | 102/2080 (4.9038%) | 102/2080 (4.9038%) |

All 23,510 turns returned; zero rejections, transport errors or runtime
WebRun calls. Internal closures: 100/7,983, 1,233/13,447 and 0/2,080.
Aggregate scores remained identical to the prior observation (response
record hashes are retained separately for each revision). Requested
maximum scores remain unmet (CoQA official EM ceiling 98.4373042715771%).
1,144 regression/requirement turns passed; not a claim of product completion.

[Aggregate evidence](evidence/oracle-observation-20261223-workflow-guards).
Full score artifacts: [CoQA 17629006796](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51252568111/artifacts/17629006796),
[Multi-IF 17627714003](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51252568111/artifacts/17627714003),
[COLLIE 17629227644](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51252568111/artifacts/17629227644).
No benchmark contents were used in development.


## Follow-up — explicit discourse relationships (2026-12-23 JST)

Implementation [0dc6167b](https://github.com/gatchimuchio/MINIDORA-BETA/commit/0dc6167b47c762c8d8f3645cc8756d9e25cca767)
measured in [independent CI 51253635625](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51253635625) on identical
fixed-checker datasets and ordinary API.

| Official evaluation | Previous | Current |
|---|---:|---:|
| CoQA EM | 0.4% | 0.5% |
| CoQA F1 | 0.9% | 0.9% |
| Multi-IF pooled four-metric mean | 17.00104776796519% | 17.00104776796519% |
| COLLIE | 102/2080 (4.9038%) | 102/2080 (4.9038%) |

All 23,510 turns returned; zero rejections, transport errors or runtime
WebRun calls. Internal closures: 101/7,983, 1,233/13,447 and 0/2,080.
The official CoQA EM score increased by 0.1 percentage point (rounded
official output). Other scores remained unchanged. This is an observed
diagnostic change, not the product's completion criterion. Maximum
scores remain unmet (CoQA official EM ceiling 98.4373042715771%).
1,156 independent regression/requirement turns passed.

[Aggregate evidence](evidence/oracle-observation-20261223-discourse-edges).
Full score artifacts: [CoQA 17628328778](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51253635625/artifacts/17628328778),
[Multi-IF 17628509803](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51253635625/artifacts/17628509803),
[COLLIE 17630415124](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51253635625/artifacts/17630415124).
No benchmark prompts or answers were used as development material.


## Follow-up — shared discourse semantics (2026-12-23 JST)

Implementation [1be25136](https://github.com/gatchimuchio/MINIDORA-BETA/commit/1be251364d53bcb5b5358e44484a80285bd2f7f9) measured on
[independent CI 51254933959](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51254933959) with the same fixed public
data, original checkers and ordinary API.

| Official evaluation | Previous | Current |
|---|---:|---:|
| CoQA EM | 0.5% | 0.5% |
| CoQA F1 | 0.9% | 0.9% |
| Multi-IF pooled four-metric mean | 17.00104776796519% | 17.00104776796519% |
| COLLIE | 102/2080 (4.9038%) | 102/2080 (4.9038%) |

All 23,510 turns returned, zero rejected inputs, transport errors, or
runtime WebRun calls. Internal closures: 101/7,983, 1,233/13,447,
0/2,080. All maximum-score requirements remain unmet (CoQA official
EM ceiling 98.4373042715771%); 1,163 normal-entry regression/requirement
passes do not imply general language capability.

[Aggregate evidence](evidence/oracle-observation-20261223-shared-discourse).
Full artifacts: [CoQA 17629838254](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51254933959/artifacts/17629838254),
[Multi-IF 17630157605](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51254933959/artifacts/17630157605),
[COLLIE 17630241129](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51254933959/artifacts/17630241129).
No benchmark-specific input or reference answers used in development.


## Follow-up — source-local participant identity (2026-12-23 JST)

Implementation [2b948b84](https://github.com/gatchimuchio/MINIDORA-BETA/commit/2b948b84996dacc561018961d0c709a67455f1d8) measured in
[independent CI 51257358121](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51257358121) with unchanged fixed public
datasets, ordinary API, checkers and seed.

| Official evaluation | Previous | Current |
|---|---:|---:|
| CoQA EM | 0.5% | 0.5% |
| CoQA F1 | 0.9% | 0.9% |
| Multi-IF pooled four-metric mean | 17.00104776796519% | 17.00104776796519% |
| COLLIE | 102/2080 (4.9038%) | 102/2080 (4.9038%) |

All 23,510 turns returned; zero rejections, runtime WebRun calls or
transport errors. Internal closures were 102/7,983 (previous 101),
1,233/13,447 and 0/2,080. No official score changed. Maximum attainable
scores remain unmet (CoQA official EM ceiling 98.4373042715771%).
All 1,180 independent requirement/regression turns passed; this does
not establish product completion.

[Aggregate evidence](evidence/oracle-observation-20261223-source-identity).
Full artifacts: [CoQA 17629459860](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51257358121/artifacts/17629459860),
[Multi-IF 17631536054](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51257358121/artifacts/17631536054),
[COLLIE 17631435538](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51257358121/artifacts/17631435538).
No benchmark-specific input or reference answers were used in development.


## Follow-up — contract-aware productive rewrite (2026-12-23 JST)

Implementation [31d307ba](https://github.com/gatchimuchio/MINIDORA-BETA/commit/31d307bafae7a6825952bbb9576537ccc68495ff) measured by
[independent CI 51259302364](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51259302364) with unchanged fixed
datasets, ordinary API, checkers and seed.

| Official evaluation | Previous | Current |
|---|---:|---:|
| CoQA EM | 0.5% | 0.5% |
| CoQA F1 | 0.9% | 0.9% |
| Multi-IF pooled four-metric mean | 17.00104776796519% | 17.00104776796519% |
| COLLIE | 102/2080 (4.9038%) | 102/2080 (4.9038%) |

All 23,510 turns returned; zero rejections, runtime WebRun calls or
transport errors. Internal closures 102/7,983, 1,233/13,447 and 0/2,080,
unchanged. Maximum attainable scores remain unmet (CoQA EM ceiling
98.4373042715771%). All 1,193 independent requirement/regression turns
passed; this is not product completion.

[Aggregate evidence](evidence/oracle-observation-20261223-productive-rewrite).
Full artifacts: [coqa 17632520491](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51259302364/artifacts/17632520491), [multi-if 17632320594](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51259302364/artifacts/17632320594), [collie 17631372758](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51259302364/artifacts/17631372758).
No benchmark-specific input or reference answers were used in development.


## Follow-up — retained output and versioned document contracts (2026-12-23 JST)

Implementation [bd89b916](https://github.com/gatchimuchio/MINIDORA-BETA/commit/bd89b916b74358e93b2adc184bfb0290359d836b) measured by
[independent CI 51262941746](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51262941746) with unchanged fixed
datasets, ordinary API, checkers and seed.

| Official evaluation | Previous | Current |
|---|---:|---:|
| CoQA EM | 0.5% | 0.5% |
| CoQA F1 | 0.9% | 0.9% |
| Multi-IF pooled four-metric mean | 17.00104776796519% | 17.00104776796519% |
| COLLIE | 102/2080 (4.9038%) | 102/2080 (4.9038%) |

All 23,510 turns returned; zero rejections, runtime WebRun calls or
transport errors. Internal closures 102/7,983, 1,233/13,447 and 0/2,080,
unchanged. Maximum attainable scores remain unmet (CoQA EM ceiling
98.4373042715771%). All 1,248 independent requirement/regression turns
passed; this does not establish general language capability.

[Aggregate evidence](evidence/oracle-observation-20261223-retained-output).
Full artifacts: [coqa 17633855220](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51262941746/artifacts/17633855220), [multi-if 17633511201](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51262941746/artifacts/17633511201), [collie 17633203017](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51262941746/artifacts/17633203017).
No benchmark-specific input or reference answers were used in development.


## Follow-up — curated bilingual lexical concepts (2026-12-23 JST)

Implementation [1a665cdf](https://github.com/gatchimuchio/MINIDORA-BETA/commit/1a665cdf3a5127d730169f296963728227d813e9) passed native and actual WebRun CI (1,253 ordinary independent
requirements/regression dialogue turns). [Fixed independent checker run
51266668984](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51266668984)
completed all three jobs.

| Official evaluation | Previous | Current |
|---|---:|---:|
| CoQA EM | 0.5% | 0.5% |
| CoQA F1 | 0.9% | 0.9% |
| Multi-IF pooled four-metric mean | 17.00104776796519% | 17.00104776796519% |
| COLLIE | 102/2080 (4.9038%) | 102/2080 (4.9038%) |

All 23,510 turns returned; 0 API rejections, runtime WebRun calls or transport errors. Internal closures 102/7,983, 1,233/13,447 and 0/2,080 remained unchanged. [Aggregate evidence](evidence/oracle-observation-20261223-lexical-concepts). Maximum attainable public scores remain unmet (CoQA EM ceiling 98.4373042715771%). No benchmark question, answer,
checker rule or individual response was used in this construction.


## Follow-up — compositional lexical concepts (2026-12-23 JST)

Implementation [04f11411](https://github.com/gatchimuchio/MINIDORA-BETA/commit/04f1141141e73d36c6e9bd745ab4e8733d11b51d) passed native and actual WebRun CI (1,264
independent ordinary-entry turns). [Independent observation 51270018592](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51270018592)
completed all jobs on the exact product revision with unchanged checkers and
verified lexical asset digest.

| Official evaluation | Previous | Current |
|---|---:|---:|
| CoQA EM | 0.5% | 0.5% |
| CoQA F1 | 0.9% | 0.9% |
| Multi-IF pooled four-metric mean | 17.00104776796519% | 17.00104776796519% |
| COLLIE | 102/2080 (4.9038%) | 102/2080 (4.9038%) |

All 23,510 inputs returned; zero API rejections, runtime WebRun calls or transport errors. Internal closures 104/7,983 (+2), 1,235/13,447 (+2), and 0/2,080 (unchanged), which do not measure correctness. Maximum attainable public scores remain unmet (CoQA EM ceiling 98.4373042715771%). [Aggregate evidence](evidence/oracle-observation-20261223-compositional-lexicon).
No benchmark-specific input, answer, individual response or checker rule
was used as implementation material.


## Follow-up — Japanese source-local discourse (2026-12-23 JST)

Implementation [e5958ce4](https://github.com/gatchimuchio/MINIDORA-BETA/commit/e5958ce40b9bbacb08f279641d64487e1aed63a9) passed 1,276 independent dialogue requirements/regressions and native/live CI. [Independent checker run 51274211157](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51274211157) completed all three jobs using unchanged datasets, checker code, seed, ordinary API and verified lexicon digest.

| Official evaluation | Previous | Current |
|---|---:|---:|
| CoQA EM | 0.5% | 0.5% |
| CoQA F1 | 0.9% | 0.9% |
| Multi-IF pooled four-metric mean | 17.00104776796519% | 17.00104776796519% |
| COLLIE | 102/2080 (4.9038%) | 102/2080 (4.9038%) |

All 23,510 inputs returned; zero API rejections, runtime WebRun calls or transport errors. Internal closures 104/7,983, 1,235/13,447, 0/2,080, unchanged. Maximum attainable scores remain unmet (CoQA EM ceiling 98.4373042715771%). [Aggregate evidence](evidence/oracle-observation-20261223-japanese-discourse). No benchmark question, answer, individual response or checker-specific adaptation was used in construction.


## Follow-up — attributed proposition and purpose semantics (2026-12-23 JST)

Implementation [fbc0ba7a](https://github.com/gatchimuchio/MINIDORA-BETA/commit/fbc0ba7a19524da6fabe5543920491a865889ad6) passed all 1,299 independent normal-entry requirement and regression turns. [Independent fixed-oracle CI 51277067731](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51277067731) used the unchanged official datasets, checker code, seed and normal API, and verified the lexical asset digest.

| Official evaluation | Previous | Current |
|---|---:|---:|
| CoQA EM | 0.5% | 0.5% |
| CoQA F1 | 0.9% | 0.9% |
| Multi-IF pooled four-metric mean | 17.00104776796519% | 17.00104776796519% |
| COLLIE | 102/2080 (4.9038%) | 102/2080 (4.9038%) |

All 23,510 inputs returned; zero API rejections, runtime WebRun calls or transport errors. CoQA internal closures 104→111/7,983; Multi-IF 1,235/13,447 and COLLIE 0/2,080 unchanged. Internal closure is not correctness. Maximum attainable scores remain unmet (CoQA EM ceiling 98.4373042715771%). [Aggregate evidence](evidence/oracle-observation-20261223-complement-semantics). No benchmark question, answer, individual response or checker-specific adaptation was used during construction.


## Follow-up — productive composition (2026-12-23 JST)

[382bf973](https://github.com/gatchimuchio/MINIDORA-BETA/commit/382bf973b31211892dc3f7168ef204b1e62f8566) passed 1,302 independent normal-entry dialogue requirements/regressions. [Independent fixed-oracle CI 51280070212](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51280070212) used the unchanged official datasets, checker code, seed, normal API and verified lexicon digest.

| Official evaluation | Previous | Current |
|---|---:|---:|
| CoQA EM | 0.5% | 0.5% |
| CoQA F1 | 0.9% | 0.9% |
| Multi-IF pooled four-metric mean | 17.00104776796519% | 17.00104776796519% |
| COLLIE | 102/2080 (4.9038%) | 102/2080 (4.9038%) |

All 23,510 inputs returned, zero API rejections, runtime WebRun calls or transport errors. Internal closures unchanged: 111/7,983, 1,235/13,447, 0/2,080. Internal closure is not correctness. Maximum attainable scores remain unmet (CoQA EM ceiling 98.4373042715771%). [Aggregate evidence](evidence/oracle-observation-20261223-productive-generation). No benchmark question, answer, individual response or checker-specific adaptation used in construction.


## Follow-up — relative-clause semantics (2026-12-23 JST)

[99710890](https://github.com/gatchimuchio/MINIDORA-BETA/commit/99710890562f9f3a7f8125e7d7ab08ddd0955a3c) passed 1,313 independent ordinary-entry dialogue requirements/regressions. [Independent fixed-oracle CI 51282480293](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51282480293) uses unchanged official datasets, checker code, seed, normal API and lexical digest.

| Official evaluation | Previous | Current |
|---|---:|---:|
| CoQA EM | 0.5% | 0.5% |
| CoQA F1 | 0.9% | 0.9% |
| Multi-IF pooled four-metric mean | 17.00104776796519% | 17.00104776796519% |
| COLLIE | 102/2080 (4.9038%) | 102/2080 (4.9038%) |

All 23,510 inputs returned, zero API rejections/runtime WebRun calls/transport errors. Internal closures unchanged: 111/7,983, 1,235/13,447 and 0/2,080. CoQA acquisition failed before observation (curl 52, empty reply from server); only the failed job was restarted and it completed. Maximum attainable scores remain unmet (CoQA EM ceiling 98.4373042715771%). [Aggregate evidence](evidence/oracle-observation-20261223-relative-semantics). Maximum attainable scores unmet and product not complete.


## Follow-up — outer request compilation (2026-12-23 JST)

[50165f49](https://github.com/gatchimuchio/MINIDORA-BETA/commit/50165f49dff54d56814d53790d92ad380e31eb7a) passed 1,326 independent ordinary-entry dialogue requirements/regressions. [Independent fixed-oracle CI 51286964927](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51286964927) used unchanged official datasets, checkers, seed, normal API and verified lexical asset digest.

| Official evaluation | Previous | Current |
|---|---:|---:|
| CoQA EM | 0.5% | 0.5% |
| CoQA F1 | 0.9% | 0.9% |
| Multi-IF pooled four-metric mean | 17.00104776796519% | 17.01160254990843% |
| COLLIE | 102/2080 (4.9038%) | 102/2080 (4.9038%) |

All 23,510 inputs returned, zero API rejections/runtime WebRun calls/transport errors. Internal closures unchanged: 111/7,983, 1,235/13,447 and 0/2,080. Internal closure is not correctness. Maximum attainable scores remain unmet (CoQA EM ceiling 98.4373042715771%). [Aggregate evidence](evidence/oracle-observation-20261223-action-compiler). No individual benchmark input, answer, response or checker-specific adaptation used in construction. BETA_COMPLETE=false.


## Follow-up — shared clause grammar (2026-12-23 JST)

[4b487a7](https://github.com/gatchimuchio/MINIDORA-BETA/commit/4b487a76e69d57ebb6dc1ce4ee61c1e31fabe473) passed 1,344 independent requirement/regression turns. [Independent fixed-oracle CI 51293652288](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51293652288) used unchanged official datasets, checker code, seed, ordinary API and verified lexical digest.

| Official evaluation | Previous | Current |
|---|---:|---:|
| CoQA EM | 0.5% | 0.5% |
| CoQA F1 | 0.9% | 0.9% |
| Multi-IF pooled four-metric mean | 17.01160254990843% | 17.01160254990843% |
| COLLIE | 102/2080 (4.9038%) | 102/2080 (4.9038%) |

All 23,510 inputs returned, zero API rejection/runtime WebRun calls/transport errors. Internal closures: CoQA 111→110/7,983, Multi-IF 1,235/13,447, COLLIE 0/2,080. Correctness and cause of the internal change are not established by aggregate counts. Maximum attainable scores unmet (CoQA EM ceiling 98.4373042715771%). [Aggregate evidence](evidence/oracle-observation-20261223-clause-group). No benchmark items or answer adaptations. BETA_COMPLETE=false.


## Follow-up — public source coordinates (2026-12-23 JST)

[a12a398](https://github.com/gatchimuchio/MINIDORA-BETA/commit/a12a3986ac900fde67688cd41dc9e1feebe941dc) passed 1,357 independent requirement/regression turns and the actual WebRun integration. [Independent fixed-oracle CI 51297890118](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51297890118) used unchanged official datasets, checker code, seed, ordinary API and verified lexical digest.

| Official evaluation | Previous | Current |
|---|---:|---:|
| CoQA EM | 0.5% | 0.5% |
| CoQA F1 | 0.9% | 0.9% |
| Multi-IF pooled four-metric mean | 17.01160254990843% | 17.01160254990843% |
| COLLIE | 102/2080 (4.9038%) | 102/2080 (4.9038%) |

All 23,510 inputs returned, zero API rejection/runtime WebRun calls/transport errors. Internal closures unchanged: CoQA 110/7,983, Multi-IF 1,235/13,447, COLLIE 0/2,080. Internal closure is not correctness. The public-source functionality is not exercised by the fixed offline evaluation. Maximum attainable scores unmet (CoQA EM ceiling 98.4373042715771%). [Aggregate evidence](evidence/oracle-observation-20261223-source-coordinates). No benchmark items or answer adaptations. BETA_COMPLETE=false.


## Follow-up — typed evidence and document composition (2026-12-23 JST)

[86fe345](https://github.com/gatchimuchio/MINIDORA-BETA/commit/86fe345332b6f48b3163868b79c502042858b1bf) passed 1,360 independent requirement/regression turns and actual WebRun. [Independent fixed-oracle CI 51300878357](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51300878357) used unchanged official datasets, checker code, seed, ordinary API and verified lexical digest.

| Official evaluation | Previous | Current |
|---|---:|---:|
| CoQA EM | 0.5% | 0.5% |
| CoQA F1 | 0.9% | 0.9% |
| Multi-IF pooled four-metric mean | 17.01160254990843% | 17.01160254990843% |
| COLLIE | 102/2080 (4.9038%) | 102/2080 (4.9038%) |

All 23,510 inputs returned, zero API rejection/runtime WebRun calls/transport errors. Internal closures unchanged: CoQA 110/7,983, Multi-IF 1,235/13,447, COLLIE 0/2,080. Internal closure is not correctness. Maximum attainable scores unmet (CoQA EM ceiling 98.4373042715771%). [Aggregate evidence](evidence/oracle-observation-20261223-typed-authoring). No benchmark items or answer adaptations. BETA_COMPLETE=false.


## Follow-up — Japanese source-evidence semantics (2026-12-23 JST)

[509836a](https://github.com/gatchimuchio/MINIDORA-BETA/commit/509836a1ce4d785bc85abe66b3a8db75503f43e6) passed 1,372 independent requirement/regression turns and actual WebRun. [Independent fixed-oracle CI 51304902585](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51304902585) used unchanged official datasets, checker code, seed, ordinary API and verified lexical digest.

| Official evaluation | Previous | Current |
|---|---:|---:|
| CoQA EM | 0.5% | 0.5% |
| CoQA F1 | 0.9% | 0.9% |
| Multi-IF pooled four-metric mean | 17.01160254990843% | 17.01160254990843% |
| COLLIE | 102/2080 (4.9038%) | 102/2080 (4.9038%) |

All 23,510 inputs returned, zero API rejection/runtime WebRun calls/transport errors. Internal closures unchanged: CoQA 110/7,983, Multi-IF 1,235/13,447, COLLIE 0/2,080. Internal closure is not correctness. The expanded Japanese public-source path requires WebRun, not exercised by the fixed offline evaluation. Maximum attainable scores unmet (CoQA EM ceiling 98.4373042715771%). [Aggregate evidence](evidence/oracle-observation-20261223-japanese-source-evidence). No benchmark items or answer adaptations. BETA_COMPLETE=false.


## Follow-up — Source-grounded prose and joint realization (2026-12-23 JST)

[70a7053](https://github.com/gatchimuchio/MINIDORA-BETA/commit/70a7053d9ce4f959c62a2e34bba82c19eaed9139) passed 1,378 independent requirement/regression turns and actual WebRun. [Independent fixed-oracle CI 51308737513](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51308737513) used unchanged official datasets, checker code, seed, ordinary API and verified lexical digest.

| Official evaluation | Previous | Current |
|---|---:|---:|
| CoQA EM | 0.5% | 0.5% |
| CoQA F1 | 0.9% | 0.9% |
| Multi-IF pooled four-metric mean | 17.01160254990843% | 17.01160254990843% |
| COLLIE | 102/2080 (4.9038%) | 102/2080 (4.9038%) |

All 23,510 inputs returned, zero API rejection/runtime WebRun calls/transport errors. Internal closures unchanged: CoQA 110/7,983, Multi-IF 1,235/13,447, COLLIE 0/2,080. Internal closure is not correctness. Joint source prose is a bounded functional improvement; aggregate external evaluations show no improvement. Maximum attainable scores remain unmet (CoQA EM ceiling 98.4373042715771%). [Aggregate evidence](evidence/oracle-observation-20261223-joint-prose). No benchmark items or answer adaptations. BETA_COMPLETE=false.


## Follow-up — Compositional request and source workflows (2026-12-23 JST)

[42114d5](https://github.com/gatchimuchio/MINIDORA-BETA/commit/42114d597dea64ed696429573182a7e69441ccba) passed 1,393 independent requirement/regression turns and actual WebRun. [Independent fixed-oracle CI 51311881328](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51311881328) used unchanged official datasets, checker code, seed, ordinary API and verified lexical digest.

| Official evaluation | Previous | Current |
|---|---:|---:|
| CoQA EM | 0.5% | 0.5% |
| CoQA F1 | 0.9% | 0.9% |
| Multi-IF pooled four-metric mean | 17.01160254990843% | 17.01160254990843% |
| COLLIE | 102/2080 (4.9038%) | 102/2080 (4.9038%) |

All 23,510 inputs returned, zero API rejection/runtime WebRun calls/transport errors. Internal closures unchanged: CoQA 110/7,983, Multi-IF 1,235/13,447, COLLIE 0/2,080. Internal closure is not correctness. The integrated request and result flow is a bounded functional improvement; aggregate external evaluation scores have not improved. Maximum attainable scores remain unmet (CoQA EM ceiling 98.4373042715771%). [Aggregate evidence](evidence/oracle-observation-20261223-source-workflows). No benchmark items or answer adaptations. BETA_COMPLETE=false.


## Follow-up — Source-bound query cursors, answer archives and modifier boundaries (2026-12-23 JST)

[a634aea](https://github.com/gatchimuchio/MINIDORA-BETA/commit/a634aeac9d57d86142fb527b974391862c7fe9d8) passed 1,418 independent requirement/regression turns; [Native CI](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51323443487): 1,418 requirement/regression turns; Linux, Windows and ASan/UBSan/leak checks passed. [Actual WebRun](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51323443439) passed. [Independent fixed-oracle CI 51323870752](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51323870752) succeeded. The fixed official datasets, checker code, seed, ordinary API, WEB=0 and verified lexical digest are unchanged.

| Official evaluation | Previous main | Rejected broader candidate | Released integration |
|---|---:|---:|---:|
| CoQA EM | 0.5% | 0.4% | 0.5% |
| CoQA F1 | 0.9% | 0.8% | 0.9% |
| Multi-IF pooled four-metric mean | 17.01160254990843% | 17.01160254990843% | 17.01160254990843% |
| COLLIE | 102/2080 | 102/2080 | 102/2080 |

All 23,510 inputs returned, zero API rejections, runtime WebRun calls or transport errors. CoQA EM 0.5%, F1 0.9%; Multi-IF pooled four-metric mean 17.01160254990843%; COLLIE 102/2080 (4.903846153846154%). Scores are unchanged from main. Internal closures: CoQA 109/7,983 (previously 110), Multi-IF 1,235/13,447, COLLIE 0/2,080. Internal closure is not correctness. Maximum attainable scores are unmet. The broader pronoun-resolution candidates (`f0bcc0c`, `a71ff2ac`) passed their native tests but measured CoQA EM 0.4% / F1 0.8%, below the verified main 0.5% / 0.9%; other official scores remained unchanged. They remain on separate verification branches, not released. The new cursor/archive and modifier grammar were independently integrated on main, retaining the hypothesis-isolation correction but not the broader pronoun-resolution change. Aggregate evidence for the rejected candidates is preserved; no individual benchmark input or output was consulted.

[Aggregate released evidence](evidence/oracle-observation-20261223-source-cursors-stable), [previous hypothesis candidate](evidence/oracle-observation-20261223-source-hypotheses), [broader combined candidate](evidence/oracle-observation-20261223-source-cursors-candidate). No benchmark item or checker adaptations. BETA_COMPLETE=false.


## Follow-up — Session-scoped response contracts and finite-lifetime overrides (2026-12-23 JST)

[a50fab0](https://github.com/gatchimuchio/MINIDORA-BETA/commit/a50fab022badaa9ec09860f0a692342b123d0858) passed the independent functional/regression trial. [Native CI](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51330462861): 1,468 independent requirement/regression turns; Linux, Windows, ASan/UBSan/leak checks passed. [Actual WebRun](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51330462841) passed. [Independent fixed-oracle CI 51330590342](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51330590342) succeeded. Same fixed official datasets, checker code, seed, ordinary API, WEB=0 and verified lexical digest.

| Official evaluation | Previous main | Current |
|---|---:|---:|
| CoQA EM | 0.5% | 0.5% |
| CoQA F1 | 0.9% | 0.9% |
| Multi-IF pooled four-metric mean | 17.01160254990843% | 17.01160254990843% |
| COLLIE | 102/2080 (4.9038%) | 102/2080 (4.9038%) |

All 23,510 inputs returned, zero API rejections, runtime WebRun calls or transport errors. CoQA EM 0.5%, F1 0.9%; Multi-IF pooled four-metric mean 17.01160254990843%; COLLIE 102/2080 (4.903846153846154%). All scores remain unchanged from the verified main. Internal closures: CoQA 109/7,983, Multi-IF 1,235/13,447, COLLIE 0/2,080 (unchanged); internal closure is not correctness. Maximum attainable scores remain unmet. The earlier session-format integration `b5d916b` also returned all 23,510 input turns with unchanged scores. The independently developed finite-boundary/nominal grammar candidate [161cfad](https://github.com/gatchimuchio/MINIDORA-BETA/commit/161cfada6fe3631b986482a1644a6bfb036caf8f) passed 1,428 native requirement/regression turns and actual WebRun, but CoQA EM decreased to 0.4% (F1 0.9%, other scores unchanged). It remains on its separate verification branch. Its aggregate evidence is preserved in [finite grammar candidate](evidence/oracle-observation-20261223-finite-grammar-candidate). The session-scoped response contract implementation was developed from the verified main, not by adopting that candidate.

[Aggregate evidence](evidence/oracle-observation-20261223-standing-format). Only aggregate evaluations consulted; no benchmark item or checker adaptations. BETA_COMPLETE=false.


## Follow-up — versioned multiple-reference ownership and source synthesis (2026-12-23 JST)

Implementation `9762d4d75923047ddb631c4dc7136e933e125243`. [Native CI](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51334533050): 1,502 independent requirement/regression turns, Linux, Windows, ASan/UBSan/leak checks passed. [Actual WebRun](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51334532943): public general-index, HTTPS and Windows-local jobs passed. [Independent fixed-oracle CI 51334653129](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51334653129) passed. Same fixed official datasets, checkers, ordinary API, WEB=0, lexical digest and seed. All 23,510 inputs returned, zero API rejections, runtime WebRun calls or transport errors. CoQA EM 0.5%, F1 0.9%; Multi-IF pooled four-metric mean 17.01160254990843%; COLLIE 102/2080 (4.903846153846154%). All scores and internal closures (109/7,983; 1,235/13,447; 0/2,080) remain unchanged; maximum attainable scores remain unmet. Internal closure is not correctness.

| Official evaluation | Previous main | Current |
|---|---:|---:|
| CoQA EM | 0.5% | 0.5% |
| CoQA F1 | 0.9% | 0.9% |
| Multi-IF pooled four-metric mean | 17.01160254990843% | 17.01160254990843% |
| COLLIE | 102/2080 (4.9038%) | 102/2080 (4.9038%) |

[Aggregate evidence](evidence/oracle-observation-20261223-named-references). Only aggregate evaluations consulted; no benchmark item or checker adaptations. The compiled driver/response hashes are recorded separately for this revision. BETA_COMPLETE=false.

## Follow-up — generalized source workflows and named artifact operations (2026-12-23 JST)

Implementation [`2bb53febfbb2faf347d580fedb63323954290e1e`](https://github.com/gatchimuchio/MINIDORA-BETA/commit/2bb53febfbb2faf347d580fedb63323954290e1e). [Native CI](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51339197746): 1,528 independent requirement/regression turns; Linux, Windows, ASan/UBSan/leak checks passed. [Actual WebRun](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51339197733): live HTTPS and Windows-local passed; general-index-live failed twice (provider HTTP 202 rejected, as required by the existing response validation; fallback Wikipedia material was retrieved). [Earlier candidate live WebRun](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51338092118) passed all jobs, and the final revision did not change WebRun code. General-index availability on the final revision remains unverified: this is a development integration, not a fully green release. [Independent fixed-oracle CI](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51339529182) passed all jobs with the same fixed official datasets, checkers, ordinary API, WEB=0, lexical digest and seed. All 23,510 inputs returned, zero API rejections, runtime WebRun calls or transport errors. CoQA EM 0.5%, F1 0.9%; Multi-IF pooled four-metric mean 17.01160254990843%; COLLIE 102/2080 (4.903846153846154%). All official aggregate scores unchanged; internal closures: CoQA 109/7,983, Multi-IF 1,232/13,447 (previous 1,235), COLLIE 0/2,080. Internal closure is not correctness; maximum attainable scores remain unmet. The earlier candidate `0eddabd228f4cc4044967d8bb1e5efac6a37e259` passed 1,526 native turns and [its oracle run](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51338441796) returned the same scores.

| Official evaluation | Previous main | Current |
|---|---:|---:|
| CoQA EM | 0.5% | 0.5% |
| CoQA F1 | 0.9% | 0.9% |
| Multi-IF pooled four-metric mean | 17.01160254990843% | 17.01160254990843% |
| COLLIE | 102/2080 (4.9038%) | 102/2080 (4.9038%) |

[Aggregate evidence](evidence/oracle-observation-20261223-generalized-source-workflows). Only aggregate evaluations consulted; neither benchmark items nor checkers guided the implementation. BETA_COMPLETE=false.

## Follow-up — cross-owner source questions and evidence retention (2026-12-23 JST)

Implementation [`9fc9e06d46b469d7719f4e10be59b5d06e3edff8`](https://github.com/gatchimuchio/MINIDORA-BETA/commit/9fc9e06d46b469d7719f4e10be59b5d06e3edff8). [Native CI](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51343453456): 1,556 independent requirement/regression turns; all Linux, Windows, ASan/UBSan/leak jobs passed. [Actual WebRun](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51343453487): all live general-index, HTTPS and Windows-local jobs passed. The previously reported general-index HTTP 202 failure of the preceding development integration also cleared on its [main CI](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51341159962); the [main native CI](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51341159742) passed. [Independent fixed-oracle CI](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51343640590): all three scoring jobs passed, with the same fixed public datasets, checkers, ordinary API, WEB=0, lexical digest and seed. All 23,510 input turns returned; zero API rejections, runtime WebRun calls or transport errors. CoQA EM 0.5%, F1 0.9%; Multi-IF pooled four-metric mean 17.01160254990843%; COLLIE 102/2080 (4.903846153846154%). All official aggregate scores and internal closures (109/7,983; 1,232/13,447; 0/2,080) remain unchanged; internal closure is not correctness. Maximum attainable scores remain unmet.

| Official evaluation | Previous main | Current |
|---|---:|---:|
| CoQA EM | 0.5% | 0.5% |
| CoQA F1 | 0.9% | 0.9% |
| Multi-IF pooled four-metric mean | 17.01160254990843% | 17.01160254990843% |
| COLLIE | 102/2080 (4.9038%) | 102/2080 (4.9038%) |

[Aggregate evidence](evidence/oracle-observation-20261223-cross-owner-reading). No benchmark item, expected answer or checker adaptation used in the implementation. BETA_COMPLETE=false.

## Follow-up — basic language comprehension and nonexclusive source coordinates (2026-12-23 JST)

Implementation [`b70ddc259d0eba9e199449d378043d05c14357b6`](https://github.com/gatchimuchio/MINIDORA-BETA/commit/b70ddc259d0eba9e199449d378043d05c14357b6). [Native CI](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51349856420): 1,584 independent requirement/regression turns, Linux, Windows, ASan/UBSan/leak verification all passed. [Actual WebRun](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51349856344): general-index, HTTPS and Windows-local all passed. [Independent fixed-oracle CI](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51349867887): all three scoring jobs passed on the exact product revision, with the same public datasets, checkers, ordinary API, WEB=0, lexical digest and seed. All 23,510 inputs returned; zero API rejections, runtime WebRun calls or transport errors. CoQA EM 0.5%, F1 1.0%; Multi-IF pooled four-metric mean 17.023895843592868%; COLLIE 102/2080 (4.903846153846154%). Internal closure: 122/7,983; 1,232/13,447; 0/2,080. Closure is not correctness. Maximum attainable scores remain unmet.

| Official evaluation | Previous main | Current |
|---|---:|---:|
| CoQA EM | 0.5% | 0.5% |
| CoQA F1 | 0.9% | 1.0% |
| Multi-IF pooled four-metric mean | 17.01160254990843% | 17.023895843592868% |
| COLLIE | 102/2080 (4.9038%) | 102/2080 (4.9038%) |

The initial source-reading revision [`ed7efc6f`](https://github.com/gatchimuchio/MINIDORA-BETA/commit/ed7efc6f4337b994b021aa98115cf034dc5ec5d2) passed 1,571 native turns; [its oracle run](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51347376401) left the aggregate scores unchanged. The following discourse revision [`01cb3dbd`](https://github.com/gatchimuchio/MINIDORA-BETA/commit/01cb3dbd5c676f843f5a57e8c78eb2b8f492f5ca) passed 1,579 turns and [its oracle run](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51348858820) produced the same scores as the final verified revision; its live general-index jobs failed, while the final revision passed the complete live-WebRun run. The final revision retains the measured gains without treating them as completion.

General comprehension work: explicit measurable quantities and dimensions, nominal enumeration, scoped short definite descriptions, local antecedents and possessed attributes, quote boundaries, explicit naming, accepted source-event participant continuity, multiple independent time/place/manner/tool coordinates, and asserted subject-controlled simultaneous motion actions. Repeated adjuncts are kept instead of invalidating the whole clause. Strict transformation refuses unlicensed multiple-role realization. Exact proof remains source-local; unresolved or conflicting claims are not promoted. Independent development examples (not held-out or official scores, substring checks plus the runtime's closure flag) improved from 19/43 to 34/43 on basic passages. A separate three-long-passage, 24-question diagnostic was only 1/24 on the discourse revision and 5/24 on the final revision. Long narrative parsing, contextual reference, compositional relations, broader instruction interpretation/retention, and unrestricted generation are still major gaps. No benchmark item, answer, or checker adaptation was used. BETA_COMPLETE=false.

[Aggregate evidence](evidence/oracle-observation-20261223-basic-language-coordinates).

## Follow-up — composed source proposition graphs (2026-12-23 JST)

Implementation [`e246544b65eebae0f14b2dbd8166e676d1c57f4a`](https://github.com/gatchimuchio/MINIDORA-BETA/commit/e246544b65eebae0f14b2dbd8166e676d1c57f4a). [Native CI](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51352877557): 1,603 independent requirement/regression turns; Linux, Windows, ASan/UBSan/leak verification passed. [Actual WebRun](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51352877523): general-index, HTTPS and Windows-local passed. [Independent fixed-oracle CI](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51352920042): all three jobs passed at the exact product revision, same fixed public datasets, checkers, ordinary API, WEB=0, lexical digest and seed. All 23,510 inputs returned; zero API rejections, runtime WebRun calls or transport errors. CoQA EM 0.5%, F1 1.0%; Multi-IF pooled four-metric mean 17.023895843592868%; COLLIE 102/2080 (4.903846153846154%). All official aggregate scores and internal closures (122/7,983; 1,232/13,447; 0/2,080) are unchanged. Closure is not correctness. Maximum attainable scores remain unmet.

| Official evaluation | Previous main | Current |
|---|---:|---:|
| CoQA EM | 0.5% | 0.5% |
| CoQA F1 | 1.0% | 1.0% |
| Multi-IF pooled four-metric mean | 17.023895843592868% | 17.023895843592868% |
| COLLIE | 102/2080 (4.9038%) | 102/2080 (4.9038%) |

Development-only diagnostics (not independently held-out scores): the same author-created basic passage fixtures remain 34/43. The three-long-passage diagnostic improved 5/24 → 8/24, using the runtime closure flag and an expected substring; it still fails 16/24. This measures only the local development examples, not general accuracy. Official CoQA, Multi-IF and COLLIE were unchanged. The added 19 ordinary-entry tests establish specific functionality, not generalized performance. No official benchmark item, answer, or checker was consulted for implementation.

[Aggregate evidence and local diagnostic corpus](evidence/oracle-observation-20261223-composed-source). BETA_COMPLETE=false.


## Follow-up — scoped request compilation and complete-fact realization (2026-12-23 JST)

Implementation [`2e04672d6130b2a0b18ccb318d064a31734b3951`](https://github.com/gatchimuchio/MINIDORA-BETA/commit/2e04672d6130b2a0b18ccb318d064a31734b3951). [Native CI](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51355954718): 1,622 requirement/regression turns; Linux, Windows, ASan/UBSan/leak verification passed. [Actual WebRun](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51355954730): general-index, HTTPS and Windows-local passed. [Independent fixed-oracle CI](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51355996533): all three scoring jobs passed on the exact product revision. All 23,510 inputs returned, zero API rejections, runtime WebRun calls or transport errors. CoQA EM 0.5%, F1 1.0%; Multi-IF pooled four-metric mean 17.029173234564485% (previous 17.023895843592868%); COLLIE 102/2080 (4.903846153846154%). Internal closures unchanged: 122/7,983; 1,232/13,447; 0/2,080. Maximum attainable scores remain unmet. The fixed datasets, public oracle checkers, ordinary API, WEB=0, seed and lexical digest are unchanged.

| Official evaluation | Previous main | Current |
|---|---:|---:|
| CoQA EM | 0.5% | 0.5% |
| CoQA F1 | 1.0% | 1.0% |
| Multi-IF pooled four-metric mean | 17.023895843592868% | 17.029173234564485% |
| COLLIE | 102/2080 (4.9038%) | 102/2080 (4.9038%) |

The 19 new ordinary-entry examples cover control placement, compound/output form, complete fact preservation, contradictory counts, missing evidence, paraphrase and source/control ownership. The previous development-only short/basic reading and long-passage fixtures remain 34/43 and 8/24; these are not independently held-out benchmarks. The small Multi-IF gain (+0.005277390971617 percentage points) is confined to the first-turn aggregate. Second and third turns remain unchanged, with third-turn strict prompt compliance only 0.31496062992125984%. This does not demonstrate adequate multi-turn competence or general writing ability. Remaining high-priority gaps include open natural-language compilation beyond explicit forms, ordinary multi-turn requirement retention and amendment, long discourse, substantive open-topic content planning, fluency, arbitrary semantic revision and language coverage. R01–R13 remain OPEN; BETA_COMPLETE=false. No benchmark question, expected answer, or checker adaptation was used.

[Aggregate evidence](evidence/oracle-observation-20261223-request-composition).


## Follow-up — retained semantic authoring tasks and scoped conversation material (2026-12-23 JST)

Implementation [`a0981a10435c763edcca8604355b3445ddea7692`](https://github.com/gatchimuchio/MINIDORA-BETA/commit/a0981a10435c763edcca8604355b3445ddea7692). [Native CI](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51359592280): 1,676 requirement/regression turns; Linux, Windows, ASan/UBSan/leak verification passed. [Actual WebRun](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51359592208): general-index, HTTPS and Windows-local passed. [Independent fixed-oracle CI](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51359623334): all three scoring jobs passed on the exact product revision. All 23,510 inputs returned, zero API rejections, WebRun calls or transport errors in the fixed-oracle run. CoQA EM 0.5%, F1 1.0%; Multi-IF pooled four-metric mean 17.029173234564485%; COLLIE 102/2080 (4.903846153846154%). All aggregate scores and internal closures (122/7,983; 1,232/13,447; 0/2,080) are unchanged. Maximum attainable scores remain unmet. The fixed datasets, public oracle checkers, ordinary API driver source, WEB=0, seed and lexical digest are unchanged; the driver executable digest changes with the product binary.

| Official evaluation | Previous main | Current |
|---|---:|---:|
| CoQA EM | 0.5% | 0.5% |
| CoQA F1 | 1.0% | 1.0% |
| Multi-IF pooled four-metric mean | 17.029173234564485% | 17.029173234564485% |
| COLLIE | 102/2080 (4.9038%) | 102/2080 (4.9038%) |

54 new ordinary-entry requirement/regression checks passed. A separate author-created paired development diagnostic (39 turns in seven fresh sessions covering different subjects and operations) improved from 16/39 to 38/39 on the same corpus and checker, using closure flag, required/forbidden substrings, nonempty line counts and letter case. The Japanese expected literal was corrected from a noncontiguous paraphrase to the exact knowledge value and the same corrected checker was rerun on both revisions; no product code was adapted to this diagnostic. The unresolved request is direct display of the prior accepted answer after a rejected amendment. This is not a held-out or official benchmark. Previous basic reading and long-passage diagnostics remain 34/43 and 8/24. Official aggregate scores did not improve. Open language interpretation, long discourse and role/reference inference, free substantive content/creative planning, multi-turn constraint generalization beyond explicit continuation shells, unrestricted semantic edits and fluency remain major deficiencies. R01–R13 remain OPEN; BETA_COMPLETE=false. No official benchmark item, expected answer, or checker adaptation was used.

[Aggregate evidence and paired development diagnostic](evidence/oracle-observation-20261223-retained-writer-state).


## Follow-up — source-local discourse roles and relation projections (2026-12-24 JST)

The reading graph now supports explicit spatial predicate projections, inverse containment with set-valued source evidence, source-local possessive and direct-object bindings, passive topic continuity, bounded terminal relatives with controlled complements, grammatically parallel nominal lists, present passive resultative attributes when lexically licensed, explicit per-unit prices and recurring time coordinates. The strict observed-source route does not adopt the relaxed relation views. Original source spans and scope/polarity remain attached; relation-view conflicts and ambiguous object references are rejected. The resultative projection is restricted to a present stated result and does not infer present state from past painting. Unanchored plural per-unit price statements are interpreted as stated rates, not live prices. These are bounded grammatical operations, not unrestricted understanding.

Implementation [`dbe6a1a8b09fd43aca4ed9f23b45e8690c9a2171`](https://github.com/gatchimuchio/MINIDORA-BETA/commit/dbe6a1a8b09fd43aca4ed9f23b45e8690c9a2171). [Native CI](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51362926006): 1,709 requirement/regression turns, Linux, Windows, ASan/UBSan/leak jobs all passed. [Actual WebRun](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51362925999): general-index, live HTTPS and Windows-local all passed. [Independent fixed-oracle CI](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51362968703): all three scoring jobs passed at the exact implementation revision. All 23,510 input turns returned, zero API rejections, runtime WebRun calls or transport errors in the fixed-oracle run. Unchanged: CoQA EM 0.5%, F1 1.0%; Multi-IF pooled four-metric mean 17.029173234564485%; COLLIE 102/2080 (4.903846153846154%). Internal closures CoQA 124/7,983 (previous 122), Multi-IF 1,232/13,447, COLLIE 0/2,080. Closure is not correctness. CoQA child-story EM fell 1.2 to 1.1, middle/high-school EM and F1 increased 0.6 to 0.7 and 1.1 to 1.2, respectively; the pooled scores did not improve.

The original author-created development diagnostics improved basic passages 34/43 → 35/43 and three long passages 8/24 → 11/24 using the same prompts, closure and expected-substring checker. They are development observations, not held-out scores. Some expected substrings presuppose a completed event where the passage only states intention, so these diagnostics alone are not acceptance criteria. 33 additional ordinary-entry controls passed. Fixed benchmark aggregate scores remain unchanged, showing that the new functions have not generalized sufficiently. Complex contextual possessive/subject references, arbitrary long-document event extraction and compositional reasoning, free substantive content generation, language coverage, multi-turn requirement retention and constrained semantic generation remain major gaps. The next work must increase coverage of whole capability domains, including source grounding when full parsing fails, and generalized content/form construction and retained constraint composition. No official benchmark item, answer or checker adaptation was used. R01–R13 remain OPEN; BETA_COMPLETE=false.

[Aggregate evidence and local diagnostic results](evidence/oracle-observation-20261224-discourse-roles).


## Follow-up — original example and constrained prose construction (2026-12-24 JST)

Implementation [`b0af71526a7a2c85e79c98cccc76e40115495970`](https://github.com/gatchimuchio/MINIDORA-BETA/commit/b0af71526a7a2c85e79c98cccc76e40115495970). [Native CI](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51366545685): 1,736 requirement/regression turns; Linux, Windows, ASan/UBSan/leak verification passed. [Actual WebRun](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51366545777): general-index, live HTTPS and Windows-local passed. [Independent fixed-oracle CI](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51366590330): all three scoring jobs passed at the exact implementation revision. All 23,510 input turns returned, zero API rejections, runtime WebRun calls or transport errors during the fixed-oracle run. The fixed datasets, public checker revisions, ordinary API driver source, WEB=0, knowledge/vocabulary digests and evaluation policy were unchanged.

| Official evaluation | Previous main | Current |
|---|---:|---:|
| CoQA EM | 0.5% | 0.5% |
| CoQA F1 | 1.0% | 1.0% |
| Multi-IF pooled four-metric mean | 17.029173234564485% | 17.031691291051548% |
| COLLIE | 102/2080 (4.903846153846154%) | 102/2080 (4.903846153846154%) |

Multi-IF improved by 0.002518056487063 percentage points overall; its first- and second-turn averages fell (23.186146927825433 → 23.170159717593624, 17.204337117267194 → 17.172822695737462), while the third-turn average rose (11.635666117470755 → 11.673476900120868). Strict prompt compliance fell 7.652264445601249% → 7.644827842641481%. Internal closures: CoQA 124/7,983 unchanged; Multi-IF 1,232/13,447 → 1,064/13,447, a reduction of 168; COLLIE 0/2,080 unchanged. Closure is not correctness, and the cause of the aggregate closure loss has not been isolated. These results do not establish overall improvement or a regression-free release. No official benchmark item, answer or checker adaptation was used.

27 additional ordinary API controls passed. A paired author-created development diagnostic (26 turns, including one deliberately impossible request and one rejected amendment) increased 1/26 → 26/26 using the same prompts and independent closure/count/literal/prior-surface checks; its evidence and rechecker are included. It is not held out and does not assess fluency, open-topic depth or general task success. The new construction remains bounded, with a narrow vocabulary of action and adjunct relations. The principal gaps remain semantic interpretation of unrestricted requests, coherent substantive prose spanning multiple sentences, source reasoning, general semantic amendments and retained constraints across turns. Maximum attainable scores and GPT-4-level natural-language dialogue requirements remain unmet. R01–R13 remain OPEN; BETA_COMPLETE=false.

[Aggregate evidence and local paired diagnostics](evidence/oracle-observation-20261224-prose-construction).


## Follow-up — Grounded topical prose and request ownership (2026-12-24 JST)

Implementation [`a08b859f6f583a099b1c909618505f4f24657e8a`](https://github.com/gatchimuchio/MINIDORA-BETA/commit/a08b859f6f583a099b1c909618505f4f24657e8a). [Native CI](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51370171719): 1,772 requirement/regression dialogue turns; Linux, Windows, ASan/UBSan/leak verification passed. [Actual WebRun](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51370171797): general-index, live HTTPS and Windows-local passed. [Independent fixed-oracle CI](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51370208880): all three scoring jobs passed at the exact implementation revision. All 23,510 input turns returned, zero API rejections, runtime WebRun calls or transport errors during the fixed-oracle run. Dataset hashes, public checker revisions, ordinary API driver source, WEB=0, knowledge/vocabulary hashes and evaluation policy were retained; the linked driver binary hash changed with the implementation as expected. Local ASan/UBSan also passed with leak detection disabled because of a host ptrace limitation; leak-enabled verification is from CI.

| Official evaluation | Previous main | Current |
|---|---:|---:|
| CoQA EM | 0.5% | 0.5% |
| CoQA F1 | 1.0% | 1.0% |
| Multi-IF pooled four-metric mean | 17.031691291051548% | 17.03480947003502% |
| COLLIE | 102/2080 (4.903846153846154%) | 102/2080 (4.903846153846154%) |

Multi-IF pooled change: +0.003118178983 percentage points. First-/second-/third-turn means: 23.170159717593624 → 23.186146927825433; 17.172822695737462 → 17.172822695737462; 11.673476900120868 → 11.673476900120868. Strict prompt compliance: 7.644827842641481% → 7.644827842641481%. Internal closures: coqa 124 → 124/7,983; multi-if 1,064 → 1,064/13,447; collie 0 → 0/2,080. Internal closure is not correctness. The paired ownership diagnostic demonstrates a parsing defect in the earlier revision, but it does not isolate the cause of the entire prior closure loss. No official benchmark item, answer or checker adaptation was used; the values remain far from the required capability level. R01–R13 remain OPEN; BETA_COMPLETE=false.

Automatic factual authoring now selects actual registered relation coordinates when the user delegates the choice of facets. The bounded ordered selection uses the requested subject, artifact scope and brief/full mode, rather than a per-topic template. For a previously unregistered subject, dictionary definition and configured WebRun acquisition remain independent sources. The ordinary public grounded-explanation acquisition is shared with authoring; all selected source statements are independently bound to their original claim and origin, then assembled and checked. Private conversation facts are selected through the session corpus and are never sent to WebRun. Unfulfilled or conflicting dimensions remain unresolved. The retained writing plan can reuse accepted coordinates in a later format or facet amendment; new-subject requests reselect automatic facets rather than copying the earlier topic's schema.

Positive nominal and polite request wrappers are compiled through the ordinary entry while preserving their object spans. An article determiner is normalized to an existing subject only when the fact store establishes that identity. Output lexical adjuncts must have a textual output owner, and explicitly relative clauses attached to the topic of an artifact are not detached as output conditions. An ambiguous deictic condition after a non-artifact clause is retained in the request and marked unresolved rather than silently accepted. The paired contract diagnostic establishes that prior parsing removed topic-relative clauses and incorrectly converted them into output constraints; the current revision keeps those original spans. It does not establish the cause of all previous closure losses. Ambiguous participial modifiers after an artifact topic, nominal Japanese forms beyond the supported shells, dictionary taxonomy beyond a definition, and arbitrary semantic amendments remain deficiencies.

Development-only: 36 added ordinary API/contract checks bring the native regression suite to 1,772 turns. Native local HTTP integration adds unregistered-topic paragraph and nominal authoring plus a private-query guard; the test service supplies three target-related statements and one unrelated statement, and checks actual selected statements and origins without sending private input. The author-created paired diagnostic (30 turns across diverse subjects, forms, private facts, contradictory requests and later corrections; same checker) improved 13/30 to 28/30. Two remaining checks are the Japanese nominal request for an explanatory document and the platypus classification literal ("mammal") not supplied by the definition output. These observations are not independent held-out performance or fluency scores. The original syntax-specific tests remain in the suite; none were removed. No official benchmark item, answer or checker adaptation was used.

Remaining high-priority system work: transfer language understanding beyond the finite request shells, parse source-versus-output modifier ownership from grammatical and semantic attachment (including unresolved participial clauses), preserve ordinary multi-turn requirements independently of their explicit format, increase valid source proposition construction and relation inference, and generalize substantive composition, taxonomy, semantic editing and discourse fluency. Do not use additional examples or rising scores alone as a substitute for request fulfillment. Frozen implementations unchanged.

[Aggregate evidence and local paired diagnostics](evidence/oracle-observation-20261224-grounded-prose).


## Follow-up — Compositional lexical and nested output constraints (2026-12-24 JST)

The new free-content compiler admits fully parsed independent lexical and cardinality requirements: real-word spelling from the existing dictionary, letter positions, per-word length, word positions, include/exclude lists, sentence counts, per-sentence word ranges, paragraph boundaries and requested ending clauses. A grammar with typed lexical roles constructs finite candidate sentences; a separate serialized-output verification checks the actual constraints. The ordinary HDS document-adoption boundary receives a verified candidate; previous content, named source and standing-output requirements are not bypassed. A previously parsed output predicate is checked separately. Elliptical quantification of an immediate plural structural unit (e.g. “sentences, each with …”) now owns that nested condition rather than detaching it as a whole-response count. Existing tests remain and 14 novel ordinary-entry controls pass. This does not establish fluent, coherent long passages: the grammar can produce awkward sentences, the search is bounded, arbitrary lexical operands and public-renderer conjunction syntax remain incomplete, and new positional predicates are not yet retained across general multi-turn amendments. The exact official results show the gap: nine COLLIE groups receive no credit, and CoQA/Multi-IF have not improved.

Implementation [`cd7e15a29d536eb4ea683de48a3d65777e0adc7c`](https://github.com/gatchimuchio/MINIDORA-BETA/commit/cd7e15a29d536eb4ea683de48a3d65777e0adc7c). [Native CI](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51379638035): 1,786 ordinary dialogue requirement/regression turns; Linux, Windows and ASan/UBSan/leak checks passed. [Actual WebRun](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51379638016): general-index, live HTTPS and Windows-local passed. [Fixed official oracle CI](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51379508982): all three jobs passed on this exact product revision. All 23,510 input turns returned; zero API rejections, runtime WebRun calls or transport errors. Public dataset/checker versions, knowledge and vocabulary hashes, WEB=0, ordinary API driver source and score adapters are unchanged. The oracle workflow adds only printing already-computed aggregate groups; no checker logic or response is changed.

| Evaluation | Previous main | This revision |
|---|---:|---:|
| CoQA EM | 0.5% | 0.5% |
| CoQA F1 | 1.0% | 1.0% |
| Multi-IF pooled four-metric mean | 17.03480947003502% | 17.03480947003502% |
| COLLIE | 102/2080 (4.903846153846154%) | 370/2080 (17.78846153846154%) |

COLLIE rose by 268 passed cases (+12.884615384615385 percentage points), with c01 100/100, c04 113/113, c07 155/267 and c08 2/36. The other nine group categories are still zero. Internal closures: CoQA 124/7,983; Multi-IF 1,064/13,447; COLLIE 368/2,080 (previous 0). All Multi-IF turn/aggregate metrics are unchanged; both CoQA aggregate metrics are unchanged. Internal closure is not correctness. No individual official answer was used for construction and no scoring logic changed.

The immediate construction target is now explicitly benchmark-requirement-driven: implement the capabilities represented by the fixed benchmarks and raise their achieved scores towards the attainable CoQA ceiling and 100% Multi-IF/COLLIE. This is a development phase gate, not a substitute for the overall free-dialogue and writing product requirement. The attainable CoQA ceiling has not yet been measured. The current scores are insufficient; BETA_COMPLETE=false, R01–R13 OPEN.

[Aggregate group and execution evidence](evidence/oracle-observation-20261224-compositional-constraints).


## Follow-up — Enumerated and quantified compositional constraints (2026-12-24 JST)

Implementation [`b67e52ffcb9ad8c4b655c448d0a656d521f83cc1`](https://github.com/gatchimuchio/MINIDORA-BETA/commit/b67e52ffcb9ad8c4b655c448d0a656d521f83cc1). [Native CI](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51382021559): Linux, Windows, ASan/UBSan/leak checks passed; 1,796 native dialogue requirement/regression turns. [Fixed official oracle CI](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51382013998) scored all 23,510 ordinary API input turns, zero rejections, transport errors or runtime WebRun calls; all three jobs passed. [Actual WebRun CI](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51382021547): all three jobs passed on retry; the first general-index run failed with HTTP 200 invalid search response, while the identical source tree with audit workflow passed its live checks. Datasets, upstream checkers, ordinary API driver source, knowledge and vocabulary, WEB=0 and evaluation policy retained.

| Official evaluation | Previous | Current |
|---|---:|---:|
| CoQA EM | 0.5% | 0.5% |
| CoQA F1 | 1.0% | 1.0% |
| Multi-IF pooled four-metric mean | 17.03480947003502% | 17.03480947003502% |
| COLLIE | 370/2080 (17.78846153846154%) | 1781/2080 (85.625%) |

COLLIE +1,411 cases, +67.83653846153846 percentage points; 299 remain. Six groups are complete: c01 100/100, c04 113/113, c06a 108/108, c08 36/36, c09 274/274, c10 286/286. Remaining: c02 63/98, c03 6/7, c05 185/279, c07 195/267, c11 54/55, c12 212/229, c14 149/228. No group aggregate fell. Internal closures: CoQA 124, Multi-IF 1064, COLLIE 1782. Closure does not establish correctness.

The [redacted public requirement-shape audit](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51380554012) and upstream public constraint renderer specify enumerated clauses, ordered positions and respective values, exact/minimum cardinality, nested sentence word lengths/counts, paragraph minimum sentence counts and literal sentence endings. The runtime now compiles these operations compositionally, including quoted operand preservation and backwards grammar viability followed by forward candidate construction and independently verifying the serialized output. Ten added author-created API tests pass; no benchmark answer or checker change. This is a broad capability gain under the official requirements, not general prose quality validation. Dictionary coverage, grammatical positional feasibility, arbitrary literals, quote and punctuation handling, and unconstrained search limits remain gaps. CoQA and Multi-IF require substantial additional reading and retained multi-language constraint capabilities. The CoQA attainable ceiling is not established; Multi-IF/COLLIE 100% targets are not met. R01–R13 OPEN, BETA_COMPLETE=false.

[Aggregate group and execution evidence](evidence/oracle-observation-20261224-enumerated-constraints).



## Follow-up — Expanded independent spelling, grammar and reading spans (2026-12-24 JST)

Implementation [`734758740aa1c9141dddc9761645ef9e8661be8a`](https://github.com/gatchimuchio/MINIDORA-BETA/commit/734758740aa1c9141dddc9761645ef9e8661be8a). [Native CI](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51384422563) Linux, Windows and ASan/UBSan/leak passed; 1,803 local native dialogue turns. [Actual WebRun CI](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51384422463) all jobs passed on retry; initial live HTTPS returned HTTP 403 and connection failure. [Fixed official oracle CI](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51384434193): all three jobs passed, 23,510 ordinary API input turns returned, no rejection, transport error or runtime WebRun. Public datasets/checkers, driver source, prior knowledge/vocabulary/lexical data hashes, WEB=0 and scoring policy retained. Supplemental independent spelling inventory digest is pinned in the oracle compilation step.

| Official evaluation | Previous | Current |
|---|---:|---:|
| CoQA EM | 0.5% | 0.9% |
| CoQA F1 | 1.0% | 1.5% |
| Multi-IF pooled four-metric mean | 17.03480947003502% | 17.03480947003502% |
| COLLIE | 1781/2080 (85.625%) | 2040/2080 (98.07692307692308%) |

COLLIE +259 cases (+12.45192307692308 percentage points). Seven groups complete (c01, c03, c04, c06a, c08, c09, c10). Remaining 40: c02 89/98, c05 269/279, c07 266/267, c11 54/55, c12 212/229, c14 226/228. No group aggregate decreased. CoQA all five in-domain source groups improve or maintain both metrics. Internal closure CoQA 172/7983 (was 124), Multi-IF 1064/13447, COLLIE 2041/2080 (was 1782). Internal closure is not correctness.

A separately sourced, public-domain ENABLE2K spelling inventory (April 2000, predates public COLLIE benchmark), all 173,528 lowercase alphabetic entries with reversible front coding, adds the missing broad word resource independent of any benchmark examples. Existing base-word search is preserved; independent inventory and lexically licensed inflections extend coverage. The previous finite grammar is tried first; additional grammatical edges support tense, modals, pronouns, prepositions, number and clause structures. Where the user expressly delegates topic and asks for arbitrary terms, a grammatical coordinated mention sentence may realize those terms without asserting their meanings. Quoted sentence endings and nested paragraph cardinality are verified on the serialized passage. Source-local read span completion aligns typed interrogative and lexical coordinates against user-provided clauses; source provenance is retained and pre-existing conflict/blocking paths are not bypassed. Seven author-created controls added, none removed. No item-specific answer mapping or scoring modifications. Limitations: constrained output may still sound awkward; independent official tokenizer differs from internal span model; multi-turn and multilingual instruction persistence remains inadequate; source extraction still narrow and is not a full semantic reader. CoQA attainable ceiling not established, Multi-IF and COLLIE maximum targets not met. R01–R13 OPEN, BETA_COMPLETE=false.

[Aggregate group and execution evidence](evidence/oracle-observation-20261224-expanded-lexical-reading).

## Follow-up — Rich output contracts and expanded spelling coverage (2026-12-24 JST)

Implementation [`7697022fd3b198ca82b8bc2e5b5b3210734c5b92`](https://github.com/gatchimuchio/MINIDORA-BETA/commit/7697022fd3b198ca82b8bc2e5b5b3210734c5b92). [Native CI](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51387506832) Linux, Windows, sanitizers and leak checks passed; 1,803 existing dialogue turns passed locally. [Actual WebRun CI](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51387506634) all three jobs passed. [Official fixed oracle](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51387572545) all jobs passed, 23,510 ordinary input turns returned, zero rejected, transport errors or runtime WebRun. Dataset, checker, prior vocabulary, knowledge and lexicon pins retained; supplemental spelling resource hashes checked.

| Official evaluation | Previous | Current | Target |
|---|---:|---:|---:|
| CoQA EM | 0.9% | 1.0% | 98.4373042715771% |
| CoQA F1 | 1.5% | 1.7% | 99.57025394870787% |
| Multi-IF pooled four-metric mean | 17.03480947003502% | 17.05255957694054% | 100% |
| COLLIE | 2040/2080 (98.07692307692308%) | 2049/2080 (98.50961538461539%) | 100% |

CoQA theoretical ceilings are exact per-turn maxima averaged over all 7,983 dev turns, separately for EM and F1, under the pinned official leave-one-out scoring rule. For multiple references the objective is ((n-1)*maximum + second maximum)/n; EM follows normalized reference multiplicity, and F1 is optimized over reference pairs and candidate token length by sorting additive overlap marginals. An isolated post-scoring script emits only aggregate ceilings, never candidate strings or per-turn scores. The calculation was cross-checked via exhaustive synthetic inputs against the unmodified checker.

COLLIE: eight groups complete (c01, c02, c03, c04, c06a, c08, c09, c10). Remaining 31: c05 269/279, c07 266/267, c11 54/55, c12 212/229, c14 226/228. No official aggregate group metric decreased across the three evaluations. Multi-IF pooled prompt-strict 7.652264445601249%, third-turn prompt-strict 0.3374578177727784%; improvement is small. Internal closure (not correctness): CoQA 221/7983, Multi-IF 1047/13447 (previous 1064; decreased while official scores increased), COLLIE 2050/2080.

Capabilities: multi-turn formatting constraints for titles, Markdown highlight, keyword lists, word frequencies, word-count bounds and terminal phrase; the output verifier measures rendered surfaces. Expanded lexical spelling inventory adds 90,005 distinct alphabetic entries from the independently sourced public-domain YAWL 0.2 (April 2000), after ENABLE2K, with case projection for explicit positions. Grammar extends coordinated mentions, repeated operands and search range. Reading adds irregular word morphology, explicit person/description spans and fronted causal clauses. An experimental polar fallback was removed after native tests detected incorrect inference of completed action from intent; the established conflict handling is preserved. No item-level answer data embedded and no checker modification. Limitations: title/highlight realization and multilingual/multi-turn instruction following are incomplete; source-local reading remains far below theoretical ceiling; 31 COLLIE constraints remain. R01–R13 OPEN, BETA_COMPLETE=false.

[Aggregate group and execution evidence](evidence/oracle-observation-20261224-rich-contracts).

## Follow-up — Literal positions and source actions (2026-12-24 JST)

Intermediate implementation [`0edef8bfbbc8a059c6cded77614475cce8d85658`](https://github.com/gatchimuchio/MINIDORA-BETA/commit/0edef8bfbbc8a059c6cded77614475cce8d85658): [native CI](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51389598061) passed; [official fixed oracle](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51389700969) passed all three jobs; [live WebRun](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51389598309) two jobs passed, general-index live failed with HTTP 202 and invalid HTTP 200 provider responses, retry queued when subsequent revision was tested. This intermediate was not separately adopted on main.

Adopted implementation [`ef61af86c057906b6245c2e704784266cb0b4a3f`](https://github.com/gatchimuchio/MINIDORA-BETA/commit/ef61af86c057906b6245c2e704784266cb0b4a3f). [Native CI](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51391537249) Linux, Windows and sanitizers passed; 1,815 native dialogue turns passed locally. [Actual WebRun CI](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51391536992) all three jobs passed. [Official fixed oracle CI](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51391727881) all jobs passed; 23,510 ordinary API turns returned, zero rejects, transport errors and runtime WebRun. Datasets, checkers, knowledge, vocabulary, spelling inventory and lexical hashes retained.

| Official evaluation | Previous main | Intermediate | Adopted | Target |
|---|---:|---:|---:|---:|
| CoQA EM | 1.0% | 1.0% | 1.0% | 98.4373042715771% |
| CoQA F1 | 1.7% | 1.7% | 1.7% | 99.57025394870787% |
| Multi-IF pooled four-metric mean | 17.05255957694054% | 17.05255957694054% | 17.05255957694054% | 100% |
| COLLIE | 2049/2080 (98.50961538461539%) | 2065/2080 (99.27884615384616%) | 2076/2080 (99.8076923076923%) | 100% |

COLLIE +27 cases compared with previous main (+1.29807692307691 percentage points). Ten groups complete; remaining four in c11 54/55, c12 228/229, c14 226/228. Both iterations maintain every official group score. Internal closure: CoQA 226/7983 (previous 221), Multi-IF 1047/13447 (unchanged), COLLIE 2077/2080 (previous 2050). Internal closure is not correctness.

Capabilities: exact lexical position and mention rendering including decimal/grouped numeric tokens, abbreviations and Unicode; multi-sentence terminal literals; compound sentence generation with bounded clause composition; smart apostrophe ownership; independent serialized lexical checks; cumulative title, emphasis, ending and word-count control, with localization of confirmed system provenance labels where necessary. Reading adds complete polar proposition matching with strict coordinate conservation, then explicit actor/action and entity-description span matching and focused proper-noun continuation. Tests include novel synthetic numerical, lexical, source and multi-turn requests; public benchmark item answers are not embedded. Scores indicate that the reading and multi-turn work has not yet raised CoQA or Multi-IF; major deficiencies remain. Aggregate unresolved input structure diagnostics report no individual data or reference strings. Sources and checkers unchanged. R01–R13 OPEN, BETA_COMPLETE=false.

[Aggregate group and execution evidence](evidence/oracle-observation-20261224-literal-positions-actions).

## Follow-up — Structured contracts and narrative actors (2026-12-24 JST)

Adopted implementation [`fbc55b872fbf5ce7dde29270dc41db07eabbe642`](https://github.com/gatchimuchio/MINIDORA-BETA/commit/fbc55b872fbf5ce7dde29270dc41db07eabbe642). [Native CI](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51394350535) Linux, Windows and sanitizers all passed; 1,820 native dialogue turns passed locally. [Actual WebRun CI](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51394350579) all three jobs passed. [Official fixed oracle CI](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51394362670) all three jobs passed; all 23,510 ordinary API turns returned, zero rejects, transport errors and runtime WebRun.

| Official evaluation | Previous main | Adopted | Target |
|---|---:|---:|---:|
| CoQA EM | 1.0% | 1.0% | 98.4373042715771% |
| CoQA F1 | 1.7% | 1.7% | 99.57025394870787% |
| Multi-IF pooled four-metric mean | 17.05255957694054% | 17.05255957694054% | 100% |
| COLLIE | 2076/2080 (99.8076923076923%) | 2077/2080 (99.85576923076923%) | 100% |

Every official group metric retained; c11 55/55 (+1), c12 228/229, c14 226/228. Internal closure: CoQA 226/7983, Multi-IF 1047/13447, COLLIE 2078/2080. Internal closure is not correctness. Capabilities: independently verified numbered sections with nonempty bodies, terminal postscript and indexed paragraph first-word control; bounded nested literal parsing and long word-count clause composition; explicit dominant narrative actor inference with ambiguity rejection and exact subject/action alignment. The fixed oracle results show progress in COLLIE only; CoQA and Multi-IF remain substantially below their targets. No benchmark item solutions or checker modifications. R01–R13 OPEN, BETA_COMPLETE=false.

[Aggregate group and execution evidence](evidence/oracle-observation-20261224-structured-contracts).

## Follow-up — Multilingual lexical maps and stable sentence boundaries (2026-12-24 JST)

Adopted implementation [`de87231dcb74641aa71ab21a24af5e49a09660e5`](https://github.com/gatchimuchio/MINIDORA-BETA/commit/de87231dcb74641aa71ab21a24af5e49a09660e5). [Native CI](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51398492780) Linux, Windows and sanitizer jobs all passed; 1,836 native dialogue turns passed locally. [Actual WebRun CI](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51398492751) all three jobs passed. [Fixed official oracle CI](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51398566180) all three jobs passed, 23,510 ordinary API turns returned without rejects or transport errors.

| Official evaluation | Previous main | Adopted | Target |
|---|---:|---:|---:|
| CoQA EM | 1.0% | 1.0% | 98.4373042715771% |
| CoQA F1 | 1.7% | 1.7% | 99.57025394870787% |
| Multi-IF pooled four-metric mean | 17.05255957694054% | 17.05255957694054% | 100% |
| COLLIE | 2077/2080 (99.85576923076923%) | 2078/2080 (99.90384615384616%) | 100% |

All prior official aggregate group scores are retained. COLLIE c12 229/229, c14 226/228; eleven groups complete. CoQA internal closure 226/7983, Multi-IF 1047/13447, COLLIE 2078/2080. Internal closure is not correctness. A preceding candidate [`d177ff0`](https://github.com/gatchimuchio/MINIDORA-BETA/commit/d177ff0df938db43e6d0ef7a58ad735f31b48045) increased Multi-IF pooled overall to 17.055557116925264%, but decreased some strict metrics and Russian-language metrics; it was not adopted. The regression-causing broad segmentation/contract routing was narrowed.

Capabilities: seven independently sourced [Open Multilingual Wordnet lexical maps](data/multilingual-lexicon-NOTICE.md) provide language-specific concept lookup and word translation for French, Italian, Portuguese, Spanish, Russian, Hindi and Chinese, including explicit source language and sense ambiguity; missing equivalents are stated, not invented. The maps are lazy-loaded, native C17, and not models. This does not establish unrestricted multilingual generation. Source reading adds exact actor, morphological verb, particle and adjunct constraints for object gaps, preserving ambiguity. Generation preserves sentence boundaries for potentially abbreviated terminal words. The fixed oracle shows progress in COLLIE only. No item-level benchmark answers or checker modifications; aggregate diagnostics are separate from grading. R01–R13 OPEN, BETA_COMPLETE=false.

[Aggregate group and execution evidence](evidence/oracle-observation-20261224-multilingual-lexicon).

## Follow-up — Typed nested sentences and independent response representation (2026-12-24 JST)

Adopted implementation [`143cc1a185054da9be4a1c661f8c691129d90853`](https://github.com/gatchimuchio/MINIDORA-BETA/commit/143cc1a185054da9be4a1c661f8c691129d90853). [Native CI](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51400060942) Linux, Windows and sanitizer jobs all passed; 1,843 native dialogue turns passed locally. [Actual WebRun CI](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51400061041) all three jobs passed. [Fixed official oracle CI](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51400106717) all three jobs passed; 23,510 ordinary API turns returned without rejects or transport errors.

| Official evaluation | Previous main | Adopted | Target |
|---|---:|---:|---:|
| CoQA EM | 1.0% | 1.0% | 98.4373042715771% |
| CoQA F1 | 1.7% | 1.7% | 99.57025394870787% |
| Multi-IF pooled four-metric mean | 17.05255957694054% | 17.182093861245416% | 100% |
| COLLIE | 2078/2080 (99.90384615384616%) | 2078/2080 (99.90384615384616%) | 100% |

Every official aggregate group metric retained. Multi-IF pooled prompt strict 7.808433107756377%, instruction strict 26.223885251013407%; English pooled four-metric mean 14.815148328717816% (previous 14.186365484285657%). Third-turn strict remains 0.3374578177727784%. Internal closure: CoQA 226/7983, Multi-IF 1047/13447, COLLIE 2079/2080. Internal closure is not correctness. Two COLLIE c14 cases remain officially incorrect; one now has a generated candidate.

Capabilities: independent response-format decisions can serialize an honest unresolved status (e.g. JSON or quotation) without promoting it to a successful content result, accepting fabricated facts or storing a diagnostic as a factual source. Typed literal grammar prefers structurally complete quoted sentences when the literal-list meaning is ambiguous, preserving original operand bytes and rejecting equal-ranked alternatives. Grounded reading extends finite present and past polarity, explicit negation and class-constrained object gaps. A regression involving polysemous nouns was detected and fixed by requiring compatibility of all source noun senses or explicit lexical class coordinates; no benchmark item solution or checker modification. Multi-IF improvement is primarily first-turn English formatting, not general multilingual content completion. CoQA remains far below its target. R01–R13 OPEN, BETA_COMPLETE=false.

[Aggregate group and execution evidence](evidence/oracle-observation-20261224-typed-sentences).

## Follow-up — localized lexical semantics and clause projection (2026-12-24 JST)

Adopted implementation [`a9764f37a9698a8a3a8e209587753c4b86d1afed`](https://github.com/gatchimuchio/MINIDORA-BETA/commit/a9764f37a9698a8a3a8e209587753c4b86d1afed). [Native CI](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51403452439): Linux, Windows, ASan/UBSan/leak jobs passed; 1,861 dialogue turns passed locally. [Actual WebRun CI](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51403452350) all three jobs passed. [Fixed official oracle CI](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51403501014) all three scoring jobs passed; 23,510 ordinary API turns returned with no API rejection or transport error.

| Metric | Previous adopted | This revision | Target |
|---|---:|---:|---:|
| CoQA EM | 1.0% | 1.0% | 98.4373042715771% |
| CoQA F1 | 1.7% | 1.7% | 99.57025394870787% |
| Multi-IF pooled four-metric mean | 17.182093861245416% | 17.211598995086995% | 100% |
| COLLIE | 2078/2080 (99.90384615384616%) | 2078/2080 (99.90384615384616%) | 100% |

All prior official aggregate group metrics retained. Multi-IF strict prompt 7.845616122555217%, strict instruction 26.24571250389772%; third-turn strict unchanged at 0.3374578177727784%. Internal closure unchanged at CoQA 226/7983, Multi-IF 1047/13447, COLLIE 2079/2080. Internal closure is not correctness. CoQA first questions close only 33/500; the remaining deficiency is primarily reading and grounding, not only conversation carryover. COLLIE c14 remains 226/228.

Seven-language lexical noun queries use independently installed Open Multilingual WordNet concept relationships, with localized labels/classifications; localized request/format parsing was extended in selected languages. Unresolved response format is retained separately from accepted meaning and only explicit additive edits can reuse it. Quote attribution and independently delimited conjunction/relative clauses preserve original source provenance. The initial candidate [edca7f0](https://github.com/gatchimuchio/MINIDORA-BETA/commit/edca7f089cbacaf56fa57946bd8fec83770e511b) scored 17.213458145826937% Multi-IF but regressed a Russian loose metric and had a live-build test dependent on uncontrolled provider output; it was not adopted. The subsequent revision narrowed Russian parsing and made the offline representation regression explicitly offline; existing live transport tests remain. CoQA capability tests pass but no official improvement is established. No test items/answers embedded and no checker or input adapter changes. R01–R13 OPEN, BETA_COMPLETE=false.

[Aggregate execution and group evidence](evidence/oracle-observation-20261224-clause-projection).

## Follow-up — source-bound lexical paraphrase and identity (2026-12-24 JST)

Adopted implementation [`00d01f0bfb0c06e5bfc7981b75ccca4de06d1f6c`](https://github.com/gatchimuchio/MINIDORA-BETA/commit/00d01f0bfb0c06e5bfc7981b75ccca4de06d1f6c). [Native CI](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51405533666): Linux, Windows and sanitizers passed; 1,867 dialogue turns passed locally. [Actual WebRun CI](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51405533706) all jobs passed. [Fixed official oracle CI](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51405576475) all three scoring jobs passed.

| Metric | Previous main | This revision | Target |
|---|---:|---:|---:|
| CoQA EM | 1.0% | 1.1% | 98.4373042715771% |
| CoQA F1 | 1.7% | 1.8% | 99.57025394870787% |
| Multi-IF pooled four-metric mean | 17.211598995086995% | 17.211598995086995% | 100% |
| COLLIE | 2078/2080 | 2078/2080 | 2080/2080 |

All official aggregate group metrics retained. CoQA internal closure 235/7983 (+9), which is not correctness. Multi-IF and COLLIE official scores unchanged. All 23,510 API inputs returned without rejection or transport error. A separate [route observation](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51404413148) on previous main found 7,062 no-evidence routes among 7,628 reading turns and 4,290 frames across 500 source graphs. Therefore the priority is relation grounding and question interpretation, not only context retention.

The new source-bound fallback requires an explicit participant, unique shared verb sense, bounded noun-class and modifier alignment, unique name fragment resolution, and original source spans; it supports explicit naming and possessive identity requests. Approximate polar inference is excluded. HDS receives the lexical evidence rather than a fabricated answer. No benchmark items or answers embedded, no checker modification. Targets remain unmet; R01–R13 OPEN, BETA_COMPLETE=false.

[Aggregate evidence](evidence/oracle-observation-20261224-reading-paraphrase/aggregate.json).

## Follow-up — source-bound interrogative slot retrieval (2026-12-24 JST)

Adopted implementation [`6070a28992915f497a0246c3bdf0a4a72f88b96a`](https://github.com/gatchimuchio/MINIDORA-BETA/commit/6070a28992915f497a0246c3bdf0a4a72f88b96a). [Native CI](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51406982597): all Linux, Windows and sanitizer jobs passed; 1,873 dialogue turns passed locally. [Actual WebRun CI](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51406982600) all jobs passed. [Fixed official oracle CI](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51407021477) all three scoring jobs passed.

| Metric | Previous main | This revision | Target |
|---|---:|---:|---:|
| CoQA EM | 1.1% | 1.1% | 98.4373042715771% |
| CoQA F1 | 1.8% | 1.8% | 99.57025394870787% |
| Multi-IF pooled four-metric mean | 17.211598995086995% | 17.211598995086995% | 100% |
| COLLIE | 2078/2080 | 2078/2080 | 2080/2080 |

All official aggregate group metrics retained; official scores did not improve. CoQA internal closure 237/7983 (+2), which is not correctness. All 23,510 API inputs returned without rejection or transport error. New independently exercised capability: question slot compilation into participant, finite predicate, explicit suffix role constraints and typed answer gap, with ordered nominal modifier alignment, attested lexical relationships, observed source frames and conflict handling. No nearest-sentence or unsupported answer fabrication. The score demonstrates that additional source reading coverage remains necessary; polar proof and broader source parsing are priorities. No benchmark items or answers embedded, no checker modification. R01–R13 OPEN, BETA_COMPLETE=false.

[Aggregate evidence](evidence/oracle-observation-20261224-reading-slots/aggregate.json).

## Follow-up — source attributes, independent clauses and auxiliary-chain reading (2026-12-24 JST)

Adopted implementation [`d9f93fcbb10297d8cc7fd28835dd03c8b4ee2d57`](https://github.com/gatchimuchio/MINIDORA-BETA/commit/d9f93fcbb10297d8cc7fd28835dd03c8b4ee2d57). [Native CI](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51410039037): Linux, Windows and sanitizer jobs passed; 1,900 dialogue turns passed locally. [Actual WebRun CI](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51410039060) all jobs passed. [Fixed official oracle CI](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51410081094) all three scoring jobs passed.

| Metric | Previous main | This revision | Target |
|---|---:|---:|---:|
| CoQA EM | 1.1% | 1.3% | 98.4373042715771% |
| CoQA F1 | 1.8% | 2.1% | 99.57025394870787% |
| Multi-IF pooled four-metric mean | 17.211598995086995% | 17.211598995086995% | 100% |
| COLLIE | 2078/2080 | 2078/2080 | 2080/2080 |

Every official aggregate group metric retained. CoQA internal closure 274/7983 (+37), which is not correctness. All 23,510 ordinary API inputs returned without rejection or transport error. The cumulative capabilities include explicit polar proposition matching, source-bound attributes (nominal color, age, name, profession), independent clause and adjacent unambiguous pronoun projection, quantity/reason spans, bounded accepted-answer follow-up context, and tense/aspect/voice-specific auxiliary chains with typed calendar-value extraction. The separately developed local candidate db8bac583bc7ad10ff6f4e86328e3d98f72dd503 was integrated into the current code and reverified rather than treated as a current score.

Intermediate polar candidate [`1c06a2e7c0ea0629dbc5d5f63ad516599075bfc7`](https://github.com/gatchimuchio/MINIDORA-BETA/commit/1c06a2e7c0ea0629dbc5d5f63ad516599075bfc7) had unchanged official scores; native CI passed, one real general-index request timed out. A separate question-mention candidate [`458c6d00a2797036ee7c488598785e2334ba8194`](https://github.com/gatchimuchio/MINIDORA-BETA/commit/458c6d00a2797036ee7c488598785e2334ba8194) had CoQA EM 1.0% and F1 1.8%, with children-stories EM 1.8% versus 1.9% on previous main. It was rejected despite passing native/actual-web CI. Its unresolved-question mention and template changes were excluded from the adopted revision. No benchmark items or answers embedded, no checker modification. Targets remain substantially unmet; R01–R13 OPEN, BETA_COMPLETE=false.

[Aggregate evidence](evidence/oracle-observation-20261224-reading-attributes-aux/aggregate.json).

## Follow-up — nominal property questions and calendar roles (2026-12-24 JST)

Adopted implementation [`61d335252ef4e00d45b4e89be6a1c91a4420272d`](https://github.com/gatchimuchio/MINIDORA-BETA/commit/61d335252ef4e00d45b4e89be6a1c91a4420272d). [Native CI](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51410892326): Linux, Windows and sanitizer jobs passed; 1,904 dialogue turns passed locally. [Actual WebRun CI](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51410892363) all jobs passed. [Fixed official oracle CI](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51410927907) all three scoring jobs passed.

| Metric | Previous main | This revision | Target |
|---|---:|---:|---:|
| CoQA EM | 1.3% | 1.3% | 98.4373042715771% |
| CoQA F1 | 2.1% | 2.1% | 99.57025394870787% |
| Multi-IF pooled four-metric mean | 17.211598995086995% | 17.211598995086995% | 100% |
| COLLIE | 2078/2080 | 2078/2080 | 2080/2080 |

Every official aggregate group metric retained. Children-stories EM 2.4% → 2.5%; CoQA internal closure 275/7983 (+1, not correctness). Overall scores remain unchanged. All 23,510 ordinary API inputs returned without rejection or transport error. Explicit property-of constructs, question/source nominal descriptions with ordered extra source modifiers, and calendar year/month/day subfields in source time adjuncts now have independent source-bound routes and regression fixtures. No benchmark items or answers embedded and no checker modification. R01–R13 OPEN, BETA_COMPLETE=false.

[Aggregate evidence](evidence/oracle-observation-20261224-reading-calendar-roles/aggregate.json).

## Follow-up — source pronoun coordinates and quoted dialogue roles (2026-12-24 JST)

Adopted implementation [`e632a4c5468b09ea3825686b0ee4d3a88a1c0f0c`](https://github.com/gatchimuchio/MINIDORA-BETA/commit/e632a4c5468b09ea3825686b0ee4d3a88a1c0f0c). [Native CI](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51412404678): Linux, Windows and sanitizer jobs passed; 1,917 dialogue turns passed locally. [Actual WebRun CI](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51412404706) all jobs passed. [Fixed official oracle CI](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51412440037) all three scoring jobs passed.

| Metric | Previous main | This revision | Target |
|---|---:|---:|---:|
| CoQA EM | 1.3% | 1.4% | 98.4373042715771% |
| CoQA F1 | 2.1% | 2.2% | 99.57025394870787% |
| Multi-IF pooled four-metric mean | 17.211598995086995% | 17.211598995086995% | 100% |
| COLLIE | 2078/2080 | 2078/2080 | 2080/2080 |

Every official aggregate group metric retained. CoQA internal closure 286/7983 (+11, not correctness). All 23,510 ordinary API inputs returned without rejection or transport error. Matching source and question pronouns can now anchor a clause without fabricating the identity of its subject. Quote-aware speech attribution connects explicit speakers, recipients and contiguous spoken content, including curly quotes; conflicting coordinates and negative assertions retain conservative boundaries. No benchmark items or answers embedded and no checker modification. The absolute CoQA score remains far below target; R01–R13 OPEN, BETA_COMPLETE=false.

[Aggregate evidence](evidence/oracle-observation-20261224-reading-pronoun-quote/aggregate.json).

## Follow-up — source role composition and lexical predicates (2026-12-24 JST)

Adopted implementation [`4f65355a661efe3e64c69a1b4d77997711f94de5`](https://github.com/gatchimuchio/MINIDORA-BETA/commit/4f65355a661efe3e64c69a1b4d77997711f94de5). [Native CI](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51414120319): Linux, Windows and sanitizer jobs passed; 1,924 dialogue turns passed locally. [Actual WebRun CI](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51414120369) all jobs passed. [Fixed official oracle CI](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51414161550) all three scoring jobs passed.

| Metric | Previous main | This revision | Target |
|---|---:|---:|---:|
| CoQA EM | 1.4% | 1.4% | 98.4373042715771% |
| CoQA F1 | 2.2% | 2.2% | 99.57025394870787% |
| Multi-IF pooled four-metric mean | 17.211598995086995% | 17.211598995086995% | 100% |
| COLLIE | 2078/2080 | 2078/2080 | 2080/2080 |

Every official aggregate group metric retained; mid-high school F1 1.9% → 2.0%. CoQA internal closure 288/7983 (+2, not correctness). All 23,510 ordinary API inputs returned without rejection or transport error. Source-frame role composition binds explicit actor, recipient, theme, time, origin, destination and other arguments without order dependence on a single parse. Attested shared lexical predicates can recover source spans when the ordinary graph cannot parse the full clause. Confirmed lexical category entailment supports argument alignment, not fabricated source properties. Existing runtime routes still have coverage and role-attribution deficiencies. No benchmark items or answers embedded and no checker modification. Targets substantially unmet; R01–R13 OPEN, BETA_COMPLETE=false.

[Aggregate evidence](evidence/oracle-observation-20261224-reading-role-composition/aggregate.json).

## Follow-up — temporal clauses and question referents (2026-12-24 JST)

Adopted implementation [`f1bdd2ab95840c89a32426a9c235fba7cd69c9ef`](https://github.com/gatchimuchio/MINIDORA-BETA/commit/f1bdd2ab95840c89a32426a9c235fba7cd69c9ef). [Native CI](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51415507713): Linux, Windows and sanitizer jobs passed; 1,937 dialogue turns passed locally. [Actual WebRun CI](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51415507664) all jobs passed. [Fixed official oracle CI](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51415548841) all three scoring jobs passed.

| Metric | Previous main | This revision | Target |
|---|---:|---:|---:|
| CoQA EM | 1.4% | 1.4% | 98.4373042715771% |
| CoQA F1 | 2.2% | 2.2% | 99.57025394870787% |
| Multi-IF pooled four-metric mean | 17.211598995086995% | 17.211598995086995% | 100% |
| COLLIE | 2078/2080 | 2078/2080 | 2080/2080 |

Every official aggregate group metric retained; news EM 0.7% → 0.8%. CoQA internal closure 291/7983 (+3, not correctness). All 23,510 ordinary API inputs returned without rejection or transport error. Composite-clause projection and explicit finite past temporal linkage license independent event extraction and reversal of before/after relations. An immediately preceding unanswered question can retain its explicit unique named referent without asserting its queried proposition; the subsequent question must find independent source evidence. Competing named or human participants block that fallback. No benchmark items or answers embedded and no checker modification. Targets substantially unmet; R01–R13 OPEN, BETA_COMPLETE=false.

[Aggregate evidence](evidence/oracle-observation-20261224-reading-temporal-context/aggregate.json).

## Follow-up — directional quote boundaries and parallel literal lists (2026-12-24 JST)

Adopted implementation [`7921624092277791a4d7c33358a37a4fa20b7cf9`](https://github.com/gatchimuchio/MINIDORA-BETA/commit/7921624092277791a4d7c33358a37a4fa20b7cf9). [Native CI](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51416933263): Linux, Windows and sanitizer jobs passed; 1,940 dialogue turns passed locally. [Actual WebRun CI](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51416933279) all jobs passed. [Fixed official oracle CI](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51416974924) all three scoring jobs passed.

| Metric | Previous main | This revision | Target |
|---|---:|---:|---:|
| CoQA EM | 1.4% | 1.4% | 98.4373042715771% |
| CoQA F1 | 2.2% | 2.2% | 99.57025394870787% |
| Multi-IF pooled four-metric mean | 17.211598995086995% | 17.211598995086995% | 100% |
| COLLIE | 2078/2080 | **2080/2080 (100%)** | 2080/2080 |

COLLIE passes all 2,080 official instances, all categories, with the unchanged public checker and normal API. Every other official aggregate group metric retained. All 23,510 ordinary API inputs returned without rejection or transport error. Quoted literal list parsing now distinguishes directional opening/closing quote boundaries and preserves parallel operand cardinality without requiring repeated explicit paragraph counts. Supplied literal punctuation is retained and is not required to be a grammatical standalone sentence. An initial broader alternative-tokenization candidate regressed on c14 (1,869/2,080 overall) and was discarded; the adopted bounded alternative path retains already valid greedy parses except for structurally collapsed single-operand parallel lists. No benchmark items or answers embedded and no checker modification. COLLIE target met; CoQA and Multi-IF targets remain substantially unmet; R01–R13 OPEN, BETA_COMPLETE=false.

[Aggregate evidence](evidence/oracle-observation-20261224-directional-quote-list/aggregate.json).

## Follow-up — Japanese canonical semantic coordinates (2026-12-24 JST)

Adopted implementation [`2afb69a89807588027442f099b2ba4121694a986`](https://github.com/gatchimuchio/MINIDORA-BETA/commit/2afb69a89807588027442f099b2ba4121694a986). [Native CI](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51424435883): Linux, Windows and leak-enabled sanitizer jobs passed; 1,940 dialogue turns plus canonical-key and legacy-TSV assertions. [Actual WebRun CI](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51424435826): all jobs passed after retrying only the live-HTTPS job that initially received HTTP 200 with an invalid search response. [Fixed official oracle CI](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51424484456): all three jobs passed on the exact implementation.

| Metric | Previous main | This revision | Target |
|---|---:|---:|---:|
| CoQA EM | 1.4% | 1.4% | 98.4373042715771% |
| CoQA F1 | 2.2% | 2.2% | 99.57025394870787% |
| Multi-IF pooled four-metric mean | 17.211598995086995% | 17.211598995086995% | 100% |
| COLLIE | 2080/2080 | **2080/2080 (100%)** | 2080/2080 |

All official aggregate groups were retained; all 23,510 ordinary API inputs returned without rejection or transport error. The migration establishes Japanese canonical keys for the registered relations, event predicates, state families and relational terms, connects their existing consumers, and preserves the legacy custom bilingual fact-key and memory contracts. The English lexical adapter and original source spans are retained. The full general-purpose Japanese semantic pipeline is not complete: the English document graph still performs English lemma/span alignment. [Audit and remaining work](JAPANESE_BASIS.md). No benchmark items or answers embedded, no checker modifications. R01–R13 OPEN, BETA_COMPLETE=false.

[Aggregate evidence](evidence/japanese-canonical-20261224/aggregate.json).

## Follow-up — Japanese canonical discourse and role extraction (2026-12-24 JST)

Adopted implementation [`4be360be28572cdfcd85ec6de86af2b52f0235f7`](https://github.com/gatchimuchio/MINIDORA-BETA/commit/4be360be28572cdfcd85ec6de86af2b52f0235f7), based on the Japanese canonical key migration. [Native CI](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51428407286) passed Linux, Windows and sanitizers; 1,992 local dialogue turns passed. [Actual WebRun CI](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51428407318) passed all jobs. [Fixed official oracle CI](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51428449825) passed all three scoring jobs on the exact revision.

| Metric | Previous main | Adopted revision | Target |
| --- | ---: | ---: | ---: |
| CoQA EM | 1.4% | 1.6% | 98.4373042715771% |
| CoQA F1 | 2.2% | 2.5% | 99.57025394870787% |
| Multi-IF pooled average | 17.2116% | 17.2610% | 100% |
| COLLIE | 100% | 100% (2,080/2,080) | 100% |

All official subgroup metrics retained or increased relative to previous main; all 23,510 normal API inputs returned without transport errors or rejection. Reading now retains accepted polar and adjunct question context, handles interrogative contractions, extracts typed subjects, distinguishes noun-phrase heads from attached prepositional modifiers, and composes independently observed predicate/participant roles. Explicit source conditions and contradictions are retained. Multi-IF gains reflect general constraint parsing and composition. General WebRun attempts an independent public RSS provider if its primary HTML provider fails or returns no results. The Japanese canonical keys and legacy bilingual contracts remain intact. No benchmark items or answers embedded; unchanged official checkers; no external AI. COLLIE target retained; CoQA and Multi-IF targets remain substantially unmet. R01–R13 OPEN; BETA_COMPLETE=false.

[Aggregate evidence](evidence/oracle-observation-20261224-japanese-discourse/aggregate.json).

## Follow-up — Question-directed clause and polar role reanalysis (2026-12-24 JST)

Adopted implementation [`02f9f3d1651c32401236c9e1f674a2c50c97f694`](https://github.com/gatchimuchio/MINIDORA-BETA/commit/02f9f3d1651c32401236c9e1f674a2c50c97f694). [Native CI](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51429980768) passed Linux, Windows and sanitizers; 1,992 local dialogue turns and direct role-reanalysis assertions passed. [Actual WebRun CI](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51429980660) and [fixed official oracle CI](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51430025335) passed all jobs.

| Metric | Previous main | Adopted revision | Target |
| --- | ---: | ---: | ---: |
| CoQA EM | 1.6% | 1.6% | 98.4373042715771% |
| CoQA F1 | 2.5% | 2.5% | 99.57025394870787% |
| Multi-IF pooled average | 17.2610% | 17.2610% | 100% |
| COLLIE | 100% | 100% (2,080/2,080) | 100% |

CoQA children's stories EM 3.4% → 3.5%, F1 4.7% → 4.8%; internal closure 344 → 345. No other aggregate group metric decreased. All 23,510 normal API inputs returned without rejection or transport errors. Question-directed reanalysis considers alternative finite predicate boundaries in source sentences; polar role binding retains argument/direction constraints, rejects ambiguous subjects and distinguishes interrogative source text from assertions. All existing tests retained. The small subgroup gain does not establish broad reading competence. No dataset answers embedded, no checker modifications, no decision-core change. R01–R13 OPEN; BETA_COMPLETE=false.

[Aggregate evidence](evidence/oracle-observation-20261224-query-role-reanalysis/aggregate.json).


## Follow-up — lexical meaning and typed adjunct extraction (2026-12-24 JST)

Adopted implementation [`ea3f1a2d0ebcd03907dc6b73a8308e03c9ece1bc`](https://github.com/gatchimuchio/MINIDORA-BETA/commit/ea3f1a2d0ebcd03907dc6b73a8308e03c9ece1bc). Expands nominal concept alignment and name fragments, directed lexical verb entailment, and semantic/morphological matching for typed adjuncts while preserving nominal phrase boundaries and directional location roles. Native Linux/Windows/sanitizer [CI](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51431784085), actual [WebRun CI](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51431783976), and [fixed official oracle CI](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51431848842) passed; 1,996 native dialogue turns passed.

| Benchmark | Previous | Current | Target |
|---|---:|---:|---:|
| CoQA EM / F1 | 1.6 / 2.5% | 1.6 / 2.5% | 98.4373 / 99.5703% |
| Multi-IF pooled | 17.2610% | 17.2610% | 100% |
| COLLIE | 2080/2080 | 2080/2080 | 100% |

CoQA internal closure increased 345 to 349; children's stories EM 3.5 to 3.6 and mid-high school F1 2.2 to 2.3. All previously measured aggregate groups retained or improved. Overall CoQA remains unchanged and far below the target. Product scope remains incomplete; further meaning extraction and instruction composition are required. No checker, dataset, answer references, legacy implementations, or decision core changed.

[Aggregate evidence](evidence/oracle-observation-20261224-lexical-roles/aggregate.json).


## Follow-up — discourse reference, auxiliary and relative roles (2026-12-24 JST)

Adopted implementation [`838192c28820f95f7bc4fed5826e936f9ea3d666`](https://github.com/gatchimuchio/MINIDORA-BETA/commit/838192c28820f95f7bc4fed5826e936f9ea3d666). Adds nominal possessive/of relationships, compatible human antecedents, aspect-aware passive/progressive/perfect role binding, relative defining questions, and terminal name references in prior questions. Corrects destination-as-person extraction. [Native CI](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51433742613), [actual WebRun CI](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51433742706) and [fixed official oracle CI](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51433803369) all passed; 2,009 dialogue turns and direct assertions passed.

| Benchmark | Previous | Current | Target |
|---|---:|---:|---:|
| CoQA EM / F1 | 1.6 / 2.5% | 1.6 / 2.5% | 98.4373 / 99.5703% |
| Multi-IF pooled | 17.2610% | 17.2610% | 100% |
| COLLIE | 2080/2080 | 2080/2080 | 100% |

Children's stories F1 increased 4.8 to 4.9; all other reported group scores preserved. Internal closure decreased 349 to 348, an internal resolution diagnostic rather than official correctness. The overall CoQA score is unchanged; full natural-language understanding and Multi-IF constraint composition remain incomplete. No checker, dataset, answer references, legacy implementations or decision core changed.

[Aggregate evidence](evidence/oracle-observation-20261224-discourse-auxiliary-relative/aggregate.json).

## Follow-up — source semantic coordinates and discourse continuity (2026-12-24 JST)

Adopted implementation [`1a3dca5324b0e85a56367fc9d5ee97651d114740`](https://github.com/gatchimuchio/MINIDORA-BETA/commit/1a3dca5324b0e85a56367fc9d5ee97651d114740), based on main `0ca56c26099b8c9e9e8f9c6a65bb59affb564175`. [Native CI](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51435606452), [actual WebRun CI](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51435606627), and [fixed official oracle CI](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51435673779) all passed. Native dialogue regression: 2,026 turns. No decision-core, benchmark checker, dataset, legacy implementation, or answer reference changed.

| Benchmark | Previous main | Adopted revision | Target |
|---|---:|---:|---:|
| CoQA EM / F1 | 1.6 / 2.5% | **1.9 / 2.9%** | 98.4373 / 99.5703% |
| Multi-IF pooled | 17.2610% | 17.2610% | 100% |
| COLLIE | 2080/2080 | **2080/2080 (100%)** | 100% |

| CoQA group | Previous EM / F1 | Current EM / F1 |
|---|---:|---:|
| Children stories | 3.6 / 4.9 | 4.0 / 5.4 |
| Literature | 0.9 / 1.5 | 1.2 / 1.9 |
| Mid-high school | 1.4 / 2.3 | 1.6 / 2.6 |
| News | 0.8 / 1.5 | 1.0 / 1.8 |
| Wikipedia | 1.7 / 2.7 | 2.0 / 3.1 |

All official aggregate groups retained or improved (floating-point rounding tolerance 1e-12 for pooled metrics). All 23,510 ordinary API inputs returned without rejection or transport error and without web calls in the fixed benchmark run. CoQA internal closure 348 to 398 out of 7983, a resolution diagnostic rather than correctness. Added question-local partial proposition frames; independent nominal/quantity/choice coordinates; subject, predicate, object and adjunct alignment; source-local anaphoric chains; retention of explicit question participants independent of answer success; nominal genitive/of/apposition and stranded preposition interpretation. Ambiguous competing evidence remains subject to the unchanged HDS decision path.

Earlier integration candidate `6dc21f834a5a3aefcae4cfad5b183c609744f12e` failed AddressSanitizer on absent relation-marker index arithmetic and was not adopted. The corrected revision passed leak-enabled CI and independent scoring. CoQA aggregate remains near the bottom of the scale: only 152/2381 WHAT and 7/638 DID questions reached internal resolution; full meaning extraction, discourse and instruction composition remain incomplete. R01–R13 OPEN; BETA_COMPLETE=false.

[Aggregate evidence](evidence/oracle-observation-20261224-semantic-extraction/aggregate.json).


## Follow-up — integrated semantic extraction and multilingual JSON contracts (2026-12-24 JST)

Adopted implementation [`189e553490cb0a70f1f57a608475c56be0ff8851`](https://github.com/gatchimuchio/MINIDORA-BETA/commit/189e553490cb0a70f1f57a608475c56be0ff8851), merging independently verified semantic-extraction main `471bdc880695bdd3aa2241a5edd149c2683d1c0a` and multilingual contract candidate `e0bf7533a62fa0eefdbfa4ffd55ecd894f60ec11`. [Native CI](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51436923885), [actual WebRun CI](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51436923907), [fixed official oracle CI](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51436962966) all passed; 2,032 native dialogue turns.

| Official benchmark | Previous main | Integrated | Target |
|---|---:|---:|---:|
| CoQA EM / F1 | 1.9 / 2.9% | 1.9 / 2.9% | 98.4373 / 99.5703% |
| Multi-IF pooled average | 17.2610% | **17.7034%** | 100% |
| COLLIE | 2,080 / 2,080 | 2,080 / 2,080 | 100% |

All official aggregate group metrics retained or increased; all 23,510 inputs were returned through the ordinary API. JSON format strict passes increased from 0 to 217 of 829 instructions by explicit multilingual response-format intent, serializing unresolved status without promoting it to accepted content. Source-local nominal composition, bounded quantity and ownership relations remain connected to the existing HDS decision core. CoQA internal closure changed from 398 to 397 (not a correctness metric); official EM/F1 were unchanged in every domain. No dataset, answer key, scorer, decision core, or frozen implementation changed. CoQA and Multi-IF remain substantially below target; R01–R13 OPEN, BETA_COMPLETE=false. [Aggregate evidence](evidence/oracle-observation-20261224-integrated-semantic-json/aggregate.json).


## Follow-up — local polar and measurement coordinates with persistent format controls (2026-12-24 JST)

Adopted implementation [`8f812284d01f2dcd1484fa13f9acfd523ffb5cc7`](https://github.com/gatchimuchio/MINIDORA-BETA/commit/8f812284d01f2dcd1484fa13f9acfd523ffb5cc7), based on `3965ab3a7f7d2f4cbb84b4fb8be2957b5e4ddc0f`. [Native CI](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51440760609), [actual WebRun CI](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51440760552), [fixed official oracle CI](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51440882884) all passed; 2,052 native dialogue turns.

| Official benchmark | Previous main | Current | Target |
|---|---:|---:|---:|
| CoQA EM / F1 | 1.9 / 2.9% | 1.9 / 2.9% | 98.4373 / 99.5703% |
| Multi-IF pooled average | 17.7034% | **17.8196%** | 100% |
| COLLIE | 2,080 / 2,080 | 2,080 / 2,080 | 100% |

CoQA children-stories F1 5.4% → 5.5% with all other official group metrics retained; internal closure 397 → 401 (not correctness). Source-local measurement coordinates, independently asserted matrices, grammatical polar entailment and adopted human-answer referents add general capabilities. Output controls preserve deictic format ownership and use explicit interval notation in diagnostics without inserting a comma. The earlier measurement candidate `5181c748b43ed624092740d290e3deb24b9cb48b` was not adopted: its live HTTPS job failed on an invalid HTTP 200 search response; the integrated successor passed live WebRun without any web-code modification. All 23,510 ordinary API inputs returned. No benchmark items or answers embedded, no checker modification, no decision-core or frozen implementation change. Targets remain substantially unmet; R01–R13 OPEN, BETA_COMPLETE=false. [Aggregate evidence](evidence/oracle-observation-20261224-polar-matrix-coordinates/aggregate.json).


## Follow-up — nominal identity, causal edges and multilingual composition (2026-12-24 JST)

Adopted implementation [`8665d1eb0f5f83c2c3ce469e1653a7dc47096065`](https://github.com/gatchimuchio/MINIDORA-BETA/commit/8665d1eb0f5f83c2c3ce469e1653a7dc47096065), based on `37e1c65eb9d87ba912a24bd9f8e8da205ff09d02`. [Native CI](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51443908985), [actual WebRun CI](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51443908987), [fixed official oracle CI](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51443789438) all passed; 2,061 native dialogue turns.

| Official benchmark | Previous main | Current | Target |
|---|---:|---:|---:|
| CoQA EM / F1 | 1.9 / 2.9% | **2.0 / 3.0%** | 98.4373 / 99.5703% |
| Multi-IF pooled average | 17.8196% | **18.2690%** | 100% |
| COLLIE | 2,080 / 2,080 | 2,080 / 2,080 | 100% |

All official aggregate group metrics retained or increased. Source-local embedded nominal identity and acronym expansion, explicit causal coordinates and multilingual quote, prefix/suffix and cardinality composition feed existing evidence and output constraints. CoQA internal closure 401 → 412 (not correctness); causal extraction did not independently raise aggregate CoQA scores. The intermediate candidates were not adopted; one actual WebRun job each failed on external responses, while the integrated candidate passed all actual WebRun jobs. All 23,510 ordinary API inputs returned. No benchmark-specific answers, checker changes, decision-core changes or frozen implementation changes. Targets remain substantially unmet; R01–R13 OPEN, BETA_COMPLETE=false. [Aggregate evidence](evidence/oracle-observation-20261224-causal-identity-cardinality/aggregate.json).


## Follow-up — dictionary morphology and role binding (2026-12-24 JST)

Implementation: [`f2ac7db`](https://github.com/gatchimuchio/MINIDORA-BETA/commit/f2ac7db65e815d5a4e138f0ab3d6688cd4401825). Dictionary-attested productive verb morphology including silent-e and -ie inflection; nominal property, owner and cardinality coordination; explicit existential and possession semantics; modal/report/intent boundary preservation; negation and parallel subject follow-up. Decision core and frozen implementations unchanged. Native 2,081 dialogue turns; [Linux/Windows/sanitizer](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51446825899), [actual WebRun](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51446825934), and [fixed official oracles](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51446835458) all passed. Official CoQA EM 2.1%, F1 3.1% (7,983 turns); Multi-IF overall 18.26901089168997% (13,447 turns); COLLIE 2,080/2,080. No aggregate group regression compared with previous main. CoQA and Multi-IF remain substantially below target. Evidence: [aggregate.json](evidence/oracle-observation-20261224-dictionary-morphology-presence/aggregate.json).


## Follow-up — output ownership and paragraph coordinates (2026-12-24 JST)

Implementation: [`e5a0388`](https://github.com/gatchimuchio/MINIDORA-BETA/commit/e5a0388f9eecac6a4d4af3027659b785d9491ba1). Complete response-owned formatting directives now bind independently of an unfamiliar content-request verb; alternate first-word-of-paragraph formulations share the same ordinal constraint. Native 2,081 dialogue turns; [Linux/Windows/sanitizer](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51449327007), [actual WebRun](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51449326979), and [fixed official oracles](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51449335113) all passed. CoQA EM 2.1%, F1 3.1%; Multi-IF overall 18.26901089168997% → 18.281483607623866%; COLLIE 2,080/2,080. All prior main aggregate group metrics retained or improved. The preceding matrix-extraction variants with CoQA regression were not adopted. The decision core, official checkers and frozen versions are unchanged. Targets remain substantially unmet. [Aggregate evidence](evidence/oracle-observation-20261224-output-ownership-paragraph-start/aggregate.json).


## Follow-up — matrix assertions and grouped numerals (2026-12-24 JST)

Implementation: [`1151411`](https://github.com/gatchimuchio/MINIDORA-BETA/commit/1151411afd90d93d12e13783f178b634203e217c). Source matrix extraction retains an explicitly causal, temporal or concessive adjunct without promoting its unestablished event. English grouped integers are preserved as a single quantity across the reading graph and span grammar; approximate and bounded quantities retain their explicit qualifier. Native 2,087 dialogue turns; [Linux/Windows/sanitizer](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51450853355), [actual WebRun](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51450853437), and [fixed official oracles](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51450863284) all passed. CoQA EM 2.1%, F1 3.1% overall (Wikipedia EM 2.4 → 2.5%, F1 3.5 → 3.6%); Multi-IF 18.281483607623866%; COLLIE 2,080/2,080. All prior aggregate groups retained or increased. The localized title-only candidate was not adopted because later-turn Multi-IF metrics regressed. The decision core, official checkers and frozen versions are unchanged. Targets remain substantially unmet. [Aggregate evidence](evidence/oracle-observation-20261224-matrix-grouped-numerals/aggregate.json).


## Follow-up — controlled participles and voice (2026-12-24 JST)

Implementation: [`997705e`](https://github.com/gatchimuchio/MINIDORA-BETA/commit/997705e0a2343d888d6b8924f3c9c4631cb084f1). Independently asserted reduced participial and actual-perception clauses retain their grammatical controller; intention and report scope remain separate. Simple active interrogatives can retrieve source roles from an explicit passive agent, and the span parser cannot treat a passive patient plus auxiliary as an agent. Native 2,097 dialogue turns; [Linux/Windows/sanitizer](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51453165145), [actual WebRun](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51453165078), and [fixed official oracles](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51453174205) all passed. CoQA EM 2.1%, F1 3.1%; Multi-IF 18.281483607623866%; COLLIE 2,080/2,080. All measured prior main score groups retained; no score gain in this candidate. Internal CoQA closure decreased from 417 to 413. Independent aggregate diagnostic: 500 documents, 4,405 source frames, 6,937 reading turns with no evidence and no ambiguity/conflict block. Decision core, official checkers and frozen versions unchanged. Targets remain substantially unmet. [Aggregate evidence](evidence/oracle-observation-20261224-controlled-predication-voice/aggregate.json).


## Follow-up — controlled decision and predicative relatives (2026-12-24 JST)

Implementation: [`4bf4178`](https://github.com/gatchimuchio/MINIDORA-BETA/commit/4bf4178e71d3659b45030723d24ed1e476ce347e). Matrix action extraction preserves infinitival decision/intent operands including intervening adjuncts, without asserting the intended event. Copular class descriptions with relatives project the explicit relative predicate onto the grammatical subject. Native 2,103 dialogue turns; [Linux/Windows/sanitizer](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51454178069), [actual WebRun](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51454178062), and [fixed official oracles](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51454186399) all passed. CoQA overall EM 2.1%, F1 3.1%; children stories EM 4.1 → 4.2%, F1 5.6 → 5.7%; Multi-IF 18.281483607623866%; COLLIE 2,080/2,080. No prior aggregate score group regressed. Decision core, official checkers and frozen versions unchanged. CoQA and Multi-IF targets remain substantially unmet. [Aggregate evidence](evidence/oracle-observation-20261224-controlled-decision-relatives/aggregate.json).


## Follow-up — grammatical coordination and creative retry (2026-12-24 JST)

Implementation: [`975fff2`](https://github.com/gatchimuchio/MINIDORA-BETA/commit/975fff244e1dcbbec0025b051bbb02af13e3812a). Coordinated clauses inherit the grammatical subject from passive or active statements rather than the prior semantic agent; the legacy event index obeys the same scope. A failed but understood creative task retains its typed plan and constraints for explicit correction, without promoting a diagnostic to adopted content. Paragraph-initial literal realization separates the requested word from punctuation. Native 2,116 dialogue turns; [Linux/Windows/sanitizer](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51456577689), [actual WebRun](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51456577658), and [fixed official oracles](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51456586652) passed. CoQA overall EM 2.1%, F1 3.1%; children stories EM 4.2 → 4.3%, F1 5.7% retained; Multi-IF 18.281483607623866%; COLLIE 2,080/2,080. No prior aggregate group regressed. No Multi-IF score gain. Decision core, official checkers and frozen versions unchanged. Targets remain substantially unmet. [Aggregate evidence](evidence/oracle-observation-20261224-coordination-creative-retry/aggregate.json).


## Follow-up — compositional multilingual quantity grammar (2026-12-24 JST)

Implementation: [`f76491b`](https://github.com/gatchimuchio/MINIDORA-BETA/commit/f76491ba96868de7ff2b654d6a72fc54bc34f6dd). Seven non-English locales independently bind response ownership, modality, operation, quantity and unit, including localized number words; Hindi sentence boundaries and additive continuation ownership are preserved. Only complete output-control parses are accepted. Native 2,118 dialogue turns; [Linux/Windows/sanitizer](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51458072855), [actual WebRun](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51458072869) and [fixed official oracles](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51458081276) all passed. Multi-IF 18.281483607623866 → 18.439443419776246%; CoQA EM 2.1%, F1 3.1%; COLLIE 2,080/2,080. No prior aggregate score group regressed. Decision core, official checkers and frozen versions unchanged. CoQA and Multi-IF targets remain substantially unmet. [Aggregate evidence](evidence/oracle-observation-20261224-localized-quantity-grammar/aggregate.json).



## Follow-up — document topic and compatible output conditions (2026-12-24 JST)

Implementation: [`18df5ba`](https://github.com/gatchimuchio/MINIDORA-BETA/commit/18df5ba418a5e40414a985fa6656e7032f7cf9a3). Explicit document-wide topic questions retrieve existing source-extractive summaries; narrative focus uses distinct asserted actor events with ambiguity checks. Incomplete content requests retain their unresolved state while independently compatible output predicates are realized using the unchanged internal contract verifier. Native 2,122 dialogue turns; [Linux/Windows/sanitizer](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51465140354), [actual WebRun](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51465140372), and [fixed official oracles](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51465149480). CoQA overall official EM 2.1%, F1 3.1% (unrounded F1 3.1268765583216704 → 3.1306291817911243%; children stories F1 5.7 → 5.8%); Multi-IF pooled average 18.439443419776246 → 18.547861995199995%; COLLIE 2,080/2,080. The localized surface grammar candidate with Multi-IF regression was not adopted. The decision core, official checkers and frozen implementations remain unchanged. CoQA and Multi-IF targets remain substantially unmet; BETA_COMPLETE=false. [Aggregate evidence](evidence/oracle-observation-20261224-document-topic-status/aggregate.json).


## Follow-up — shared nominal source evidence (2026-12-24 JST)

Implementation: [`ec79e57`](https://github.com/gatchimuchio/MINIDORA-BETA/commit/ec79e57df14ada4845d4cd80eb10f0eb2e7b018c). Source-extractive nominal relation decoding shares explicit owner/relation/value coordinates across supplied documents and retrieval. Exact source title prefixes and short conventional citation annotations are normalized without replacing evidence; coordinated property labels share their explicit owner. Non-subsective modifiers are not silently dropped. Native 2,124 dialogue turns; [Linux/Windows/sanitizer](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51467074505), [actual WebRun](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51467074563) (failed Windows live provider on first attempt; failed-job retry passed), and [fixed official oracles](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51467082338) passed. The prior main post-adoption WebRun failed and its failed-job retry also failed ([run](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51465774133)). CoQA official EM 2.1%, F1 3.1% (unrounded F1 3.1306291817911243%); Multi-IF 18.547861995199995%; COLLIE 2,080/2,080. No aggregate score group regressed and CoQA individual score decreases = 0 in local fixed oracle. No score increase in this repair. Decision core, official checkers and frozen implementations unchanged. CoQA and Multi-IF targets remain substantially unmet; BETA_COMPLETE=false. [Aggregate evidence](evidence/oracle-observation-20261224-shared-nominal-evidence/aggregate.json).


## Follow-up — localized comma control (2026-12-24 JST)

Implementation: [`fbdcb41`](https://github.com/gatchimuchio/MINIDORA-BETA/commit/fbdcb4168a8e3431f1476afefaa2d9f4e25658b1). Complete localized prohibitions separate response owner, operator and comma noun into a common punctuation predicate. Native 2,124 dialogue turns; [Linux/Windows/sanitizer](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51468530743), [actual WebRun](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51468530772) (Windows live-source check failed once; failed-job retry passed), and [fixed official oracles](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51468539326) passed. Multi-IF pooled average 18.547861995199995 → 18.552539263675204%; CoQA EM 2.1%, F1 3.1%; COLLIE 2,080/2,080. No prior aggregate score group regressed. The distinct-answer candidate and source-question routing candidate did not improve the measured scores; the localized keyword candidate regressed and was not adopted. Decision core, official checkers and frozen implementations unchanged. CoQA and Multi-IF targets remain substantially unmet; BETA_COMPLETE=false. [Aggregate evidence](evidence/oracle-observation-20261224-localized-comma-control/aggregate.json).


## Follow-up — multilingual clause boundaries (2026-12-24 JST)

Implementation: [`43e3835`](https://github.com/gatchimuchio/MINIDORA-BETA/commit/43e383514a20778e4e00c23e9b568fb7635b57f4). Retained content clauses preserve orthographic word boundaries in spaced scripts independently of reply language and Japanese canonical meaning coordinates. Native 2,126 dialogue turns; [Linux/Windows/sanitizer](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51470103884), [actual WebRun](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51470103882), and [fixed official oracles](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51470111953) all passed. Multi-IF pooled average 18.552539263675204 → 18.564353073861977%; CoQA EM 2.1%, F1 3.1%; COLLIE 2,080/2,080. No prior aggregate score group regressed. The auxiliary-subject extraction candidate with an individual CoQA F1 decrease was not adopted. Decision core, official checkers and frozen implementations unchanged. CoQA and Multi-IF targets remain substantially unmet; BETA_COMPLETE=false. [Aggregate evidence](evidence/oracle-observation-20261224-multilingual-clause-boundaries/aggregate.json).


## Follow-up — temporal reading scope (2026-12-24 JST)

Implementation: [`748ee40`](https://github.com/gatchimuchio/MINIDORA-BETA/commit/748ee40353c8a444a1fb16816f039deab501fa64). Equivalent fronted temporal interrogatives normalize to shared question roles; explicit question heads and standalone WH fragments retain source-reading scope. Independent coordinated asserted matrices remain distinct even without a comma. Native 2,132 dialogue turns; [Linux/Windows/sanitizer](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51473132546), [actual WebRun](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51473132552), and [fixed official oracles](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51473140608) all passed. CoQA official EM 2.1%, F1 3.1% (unrounded EM 2.1107353125391457 → 2.12326193160466%; F1 3.1306291817911247 → 3.143155800856639%); one individual turn improved and none regressed. Multi-IF 18.564353073861977% unchanged; COLLIE 2,080/2,080. No aggregate score group regressed. Decision core, official checkers and frozen implementations unchanged. CoQA and Multi-IF targets remain substantially unmet; BETA_COMPLETE=false. [Aggregate evidence](evidence/oracle-observation-20261224-temporal-reading-scope/aggregate.json).


## Follow-up — multilingual layout coordination (2026-12-24 JST)

Implementation: [`8e19293`](https://github.com/gatchimuchio/MINIDORA-BETA/commit/8e19293c56b4ab2ee63eb13751343c63b9f0ad8f). Complete localized output controls bind paragraph count, emphasis cardinality, paragraph-initial literal and divider predicates; conjunctions retain separate output conditions. Original literal capitalization and source ownership are preserved. Native 2,133 dialogue turns; [Linux/Windows/sanitizer](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51474526994), [actual WebRun](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51474526982), and [fixed official oracles](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51474540368) all passed. Multi-IF pooled average 18.564353073861977 → 18.591698995715408%; CoQA EM 2.1%, F1 3.1% (identical individual predictions); COLLIE 2,080/2,080. No aggregate score group regressed. A separate localized lexical grammar candidate regressed and was not adopted. Decision core, official checkers and frozen implementations unchanged. CoQA and Multi-IF targets remain substantially unmet; BETA_COMPLETE=false. [Aggregate evidence](evidence/oracle-observation-20261224-multilingual-layout-coordination/aggregate.json).

## Follow-up — abbreviation context binding (2026-12-24 JST)

Implementation: [`23cdf14`](https://github.com/gatchimuchio/MINIDORA-BETA/commit/23cdf14b039317cd7d1a428dfca1942b7f8a145a). Independent reanalysis of abbreviations and initials preserves the original reading path and maps the recovered evidence to the original source. Answer adoption is independent from adoption of a canonical participant/event binding: an alternative parse without a canonical binding does not silently replace the retained reference coordinates. The next complete question is verified from the source. Native 2,144 dialogue turns; [Linux/Windows/sanitizer](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51479524306), [actual WebRun](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51479535449), and [fixed official oracles](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51479531164) all passed. A separate same-commit Windows live retrieval attempt failed because its required source was unavailable; the complete independent WebRun run passed without code or test changes. CoQA official EM 2.1%, F1 3.2% (unrounded EM 2.12326193160466 → 2.1483151697356884%; F1 3.143155800856639 → 3.16940205032724%); three individual turns improved and none regressed. Multi-IF 18.591698995715408% unchanged; COLLIE 2,080/2,080. No aggregate score group regressed. Direct source-boundary changes and the initial alternate-parse candidate were not adopted because they reduced prior scores. Decision core, official checkers and frozen implementations unchanged. CoQA and Multi-IF targets remain substantially unmet; BETA_COMPLETE=false. [Aggregate evidence](evidence/oracle-observation-20261224-abbreviation-context-binding/aggregate.json).


## Follow-up — observation closure and multilingual continuation (2026-12-24 JST)

Implementation: [`1f67ebd`](https://github.com/gatchimuchio/MINIDORA-BETA/commit/1f67ebd80274c4f1a57fc5e523895e870f327539). Observation of a semantic path alone does not suppress independently verified source relations: evidence, contradiction or a real scope/identity block must be present. Independent attributed quotations are separated from asserted world facts; localized explicit same-format/requirements wrappers bind to the same accepted-answer contract. Native 2,152 dialogue turns; [Linux/Windows/sanitizer](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51482267908), [actual WebRun](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51482268032), and [fixed official oracles](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51482294477) all passed. CoQA official EM 2.2%, F1 3.2% (unrounded EM 2.1483151697356884 → 2.1608417888012026%; F1 3.16940205032724 → 3.181928669392754%); one individual turn improved and none regressed. Multi-IF 18.591698995715408% unchanged; COLLIE 2,080/2,080. All 23,510 ordinary API turns returned and no aggregate score group regressed. The isolated attribution and continuation changes did not independently increase scores. Aggregate-only Multi-IF diagnostic exposes particularly low strict completion of suffix, quotation, paragraph and bullet predicates. Decision core, official checkers and frozen implementations unchanged. CoQA and Multi-IF targets remain substantially unmet; BETA_COMPLETE=false. [Aggregate evidence](evidence/oracle-observation-20261224-observation-closure-continuation/aggregate.json).


## Follow-up — grounded quantity composition and enumeration (2026-12-24 JST)

Implementation [`811a57c`](https://github.com/gatchimuchio/MINIDORA-BETA/commit/811a57c7cc45aba36c404d7e8b02fdb0843592f3) adds an ordinary-reading quantity provider for explicit comparisons, totals, differences and individual enumerations. It composes existing evidence-backed quantities and delegates adoption to the unchanged HDS boundary. This implements shared reading and discrete reasoning requirements applicable to CoQA and DROP; DROP itself was not evaluated.

Fixed official scoring on 23,510 inputs: CoQA 7,983 turns EM **2.1608%**, F1 **3.1819%** (official rounded 2.2%, 3.2%); Multi-IF 13,447 turns pooled **18.5917%**; COLLIE **100%** (2,080/2,080). All answer texts and score groups are unchanged from the previous verified implementation; no benchmark improvement is claimed. Native E2E: 2,167 dialogue turns passed locally. [Aggregate and execution evidence](evidence/oracle-observation-20261224-quantity-composition/aggregate.json). The native/WebRun CI links identify the candidate runs; their conclusions are recorded separately in the README.


## Follow-up — status presentation and localized contract integration (2026-12-24 JST)

Implementation [24ddf48](https://github.com/gatchimuchio/MINIDORA-BETA/commit/24ddf487db0f9ce7b310014875719b5a571eff17) integrates the quantity module with explicit unresolved-status presentation ownership, localized compositional count grammar, and source-grounded age-at-event and naming/reference providers. The English continuation grammar is retained unchanged because expanding it in this candidate caused a closure regression. The HDS decision core, official checkers and frozen implementations remain unchanged.

Native 2,183 dialogue turns passed locally; [Linux/Windows/sanitizer](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51486625220), [actual WebRun](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51486625106), and [fixed official oracles](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51486661170) all passed. CoQA EM 2.2%, F1 3.2% (unrounded 2.1608417888012026%, 3.181928669392754%; identical predictions); Multi-IF pooled 18.591698995715408% → **20.763621673410043%**; COLLIE **100%** (2,080/2,080). The Multi-IF improvement is output-control compliance, not improved semantic closure (1,089 unchanged). The new reading providers pass independent synthetic capability tests but do not raise CoQA. All 23,510 turns returned and no aggregate score group declined. CoQA and Multi-IF targets remain substantially unmet; BETA_COMPLETE=false. [Aggregate evidence](evidence/oracle-observation-20261224-status-and-localized-contract-integration/aggregate.json).


## Follow-up — reversible typography, factive clauses and status composition (2026-12-24 JST)

Implementation [0c46bf8](https://github.com/gatchimuchio/MINIDORA-BETA/commit/0c46bf8b32c8e9ca50c49696ce468941bf165572) adds reversible typography projection, independent finite factive-clause extraction with preserved original evidence, and status paraphrase selection that never discards an already satisfied output predicate. These providers are verified on independent native capability tests. The HDS decision core, official checkers and frozen implementations remain unchanged.

Native 2,192 dialogue turns passed locally; [Linux/Windows/sanitizer](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51489463150), [actual WebRun](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51489463120), and [fixed official oracles](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51489518850) all passed. CoQA EM 2.2%, F1 3.2% (unrounded 2.1608417888012026%, 3.181928669392754%; identical predictions); Multi-IF pooled **20.763621673410043%**; COLLIE **100%** (2,080/2,080). All 23,510 turns returned, and all aggregate score groups are unchanged. No benchmark gain is claimed. CoQA and Multi-IF targets remain substantially unmet; BETA_COMPLETE=false. A localized lexical-predicate candidate regressed Multi-IF and was excluded. A separate pre-existing misclassification of an embedded belief as an asserted fact was exposed; two broad scope-correction candidates passed native tests but decreased CoQA and were not adopted. A role-preserving correction remains open. [Aggregate evidence](evidence/oracle-observation-20261224-factive-status-typography/aggregate.json).


## Follow-up — source-grounded scalar polar comparison (2026-12-24 JST)

Implementation [1d10a04](https://github.com/gatchimuchio/MINIDORA-BETA/commit/1d10a041cecee94748e05ec8430f9010ad004206) adds source-grounded scalar polar comparison with exact units, bounded numeric precision, independent ambiguity rejection, and lexical verb entailment for role alignment. The HDS decision core, official checkers and frozen implementations remain unchanged.

Native 2,199 dialogue turns passed locally; [Linux/Windows/sanitizer](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51490815891), [actual WebRun](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51490815947), and [fixed official oracles](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51490841227) all passed. CoQA EM 2.2%, F1 3.2% (unrounded 2.1608417888012026% → 2.173368407866717%, 3.181928669392754% → 3.1944552884582684%; one improved turn, zero regressed); Multi-IF pooled **20.763621673410043%**; COLLIE **100%** (2,080/2,080). All 23,510 turns returned. No aggregate score group declined. CoQA and Multi-IF targets remain substantially unmet; BETA_COMPLETE=false. [Aggregate evidence](evidence/oracle-observation-20261224-scalar-polar/aggregate.json).


## Follow-up — temporal roles, discourse chains and multilingual output controls (2026-12-24 JST)

Implementation [a48c88f](https://github.com/gatchimuchio/MINIDORA-BETA/commit/a48c88fd46783726cc5578fa2c8d15dbbedb82c5) adds explicit temporal event-role projection, count-question ellipsis, source-local nominal and pronominal chains including nonhuman/plural subjects and negation, and multilingual literal placement, numbered sections, title wrappers, layout illustrations and verbatim request reproduction. The HDS decision core, official checkers and frozen implementations remain unchanged.

Native 2,218 dialogue turns passed locally; [Linux/Windows/sanitizer](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51495625890), [actual WebRun](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51495625846), and [fixed official oracles](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51495635944) all passed. CoQA EM 2.2%, F1 3.2% (unrounded 2.173368407866717%, 3.1944552884582684%; identical predictions); Multi-IF pooled **20.763621673410043% → 21.061849974060003%**; COLLIE **100%** (2,080/2,080). All 23,510 turns returned. No aggregate score group declined. CoQA and Multi-IF targets remain substantially unmet; BETA_COMPLETE=false. [Aggregate evidence](evidence/oracle-observation-20261224-multilingual-format/aggregate.json).


## Follow-up — causal, manner, feeling and ownership relations (2026-12-24 JST)

Implementation [00b00a6](https://github.com/gatchimuchio/MINIDORA-BETA/commit/00b00a6fddbfcf86f8a9f0eef0719f03730f762c) adds source-grounded causal pronoun projection, manner adverbs, feeling states, ownership and empty/nonempty container relations. The HDS decision core, official checkers and frozen implementations remain unchanged.

Native 2,230 dialogue turns passed locally; [Linux/Windows/sanitizer](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51496431340), [actual WebRun](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51496431313), and [fixed official oracles](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51496442189) all passed. CoQA EM 2.2%, F1 3.2% (unrounded 2.173368407866717% → 2.185895026932231%, 3.1944552884582684% → 3.206981907523783%; one improved turn, zero regressed); Multi-IF pooled **21.061849974060003%**; COLLIE **100%** (2,080/2,080). All 23,510 turns returned. No aggregate score group declined. CoQA and Multi-IF targets remain substantially unmet; BETA_COMPLETE=false. [Aggregate evidence](evidence/oracle-observation-20261224-causal-state-ownership/aggregate.json).


## Follow-up — shared subjects, transfer frames and localized artifact cardinality (2026-12-24 JST)

Implementation [5406c72](https://github.com/gatchimuchio/MINIDORA-BETA/commit/5406c72a4ea363bd0db58302d7ddc4b82ddde692) compiles asserted shared-subject and appositive clauses, recipient-passive and active transfer frames, nominalized duration relations, and localized document cardinality and coordinated response controls. C177 was excluded after a Multi-IF regression. The HDS decision core, official checkers and frozen implementations remain unchanged.

Native 2,241 dialogue turns passed locally; [Linux/Windows/sanitizer](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51498629830), [actual WebRun](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51498629944), and [fixed official oracles](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51498637470) all passed. CoQA EM 2.2%, F1 3.2% (unrounded 2.185895026932231%, 3.206981907523783%; identical predictions); Multi-IF pooled **21.061849974060003% → 21.249076714553798%**; COLLIE **100%** (2,080/2,080). All 23,510 turns returned. No aggregate score group declined. CoQA and Multi-IF targets remain substantially unmet; BETA_COMPLETE=false. [Aggregate evidence](evidence/oracle-observation-20261224-transfer-localized-artifact/aggregate.json).


## Follow-up — semantic grammar composition and response boundary preservation (2026-12-24 JST)

Implementation [f042a76](https://github.com/gatchimuchio/MINIDORA-BETA/commit/f042a76d22dae3177afd7074dc31a52f6e69ed58) composes supplementary source-local quotation attribution, adverb and adjunct grammar, contractions, list arguments, completion events, adopted-object reference, subject-controlled temporal matrices, finite-boundary recovery, semantic and auxiliary roles with supplementary graphs, and explicit output assurance and paired ending controls. Markdown illustration bodies are separated from requested content; independently stated terminal boundary operators preserve literal punctuation. Supplemental frames are never transplanted as canonical cursor indices. The HDS decision core, official checkers and frozen implementations remain unchanged.

Native 2,258 dialogue turns and independent grammar assertions passed locally; [Linux/Windows/sanitizer](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51504673822), [actual WebRun](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51504673854), and [fixed official oracles](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51504718759) passed. CoQA official EM 2.2%, F1 3.2% (unrounded EM 2.185895026932231%, F1 **3.2153329869007923%**, previously 3.206981907523783%; 3 changed predictions, 1 improved and 0 regressed). Multi-IF pooled **21.266047276713447%**, previously 21.249076714553798%; all language/turn aggregate groups nondecreasing. COLLIE **100%** (2,080/2,080). All 23,510 turns returned. CoQA and Multi-IF targets remain substantially unmet; BETA_COMPLETE=false. [Aggregate evidence](evidence/oracle-observation-20261224-paired-boundary/aggregate.json).


## Follow-up — multilingual compositional title controls (2026-12-24 JST)

Implementation [c0b69d6](https://github.com/gatchimuchio/MINIDORA-BETA/commit/c0b69d6cd440a721787295f028eda73bf1b0d3d0) composes multilingual title and heading controls through independently recognized response ownership, operation, requested role, delimiter, and explicitly introduced illustration. The source text and requested title format remain distinct; the HDS decision core, official checkers, and frozen implementations remain unchanged.

Native 2,258 dialogue turns and independent grammar assertions passed locally; [Linux/Windows/sanitizer](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51506135440), [actual WebRun](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51506135436), and [fixed official oracles](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51506189055) passed. CoQA official EM 2.2%, F1 3.2% (unrounded EM 2.185895026932231%, F1 **3.2153329869007923%**, unchanged predictions on 7,983 turns). Multi-IF pooled **21.317441519187376%**, previously 21.266047276713447%; all language/turn aggregate groups nondecreasing. COLLIE **100%** (2,080/2,080). All 23,510 turns returned. CoQA and Multi-IF targets remain substantially unmet; BETA_COMPLETE=false. [Aggregate evidence](evidence/oracle-observation-20261224-flex-title/aggregate.json).


## Follow-up — auxiliary role and copular gap composition (2026-12-24 JST)

Implementation [8c3f83f](https://github.com/gatchimuchio/MINIDORA-BETA/commit/8c3f83ff6e1c788bac3b18aca89f8365c8497c91) extends source-grounded auxiliary inversion and copular subject-gap questions by composing exact tense, aspect, voice, identity, and explicit source participant/operand roles. The HDS decision core, independent official checkers, and frozen implementations remain unchanged.

Native [Linux/Windows/sanitizer](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51507322013), [actual WebRun](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51507322093), and [fixed official oracles](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51507369297) passed. CoQA official EM 2.2%, F1 3.2% (mid-high school domain F1 2.8% → 2.9%; internal closure 432 → 434). The [exact remote C202 comparison](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51509703402) confirmed unrounded EM 2.1984216459977453%, F1 3.237933095464824%, three improved predictions and zero regressed against C197. Multi-IF pooled **21.317441519187376%** unchanged; all language/turn and instruction-ID aggregate groups unchanged. COLLIE **100%** (2,080/2,080). All 23,510 turns returned. CoQA and Multi-IF targets remain substantially unmet; BETA_COMPLETE=false. [Aggregate evidence](evidence/oracle-observation-20261224-auxiliary-gap/aggregate.json).

## C208 — grounded disjunctive question inference (2026-12-24 JST)

Implementation [96156c3](https://github.com/gatchimuchio/MINIDORA-BETA/commit/96156c3b2c72fd126ccc3bc9d53d37f721f09990) adds source-grounded disjunctive questions by binding explicit alternatives to one shared subject, predicate, tense and semantic role. It does not infer a missing alternative from the absence of evidence. The HDS decision core, independent official checkers, and frozen implementations remain unchanged.

- Native [Linux/Windows/sanitizer](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51510006525), [actual WebRun](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51510006537), and [fixed official oracles](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51510063311) passed.
- [Download native Windows portable build](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51510006537/artifacts/17737756767) (GitHub sign-in may be required).
- [Aggregate evidence](evidence/oracle-observation-20261224-disjunctive-role/aggregate.json): CoQA official EM 2.2%, F1 3.3%; [exact comparison](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51511021470) EM 2.1984216459977453% → 2.2109482650632595%, F1 3.237933095464824% → 3.250459714530338%, one improved prediction, zero regressed across 7,983 turns. Multi-IF pooled **21.317441519187376%** unchanged, including every aggregate language/turn and instruction-ID group. COLLIE **100%** (2,080/2,080). All 23,510 turns returned. CoQA and Multi-IF targets remain substantially unmet; BETA_COMPLETE=false.

## C213 — quantity, identity, attribute and causal meaning (2026-12-24 JST)

Implementation [9f28e65](https://github.com/gatchimuchio/MINIDORA-BETA/commit/9f28e65bd89a06884f4500a4075e9c6cdeceaae2) extends quantified subject gaps, source-described identification, scalar color/shape attributes, nominal modifiers, and inversion over explicit causal relations. Existing contextual handling is preserved when multiple causes share a predicate. HDS decision core, official checkers and frozen implementations are unchanged.

- Native [Linux/Windows/sanitizer](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51512386387) and [actual WebRun](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51512386382) passed; [fixed official oracle](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51511910522) measured the identical C211 runtime (C213 only corrects the new test expectations to preserve original number spelling).
- [Download native Windows portable build](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51512386382/artifacts/17738641160) (GitHub sign-in may be required).
- [Aggregate evidence](evidence/oracle-observation-20261224-attribute-cause/aggregate.json): CoQA official EM 2.2%, F1 3.3%; [exact C213 comparison](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51512866995) EM 2.2109482650632595% unchanged, F1 3.250459714530338% → 3.2540387485490565%, one improved and zero regressed across 7,983 turns. Multi-IF pooled **21.317441519187376%** unchanged, including every aggregate language/turn and instruction-ID group. COLLIE **100%** (2,080/2,080). All 23,510 turns returned. CoQA and Multi-IF targets remain substantially unmet; BETA_COMPLETE=false.

## C218 — relative roles, scalar properties and spatial relations (2026-12-24 JST)

Implementation [86be203](https://github.com/gatchimuchio/MINIDORA-BETA/commit/86be2036d7e341ddee4e9c04f8926135fceb723a) extends relative-clause attachment to place, destination, origin and instrument roles; exact scalar attributes preserve the measured dimension and unit; spatial answers retain stated relations such as “near” rather than returning only a landmark. The HDS decision core, official checkers and frozen implementations are unchanged.

- Native [Linux/Windows/sanitizer](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51514931478) and [actual WebRun](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51514931444) passed; [fixed official oracle](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51515188045) measured this exact product revision.
- [Download native Windows portable build](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51514931444/artifacts/17739650746) (GitHub sign-in may be required).
- [Aggregate evidence](evidence/oracle-observation-20261224-relative-scalar-spatial/aggregate.json): CoQA official EM 2.2%, F1 3.3%; [exact C218 comparison](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51516588406) EM 2.2109482650632595% → 2.2234748841287737%, F1 3.2540387485490565% → 3.2665653676145707%, one improved and zero regressed across 7,983 turns. Multi-IF pooled **21.317441519187376%** unchanged across every aggregate language/turn and instruction-ID group. COLLIE **100%** (2,080/2,080). All 23,510 turns returned. CoQA and Multi-IF targets remain substantially unmet; BETA_COMPLETE=false.


## C225 — scalar comparisons and grounded role continuity (2026-12-24 JST)

Implementation [4e0b2fc](https://github.com/gatchimuchio/MINIDORA-BETA/commit/4e0b2fcf4d9a80d967c81c0d3c5a82ae2a117ed5) extends explicit same-dimension scalar comparisons and source-grounded proposition binding for role-only conversational continuations, preserving terminal source delimiters. The HDS decision core, official checkers and frozen implementations are unchanged.

- Native [Linux/Windows/sanitizer](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51518139910) and [actual WebRun](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51518139904) passed; [fixed official oracle](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51518509977) measured this exact product revision.
- [Download native Windows portable build](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51518139904/artifacts/17740223750) (GitHub sign-in may be required).
- [Aggregate evidence](evidence/oracle-observation-20261224-comparison-role-continuity/aggregate.json): CoQA official EM 2.2%, F1 3.3%; [exact C225 comparison](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51519491051) EM 2.2234748841287737% → 2.236001503194288%, F1 3.2665653676145707% → 3.279091986680085%, one improved and zero regressed across 7,983 turns. Multi-IF pooled **21.317441519187376%** unchanged across every aggregate language/turn and instruction-ID group. COLLIE **100%** (2,080/2,080). All 23,510 turns returned. CoQA and Multi-IF targets remain substantially unmet; BETA_COMPLETE=false.


## Follow-up — modular retrieval, context and reasoning (2026-12-25 JST)

Implementation [72562ab](https://github.com/gatchimuchio/MINIDORA-BETA/commit/72562ab3f39708b1e2d66ccb5a4bd3c149c4506f) was measured through the unchanged ordinary public chat API, fixed datasets and original official scoring. The [native CI](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51713087180), [live WebRun](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51713087185) and [exact official comparison](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51713087239) passed. All 23,510 inputs returned; no API rejection, transport error or WebRun call in the oracle. CoQA 7,983 turns: EM 2.236001503194288% → 3.604534636101716%; F1 3.279091986680085% → 5.257360127575057%. 338 changed predictions, 196 improved and 4 decreased; all four decreased cases were previously unresolved, and zero previous resolved answer texts changed. Every populated source-domain aggregate improved. Multi-IF pooled 21.317441519187376%; COLLIE 2,080/2,080, unchanged. [Aggregate record](evidence/oracle-observation-20261225-modular-reading/aggregate.json). The scope of the new capabilities is restricted to supported source evidence; the result does not establish unrestricted reading comprehension.


## Follow-up — document overview, temporal semantics and quotation (2026-12-26 JST)

Implementation [9895447](https://github.com/gatchimuchio/MINIDORA-BETA/commit/989544765975266ac3b49ca85246db3d69a438b6) adds four independent grounded reading providers and extends reconciliation without modifying the decision core or the official checkers. Native [CI](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51862612696), [actual WebRun](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51862612699) and [exact official comparison](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51862612730) passed; all 23,510 inputs returned with no API rejection, transport error or WebRun call in the oracle. The Windows live WebRun provider returned HTTP 403 on the first attempt, and the individually retried job passed. Native 2,279 existing dialogue turns and 82 new independent checks passed. CoQA 7,983 turns: EM 3.604534636101716% → 3.804960541149944%; F1 5.2573601275750566% → 5.503191298575339%. 41 changed predictions, 24 improved, one decreased among previously unresolved turns, zero previously resolved answer texts changed. Each of the five populated source domains improved both rounded metrics. Multi-IF pooled 21.317441519187376% and all aggregate/instruction-ID groups unchanged; COLLIE 2,080/2,080 unchanged. [Aggregate record](evidence/oracle-observation-20261226-reading-expansion/aggregate.json). Unrestricted reading comprehension is not established; construction remains active.


## Follow-up — spatial relations and source identity (2026-12-26 JST)

Implementation [6984be0](https://github.com/gatchimuchio/MINIDORA-BETA/commit/6984be068a9fd5aa10fb154902a2de4f0182c6d1) expands source identity, location/containment/direction, explicit alias and strict sense-based proposition proof, and numeric equality. The exact source revision passed [native CI](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51863745550), [live WebRun](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51863745488), and [fixed official oracles](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51863745507). 2,279 existing dialogue turns and 190 cumulative independent module checks passed locally. CoQA EM 3.804960541149944% → 3.8550670174120008%; F1 5.503191298575339% → 5.553297774837396%; eight changed predictions, four improved, zero decreased, zero previously resolved changes. Multi-IF 21.317441519187376% and COLLIE 2,080/2,080 unchanged across aggregate groups. All 23,510 turns returned. [Aggregate evidence](evidence/oracle-observation-20261226-relational-reading/aggregate.json). The small increase does not establish broad comprehension; modular expansion continues. The main tree integrates these verified source blobs with the previously published documentation.


## Follow-up — broad meaning extraction, propositions and discourse (2026-12-26 JST)

Implementation [8701039](https://github.com/gatchimuchio/MINIDORA-BETA/commit/8701039a4a8f57f74deac59bceee67ef31dc035d) adds seven cooperating, C17-only grounded reading modules (3,195 source lines): broad extraction, semantic proposition and polarity verification, discourse reconstruction, query projection, explicit causal/purpose/method extraction, source-clause projection, and evidence coordination. They run after established answer routes and retain the existing HDS decision core, frozen implementations, datasets and official scorers. New eligibility follows independent source evidence rather than replacing a hard conflict or treating an incomplete prior answer as a fact. Existing native tests and 250 new independent/integration checks passed locally.

The exact revision passed [Linux/Windows/sanitizer CI](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51866613801), [live WebRun](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51866613827) and [fixed official oracles](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51866613783). CoQA 7,983 turns: EM **3.8550670174120008% → 6.567080045095828%**, F1 **5.553297774837396% → 9.178486390124432%**; 653 changed predictions, 360 improved, two decreased among previously unresolved turns, zero previously resolved answer changes, and internal closure **825 → 1,478**. All five populated source domains improved both rounded metrics. Multi-IF pooled **21.317441519187376%** and all aggregate groups unchanged. COLLIE **100%** (2,080/2,080), all groups unchanged. All 23,510 turns returned without transport errors or rejection. [Aggregate evidence](evidence/oracle-observation-20261226-wide-reading/aggregate.json). The two diagnostic score decreases are retained in the record: they are not hidden or treated as established-answer changes. BETA_COMPLETE=false; further capability development continues.


## Follow-up — temporal chains, alternatives and condition composition (2026-12-26 JST)

Implementation [a60d360](https://github.com/gatchimuchio/MINIDORA-BETA/commit/a60d3603534b747594917182504a8c2b04440415) adds three independent grounded providers (1,017 C17 source lines) for event-chain and explicit sequence/transitive inference; independent alternative/comparative propositions; and multi-condition intersection, shared attributes and differences with combined original evidence. Their independent fixtures passed 20, 28 and 27 checks, respectively. Existing HDS decision core, frozen implementations and official checkers remain unchanged.

The exact revision passed [native CI](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51867332689), [live WebRun](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51867332771), and [fixed official oracles](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51867332696). CoQA EM **6.567080045095828%**, F1 **9.178486390124432%**, identical across all 7,983 predictions to 8701039; no changed, improved, or regressed turns, no existing resolved changes. Internal closure remains 1,478. Multi-IF pooled **21.317441519187376%** and all aggregate groups unchanged, COLLIE **100%** (2,080/2,080), all groups unchanged, and all 23,510 turns returned. [Aggregate evidence](evidence/oracle-observation-20261226-chain-reading/aggregate.json). The independently verified new operations did not raise CoQA on this fixed observation, so further development targets remaining gaps rather than claiming score improvement. BETA_COMPLETE=false.


## Follow-up — source reference alignment, entailment and nominal relations (2026-12-26 JST)

Implementation [30cd51d](https://github.com/gatchimuchio/MINIDORA-BETA/commit/30cd51d12cac551ebeed3ba79c56b8f03f1fc0ce) expands source-grounded participant alignment, semantic proposition inference, nominal relation extraction, and registry-based modular dispatch. All existing decision-core and official scorer files are unchanged. Native [CI](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51868286795), [actual WebRun](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51868286759), and [fixed official oracles](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51868286859) passed. CoQA EM **6.5921332832268575%**, F1 **9.214945444562481%** from 6.567080045095828% and 9.178486390124432%; 8 changed predictions, 3 improved, 0 regressed, 1 previously resolved answer text changed without official score decrease. Internal closure 1,478 → 1,485. Multi-IF 21.317441519187376% and COLLIE 100% (2,080/2,080) unchanged across aggregate groups. All 23,510 turns returned. [Aggregate evidence](evidence/oracle-observation-20261226-reference-entailment/aggregate.json). BETA_COMPLETE=false; further development continues.


## Measured development candidate — broad semantic expansion (2026-12-26 JST)

[ec76d4b](https://github.com/gatchimuchio/MINIDORA-BETA/commit/ec76d4bcc5088771cc65d3274ae3860795fa9979) adds six independent semantic modules (1,674 source lines) for clause-wide retrieval, proposition and verb frames, discourse reformulation, reported content, and request-form projection. Existing 2,279 E2E turns and 192 new independent and public-entry fixtures passed. [Native CI](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51871149361), [live WebRun](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51871149386), and [official oracle](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51871149362) passed. [Aggregate evidence](evidence/oracle-observation-20261226-broad-semantic/aggregate.json): CoQA EM **6.9617%**, F1 **9.7774%**, internal closure **1,640/7,983**, up from 6.5921%, 9.2149%, 1,485 respectively. All five populated domains improved; 71 turns improved, 22 decreased, and 16 previously resolved answer texts changed. The aggregate does not distinguish whether those 22 decreases include a previously resolved answer. The implementation is therefore retained as a development candidate while preservation is verified; it is not advertised as the current main build. Multi-IF **21.3174%** and COLLIE **100%** unchanged, all 23,510 inputs returned.


## Follow-up — typed composition, role coverage and pair references (2026-12-29 JST)

The new construction adds independently authored source-scope, semantic role, calculation, reference and public-entry checks rather than benchmark-specific answers. The original benchmark inputs, driver and scorer remain unchanged. [Local native construction evidence](evidence/cbeta-growth-20261229/local.json). The push of source changes activates the existing independent fixed-oracle workflow; no new CoQA, Multi-IF or COLLIE measurement is asserted before it completes. Development remains active without waiting for official measurement; BETA_COMPLETE=false.


### Source-role expansion — 2026-12-29 17:27 JST

Previous candidate `24eed7591a829e5285933b11dbf83a6a08947ce0` was fast-forwarded to main after [native CI](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/52473050725) (Linux 425/425 independent valency cases, 43/43 ordinary entry, 2279 dialogue turns; Windows 161/161; sanitizer job successful) and [live WebRun](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/52473050713) succeeded. New main fixed-oracle observation [52481904225](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/52481904225) is pending. The completed prior oracle [52472718977](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/52472718977) measured `a9a369e`: CoQA EM 7.121382938744833%, F1 10.045822372036904%, 104 improved and 23 decreased turns relative to `30cd51d`, including 11 previously resolved score decreases and 14 lost resolved statuses; Multi-IF overall 21.317441519187376%. These are not results of the newly promoted revision. Do not equate CI success with no benchmark regression.

This new candidate expands five already registered source-role providers (attachment, evaluation, institution, compliance, journey) with 33 lexical frames / 66 tense-specific definitions and 92 independently specified cases, including ordinary entry, polarity, uncertainty, conflict and non-entailment. The existing decision authority, frozen versions, benchmark data and scorers remain untouched. Native and live CI of this candidate are pending; direct local checkout is unavailable due to DNS. BETA_COMPLETE=false.


### Source-role expansion — 2026-12-29 18:26 JST

Previous candidate `a9e75764920a19a6fbe9a39376301fcd0db368bb` was fast-forwarded to main after [native CI](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/52482366374) (Linux valency 517/517 including ordinary entry 51/51; all three jobs successful) and [live WebRun](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/52482366317) succeeded. The completed fixed-oracle run [52481904225](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/52481904225) belongs to `24eed75`: CoQA EM 7.121382938744833%, F1 10.045822372036904%, 104 improved and 23 decreased relative to `30cd51d`, 11 previously resolved score decreases and 14 lost resolved statuses; Multi-IF overall 21.317441519187376%. These regressions remain open; no new score is claimed for `a9e7576` or the new candidate.

Extend five registered source-role providers with 30 lexical frames / 60 tense-specific definitions and 95 authored fixture cases (explicit source and recipient roles, origin/destination, negation, modality, contradiction and ordinary entry). The fixtures use independently specified invented participants and expected spans, with tense and question variants constructed from those scenarios. The existing decision authority, frozen versions, evaluation inputs and scorers are unchanged. Local Git checkout failed DNS; the verification branch activates existing native and live workflows. New CI results are pending. BETA_COMPLETE=false.


### Source-role expansion and negative surface parity — 2026-12-29 JST

Base `9092b97d693abae3caf6e42890a400c418fd159e` was promoted by a non-forced fast-forward after [native Linux/Windows/sanitizer CI](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/52491549344) and [live WebRun](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/52491549320) succeeded. Linux recorded 612/612 valency cases, including 61/61 ordinary entry, and 2,279 dialogue turns. The [completed fixed-oracle observation](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/52491109408) measures the preceding main `a9e7576`: CoQA EM 7.121382938744833%, F1 10.045822372036904%, Multi-IF pooled mean 21.317441519187376%, COLLIE 2080/2080; 23 CoQA score decreases relative to the historical reference remain open. It is not a measurement of this candidate.

This candidate expands five registered source-role providers by 22 lexical frames (44 tense-specific definitions) and extends six shared negative-grammar definitions to cover role order and passive voice already represented by the positive grammar. It adds 105 independently authored scenario-based fixtures, including 10 ordinary-entry fixtures. The runtime decision core, frozen implementations, benchmark data and scorers are unchanged. The local runner cannot resolve github.com; native and live CI for the candidate are pending. No new measured scores or passing tests are claimed. BETA_COMPLETE=false.


### Source-role build repair and relation variants — 2026-12-29 JST

The current main remains `9092b97d693abae3caf6e42890a400c418fd159e`. Its [completed fixed-oracle run](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/52500565992) recorded CoQA EM 7.121382938744833%, F1 10.045822372036904%, Multi-IF overall 21.317441519187376%, COLLIE 2080/2080. CoQA 23 decreased scores relative to the fixed historical reference remain open. The preceding candidate `ef4d0ce` failed Linux, Windows and sanitizer builds ([native CI](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/52500977226)); four HVI declarations had seven instead of eight arguments, omitting the destination interrogative. The live workflow also failed. This candidate restores the distinct origin/destination arguments without deleting the original 105 fixtures, adds eight source-role frames (16 tense-specific rules) across attachment and evaluation, and adds 36 independently authored cases including four ordinary-entry cases. All 229 HV3/HVI invocations across the three touched providers were checked for argument count, not runtime behavior. No HDS decision-core, frozen implementation, scorer or dataset changes. Local Git DNS remains unavailable; native and live verification pending. No passing runtime tests or main promotion claimed. BETA_COMPLETE=false.


### Spatial/seasonal ambiguity and relation expansion — 2026-12-29 JST

Main remains `9092b97`. The prior candidate `36324ab` compiled but failed native and live CI ([native run](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/52511186187)): Linux valency 750/753, journey 137/140, ordinary entry 75/75. All three missing journey answers had the physical source noun “spring”. The shared role-type check treated that noun unconditionally as a season. This candidate permits the physical noun only in an explicit two-place fluid-motion frame with no temporal qualifier; the seasonal guard otherwise remains in force. Eight additional lexical frames (16 tense rules) in attachment and evaluation and 41 independently authored fixtures (including four ordinary-entry cases) extend source roles, negation and type controls. Existing failing fixtures are retained. No HDS decision-core, frozen-tree, scorer or dataset changes. Local DNS still prevents checkout; this candidate's build, runtime tests and live verification are pending, not claimed passed. BETA_COMPLETE=false.


### Source-role growth and present-tense route parity — 2026-12-29 JST

The previous candidate `48b6f284b1738146d6a1264df3ee6da4b8e5cf4b` was fast-forwarded to main after [native CI](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/52520589789) (Linux 794/794 valency, 79/79 ordinary entry, 2279/2279 dialogue turns; Windows and sanitizers successful) and [live WebRun](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/52520589769) succeeded. Configured optional endpoint was skipped. The new main's fixed-oracle measurement is [in progress](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/52530217114); the 23 historical CoQA decreases remain open. This candidate expands four existing registered providers with 16 explicit lexical frames (32 tense definitions) and 74 independent fixtures, including eight ordinary-entry cases. Present-tense two-coordinate questions now accept destination-first polar order just as the past-tense constructor does; two fixtures check positive and negative evidence without exchanging origin and destination. No decision core, frozen implementation, evaluation inputs or scorers changed. Local checkout still fails DNS; native/live CI is required for candidate acceptance. No candidate score or passing runtime result is claimed. BETA_COMPLETE=false.


### Role growth and passive-question order — 2026-12-29 JST

The preceding candidate `07b081bb9042e5e5457d1e3c4954d4a5bd19f39f` was fast-forwarded to main after [native CI](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/52530586627) (Linux 868/868 valency fixtures, 87/87 ordinary entry, 2279/2279 dialogue turns; Windows and sanitizer jobs successful) and [live WebRun](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/52530586608) succeeded. The [fixed-oracle run on 48b6f28](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/52530217114) completed: CoQA EM 7.121382938744833%, F1 10.045822372036904%; Multi-IF pooled overall 21.317441519187376%. The 23 historical CoQA decreases remain open. This verification candidate adds 12 lexical frames (24 tense-specific rules) across four registered source-role providers and extends the shared triple-role grammar to recognize agent-first passive polar questions in singular/plural present/past without exchanging agent and patient. It adds 60 independent fixtures including 8 ordinary-entry cases. No decision core, frozen implementation, scorer or dataset changes. Local Git DNS failure was reproduced; candidate native/live verification is pending, no runtime pass or score claimed. BETA_COMPLETE=false.


### Passive coordinate questions and source-role expansion — 2026-12-30 JST

The preceding candidate `801551b8ffb362be361be5ff44ddd901d12ada32` was fast-forwarded to main after [native CI](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/52541420454) (Linux 928/928 valency cases, 95/95 ordinary entry; Windows and sanitizers successful) and [live WebRun](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/52541420369) succeeded; the optional configured endpoint was skipped. The [fixed-oracle run on 07b081b](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/52540984984) measured CoQA EM 7.121382938744833%, F1 10.045822372036904%, Multi-IF overall 21.317441519187376%, and COLLIE 2080/2080. Historical CoQA decreases (23 turns) remain open. This candidate adds eight explicit attachment and evaluation frames (16 tense-specific definitions) and extends the common triple-role question grammar to project the selected relation in passive past/present, singular/plural, with explicit agent in either supported position. It adds 44 independent fixtures, including six ordinary-entry cases. No decision-core, frozen implementation, scorer or dataset changes. Local checkout is blocked by DNS; native and live verification is pending. No candidate runtime pass or score claimed. BETA_COMPLETE=false.


### Institutional scope, motion roles and passive agent projection — 2026-12-30 JST

The preceding candidate `2fe1e18b2249980e3ae5a4dc05804c27c3d6c765` was fast-forwarded to main after [native CI](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/52552575801) (Linux valency 972/972, ordinary entry 101/101; Windows and sanitizers successful) and [live WebRun](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/52552575752) succeeded. The [fixed-oracle run on 801551b](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/52552216632) returned CoQA EM 7.121382938744833%, F1 10.045822372036904%, Multi-IF overall 21.317441519187376%; the 23 historical CoQA decreases remain open. This candidate adds eight lexical frames (16 tense definitions) in compliance and journey providers, and expands passive agent question projection in the shared triple-role grammar. 57 independent fixtures including 20 ordinary-entry cases check source roles, negation, tense and agent identity. No decision-core, frozen-tree, dataset or scorer changes. Native/live candidate verification and benchmark gains are unobserved; local checkout remains unavailable due to DNS. BETA_COMPLETE=false.


### Four-coordinate voice and reusable relation growth — 2026-12-30 JST

The preceding candidate `ac4e70c827bbf8e32738d66c196b4cce2794537f` was fast-forwarded to main after [native CI](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/52563329063) (Linux 1029/1029 valency cases, 121/121 ordinary entry; Windows and sanitizers successful) and [live WebRun](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/52563329167) succeeded. The [fixed-oracle run on 2fe1e18](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/52563071080) measured CoQA EM 7.121382938744833%, F1 10.045822372036904%, Multi-IF overall 21.317441519187376%, COLLIE 2080/2080; 23 historical CoQA decreases remain open. This candidate extends the registered attachment, evaluation and four-coordinate providers by 24 lexical frames (48 tense rules) and expands common four-coordinate grammar for plural passive source, explicit agent projection, negation and polar questions without interchanging origin and destination. 140 independent fixtures (including 32 ordinary-entry cases) are added. Native and live verification is pending; direct local Git access again failed DNS. No decision-core, frozen-tree, dataset or scorer changes; no candidate score or runtime pass is claimed. BETA_COMPLETE=false.


### Material derivation, instrument and discourse roles — 2026-12-30 JST

The preceding candidate `493d88014ec3705aee29dee4170d9cae55d5977c` was fast-forwarded to main after [native CI](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/52574745366) (Linux 1141/1141 independent valency cases, 153/153 ordinary entry; Windows and sanitizers successful) and [live WebRun](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/52574745476) succeeded. [Fixed-oracle observation on ac4e70c](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/52574296220) recorded CoQA EM 7.121382938744833%, F1 10.045822372036904%, Multi-IF overall 21.317441519187376%; 23 historical CoQA decreases remain open. This candidate adds 24 lexical frames (48 tense definitions) for material derivation, instrument and communication-recipient roles, and extends the shared triple-role grammar for passive theme questions with plural agreement. 128 independent fixtures include 28 ordinary-entry cases. Native/live candidate verification and official scores are unobserved; local checkout is blocked by DNS. No decision-core, frozen implementation, benchmark scorer or dataset changes. BETA_COMPLETE=false.


### Evidence provenance and transformation results — 2026-12-30 JST

The preceding candidate `fca7be5dd23cc7a1e830f3e42c714a29bfac4553` was fast-forwarded to main after [native CI](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/52586422654) (Linux 1269/1269 independent valency cases, 181/181 ordinary entry; Windows and sanitizers successful) and [live WebRun](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/52586422665) succeeded. [Fixed-oracle observation on 493d880](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/52586165452) recorded CoQA EM 7.121382938744833%, F1 10.045822372036904%, Multi-IF overall 21.317441519187376%, COLLIE 2080/2080; 23 historical CoQA decreases remain open. This candidate extends two existing registered providers with 24 lexical frames (48 tense-specific rules), separating source-backed provenance from transformation results without treating an attributed inference or prediction as an independently established fact. 192 added fixtures include 24 ordinary-entry cases, active and passive role extraction, fronted prepositions, explicit negation and conflicting evidence. Local checkout is blocked by DNS; native and live candidate verification and official scores are unobserved. No decision-core, frozen implementation, dataset or scorer changes. BETA_COMPLETE=false.


### Exact source contradiction and derivation expansion — 2026-12-30 JST

Candidate `5f875db3eb30d2760b223d4d2a867ea4020aae88` was not promoted: [native verification](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/52596450715) reproduced 24 contradictory-source failures (1437/1461 independent cases, 205/205 ordinary entry; Windows 160/161 executables), and [live WebRun verification](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/52596450684) failed its native regression step. The new knowledge and change frames were registered for projection but omitted from the existing exact-role contradiction and role-correction registries. This follow-up registers both domains in those shared operations, retains all failing cases, adds 12 lexical frames (24 tense rules), 86 independent provider fixtures and 14 ordinary-entry fixtures, including distinct-actor/result controls. The previous main `fca7be5` remains intact. [Fixed-oracle observation](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/52595951370) on that main measured CoQA EM 7.121382938744833%, F1 10.045822372036904%, Multi-IF overall 21.317441519187376%, COLLIE 2080/2080; 23 historical CoQA decreases remain open. Native and live verification of the follow-up is pending. Local Git DNS resolution remains unavailable. No decision-core, frozen source, benchmark dataset or scorer changes. BETA_COMPLETE=false.


### Complete source role spans and new derivation frames — 2026-12-30 JST

The preceding candidate `63c81c4ca26c2aac45d8b8aeb715498e3a1b403d` was not promoted. [Native CI](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/52607109644) reported 1560/1561 independent cases and 218/219 ordinary-entry cases; Linux, Windows and sanitizers failed, and [live WebRun CI](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/52607109647) also failed. The 24 previous contradiction failures are no longer present in the Linux log; one ordinary answer truncates a source-bound result to its first word. The existing exact-role reconciliation now permits a strict literal prefix repair only against a unique source-bound role with an explicit request marker, rejecting another complete participant, contradictory/ambiguous sources, unrelated values and already complete answers. Two registered providers gain 12 lexical frames / 24 tense definitions for derivation and transformation; 84 provider fixtures, 12 ordinary-entry fixtures and 10 independent reconciliation fixtures are added. No previous tests are removed. Main remains `fca7be5dd23cc7a1e830f3e42c714a29bfac4553`; candidate execution and score changes are unobserved. Local Git DNS lookup failed again. No decision-core, frozen implementation, dataset or scorer changes. BETA_COMPLETE=false.


### Source transcription and result composition — 2026-12-30 JST

Candidate `33dedc7c1a61a5182bda573fa2674918df544100` was fast-forwarded to main after [native verification](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/52618222930) (Linux independent valency 1667/1667, ordinary entry 231/231, dialogue 2279/2279; Windows and sanitizers successful) and [live WebRun verification](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/52618223033) succeeded. The remaining source-span regression is no longer present in that suite. The [fixed-oracle measurement of this main](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/52626909948) is in progress. This candidate adds 24 lexical frames (48 tense definitions) in the existing registered knowledge and change providers, covering source quotation, reconstruction, transcription and material or document transformations. There are 168 new independent provider assertions and 24 ordinary-entry fixtures; polarity, role reversal, source provenance and contradictory evidence are tested without modifying existing cases. Local Git DNS resolution failed; candidate runtime verification is pending. No decision-core, frozen implementation, benchmark data or scorer changes. The prior CoQA decreases remain unresolved; no new benchmark score claimed. BETA_COMPLETE=false.


### Source provenance and material phase/result expansion — 2026-12-30 JST

The preceding candidate `d53dd4c693702017ac49a6d363e0e3120c1a4487` was fast-forwarded after [native verification](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/52627237505) (Linux independent valency 1859/1859, ordinary entry 255/255, dialogue 2279/2279; Windows and sanitizers passed) and [live WebRun](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/52627237559) passed. [Fixed-oracle measurement](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/52626909948) of `33dedc7` measured CoQA EM 7.121382938744833%, F1 10.045822372036904%, Multi-IF overall 21.317441519187376%, COLLIE 2080/2080; the historical 23 CoQA decreases remain unresolved. This candidate adds 16 independently declared lexical frames (32 tense-specific rules) to the registered knowledge and change providers for source provenance and material/result transformations, with 112 provider assertions and 16 ordinary-entry assertions. The original fixtures and HDS decision authority are retained. Local Git DNS resolution failed; native and live verification of this candidate is pending. No decision-core, frozen implementation, benchmark data or scorer changes. BETA_COMPLETE=false.


### Source selection and result reconstruction — 2026-12-30 JST

The previous candidate `1c7c6b795359d956b4a788f2f456c570931a254f` was fast-forwarded after [native verification](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/52636576099) (Linux independent valency 1987/1987, ordinary entry 271/271; Windows and sanitizers passed) and [live WebRun](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/52636576085) passed. The [fixed-oracle measurement](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/52636284701) of `d53dd4c` measured CoQA EM 7.121382938744833%, F1 10.045822372036904%, Multi-IF overall 21.317441519187376%, COLLIE 2080/2080; the 23 historical CoQA decreases remain unresolved. This candidate extends the two already registered knowledge and change providers with 24 lexical frames (48 tense-specific definitions), including high-frequency source selection, source reading/writing and reconstruction or transformation of material and documents. The 168 provider and 24 ordinary-entry fixtures independently check explicit source coordinates, polarity, voice, object role, provenance and conflicting source assertions. The existing core, frozen systems, dataset and scorers are untouched. Local Git DNS resolution failed; runtime verification of this candidate is pending and no score improvement is claimed. BETA_COMPLETE=false.


### Interpretation and institutional role expansion — 2026-12-30 JST

The previous candidate `fbdf216d9464f9fe763f6340e656c578d14e173d` was fast-forwarded after [native verification](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/52645760550) (Linux valency 2179/2179 and ordinary entry 295/295; Windows and sanitizer jobs passed) and [live WebRun](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/52645760561) passed. [Fixed-oracle observation](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/52645570222) of `1c7c6b7` measured CoQA EM 7.121382938744833%, F1 10.045822372036904%, Multi-IF overall 21.317441519187376%, COLLIE 2080/2080; the historical 23 CoQA decreases remain unresolved. The current candidate extends the registered knowledge and institution providers with 16 independently specified lexical frames (32 tense-specific definitions) for source-attributed interpretation/representation and explicit institutional roles. An actor's interpretation is not an independent proof of the interpreted proposition. 112 provider fixtures and 16 ordinary-entry fixtures cover the original actor, interpreted or appointed object, declared role, tense, negation, contradiction and modal non-assertion. Local checkout failed on DNS resolution, so this candidate's execution is pending existing native/live CI. No HDS decision-core, frozen implementation, dataset or scorer changes; no new benchmark score claimed. BETA_COMPLETE=false.


### Explicit paired-role questions and ordered-list reasoning — 2026-12-30 JST

Previous candidate `2521950c0b0da96853cef8102116be73664cef29` was fast-forwarded after [native verification](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/52654508674) (Linux independent valency 2307/2307, ordinary entry 311/311, Windows and sanitizers passed) and [live WebRun](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/52654508688) passed. [Fixed-oracle observation](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/52654195533) of `fbdf216` measured CoQA EM 7.121382938744833%, F1 10.045822372036904%, Multi-IF overall 21.317441519187376%, COLLIE 2080/2080; historical 23 CoQA decreases remain unresolved. With scores unchanged, this candidate expands composition rather than lexical lists: the existing respective provider handles fronted prepositions and explicit year queries while preserving source role and tense; the existing ordinal provider adds exact named-order count, inverse position, and before/after polar comparison. Only the observed ordered list licenses these results; a missing participant, reversed tense, or conflicting source cannot establish them. 20 independent provider cases and 8 ordinary-entry cases are added, retaining previous fixtures. Local checkout failed DNS; native and live CI results for the new candidate are pending. No decision-core, frozen version, dataset or scorer changes. No new score or pass claimed. BETA_COMPLETE=false.


### Exact request provenance and ordered interval operations — 2026-12-30 JST

Candidate `ba7048a` failed [native verification](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/52662640194) and [live WebRun](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/52662640419). Linux provider 108/108, scope 78/78, ordinary 26/27; Windows 160/161. The failed explicit year question returned the correct value and source, but recorded a normalized interrogative instead of the original request. The guarded semantic route now retains the original request identity used for its proof. Respective pairing accepts equivalent explicit year questions; the ordered-list provider derives intervening cardinality and immediate adjacency only from named order, not from unobserved events. Added 14 independent provider and 12 ordinary-entry cases including reverse direction, zero interval, conflicting lists and missing operands. All prior assertions retained. Local Git checkout failed DNS; native and live execution of this revision pending. Main remains `2521950` until the candidate passes. HDS decision actor, frozen implementations, official datasets and scorers unchanged. No new score claimed. BETA_COMPLETE=false.


### Bounded history verification and source-relative cardinality — 2026-12-30 JST

The [native candidate run](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/52671063937) for `c4e6471` measured independent semantic providers 122/122, applicability 88/88, valency 2307/2307 and valency ordinary entry 311/311. Semantic ordinary entry was 32/39; [live WebRun](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/52671063882) also failed its native-regression step. The seven failures start at turn 33; the ordinary test asserted unbounded history growth, whereas the runtime retains 32 turns. The assertion now requires the bounded count and exact newest input/answer, retaining all evidence, closure and negative controls. This diagnosis is source/log based; the corrected run is pending. The existing ordinal provider now counts the entries strictly before or after an identified anchor, including zero, and the respective provider supports explicit person-role interrogatives without changing the relation or tense. Added 12 independent cases and 9 ordinary-entry cases, with missing anchor, conflicting evidence and tense controls. [Official observation of main](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/52662352479) confirms CoQA EM 7.121382938744833%, F1 10.045822372036904%, Multi-IF overall 21.317441519187376%, COLLIE 2080/2080; 23 historical CoQA regressions remain. Local Git DNS unavailable. Main remains `2521950` pending candidate verification; HDS decision core, frozen implementations, official data and scorers unchanged. BETA_COMPLETE=false.


### Explicit interval cardinality and exception counts — 2026-12-30 JST

Candidate `315cf62` passed [native verification](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/52678821648) (Linux semantic providers 134/134, applicability 95/95, ordinary semantic entry 48/48, valency 2307/2307; Windows and sanitizers passed) and [live WebRun](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/52678821695) (all three jobs passed; optional configured-endpoint step skipped). The candidate was fast-forwarded to main. This revision distinguishes rank distance, strict intervening count and inclusive forward interval cardinality over a named ordered collection. It also derives the cardinality of explicitly named exceptions under the original predicate and opposite polarity, without inferring the size of the entire class. The existing semantic provider registry and ordinary entry remain in use. Added 12 independent provider fixtures and 9 ordinary-entry fixtures, including conflict, reversal, polarity and tense controls. Local Git DNS failed; native and live CI of this revision are pending. No decision-core, frozen implementation, official dataset or scorer changes. No new benchmark score claimed. BETA_COMPLETE=false.


### Explicit relative offsets and negative paired propositions — 2026-12-30 JST

Candidate `7173774` passed [native verification](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/52686859595) (Linux structural semantic providers 146/146, applicability 101/101, ordinary entry 57/57, independent valency 2307/2307; Windows and sanitizers passed) and [live WebRun](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/52686859621) (3/3 jobs passed; optional configured endpoint skipped), then fast-forwarded to main. [Fixed-oracle observation of 315cf62](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/52686619886) remains CoQA EM 7.121382938744833%, F1 10.045822372036904%, Multi-IF overall 21.317441519187376%, COLLIE 2080/2080; historical 23 CoQA decreases remain. The new candidate adds bounded relative rank displacement with explicit direction and source coordinate, and distinguishes affirmative and negative respectively-paired propositions. Negative pairs cannot license a positive WH answer; competing paired/direct assertions are reconciled without inventing cross-pair negation. Added 14 independent semantic, 4 explicit applicability and 13 ordinary-entry fixtures, preserving the previous cases. Local Git DNS resolution failed; candidate native and live CI are pending. Existing HDS decision core, frozen implementations, official datasets and scorers unchanged. No new score or test pass claimed. BETA_COMPLETE=false.


### Explicit rank propositions and negative paired retrieval — 2026-12-30 JST

Candidate `af46d38` passed [native verification](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/52694829338) (Linux structural semantic providers 160/160, applicability 111/111, ordinary entry 70/70, independent valency 2307/2307; Windows 161/161, sanitizer passed) and [live WebRun](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/52694829243) (3/3 jobs passed), then fast-forwarded to main. The next candidate adds affirmative and explicitly negative rank propositions over named ordered collections, and negative WH retrieval from explicitly negated paired assertions, rejecting contradictions of the selected coordinate. Both extend already registered providers; no benchmark instances or answer tables are used. Added 18 independent provider, 4 explicit scope, and 12 ordinary-entry fixtures. Existing tests retained. Local Git DNS resolution failed; native and live verification of this revision is pending. No new score or pass claimed. Decision core, frozen implementations, public boundary, datasets and official scorers unchanged. BETA_COMPLETE=false.


### Negative relation propositions and reverse negative role retrieval — 2026-12-30 JST

Candidate `ff956b2` passed [native verification](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/52703172294) (Linux independent structural semantics 178/178, applicability 124/124, ordinary entry 82/82, independent valency 2307/2307; Windows and sanitizers passed) and [live WebRun](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/52703172283) (3/3 jobs passed; optional configured-endpoint step skipped), then fast-forwarded to main. [Official observation of af46d38](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/52702924822) remains CoQA EM 7.121382938744833%, F1 10.045822372036904%, COLLIE 2080/2080; 23 historical CoQA decreases remain. This candidate extends the registered ordinal provider to explicitly negated order/adjacency propositions and the respective provider to reverse retrieval of a subject from an explicitly negative paired proposition, retaining polarity, tense, evidence and same-coordinate contradiction checks. Added 16 independent, 4 explicit scope and 13 ordinary-entry fixtures. No decision-core, frozen implementation, public boundary, official dataset or scorer changes. Local Git DNS failed; native/live CI of this revision pending; no new test pass or score claimed. BETA_COMPLETE=false.


### Reverse ordinal boundary and negative relation extraction — 2026-12-30 JST

Candidate `3898204` passed [native verification](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/52711719550) (Linux semantic applicability 136/136, ordinary entry 95/95, independent valency 2307/2307; Windows and sanitizer passed) and [live WebRun](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/52711719555) (3/3 jobs passed), then fast-forwarded to main. [Fixed-oracle run](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/52711529466) completed: CoQA EM 7.121382938744833%, F1 10.045822372036904%, Multi-IF overall 21.317441519187376%, COLLIE 2080/2080; historical 23 CoQA decreases remain. This candidate expands the already registered ordinal provider with reverse-indexed rank projection, explicit terminal boundaries and out-of-range rejection across competing lists; the paired-role provider now preserves explicit negation through fronted prepositions, person and temporal WH coordinates. Added 20 independent, 4 explicit scope and 14 ordinary-entry fixtures. Existing fixtures retained. Local Git DNS failed; candidate native/live verification not yet measured. No HDS core, frozen implementation, official dataset or scorer changes. BETA_COMPLETE=false.


### Reverse position, degenerate interval and typed paired location — 2026-12-30 JST

Candidate `b41ce7b` passed [native verification](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/52720845125) (Linux independent valency 2307/2307, structural semantics 214/214, applicability 150/150, ordinary entry 109/109; Windows and sanitizer jobs passed) and [live WebRun](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/52720845215) (3/3 jobs passed), then fast-forwarded to main. [Official observation of 3898204](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/52720524334): CoQA EM 7.121382938744833%, F1 10.045822372036904%, Multi-IF overall 21.317441519187376%; 23 historical CoQA decreases remain. This candidate extends the registered ordinal provider with reverse position of an observed element, zero self-displacement and singleton inclusive intervals, and rejects competing shorter forward-rank observations. The paired-role provider supports fronted and stranded explicit location questions in both polarities, preserving the preposition and excluding temporal values. Added 21 independent provider, 5 explicit scope and 16 ordinary-entry fixtures, without changing existing fixtures. Local Git DNS failed; native/live verification of this candidate pending. HDS core, frozen versions, official datasets and scorers unchanged. No new score or test pass claimed. BETA_COMPLETE=false.


### Trailing universal exception and reverse-rank propositions — 2026-12-30 JST

Candidate `e600e02` passed [native verification](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/52730592188) (Linux independent valency 2307/2307; respective 97/97, exception 36/36, ordinal 102/102, total 235/235; applicability 168/168; ordinary entry 125/125; Windows and sanitizers passed) and [live WebRun](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/52730592209) (3/3 jobs, optional configured endpoint skipped), then fast-forwarded to main. [Official b41ce7b observation](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/52730394110): CoQA EM 7.121382938744833%, F1 10.045822372036904%, Multi-IF overall 21.317441519187376%, COLLIE 2080/2080; 23 historical CoQA decreases remain. This candidate extends the existing exception provider to explicitly comma-delimited trailing exceptions over a complete universal proposition, and the ordinal provider to reverse-rank affirmative/negative propositions and zero strict-between cardinality for a repeated anchor. Existing scope, predicate, tense, polarity, proof, and conflict checks remain in use. Added 26 independent, 7 explicit scope, and 20 ordinary-entry fixtures without modifying prior fixtures. Local Git checkout failed DNS resolution; new tests and score are not yet measured. No HDS decision-core, frozen implementation, official dataset, scorer, or public-boundary changes. BETA_COMPLETE=false.


### Explicit multiword exclusion and quantified list cardinality — 2026-12-30 JST

Candidate `f7a11a5` passed [native verification](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/52740179648) (Linux independent valency 2307/2307; respective 97/97, exception 51/51, ordinal 113/113, total 261/261; applicability 192/192; ordinary entry 145/145; Windows and sanitizer jobs passed) and [live WebRun](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/52740179703) (3/3 jobs passed), then fast-forwarded to main. The new candidate separates multiword exception markers from their operands, supporting leading, medial and comma-delimited trailing "with the exception of" while retaining the original class, predicate, tense, polarity and conflict checks. The registered ordinal provider now evaluates exact, lower-bound, upper-bound and strict cardinality propositions from the named complete collection, preserving numeric operand and source scope, rejecting incompatible tense, negated collections and competing answers. Added 30 independent provider, 7 explicit scope and 23 ordinary-entry fixtures; prior cases unchanged. Local Git DNS failed; new native/live CI pending. No new benchmark score or pass claimed. HDS decision core, frozen implementations, public boundary, official datasets and scorers unchanged. BETA_COMPLETE=false.


### Partitive universal classes and closed-list membership — 2026-12-30 JST

Candidate `beb5ef4`: [native verification](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/52751234710) Linux and Windows passed; Linux growth respective 97/97, exception 65/65, ordinal 129/129, total 291/291, applicability 219/219, ordinary entry 168/168, dialogue 2279/2279. Sanitizer job was cancelled and explicitly re-run; no sanitizer pass claimed. [Live WebRun](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/52751234769) succeeded. Main remains at `f7a11a5` pending verification. This successor expands the existing exception provider to preserve the definite class in all/each-of-the partitives, including leading, medial and trailing exclusions; the ordinal provider derives affirmative and negative membership propositions from complete, explicitly named lists, preserving definite identity, tense, polarity, source proof and conflicting-list rejection. Added 25 independent provider, 8 explicit applicability and 17 ordinary-entry fixtures without changing prior assertions. Local Git DNS failed; candidate tests and scores are not yet measured. No decision core, frozen implementation, public boundary, official data or scorer changes. BETA_COMPLETE=false.


### Membership/rank separation and partitive WH — 2026-12-30 JST

Candidate `beb5ef4` passed [native verification](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/52751234710) after the sanitizer retry and [live WebRun](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/52751234769), and was fast-forwarded to main. Successor `532d3fb` failed [native verification](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/52759864767) and [live verification](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/52759864768); Linux recorded four ordinal-provider failures and three ordinary-entry failures. The membership parser accepted rank complements as parts of entity identity, conflicting with true rank propositions and spuriously refuting an unknown anchor. This successor separates definite subjects from rank complements, adds explicit listed/not-listed membership and retains existing rank and source-scope checks. The existing exception provider now handles definite partitive which/how-many queries while preserving the source class and predicate. Added 15 independent, 10 scope and 9 ordinary-entry fixtures; prior fixtures unchanged. Native and live tests for this successor are pending. Local Git DNS unavailable. No HDS decision-core, frozen implementation, public boundary, benchmark dataset or scorer changes. BETA_COMPLETE=false.


### Explicit exclusion relations and strict rank verbs — 2026-12-31 JST

Candidate `288fdec` passed [native verification](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/52770065443) (Linux independent valency 2307/2307; respective 97/97, exception 83/83, ordinal 151/151, total 331/331; applicability 263/263; ordinary entry 194/194; Windows and sanitizer jobs passed) and [live WebRun](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/52770065355) (3/3 jobs, optional configured endpoint skipped), then fast-forwarded to main. This candidate expands the registered exception provider with explicit excluding/other-than boundaries, retaining the original class, predicate, tense, polarity and evidence-conflict checks. The registered ordinal provider recognizes precede/follow and explicit immediate variants as strict rank relations, including reflexive negative controls; no elapsed-time inference. Added 23 independent provider, 10 explicit applicability and 19 ordinary-entry fixtures, retaining existing tests. Local Git DNS failed; new native and live verification pending. No new benchmark score claimed. HDS decision core, frozen implementations, publication boundary, benchmark data and scorers unchanged. BETA_COMPLETE=false.


### Negative universal quantifiers and rank paraphrases — 2026-12-31 JST

Candidate `70bae0a` passed [native verification](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/52780687189) (Linux respective 97/97, exception 94/94, ordinal 163/163, total 354/354; applicability 290/290; ordinary entry 213/213; dialogue 2279/2279; Windows and sanitizer passed) and [live WebRun](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/52780687153) (3/3 jobs passed), and was fast-forwarded to main. This successor extends the registered exception provider with negative class quantifiers (no plural class / none of the definite class) using a same-length original-coordinate view and explicit polarity normalization, rejecting double negatives. The registered ordinal provider expands scoped adjacent and comparative rank relations and their WH projection without inferring elapsed time. Added 28 independent, 8 explicit scope and 22 ordinary-entry fixtures; prior tests retained. Local Git DNS failed; new native/live results pending, no new score claimed. HDS decision core, frozen implementations, public boundary, official datasets and scorers unchanged. BETA_COMPLETE=false.


### Exception scope repair and rank relation expansion — 2026-12-31 JST

Candidate `27bec29` is not accepted: [C17 verification](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/52791513007) failed on Linux, Windows and sanitizers, with the explicit double-negative exception scope assertion failing (Windows 160/161 suites). [Live WebRun](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/52791512982) failed in the native regression step; general-index-live and windows-local passed. Main remains `70bae0a`. The successor separates recognition of an unsupported double-negative exception from authorization of evidence, adds the singular negative universal nobody, expands explicit direct-adjacency verb and rank WH forms, and retains the original failing assertion. Added 13 independent provider, 4 scope and 9 ordinary-entry fixtures. No benchmark answers, scorer, dataset, decision core, frozen implementation or publication-boundary changes. Local Git DNS failed; native and live verification of the successor is pending. The completed [main CoQA measurement](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/52791004291) retains EM 7.1214% and F1 10.0458%, with 23 regressed turns relative to the recorded baseline. BETA_COMPLETE=false.


### Singular negative classes and scoped rank/count paraphrases — 2026-12-31 JST

Candidate `8c02e92` passed [native verification](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/52803087640) (Linux independent valency 2307/2307; respective 97/97, exception 113/113, ordinal 185/185, total 395/395; applicability 334/334; ordinary entry 244/244; dialogue 2279/2279; Windows and sanitizer jobs passed) and [live WebRun](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/52803087613) (3/3 jobs passed). Fast-forward to main was verified before this construction. Main [official measurement](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/52812537631) was in progress at observation. This successor expands the existing exception provider with singular negative class quantification, retaining agreement, polarity and original coordinates, and explicit save-for exclusion markers within the universal clause. The existing ordinal provider accepts scoped existential cardinality questions, strict intervening-element counts and verb-based rank projections without implying elapsed time or changing the collection. Added 25 independent provider, 7 explicit scope and 15 ordinary-entry fixtures; existing assertions retained. Both providers keep their existing normal entry and evidence contracts. Local Git DNS failed; successor native/live tests are pending, no new benchmark score or test pass claimed. HDS decision core, frozen implementations, publication boundary, benchmark data and scorers unchanged. BETA_COMPLETE=false.


### Explicit quantified exclusions and composition of ordered collections — 2026-12-31 JST

Candidate `810cfbe` passed [native verification](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/52812977632) (Linux independent valency 2307/2307, respective 97/97, exception 127/127, ordinal 196/196, total 420/420, applicability 360/360, ordinary entry 259/259, dialogue 2279/2279; Windows and sanitizers passed) and [live WebRun](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/52812977219) (3/3 jobs passed); main fast-forward verified. [Official observation of 8c02e92](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/52812537631): CoQA EM 7.121382938744833%, F1 10.045822372036904%, Multi-IF overall 21.317441519187376%, COLLIE 2080/2080; 23 historical CoQA decreases remain. This candidate extends the existing exception provider with explicit no-one and not-a-single quantifiers, remapping shortened token-view spans to original source coordinates, and explicit excepting/sole-exception markers. The ordinal provider adds complete ordered-list composition predicates, explicit negated composition as a denial, typed entry/item/element WH and element counts. Added 24 independent, 8 explicit scope and 15 ordinary-entry fixtures; prior cases retained. Local Git DNS failed; candidate native/live results pending, no new score or pass claimed. No decision core, frozen source, publication-boundary, official data or scorer changes. BETA_COMPLETE=false.


### Explicit totals and event-denominator composition — 2026-12-31 JST

Candidate `6dc06a5` passed [native verification](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/52824184268) (Linux independent valency 2307/2307, respective 97/97, exception 140/140, ordinal 207/207, total 444/444, applicability 383/383, ordinary semantic entry 274/274, numeric 56/56 and numeric ordinary entry 10/10; Windows and sanitizers passed) and [live WebRun](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/52824184289) (3/3 jobs passed; optional configured endpoint skipped). Its fast-forward to main was verified. The [official measurement of 810cfbe](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/52823794669) still gives CoQA EM 7.121382938744833%, F1 10.045822372036904%, Multi-IF overall 21.317441519187376%; 23 historical CoQA decreases remain. This successor broadens existing numeric providers rather than adding more exception/rank cases: exact total qualifiers and dozen units in ratio operands, fronted out-of/among cardinalities, explicit all scope and bounded single past-predicate subset counts. The original source coordinates, group, event and tense are retained; approximate, conflicting and incompatible counts remain ineligible. Added 21 independent and 6 ordinary-entry cases; retained prior tests. Existing registered providers and HDS authority are unchanged. Local Git DNS failed; native/live results for the new candidate remain pending. No benchmark answer embedding, scorer, dataset, frozen implementation or publication-boundary changes. BETA_COMPLETE=false.


### Comparative predicate placement and explicit denominator totals — 2026-12-31 JST

Candidate `7b9b053` passed [native verification](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/52833674050) (Linux numeric providers 77/77, numeric ordinary entry 16/16, valency 2307/2307, semantic applicability 383/383, semantic ordinary entry 274/274; Windows and sanitizers passed). Its [live WebRun](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/52833674077) had two successful jobs and one general-index failure: transport returned five sources but none were the requested WinHttpOpen documentation. The failed job was requeued; main remains at `6dc06a5` pending live evidence, and this successor retains the candidate's changes. The [official comparison of 6dc06a5](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/52833277811) reports CoQA EM 7.121382938744833%, F1 10.045822372036904%, 23 historical decreases; Multi-IF overall 21.317441519187376%; COLLIE official checker reports 2080 instances and no errors. The new work expands two registered numeric providers: comparative degree following the action (by what percent), explicit compared-with/to reference, exact denominator totals, portion requests, and singular copular tense coordinates. Retains source/action/entity/tense checks and prior cases. Added 18 independent and 7 ordinary-entry tests; new candidate results pending, no pass or score claimed. Local Git DNS remains unavailable. No HDS decision core, frozen implementation, publication-boundary, benchmark data or scorer changes. BETA_COMPLETE=false.

### Absolute cardinality differences and explicit event objects — 2026-12-31 JST

Candidate `6b8ff4d` passed [native verification](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/52843345137) (Linux numeric 95/95, numeric ordinary entry 23/23, independent valency 2307/2307, semantic applicability 383/383, semantic ordinary entry 274/274; Windows and sanitizer jobs successful) and [live WebRun](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/52843345107) (3/3 successful jobs). The previous live failure was cleared in [the rerun](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/52833674077). Main was fast-forwarded to 6b8ff4d and its HEAD verified. This successor extends the registered ratio provider with absolute more/fewer cardinality differences, including a zero reference count where subtraction is defined, while preserving actor, event, tense, entity type, direction and both source coordinates. The registered part/whole provider expands past-event subset questions to an explicit nominal object; group, predicate and object remain bound, and conflicting or incompatible observations remain ineligible. Added 18 independent and 8 ordinary-entry fixtures; all previous fixtures retained. No new pass or benchmark score is claimed before execution. Local checkout unavailable because github.com DNS resolution failed; native/live CI is the verification route. HDS decision core, frozen implementations, public boundary, dataset and scorer unchanged. BETA_COMPLETE=false.


### Comparative auxiliary inversion and present-event subset coordinates — 2026-12-31 JST

Candidate `be59b29` passed [native verification](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/52853112480) (Linux numeric 113/113, numeric ordinary entry 31/31, dialogue 2279/2279; Windows and sanitizer jobs passed) and [live WebRun](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/52853112441) (3/3 successful jobs). Main fast-forward was verified. [Official observation of 6b8ff4d](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/52852857332) remains CoQA EM 7.121382938744833%, F1 10.045822372036904%, Multi-IF overall 21.317441519187376%, COLLIE 2080/2080; 23 historical CoQA decreases remain. This successor expands the registered ratio provider with comparative auxiliary inversion and explicit affirmative do-support, retaining actor/action/type/tense and both source coordinates. The part/whole provider admits unambiguous plural-present event predicates with exact source matching and explicit object preservation, rejecting ambiguous base/past forms. Added 22 independent and 9 ordinary-entry fixtures; prior fixtures retained. Local Git DNS failed; native/live verification of this successor is pending. No new pass or benchmark score claimed. HDS decision core, frozen implementations, public boundary, datasets and scorers unchanged. BETA_COMPLETE=false.


### Source-bound event disambiguation and post-verbal absolute comparisons — 2026-12-31 JST

Candidate `c8f319e` failed [native verification](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/52862689520) (Linux and Windows numeric providers 133/135, ordinary entry 40/40; Windows 160/161 suites; sanitizer job failed) and [live WebRun](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/52862689478) (2/3 jobs; network-enabled native suite stopped on the same two numeric cases, not a demonstrated transport outage). Main remains `be59b29`. Its [official observation](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/52862403144) reports CoQA EM 7.121382938744833%, F1 10.045822372036904%, Multi-IF overall 21.317441519187376%, COLLIE 2080/2080; 23 historical CoQA decreases remain. The two failing modified-object event cases remain intact. Static analysis identifies competing predicate boundaries when an object modifier also has a verb sense; this candidate projects each eligible boundary separately, requires a complete exact group/action/object/source match and rejects multiple evidenced interpretations or contradictory counts. The registered ratio provider also accepts post-verbal absolute differences and explicit comparative connectors, preserving reference direction and both proofs. Added 19 independent and 8 ordinary-entry fixtures (including both previously failing scenarios at the ordinary entry). Local Git DNS resolution failed again. Native/live results for this successor are pending; no new pass or score is claimed. HDS decision core, frozen implementations, publication boundary, benchmark datasets and scorers unchanged. BETA_COMPLETE=false.


### Explicit relative-clause cohorts and repeated comparison actions — 2026-12-31 JST

Candidate `3263d89` passed [native verification](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/52870251808) (Linux numeric 154/154, numeric ordinary entry 48/48; Linux, Windows and sanitizer jobs successful) and [live WebRun](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/52870251825) (3/3 jobs). The two-commit fast-forward to main was performed with the prior main SHA as the expected reference and main was re-read. This successor expands the existing ratio provider with type-before-comparative questions and explicit repeated reference actions, requiring consistent actor, verb, tense and type. The part/whole provider adds explicit relative-clause subset coordinates with a written comma, exact cohort and complete event/property evidence, retaining contradictory-count rejection. Added 19 independent and 6 ordinary-entry fixtures. Prior cases, decision core, frozen implementations, publication boundary, official datasets and scorers unchanged. Local Git access failed DNS resolution; candidate native/live CI and new official results are not yet observed. BETA_COMPLETE=false.


### Fully stated comparison clauses and requested cohort cardinality — 2026-12-31 JST

Candidate `5f26d07` passed [native verification](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/52878658500) (Linux numeric 173/173, ordinary entry 54/54; Windows and sanitizer jobs successful) and [live WebRun](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/52878658390) (3/3 jobs); main fast-forward and HEAD re-read succeeded. This successor extends the registered comparison provider to fully stated reference clauses with repeated counted objects, preserving action, tense, actor, object and source coordinates; the part/whole provider binds an explicit cohort cardinality in the request and rejects conflicting source totals. Added 24 independent and 10 ordinary-entry cases, including negative and contradictory evidence. Existing fixtures retained. Local Git DNS resolution failed; new candidate native/live verification is pending. No new benchmark or test pass claimed. HDS decision core, frozen implementations, public boundary, official datasets and scorers unchanged. BETA_COMPLETE=false.


### Coordinated source counts and explicit cohort anaphora — 2026-12-31 JST

Candidate `94bf7c3` passed [native verification](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/52886511898) (Linux numeric providers 197/197, ordinary entry 64/64; Windows and sanitizer successful) and [live WebRun](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/52886511939) (3/3 jobs); its fast-forward to main and re-read were confirmed. [Official observation](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/52878445408) for `3263d89` remained at CoQA EM 7.121382938744833%, F1 10.045822372036904%, Multi-IF overall 21.317441519187376%, COLLIE 2080/2080; 23 historical CoQA decreases remain. The successor expands two already registered providers: ratio comparison across independently complete coordinated source clauses, retaining both raw clause coordinates, and part/whole interpretation of explicit local existential cohort anaphora with a fully consumed count and predicate. Added 27 independent and 10 ordinary-entry fixtures, including reversed actors, mismatched types/tense, negation, conditional statements, incompatible denominators and conflicting counts. Existing tests retained. Local Git failed DNS resolution; candidate tests and official scores are unobserved. HDS decision core, frozen implementations, publication boundary, official datasets and scorers unchanged. BETA_COMPLETE=false.
