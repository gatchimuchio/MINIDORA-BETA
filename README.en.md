# MINIDORA-BETA English documentation

## Start here: new C BETA

The active implementation is [**`c-beta/` — modular, code-based C17 chat AI**](c-beta/README.md). It repackages the partially ported Python Beta 1 HDS decision engine and connects language, reasoning, memory, knowledge, generation and standard web retrieval modules. The natural-language chat runtime uses no neural network, pretrained model, external LLM or Python runtime. GPT-4-level text dialogue is the development target, **not an achieved result**.

- [Build, run and module boundaries](c-beta/README.md#run)
- [Decision port and verification ledger](c-beta/PORT_LEDGER.md)
- [Historical, optional IFEval diagnostics](c-beta/EVALUATION.md)
- [Linux, Windows and sanitizer CI](.github/workflows/minidora-c-beta-ci.yml)
- [Optional IFEval workflow (manual dispatch)](.github/workflows/minidora-c-beta-ifeval.yml)

### Latest verified C BETA development build

Implementation [6984be0](https://github.com/gatchimuchio/MINIDORA-BETA/commit/6984be068a9fd5aa10fb154902a2de4f0182c6d1) adds source-internal identity resolution, spatial and containment relations, source-supported semantic polarity and exact numeric equality providers. Existing HDS decision machinery remains unchanged.

- Native [Linux/Windows/sanitizer](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51863745550), [actual WebRun](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51863745488), and [unchanged official oracles](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51863745507) passed; 2,279 dialogue turns and 190 cumulative independent module checks passed locally.
- [Download native Windows portable build](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51863745488/artifacts/17878528742).
- [Aggregate evidence](c-beta/evidence/oracle-observation-20261226-relational-reading/aggregate.json): CoQA EM **3.8050% → 3.8551%**, F1 **5.5032% → 5.5533%** (rounded 3.9%/5.6%); eight changed predictions, four scores improved, zero decreased and zero previously resolved answer changes. Multi-IF **21.3174%** and COLLIE **100%** (2,080/2,080) unchanged across aggregate groups. All 23,510 inputs returned. The remaining CoQA capability gap is substantial.
- [Japanese canonical meaning coordinates](c-beta/JAPANESE_BASIS.md) and [system completion ledger](c-beta/SYSTEM_COMPLETION.md). BETA_COMPLETE=false.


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
