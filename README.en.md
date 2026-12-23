# MINIDORA-BETA English documentation

## Start here: new C BETA

The active implementation is [**`c-beta/` — modular, code-based C17 chat AI**](c-beta/README.md). It repackages the partially ported Python Beta 1 HDS decision engine and connects language, reasoning, memory, knowledge, generation and standard web retrieval modules. The natural-language chat runtime uses no neural network, pretrained model, external LLM or Python runtime. GPT-4-level text dialogue is the development target, **not an achieved result**.

- [Build, run and module boundaries](c-beta/README.md#run)
- [Decision port and verification ledger](c-beta/PORT_LEDGER.md)
- [Historical, optional IFEval diagnostics](c-beta/EVALUATION.md)
- [Linux, Windows and sanitizer CI](.github/workflows/minidora-c-beta-ci.yml)
- [Optional IFEval workflow (manual dispatch)](.github/workflows/minidora-c-beta-ifeval.yml)

### Latest verified C BETA development build

Implementation commit [`8f81228`](https://github.com/gatchimuchio/MINIDORA-BETA/commit/8f812284d01f2dcd1484fa13f9acfd523ffb5cc7) extends local polar and measurement coordinates, independent source matrices and persistent response controls with source-local semantic coordinate extraction, entity and question continuity, nominal relationship forms, and interrogative role binding while retaining the [Japanese canonical meaning coordinates](c-beta/JAPANESE_BASIS.md), original source text and legacy bilingual fact/memory contracts. The [system completion ledger](c-beta/SYSTEM_COMPLETION.md) tracks remaining domains; unrestricted natural-language generation and complete Japanese semantic unification are not established.

- [Download native Windows portable build](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51440760552/artifacts/17708936745) (GitHub sign-in may be required).
- [Linux/Windows native and leak-enabled CI](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51440760609): 2,052 dialogue turns and canonical-key/legacy-TSV assertions; all jobs passed.
- [Native WebRun](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51440760552): all jobs passed, including general index and local Windows WebRun.
- [Current code-checked benchmark results](c-beta/BENCHMARKS.md#follow-up--local-polar-and-measurement-coordinates-with-persistent-format-controls-2026-12-24-jst): 23,510 inputs; CoQA EM 1.9%, F1 2.9%, Multi-IF pooled average 17.8196%, COLLIE **100%** (2,080/2,080). All prior main group scores retained or increased. [Fixed official oracle CI](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51440882884). CoQA and Multi-IF targets remain substantially unmet.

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
