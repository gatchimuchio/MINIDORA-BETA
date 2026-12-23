# Fixed official oracle observation

## Follow-up — Japanese canonical discourse and role extraction (2026-12-24 JST)

Adopted implementation [`4be360be28572cdfcd85ec6de86af2b52f0235f7`](https://github.com/gatchimuchio/MINIDORA-BETA/commit/4be360be28572cdfcd85ec6de86af2b52f0235f7), based on the Japanese canonical key migration. [Native CI](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51428407286) passed Linux, Windows and sanitizers; 1,992 local dialogue turns passed. [Actual WebRun CI](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51428407318) passed all jobs. [Fixed official oracle CI](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51428449825) passed all three scoring jobs on the exact revision.

| Metric | Previous main | Adopted revision | Target |
| --- | ---: | ---: | ---: |
| CoQA EM | 1.4% | 1.6% | 98.4373042715771% |
| CoQA F1 | 2.2% | 2.5% | 99.57025394870787% |
| Multi-IF pooled average | 17.2116% | 17.2610% | 100% |
| COLLIE | 100% | 100% (2,080/2,080) | 100% |

All official subgroup metrics retained or increased relative to previous main; all 23,510 normal API inputs returned without transport errors or rejection. Reading now retains accepted polar and adjunct question context, handles interrogative contractions, extracts typed subjects, distinguishes noun-phrase heads from attached prepositional modifiers, and composes independently observed predicate/participant roles. Explicit source conditions and contradictions are retained. Multi-IF gains reflect general constraint parsing and composition. General WebRun attempts an independent public RSS provider if its primary HTML provider fails or returns no results. The Japanese canonical keys and legacy bilingual contracts remain intact. No benchmark items or answers embedded; unchanged official checkers; no external AI. COLLIE target retained; CoQA and Multi-IF targets remain substantially unmet. R01–R13 OPEN; BETA_COMPLETE=false.

[Aggregate evidence](evidence/oracle-observation-20261224-japanese-discourse/aggregate.json).
