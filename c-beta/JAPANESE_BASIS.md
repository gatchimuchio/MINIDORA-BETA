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


## 第2段 — 日本語基底での独立能力増設（2027-01-01 JST）

| 能力群 | 操作・保持範囲 |
|---|---|
| 複文・談話 | 因果・目的・前後・並列・対比、複数前提と符号付き命題、引用発話と現実発生の区別、採用済み根拠への照応 |
| 有限関係グラフ | 軸方向、明示的移動経路・最少区間、所有・依存・親族・所属・構成・管理、必要/十分/排他/全称/存在等の型付き推論 |
| 登録知識構成 | 同一対象・関係の値、複数対象・観点の完全一致比較、分類辺経路、登録属性の条件積、入出力値連鎖、正確な既知の主語と関係の優先束縛 |
| 原文変換 | 見出し、分類、記録、発話の明示座標と文順を保存。断定形や許可・完了等の記述を世界事実・外部操作の確定に転用しない |
| 数量公式 | 37種類の物理・幾何・電気・熱・流体・化学の寸法付き式。単位を各変数の次元へ束縛し、指定された一未知変数を求解。非負の量・適用仮定・分母/一意性・有限精度を制約として保持 |
| 正準知識 | 3,070事実、651語彙、695概念（うち新規620）。既存座標を上書きしない。基礎知識、元素・行政地理・SI単位、および独立領域の定義・原理・式等 |

通常資料入口と一般会話入口に能力を接続した。明示の関係/命題操作の所有が成立する場合は、未確定時に単純語彙抽出へ退行しない。競合する根拠は採用しない。
数量・集合・時間の既存経路と単一格経路を保持。外部検索・判断コアの契約は不変。自然文全域、意味契約全域、現行版の公式ベンチマーク成績は未実証。
[ローカル施工証拠](evidence/japanese-native-expansion-2/local.json) に実測と方法を記録する。


## 第3段 — 日本語基底の能力増設（2027-01-01 JST）

| 能力群 | 実装された操作 |
|---|---|
| 日本語形態・格 | 五段・一段・サ変・カ変の680辞書形、音便、態・相・時制・否定・補助、受身/使役/可能、連体/分裂文、保全された格と原文根拠による射影 |
| 表形式資料 | CSV/TSV/Markdown/項目別記録、型/単位、条件選択、集計、順位、明示キー結合、グループ、時系列、欠損・重複・矛盾の区別 |
| 実務・数学演算 | 工程CPM、要求適合追跡、論証の支持/反証、重み付き評価、資源、責任、最小被覆、ネットワーク最大流、状態機械、最短経路、二部マッチング、0/1ナップサック、数値連立一次方程式、ベイズ則、線形回帰 |
| 創作 | 明示設定、20ジャンル、3〜12場面、視点・展開・終結、脚本・日記・寓話。創作は世界事実や利用者実績に転用しない |
| 文法生成 | 辞書形と明示語形指定による動詞・形容詞・形容動詞の活用、限定された尊敬・謙譲・丁重語対応 |
| 数量公式 | 力学・天体・材料37式、電磁気・光学34式、流体・熱・化学31式を追加し、元37式と合わせ139式。明示次元、SI換算、非負の適用域、有限精度、同一の一未知数求解。 |
| 正準知識 | 14,385事実、3,138語彙、3,109新規対象概念、既存バイト列保持。Unicode 15.1.0の常用漢字2,136字に関する資料値と正準分類、194か国の地理・規格識別値、広域の一般知識。 |

新しい能力群は原文と明示条件から候補を構成し、通常対話入口に接続する。
厳密な操作所有では未確定時に既存の単一語彙抽出へ落とさない。既存グラフ・談話操作の所有を保全する。
未観測の根拠、暗黙の主体、未指定の権限・現場条件を補完して事実としない。
[入力契約・適用上限・例](JAPANESE_OPERATIONS.md) と [施工証拠](evidence/japanese-native-expansion-3/local.json) 参照。
公式測定とは別に、決定論の能力実装を継続する。BETA_COMPLETE=false。
