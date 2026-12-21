# External instruction-following observation — 2026-12-22 JST

**BETA_COMPLETE=false.** This is a negative acceptance result, not a
GPT-4-equivalence claim.

## Conditions and method

- Public [Google Research IFEval](https://github.com/google-research/google-research/tree/master/instruction_following_eval)
  original 541-prompt file and the published GPT-4 response file.
- Fresh C CLI session per unchanged prompt, CPU, no web, no persisted
  memory, no external model. Runtime did not receive reference responses,
  checker metadata or benchmark answers. The data and GPT-4 responses
  are not shipped with this product.
- Executed all 541 prompts. Compared **344 exact-matched whole prompts**
  (473 instructions). One published GPT-4 response has different prompt
  wording (key 2785); it was excluded from direct comparison.
- Official strict and loose checker bodies are unmodified. This host could
  not install the official dependencies (absl, langdetect, nltk,
  immutabledict). Before scoring, the harness excluded all whole prompts
  containing any of six dependency-requiring checker types: response
  language, sentence count, word count, uppercase English, lowercase
  English, capital word frequency. Only unavailable imports and unused
  language maps are omitted when loading source. Not the official full
  IFEval score.
- C output is passed to the same original checkers as the published GPT-4
  output. Nonzero runtime return codes receive an empty response. No
  post-hoc response or prompt repair. The strict and loose procedures
  are exactly the upstream functions for the included types.

| Metric | C BETA | Published GPT-4 |
|---|---:|---:|
| Strict prompt | 41/344 (11.92%) | 282/344 (81.98%) |
| Strict instruction | 92/473 (19.45%) | 407/473 (86.05%) |
| Loose prompt | 49/344 (14.24%) | 289/344 (84.01%) |
| Loose instruction | 106/473 (22.41%) | 416/473 (87.95%) |

23/541 turns reported `resolved=true` (internal decision closure,
**not** accuracy); 11 returned a processing error. The other successful
process exits did not represent full task resolution. Valid but unsupported
requests still cause errors in some paths; this is a product defect.
A refusal or insufficient-evidence reply can accidentally pass a format
constraint, so these instruction scores do not measure general language
understanding, factuality or helpfulness. The comparison is with the
published historical GPT-4 responses, not a new run of ChatGPT.

## Second observation: request-structure integration

The first observation above is fixed at commit
`f0f4a7eb7e2398adf48dfcdc37fe9aa1d0987ef1`. The subsequent request
module separates explicit writing requests, topic and supplied document
from statement/question interpretation; it also improves punctuation
handling in the Latin script and rejects invalid semantic segments as
ambiguity. Re-executed all 541 inputs under exactly the same conditions and
checker subset, without changing the evaluation harness or data:

| Metric | First C observation | Subsequent C observation | Published GPT-4 |
|---|---:|---:|---:|
| Strict prompt | 41/344 | 43/344 (12.50%) | 282/344 |
| Strict instruction | 92/473 | 94/473 (19.87%) | 407/473 |
| Loose prompt | 49/344 | 45/344 (13.08%) | 289/344 |
| Loose instruction | 106/473 | 99/473 (20.93%) | 416/473 |

Runtime processing errors: 11 → 0; internal closure: 23 → 26 of 541.
The strict score improved slightly; the loose score regressed. Neither
is an acceptance result. A large portion of the requests remains
unsupported; zero execution errors does not mean zero mistakes or full
instruction following. Further work must address the content and
instruction-composition mechanisms rather than optimizing these format
checker scores. No independent broad semantic acceptance exists.

## Third observation: relational reasoning, state planning and retrieval

Baseline before this round: `6e826a7b3af9a6a81fcc9572923f5fd76739b871`.
Added scoped multi-relation inference, grounded proof realization,
fictional state-plan generation and source-relation extraction, then
re-executed all 541 unchanged prompts using the same offline configuration
and the same dependency-independent 344-prompt subset.

| Metric | Previous C | Current C | Published GPT-4 |
|---|---:|---:|---:|
| Strict prompt | 43/344 | 43/344 (12.50%) | 282/344 |
| Strict instruction | 94/473 | 94/473 (19.87%) | 407/473 |
| Loose prompt | 45/344 | 45/344 (13.08%) | 289/344 |
| Loose instruction | 99/473 | 99/473 (20.93%) | 416/473 |

Runtime errors: 0/541; internal closure 27/541 (previous 26/541).
The integration suite passed 177 dialogue turns, including novel relation
names, conjunctive rules, false joins, conflict, scope and narrative
goal plans, plus independent state-planner and retrieval-source fixtures.
These are not an independent general conversation acceptance test.
The new modules did **not improve IFEval format-compliance scores**. The
evidence does not establish GPT-4-level natural language quality.

## Fourth observation: independent output-contract integration

Baseline: `ae3297860a289ac2614df25db09a2568911fbebd`.
Added explicit output constraint extraction, bounded surface transformation,
measured validation, and a second HDS judgment of fulfillment without
changing the original content request or history. Re-executed the same
541 prompts under identical offline configuration and exact-matched
344-prompt subset.

| Metric | Previous C | Current C | Published GPT-4 |
|---|---:|---:|---:|
| Strict prompt | 43/344 | 43/344 (12.50%) | 282/344 |
| Strict instruction | 94/473 | 94/473 (19.87%) | 407/473 |
| Loose prompt | 45/344 | 45/344 (13.08%) | 289/344 |
| Loose instruction | 99/473 | 99/473 (20.93%) | 416/473 |

Runtime errors 0/541; internal closure 27/541. The new integration
tests demonstrate supported output predicates, conflicting conditions,
JSON encoding, explicit boundary text, and unmet length/lexical
constraints. They are not broad external quality evidence.
**No IFEval improvement is observed; GPT-4-level acceptance remains unmet.**
The same dependency exclusions, prompt mismatch and evaluation scope
limitations above apply.

## Reproduce

With the upstream grader and data at the exact blob versions below:

```sh
make -C c-beta
python3 c-beta/tests/ifeval_compare.py /path/to/instruction_following_eval \
  c-beta/build/minidora-chat /tmp/minidora-ifeval
```

Python here is an independent test harness only. The dialogue executable
remains C17. The harness writes raw outputs, traces and the aggregate
report outside the product tree. Full official scoring, blinded general
conversation/semantic evaluation, multilingual fluency and factual
accuracy remain outstanding.

| Upstream file | Git blob SHA-1 |
|---|---|
| data/input_data.jsonl | cbe52f6eecf3986fdac745b4acba4da1408eb146 |
| data/input_response_data_gpt4_20231107_145030.jsonl | 37d46df28198b4eab133bda869d97f51dd727238 |
| instructions_util.py | d50702400738df4378fe286c0090a416f9a172fa |
| instructions.py | 0007359bd37c7b9c1d9557f8937cb6586d2788a7 |
| instructions_registry.py | 6b42adcc4c8cc827810ab3efa8a06f02bb48c397 |
| evaluation_lib.py | c87422822f9e1565ca7574ac0b3cee5389c9f44e |
