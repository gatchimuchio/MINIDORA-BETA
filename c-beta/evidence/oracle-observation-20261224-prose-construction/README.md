# Original example and constrained prose construction — fixed oracle evidence (2026-12-24 JST)

Implementation [`b0af71526a7a2c85e79c98cccc76e40115495970`](https://github.com/gatchimuchio/MINIDORA-BETA/commit/b0af71526a7a2c85e79c98cccc76e40115495970). [Native CI](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51366545685): 1,736 requirement/regression turns; Linux, Windows, ASan/UBSan/leak verification passed. [Actual WebRun](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51366545777): general-index, live HTTPS and Windows-local passed. [Independent fixed-oracle CI](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51366590330): all three scoring jobs passed at the exact implementation revision. All 23,510 input turns returned, zero API rejections, runtime WebRun calls or transport errors during the fixed-oracle run. The fixed datasets, public checker revisions, ordinary API driver source, WEB=0, knowledge/vocabulary digests and evaluation policy were unchanged.

| Official evaluation | Previous main | Current |
|---|---:|---:|
| CoQA EM | 0.5% | 0.5% |
| CoQA F1 | 1.0% | 1.0% |
| Multi-IF pooled four-metric mean | 17.029173234564485% | 17.031691291051548% |
| COLLIE | 102/2080 (4.903846153846154%) | 102/2080 (4.903846153846154%) |

Multi-IF improved by 0.002518056487063 percentage points overall; its first- and second-turn averages fell (23.186146927825433 → 23.170159717593624, 17.204337117267194 → 17.172822695737462), while the third-turn average rose (11.635666117470755 → 11.673476900120868). Strict prompt compliance fell 7.652264445601249% → 7.644827842641481%. Internal closures: CoQA 124/7,983 unchanged; Multi-IF 1,232/13,447 → 1,064/13,447, a reduction of 168; COLLIE 0/2,080 unchanged. Closure is not correctness, and the cause of the aggregate closure loss has not been isolated. These results do not establish overall improvement or a regression-free release. No official benchmark item, answer or checker adaptation was used.

27 additional ordinary API controls passed. A paired author-created development diagnostic (26 turns, including one deliberately impossible request and one rejected amendment) increased 1/26 → 26/26 using the same prompts and independent closure/count/literal/prior-surface checks; its evidence and rechecker are included. It is not held out and does not assess fluency, open-topic depth or general task success. The new construction remains bounded, with a narrow vocabulary of action and adjunct relations. The principal gaps remain semantic interpretation of unrestricted requests, coherent substantive prose spanning multiple sentences, source reasoning, general semantic amendments and retained constraints across turns. Maximum attainable scores and GPT-4-level natural-language dialogue requirements remain unmet. R01–R13 remain OPEN; BETA_COMPLETE=false.

The execution and aggregate JSON files were extracted from successful CI job logs; individual official items, answers and predictions were not used for development. The local development response surfaces are separate from the official result. Run `python check-development.py` to reproduce the paired local score.
