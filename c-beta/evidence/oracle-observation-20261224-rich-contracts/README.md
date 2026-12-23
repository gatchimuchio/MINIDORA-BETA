# Fixed independent oracle — Rich output contracts and expanded spelling coverage

## Follow-up — Rich output contracts and expanded spelling coverage (2026-12-24 JST)

Implementation [`7697022fd3b198ca82b8bc2e5b5b3210734c5b92`](https://github.com/gatchimuchio/MINIDORA-BETA/commit/7697022fd3b198ca82b8bc2e5b5b3210734c5b92). [Native CI](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51387506832) Linux, Windows, sanitizers and leak checks passed; 1,803 existing dialogue turns passed locally. [Actual WebRun CI](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51387506634) all three jobs passed. [Official fixed oracle](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51387572545) all jobs passed, 23,510 ordinary input turns returned, zero rejected, transport errors or runtime WebRun. Dataset, checker, prior vocabulary, knowledge and lexicon pins retained; supplemental spelling resource hashes checked.

| Official evaluation | Previous | Current | Target |
|---|---:|---:|---:|
| CoQA EM | 0.9% | 1.0% | 98.4373042715771% |
| CoQA F1 | 1.5% | 1.7% | 99.57025394870787% |
| Multi-IF pooled four-metric mean | 17.03480947003502% | 17.05255957694054% | 100% |
| COLLIE | 2040/2080 (98.07692307692308%) | 2049/2080 (98.50961538461539%) | 100% |

CoQA theoretical ceilings are exact per-turn maxima averaged over all 7,983 dev turns, separately for EM and F1, under the pinned official leave-one-out scoring rule. For multiple references the objective is ((n-1)*maximum + second maximum)/n; EM follows normalized reference multiplicity, and F1 is optimized over reference pairs and candidate token length by sorting additive overlap marginals. An isolated post-scoring script emits only aggregate ceilings, never candidate strings or per-turn scores. The calculation was cross-checked via exhaustive synthetic inputs against the unmodified checker.

COLLIE: eight groups complete (c01, c02, c03, c04, c06a, c08, c09, c10). Remaining 31: c05 269/279, c07 266/267, c11 54/55, c12 212/229, c14 226/228. No official aggregate group metric decreased across the three evaluations. Multi-IF pooled prompt-strict 7.652264445601249%, third-turn prompt-strict 0.3374578177727784%; improvement is small. Internal closure (not correctness): CoQA 221/7983, Multi-IF 1047/13447 (previous 1064; decreased while official scores increased), COLLIE 2050/2080.

Capabilities: multi-turn formatting constraints for titles, Markdown highlight, keyword lists, word frequencies, word-count bounds and terminal phrase; the output verifier measures rendered surfaces. Expanded lexical spelling inventory adds 90,005 distinct alphabetic entries from the independently sourced public-domain YAWL 0.2 (April 2000), after ENABLE2K, with case projection for explicit positions. Grammar extends coordinated mentions, repeated operands and search range. Reading adds irregular word morphology, explicit person/description spans and fronted causal clauses. An experimental polar fallback was removed after native tests detected incorrect inference of completed action from intent; the established conflict handling is preserved. No item-level answer data embedded and no checker modification. Limitations: title/highlight realization and multilingual/multi-turn instruction following are incomplete; source-local reading remains far below theoretical ceiling; 31 COLLIE constraints remain. R01–R13 OPEN, BETA_COMPLETE=false.

Aggregate CI metadata only; no individual reference or response strings.
