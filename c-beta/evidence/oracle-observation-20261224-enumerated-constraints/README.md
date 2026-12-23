# Fixed independent oracle observation — Enumerated compositional constraints

## Follow-up — Enumerated and quantified compositional constraints (2026-12-24 JST)

Implementation [`b67e52ffcb9ad8c4b655c448d0a656d521f83cc1`](https://github.com/gatchimuchio/MINIDORA-BETA/commit/b67e52ffcb9ad8c4b655c448d0a656d521f83cc1). [Native CI](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51382021559): Linux, Windows, ASan/UBSan/leak checks passed; 1,796 native dialogue requirement/regression turns. [Fixed official oracle CI](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51382013998) scored all 23,510 ordinary API input turns, zero rejections, transport errors or runtime WebRun calls; all three jobs passed. [Actual WebRun CI](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51382021547): all three jobs passed on retry; the first general-index run failed with HTTP 200 invalid search response, while the identical source tree with audit workflow passed its live checks. Datasets, upstream checkers, ordinary API driver source, knowledge and vocabulary, WEB=0 and evaluation policy retained.

| Official evaluation | Previous | Current |
|---|---:|---:|
| CoQA EM | 0.5% | 0.5% |
| CoQA F1 | 1.0% | 1.0% |
| Multi-IF pooled four-metric mean | 17.03480947003502% | 17.03480947003502% |
| COLLIE | 370/2080 (17.78846153846154%) | 1781/2080 (85.625%) |

COLLIE +1,411 cases, +67.83653846153846 percentage points; 299 remain. Six groups are complete: c01 100/100, c04 113/113, c06a 108/108, c08 36/36, c09 274/274, c10 286/286. Remaining: c02 63/98, c03 6/7, c05 185/279, c07 195/267, c11 54/55, c12 212/229, c14 149/228. No group aggregate fell. Internal closures: CoQA 124, Multi-IF 1064, COLLIE 1782. Closure does not establish correctness.

The [redacted public requirement-shape audit](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51380554012) and upstream public constraint renderer specify enumerated clauses, ordered positions and respective values, exact/minimum cardinality, nested sentence word lengths/counts, paragraph minimum sentence counts and literal sentence endings. The runtime now compiles these operations compositionally, including quoted operand preservation and backwards grammar viability followed by forward candidate construction and independently verifying the serialized output. Ten added author-created API tests pass; no benchmark answer or checker change. This is a broad capability gain under the official requirements, not general prose quality validation. Dictionary coverage, grammatical positional feasibility, arbitrary literals, quote and punctuation handling, and unconstrained search limits remain gaps. CoQA and Multi-IF require substantial additional reading and retained multi-language constraint capabilities. The CoQA attainable ceiling is not established; Multi-IF/COLLIE 100% targets are not met. R01–R13 OPEN, BETA_COMPLETE=false.

Files in this directory contain only aggregate scores and execution metadata from CI. No per-item answer or response content.
