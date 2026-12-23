# MINIDORA-BETA English documentation

## Start here: new C BETA

The active implementation is [**`c-beta/` — modular, code-based C17 chat AI**](c-beta/README.md). It repackages the partially ported Python Beta 1 HDS decision engine and connects language, reasoning, memory, knowledge, generation and standard web retrieval modules. The natural-language chat runtime uses no neural network, pretrained model, external LLM or Python runtime. GPT-4-level text dialogue is the development target, **not an achieved result**.

- [Build, run and module boundaries](c-beta/README.md#run)
- [Decision port and verification ledger](c-beta/PORT_LEDGER.md)
- [Historical, optional IFEval diagnostics](c-beta/EVALUATION.md)
- [Linux, Windows and sanitizer CI](.github/workflows/minidora-c-beta-ci.yml)
- [Optional IFEval workflow (manual dispatch)](.github/workflows/minidora-c-beta-ifeval.yml)

### Latest verified C BETA development build

Implementation commit [e246544](https://github.com/gatchimuchio/MINIDORA-BETA/commit/e246544b65eebae0f14b2dbd8166e676d1c57f4a) integrates [composed source proposition graphs and qualified event context](c-beta/README.md#composed-source-proposition-graphs-and-qualified-event-context). The [system completion ledger](c-beta/SYSTEM_COMPLETION.md) tracks remaining domains; unrestricted natural-language generation is not established.

- [Download native Windows portable build](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51352877523/artifacts/17669944123) (GitHub sign-in may be required).
- [Linux/Windows native and leak-enabled CI](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51352877557): 1,603 requirement/regression turns; all jobs passed.
- [Native WebRun](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51352877523): all general-index, live HTTPS and Windows-local jobs passed.
- [Current code-checked benchmark results](c-beta/BENCHMARKS.md#follow-up--composed-source-proposition-graphs-2026-12-23-jst): 23,510 inputs; CoQA EM 0.5%, F1 1.0%, Multi-IF pooled average 17.0239%, COLLIE 4.9038% (all unchanged). Maximum attainable scores remain unmet. [Independent fixed-oracle CI](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51352920042). Benchmarks are diagnostic observations, not development purposes.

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
