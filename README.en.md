# MINIDORA-BETA English documentation

## Start here: new C BETA

The active implementation is [**`c-beta/` — modular, code-based C17 chat AI**](c-beta/README.md). It repackages the partially ported Python Beta 1 HDS decision engine and connects language, reasoning, memory, knowledge, generation and standard web retrieval modules. The natural-language chat runtime uses no neural network, pretrained model, external LLM or Python runtime. GPT-4-level text dialogue is the development target, **not an achieved result**.

- [Build, run and module boundaries](c-beta/README.md#run)
- [Decision port and verification ledger](c-beta/PORT_LEDGER.md)
- [Historical, optional IFEval diagnostics](c-beta/EVALUATION.md)
- [Linux, Windows and sanitizer CI](.github/workflows/minidora-c-beta-ci.yml)
- [Optional IFEval workflow (manual dispatch)](.github/workflows/minidora-c-beta-ifeval.yml)

### Latest verified C BETA development build

Implementation [30cd51d](https://github.com/gatchimuchio/MINIDORA-BETA/commit/30cd51d12cac551ebeed3ba79c56b8f03f1fc0ce) adds independent reference alignment, semantic entailment, nominal-relation extraction, and a provider registry (1,065 C17 source lines). Existing HDS decision machinery remains unchanged.

- Native [Linux/Windows/sanitizer](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51868286795), [actual WebRun](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51868286759), and [unchanged official oracles](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51868286859) passed; all 2,279 existing dialogue turns and independent module checks passed.
- [Aggregate evidence](c-beta/evidence/oracle-observation-20261226-reference-entailment/aggregate.json): CoQA EM **6.5921%**, F1 **9.2149%**, up from 6.5671% and 9.1785%; 8 changed predictions, 3 improved, 0 decreased, 1 previously resolved answer text changed without score decrease. Internal closure 1,478 → 1,485 of 7,983 turns. Multi-IF **21.3174%** and COLLIE **100%** (2,080/2,080) unchanged across aggregate groups; all 23,510 inputs returned. [Previous expansion](c-beta/evidence/oracle-observation-20261226-chain-reading/aggregate.json). Capability extension remains active.
- [Japanese canonical meaning coordinates](c-beta/JAPANESE_BASIS.md) and [system completion ledger](c-beta/SYSTEM_COMPLETION.md). BETA_COMPLETE=false.

### Measured development candidate (not yet promoted to main)

[ec76d4b](https://github.com/gatchimuchio/MINIDORA-BETA/commit/ec76d4bcc5088771cc65d3274ae3860795fa9979) adds six independent semantic modules (1,674 source lines) for clause-wide retrieval, proposition and verb frames, discourse reformulation, reported content, and request-form projection. Existing 2,279 E2E turns and 192 new independent and public-entry fixtures passed. [Native CI](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51871149361), [live WebRun](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51871149386), and [official oracle](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51871149362) passed. [Aggregate evidence](c-beta/evidence/oracle-observation-20261226-broad-semantic/aggregate.json): CoQA EM **6.9617%**, F1 **9.7774%**, internal closure **1,640/7,983**, up from 6.5921%, 9.2149%, 1,485 respectively. All five populated domains improved; 71 turns improved, 22 decreased, and 16 previously resolved answer texts changed. The aggregate does not distinguish whether those 22 decreases include a previously resolved answer. The implementation is therefore retained as a development candidate while preservation is verified; it is not advertised as the current main build. Multi-IF **21.3174%** and COLLIE **100%** unchanged, all 23,510 inputs returned.


The subsequent fixed-oracle candidate [00a81f4](https://github.com/gatchimuchio/MINIDORA-BETA/commit/00a81f488263fa74a2f9c4e95ac5d1de89fee9e7) reached CoQA EM **6.9742%**, F1 **9.8594%**, internal resolution **1,657/7,983** ([official run](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51873236116)). Compared with the main product, 84 turns improved and 22 decreased, including 12 formerly resolved score decreases and 15 formerly resolved turns lost; it is not promoted to main. [Native CI](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51873236190) and [live WebRun](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51873236166) passed.

[cd9258a](https://github.com/gatchimuchio/MINIDORA-BETA/commit/cd9258aecf29baffe37fb11554fcdf9295d6cfef) extends this candidate with 18 C reading/inference modules (4,332 C source lines) and 688 independent/public-entry fixtures: event roles, nominal/relative relations, structured records, enumeration, discourse scope and continuity, speech attribution, finite assertions, conditional/quantified inference, comparatives, quantities, calendar and state transitions. Local C17 Make tests, including the existing suite, passed; decision engine unchanged. [Native CI](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51889110043), [live WebRun](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51889109993), and [fixed oracle](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51889110065) have been started. Native CI and live WebRun succeeded; Multi-IF **21.3174%** and COLLIE **100%** remained unchanged. CoQA EM **6.9836%**, F1 **9.8727%**, 87 score improvements and 23 decreases relative to fixed main. No product promotion is asserted.

[707feae](https://github.com/gatchimuchio/MINIDORA-BETA/commit/707feae2165b19b9f3bc9048b070366df4cd2eef) adds four more independent operators: compound entity binding, clause continuity, typed causal links and manner/method extraction (22 modules, 5,518 C source lines and 861 new independently derived and ordinary-entry fixture cases cumulatively for these two candidates). The complete local C17 test suite passed. [Native CI](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51889865230), [live WebRun](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51889865365) and [fixed oracle](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51889865304) passed. CoQA EM **6.9836%**, F1 **9.8841%**, internal resolution **1,668/7,983**; 89 improved, 24 decreased (12 formerly resolved score decreases and 15 formerly resolved turns lost). Multi-IF **21.3174%** and COLLIE **100%** remained unchanged. The verified main product remains unchanged.

[b8b8649](https://github.com/gatchimuchio/MINIDORA-BETA/commit/b8b86498f23bc4d8682da49ef7df37fe5e321020) adds 19 independent C17 translation units (2,566 C lines plus 666 header lines) and 547 additional synthetic fixtures: polarity, participant and context binding, WH extraction, class/quantified logic and reversible source/query recovery. All new and existing local Make tests passed; decision engine unchanged. [Native CI](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51893819467), [live WebRun](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51893819446) and [official oracle](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51893819408) completed: Linux and Windows passed, live WebRun passed, and official oracle completed; the sanitizer build stopped at a compiler warning, corrected and verified in candidate 11. CoQA EM **7.0462%**, F1 **9.9692%**, internal resolution **1,690/7,983**; 98 score improvements, 24 decreases, including 12 previously resolved score decreases and 15 previously resolved turns lost. Multi-IF **21.3174%**, COLLIE **100%**. No product promotion.

[fddb744](https://github.com/gatchimuchio/MINIDORA-BETA/commit/fddb744ef3d44ba4b0fde936dab36ec623c31814) adds 23 more independent C17 reading modules (2,517 C source lines plus 56 header lines), 635 independent fixtures plus 18 public-entry fixtures, and fixes the candidate 10 sanitizer warning. Existing and added local tests, [Linux/Windows/sanitizer CI](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51895083236) and [actual WebRun](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51895083192) passed. [Official oracle](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51895083213): Multi-IF **21.3174%**, COLLIE **100%**; CoQA scoring completed, individual regression comparison still running. The current main product remains unchanged.

[6c9f3e1](https://github.com/gatchimuchio/MINIDORA-BETA/commit/6c9f3e17ca07cec908abb45175ad08df1883b5e2) adds nine independent reading capabilities (892 C source lines): quantitative intervals and unit conversion, frequency, spatial relation, classification, aggregate transaction quantities, causal chains, historical events, event continuity and transfer roles. The existing main passage-reading lane and its independent reference and decision sessions are preserved as a separate route; the extension supplies unresolved answers or source-scope/grammar-role corrections supported by the text. 190 direct synthetic fixtures and 23 preservation-route assertions passed, as did the complete local Make test suite. Candidate 10–12 cumulatively add 51 capability modules and 1,413 additional test cases/assertions. The decision implementation and fixed official scoring remain unchanged. [Native CI](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51896094992), [live WebRun](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51896095049), and [official oracle](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51896095032) are running. Individual non-regression remains to be verified; no product promotion.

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
