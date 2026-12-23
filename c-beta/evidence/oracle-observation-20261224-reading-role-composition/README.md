# Fixed official oracle observation


## Follow-up — source role composition and lexical predicates (2026-12-24 JST)

Adopted implementation [`4f65355a661efe3e64c69a1b4d77997711f94de5`](https://github.com/gatchimuchio/MINIDORA-BETA/commit/4f65355a661efe3e64c69a1b4d77997711f94de5). [Native CI](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51414120319): Linux, Windows and sanitizer jobs passed; 1,924 dialogue turns passed locally. [Actual WebRun CI](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51414120369) all jobs passed. [Fixed official oracle CI](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51414161550) all three scoring jobs passed.

| Metric | Previous main | This revision | Target |
|---|---:|---:|---:|
| CoQA EM | 1.4% | 1.4% | 98.4373042715771% |
| CoQA F1 | 2.2% | 2.2% | 99.57025394870787% |
| Multi-IF pooled four-metric mean | 17.211598995086995% | 17.211598995086995% | 100% |
| COLLIE | 2078/2080 | 2078/2080 | 2080/2080 |

Every official aggregate group metric retained; mid-high school F1 1.9% → 2.0%. CoQA internal closure 288/7983 (+2, not correctness). All 23,510 ordinary API inputs returned without rejection or transport error. Source-frame role composition binds explicit actor, recipient, theme, time, origin, destination and other arguments without order dependence on a single parse. Attested shared lexical predicates can recover source spans when the ordinary graph cannot parse the full clause. Confirmed lexical category entailment supports argument alignment, not fabricated source properties. Existing runtime routes still have coverage and role-attribution deficiencies. No benchmark items or answers embedded and no checker modification. Targets substantially unmet; R01–R13 OPEN, BETA_COMPLETE=false.

[Aggregate evidence](evidence/oracle-observation-20261224-reading-role-composition/aggregate.json).
