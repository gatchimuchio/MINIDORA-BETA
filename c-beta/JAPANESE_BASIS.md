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


## 日本語基底能力の直接拡充 — 後続施工

以前の正準化は座標ラベルの移行であり、日本語の一般的な文書意味処理を完成させたものではなかった。
この施工では、英語文への変換を経由せず、日本語の入力に対して以下の独立能力を実装する。

| 能力 | 原文から処理する座標 |
|---|---|
| 事象・属性・存在 | 主体、作用、対象、起点、到着点、場所、手段、時刻、様態、同行者、結果、原因、話題、到達点、所有、属性、相・時制・極性 |
| 数量・比較 | 日本語数量表現、全角数字・漢数字、相互換算可能な単位、集約、差、割合、比較、矛盾 |
| 集合・時間 | 明示された有限集合の演算、所属、包含、暦日、時刻、時間差、前後、順序 |
| 出力条件 | 日本語で所有を明示された全体または各文・段落・行・項目の個数範囲、引用文字列、文字列数、境界 |
| 実用文書 | 26文書種別の要求座標、対象、目的、主体、条件、根拠、受入、停止、変更、その他の明示項目 |
| 知識 | 日本語正準概念の分類、定義、用途、原理、式、単位、入出力、構成、制約等 |

明示した演算は既存の日本語/英語単一属性抽出に落とさない。直接の原文読解が確定できない場合は既存の適用可能な能力を保全し、競合は停止する。
文書内引用や未指定項目から事実・承認・外部作用を生成しない。
判断コアの構造と採否は変更していない。C17の意味構造の全体を日本語JSONL契約に統一したという完成宣言ではない。
現行CoQA・Multi-IF・COLLIEの得点は旧版の観測であり、この日本語拡充のスコアとはみなさない。

独立能力試験1,532件合格、既存回帰を含む170試験プログラム合格（会話2,279ターン）。[ローカル施工証拠](evidence/japanese-native-expansion/local.json) に、知識増設によって前提が変わった欠損根拠試験の扱いと未測定範囲を記録した。
