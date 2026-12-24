# MINIDORA-BETA English documentation

## Start here: new C BETA

The active implementation is [**`c-beta/` — modular, code-based C17 chat AI**](c-beta/README.md). It repackages the partially ported Python Beta 1 HDS decision engine and connects language, reasoning, memory, knowledge, generation and standard web retrieval modules. The natural-language chat runtime uses no neural network, pretrained model, external LLM or Python runtime. GPT-4-level text dialogue is the development target, **not an achieved result**.

- [Build, run and module boundaries](c-beta/README.md#run)
- [Decision port and verification ledger](c-beta/PORT_LEDGER.md)
- [Historical, optional IFEval diagnostics](c-beta/EVALUATION.md)
- [Linux, Windows and sanitizer CI](.github/workflows/minidora-c-beta-ci.yml)
- [Optional IFEval workflow (manual dispatch)](.github/workflows/minidora-c-beta-ifeval.yml)

### Latest verified C BETA development build

Implementation commit [`811a57c`](https://github.com/gatchimuchio/MINIDORA-BETA/commit/811a57c7cc45aba36c404d7e8b02fdb0843592f3) adds a reusable evidence-grounded quantity provider: compare two entities, calculate totals/differences, and count explicit enumerations through ordinary reading. It retains the previously verified semantic closure and multilingual continuation changes. The [Japanese canonical meaning coordinates](c-beta/JAPANESE_BASIS.md), HDS core and frozen implementations remain unchanged. The [system completion ledger](c-beta/SYSTEM_COMPLETION.md) documents the rapid modular capability expansion policy and remaining domains.

- [Native CI (Linux, Windows, sanitizers)](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51483851807): all jobs passed; 2,167 dialogue turns passed locally.
- [Native WebRun](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51483851717): all jobs passed.
- [Download native Windows portable build](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51483851717/artifacts/17726742072) (GitHub sign-in may be required).
- [Fixed official benchmark scores](c-beta/BENCHMARKS.md#follow-up--grounded-quantity-composition-and-enumeration-2026-12-24-jst): 23,510 inputs; CoQA EM 2.2%, F1 3.2% (unrounded 2.1608%, 3.1819%); Multi-IF pooled 18.5917%; COLLIE **100%** (2,080/2,080). All three produce unchanged answers and score groups relative to the previous verified build. Scores have not increased from this addition. DROP requirements informed the reusable quantity capability, but DROP was not scored. CoQA and Multi-IF remain substantially incomplete.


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
