# MINIDORA-BETA English documentation

## Start here: new C BETA

The active implementation is [**`c-beta/` — modular, code-based C17 chat AI**](c-beta/README.md). It repackages the partially ported Python Beta 1 HDS decision engine and connects language, reasoning, memory, knowledge, generation and standard web retrieval modules. The natural-language chat runtime uses no neural network, pretrained model, external LLM or Python runtime. GPT-4-level text dialogue is the development target, **not an achieved result**.

- [Build, run and module boundaries](c-beta/README.md#run)
- [Decision port and verification ledger](c-beta/PORT_LEDGER.md)
- [Historical, optional IFEval diagnostics](c-beta/EVALUATION.md)
- [Linux, Windows and sanitizer CI](.github/workflows/minidora-c-beta-ci.yml)
- [Optional IFEval workflow (manual dispatch)](.github/workflows/minidora-c-beta-ifeval.yml)

### Latest verified C BETA build

Implementation commit [`e400ea4`](https://github.com/gatchimuchio/MINIDORA-BETA/commit/e400ea486665a832fe0f463a2124acc153e3f7b5) adds integrated request planning, dependent and independent operations, typed result transfer to open-genre documents, grounding and meaning-preserving rewriting. The [system completion ledger](c-beta/SYSTEM_COMPLETION.md) tracks remaining gaps against the actual conversation and document-generation requirements; this revision is not unrestricted generation or product completion.

- [Download native Windows portable build](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51225290707/artifacts/17617223370) (GitHub sign-in may be required).
- [Linux/Windows native and leak-enabled CI](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51225290780): 916 dialogue turns (23 added); all jobs passed, including the intentional leak control.
- [Native WebRun](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51225290707): real general-index HTTPS on Linux and Windows, plus multi-source HTTP loopback.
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
