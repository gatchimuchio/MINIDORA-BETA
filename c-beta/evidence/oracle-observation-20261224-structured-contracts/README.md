# Fixed independent oracle — Structured contracts and narrative actors

## Follow-up — Structured contracts and narrative actors (2026-12-24 JST)

Adopted implementation [`fbc55b872fbf5ce7dde29270dc41db07eabbe642`](https://github.com/gatchimuchio/MINIDORA-BETA/commit/fbc55b872fbf5ce7dde29270dc41db07eabbe642). [Native CI](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51394350535) Linux, Windows and sanitizers all passed; 1,820 native dialogue turns passed locally. [Actual WebRun CI](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51394350579) all three jobs passed. [Official fixed oracle CI](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51394362670) all three jobs passed; all 23,510 ordinary API turns returned, zero rejects, transport errors and runtime WebRun.

| Official evaluation | Previous main | Adopted | Target |
|---|---:|---:|---:|
| CoQA EM | 1.0% | 1.0% | 98.4373042715771% |
| CoQA F1 | 1.7% | 1.7% | 99.57025394870787% |
| Multi-IF pooled four-metric mean | 17.05255957694054% | 17.05255957694054% | 100% |
| COLLIE | 2076/2080 (99.8076923076923%) | 2077/2080 (99.85576923076923%) | 100% |

Every official group metric retained; c11 55/55 (+1), c12 228/229, c14 226/228. Internal closure: CoQA 226/7983, Multi-IF 1047/13447, COLLIE 2078/2080. Internal closure is not correctness. Capabilities: independently verified numbered sections with nonempty bodies, terminal postscript and indexed paragraph first-word control; bounded nested literal parsing and long word-count clause composition; explicit dominant narrative actor inference with ambiguity rejection and exact subject/action alignment. The fixed oracle results show progress in COLLIE only; CoQA and Multi-IF remain substantially below their targets. No benchmark item solutions or checker modifications. R01–R13 OPEN, BETA_COMPLETE=false.

