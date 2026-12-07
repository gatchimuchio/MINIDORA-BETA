# 日英名詞・動詞の言語資材

名詞索引 `lexicon.inc` と動詞投影 `verbs.inc` は James William Breen と Electronic Dictionary Research and Development Group（EDRDG）の JMdict を加工したものです。いずれも CC BY-SA 4.0。元の権利は著作者に帰属します。[JMdict公式資料](https://www.edrdg.org/wiki/JMdict-EDICT_Dictionary_Project.html)、[EDRDGライセンス](https://www.edrdg.org/edrdg/licence.html)、[CC BY-SA 4.0](https://creativecommons.org/licenses/by-sa/4.0/)

英語側の品詞と語義数の確認に WordNet 3.0（Copyright 2006 by Princeton University）を使っています。同梱の [JMdict公式資料](JMDICT-SOURCE.html)、[EDRDGライセンス](EDRDG-LICENSE.html)、[CC BY-SA 4.0の法的条文](CC-BY-SA-4.0.txt)、[WordNetライセンス](WORDNET-3.0-LICENSE.txt)を参照できます。[WordNet公式サイト](https://wordnet.princeton.edu/)

## 収録と検索

元資材は `manifest.json` に固定した JMdict Basic New Generation の日英版です。全収録分について名詞系の語義候補を対応する表記・読み・英語グロスごとに照合し、日英両側で同じ一語義を指すものを採ります。英語グロスは WordNet 3.0 の名詞見出しが一義で、該当語義に小文字の原語形があるものに絞ります。一般名詞かつ辞書に優先度が記録された見出しを収録し、用域・方言・固有名やグロス選択が未確定のものを保留します。語義は元資材の版、`ent_seq`、版内の語義順で識別します。[JMdict配布元一覧](https://www.edrdg.org/pub/Nihongo/)、[WordNet参照データの配布案内](https://wordnet.princeton.edu/documentation/wnpkgs7wn)

名詞検索は日英それぞれの表記索引を二分探索し、一致・複数語義・表記上未対応・未収録を区別します。英語は ASCII の大文字小文字を同一視し、日本語は完全一致です。名詞の可算性、活用、参加主体性、事実の真偽、実行権限はこの資材から決定しません。

## 動詞語彙

`verbs-manifest.json` が固定する JMdict 2026-11-30 と WordNet 3.0 から、単語の動詞グロスと現代語の活用型を抽出します。英語見出しは WordNet の動詞索引で照合し、WordNet の `verb.exc` にある不規則形と安全に活用形を生成できない形は一般投影から除外します。日英いずれかの入力側で一意な対応がある行だけを `verbs.inc` に収録し、逆側が曖昧な場合はその入力方向で候補にしません。既存の格枠が扱う語は一般投影から外し、同じ通常文法で照合します。動詞行は語彙対応と他動性を補いますが、主語・目的語・相手・場所の意味型や事実の採否は決めません。

索引はビルド時に組み込み、通常実行と保存再生はローカルのC17資材で完結します。各能力版が参照する索引は固定します。

## 更新手順

配布準備ごとにEDRDGの更新とライセンスを確認します。更新を採用するときは公式配布物を取得して版・SHA-256・加工後の索引を記録し、既存版と別の能力版で品質検査を行います。更新ファイルは作業領域で生成し、検査後に採用します。同じ入力資材の再生成には `manifest.json` の圧縮ファイルSHA-256を使います。日次配布URLは将来同じ内容を返す保証がないため、必要な固定原資材を版ごとに保持します。[EDRDG更新要件](https://www.edrdg.org/edrdg/licence.html)

```text
python data/language/build_lexicon.py JMdict_b_NG.gz --sha256 <JMdictの固定SHA-256> --wordnet WNdb-3.0.tar.gz --wordnet-sha256 <WordNetの固定SHA-256> --output <生成先ディレクトリ>
python data/language/build_verbs.py JMdict_b_NG.gz --sha256 c3778fe0893cd91bcbb71470c134a1264a9ca78f541f19524726dbE78d38dbc0 --wordnet WNdb-3.0.tar.gz --wordnet-sha256 658b1ba191f5f98c2e9bae3e25c186013158f30ef779f191d2a44e5d25046dc8 --wordnet-morphology WordNet-3.0.tar.gz --wordnet-morphology-sha256 640db279c949a88f61f851dd54ebbb22d003f8b90b85267042ef85a3781d3a52 --output <生成先ディレクトリ>
```
