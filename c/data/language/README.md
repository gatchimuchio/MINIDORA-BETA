# 日英名詞・動詞・修飾語の言語資材

名詞索引 `lexicon.inc`、動詞投影 `verbs.inc`、修飾語投影 `modifiers.inc` は James William Breen と Electronic Dictionary Research and Development Group（EDRDG）の JMdict を加工したものです。いずれも CC BY-SA 4.0。元の権利は著作者に帰属します。[JMdict公式資料](https://www.edrdg.org/wiki/JMdict-EDICT_Dictionary_Project.html)、[EDRDGライセンス](https://www.edrdg.org/edrdg/licence.html)、[CC BY-SA 4.0](https://creativecommons.org/licenses/by-sa/4.0/)

英語側の品詞と語義数の確認に WordNet 3.0（Copyright 2006 by Princeton University）を使っています。同梱の [JMdict公式資料](JMDICT-SOURCE.html)、[EDRDGライセンス](EDRDG-LICENSE.html)、[CC BY-SA 4.0の法的条文](CC-BY-SA-4.0.txt)、[WordNetライセンス](WORDNET-3.0-LICENSE.txt)を参照できます。[WordNet公式サイト](https://wordnet.princeton.edu/)

## 収録と検索

元資材は `manifest.json` に固定した JMdict Basic New Generation の日英版です。全収録分について名詞系の語義候補を対応する表記・読み・英語グロスごとに照合し、日英両側で同じ一語義を指すものを採ります。英語グロスは WordNet 3.0 の名詞見出しが一義で、該当語義に小文字の原語形があるものに絞ります。一般名詞かつ辞書に優先度が記録された見出しを収録し、用域・方言・固有名やグロス選択が未確定のものを保留します。語義は元資材の版、`ent_seq`、版内の語義順で識別します。[JMdict配布元一覧](https://www.edrdg.org/pub/Nihongo/)、[WordNet参照データの配布案内](https://wordnet.princeton.edu/documentation/wnpkgs7wn)

名詞検索は日英それぞれの表記索引を二分探索し、一致・複数語義・表記上未対応・未収録を区別します。英語は ASCII の大文字小文字を同一視し、日本語は完全一致です。名詞の可算性、活用、参加主体性、事実の真偽、実行権限はこの資材から決定しません。

## 動詞語彙

`verbs-manifest.json` が固定する JMdict 2026-12-07、WordNet 3.0、EnglishCue の英語動詞形データから、日英対応・活用型・構文枠・英語活用形を生成します。WordNet の動詞索引と `verb.exc` は語彙候補・過去形・構文枠の根拠に使います。`verb-inflections.inc` は対応する英語見出しと過去形に結び付けた三人称単数現在、過去形の異形、進行形、過去分詞形を保持します。共通の動詞解析は索引の形を受け付け、出力は利用可能な索引形を優先して安定した形を使います。索引にない形は既存の一般活用規則の範囲で扱い、不規則形を推測で補いません。英語動詞形の固定原本 `sources/english-verb-forms-2026-12-08.csv` は [EnglishCueの英語動詞形データ](https://englishcue.app/datasets/english-verb-forms) の2026-12-08時点のスナップショットで、CC BY 4.0です。出典表示は `NOTICE` にあります。

投影 `verb-p9` は、JMdictの英語複合動詞グロス全体がWordNetの動詞見出しに一致する場合、その句を一つの述語として収録します。入力では活用した先頭語と句の残りを共通文法で照合し、出力では先頭語だけを活用します。複合述語の入力契約はC50.r55とC70.r156から有効です。それ以前の保存文法には適用しません。C50.r56とC70.r157では、共有小辞文法に含まれる語を末尾にもつ二語述語について、直接目的語を小辞の前に置く語順も扱います。これも動詞ごとの採否表は持たず、元述語の語彙一致と共通の直接目的語フレームで解析します。

動詞フレームが `ARG_INTERLOCUTOR` を持つ場合、英語の `to` と `with` は同じ相手役として読み、日本語の格助詞「と」に結びます。どちらを入力しても個別動詞の例外表を要しません。

`verbs.inc` は一意な対応を保持します。`verb-ja-candidates.inc` は日本語側、`verb-en-candidates.inc` は英語側で動詞の訳が複数になる場合の候補です。候補の訳語は、同じJMdict語義内の英語グロスとWordNet同義語を照合して結び、各候補に対応するWordNet構文枠が異なる場合だけ生成します。通常の格解析と語義選択が主語・対象・相手の型で候補を絞り、絞れない曖昧さは残します。例文ごとの判定表は追加しません。主語・目的語の型は、候補のWordNet構文枠で `somebody` または `something` が一種類に揃う場合だけ共通コアへ渡し、混在・未知の構文は無制約にします。`verb-role-profiles.inc` は、既存動詞表にある語の未指定の主語・対象型と連結役割を共通フレームへ補い、明示済みのフレームを優先します。`to somebody` の相手役割は、目的語の後ろなら受取人、単独なら会話相手として投影し、両方が混在する語は誤って固定しません。`somebody something` は二重目的語の共通構文として同じ格処理に渡します。これらは名詞候補の文脈選択に使う制約であり、英語グロスから事実や語義を推測したり、採否を決めたりしません。C50.r40とC70.r79の通常入力から共通解析器が利用し、旧入力文法の保存記録には適用しません。C50.r75とC70.r172以降では、明示済みの連結役割とリンクが一致する場合に限り、未指定のリンク型制約を同じプロファイルから補います。

C50.r78とC70.r175では、`verb-contextual-role-profiles.inc` が英語見出し・日本語訳・活用型に結び付くWordNet構文枠を保持します。JMdictの同一語義のグロス文脈で候補語義を照合し、候補を区別できない場合のフォールバックは全語義に共通する制約だけです。新しい文法版では生成済みの大域プロファイルをこの候補別投影で置き換え、以前の入力版は従来の `verb-role-profiles.inc` 経路を保ちます。索引の投影ID、件数、SHA-256は `verbs-manifest.json` にあります。

## 形容詞・副詞

`modifiers-manifest.json` は `sources/JMdict_b_NG-2026-12-07.gz` のJMdict 2026-12-07版を固定します。優先度が記録された形容詞・副詞の語義から、英語が一語で、日英双方の対応が一意なものを `modifiers.inc` に投影します。形容動詞は日本語の `な`、`と` 副詞は `と` を含む通常形として扱います。曖昧な対応と既存の基本語彙との重複は採用せず、追加の語別判定を持ちません。C50.r37以後とC70.r76以後の通常入力が、既存の日英名詞句・述語・動詞修飾の文法でこの索引を使用します。C50.r38とC70.r77からは同じ談話状態の格情報で文をまたぐ省略を解決します。旧入力文法の保存記録ではこの投影を有効にしません。

資材の版と再生成物のSHA-256は `modifiers-manifest.json` にあります。固定原資材からの再生成は `c/` で次を実行します。

```text
python data/language/build_modifiers.py data/language/sources/JMdict_b_NG-2026-12-07.gz --sha256 2e1d37f9a6832a2b3e0542c761d1bb568dd89ce598fe8957634408264cc3ea85 --output data/language
```

索引はビルド時に組み込み、通常実行と保存再生はローカルのC17資材で完結します。判断記録の言語データ版は、全ての言語索引マニフェストとコンパイル対象の `.inc` 投影から生成した単一IDで固定します。マニフェストまたはいずれかの `.inc` を更新した後は `python data/language/build_language_data_version.py` を実行し、`language-data-version.h` も更新します。実行時にマニフェストやPythonを読み込みません。

## 更新手順

配布準備ごとにEDRDGの更新とライセンスを確認します。更新を採用するときは公式配布物を取得して版・SHA-256・加工後の索引を記録し、既存版と別の能力版で品質検査を行います。更新ファイルは作業領域で生成し、検査後に採用します。同じ入力資材の再生成には `manifest.json` の圧縮ファイルSHA-256を使います。日次配布URLは将来同じ内容を返す保証がないため、必要な固定原資材を版ごとに保持します。[EDRDG更新要件](https://www.edrdg.org/edrdg/licence.html)

```text
python data/language/build_lexicon.py JMdict_b_NG.gz --sha256 <JMdictの固定SHA-256> --wordnet WNdb-3.0.tar.gz --wordnet-sha256 <WordNetの固定SHA-256> --output <生成先ディレクトリ>
python data/language/build_verbs.py data/language/sources/JMdict_b_NG-2026-12-07.gz --sha256 2e1d37f9a6832a2b3e0542c761d1bb568dd89ce598fe8957634408264cc3ea85 --wordnet build/WordNet-3.0.tar.gz --wordnet-sha256 640db279c949a88f61f851dd54ebbb22d003f8b90b85267042ef85a3781d3a52 --english-forms data/language/sources/english-verb-forms-2026-12-08.csv --english-forms-sha256 66dad6298c62274bb521206898e80fce77c152628b83f80b2d572499346aa547 --output data/language
```
