# Fixed independent oracle — Typed nested sentences and independent response representation

## Follow-up — Typed nested sentences and independent response representation (2026-12-24 JST)

Adopted implementation [`143cc1a185054da9be4a1c661f8c691129d90853`](https://github.com/gatchimuchio/MINIDORA-BETA/commit/143cc1a185054da9be4a1c661f8c691129d90853). [Native CI](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51400060942) Linux, Windows and sanitizer jobs all passed; 1,843 native dialogue turns passed locally. [Actual WebRun CI](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51400061041) all three jobs passed. [Fixed official oracle CI](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51400106717) all three jobs passed; 23,510 ordinary API turns returned without rejects or transport errors.

| Official evaluation | Previous main | Adopted | Target |
|---|---:|---:|---:|
| CoQA EM | 1.0% | 1.0% | 98.4373042715771% |
| CoQA F1 | 1.7% | 1.7% | 99.57025394870787% |
| Multi-IF pooled four-metric mean | 17.05255957694054% | 17.182093861245416% | 100% |
| COLLIE | 2078/2080 (99.90384615384616%) | 2078/2080 (99.90384615384616%) | 100% |

Every official aggregate group metric retained. Multi-IF pooled prompt strict 7.808433107756377%, instruction strict 26.223885251013407%; English pooled four-metric mean 14.815148328717816% (previous 14.186365484285657%). Third-turn strict remains 0.3374578177727784%. Internal closure: CoQA 226/7983, Multi-IF 1047/13447, COLLIE 2079/2080. Internal closure is not correctness. Two COLLIE c14 cases remain officially incorrect; one now has a generated candidate.

Capabilities: independent response-format decisions can serialize an honest unresolved status (e.g. JSON or quotation) without promoting it to a successful content result, accepting fabricated facts or storing a diagnostic as a factual source. Typed literal grammar prefers structurally complete quoted sentences when the literal-list meaning is ambiguous, preserving original operand bytes and rejecting equal-ranked alternatives. Grounded reading extends finite present and past polarity, explicit negation and class-constrained object gaps. A regression involving polysemous nouns was detected and fixed by requiring compatibility of all source noun senses or explicit lexical class coordinates; no benchmark item solution or checker modification. Multi-IF improvement is primarily first-turn English formatting, not general multilingual content completion. CoQA remains far below its target. R01–R13 OPEN, BETA_COMPLETE=false.

[Aggregate group and execution evidence](aggregate.json).
