# Fixed official oracle observation

## Follow-up — Question-directed clause and polar role reanalysis (2026-12-24 JST)

Adopted implementation [`02f9f3d1651c32401236c9e1f674a2c50c97f694`](https://github.com/gatchimuchio/MINIDORA-BETA/commit/02f9f3d1651c32401236c9e1f674a2c50c97f694). [Native CI](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51429980768) passed Linux, Windows and sanitizers; 1,992 local dialogue turns and direct role-reanalysis assertions passed. [Actual WebRun CI](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51429980660) and [fixed official oracle CI](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51430025335) passed all jobs.

| Metric | Previous main | Adopted revision | Target |
| --- | ---: | ---: | ---: |
| CoQA EM | 1.6% | 1.6% | 98.4373042715771% |
| CoQA F1 | 2.5% | 2.5% | 99.57025394870787% |
| Multi-IF pooled average | 17.2610% | 17.2610% | 100% |
| COLLIE | 100% | 100% (2,080/2,080) | 100% |

CoQA children's stories EM 3.4% → 3.5%, F1 4.7% → 4.8%; internal closure 344 → 345. No other aggregate group metric decreased. All 23,510 normal API inputs returned without rejection or transport errors. Question-directed reanalysis considers alternative finite predicate boundaries in source sentences; polar role binding retains argument/direction constraints, rejects ambiguous subjects and distinguishes interrogative source text from assertions. All existing tests retained. The small subgroup gain does not establish broad reading competence. No dataset answers embedded, no checker modifications, no decision-core change. R01–R13 OPEN; BETA_COMPLETE=false.

[Aggregate evidence](evidence/oracle-observation-20261224-query-role-reanalysis/aggregate.json).
