# MINIDORA — new C BETA

**Status: active port in progress; not a completed beta or chatbot.**

The owner froze the previous C17 construction on 2026-12-21 JST.
This independent successor starts from the original Python Beta 1 at
[`fe5822de63644bdaea9208a98046f71684dffae2`](https://github.com/gatchimuchio/MINIDORA-BETA/tree/fe5822de63644bdaea9208a98046f71684dffae2),
the exact dependency declared by nano-dora. The legacy `c/`, Python, and Rust
implementations remain unchanged.

## Requirement

Build a general-purpose, natural-language-only conversational AI in C,
without a neural model, pretrained model or external LLM. Target quality:
GPT-4-level text dialogue. This is an acceptance target, not an observed score.

1. Port the Python baseline and establish behavioral equivalence where applicable.
2. Repackage the ported decision machinery as a module after equivalence.
3. Implement and integrate necessary capabilities. Language processing, vocabulary,
   memory, knowledge and web retrieval are candidates, not a fixed exhaustive list.
4. Evaluate the ordinary text-chat entry end to end against the requested quality.

The number and boundaries of modules may change in response to measured gaps.
No fixed prompt-answer mappings or benchmark answer embedding.

## Current work: P01–P17, partial Python-to-C port

The actual C17 implementation in `src/移植.c` ports local contracts from the
pinned source: dependency reachability, authority gate, recognition validity
against versioned evidence, non-regression and superior-evidence envelopes,
purpose-route construction, and bounded action planning. Recognitions, actions and
results currently enter through typed C structures. The projected planning API
accepts already-qualified node names. P02 also ports canonical typed JSON normalization, SHA-256 value signatures,
and the immutable recognition-value check. P03 adds state/node/document signatures, recognition differences, state
updates, version/history, downstream invalidation and proof-guarded
revalidation. P04 ports the standard action selector, including
discrimination of competing hypotheses and ranking supplied adaptive path
experiences. P05 connects explicit instruction closure and purpose contract
and node signatures/validity to the state boundary. These are tested against
the pinned Python implementations, not the old C version.

P06–P10 port goal observation and the distinct-progress ledger,
instruction admission/maintenance/dispatch/return, the projection and feedback of
action results, future audits, opportunity/specification reconciliation, and
adaptive local and path experience. P11 implements native callback acquisition,
execution, supply and verification boundaries; P12 connects typed route/plan
contracts and full successful-action records. P13 joins these operations into
an executable C normal cycle (`md_run_cycle` in `include/駆動.h`).

P14 ports the finite shortage-expression recognizer and construction of
observation requests, including distinct Unicode code-point ranges, existing
semantic coordinates, scope and time. P15 adds source-document revision
management, case-folded vocabulary lookup and bounded reference-plan reuse,
native observation callbacks, independent validation, source verification,
and separation of competing values. Unicode full-fold mappings are the
1530 C/F entries from Unicode 15.1, all independently checked against the
Python 3.12 Unicode 15.0 runtime; see [Unicode data notice](UNICODE_DATA_NOTICE.txt).
P16 ports draft validation, evidence tickets and dependencies, final
validation, and extractive memory compression with explicit omitted ranges.

P17 connects those contracts to the C normal cycle (`md_run_cycle_ex`,
`md_run_cycle` remains a wrapper without registered observers/verifiers).
It also incorporates structured blocker feedback and repair-state/read
requirements in the same route and selection cycle. Native observers and
verifiers provide typed values/booleans; adoption and state change remain
owned by the C cycle. Tests use fixed fixture callbacks, not learned models
or external LLMs.

The supported cycle now includes trusted registered pure actions, recognition/
observation, original documents, draft/final validation, and memory
compression, alongside state/residual/result goals, budget, authority,
planning, selection, evidence and experience. It is not full actor equivalence:
hypothesis and branch construction, relation rules, automatic formation/replay,
instructions in the actual cycle, finite exploration, resume, persistent
storage and exception/diagnostic construction remain unported or unintegrated.
Unsupported features are rejected rather than silently accepted.
The five elapsed-time fields are zero. Native C callbacks are trusted code,
not an OS sandbox.

P13: 55 runs and 108 full records on the earlier pure-action profile.
P17: 115 runs and 150 full records on recognition/observation, draft/final
validation, rejection, evidence conflict, extraction/compression, and repair
profiles. Full normalized result and both experience sequences matched the
pinned Python actor excluding elapsed-time fields. These comparisons cover
only the tested inputs, not the complete Python actor.

The public natural-language input route, decision-module packaging, language
interpretation/generation and GPT-4-level chat quality are not established.

No chatbot executable is claimed by this checkpoint. No fixed source or test
result from the legacy C implementation is used as proof of equivalence.
The existing Python dependency is the comparison oracle only.

## Build / test

On Linux with a C17 compiler and make:

```sh
make -C c-beta
make -C c-beta test
```

The static port library and native C tests have no Python/LLM dependencies.
For the optional differential harness only, use the pinned Python source
in a separate checkout/path. The comparison imports the original modules
directly and uses generated test cases, not saved answers:

```sh
cc -std=c17 -Wall -Wextra -Wpedantic -Werror -fPIC -shared \
   -I c-beta/include c-beta/src/移植.c c-beta/src/値.c c-beta/src/状態.c -o /tmp/minidora-port.so
PYTHONPATH=/path/to/pinned/python/src python3 c-beta/tests/compare_reference.py /tmp/minidora-port.so
PYTHONPATH=/path/to/pinned/python/src python3 c-beta/tests/compare_values.py /tmp/minidora-port.so
PYTHONPATH=/path/to/pinned/python/src python3 c-beta/tests/compare_state.py /tmp/minidora-port.so
PYTHONPATH=/path/to/pinned/python/src python3 c-beta/tests/compare_selection.py /tmp/minidora-port.so
PYTHONPATH=/path/to/pinned/python/src python3 c-beta/tests/compare_instruction.py /tmp/minidora-port.so
PYTHONPATH=/path/to/pinned/python/src python3 c-beta/tests/compare_cycle_parts.py /tmp/minidora-port.so
PYTHONPATH=/path/to/pinned/python/src python3 c-beta/tests/compare_native_cycle.py /tmp/minidora-port.so
PYTHONPATH=/path/to/pinned/python/src python3 c-beta/tests/compare_observation.py /tmp/minidora-port.so
PYTHONPATH=/path/to/pinned/python/src python3 c-beta/tests/compare_extended_cycle.py /tmp/minidora-port.so
```

Borrowed strings in the C interfaces must remain alive through result use;
call the matching free function for owned arrays. Initial state and experience are caller-supplied; the cycle returns the updated
state and experience but does not yet implement persistent storage. State updates own a separate arena; release with `md_state_update_free`. State and opportunities must be valid projections of the pinned types; this API is not a parser or untrusted-input validator. NUL-free IDs and revision/path/resource integers within unsigned long long are required. Purpose originals use explicit sequence projections. Value normalization accepts explicit typed
representations, not arbitrary Python runtime objects. C callers must supply valid
set/mapping projections. Current resource boundary: 512 recursive value levels and
IEEE 754 binary64 for real values; these are port-specific constraints, not newly
claimed Python equivalence beyond those boundaries.

See [port ledger](PORT_LEDGER.md) for provenance, scope and verification.
