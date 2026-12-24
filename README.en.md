# MINIDORA-BETA English documentation

## Start here: new C BETA

The active implementation is [**`c-beta/` — modular, code-based C17 chat AI**](c-beta/README.md). It repackages the partially ported Python Beta 1 HDS decision engine and connects language, reasoning, memory, knowledge, generation and standard web retrieval modules. The natural-language chat runtime uses no neural network, pretrained model, external LLM or Python runtime. GPT-4-level text dialogue is the development target, **not an achieved result**.

- [Build, run and module boundaries](c-beta/README.md#run)
- [Decision port and verification ledger](c-beta/PORT_LEDGER.md)
- [Historical, optional IFEval diagnostics](c-beta/EVALUATION.md)
- [Linux, Windows and sanitizer CI](.github/workflows/minidora-c-beta-ci.yml)
- [Optional IFEval workflow (manual dispatch)](.github/workflows/minidora-c-beta-ifeval.yml)

### Latest verified C BETA development build

Implementation [f042a76](https://github.com/gatchimuchio/MINIDORA-BETA/commit/f042a76d22dae3177afd7074dc31a52f6e69ed58) composes supplementary source-local quotation attribution, adverb and adjunct grammar, contractions, list arguments, completion events, adopted-object reference, subject-controlled temporal matrices, finite-boundary recovery, semantic and auxiliary roles with supplementary graphs, and explicit output assurance and paired ending controls. Markdown illustration bodies are separated from requested content; independently stated terminal boundary operators preserve literal punctuation. Supplemental frames are never transplanted as canonical cursor indices. The HDS decision core, official checkers and frozen implementations remain unchanged.

- Native 2,258 dialogue turns and independent grammar assertions passed locally; [Linux/Windows/sanitizer](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51504673822), [actual WebRun](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51504673854), and [fixed official oracles](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51504718759) passed.
- [Download native Windows portable build](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51504673854/artifacts/17734919737) (GitHub sign-in may be required).
- [Aggregate evidence](c-beta/evidence/oracle-observation-20261224-paired-boundary/aggregate.json): CoQA official EM 2.2%, F1 3.2% (unrounded EM 2.185895026932231%, F1 **3.2153329869007923%**, previously 3.206981907523783%; 3 changed predictions, 1 improved and 0 regressed). Multi-IF pooled **21.266047276713447%**, previously 21.249076714553798%; all language/turn aggregate groups nondecreasing. COLLIE **100%** (2,080/2,080). All 23,510 turns returned. CoQA and Multi-IF targets remain substantially unmet; BETA_COMPLETE=false.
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
