# Fixed-oracle aggregate observation — cross-owner source questions

Implementation [`9fc9e06d46b469d7719f4e10be59b5d06e3edff8`](https://github.com/gatchimuchio/MINIDORA-BETA/commit/9fc9e06d46b469d7719f4e10be59b5d06e3edff8). [Native CI](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51343453456): 1,556 independent requirement/regression turns; all Linux, Windows, ASan/UBSan/leak jobs passed. [Actual WebRun](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51343453487): all live general-index, HTTPS and Windows-local jobs passed. The previously reported general-index HTTP 202 failure of the preceding development integration also cleared on its [main CI](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51341159962); the [main native CI](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51341159742) passed. [Independent fixed-oracle CI](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51343640590): all three scoring jobs passed, with the same fixed public datasets, checkers, ordinary API, WEB=0, lexical digest and seed. All 23,510 input turns returned; zero API rejections, runtime WebRun calls or transport errors. CoQA EM 0.5%, F1 0.9%; Multi-IF pooled four-metric mean 17.01160254990843%; COLLIE 102/2080 (4.903846153846154%). All official aggregate scores and internal closures (109/7,983; 1,232/13,447; 0/2,080) remain unchanged; internal closure is not correctness. Maximum attainable scores remain unmet.

| Official evaluation | Previous main | Current |
|---|---:|---:|
| CoQA EM | 0.5% | 0.5% |
| CoQA F1 | 0.9% | 0.9% |
| Multi-IF pooled four-metric mean | 17.01160254990843% | 17.01160254990843% |
| COLLIE | 102/2080 (4.9038%) | 102/2080 (4.9038%) |

Only aggregate and execution receipts from CI are retained. Original official inputs and expected answers were not used as implementation material. Artifacts: [CoQA](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51343640590/artifacts/17667466957), [Multi-IF](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51343640590/artifacts/17667760769), [COLLIE](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51343640590/artifacts/17665249700). Native and live-network verification are separate from oracle scoring. No maximum score achieved.
