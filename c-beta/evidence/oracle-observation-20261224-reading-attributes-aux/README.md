## Follow-up — source attributes, independent clauses and auxiliary-chain reading (2026-12-24 JST)

Adopted implementation [`d9f93fcbb10297d8cc7fd28835dd03c8b4ee2d57`](https://github.com/gatchimuchio/MINIDORA-BETA/commit/d9f93fcbb10297d8cc7fd28835dd03c8b4ee2d57). [Native CI](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51410039037): Linux, Windows and sanitizer jobs passed; 1,900 dialogue turns passed locally. [Actual WebRun CI](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51410039060) all jobs passed. [Fixed official oracle CI](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51410081094) all three scoring jobs passed.

| Metric | Previous main | This revision | Target |
|---|---:|---:|---:|
| CoQA EM | 1.1% | 1.3% | 98.4373042715771% |
| CoQA F1 | 1.8% | 2.1% | 99.57025394870787% |
| Multi-IF pooled four-metric mean | 17.211598995086995% | 17.211598995086995% | 100% |
| COLLIE | 2078/2080 | 2078/2080 | 2080/2080 |

Every official aggregate group metric retained. CoQA internal closure 274/7983 (+37), which is not correctness. All 23,510 ordinary API inputs returned without rejection or transport error. The cumulative capabilities include explicit polar proposition matching, source-bound attributes (nominal color, age, name, profession), independent clause and adjacent unambiguous pronoun projection, quantity/reason spans, bounded accepted-answer follow-up context, and tense/aspect/voice-specific auxiliary chains with typed calendar-value extraction. The separately developed local candidate db8bac583bc7ad10ff6f4e86328e3d98f72dd503 was integrated into the current code and reverified rather than treated as a current score.

Intermediate polar candidate [`1c06a2e7c0ea0629dbc5d5f63ad516599075bfc7`](https://github.com/gatchimuchio/MINIDORA-BETA/commit/1c06a2e7c0ea0629dbc5d5f63ad516599075bfc7) had unchanged official scores; native CI passed, one real general-index request timed out. A separate question-mention candidate [`458c6d00a2797036ee7c488598785e2334ba8194`](https://github.com/gatchimuchio/MINIDORA-BETA/commit/458c6d00a2797036ee7c488598785e2334ba8194) had CoQA EM 1.0% and F1 1.8%, with children-stories EM 1.8% versus 1.9% on previous main. It was rejected despite passing native/actual-web CI. Its unresolved-question mention and template changes were excluded from the adopted revision. No benchmark items or answers embedded, no checker modification. Targets remain substantially unmet; R01–R13 OPEN, BETA_COMPLETE=false.

[Aggregate evidence](aggregate.json).
