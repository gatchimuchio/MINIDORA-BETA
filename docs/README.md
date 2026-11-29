# MINIDORA-BETA — Documentation Map

This directory is the English public navigation layer. Runtime implementation and existing Python contracts retain Japanese names and semantics.

| Topic | Start here | Claim boundary |
|---|---|---|
| Installing and examining the original Python Beta 1 | [English onboarding](ENGLISH_ONBOARDING.md) | Controlled sample and selected regressions only |
| Japanese public API names and external use | [API and terminology](API_GUIDE.md) | Explanatory mapping, not translated runtime symbols |
| Earlier whole-system redesign | [Historical design register](redesign/README.md) | Design record |
| Every capability and missing acceptance route | [Capability register](redesign/02_CAPABILITY_REGISTER.md) | Status labels do not imply general E2E success |
| Historical R2 specification | [System specification](redesign/01_SYSTEM_SPECIFICATION.md) | R2 logical contract retained as a design record |
| Frozen Rust BETA and earlier construction plans | [Rust Windows and Linux quickstart](../rust/README.md#launch-the-frozen-rust-snapshot), [construction history](../rust/audit/construction/README.md) and [historical implementation observations](../rust/audit/IMPLEMENTATION_STATUS.md) | Frozen source snapshot. The v6.3 implementation plan ended unfinished. |
| Independent evidence and dated history | [Verification contract](redesign/05_VERIFICATION_AND_EVIDENCE.md), [lineage](redesign/06_LINEAGE_AND_DECISIONS.md) | Historical results not promoted to beta/future scores |
| Release preservation, publication and contribution | [Source lock](../SOURCE_LOCK.md), [acceptance](../BETA_READINESS.md), [docs revision](../DOCS_REVISION.md), [publication boundary](../PUBLICATION_BOUNDARY.md), [contributing](../CONTRIBUTING.md) | Original frozen artifacts unaffected by documentation |

Public-facing material must describe observable contracts and scope without exposing private HDS theory or complete internal-theory reconstruction maps.

