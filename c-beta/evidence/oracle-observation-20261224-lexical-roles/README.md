

## Follow-up — lexical meaning and typed adjunct extraction (2026-12-24 JST)

Adopted implementation [`ea3f1a2d0ebcd03907dc6b73a8308e03c9ece1bc`](https://github.com/gatchimuchio/MINIDORA-BETA/commit/ea3f1a2d0ebcd03907dc6b73a8308e03c9ece1bc). Expands nominal concept alignment and name fragments, directed lexical verb entailment, and semantic/morphological matching for typed adjuncts while preserving nominal phrase boundaries and directional location roles. Native Linux/Windows/sanitizer [CI](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51431784085), actual [WebRun CI](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51431783976), and [fixed official oracle CI](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51431848842) passed; 1,996 native dialogue turns passed.

| Benchmark | Previous | Current | Target |
|---|---:|---:|---:|
| CoQA EM / F1 | 1.6 / 2.5% | 1.6 / 2.5% | 98.4373 / 99.5703% |
| Multi-IF pooled | 17.2610% | 17.2610% | 100% |
| COLLIE | 2080/2080 | 2080/2080 | 100% |

CoQA internal closure increased 345 to 349; children's stories EM 3.5 to 3.6 and mid-high school F1 2.2 to 2.3. All previously measured aggregate groups retained or improved. Overall CoQA remains unchanged and far below the target. Product scope remains incomplete; further meaning extraction and instruction composition are required. No checker, dataset, answer references, legacy implementations, or decision core changed.

[Aggregate evidence](aggregate.json).
