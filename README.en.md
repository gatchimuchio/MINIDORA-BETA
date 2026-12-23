# MINIDORA-BETA English documentation

## Start here: new C BETA

The active implementation is [**`c-beta/` — modular, code-based C17 chat AI**](c-beta/README.md). It repackages the partially ported Python Beta 1 HDS decision engine and connects language, reasoning, memory, knowledge, generation and standard web retrieval modules. The natural-language chat runtime uses no neural network, pretrained model, external LLM or Python runtime. GPT-4-level text dialogue is the development target, **not an achieved result**.

- [Build, run and module boundaries](c-beta/README.md#run)
- [Decision port and verification ledger](c-beta/PORT_LEDGER.md)
- [Historical, optional IFEval diagnostics](c-beta/EVALUATION.md)
- [Linux, Windows and sanitizer CI](.github/workflows/minidora-c-beta-ci.yml)
- [Optional IFEval workflow (manual dispatch)](.github/workflows/minidora-c-beta-ifeval.yml)

### Latest verified C BETA build

Implementation commit [`1a665cdf`](https://github.com/gatchimuchio/MINIDORA-BETA/commit/1a665cdf3a5127d730169f296963728227d813e9) integrates [curated bilingual lexical concepts](c-beta/README.md#curated-bilingual-lexical-concepts), including 117,659 explicit sense IDs and 365,047 bilingual lemma-to-sense memberships. The [system completion ledger](c-beta/SYSTEM_COMPLETION.md) tracks the remaining functional domains; unrestricted natural-language generation is not established.

- [Download native Windows portable build](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51266252273/artifacts/17633669284) (GitHub sign-in may be required).
- [Linux/Windows native and leak-enabled CI](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51266252266): 1,253 dialogue turns; all jobs passed.
- [Native WebRun](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51266252273): all jobs passed.
- [Previous code-checked benchmark results](c-beta/BENCHMARKS.md#follow-up--retained-output-and-versioned-document-contracts-2026-12-23-jst): 23,510 input turns; CoQA EM 0.5%, F1 0.9%, Multi-IF pooled average 17.0010%, COLLIE 4.9038%. The same public evaluations on this new implementation are [running independently](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51266668984). Maximum attainable public scores remain an additional verification gate, not the development purpose. CoQA EM's theoretical ceiling is below 100%.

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
