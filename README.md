# MINIDORA-BETA — HDS-Driven Execution Engine

**Active development: [new C BETA](c-beta/README.md) — modular C17 natural-language chat AI, without neural networks or external LLMs. GPT-4-level quality is the target, not an established result.**

[English entry and quick start](README.en.md)

### Latest verified C BETA development build

Implementation [30cd51d](https://github.com/gatchimuchio/MINIDORA-BETA/commit/30cd51d12cac551ebeed3ba79c56b8f03f1fc0ce) adds independent reference alignment, semantic entailment, nominal-relation extraction, and a provider registry (1,065 C17 source lines). Existing HDS decision machinery remains unchanged.

- Native [Linux/Windows/sanitizer](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51868286795), [actual WebRun](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51868286759), and [unchanged official oracles](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51868286859) passed; all 2,279 existing dialogue turns and independent module checks passed.
- [Aggregate evidence](c-beta/evidence/oracle-observation-20261226-reference-entailment/aggregate.json): CoQA EM **6.5921%**, F1 **9.2149%**, up from 6.5671% and 9.1785%; 8 changed predictions, 3 improved, 0 decreased, 1 previously resolved answer text changed without score decrease. Internal closure 1,478 → 1,485 of 7,983 turns. Multi-IF **21.3174%** and COLLIE **100%** (2,080/2,080) unchanged across aggregate groups; all 23,510 inputs returned. [Previous expansion](c-beta/evidence/oracle-observation-20261226-chain-reading/aggregate.json). Capability extension remains active.
- [Japanese canonical meaning coordinates](c-beta/JAPANESE_BASIS.md) and [system completion ledger](c-beta/SYSTEM_COMPLETION.md). BETA_COMPLETE=false.

### Measured development candidate (not yet promoted to main)

[ec76d4b](https://github.com/gatchimuchio/MINIDORA-BETA/commit/ec76d4bcc5088771cc65d3274ae3860795fa9979) adds six independent semantic modules (1,674 source lines) for clause-wide retrieval, proposition and verb frames, discourse reformulation, reported content, and request-form projection. Existing 2,279 E2E turns and 192 new independent and public-entry fixtures passed. [Native CI](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51871149361), [live WebRun](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51871149386), and [official oracle](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51871149362) passed. [Aggregate evidence](c-beta/evidence/oracle-observation-20261226-broad-semantic/aggregate.json): CoQA EM **6.9617%**, F1 **9.7774%**, internal closure **1,640/7,983**, up from 6.5921%, 9.2149%, 1,485 respectively. All five populated domains improved; 71 turns improved, 22 decreased, and 16 previously resolved answer texts changed. The aggregate does not distinguish whether those 22 decreases include a previously resolved answer. The implementation is therefore retained as a development candidate while preservation is verified; it is not advertised as the current main build. Multi-IF **21.3174%** and COLLIE **100%** unchanged, all 23,510 inputs returned.


The subsequent fixed-oracle candidate [00a81f4](https://github.com/gatchimuchio/MINIDORA-BETA/commit/00a81f488263fa74a2f9c4e95ac5d1de89fee9e7) reached CoQA EM **6.9742%**, F1 **9.8594%**, internal resolution **1,657/7,983** ([official run](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51873236116)). Compared with the main product, 84 turns improved and 22 decreased, including 12 formerly resolved score decreases and 15 formerly resolved turns lost; it is not promoted to main. [Native CI](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51873236190) and [live WebRun](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51873236166) passed.

[cd9258a](https://github.com/gatchimuchio/MINIDORA-BETA/commit/cd9258aecf29baffe37fb11554fcdf9295d6cfef) extends this candidate with 18 C reading/inference modules (4,332 C source lines) and 688 independent/public-entry fixtures: event roles, nominal/relative relations, structured records, enumeration, discourse scope and continuity, speech attribution, finite assertions, conditional/quantified inference, comparatives, quantities, calendar and state transitions. Local C17 Make tests, including the existing suite, passed; decision engine unchanged. [Native CI](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51889110043), [live WebRun](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51889109993), and [fixed oracle](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51889110065) have been started. Native CI and live WebRun succeeded; Multi-IF **21.3174%** and COLLIE **100%** remained unchanged. CoQA EM **6.9836%**, F1 **9.8727%**, 87 score improvements and 23 decreases relative to fixed main. No product promotion is asserted.

[707feae](https://github.com/gatchimuchio/MINIDORA-BETA/commit/707feae2165b19b9f3bc9048b070366df4cd2eef) adds four more independent operators: compound entity binding, clause continuity, typed causal links and manner/method extraction (22 modules, 5,518 C source lines and 861 new independently derived and ordinary-entry fixture cases cumulatively for these two candidates). The complete local C17 test suite passed. [Native CI](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51889865230), [live WebRun](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51889865365) and [fixed oracle](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51889865304) passed. CoQA EM **6.9836%**, F1 **9.8841%**, internal resolution **1,668/7,983**; 89 improved, 24 decreased (12 formerly resolved score decreases and 15 formerly resolved turns lost). Multi-IF **21.3174%** and COLLIE **100%** remained unchanged. The verified main product remains unchanged.

[b8b8649](https://github.com/gatchimuchio/MINIDORA-BETA/commit/b8b86498f23bc4d8682da49ef7df37fe5e321020) adds 19 independent C17 translation units (2,566 C lines plus 666 header lines) and 547 additional synthetic fixtures: polarity, participant and context binding, WH extraction, class/quantified logic and reversible source/query recovery. All new and existing local Make tests passed; decision engine unchanged. [Native CI](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51893819467), [live WebRun](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51893819446) and [official oracle](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51893819408) completed: Linux and Windows passed, live WebRun passed, and official oracle completed; the sanitizer build stopped at a compiler warning, corrected and verified in candidate 11. CoQA EM **7.0462%**, F1 **9.9692%**, internal resolution **1,690/7,983**; 98 score improvements, 24 decreases, including 12 previously resolved score decreases and 15 previously resolved turns lost. Multi-IF **21.3174%**, COLLIE **100%**. No product promotion.

[fddb744](https://github.com/gatchimuchio/MINIDORA-BETA/commit/fddb744ef3d44ba4b0fde936dab36ec623c31814) adds 23 more independent C17 reading modules (2,517 C source lines plus 56 header lines), 635 independent fixtures plus 18 public-entry fixtures, and fixes the candidate 10 sanitizer warning. Existing and added local tests, [Linux/Windows/sanitizer CI](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51895083236) and [actual WebRun](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51895083192) passed. [Official oracle](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51895083213): Multi-IF **21.3174%**, COLLIE **100%**; CoQA EM **7.0587%**, F1 **9.9817%**; internal resolution **1,691/7,983**; 99 improved, 24 decreased, including 12 previously resolved score decreases and 15 previously resolved turns lost. The current main product remains unchanged.

[6c9f3e1](https://github.com/gatchimuchio/MINIDORA-BETA/commit/6c9f3e17ca07cec908abb45175ad08df1883b5e2) adds nine independent reading capabilities (892 C source lines): quantitative intervals and unit conversion, frequency, spatial relation, classification, aggregate transaction quantities, causal chains, historical events, event continuity and transfer roles. The existing main passage-reading lane and its independent reference and decision sessions are preserved as a separate route; the extension supplies unresolved answers or source-scope/grammar-role corrections supported by the text. 190 direct synthetic fixtures and 23 preservation-route assertions passed, as did the complete local Make test suite. Candidate 10–12 cumulatively add 51 capability modules and 1,413 additional test cases/assertions. The decision implementation and fixed official scoring remain unchanged. [Native CI](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51896094992), [live WebRun](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51896095049), and [official oracle](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51896095032) completed: Linux, Windows, actual WebRun and official oracle passed. CoQA EM **7.0713%**, F1 **9.9943%**; internal resolution **1,692/7,983**, 99 improved, 23 decreased, including 11 previously resolved score decreases and 14 previously resolved turns lost. Multi-IF **21.3174%**, COLLIE **100%**. The sanitizer exposed a source-span lifetime defect, fixed in candidate 13. No product promotion.

[d229c4a](https://github.com/gatchimuchio/MINIDORA-BETA/commit/d229c4a100d4d348440a8323bd4ec77b62767580) adds another 20 independent reading capabilities and three supporting scope, source-view and dispatch units (2,267 C lines, 423 additional synthetic and ordinary-entry fixture cases): proposition alignment, existence, contrast, privation, noun/event questions, bounded discourse reference, parallel events, quotation, and source coordination/subordination/apposition. All local standard tests passed; one earlier unresolved-answer fixture was updated to the now source-proven lexical equivalence of “bought” and “purchase”. The original decision implementation and official scorer are unchanged. [Linux/Windows/sanitizer CI](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51950075300) and [actual WebRun](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51950075314) passed. [Official oracle](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51950075298) completed: CoQA EM **7.0838%**, F1 **10.0068%**, internal resolution **1,693/7,983**; 100 improved and 23 decreased, including 11 previously resolved score decreases and 14 previously resolved turns lost. A distinct local GCC sanitizer configuration exposed an aggregate-return quantity comparison discrepancy; the correction passed the entire local sanitizer suite and was included in candidate 14. Candidate code is not promoted until the individual non-regression gate passes.

[7348cad](https://github.com/gatchimuchio/MINIDORA-BETA/commit/7348cadf74f5487cd368025ec70e6f10b7a8796b) adds 19 capability modules and a dispatch unit (2,598 new C source lines, 323 header lines), 426 independent and ordinary-entry test cases: universal predicates, place containment, kinship, inverse roles, event continuity, seven WH extractors (attribute, reduced participle, duration, quantity, cause, calendar and class), five source-local reference operators (typed pronouns, possession, definite identity, auxiliary ellipsis and quote attribution), embedded questions and a source-proved role correction. All local tests, [Linux/Windows/sanitizer CI](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51951778156), [actual WebRun](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51951778162) passed. One earlier unresolved-answer fixture now expects the uniquely typed inanimate antecedent of “It crumbled” in the apprentice/chair passage. [Official oracle](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51951778121) completed: CoQA EM **7.0838%**, F1 **10.0068%**, unchanged from candidate 13; 100 improved and 23 decreased versus main. No product promotion.

[31a52e0](https://github.com/gatchimuchio/MINIDORA-BETA/commit/31a52e0a9bd005d4d3b77fbc28f8caf49b877704) adds three independently source-bound reading capabilities (261 new C lines): conjunctive question-role answers for one source event, explicit set cardinality, and same-type quantity differences. It also distinguishes event initiation from a completed result and stops derived family/location relations on contradictions or cycles. 58 new assertions/fixtures (9 polarity controls, 31 count/difference, 12 conjunctive and 6 public-entry) and the entire local Make suite, including 2,279 ordinary dialogue turns, passed. The decision implementation and official scorer remain unchanged. [Official oracle](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51952584591), [native CI](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51952584583) and [actual WebRun](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51952584617) completed successfully. CoQA EM **7.0838%**, F1 **10.0068%**, unchanged from candidate 13; 100 improved and 23 decreased, including 11 formerly resolved decreases and 14 lost. Product promotion remains blocked by individual non-regression.


[b3faa1e](https://github.com/gatchimuchio/MINIDORA-BETA/commit/b3faa1e5985c814dfa529654edaaece72a047bb7) starts capability reconstruction on a shared source-local meaning representation: DocGraph, ReadIndex and EventGraph; 13 semantic roles, premise/source proof, polarity, modality, time, property/ownership, context binding and relation composition. [Static inventory](https://github.com/gatchimuchio/MINIDORA-BETA/tree/b3faa1e5985c814dfa529654edaaece72a047bb7/c-beta/evidence/meaning-coordinate-inventory-20261226): 222 C files observed; 161 older reading files not yet directly migrated. **349 new structural/integration assertions**, the full local Make suite and 2,279 existing dialogue turns passed from the exact snapshot. Ten decision source/header blobs are identical to main. [Native CI](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51960137322), [live WebRun](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51960137202) passed (Linux, Windows, sanitizer and actual WebRun). [Fixed official oracle](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51960137246): Multi-IF **21.3174%**, COLLIE **100%**; CoQA EM **7.0838%**, F1 **10.0068%**, internal resolution **1,693/7,983**; unchanged from candidate 13. 100 improved, 23 decreased, 11 previously resolved decreases and 14 formerly resolved turns lost versus main. Existing compatibility routes remain; full migration and new official improvement are not established. No product promotion.


[2b12412](https://github.com/gatchimuchio/MINIDORA-BETA/commit/2b1241264b6e4e73085bb2d520fd891e0e143ce3) further migrates the existing causal, quantity, comparison, logical-quantifier, finite-set and reported-content operators to the shared meaning graph; compatibility-preserved turns also receive shared observation and agreement/disagreement/unobserved accounting. Across candidates 16–17: 4,112 added C source lines, **652** added structural/integration assertions, all passed together with the existing 2,279 dialogue turns and full local Make suite. [Native CI](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51961443952), [actual WebRun](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51961443978) passed (Linux, Windows, sanitizer and actual WebRun). [Official oracle](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51961444057) completed: CoQA EM **7.0838%**, F1 **10.0068%**, internal resolution **1,693/7,983**; 100 improved, 23 decreased, 11 previously resolved decreases and 14 formerly resolved turns lost versus main. Multi-IF **21.3174%**, COLLIE **100%**. No official score increase since candidate 13. Decision sources and official oracle remain unchanged. [Reconstruction progress](https://github.com/gatchimuchio/MINIDORA-BETA/blob/2b1241264b6e4e73085bb2d520fd891e0e143ce3/c-beta/evidence/meaning-coordinate-inventory-20261226/RECONSTRUCTION_PROGRESS.md). Remaining compatibility modules are not considered fully migrated. No product promotion.

[18d9b29](https://github.com/gatchimuchio/MINIDORA-BETA/commit/18d9b2928135a84716f59be7ba299f6eb9a313df) reconstructs adopted event context, source-positioned clause views, condition/temporal/recurrence operators, dialogue attribution and structured records, finite collection/compound questions, and complete embedded question projections. 23 modified C source files, 1,656 added C source lines (197 removed), **373 added structural and ordinary-entry assertions passed**, together with the full local Make suite and **2,279** existing dialogue turns. [Native CI](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51977598824), [actual WebRun](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51977598840) and [fixed official oracle](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51977598823) passed. Official CoQA **EM 7.0838%, F1 10.0068%**, unchanged from candidates 13–17; 100 improved and 23 regressed turns against the accepted main product. Multi-IF aggregate 21.3174%; COLLIE 2,080/2,080 (100%). Individual regression blocks product promotion. Decision machinery and fixed scorer unchanged. [Reconstruction progress](https://github.com/gatchimuchio/MINIDORA-BETA/blob/18d9b2928135a84716f59be7ba299f6eb9a313df/c-beta/evidence/meaning-coordinate-inventory-20261226/RECONSTRUCTION_PROGRESS.md). Main product unchanged.

**Candidate 19** ([product snapshot](https://github.com/gatchimuchio/MINIDORA-BETA/tree/82114a958c269c6edd6c8d48853cb19766bb8d49)) reconstructs source-continuous event-role binding, spatial and state change projections, lexical and request paraphrase, and explicit compound event collections. A verified ordinary-entry role error (actor mistaken for instrument) was corrected without modifying the decision machinery; unspecified singular affected-event queries are not converted to collections. 14 modified C source files, 1,473 added C source lines (59 removed), **266 added structural and ordinary-entry assertions passed**, full local Make suite and **2,279** existing dialogue turns passed. [Native CI](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51979558145), [actual WebRun](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51979558211), and [fixed official oracle](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51979558135) passed. Official CoQA **EM 7.0838%, F1 10.0068%**, unchanged from candidates 13–18; 100 improved and 23 regressed turns against accepted main. Multi-IF aggregate 21.3174%, COLLIE 2,080/2,080 (100%). Main product remains unchanged because individual regression remains. [Reconstruction progress](https://github.com/gatchimuchio/MINIDORA-BETA/blob/82114a958c269c6edd6c8d48853cb19766bb8d49/c-beta/evidence/meaning-coordinate-inventory-20261226/RECONSTRUCTION_PROGRESS.md).

**Candidate 20** ([product snapshot](https://github.com/gatchimuchio/MINIDORA-BETA/tree/9eb8875efa2f802c9aae500029b05a27c1a04df0)) expands clause identity, shared auxiliaries, participial and sequential roles, polarity and contrast proof, accepted answer history and elliptical follow-ups, and nested relational descriptions with type/identity joins. Prior ordinary-entry role errors were corrected on verified source evidence. 11 C source files changed, 1,478 C source lines added (60 removed), **523 new assertions passed**, full local Make suite and **2,279** existing dialogue turns passed. [Native CI](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51995942971) and [actual WebRun](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51995943059) passed; [fixed official oracle](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51995943006) completed: CoQA EM **7.096329700613804%**, F1 **10.019323754782931%** (7,983 turns; 101 improved, 23 regressed vs main); Multi-IF overall **21.317441519187376%**; COLLIE **2,080/2,080**. The individual regression gate prevents main product promotion. Decision machinery and fixed scorer unchanged. Main product unchanged; full capability migration and benchmark targets remain incomplete. [Reconstruction progress](https://github.com/gatchimuchio/MINIDORA-BETA/blob/9eb8875efa2f802c9aae500029b05a27c1a04df0/c-beta/evidence/meaning-coordinate-inventory-20261226/RECONSTRUCTION_PROGRESS.md).

**Candidate 21** ([product snapshot](https://github.com/gatchimuchio/MINIDORA-BETA/tree/1d08f4223c8ce674f67e1bcde54892100afed0c6)) expands typed entity identity and class constraints, WH semantic-role projection, mental-state/intent/report and nonfactive scope, quantitative ratio/comparison and multi-event calendar reasoning including exact time-unit conversion. 8 C implementation files and 1 header changed, 1,142 C source lines added (37 removed), **459 new independent assertions passed** (40 + 132 + 119 + 168). Full local Make suite, **2,279 existing dialogue turns** and source/entry checks passed. An existing infinitive-surface regression was caught and corrected before publication. [Native CI](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51997857687), [actual WebRun](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51997857656) and [fixed official oracle](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51997857712) passed. Official CoQA **EM 7.108856319679319%, F1 10.033295752971389%** (7,983 turns; 103 improved, 23 regressed vs main); Multi-IF overall **21.317441519187376%**; COLLIE **2,080/2,080**. Individual regression gate remains unmet. Fixed scorer and decision module unmodified; no main product promotion until the individual regression gate passes. [Reconstruction progress](https://github.com/gatchimuchio/MINIDORA-BETA/blob/1d08f4223c8ce674f67e1bcde54892100afed0c6/c-beta/evidence/meaning-coordinate-inventory-20261226/RECONSTRUCTION_PROGRESS.md).

**Candidate 22** ([product snapshot](https://github.com/gatchimuchio/MINIDORA-BETA/tree/d1b9b8012aeac8e899e0c7c991e5bbad49937718)) expands actual capability: directional event semantic coordinates and mutually exclusive outcomes, complete independent polar composition, source-proved multiword predicate observations, WH typed instrument, recipient and nonfinite roles, adopted entity and event context continuity, cross-sentence causal/purpose/method and multi-cause composition. 8 modified/new C implementation files, 1,897 C source lines added (89 removed), **876 new independent assertions passed** (225 semantic/polar + 191 WH + 278 context + 182 causal). Full local Make suite and **2,279 existing dialogue turns** passed. [Native CI](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/52004467429) and [actual WebRun](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/52004467472) passed. [Fixed official oracle](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/52004467387) completed with unchanged CoQA **EM 7.108856319679319%, F1 10.033295752971389%** (7,983 turns; 103 improved, 23 regressed vs main), Multi-IF overall **21.317441519187376%**, COLLIE **2,080/2,080**. The execution manifest verified candidate 22's exact product revision; this is a measured plateau, not an unobserved run. Decision module, fixed scorer and frozen systems unchanged; remaining unresolved ambiguity and benchmark performance are not complete. Main product remains unchanged pending individual regression gate. [Reconstruction progress](https://github.com/gatchimuchio/MINIDORA-BETA/blob/d1b9b8012aeac8e899e0c7c991e5bbad49937718/c-beta/evidence/meaning-coordinate-inventory-20261226/RECONSTRUCTION_PROGRESS.md).

### Broader source capability inventory

The inherited public source contains named implementations/interfaces for language processing, calculation, relations, structured documents, browser/reference acquisition, scientific capabilities, code, writing, conversation, memory, goal execution, trace and replay. **Source presence is not the same as verified availability through a general user request.** The redesign register accounts for those areas and for external speech, image, video, translation, software and tool adapters without attributing provider performance to the beta engine.

## Python Beta 1

| Machine | Public Python entry point | Owns | Does not own |
|---|---|---|---|
| **Input machine** (boiler analogy) | `HDS入力系.受理` | Accepting source text/context, one-time input interpretation, sealed input bundles | Independent learning or final adoption |
| **MINIDORA core** (turbine/generator) | `HDS駆動コア.入力実行` | Goal/state maintenance, action execution, learning state, final adoption and stopping | External presentation or implicit delivery |
| **Output machine** (transformer/transmission) | `HDS出力系.表現` and explicit delivery operations | Rendering, output validity/versioning, delivery | A second decision/learning loop |

The public beta facade, **`minidora.engine_beta.ミニドラβ実行機`**, connects these existing machines in order. It does not replace them or duplicate their decision cycles. This facade accepts **general text input**; specialized selection/relation APIs continue to exist separately.

### Install and run

Requires Python **3.11+**. The scoped acceptance evidence was gathered on **Linux/Python 3.12**.

```bash
python -m pip install .
python -X utf8 examples/controlled_smoke.py
python tools/beta_acceptance.py
```

Windows PowerShell (when `py` is installed):

```powershell
py -3.12 -m pip install .
py -3.12 -X utf8 examples/controlled_smoke.py
```

Pinned runtime dependencies: `SudachiPy==0.6.11` and `SudachiDict-core==20260723`. Existing `minidora` and `minidora-product` console commands are preserved. Cloud/search/external sending capabilities require their own explicit configuration and authorization.

### Minimal API example

The example below is a **controlled wiring test with a supplied action**, not proof that the engine autonomously solves the request or understands arbitrary English.

```python
from minidora.engine_beta import ミニドラβ実行機 as MiniDoraBeta
from minidora.HDS実行主体 import (
    HDS関数作用 as FunctionAction,
    HDS作用結果 as ActionResult,
    HDS作用状態 as ActionState,
)

action = FunctionAction(
    "demo-action",
    lambda state: ActionResult(
        ActionState.成立,
        追加状態=frozenset({"done"}),
        成果=(("result", "completed"),),
    ),
    出力状態=("done",),
)
engine = MiniDoraBeta()
result = engine.実行(
    "処理を実行",  # Japanese sample text; English input quality is not asserted.
    案件ID="case-001",
    入力ID="request-001",
    要求状態=("done",),
    追加作用=(action,),
    成果名="result",
)
print(result.駆動.終端.value)
print(result.表現.本文)
```

### Duplicate-input and delivery contract

The logical input key is `(案件ID, 入力ID, 入力版)` — case ID, input ID, input version. A beta facade instance rejects a second execution with the same key; retrieve a completed result through `結果を参照`, or explicitly increment `入力版` for a new attempt. This guarantee is **in-memory within one instance**; it does not survive process restarts. `実行()` does **not** send output to an external system.

### Preservation and verification

- **414/414 upstream public source paths preserved.** At historical beta extraction: 413 byte-identical, one modified engine source, plus two beta entry points. In the **current GitHub English-documentation tree**, `src/README.md` also differs from the upstream blob: **412 byte-identical + one modified engine file + one translated documentation file + two beta entry points**. These are distinct snapshot comparisons, not contradictory engine-change counts.
- **313 selected regression tests passed** (Linux/Python 3.12, 2026-11-03). This is not a claim that all upstream tests passed; 147 test files were included in the beta bundle.
- The original wheel build, isolated installation and controlled input → core → output smoke test passed.
- The immutable original beta ZIP and its release manifest remain historical distribution evidence. This repository's **English documentation revision changes documentation bytes**, not the underlying engine source. Rebuilding a wheel from the revised checkout can therefore yield a **different distribution hash** from the original ZIP's wheel.

Read [SOURCE_LOCK.md](SOURCE_LOCK.md), [BETA_READINESS.md](BETA_READINESS.md), [RELEASE_MANIFEST.json](RELEASE_MANIFEST.json), and [DOCS_REVISION.md](DOCS_REVISION.md) before making byte-for-byte claims.

### What Python Beta 1 does not establish

- Universal general reasoning, arbitrary-language performance, AGI, or LLM-equivalent output quality.
- A full run of the upstream public test suite or fresh GPQA/other benchmark scores.
- Cross-platform/cloud acceptance or production availability.
- Cross-process durable de-duplication, persistence, or implicit external delivery.

Historic performance records are about their **original model revision and evaluation conditions**. They are not new measurements of `0.6.0b1`.

## Language, authorship, licensing

Japanese is retained for the implementation, semantic identifiers and historical file paths. **English is the explanatory/documentation language of this repository.** See [API and terminology guide](docs/API_GUIDE.md) for readable aliases and boundaries; these are explanatory translations, not replacements for the original code contracts.

Original author: **がっちむち♂**. Software and explanatory documentation have different licenses; see [LICENSE](LICENSE), [NOTICE](NOTICE), and [CONTRIBUTING.md](CONTRIBUTING.md).

Upstream: https://github.com/gatchimuchio/NOTNN-LLM-MINIDORA
