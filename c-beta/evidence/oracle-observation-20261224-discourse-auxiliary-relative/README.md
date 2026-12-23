

## Follow-up — discourse reference, auxiliary and relative roles (2026-12-24 JST)

Adopted implementation [`838192c28820f95f7bc4fed5826e936f9ea3d666`](https://github.com/gatchimuchio/MINIDORA-BETA/commit/838192c28820f95f7bc4fed5826e936f9ea3d666). Adds nominal possessive/of relationships, compatible human antecedents, aspect-aware passive/progressive/perfect role binding, relative defining questions, and terminal name references in prior questions. Corrects destination-as-person extraction. [Native CI](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51433742613), [actual WebRun CI](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51433742706) and [fixed official oracle CI](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51433803369) all passed; 2,009 dialogue turns and direct assertions passed.

| Benchmark | Previous | Current | Target |
|---|---:|---:|---:|
| CoQA EM / F1 | 1.6 / 2.5% | 1.6 / 2.5% | 98.4373 / 99.5703% |
| Multi-IF pooled | 17.2610% | 17.2610% | 100% |
| COLLIE | 2080/2080 | 2080/2080 | 100% |

Children's stories F1 increased 4.8 to 4.9; all other reported group scores preserved. Internal closure decreased 349 to 348, an internal resolution diagnostic rather than official correctness. The overall CoQA score is unchanged; full natural-language understanding and Multi-IF constraint composition remain incomplete. No checker, dataset, answer references, legacy implementations or decision core changed.

[Aggregate evidence](aggregate.json).
