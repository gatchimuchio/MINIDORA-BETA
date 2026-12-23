# Fixed independent oracle — Multilingual lexical maps and stable sentence boundaries

## Follow-up — Multilingual lexical maps and stable sentence boundaries (2026-12-24 JST)

Adopted implementation [`de87231dcb74641aa71ab21a24af5e49a09660e5`](https://github.com/gatchimuchio/MINIDORA-BETA/commit/de87231dcb74641aa71ab21a24af5e49a09660e5). [Native CI](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51398492780) Linux, Windows and sanitizer jobs all passed; 1,836 native dialogue turns passed locally. [Actual WebRun CI](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51398492751) all three jobs passed. [Fixed official oracle CI](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51398566180) all three jobs passed, 23,510 ordinary API turns returned without rejects or transport errors.

| Official evaluation | Previous main | Adopted | Target |
|---|---:|---:|---:|
| CoQA EM | 1.0% | 1.0% | 98.4373042715771% |
| CoQA F1 | 1.7% | 1.7% | 99.57025394870787% |
| Multi-IF pooled four-metric mean | 17.05255957694054% | 17.05255957694054% | 100% |
| COLLIE | 2077/2080 (99.85576923076923%) | 2078/2080 (99.90384615384616%) | 100% |

All prior official aggregate group scores are retained. COLLIE c12 229/229, c14 226/228; eleven groups complete. CoQA internal closure 226/7983, Multi-IF 1047/13447, COLLIE 2078/2080. Internal closure is not correctness. A preceding candidate [`d177ff0`](https://github.com/gatchimuchio/MINIDORA-BETA/commit/d177ff0df938db43e6d0ef7a58ad735f31b48045) increased Multi-IF pooled overall to 17.055557116925264%, but decreased some strict metrics and Russian-language metrics; it was not adopted. The regression-causing broad segmentation/contract routing was narrowed.

Capabilities: seven independently sourced [Open Multilingual Wordnet lexical maps](../../data/multilingual-lexicon-NOTICE.md) provide language-specific concept lookup and word translation for French, Italian, Portuguese, Spanish, Russian, Hindi and Chinese, including explicit source language and sense ambiguity; missing equivalents are stated, not invented. The maps are lazy-loaded, native C17, and not models. This does not establish unrestricted multilingual generation. Source reading adds exact actor, morphological verb, particle and adjunct constraints for object gaps, preserving ambiguity. Generation preserves sentence boundaries for potentially abbreviated terminal words. The fixed oracle shows progress in COLLIE only. No item-level benchmark answers or checker modifications; aggregate diagnostics are separate from grading. R01–R13 OPEN, BETA_COMPLETE=false.

[Aggregate group and execution evidence](aggregate.json).
