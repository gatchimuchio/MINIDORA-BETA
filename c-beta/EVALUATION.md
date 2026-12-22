# External instruction-following observation — 2026-12-22 JST

**Historical diagnostic, not product acceptance.** The owner clarified on
2026-12-23 JST that the required product is natural-language conversation
and document creation, not an LLM reproduction. IFEval measures selected
formal output conditions; its aggregate score does not establish or
disprove fulfillment of that goal. All historical measurements below are
retained with their original scope. The workflow remains available on
manual dispatch only; current development is evaluated through ordinary
dialogue and artifact behavior, semantic preservation and regression checks.
BETA_COMPLETE=false.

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
**No IFEval improvement was observed in this diagnostic.**
The same dependency exclusions, prompt mismatch and evaluation scope
limitations above apply.

## Reproduce

With the upstream grader and data at the exact blob versions below:

```sh
make -C c-beta
python3 c-beta/tests/ifeval_compare.py /path/to/instruction_following_eval \
  c-beta/build/minidora-chat /tmp/minidora-ifeval --mode subset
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


## Full-checker evaluation environment

The previous observations above remain fixed historical records. Full scoring
now uses the unmodified upstream imports instead of the dependency-independent
loader; it does not change the C executable or the historic scores.

The [full IFEval workflow](../.github/workflows/minidora-c-beta-ifeval.yml)
checks out Google Research at commit
`49a903f099d140bc4793760b115ded6cc2845e2b`, verifies the six Git blobs
listed above, installs the evaluation-only dependencies and both NLTK
Punkt resources, and executes all input prompts independently using the
offline C17 executable. `langdetect.DetectorFactory.seed=0`,
`PYTHONHASHSEED=0`, and the exact installed dependency versions are recorded
or specified for repeatability. Missing dependencies/data fail the run; no
checker is replaced or silently bypassed.

The full mode scores all **541 C responses**, including all 25 upstream
checker types represented in the data. The direct historical GPT-4 comparison
uses **540 exact prompt matches**; key 2785 remains excluded only from that
paired comparison because the published prompt differs. The 344-prompt
historic subset remains available explicitly with `--mode subset`.
The workflow uploads per-prompt judgments, C responses, runtime traces,
aggregate results, and the installed Python environment as run artifacts.
These are evaluation records, not runtime dependencies or product data.

Reproduce the full evaluation with the pinned upstream directory:

```sh
python3 -m venv /tmp/minidora-ifeval-venv
. /tmp/minidora-ifeval-venv/bin/activate
python -m pip install -r c-beta/tests/ifeval_requirements.txt
export NLTK_DATA=/tmp/minidora-nltk
python -m nltk.downloader -d "$NLTK_DATA" punkt punkt_tab
make -C c-beta WEB=0
PYTHONHASHSEED=0 PYTHONUTF8=1 python c-beta/tests/ifeval_compare.py \
  /path/to/instruction_following_eval c-beta/build/minidora-chat \
  /tmp/minidora-ifeval-full --mode full
```

The full-checker workflow completed successfully as recorded below.
Instruction compliance is only one dimension of text response quality; this diagnostic is not product acceptance.

## Fifth observation: all 25 IFEval checker types

[GitHub Actions run 50885602093](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/50885602093)
at commit `e5d5a3035076f46d380a2be9ee380a6320704545` completed with
the original upstream checker modules and all dependencies installed:
Python 3.12.16, absl-py 2.2.2, langdetect 1.0.9, NLTK 3.9.2 and
immutabledict 4.2.1. All six source/data blobs matched, no checker types
were excluded, all 541 C prompts ran with zero runtime errors. Internal
closure: 27/541 (not accuracy). The [aggregate JSON](evidence/ifeval-full-e5d5a30.json)
is transcribed from the successful job's printed report; the downloadable
run artifact includes the original response and judgment records.

| Metric | C BETA (all 541) | C BETA (540 matched) | Published GPT-4 (540 matched) |
|---|---:|---:|---:|
| Strict prompt | 63/541 (11.65%) | 63/540 (11.67%) | 417/540 (77.22%) |
| Strict instruction | 184/834 (22.06%) | 184/832 (22.12%) | 697/832 (83.77%) |
| Loose prompt | 65/541 (12.01%) | 65/540 (12.04%) | 431/540 (79.81%) |
| Loose instruction | 190/834 (22.78%) | 190/832 (22.84%) | 713/832 (85.70%) |

Newly measured six checker types (strict, exact-matched instructions):

| Checker | C BETA | Published GPT-4 |
|---|---:|---:|
| Response language | 0/31 | 30/31 |
| Sentence count | 29/52 | 35/52 |
| Word count | 18/52 | 37/52 |
| English uppercase | 0/25 | 19/25 |
| English lowercase | 0/39 | 36/39 |
| Capital word frequency | 11/25 | 17/25 |

The old 344-prompt subset was reproduced with exactly the previous scores:
43/344 strict and 45/344 loose for C, 282/344 and 289/344 for
published GPT-4. The full-denominator result is **not a performance
improvement** relative to the subset. Language and case constraints remain
major gaps. No product source or answer-selection behavior was changed
for this evaluation; the diagnostic does not measure free dialogue quality.


## Ordinary conversation regression (2026-12-22)

The product objective is natural-language response generation. The new
conversation path adds 74 end-to-end turns to the 187-turn regression suite
(261 total, tested locally with WEB=1), plus private conversation routing checks.
The inputs vary arbitrary noun/argument strings and exercise conversational
correction, scope limitation, reasons, conditional application and chaining,
and continued Japanese/English dialogue using the same actual public chat API.
These are **local conformance/regression tests**, not a representative open-domain
quality benchmark, human preference score, or evidence of GPT-4 parity.
The published external scores above apply to the earlier measured implementation;
the new commit requires an independent IFEval run.


The first expansion (`ef8111b`) completed the full independent IFEval run
([50926179334](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/50926179334)).
The strict prompt result remained 63/541; strict instruction pass count was
183/834 (previously 184/834). This is not an external-score improvement.
A subsequent conversational-context revision adds 20 further local dialogue
turns (281 total), including multiple propositions, implicit reference with
explicit pronouns, restatement, stop/switch, and conversational particles. A new
external run is needed for that revision. These tests continue to measure
specific functional conformance, not general text quality.

The conversational-context revision (`7ec94b9d6bee2aa5d81d63d20a7147fcf5449f23`)
completed [full IFEval run 50927142429](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/50927142429):

| All 541 prompts, 834 instructions | Earlier measured baseline | Context revision |
|---|---:|---:|
| Strict prompt | 63/541 | 62/541 |
| Strict instruction | 184/834 | 182/834 |
| Loose prompt | 65/541 | 64/541 |
| Loose instruction | 190/834 | 189/834 |

The new conversation behavior adds tested capabilities but causes a small
external instruction-following regression; no GPT-4-level acceptance or
general free-text quality claim follows.

The session-meaning and evidence-grounding revision adds 60 ordinary dialogue
turns (341 total). The Linux C17 WEB=1 run passed the prior port/value/state
suites, dialogue suite, four search formats, endpoint and private-query
controls, and HTTP loopback including explicit source-relation selection.
The new checks cover nonadjacent conditional/reason/priority chains,
correction, opposing consequences, and local factual comparison. These are
functional tests, not evidence that input and output are unrestricted. Full
independent CI and IFEval are required for measured external results.

The full independent run for `e1dfc80aa25c1d4f017e298f896f911d31c6ae4f`
([50940065261](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/50940065261))
completed all 541 prompts: strict 62/541 prompts and 182/834 instructions,
loose 64/541 prompts and 189/834 instructions. All four counts are unchanged
from the preceding context revision. The 341-turn suite also passed the
[Linux/Windows and leak-enabled CI](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/50940065224);
the new [native WebRun and Windows distribution](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/50940065213)
completed including actual general-index requests on Linux and Windows.
The external instruction-following gap is not closed.

The compositional discourse revision adds 111 dialogue turns (452 total),
including multi-premise conjunction, explicit disjunction, unsupported mixed
connectives, hypothetical isolation, contradiction provenance, correction,
independent consequences, reordered premises, limited Japanese grammatical
normalization, and session reuse of categorical proofs with fresh labels.
Linux WEB=1 port/value/state/chat suites and HTTP loopback passed. Private
compositional questions do not invoke WebRun. These are functional properties;
they are not a general natural-language quality measurement. The separate full
IFEval workflow measures the external instruction-following result.

The independent run for `ed57de2d28a82b9c6e3bc9e85a2a72bb8663138b`
([50943973052](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/50943973052))
measured strict 62/541 prompts, 182/834 instructions and loose 64/541 prompts,
189/834 instructions. All four counts remain unchanged. All jobs in
[Linux/Windows/leak-enabled verification](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/50943972978)
and [native Linux/Windows WebRun](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/50943972997)
completed successfully, including actual general-index retrieval on both
platforms and a Windows executable artifact. The external quality target
remains unmet.

The concept and discourse revision adds 56 ordinary dialogue turns (508
total), including fresh participant/subject names, alias reuse across
condition/observation wordings, conflicting aliases, temporal/polarity
isolation, position/example selection, compound appraisal, advice and scene
composition. Separate source fixtures check multi-source causal composition
and unresolved conflicting properties; the native HTTP loopback test checks
a randomized, two-result causal chain with both source URLs. These functional
checks do not establish unrestricted generation or equivalence to GPT-4.
External IFEval and Windows/leak-enabled/WebRun checks run independently
on the exact pushed revision.

The open-lexical and contextual composition revision adds 118 ordinary
dialogue turns (626 total): previously unseen verbs and names, event roles,
elliptical follow-ups, corrections, explicit numerical Pareto comparisons,
incomparable units and incomplete criteria, goal/obstacle conditional plans,
and temporary session-property recall with world-knowledge separation.
The local Linux WEB=1 C17 suite, source-conflict and private-query checks,
and native HTTP loopback passed. The randomized multi-source tests cover
both description requests and expository article requests; unrelated results
are excluded and explicit opposing descriptions remain unresolved.
These are functional tests of generalizable operations within their supported
grammar, not measurements of unrestricted response generation. The external
IFEval workflow measures the full 541 prompts independently; no increase is
claimed until observed.

## Constraint-aware and contextual composition revision

The successor adds independently bound candidate identities, dimensional
comparison, hard feasibility bounds followed by preference comparison,
partial session-property recall, statement focus and explicit ASCII output
case. Local WEB=1 C17: 744 dialogue turns (626 + 118) and the three native
contract suites passed, plus HTTP loopback and privacy controls. The
metamorphic tests vary names, criteria, thresholds and quantities rather
than storing question answers. These tests measure functional operations;
the full IFEval workflow remains unchanged and must report the exact
external result for the new revision.
