## Follow-up — nominal property questions and calendar roles (2026-12-24 JST)

Adopted implementation [`61d335252ef4e00d45b4e89be6a1c91a4420272d`](https://github.com/gatchimuchio/MINIDORA-BETA/commit/61d335252ef4e00d45b4e89be6a1c91a4420272d). [Native CI](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51410892326): Linux, Windows and sanitizer jobs passed; 1,904 dialogue turns passed locally. [Actual WebRun CI](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51410892363) all jobs passed. [Fixed official oracle CI](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51410927907) all three scoring jobs passed.

| Metric | Previous main | This revision | Target |
|---|---:|---:|---:|
| CoQA EM | 1.3% | 1.3% | 98.4373042715771% |
| CoQA F1 | 2.1% | 2.1% | 99.57025394870787% |
| Multi-IF pooled four-metric mean | 17.211598995086995% | 17.211598995086995% | 100% |
| COLLIE | 2078/2080 | 2078/2080 | 2080/2080 |

Every official aggregate group metric retained. Children-stories EM 2.4% → 2.5%; CoQA internal closure 275/7983 (+1, not correctness). Overall scores remain unchanged. All 23,510 ordinary API inputs returned without rejection or transport error. Explicit property-of constructs, question/source nominal descriptions with ordered extra source modifiers, and calendar year/month/day subfields in source time adjuncts now have independent source-bound routes and regression fixtures. No benchmark items or answers embedded and no checker modification. R01–R13 OPEN, BETA_COMPLETE=false.

[Aggregate evidence](aggregate.json).
