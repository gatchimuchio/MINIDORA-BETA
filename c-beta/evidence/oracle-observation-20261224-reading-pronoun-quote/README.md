# Fixed official oracle observation


## Follow-up — source pronoun coordinates and quoted dialogue roles (2026-12-24 JST)

Adopted implementation [`e632a4c5468b09ea3825686b0ee4d3a88a1c0f0c`](https://github.com/gatchimuchio/MINIDORA-BETA/commit/e632a4c5468b09ea3825686b0ee4d3a88a1c0f0c). [Native CI](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51412404678): Linux, Windows and sanitizer jobs passed; 1,917 dialogue turns passed locally. [Actual WebRun CI](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51412404706) all jobs passed. [Fixed official oracle CI](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51412440037) all three scoring jobs passed.

| Metric | Previous main | This revision | Target |
|---|---:|---:|---:|
| CoQA EM | 1.3% | 1.4% | 98.4373042715771% |
| CoQA F1 | 2.1% | 2.2% | 99.57025394870787% |
| Multi-IF pooled four-metric mean | 17.211598995086995% | 17.211598995086995% | 100% |
| COLLIE | 2078/2080 | 2078/2080 | 2080/2080 |

Every official aggregate group metric retained. CoQA internal closure 286/7983 (+11, not correctness). All 23,510 ordinary API inputs returned without rejection or transport error. Matching source and question pronouns can now anchor a clause without fabricating the identity of its subject. Quote-aware speech attribution connects explicit speakers, recipients and contiguous spoken content, including curly quotes; conflicting coordinates and negative assertions retain conservative boundaries. No benchmark items or answers embedded and no checker modification. The absolute CoQA score remains far below target; R01–R13 OPEN, BETA_COMPLETE=false.

[Aggregate evidence](evidence/oracle-observation-20261224-reading-pronoun-quote/aggregate.json).
