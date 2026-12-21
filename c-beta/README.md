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

## Current work: P01–P05, partial Python-to-C port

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

The complete execution actor, action providers, execution/observation/
verification cycle, instruction admission/dispatch/return, recording/adaptation
of experience, public input route, decision-module packaging, and natural-language
interpretation/generation remain unported. These local contracts are not a
claimed chatbot or GPT-4-level result.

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
```

Borrowed strings in the C interfaces must remain alive through result use;
call the matching free function for owned arrays. All state used by this
checkpoint is caller-supplied; it does not yet implement persistent state. State updates own a separate arena; release with `md_state_update_free`. State and opportunities must be valid projections of the pinned types; this API is not a parser or untrusted-input validator. NUL-free IDs and revision/path/resource integers within unsigned long long are required. Purpose originals use explicit sequence projections. Value normalization accepts explicit typed
representations, not arbitrary Python runtime objects. C callers must supply valid
set/mapping projections. Current resource boundary: 512 recursive value levels and
IEEE 754 binary64 for real values; these are port-specific constraints, not newly
claimed Python equivalence beyond those boundaries.

See [port ledger](PORT_LEDGER.md) for provenance, scope and verification.
