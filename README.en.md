# MINIDORA-BETA English documentation

## Start here: new C BETA

The active implementation is [**`c-beta/` — modular, code-based C17 chat AI**](c-beta/README.md). It repackages the partially ported Python Beta 1 HDS decision engine and connects language, reasoning, memory, knowledge, generation and standard web retrieval modules. The natural-language chat runtime uses no neural network, pretrained model, external LLM or Python runtime. GPT-4-level text dialogue is the development target, **not an achieved result**.

- [Build, run and module boundaries](c-beta/README.md#run)
- [Decision port and verification ledger](c-beta/PORT_LEDGER.md)
- [Historical, optional IFEval diagnostics](c-beta/EVALUATION.md)
- [Linux, Windows and sanitizer CI](.github/workflows/minidora-c-beta-ci.yml)
- [Optional IFEval workflow (manual dispatch)](.github/workflows/minidora-c-beta-ifeval.yml)

### Latest verified C BETA development build

Implementation [0c46bf8](https://github.com/gatchimuchio/MINIDORA-BETA/commit/0c46bf8b32c8e9ca50c49696ce468941bf165572) adds reversible typography projection, independent finite factive-clause extraction with preserved original evidence, and status paraphrase selection that never discards an already satisfied output predicate. These providers are verified on independent native capability tests. The HDS decision core, official checkers and frozen implementations remain unchanged.

- Native 2,192 dialogue turns passed locally; [Linux/Windows/sanitizer](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51489463150), [actual WebRun](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51489463120), and [fixed official oracles](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51489518850) all passed.
- [Download native Windows portable build](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51489463120/artifacts/17727754559) (GitHub sign-in may be required).
- [Aggregate evidence](c-beta/evidence/oracle-observation-20261224-factive-status-typography/aggregate.json): CoQA EM 2.2%, F1 3.2% (unrounded 2.1608417888012026%, 3.181928669392754%; identical predictions); Multi-IF pooled **20.763621673410043%**; COLLIE **100%** (2,080/2,080). All 23,510 turns returned, and all aggregate score groups are unchanged. No benchmark gain is claimed. CoQA and Multi-IF targets remain substantially unmet; BETA_COMPLETE=false.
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
