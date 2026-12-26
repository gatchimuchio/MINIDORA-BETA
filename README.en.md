# MINIDORA-BETA English documentation

## Start here: new C BETA

The active implementation is [**`c-beta/` — modular, code-based C17 chat AI**](c-beta/README.md). It repackages the partially ported Python Beta 1 HDS decision engine and connects language, reasoning, memory, knowledge, generation and standard web retrieval modules. The natural-language chat runtime uses no neural network, pretrained model, external LLM or Python runtime. GPT-4-level text dialogue is the development target, **not an achieved result**.

- [Build, run and module boundaries](c-beta/README.md#run)
- [Decision port and verification ledger](c-beta/PORT_LEDGER.md)
- [Historical, optional IFEval diagnostics](c-beta/EVALUATION.md)
- [Linux, Windows and sanitizer CI](.github/workflows/minidora-c-beta-ci.yml)
- [Optional IFEval workflow (manual dispatch)](.github/workflows/minidora-c-beta-ifeval.yml)

### Latest verified C BETA development build

Implementation [30cd51d](https://github.com/gatchimuchio/MINIDORA-BETA/commit/30cd51d12cac551ebeed3ba79c56b8f03f1fc0ce) adds independent reference alignment, semantic entailment, nominal-relation extraction, and a provider registry (1,065 C17 source lines). Existing HDS decision machinery remains unchanged.

- Native [Linux/Windows/sanitizer](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51868286795), [actual WebRun](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51868286759), and [unchanged official oracles](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51868286859) passed; all 2,279 existing dialogue turns and independent module checks passed.
- [Aggregate evidence](c-beta/evidence/oracle-observation-20261226-reference-entailment/aggregate.json): CoQA EM **6.5921%**, F1 **9.2149%**, up from 6.5671% and 9.1785%; 8 changed predictions, 3 improved, 0 decreased, 1 previously resolved answer text changed without score decrease. Internal closure 1,478 → 1,485 of 7,983 turns. Multi-IF **21.3174%** and COLLIE **100%** (2,080/2,080) unchanged across aggregate groups; all 23,510 inputs returned. [Previous expansion](c-beta/evidence/oracle-observation-20261226-chain-reading/aggregate.json). Capability extension remains active.
- [Japanese canonical meaning coordinates](c-beta/JAPANESE_BASIS.md) and [system completion ledger](c-beta/SYSTEM_COMPLETION.md). BETA_COMPLETE=false.

### Measured development candidate (not yet promoted to main)

[ec76d4b](https://github.com/gatchimuchio/MINIDORA-BETA/commit/ec76d4bcc5088771cc65d3274ae3860795fa9979) adds six independent semantic modules (1,674 source lines) for clause-wide retrieval, proposition and verb frames, discourse reformulation, reported content, and request-form projection. Existing 2,279 E2E turns and 192 new independent and public-entry fixtures passed. [Native CI](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51871149361), [live WebRun](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51871149386), and [official oracle](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51871149362) passed. [Aggregate evidence](c-beta/evidence/oracle-observation-20261226-broad-semantic/aggregate.json): CoQA EM **6.9617%**, F1 **9.7774%**, internal closure **1,640/7,983**, up from 6.5921%, 9.2149%, 1,485 respectively. All five populated domains improved; 71 turns improved, 22 decreased, and 16 previously resolved answer texts changed. The aggregate does not distinguish whether those 22 decreases include a previously resolved answer. The implementation is therefore retained as a development candidate while preservation is verified; it is not advertised as the current main build. Multi-IF **21.3174%** and COLLIE **100%** unchanged, all 23,510 inputs returned.


### Quick start (Linux, local PC with network access)

```sh
make -C c-beta
cd c-beta
./build/minidora-chat --trace
```

Use `--offline` to disable network requests. For Windows (MSVC and CMake) see the [native local-PC build instructions](c-beta/README.md#local-pc-build-and-webrun). The [ordinary conversation module](c-beta/README.md#ordinary-conversation) handles explicit discourse relationships and context-dependent responses, not just knowledge queries. Its language coverage remains limited.

## Preserved historical implementations

- **Legacy C17 BETA** — [frozen source and documentation](https://github.com/gatchimuchio/MINIDORA-BETA/tree/cc40186146366d5724699817dda61dc4a0a582ab/c). Frozen 2026-12-21 JST; not the active C successor.
- **Rust BETA** — [frozen build, Windows and Linux quickstart, and known limits](rust/README.md#launch-the-frozen-rust-snapshot).
- **Python Beta 1** — [installation](README.md#install-and-run), [English onboarding](docs/ENGLISH_ONBOARDING.md), [Python API](docs/API_GUIDE.md), and [original distribution](RELEASE_MANIFEST.json).

The frozen implementations retain their own separate acceptance records. See the [repository overview](README.md).
