# Fixed independent oracle — Literal positions and source actions

## Follow-up — Literal positions and source actions (2026-12-24 JST)

Intermediate implementation [`0edef8bfbbc8a059c6cded77614475cce8d85658`](https://github.com/gatchimuchio/MINIDORA-BETA/commit/0edef8bfbbc8a059c6cded77614475cce8d85658): [native CI](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51389598061) passed; [official fixed oracle](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51389700969) passed all three jobs; [live WebRun](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51389598309) two jobs passed, general-index live failed with HTTP 202 and invalid HTTP 200 provider responses, retry queued when subsequent revision was tested. This intermediate was not separately adopted on main.

Adopted implementation [`ef61af86c057906b6245c2e704784266cb0b4a3f`](https://github.com/gatchimuchio/MINIDORA-BETA/commit/ef61af86c057906b6245c2e704784266cb0b4a3f). [Native CI](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51391537249) Linux, Windows and sanitizers passed; 1,815 native dialogue turns passed locally. [Actual WebRun CI](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51391536992) all three jobs passed. [Official fixed oracle CI](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51391727881) all jobs passed; 23,510 ordinary API turns returned, zero rejects, transport errors and runtime WebRun. Datasets, checkers, knowledge, vocabulary, spelling inventory and lexical hashes retained.

| Official evaluation | Previous main | Intermediate | Adopted | Target |
|---|---:|---:|---:|---:|
| CoQA EM | 1.0% | 1.0% | 1.0% | 98.4373042715771% |
| CoQA F1 | 1.7% | 1.7% | 1.7% | 99.57025394870787% |
| Multi-IF pooled four-metric mean | 17.05255957694054% | 17.05255957694054% | 17.05255957694054% | 100% |
| COLLIE | 2049/2080 (98.50961538461539%) | 2065/2080 (99.27884615384616%) | 2076/2080 (99.8076923076923%) | 100% |

COLLIE +27 cases compared with previous main (+1.29807692307691 percentage points). Ten groups complete; remaining four in c11 54/55, c12 228/229, c14 226/228. Both iterations maintain every official group score. Internal closure: CoQA 226/7983 (previous 221), Multi-IF 1047/13447 (unchanged), COLLIE 2077/2080 (previous 2050). Internal closure is not correctness.

Capabilities: exact lexical position and mention rendering including decimal/grouped numeric tokens, abbreviations and Unicode; multi-sentence terminal literals; compound sentence generation with bounded clause composition; smart apostrophe ownership; independent serialized lexical checks; cumulative title, emphasis, ending and word-count control, with localization of confirmed system provenance labels where necessary. Reading adds complete polar proposition matching with strict coordinate conservation, then explicit actor/action and entity-description span matching and focused proper-noun continuation. Tests include novel synthetic numerical, lexical, source and multi-turn requests; public benchmark item answers are not embedded. Scores indicate that the reading and multi-turn work has not yet raised CoQA or Multi-IF; major deficiencies remain. Aggregate unresolved input structure diagnostics report no individual data or reference strings. Sources and checkers unchanged. R01–R13 OPEN, BETA_COMPLETE=false.

Aggregate CI metadata only; no individual reference or response strings.
