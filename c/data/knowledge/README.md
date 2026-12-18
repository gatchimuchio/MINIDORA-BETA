# 初期基盤知識の収録・非収録台帳

C30.O01／C30.O02。施工正本 v2.1 の D30–D32、E30、W30 に対応する。現行世代は `base-20261218-v3`。参照先・適用範囲・有効時点・必要な条件を個々のJSONLレコードで保持する。

| 会話で使う場面 | 収録する概念・関係の範囲 | 根拠 | 適用条件・非収録 |
| --- | --- | --- | --- |
| 予定の記載、暦の比較 | グレゴリオ暦の12か月、月順・月の日数、平年・閏年、固定時間単位 | [RFC 3339 §5.7・付録C](https://www.rfc-editor.org/rfc/rfc3339.html#section-5.7)、[NIST SP 330 表8](https://www.nist.gov/pml/special-publication-330/sp-330-section-4) | グレゴリオ暦での記述に限る。休日、営業日、夏時間、他の暦、月・年の秒換算は範囲外。 |
| UTCの過去時点と標準時間単位を区別 | 2016年12月31日に挿入された正の閏秒と当日の経過秒数 | [IERS Bulletin C 52](https://hpiers.obspm.fr/iers/bul/bulc/bulletinc.52) | 適用域 `utc`、2016-12-31 以上かつ2017-01-01未満、束縛値 `knowledge.date` の共有条件。将来や他の日付の閏秒は収録範囲外。固定単位の `day` は別概念。 |
| 単位・桁・数量の説明と比較 | SI接頭語と、時間・長さ・体積・面積・質量のよく使う換算。規格で異なる液量パイント | [BIPM SI接頭語表](https://www.bipm.org/en/measurement-units/si-prefixes)、[NIST SP 330 表8](https://www.nist.gov/pml/special-publication-330/sp-330-section-4)、[NIST Handbook 44 Appendix C](https://www.nist.gov/system/files/documents/2024/01/14/NIST%20HB%2044%202024%20Appendix%20C%20General%20Tables%20of%20Units%20of%20Measurement.pdf)、[英国測定単位規則](https://www.legislation.gov.uk/uksi/1995/1804/made) | SI・固定長単位の定義で扱う。パイントは英帝国液量 `uk-imperial` と米液量 `us-liquid` を区別。法の現行適用や専門精度の全換算は収録範囲外。 |
| 予定、記事、案内、作業の整理 | 出来事、参加者、主催者、場所、行為、実行主体、対象物の記述項目 | [Schema.org Event](https://schema.org/Event)、[Action](https://schema.org/Action)、[Place](https://schema.org/Place) と各プロパティ定義 | 適用域 `schema-org` の構造化記述。イベントに全項目が存在するという推論には使わない。固有名、連絡先、最新予定や現地状況は範囲外。 |
| 定義、逆方向、部分、プロセス、原因を説明 | 水循環の概要、蒸発・凝結・降水・浸透、相反する相変化、雲形成、循環の構成要素 | [USGS Water Science School](https://www.usgs.gov/water-science-school/water-cycle) の各解説 | 地球の水循環の説明。現地の天候、降雨の確率や時刻、すべての水が通る単一順序は収録範囲外。 |
| 概念の同類・順序の整理 | 概念体系での上位・下位、関連、コレクション、順序付きコレクション | [W3C SKOS Reference](https://www.w3.org/TR/2009/REC-skos-reference-20090818/) §8–9 | 適用域 `skos` の概念整理。任意の語の同義、現実世界への一般化、連鎖によらない自動的な推移は収録範囲外。 |
| 日常の昼夜・季節・地球時間の説明 | 地球の自転と公転、昼夜交替、地軸傾斜と年周期の季節変化。自転23.9時間、公転365.25日のNASA丸め値 | [NASA Facts About Earth](https://science.nasa.gov/earth/facts/) のQuick Facts／Orbit and Rotation、[NASA Arctic Seasons Model](https://science.nasa.gov/wp-content/uploads/2023/10/Arctic-Seasons-Model-Activity.pdf) p. 2 | 丸め値であり精密天文計算・地方時・地域の季節区分・天気予測には用いない。

`base.jsonl` は参照用正本。出所は公的資料の節・表まで記録し、定義は日本語で要約している。引用箇所と適用注記は結果で確認できる。適用注記は定義等の説明で、プログラム上の適用範囲・時点は `適用域`、`有効開始`、`有効終了` が担う。`適用条件` は共有条件レコードのID配列で、コアが型付きの式を解決する。空配列は追加条件なしを表す。日英語形・同義語は入出力側の資材、計算の実行は専門処理、利用者発話・取得資料は来歴付き別状態に置く。世代の切替に必要な版・記録・照合情報はこのディレクトリに置く。

`manifest.json` は形式、世代、ファイル名、行数、バイト数とSHA-256を保持する。`base.idx` は概念・関係・根拠ID順の表と、根拠・条件のID順の表で構成する。表の各行は63文字までの3識別子を64バイトずつ、本文開始位置を8バイト、LFを除く長さを4バイト、本文行のFNV-1a 64ビットを8バイト、索引行自身のFNV-1a 64ビットを8バイトで保持する。整数はリトルエンディアン。本文は必要な候補の切り出し時に検査し、SHA-256の全体検証と索引生成は資材更新時に行う。

資材版を更新する時は根拠、適用範囲、既存IDの意味、影響する保存会話を確認し、新しい世代を定義する。本文と索引を稼働中の同一世代の上へ置換しない。検証・索引再生成はリポジトリルートから `python c/data/knowledge/build_index.py` を実行する。変更せずに照合する場合は `python c/data/knowledge/build_index.py --check` を使う。実行時の参照はCランタイム内で完結する。

`quantities.tsv` は C50.r34 から使う数量照会の別名表です。先頭行に形式と知識世代を置き、`alias` 行で対象の表記と概念ID、`count` 行で数える要素の表記・関係ID・期待する単位IDを対応させます。単位欄の `-` は整数の個数を表します。値の採否と出典には同じ世代の `base.jsonl` と `base.idx` を使います。従来の定義・説明の別名表は `aliases.tsv` です。

採用した定義の英語表示は `presentation_en.inc` に世代キー付きで保持する。旧世代の保存会話向け表示を維持し、現行知識世代の定義表示を追加する。現行世代の定義20件を収録し、採用済みの根拠ID・知識世代・定義原文が一致した場合に英語を表示する。見つからない場合は原文である旨を表示する。成果JSONLの値と保存会話は日本語の意味正本を使用し、表示資材は根拠の採否や世代の判定に使わない。 C50.r6の再表示では、採用済みの知識世代と根拠IDを値に引き継ぎ、同じ出典を日英の表示で確認できる。
