# MINIDORA-BETA English documentation

## Start here: new C BETA

The active implementation is [**`c-beta/` — modular, code-based C17 chat AI**](c-beta/README.md). It repackages the partially ported Python Beta 1 HDS decision engine and connects language, reasoning, memory, knowledge, generation and standard web retrieval modules. The natural-language chat runtime uses no neural network, pretrained model, external LLM or Python runtime. GPT-4-level text dialogue is the development target, **not an achieved result**.

- [Build, run and module boundaries](c-beta/README.md#run)
- [Decision port and verification ledger](c-beta/PORT_LEDGER.md)
- [Historical, optional IFEval diagnostics](c-beta/EVALUATION.md)
- [Linux, Windows and sanitizer CI](.github/workflows/minidora-c-beta-ci.yml)
- [Optional IFEval workflow (manual dispatch)](.github/workflows/minidora-c-beta-ifeval.yml)

### Latest verified C BETA development build

Implementation [9895447](https://github.com/gatchimuchio/MINIDORA-BETA/commit/989544765975266ac3b49ca85246db3d69a438b6) extends the modular source reader with document overview (topic, participants, title, author, setting, explicit lists/descriptions), temporal relations and dates, WordNet-grounded lexical alternatives, and quotation speaker/content/recipient roles. The existing HDS decision core and prior accepted-answer path are unchanged.

- Native [Linux/Windows/sanitizer](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51862612696), [actual WebRun](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51862612699), and [unchanged official oracles](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51862612730) passed; 2,279 existing dialogue turns and 82 additional independent checks passed locally. Windows live WebRun first received HTTP 403 from the external search provider; rerunning that job passed.
- [Download native Windows portable build](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51862612699/artifacts/17878646212) (GitHub sign-in may be required).
- [Aggregate evidence](c-beta/evidence/oracle-observation-20261226-reading-expansion/aggregate.json): CoQA EM **3.6045% → 3.8050%**, F1 **5.2574% → 5.5032%** (rounded 3.8%/5.5%). All five populated source domains improved; 41 changed answer texts, 24 per-turn scores improved and one decreased. No previously resolved answer text changed. Multi-IF pooled **21.3174%** and COLLIE **100%** (2,080/2,080) unchanged across all aggregate groups. All 23,510 inputs returned. Substantial further capability expansion remains necessary.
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
