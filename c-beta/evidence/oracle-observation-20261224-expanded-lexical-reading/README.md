# Fixed independent oracle — Expanded independent spelling, grammar and reading spans

## Follow-up — Expanded independent spelling, grammar and reading spans (2026-12-24 JST)

Implementation [`734758740aa1c9141dddc9761645ef9e8661be8a`](https://github.com/gatchimuchio/MINIDORA-BETA/commit/734758740aa1c9141dddc9761645ef9e8661be8a). [Native CI](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51384422563) Linux, Windows and ASan/UBSan/leak passed; 1,803 local native dialogue turns. [Actual WebRun CI](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51384422463) all jobs passed on retry; initial live HTTPS returned HTTP 403 and connection failure. [Fixed official oracle CI](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51384434193): all three jobs passed, 23,510 ordinary API input turns returned, no rejection, transport error or runtime WebRun. Public datasets/checkers, driver source, prior knowledge/vocabulary/lexical data hashes, WEB=0 and scoring policy retained. Supplemental independent spelling inventory digest is pinned in the oracle compilation step.

| Official evaluation | Previous | Current |
|---|---:|---:|
| CoQA EM | 0.5% | 0.9% |
| CoQA F1 | 1.0% | 1.5% |
| Multi-IF pooled four-metric mean | 17.03480947003502% | 17.03480947003502% |
| COLLIE | 1781/2080 (85.625%) | 2040/2080 (98.07692307692308%) |

COLLIE +259 cases (+12.45192307692308 percentage points). Seven groups complete (c01, c03, c04, c06a, c08, c09, c10). Remaining 40: c02 89/98, c05 269/279, c07 266/267, c11 54/55, c12 212/229, c14 226/228. No group aggregate decreased. CoQA all five in-domain source groups improve or maintain both metrics. Internal closure CoQA 172/7983 (was 124), Multi-IF 1064/13447, COLLIE 2041/2080 (was 1782). Internal closure is not correctness.

A separately sourced, public-domain ENABLE2K spelling inventory (April 2000, predates public COLLIE benchmark), all 173,528 lowercase alphabetic entries with reversible front coding, adds the missing broad word resource independent of any benchmark examples. Existing base-word search is preserved; independent inventory and lexically licensed inflections extend coverage. The previous finite grammar is tried first; additional grammatical edges support tense, modals, pronouns, prepositions, number and clause structures. Where the user expressly delegates topic and asks for arbitrary terms, a grammatical coordinated mention sentence may realize those terms without asserting their meanings. Quoted sentence endings and nested paragraph cardinality are verified on the serialized passage. Source-local read span completion aligns typed interrogative and lexical coordinates against user-provided clauses; source provenance is retained and pre-existing conflict/blocking paths are not bypassed. Seven author-created controls added, none removed. No item-specific answer mapping or scoring modifications. Limitations: constrained output may still sound awkward; independent official tokenizer differs from internal span model; multi-turn and multilingual instruction persistence remains inadequate; source extraction still narrow and is not a full semantic reader. CoQA attainable ceiling not established, Multi-IF and COLLIE maximum targets not met. R01–R13 OPEN, BETA_COMPLETE=false.

Aggregate CI metadata only. No item-specific answer or response text.
