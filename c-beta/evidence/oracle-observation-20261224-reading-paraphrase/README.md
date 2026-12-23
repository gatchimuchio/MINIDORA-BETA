## Follow-up — source-bound lexical paraphrase and identity (2026-12-24 JST)

Adopted implementation [`00d01f0bfb0c06e5bfc7981b75ccca4de06d1f6c`](https://github.com/gatchimuchio/MINIDORA-BETA/commit/00d01f0bfb0c06e5bfc7981b75ccca4de06d1f6c). [Native CI](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51405533666): Linux, Windows and sanitizers passed; 1,867 dialogue turns passed locally. [Actual WebRun CI](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51405533706) all jobs passed. [Fixed official oracle CI](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51405576475) all three scoring jobs passed.

| Metric | Previous main | This revision | Target |
|---|---:|---:|---:|
| CoQA EM | 1.0% | 1.1% | 98.4373042715771% |
| CoQA F1 | 1.7% | 1.8% | 99.57025394870787% |
| Multi-IF pooled four-metric mean | 17.211598995086995% | 17.211598995086995% | 100% |
| COLLIE | 2078/2080 | 2078/2080 | 2080/2080 |

All official aggregate group metrics retained. CoQA internal closure 235/7983 (+9), which is not correctness. Multi-IF and COLLIE official scores unchanged. All 23,510 API inputs returned without rejection or transport error. A separate [route observation](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51404413148) on previous main found 7,062 no-evidence routes among 7,628 reading turns and 4,290 frames across 500 source graphs. Therefore the priority is relation grounding and question interpretation, not only context retention.

The new source-bound fallback requires an explicit participant, unique shared verb sense, bounded noun-class and modifier alignment, unique name fragment resolution, and original source spans; it supports explicit naming and possessive identity requests. Approximate polar inference is excluded. HDS receives the lexical evidence rather than a fabricated answer. No benchmark items or answers embedded, no checker modification. Targets remain unmet; R01–R13 OPEN, BETA_COMPLETE=false.

[Aggregate evidence](aggregate.json).
