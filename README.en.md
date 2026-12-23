# MINIDORA-BETA English documentation

## Start here: new C BETA

The active implementation is [**`c-beta/` — modular, code-based C17 chat AI**](c-beta/README.md). It repackages the partially ported Python Beta 1 HDS decision engine and connects language, reasoning, memory, knowledge, generation and standard web retrieval modules. The natural-language chat runtime uses no neural network, pretrained model, external LLM or Python runtime. GPT-4-level text dialogue is the development target, **not an achieved result**.

- [Build, run and module boundaries](c-beta/README.md#run)
- [Decision port and verification ledger](c-beta/PORT_LEDGER.md)
- [Historical, optional IFEval diagnostics](c-beta/EVALUATION.md)
- [Linux, Windows and sanitizer CI](.github/workflows/minidora-c-beta-ci.yml)
- [Optional IFEval workflow (manual dispatch)](.github/workflows/minidora-c-beta-ifeval.yml)

### Verification branch candidates (not merged)

[Fixed-oracle CI 51322169566](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51322169566) returned all 23,510 inputs. CoQA EM 0.4%, F1 0.8%, internal closure 86/7,983; Multi-IF 17.01160254990843% (1,235/13,447 internal closures); COLLIE 102/2,080 (4.903846153846154%, 0 internal closures). Compared with main, CoQA remains lower; the new functionality is also evaluated separately against the existing stable main implementation. No examples, reference answers, evaluator or dataset were used as implementation material.

[Independent fixed-oracle CI 51317747844](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51317747844) returned all 23,510 inputs: CoQA EM 0.4%, F1 0.8% (prior main 0.5%, 0.9%; first candidate 0.3%, 0.7%), Multi-IF pooled average 17.0116%, COLLIE 4.9038% (both unchanged). The candidate improves the independently tested semantics, but has not regained the prior aggregate score. Main retained. [Candidate evidence](c-beta/evidence/oracle-observation-20261223-source-hypotheses). The last main-verified build below remains current on main.

### Latest verified C BETA build

Implementation commit [42114d5](https://github.com/gatchimuchio/MINIDORA-BETA/commit/42114d597dea64ed696429573182a7e69441ccba) integrates [compositional request and source workflows](c-beta/README.md#compositional-request-and-source-workflows). The [system completion ledger](c-beta/SYSTEM_COMPLETION.md) tracks remaining domains; unrestricted natural-language generation is not established.

- [Download native Windows portable build](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51311602504/artifacts/17653283578) (GitHub sign-in may be required).
- [Linux/Windows native and leak-enabled CI](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51311602464): 1,393 requirement/regression turns; all jobs passed.
- [Native WebRun](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51311602504): all jobs passed.
- [Current code-checked benchmark results](c-beta/BENCHMARKS.md#follow-up--compositional-request-and-source-workflows-2026-12-23-jst): 23,510 input turns; CoQA EM 0.5%, F1 0.9%, Multi-IF pooled average 17.0116%, COLLIE 4.9038% (unchanged). Maximum attainable scores remain unmet. [Independent fixed-oracle CI 51311881328](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51311881328). Benchmarks are verification gates, not development purposes.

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
