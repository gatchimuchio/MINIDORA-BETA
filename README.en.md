# MINIDORA-BETA English documentation

## Start here: new C BETA

The active implementation is [**`c-beta/` — modular, code-based C17 chat AI**](c-beta/README.md). It repackages the partially ported Python Beta 1 HDS decision engine and connects language, reasoning, memory, knowledge, generation and standard web retrieval modules. The natural-language chat runtime uses no neural network, pretrained model, external LLM or Python runtime. GPT-4-level text dialogue is the development target, **not an achieved result**.

- [Build, run and module boundaries](c-beta/README.md#run)
- [Decision port and verification ledger](c-beta/PORT_LEDGER.md)
- [Historical, optional IFEval diagnostics](c-beta/EVALUATION.md)
- [Linux, Windows and sanitizer CI](.github/workflows/minidora-c-beta-ci.yml)
- [Optional IFEval workflow (manual dispatch)](.github/workflows/minidora-c-beta-ifeval.yml)

### Latest verified C BETA development build

Implementation [72562ab](https://github.com/gatchimuchio/MINIDORA-BETA/commit/72562ab3f39708b1e2d66ccb5a4bd3c149c4506f) adds four independent source-grounded reading providers: document sentence/span retrieval, conversational reference/ellipsis expansion, explicit causal/polar/choice/scalar inference, and candidate reconciliation. These modules supply evidence to the unchanged HDS decision core and preserve the existing accepted-answer path.

- Native [Linux/Windows/sanitizer](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51713087180) and [actual WebRun](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51713087185) passed; 2,279 existing dialogue turns and 58 independent new module checks passed locally. The [unchanged official oracles and exact previous-revision comparison](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51713087239) completed successfully.
- [Download native Windows portable build](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51713087185/artifacts/17820525916) (GitHub sign-in may be required).
- [Aggregate evidence](c-beta/evidence/oracle-observation-20261225-modular-reading/aggregate.json): CoQA EM **2.2360% → 3.6045%**, F1 **3.2791% → 5.2574%** (official rounded 3.6%/5.3%). All five populated source domains improved, 338 answer texts changed, 196 per-turn scores improved and four decreased; zero previously resolved answer texts changed. Multi-IF pooled **21.3174%** and COLLIE **100%** (2,080/2,080) unchanged. All 23,510 inputs returned. CoQA still requires substantial capability expansion.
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
