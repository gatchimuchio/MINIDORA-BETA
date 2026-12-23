## Follow-up — localized lexical semantics and clause projection (2026-12-24 JST)

Adopted implementation [`a9764f37a9698a8a3a8e209587753c4b86d1afed`](https://github.com/gatchimuchio/MINIDORA-BETA/commit/a9764f37a9698a8a3a8e209587753c4b86d1afed). [Native CI](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51403452439): Linux, Windows, ASan/UBSan/leak jobs passed; 1,861 dialogue turns passed locally. [Actual WebRun CI](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51403452350) all three jobs passed. [Fixed official oracle CI](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51403501014) all three scoring jobs passed; 23,510 ordinary API turns returned with no API rejection or transport error.

| Metric | Previous adopted | This revision | Target |
|---|---:|---:|---:|
| CoQA EM | 1.0% | 1.0% | 98.4373042715771% |
| CoQA F1 | 1.7% | 1.7% | 99.57025394870787% |
| Multi-IF pooled four-metric mean | 17.182093861245416% | 17.211598995086995% | 100% |
| COLLIE | 2078/2080 (99.90384615384616%) | 2078/2080 (99.90384615384616%) | 100% |

All prior official aggregate group metrics retained. Multi-IF strict prompt 7.845616122555217%, strict instruction 26.24571250389772%; third-turn strict unchanged at 0.3374578177727784%. Internal closure unchanged at CoQA 226/7983, Multi-IF 1047/13447, COLLIE 2079/2080. Internal closure is not correctness. CoQA first questions close only 33/500; the remaining deficiency is primarily reading and grounding, not only conversation carryover. COLLIE c14 remains 226/228.

Seven-language lexical noun queries use independently installed Open Multilingual WordNet concept relationships, with localized labels/classifications; localized request/format parsing was extended in selected languages. Unresolved response format is retained separately from accepted meaning and only explicit additive edits can reuse it. Quote attribution and independently delimited conjunction/relative clauses preserve original source provenance. The initial candidate [edca7f0](https://github.com/gatchimuchio/MINIDORA-BETA/commit/edca7f089cbacaf56fa57946bd8fec83770e511b) scored 17.213458145826937% Multi-IF but regressed a Russian loose metric and had a live-build test dependent on uncontrolled provider output; it was not adopted. The subsequent revision narrowed Russian parsing and made the offline representation regression explicitly offline; existing live transport tests remain. CoQA capability tests pass but no official improvement is established. No test items/answers embedded and no checker or input adapter changes. R01–R13 OPEN, BETA_COMPLETE=false.

[Aggregate execution and group evidence](aggregate.json).
