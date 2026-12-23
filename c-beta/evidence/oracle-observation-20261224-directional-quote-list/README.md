# Fixed official oracle observation


## Follow-up — directional quote boundaries and parallel literal lists (2026-12-24 JST)

Adopted implementation [`7921624092277791a4d7c33358a37a4fa20b7cf9`](https://github.com/gatchimuchio/MINIDORA-BETA/commit/7921624092277791a4d7c33358a37a4fa20b7cf9). [Native CI](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51416933263): Linux, Windows and sanitizer jobs passed; 1,940 dialogue turns passed locally. [Actual WebRun CI](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51416933279) all jobs passed. [Fixed official oracle CI](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51416974924) all three scoring jobs passed.

| Metric | Previous main | This revision | Target |
|---|---:|---:|---:|
| CoQA EM | 1.4% | 1.4% | 98.4373042715771% |
| CoQA F1 | 2.2% | 2.2% | 99.57025394870787% |
| Multi-IF pooled four-metric mean | 17.211598995086995% | 17.211598995086995% | 100% |
| COLLIE | 2078/2080 | **2080/2080 (100%)** | 2080/2080 |

COLLIE passes all 2,080 official instances, all categories, with the unchanged public checker and normal API. Every other official aggregate group metric retained. All 23,510 ordinary API inputs returned without rejection or transport error. Quoted literal list parsing now distinguishes directional opening/closing quote boundaries and preserves parallel operand cardinality without requiring repeated explicit paragraph counts. Supplied literal punctuation is retained and is not required to be a grammatical standalone sentence. An initial broader alternative-tokenization candidate regressed on c14 (1,869/2,080 overall) and was discarded; the adopted bounded alternative path retains already valid greedy parses except for structurally collapsed single-operand parallel lists. No benchmark items or answers embedded and no checker modification. COLLIE target met; CoQA and Multi-IF targets remain substantially unmet; R01–R13 OPEN, BETA_COMPLETE=false.

[Aggregate evidence](evidence/oracle-observation-20261224-directional-quote-list/aggregate.json).
