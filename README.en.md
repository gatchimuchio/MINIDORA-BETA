# MINIDORA-BETA English documentation

## Start here: new C BETA

The active implementation is [**`c-beta/` — modular, code-based C17 chat AI**](c-beta/README.md). It repackages the partially ported Python Beta 1 HDS decision engine and connects language, reasoning, memory, knowledge, generation and standard web retrieval modules. The natural-language chat runtime uses no neural network, pretrained model, external LLM or Python runtime. GPT-4-level text dialogue is the development target, **not an achieved result**.

- [Build, run and module boundaries](c-beta/README.md#run)
- [Decision port and verification ledger](c-beta/PORT_LEDGER.md)
- [Historical, optional IFEval diagnostics](c-beta/EVALUATION.md)
- [Linux, Windows and sanitizer CI](.github/workflows/minidora-c-beta-ci.yml)
- [Optional IFEval workflow (manual dispatch)](.github/workflows/minidora-c-beta-ifeval.yml)

### Latest verified C BETA development build

Implementation commit [`cd7e15a`](https://github.com/gatchimuchio/MINIDORA-BETA/commit/cd7e15a29d536eb4ea683de48a3d65777e0adc7c) adds [compositional lexical and nested output constraints](c-beta/README.md#compositional-lexical-and-nested-output-constraints-2026-12-24-jst). The [system completion ledger](c-beta/SYSTEM_COMPLETION.md) tracks remaining domains; unrestricted natural-language generation is not established.

- [Download native Windows portable build](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51379638016/artifacts/17682548158) (GitHub sign-in may be required).
- [Linux/Windows native and leak-enabled CI](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51379638035): 1,786 requirement/regression dialogue turns; all jobs passed.
- [Native WebRun](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51379638016): all general-index, live HTTPS and Windows-local jobs passed.
- [Current code-checked benchmark results](c-beta/BENCHMARKS.md#follow-up--expanded-independent-spelling-grammar-and-reading-spans-2026-12-24-jst): 23,510 inputs; CoQA EM 0.9%, F1 1.5%, Multi-IF pooled average 17.0348%, COLLIE **98.0769%** (2,040/2,080; previous 85.625%). CoQA improved; Multi-IF unchanged. [Fixed official oracle CI](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51384434193). Immediate development targets: attainable CoQA ceiling, 100% Multi-IF and COLLIE; not yet met.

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
