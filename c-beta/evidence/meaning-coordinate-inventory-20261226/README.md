# 読解能力資産・意味座標の現物棚卸し（2026-12-26）

## 範囲・方法・判定の限界

- 対象は走査時に存在した `c-beta/src/chat_*.c` の全ファイル。並行施工中のファイルを含む。各行のSHA-256を観測時点の識別子とし、後続の差分と区別する。凍結済み旧実装・判断コア・採点器・ベンチマーク資料の閲覧/変更は行っていない。
- `source-inventory.tsv` は**ファイル単位の全数台帳**。実装内容、非static定義候補と開始行、局所型・struct座標の抜粋、include、同ディレクトリの他C実装への関数呼出、解析/証明/既存読解/共通グラフAPIへの直接呼出を列挙する。機能分類はコード内の構造・公開入口・実装コメントとの照合による。すべての内部経路の動作を証明したものではない。
- `provider-entrypoints.tsv` は読解公開入口の関数単位台帳（`reading_*` / `doc_graph_*` の非static関数定義候補、開始/終了行、分類、直接呼出）。
- `summary-static.tsv` は集計。定義候補の数はコメント・文字列を除いたトップレベルのC構文走査による。リンクされたシンボル数ではなく、プリプロセッサ分岐/関数ポインタ/マクロ生成/importされたinline関数などは不完全にしか観測できない。依存列の「—」は直接検出なしであり、能力未接続や根拠なしを単独で証明しない。分類・移行先は作業案である。
- 読解公開入口ファイル163個のうち、独立した解析/抽出呼出候補を153個、他読解入口直接呼出を45個、`evidence_add` 直接呼出を56個で検出。これらの検出は重複する。ヘッダのinline関数経由の再パース/根拠供給は別に存在する（以下に具体例）。
- 静的棚卸しの結果、旧読解経路161ファイルを「共有frameへの直接出力未確認」とした。**未接続・未確認を移行済としない。** 一方、共有基盤の現物実装および接続は確認したが、その構造が全旧能力と等価であること、性能が改善したことはこの棚卸しで未測定。単に旧読解能力を削除する提案ではない。

## 実物から確認した三つの座標形

| 座標形 | 現物 | 保持している情報 / 次の境界 |
|---|---|---|
| 原文節グラフ | `chat_docgraph.c` の `Clause`、`DiscourseEdge`、`DocCursor` | 参与者別role、述語、時制・相・法・否定、別名、補文、複数役割、原文、談話辺。採用位置をcursorで保持。内部の照合・補完入口も残存。 |
| 旧名詞観測 | `chat_reading.h` の `ReadObservation` | subject/value/relation/source、種別、時制、否定。相・様態・作用域・原文byte座標・依存を独立欄として持たない。旧原文文字列から再推定する場合がある。 |
| 共有意味座標 | `chat_hds_meaning.h`、`chat_hds_meaning.c`、アダプタ群 | `HmFrame` / `HmRequest` / `HmGraph` を別々に保有。原文証明と派生親索引、述語/役割、時制/作用域/否定の保持。各能力固有の精度・量化範囲・事象個体性は別途照合・拡張が必要。 |
| 根拠授受の出口 | `chat_text.c:evidence_add`、`include/判断.h:MdDecisionEvidence` | 値、出所、原文/計算記録、版の**4文字列**を複製。これらは判断入口の契約。内部のrole、作用域、依存索引、派生経路を独立型としては渡さない。根拠の原文文字列保持と内部座標の保持は異なる。 |

共通観測から根拠候補への内部表現の再構築を優先し、根拠授受の既存契約と判断コアを保全する。旧資料読解経路への互換性を残したまま能力単位で置き換えを検証する。

## 読解経路の具体的監査

下表の関数名・構造体名は上記全数台帳のソース・SHA-256・開始行から追跡できる。コード境界の情報を「保持」「型として保持されない」「未確認」に分け、実際の誤答を観測したと読み替えない。

| 能力群 / 実装例 | 確認した現行経路・保持 | 共有化で再構成する対象 |
|---|---|---|
| 主体照応: `chat_exp2_context_coreference.c` | `ECCFrame` がactor/lemma等、`ECCPick` がvalue/proof/conflict/polarを保有。合成文 `source.s` を `reading_registry_raw` に渡し、`reading_raw_proof_valid(source.s,&e)` を検査。最終段は原文連鎖のproof付きEvidence。 | 同一性/参照先の束縛を元frameのroleに接続する。合成文字列への再パースを除き、各参照元の索引と当該事象を分けて保持。 |
| 非連続・複数照応: `chat_exp5_ref_chain.c`、`chat_exp5_ref_private.h:r5_project` | 局所文脈窓と `R5Mentions` / actor / object、原文範囲。主体/対象を別々に置換したsyntheticをinline関数に渡す。同関数はexp4/exp5直接経路、polar/span、registry rawを段階的に再呼出。原文範囲に戻してEvidence化する。 | 共有の参照候補・由来ID・作用範囲を保持し、資料自体は書き換えない。複数参照の候補数・文境界・不明停止を旧処理と照合。 |
| 注釈・表記: `chat_exp2_source_parenthesis.c`、`chat_exp_typography.c` | 注釈除去・可逆表記の仮想文を旧読解器へ再投入し、原文の根拠を復元。前者は `reading_registry_raw_status(k,s,q,...)` の後に元注釈付きdocumentを追加する。 | 表記byte写像、原文観測範囲、注釈の有効性を前処理層の別情報にする。証明用原文は不変。 |
| 前置詞疑問・質問回復: `chat_exp2_query_coordinates.c`、`chat_exp_query_repair.c`、`chat_read_request_forms.c` | 表層疑問を置換/再構成し、旧プロバイダーで原文を再照合。前者は `reading_registry_raw_status(k,b,c.s,...)`。 | 原要求を保持した `HmRequest` の追加仮説とし、roleのgap/前置詞/時制/限定を共通座標化。原要求と生成疑問の意味同一性を検査。 |
| 文法観測: `chat_exp4_source_views.c`、`chat_exp4_source_{coordination,apposition,participle,subordinate}.c` | 各観測形が `reading_exp4_source_project` へ送られ、同関数は直接・拡張・複数registry等を処理した後、元の資料と競合を照合。 | 解析能力を共通観測側に移す。有限並列・仮定/報告・被修飾名詞・原文節範囲をframe/辺として保持。仮想文の読解器横断再実行を減らす。 |
| 能受動・名詞化: `chat_exp4_wh_frames.c`、`chat_exp4_wh_nominal.c`、`chat_exp5_wh_reduced.c` | `W4Frame` 等によるactor/patient・受動・有限述語・前置要素の局所型。名詞関係や縮約節から独立回答を作る。 | 旧文法が認識した役割を観測器として公開。能受動の役割と文法視点を混同せず共有frameを使う。名詞役割の適用範囲は明示関係に限定。 |
| 親族・場所: `chat_exp5_polar_kinship.c`、`chat_exp5_polar_location.c`、`chat_spatial_reason.c` | `K5Role/K5Fact/K5EdgeFact/K5Graph`、`L5Fact/L5Edge/L5Graph` といった固有グラフ。親族関係/性別の根拠と逆向き、場所の有向辺/時制/正負証明を保持。 | 共有frameの関係作用へ変換し、旧親族の性別限定・親族分岐・世代・場所の居住/現位置/包含の区別を追加で移す。現在の共通作用の同名機能が旧全能力を再現すると仮定しない。 |
| 全称・条件: `chat_exp5_polar_universal.c`、`chat_next_infer_conditional.c`、`chat_next_infer_logic.c` | `U5Rule/U5Member` のclass/verb/時制/否定と、`NdProposition/NdLiteral/NdRule` のpremise/consequence/述語座標。局所の推論成立条件を明確に分ける。 | 基底のframeと、別個の量化規則・条件規則を作用として共有。全称類から存在・帰結から前提を導かない。明示根拠・前提・帰結を索引で追跡。 |
| 数量・期間・頻度: `chat_next_infer_quantities.c`、`chat_exp5_wh_duration.c`、`chat_exp6_wh_difference.c` | `NqBounds` (lo/hi/upper/proof)、`NqCoord` (actor/noun/verb/時制)、`D6Query/D6Value` (type/二主体/述語/数/証明)。比較・数詞・区間の意味条件は各演算の内部に存在。 | 量/単位/対象集合/開閉区間/時間精度を別座標のまま共通資料作用へ接続する。結果だけの文字列を共有量型と誤認しない。 |
| 数え上げ: `chat_exp6_wh_count.c`、`chat_next_relation_lists.c` | `reading_exp6_wh_count` が問いを既存列挙疑問へ組み直し、`reading_next_relation_lists(k,b,i,text.s,...)` 出力文字列の要素を再解析。原文証明の全関連事象被覆も検査。 | 列挙能力を同一意味roleの要素集合として直接公開し、確定要素/部分列挙/重複/不一致を区別。数え上げは文字列整形に依存しない。 |
| 集合・複合条件: `chat_read_composition.c` | `CSet/CItem/CFact` による集合交差・原文証明。各文の `f->text` と構成した部分疑問を `reading_broad_extract` へ再投入し、それを根拠集合として合成。 | 各条件を共有requestの条件群として管理し、同じ対象・役割・限定に依存する根拠の交差を行う。部分疑問で失った条件を元の要求と照合。 |
| 構造資料: `chat_next_relation_structured.c` | `NrsRecord/NrsRow/NrsField` がレコード主体・欄名・値・proof・overflowを保持。語の重複だけでは異なるレコードを合成しない。 | 明示レコード/行の出典IDと欄role・値を共通観測として公開し、通常節・表の異なる出典を区別したまま同一問いへ根拠供給。 |
| 発話: `chat_next_discourse_dialogue.c`、`chat_quote_roles.c`、`chat_read_report.c` | `NDDSpeech/NDDQuery` 等にactor/receiver/content/proof/形式情報。Evidenceは発話に対する根拠として出力される。 | 発話事象/埋込内容/引用話者・聞き手を別frameまたはroleにし、引用内命題を外の事実へ輸送しない。 |
| 適用順序: `chat_read_registry.c:rp_run` | `ReadProvider` 関数ポインタ配列を走査し、最初にEvidenceがある作用の後はその群の呼出を止める。これは候補供給の経路であり既存判断コアの採否そのものではない。 | 各能力の候補・競合・適用不能を共通観測から取得し、旧経路の先行答えを削除せず比較可能な単位で置換。経路変更の非回帰を別途確認。 |

## 共通接続の実測範囲

- `chat_docgraph.c:hm_observe_docgraph` / `hm_request_docgraph` は従来の節/問い合わせ座標を共通型へ公開する。原文を検証し、対象となる明示時間/因果辺と元frameの依存索引も送る。従来の `doc_graph_query` 等を残す。
- `chat_hds_nominal.c:hm_observe_index` / `chat_hds_event.c:hm_observe_events` は旧名詞観測/事象グラフを直接取り込む。旧観測の除外・正規化条件と失われた座標を原文や旧節情報から照合する。別に存在する数量・時間・分配・条件などの全能力移行を意味しない。
- `chat_hds_reading.c:hm_reading_query` は資料由来共有グラフ、原要求、文脈要求、関係作用を接続し、`hm_project_requests` に根拠候補を供給させる。共有グラフはReadIndexに保有される。
- `chat_runtime.c:scoped_read_answer` は共有供給を呼び出す一方、既存のcursorを持つ文脈/談話/同定/節照合経路とその競合停止を維持する。共有候補は既存根拠がなく停止条件を満たす場合等に接続される。**通常入口の配線は確認済だが優先順の全面移行ではない。**
- 共有関係作用の定義・接続と旧プロバイダーの内部処理は併存する。現状の読解数値・試験全合格・既存能力完全再構築等をこの静的棚卸しから主張しない。

## 次の施工優先順（提案）

1. **観測契約の統合**: 共通/旧個別座標の対応表を実装レベルで固定。特に原文byte範囲・同一事象識別・固有の限定・否定・報告/引用・条件・数量精度・閉/開集合の情報を欠落のない形で保有。原文/変換観測形/根拠の3者を分ける。表・名詞・日英事象の出典も区別。
2. **既存構文・照応能力を観測器に変更**: 前置/残置疑問、並列/分詞/同格、引用、代名詞・定相・所有照応の各能力を、合成文の別解析ではなく共有role仮説と依存へ輸送。旧経路も保持した対照試験を先行。
3. **既存関係資産を意味作用として接続**: 独立の親族・場所・比較・時系列・因果・条件・量化・状態等の局所グラフを見比べる。相互に異なる関係の向き・適用域・反証条件をそのまま引き継ぐ。共通関係と旧特化能力の差分（たとえば性別限定、条件帰結、測定区間、居住/滞在の非同一）を明示し、名前の同一だけで移行としない。
4. **演算結果の根拠を独立保持**: 数量/期間/差分/集合の演算前提に共通frameへの参照を持たせ、Evidenceへの文字列出力は既存判断入口直前の変換とする。旧数値演算は単純移植で改変しない。独立反証・重複・単位差を再現。
5. **問いの作用を統合**: WH・肯否・複数条件・選択・比較・補集合・継続問い。原要求保持、gapの意味role、採用元の事象/根拠を後続へ保持。単に同じ文字列へ修正したことを座標継承の証明にしない。
6. **非回帰確認後の経路整理**: 全旧プロバイダーの試験/構造能力を対応表に接続し、観測、根拠供給、既存採否、出力を分けて計測する。部分能力の成立や追加試験の通過を全体再構築の完了とみなさない。判断コア・採点器は固定し、許可と品質工程に従う。

この台帳は施工開始時の現物基線であり、移行対象の完全性と再構成の優先順位のために使う。静的検出数は使用頻度、能力達成率、精度、速度の数値ではない。
