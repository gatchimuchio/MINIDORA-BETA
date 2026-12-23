# Japanese canonical meaning audit — 2026-12-24 JST

## Observed defect and migration

C-beta's inherited decision-state machinery uses Japanese state and recognition
keys. Registered entity aliases already mostly use Japanese canonical values.
However, the property vocabulary used English relation IDs, the bilingual
event vocabulary used English predicate IDs, and the explicitly registered
state and relational-term families also used English IDs. As a result,
downstream processing did not consistently operate on Japanese canonical
coordinates.

The implementation migrates the canonical column of 379 vocabulary rows
(76 distinct registered event predicates, 22 states, 6 relational terms and
the relation vocabulary), and the relation column of 433 built-in knowledge
rows. It also migrates the parsing results, relation lookups, state concepts,
event-role and inverse-transfer normalization, story planning, explanation,
composition, reverse retrieval and the common decision coordinate.

Examples: `definition → 定義`, `is_a → 分類`, `buy → 買う`,
`operating-state → 状態：稼働中`, `past → 過去`.

The previous alias equivalence classes are preserved; this is not a translation
of C identifiers or a new synonym-guessing algorithm. English morphology,
English output, original source spans, proper names, quoted text and
unregistered vocabulary must not be translated speculatively. The legacy
TSV relation IDs, including unregistered custom bilingual companion keys
and previous case-insensitive comparisons, remain accepted at the input
boundary. Persistent memory retains its existing external TSV contract.
New tests inspect the actual canonical keys, bilingual equivalence,
source retention, and old-memory round trips.

## Remaining work, not a completion declaration

- The known canonical vocabularies and the associated decision paths above
  now use Japanese keys. General open propositions still preserve their
  source-language content.
- The English document graph and several reading routes still use English
  lexical lemmas/spans directly for proposition alignment. WordNet's
  language-independent sense IDs are retained, but the complete general
  document-semantic representation has not yet been unified with the
  Japanese event representation. This is the next source-reading priority.
- The runtime uses in-memory C meaning structures and the existing
  decision-value machinery; the entire general dialogue pipeline is not yet
  proven to realize one common Japanese JSONL semantic contract.
- There is no claim of unrestricted Japanese or multilingual semantic
  competence. Frozen C, Python and Rust versions are unchanged.

Benchmark scores remain observations of the precise tested revision, not
proof of completion.

## Verification

Final implementation: [`2afb69a89807588027442f099b2ba4121694a986`](https://github.com/gatchimuchio/MINIDORA-BETA/commit/2afb69a89807588027442f099b2ba4121694a986). [Fixed official aggregate evidence](evidence/japanese-canonical-20261224/aggregate.json), [native CI](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51424435883), and [live WebRun CI](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51424435826). All three benchmark scores and groups were retained. The initial live-HTTPS external response failure and successful single-job retry remain recorded.
