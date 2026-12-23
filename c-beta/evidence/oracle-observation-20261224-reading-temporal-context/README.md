# Fixed official oracle observation


## Follow-up — temporal clauses and question referents (2026-12-24 JST)

Adopted implementation [`f1bdd2ab95840c89a32426a9c235fba7cd69c9ef`](https://github.com/gatchimuchio/MINIDORA-BETA/commit/f1bdd2ab95840c89a32426a9c235fba7cd69c9ef). [Native CI](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51415507713): Linux, Windows and sanitizer jobs passed; 1,937 dialogue turns passed locally. [Actual WebRun CI](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51415507664) all jobs passed. [Fixed official oracle CI](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51415548841) all three scoring jobs passed.

| Metric | Previous main | This revision | Target |
|---|---:|---:|---:|
| CoQA EM | 1.4% | 1.4% | 98.4373042715771% |
| CoQA F1 | 2.2% | 2.2% | 99.57025394870787% |
| Multi-IF pooled four-metric mean | 17.211598995086995% | 17.211598995086995% | 100% |
| COLLIE | 2078/2080 | 2078/2080 | 2080/2080 |

Every official aggregate group metric retained; news EM 0.7% → 0.8%. CoQA internal closure 291/7983 (+3, not correctness). All 23,510 ordinary API inputs returned without rejection or transport error. Composite-clause projection and explicit finite past temporal linkage license independent event extraction and reversal of before/after relations. An immediately preceding unanswered question can retain its explicit unique named referent without asserting its queried proposition; the subsequent question must find independent source evidence. Competing named or human participants block that fallback. No benchmark items or answers embedded and no checker modification. Targets substantially unmet; R01–R13 OPEN, BETA_COMPLETE=false.

[Aggregate evidence](evidence/oracle-observation-20261224-reading-temporal-context/aggregate.json).
