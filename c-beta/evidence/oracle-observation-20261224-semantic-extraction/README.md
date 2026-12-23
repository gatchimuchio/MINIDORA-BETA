# Source semantic extraction — fixed official observation

Exact product implementation: [`1a3dca5324b0e85a56367fc9d5ee97651d114740`](https://github.com/gatchimuchio/MINIDORA-BETA/commit/1a3dca5324b0e85a56367fc9d5ee97651d114740). The independent checker workflow uses the pinned original CoQA, Multi-IF and COLLIE datasets and public scorers, and invokes the ordinary C API. No evaluation item text or answers were used for development or retained here.

- [Native CI](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51435606452)
- [Live WebRun CI](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51435606627)
- [Fixed official oracle CI](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51435673779)
- [Aggregate results](aggregate.json)

CoQA 1.9 EM / 2.9 F1; Multi-IF 17.260954664571525% pooled; COLLIE 2080/2080. All official groups preserved or improved versus the preceding main. The initial index-guard failure blocked adoption; the fixed revision was verified independently. CoQA and Multi-IF remain incomplete.
