# MINIDORA-BETA English documentation

## Start here: new C BETA

The active implementation is [**`c-beta/` — modular, code-based C17 chat AI**](c-beta/README.md). It repackages the partially ported Python Beta 1 HDS decision engine and connects language, reasoning, memory, knowledge, generation and standard web retrieval modules. The natural-language chat runtime uses no neural network, pretrained model, external LLM or Python runtime. GPT-4-level text dialogue is the development target, **not an achieved result**.

- [Build, run and module boundaries](c-beta/README.md#run)
- [Decision port and verification ledger](c-beta/PORT_LEDGER.md)
- [Historical, optional IFEval diagnostics](c-beta/EVALUATION.md)
- [Linux, Windows and sanitizer CI](.github/workflows/minidora-c-beta-ci.yml)
- [Optional IFEval workflow (manual dispatch)](.github/workflows/minidora-c-beta-ifeval.yml)

### Latest verified C BETA build

Implementation commit [`d31b0104`](https://github.com/gatchimuchio/MINIDORA-BETA/commit/d31b0104fc30e86cee66182cf21393b17db0d0bd) adds [integrated communication intent, semantic editing, persistent draft intent within a session and document-local state/event semantics](c-beta/README.md#integrated-communication-intent-and-document-local-semantics). The [system completion ledger](c-beta/SYSTEM_COMPLETION.md) tracks all open functional domains; unrestricted natural-language generation and product readiness are not claimed.

- [Download native Windows portable build](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51234533814/artifacts/17620823706) (GitHub sign-in may be required).
- [Linux/Windows native and leak-enabled CI](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51234533156): 1,026 dialogue turns (37 added); all jobs passed, including the intentional leak control.
- [Native WebRun](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51234533814): all jobs passed, including real HTTPS and general-index retrieval, Windows and HTTP loopback.
- [Current code-checked benchmark results](c-beta/BENCHMARKS.md#follow-up--integrated-authorship-and-document-semantics-2026-12-23-jst): 23,510 input turns; CoQA EM 0.1%, F1 0.5%, Multi-IF pooled average 17.0042%, COLLIE 4.9038%. Maximum attainable public scores are an additional owner-directed verification gate, not the development purpose. The requested results remain unmet; CoQA's scorer has a theoretical EM ceiling below 100%. No new IFEval run or LLM judge was used.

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
