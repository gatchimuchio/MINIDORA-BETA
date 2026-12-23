## Follow-up — source-bound interrogative slot retrieval (2026-12-24 JST)

Adopted implementation [`6070a28992915f497a0246c3bdf0a4a72f88b96a`](https://github.com/gatchimuchio/MINIDORA-BETA/commit/6070a28992915f497a0246c3bdf0a4a72f88b96a). [Native CI](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51406982597): all Linux, Windows and sanitizer jobs passed; 1,873 dialogue turns passed locally. [Actual WebRun CI](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51406982600) all jobs passed. [Fixed official oracle CI](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51407021477) all three scoring jobs passed.

| Metric | Previous main | This revision | Target |
|---|---:|---:|---:|
| CoQA EM | 1.1% | 1.1% | 98.4373042715771% |
| CoQA F1 | 1.8% | 1.8% | 99.57025394870787% |
| Multi-IF pooled four-metric mean | 17.211598995086995% | 17.211598995086995% | 100% |
| COLLIE | 2078/2080 | 2078/2080 | 2080/2080 |

All official aggregate group metrics retained; official scores did not improve. CoQA internal closure 237/7983 (+2), which is not correctness. All 23,510 API inputs returned without rejection or transport error. New independently exercised capability: question slot compilation into participant, finite predicate, explicit suffix role constraints and typed answer gap, with ordered nominal modifier alignment, attested lexical relationships, observed source frames and conflict handling. No nearest-sentence or unsupported answer fabrication. The score demonstrates that additional source reading coverage remains necessary; polar proof and broader source parsing are priorities. No benchmark items or answers embedded, no checker modification. R01–R13 OPEN, BETA_COMPLETE=false.

[Aggregate evidence](aggregate.json).
