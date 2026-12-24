# MINIDORA-BETA — HDS-Driven Execution Engine

**Active development: [new C BETA](c-beta/README.md) — modular C17 natural-language chat AI, without neural networks or external LLMs. GPT-4-level quality is the target, not an established result.**

[English entry and quick start](README.en.md)

### Latest verified C BETA development build

Implementation [f042a76](https://github.com/gatchimuchio/MINIDORA-BETA/commit/f042a76d22dae3177afd7074dc31a52f6e69ed58) composes supplementary source-local quotation attribution, adverb and adjunct grammar, contractions, list arguments, completion events, adopted-object reference, subject-controlled temporal matrices, finite-boundary recovery, semantic and auxiliary roles with supplementary graphs, and explicit output assurance and paired ending controls. Markdown illustration bodies are separated from requested content; independently stated terminal boundary operators preserve literal punctuation. Supplemental frames are never transplanted as canonical cursor indices. The HDS decision core, official checkers and frozen implementations remain unchanged.

- Native 2,258 dialogue turns and independent grammar assertions passed locally; [Linux/Windows/sanitizer](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51504673822), [actual WebRun](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51504673854), and [fixed official oracles](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51504718759) passed.
- [Download native Windows portable build](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51504673854/artifacts/17734919737) (GitHub sign-in may be required).
- [Aggregate evidence](c-beta/evidence/oracle-observation-20261224-paired-boundary/aggregate.json): CoQA official EM 2.2%, F1 3.2% (unrounded EM 2.185895026932231%, F1 **3.2153329869007923%**, previously 3.206981907523783%; 3 changed predictions, 1 improved and 0 regressed). Multi-IF pooled **21.266047276713447%**, previously 21.249076714553798%; all language/turn aggregate groups nondecreasing. COLLIE **100%** (2,080/2,080). All 23,510 turns returned. CoQA and Multi-IF targets remain substantially unmet; BETA_COMPLETE=false.
- [Japanese canonical meaning coordinates](c-beta/JAPANESE_BASIS.md) and [system completion ledger](c-beta/SYSTEM_COMPLETION.md).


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
