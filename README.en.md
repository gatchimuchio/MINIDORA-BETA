# MINIDORA-BETA English documentation

## Start here: new C BETA

The active implementation is [**`c-beta/` — modular, code-based C17 chat AI**](c-beta/README.md). It repackages the partially ported Python Beta 1 HDS decision engine and connects language, reasoning, memory, knowledge, generation and standard web retrieval modules. The natural-language chat runtime uses no neural network, pretrained model, external LLM or Python runtime. GPT-4-level text dialogue is the development target, **not an achieved result**.

- [Build, run and module boundaries](c-beta/README.md#run)
- [Decision port and verification ledger](c-beta/PORT_LEDGER.md)
- [Historical, optional IFEval diagnostics](c-beta/EVALUATION.md)
- [Linux, Windows and sanitizer CI](.github/workflows/minidora-c-beta-ci.yml)
- [Optional IFEval workflow (manual dispatch)](.github/workflows/minidora-c-beta-ifeval.yml)

### Latest verified C BETA build

Implementation commit [`a6151df`](https://github.com/gatchimuchio/MINIDORA-BETA/commit/a6151df5a9989099a3c0bd367e8aa9498d75d90b) adds [semantic document planning from unlabelled material](c-beta/README.md#semantic-document-planning-from-unlabelled-material). Source discourse relations, subject-property bindings and event roles now support automatic section construction and unique assignment to requested sections. Possible backward references preserve source order; ambiguous assignments remain unresolved. The original open-section and long-document capabilities remain intact. This is source-preserving semantic planning, not unrestricted new content synthesis.

- [Download native Windows portable build](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51204179827/artifacts/17607579634) (GitHub sign-in may be required).
- [Linux/Windows native and leak-enabled CI](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51204179549): 893 dialogue turns (21 added); all jobs passed, including the intentional leak control.
- [Native WebRun](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51204179827): real general-index HTTPS on Linux and Windows, plus multi-source HTTP loopback.
- The development goal is useful free natural-language conversation and document creation, not LLM replication or an aggregate benchmark score. [IFEval](c-beta/EVALUATION.md) remains a historical/optional diagnostic on manual dispatch only. No new IFEval run was performed for this revision. [Code-checked CoQA, Multi-IF and COLLIE observations](c-beta/BENCHMARKS.md#independent-code-checked-observations--2026-12-23-jst) record 23,510 original input turns on the earlier measured implementation, using public reference data and checkers without an LLM judge. Historical LLM-judged observations remain separate; scores are not development gates.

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
