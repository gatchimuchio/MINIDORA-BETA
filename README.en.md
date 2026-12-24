# MINIDORA-BETA English documentation

## Start here: new C BETA

The active implementation is [**`c-beta/` — modular, code-based C17 chat AI**](c-beta/README.md). It repackages the partially ported Python Beta 1 HDS decision engine and connects language, reasoning, memory, knowledge, generation and standard web retrieval modules. The natural-language chat runtime uses no neural network, pretrained model, external LLM or Python runtime. GPT-4-level text dialogue is the development target, **not an achieved result**.

- [Build, run and module boundaries](c-beta/README.md#run)
- [Decision port and verification ledger](c-beta/PORT_LEDGER.md)
- [Historical, optional IFEval diagnostics](c-beta/EVALUATION.md)
- [Linux, Windows and sanitizer CI](.github/workflows/minidora-c-beta-ci.yml)
- [Optional IFEval workflow (manual dispatch)](.github/workflows/minidora-c-beta-ifeval.yml)

### Latest verified C BETA development build

Implementation [a48c88f](https://github.com/gatchimuchio/MINIDORA-BETA/commit/a48c88fd46783726cc5578fa2c8d15dbbedb82c5) adds explicit temporal event-role projection, count-question ellipsis, source-local nominal and pronominal chains including nonhuman/plural subjects and negation, and multilingual literal placement, numbered sections, title wrappers, layout illustrations and verbatim request reproduction. The HDS decision core, official checkers and frozen implementations remain unchanged.

- Native 2,218 dialogue turns passed locally; [Linux/Windows/sanitizer](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51495625890), [actual WebRun](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51495625846), and [fixed official oracles](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51495635944) all passed.
- [Download native Windows portable build](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51495625846/artifacts/17730987071) (GitHub sign-in may be required).
- [Aggregate evidence](c-beta/evidence/oracle-observation-20261224-multilingual-format/aggregate.json): CoQA EM 2.2%, F1 3.2% (unrounded 2.173368407866717%, 3.1944552884582684%; identical predictions); Multi-IF pooled **20.763621673410043% → 21.061849974060003%**; COLLIE **100%** (2,080/2,080). All 23,510 turns returned. No aggregate score group declined. CoQA and Multi-IF targets remain substantially unmet; BETA_COMPLETE=false.
- [Japanese canonical meaning coordinates](c-beta/JAPANESE_BASIS.md) and [system completion ledger](c-beta/SYSTEM_COMPLETION.md).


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
