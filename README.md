# MINIDORA-BETA — HDS-Driven Execution Engine

**Active development: [new C BETA](c-beta/README.md) — modular C17 natural-language chat AI, without neural networks or external LLMs. GPT-4-level quality is the target, not an established result.**

[English entry and quick start](README.en.md)

### Latest verified C BETA build

Implementation commit [`7ae66de`](https://github.com/gatchimuchio/MINIDORA-BETA/commit/7ae66de0353912be2f5dc630f7961827db0593fd) integrates [goal-driven dependency composition and independent named draft ownership](c-beta/README.md#goal-driven-content-planning-and-independent-named-drafts). The existing signed inference graph supports backward planning of conjunctive conditions and alternatives, proposed routes and verification checklists; conflicting and missing conditions remain explicit. Named session documents retain independent version snapshots and accepted revisions. The [system completion ledger](c-beta/SYSTEM_COMPLETION.md) tracks open functional gaps; unrestricted natural-language generation and product readiness are not claimed.

- [Download native Windows portable build](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51227575101/artifacts/17617793256) (GitHub sign-in may be required).
- [Linux/Windows native and leak-enabled CI](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51227574811): 956 dialogue turns (40 added); all jobs passed, including the intentional leak control.
- [Native WebRun](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51227575101): real general-index HTTPS on Linux and Windows, plus multi-source HTTP loopback. The initial Linux general-index request returned HTTP 202; automatic fallback and Windows HTTPS passed. Re-running only the failed job subsequently passed.
- The development goal is useful free natural-language conversation and document creation, not LLM replication or an aggregate benchmark score. [IFEval](c-beta/EVALUATION.md) remains a historical/optional diagnostic on manual dispatch only. No new IFEval run was performed for this revision. [Code-checked CoQA, Multi-IF and COLLIE observations](c-beta/BENCHMARKS.md#independent-code-checked-observations--2026-12-23-jst) record 23,510 original input turns on the earlier measured implementation, using public reference data and checkers without an LLM judge. Historical LLM-judged observations remain separate; scores are not development gates.

**Independent implementations**

| Implementation | Version and entry point |
|---|---|
| New C BETA · under development | [C port source and progress](c-beta/README.md) · Python Beta 1 at the exact nano-dora dependency commit `fe5822de63644bdaea9208a98046f71684dffae2`. P01–P17 partial Python port, packaged decision library and executable modular C text dialogue with open-vocabulary conversational meaning composition, context-bound corrections and conditional inference, semantic frames, discourse references, supplied-premise unary and relational reasoning, finite state planning, fictional narrative generation, scoped passage reading, bounded bilingual realization, morphology, event graph, evidence-based explanation, draft composition, document request planning, independent output-contract verification and source reconstruction, knowledge, memory, calculations and standard HTTPS retrieval with source-relation extraction; [historical IFEval diagnostics](c-beta/EVALUATION.md) are optional and not a product acceptance criterion. |
| Rust BETA · frozen 2026-11-29 JST | [rust-beta-freeze-2026-11-29](https://github.com/gatchimuchio/MINIDORA-BETA/tree/rust-beta-freeze-2026-11-29) · workspace `0.7.0-alpha.11` · [Windows and Linux quickstart](rust/README.md#launch-the-frozen-rust-snapshot) |
| Python Beta 1 · original frozen distribution | `minidora-notnn==0.6.0b1` · [install and run](#install-and-run) · [release manifest](RELEASE_MANIFEST.json) |
| Legacy C17 BETA · frozen 2026-12-21 JST | [Fixed implementation snapshot](https://github.com/gatchimuchio/MINIDORA-BETA/tree/cc40186146366d5724699817dda61dc4a0a582ab/c) · [legacy C17 documentation](c/README.md) |

The owner froze the legacy C17 construction on 2026-12-21 JST with incomplete stages and no overall beta acceptance. The existing `c/` tree is retained without implementation changes; its fixed recovery point is `cc40186146366d5724699817dda61dc4a0a582ab`. The successor uses a separate `c-beta/` path and does not inherit the legacy C17 acceptance status.

Rust uses its Cargo workspace in `rust/` and an independent durable store. The Python package uses `src/` and its own runtime and dependencies. Each keeps its own source, interfaces, history and artifacts.

The earlier implementations were general-purpose **execution engines organized around HDS-driven input, core execution, and output**. The active C BETA has a different product boundary: a general-purpose natural-language text chat AI. Its HDS decision engine is an internal module, and the language, memory, knowledge and WebRun modules serve the conversational response rather than independent product requirements.

The Python Beta 1 distribution was derived from the public implementation of [NOTNN-LLM-MINIDORA](https://github.com/gatchimuchio/NOTNN-LLM-MINIDORA), pinned to upstream commit [`9307d7e`](https://github.com/gatchimuchio/NOTNN-LLM-MINIDORA/commit/9307d7e2b1799750ecef1957d85128fcbe403d02). **The implementation and public API names remain Japanese by design.** The documentation is provided in English for international reviewers.

> **Scope:** "General-purpose engine" describes the architecture and intended reuse; it is **not** an experimentally established claim of AGI, universal language understanding, or performance parity with any LLM. English documentation does **not** establish English-language input quality.

## Read this first

| If you want to… | Read |
|---|---|
| Build and run the active C BETA | [C17 quickstart](c-beta/README.md#run) · [Evaluation](c-beta/EVALUATION.md) · [English entry](README.en.md) |
| Start the frozen Rust build | [Windows and Linux quickstart](rust/README.md#launch-the-frozen-rust-snapshot) · [日本語の Windows 手順](#windows-で-rust-版を起動) · [Native API](rust/README.md#標準api) |
| Install the original Python Beta 1 | [Python installation and examples](#install-and-run) |
| Explore the **R2 logical successor design, rejected R1 audit and remaining source/evidence gates** | [Whole-system redesign register](docs/redesign/README.md) |
| Read the Rust freeze record and earlier construction documents | [Development history](開発正本履歴.md), [v6.3 requirements, design, schedule and orders](rust/audit/construction/MB-BUILD-20261129-V6-3-STANDARD/README.md), and [AGENTS](AGENTS.md) |
| Understand the engine without reading Japanese | [English onboarding guide](docs/ENGLISH_ONBOARDING.md) |
| See the public interface and Japanese-to-English API glossary | [API and terminology guide](docs/API_GUIDE.md) |
| Find the Python Beta 1 acceptance evidence | [Dated Python Beta 1 results](BETA_READINESS.md) |
| Understand the immutable beta distribution vs. later documentation | [Repository lock](REPOSITORY_LOCK.md) and [Documentation revision](DOCS_REVISION.md) |
| Contribute without altering the baseline | [Contributing](CONTRIBUTING.md) and [Agent instructions](AGENTS.md) |
| Review publication and licensing restrictions | [Publication boundary](PUBLICATION_BOUNDARY.md), [LICENSE](LICENSE), [NOTICE](NOTICE) |

## Windows で Rust 版を起動

Rustup、MSVC向けC++ビルドツール、Windows SDKを用意してください。このソースの `rust/rust-toolchain.toml` はRust 1.99.1を指定し、`rust/Cargo.lock` は依存を固定しています。初回はツールチェーンと依存の取得やビルドに時間がかかります。

[固定タグ](https://github.com/gatchimuchio/MINIDORA-BETA/tree/rust-beta-freeze-2026-11-29)のソースを取得し、そのルートをPowerShellで開きます。次のコマンドで起動できます。ローカル会話に外部AIのAPIキーは不要です。

```powershell
.\start-minidora.cmd
```

`>` が表示されたら `こんにちは` と入力できます。既定の保存先は `rust/.data/standard-beta` です。保存先や会話を指定する場合は、次のように起動します。

```powershell
.\start-minidora.cmd --db "C:\MINIDORA Work\State" --actor "local-user" --case "作業メモ"
```

既存のUTF-8資料を読むには、対話内で `/attach "C:\MINIDORA Work\資料.txt"` のパスを実際のファイルに置き換え、次の発話で「添付資料を出典付きで要約して」と入力します。`/exit` で終了し、同じ保存先・利用者・会話IDで起動すると続きから再開できます。

## R2 logical design and separate Rust construction

Rust BETA is frozen at the implementation state of [1b843fa](https://github.com/gatchimuchio/MINIDORA-BETA/commit/1b843fa6bb6fabcc63e1f3fa34fd7a66d0a5880f) with a documentation-only freeze commit. The [v6.3 construction plan](rust/audit/construction/MB-BUILD-20261129-V6-3-STANDARD/README.md) is retained as history. Work ended with P20–P60 incomplete, including general bilingual dialogue, consolidation of the remaining input paths, the full user handoff and the Hugging Face Space.

The historical [R2 logical redesign](docs/redesign/01_SYSTEM_SPECIFICATION.md) followed rejection of the earlier R1 architecture review and was later used by the D2/D3-C construction contract. Its 93 obligations, inherited source census and accumulated evidence remain available as **dated design and audit history**, with no retroactive deletion or transfer of old acceptance to the new Rust beta. The frozen Python `0.6.0b1` distribution and its scoped acceptance record remain a distinct, unchanged artifact.

- [Unified engine specification R2](docs/redesign/01_SYSTEM_SPECIFICATION.md): three-machine responsibility, **OS/CPU/format-independent abstract execution semantics**, typed records, native non-neural language/relation/learning, logical durable revisions, actual rendering/effect receipts, and scope-limited deterministic replay. **Python, SQLite, JSON, model implementation and numeric resource targets are not logical necessities**.
- [Provisional capability/gap register](docs/redesign/02_CAPABILITY_REGISTER.md), [93-item machine-readable trace](docs/redesign/03_REQUIREMENT_TRACE.tsv) and [414-source file census](docs/redesign/04_SOURCE_CENSUS.tsv): planned owners, exact source identity and explicit unknown actual routes/acceptance.
- [Verification contract](docs/redesign/05_VERIFICATION_AND_EVIDENCE.md) and [historical decision record](docs/redesign/06_LINEAGE_AND_DECISIONS.md): keep observed baseline, old experiments, proposals and current results distinct.
- [R1 audit correction ledger](docs/redesign/07_R1_AUDIT_CLOSURE.md) and [test-file census](docs/redesign/09_TEST_CENSUS.tsv): 22 named findings with correction/evidence separation and 359 upstream/147 beta test path identities.

**R2 remains a logical design contract**, not by itself a change to the frozen `0.6.0b1` runtime or a claim that every listed ability is implemented or accepted. The Rust snapshot preserves its own limited implementation evidence and has a separate version and Git tag. The original NOTNN-LLM-MINIDORA repository is used as read-only source evidence and is not changed by this work.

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
