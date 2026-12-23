# 移植台帳 P01–P17

- 基準 Python Beta 1: fe5822de63644bdaea9208a98046f71684dffae2
- 根拠: nano-dora の pyproject.toml が上記 commit を依存として固定。
- 旧C17実装凍結点: cc40186146366d5724699817dda61dc4a0a582ab
- 本工程: Python版のC移植。判断モジュールへの再包装は未着手。P01の表と次工程は当時の記録。現在の進捗はP14–P17参照。
- 実装・試験環境: Linux, GCC 14.2.0, C17。
- 対話品質: NOT_MEASURED、GPT-4水準未成立、BETA_COMPLETE=false。

| Python source (固定commit内) | 移植した関数・局所契約 | 状態 |
|---|---|---|
| 統合駆動_v2/依存.py | 下流集合・上流集合、型付き依存辺 | 局所差分比較済 |
| 統合駆動_v2/政策.py | 許可判定の方針優先と権限包含 | 局所差分比較済。政策・計装全体は未移植 |
| 統合駆動_v2/状態更新.py | 有効認識、閉包の依存DAG照合部分 | 有効認識差分比較済、DAG部分C試験。全状態更新・指示閉包は未移植 |
| HDS非退行包絡.py | HDS非退行包絡・HDS証拠優越包絡 | 局所差分比較済 |
| 統合駆動_v2/計画.py | 目的経路を構成、作用列を構成 | 型付き集合へ射影した局所差分比較済。指示対応・型全体未移植 |
| HDS駆動コア.py, HDS実行主体.py, 統合駆動_v2/循環.py | 実行循環、状態・観測・検証、学習 | 観測済、全体未移植 |

差分照合は Python の取得元コミットから直接得たコードを実行し、
C実装と同一の生成入力を与えた。参照用10ファイルの Git blob SHA を
照合した。実行時比較の乱数シードは 20261221、固定の設問・正解は含めない。

| 確認 | 一致数 |
|---|---:|
| 依存下流・上流 | 1,000 |
| 非退行・証拠優越 | 16 |
| 権限判定 | 300 |
| 認識有効性 | 1,200 |
| 目的経路 | 1,500 |
| 作用列・費用・打切り・探索状態数 | 1,500 |
| 合計（局所比較、全領域の完成を示さない） | 5,516 |

C17ネイティブ試験・厳格警告ビルド合格。ASan/UBSan付きネイティブ
試験も合格（この環境ではptraceによりLeakSanitizerが起動不能なため、
リーク検査を無効化して実行。メモリリーク検査合格とはしない）。
Windowsビルド未検査。生成入力での一致は完全等価性の証明ではなく、
未移植の型、シリアライズ、状態差、動的供給器、循環、選択・言語能力を
検証したことにはならない。

次工程: Python版の型付き値・状態差・検証契約、実行主体、作用供給、
単一通常循環・選択継承循環の実際のコードと試験を移植し、
既存公開入力経路での比較を成立させる。未移植を既成事実にしない。


## P02 — 共通意味値と署名

- Python正本: src/minidora/コア/値.py（統合駆動_v2/値.py は互換入口）。
- C実装: include/値.h, src/値.c。正準型付きJSON、SHA-256、認識の不変値検査。
- 明示的に表現された整数・有限実数・文字列・バイト列・組・列・集合・写像・列挙・契約型・構造型を対象とした。
- 不変値は元版と同じく有限スカラーと組に限定。循環値、非有限値を拒否する。
- 512段の深度境界、実数のbinary64前提はC版側の資源・表現条件。Cの集合/写像は有効な元型からの射影を前提とし、Pythonオブジェクトの同一性/可変性を直接移植したものではない。
- Python正本・C同条件比較: 正準JSON 2,516、意味署名 2,516、不変値 2,516、ハッシュ原始演算 310、計7,858一致。P01の5,516も再実行し全件一致。累計13,374の局所比較。
- Cネイティブ試験、厳格C17ビルド、ASan/UBSan（リーク検査無効）合格。Windows未検査。
- 実行状態の署名、認識差分、全状態更新・失効、実行主体・循環、判断モジュールへの再包装、自然言語ChatAIおよびGPT-4水準評価は未完了。

## P03 — 実行状態の差分・失効・再検証

- 正本: `HDS実行主体.py` の HDS実行状態/作用結果/状態差、`統合駆動_v2/状態更新.py`、
  `認識.py`、`記憶.py`、`検証.py`、`形成.py` と `コア/状態操作.py`。
- C: `include/状態.h`, `src/状態.c`。正本・状態・ノード・認識の意味署名、認識差分、局所作用結果の一括受理、
  暗黙/明示依存、変更起点からの影響伝播、成立状態/成果の失効、旧新の証明署名の照会、
  認識履歴・改訂・状態版を保持する。入力は変更せず結果を専用arenaに所有。
- 検証: 70系列×9更新=630件（受理587件、拒否43件）と境界7件、
  213状態セットの署名/閉包/ノード署名/ノード有効性/認識署名の独立比較が一致。
  各受理時には更新後の全正規化状態、状態差および意味署名を比較した。
- C側では有効な型の射影を入力前提とする。任意のPythonオブジェクト、クラス/コンストラクタ全体、
  メモリ・検証器・依存関係の生成 API を移植済みとはしない。

## P04 — 標準作用選択

- 正本: `HDS実行主体.py` 標準HDS作用選択器、`仮説.py` 識別対数、
  `適応記憶.py` 作用経路評価、`コア/効果.py` 期待効果。
- 入力成立・使用済み入力署名による除外、残差/未達/要求認識の直接被覆、
  排他仮説の識別対数、特異度、経路経験の支持/反証と支持最短経路、
  優先度/資源/IDの順序を移植。未選択の明示結果も保持。
- 1,010比較（生成1,000件+境界10件）で選択結果一致。
- 経験の記録・安定効果の形成と補正、作用供給器、作用器の起動、選択継承循環は未移植。

## P05 — 指示閉包・目的の意味契約

- 正本: `指示接続.py` の条件観測/指示条件の有効・署名/指示閉包、
  `目的保持.py` の目的契約署名・目的ノード有効/署名。
- 明示指示の到達/維持/返却条件を型付き内容・依存有効性・非循環性で照合。
  矛盾/留保座標、未接続座標、到達条件欠如を閉包成立にしない。
  指示を主体状態から形成する場合は元指示との競合を拒否。
- 405状態セットの状態/目的署名、閉包、8種類の目的ノード有効・署名照合と
  指示を伴う更新4件（うち競合拒否1件）が固定版に一致。
- 指示の開始・適用/維持検査出力、作用対応の契約構成、帰還オブジェクト、
  目的観測/進展台帳、指示対応の全型構築は未移植。

### P03–P05 検証総括

- 固定Python正本から追加取得した18ファイルはGit blob SHAを全件照合。
- 旧P01/P02の全13,374局所比較を再実行し一致。
- C17厳格警告ビルド・ネイティブ3試験、状態系ASan/UBSan試験合格
  （LeakSanitizer無効。リーク検査およびWindowsは未検査）。
- Cの数値・表現境界: NULなしのID、unsigned long long内の改訂・資源量・経路長、
  目的正本は明示的な列型への射影。arenaは中間値も解放まで保持し、資源最適化未実施。
- 試験は局所契約の生成入力比較であり、全入力等価性、全体実行、対話能力は未証明。
- 次工程: 原版の目的観測・進展台帳、作用機会/仕様・供給、起動条件、
  観測/検証帰還、通常循環・選択継承循環を接続し公開入力経路で比較する。
  その後判断モジュールへ再包装。BETA_COMPLETE=false。GPT-4水準は未測定。

## P06 — 目的観測と独立進展台帳

- 正本: `統合駆動_v2/目的保持.py`、`循環.py`。
- 目的契約の固定、直接尺度、未達ノードと作用の関係、作用後実測、進展台帳を移植。
  一時成立・失効・再成立による既計上進展の再計上を防止する。
- 原版320セット×5局所照合、目的契約の競合拒否も一致。

## P07 — 指示開始・維持・対応・帰還

- 正本: `統合駆動_v2/指示接続.py`。
- 目的を保持しながら開始条件・維持条件・作用対応/適用条件・読取依存・指示帰還を評価する。
- 原版160セット×10局所照合、受理帰還の比較が一致。通常循環への指示統合は未完。

## P08 — 作用射影・実測帰還・未来

- 正本: `統合駆動_v2/循環.py`、`未来.py`、`状態更新.py`。
- 読取証明、暗黙読取因果親、読取と更新が同一のノードの区別、状態射影、
  目的/維持の帰還境界、有限未来 trace と条件監査を移植。
- 原版250セットの射影・帰還・未来と実測効果を比較し一致。

## P09 — 機会と作用仕様

- 正本: `統合駆動_v2/循環.py`、`計画.py`、`HDS実行主体.py`。
- 機会の実入力/意味入力署名、読取・修復要求と権限の併合、準備判定、
  期待効果の計画仕様への反映、生成ノード契約を移植。
- 原版320セット×5局所照合。一部は原版の入れ子処理を同じ式に分解した比較adapter。
  原版通常循環による独立比較はP12/P13に別掲。

## P10 — 適応記憶

- 正本: `統合駆動_v2/適応記憶.py`。
- 実測された作用経験、経路経験、安定した効果の補正、意味署名、
  反証を含む経路評価、容量制約を移植。
- 432作用経験系列・432経路経験系列（各5比較）で一致。
  保存・学習形成・再現作用の永続管理は未移植。

## P11 — 作用の取得・供給・実行・検証境界

- `include/駆動.h`、`src/状態.c` に信頼済みC callbackを登録し、入力状態の写しを渡して
  受渡し契約を検査する。状態を直接改変した場合の検知、重複ID、供給容量、検証否決、
  戻り値の所有をCネイティブ試験で確認。
- callbackは信頼済みネイティブコードであり、OSレベルのsandboxではない。
  C失敗は状態コードで返却。Python例外の完全な診断射影は未移植。
  検証器の取得境界は実装したが最終閉包と修復への統合は未完。

## P12 — 型付き経路・計画・作用履歴

- P01の計画を原版のHDS作用仕様・経路・計画型に接続。
  150型付き経路/計画組を原版と比較し一致。
- 原版通常APIを32回実行し、対応する局所C契約を試験runnerで連結。
  成功射影による80件のHDS作用記録全項目が一致。
  この段階の比較はC通常循環全体の試験ではない。

## P13 — C通常循環の初期実行領域

- `md_run_cycle` に登録純粋作用の供給、目的経路、機会取得、予算・権限、
  未来制約、計画、選択、作用実行、状態射影、進展判定、経験記録、
  有限停止/終端を接続。Cの実行パスである。
- 固定原版通常APIとのE2E差分: 55実行、108作用記録。
  連鎖、代替経路、無関係完全契約の除外、残差閉包、権限・予算・明示停止、
  無進展、候補なし、不変条件の試験。時間5項目を除いた計装・結果全体・
  作用経験列・経路経験列が一致。時間計装は未実装のため0。
- 現在は自動形成なし、指示・認識・観測・探索・形成・草案・仮説・枝・正本資料なし、
  状態/残差/成果ノード、純粋な外部登録作用、成立結果に限定。
  不足認識構成の正規表現に必須の「の」を含む残差は保守的に対象外とする。
  未移植の可能性がある領域はMD_UNSUPPORTEDで停止する。全入力等価性を主張しない。
- Python比較なしでC単独のネイティブ循環試験・未対応領域の拒否も確認。
- 次工程: 不足意味構成、認識・観測、仮説/枝/草案、検証と失敗診断・修復、
  指示の通常循環への結線、探索・形成・再現・再開、公開入力経路の移植。
  全体の判断モジュール化はこれらの実装・照合と責務監査の後。対話はNOT_MEASURED。

### P06–P13 検証総括

- 追加取得の固定原版8ファイルはGit blob SHAを全件照合。
- 既存P01–P05差分比較も再実行し一致。厳格C17ビルド・ネイティブ3試験、
  状態/循環ASan/UBSanを合格。LeakSanitizerは無効、Windowsは未検査。
- 新規差分は `tests/compare_cycle_parts.py` と `tests/compare_native_cycle.py` に保持。
  Pythonは差分試験の参照実行のみ。製品のCランタイムにPython/外部LLMは不要。
- BETA_COMPLETE=false、GPT-4水準評価未実施。

## P14 — 不足意味構成・観測要求

- 固定正本: `統合駆動_v2/意味構成.py` (不足抽出・不足意味構成作用)、
  `観測.py` (必要観測を構成)。
- UTF-8の文字単位の範囲・空白・正規表現の有限契約をCへ射影。
  同一意味座標の競合を拒否し、未観測値を捏造せず観測要求を構成する。
  仮説の識別対数も観測要求の順序へ使用。
- 抽出290件、生成/機会の抽出標本、観測要求160セットを原版と比較。
  容量超過は切捨てず拒否。

## P15 — 正本資料・参照・観測作用

- 固定正本: `記憶.py` (正本更新・参照計画/消費)、`作用.py` (観測作用)。
- 資料版の無言上書きを拒否。正本署名・参照計画の残使用回数・語彙照合・
  読取専用観測器/検証、対象・関係・範囲・時点・出典の照合。
  適合値のみ採用候補とし、競合値は主項目と候補項目へ分離して保持する。
- Unicode 15.1 full case-fold 1,530写像はPython 3.12のUnicode 15.0挙動と全件照合。
  標準データのみであり外部モデルではない。資料・ライセンス出所は
  `UNICODE_DATA_NOTICE.txt` に記載。
- Unicode参照計画55件と消費・失効拒否、資料更新22件、
  観測機会/結果96組の独立比較一致。正規化から除外される残使用回数は別途C境界で保持。

## P16 — 草案検証・目的検証・記憶圧縮

- 固定正本: `作用.py` (草案検証作用)、`検証.py`、`循環.py` (目的検証)、
  `自動記憶.py` (原資料を圧縮/自動記憶圧縮作用)。
- 草案は前提署名の差を監査し、検証器・契約版・検証票を保持して採否を分離する。
  否決では成果・状態を生成しない。目的閉包後の最終検証否決は検証残差として通常循環へ帰還。
  圧縮は文字範囲・未収録範囲・出典を保存。原本を消さず証拠に格上げしない。
- 草案検証60機会/結果組、原資料圧縮80件と対応する自動圧縮機会/結果80組が原版に一致。

## P17 — 観測・検証を含むC通常循環

- `md_run_cycle_ex` がネイティブ観測器、草案検証器、最終検証器を登録し、
  同一の判断循環から不足意味構成、観測、草案検証、目的検証、抽出圧縮を実行する。
  旧入口は登録拡張なしの同一循環へのwrapper。
- 生成予算、観測待ち、競合/不足/検証不成立の停止理由、構造化阻害の保持、
  必要状態・必要認識による修復経路への帰還を接続。
- 固定原版の通常APIとのE2E差分: 新規115実行、150作用記録。
  不足文→観測→成立、要求認識、競合、検証否決、観測器なし、草案検証、
  最終検証、圧縮、修復可能阻害からの代替経路、古い草案を比較。
  経過時間5項目を除き、全正規化結果・計装・作用経験列・経路経験列が一致。
  旧P13の55実行108作用記録の比較も再実行。
- Cのみの不足文→資料取得→確定認識→最終検証のネイティブ実行を追加した。
- 未統合: 仮説・枝・関係規則、自動形成・再現、指示、探索、再開、例外診断の構築。
  入出力の一般自然言語処理・永続メモリ・判断モジュールとしての再包装は未完。
  原版の全入力等価性・GPT-4水準の対話能力は未測定。BETA_COMPLETE=false。

### P14–P17 検証総括

- 比較は固定Python正本を直接実行。製品はC17、Pythonは差分試験にのみ使用。
- 厳格C17ビルド、ネイティブ3試験、既存P01–P13と追加P14–P17差分比較、
  状態/循環ASan/UBSan試験を再実行。一部のエラー返却はC状態コードであり
  Python例外診断全体の移植は未完。LeakSanitizerは無効、Windowsは未検査。

## C対話統合 — 局所成功と全体適合を区別

- `判断.h` の判断APIは移植した `md_run_cycle_ex` に座標・証拠・資料・版を渡し、
  実際の認識状態から確定・競合・未観測を抽出する。候補一致・資料関連の検証は事実の真偽の保証ではない。
- `対話.h` と `minidora-chat`: UTF-8日本語/英語入力、語彙、型付き知識、比較、
  分類推論、計算、抽出要約、文脈、明示記憶、任意のHTTPS資料検索、根拠付き出力を接続した。
- 内蔵の343知識・293語彙レコードは編集した初期データ。自由な言語理解・生成、
  広域知識・推論、外部資料の意味処理は未達。外部検索有効時は検索文を提供先へ送信する。
- Cのみの実行入口で30対話ターン、検索応答2形式を検証。GPT-4と同条件の評価ではない。
- P17までの未移植機能は残存。要求であるGPT-4水準の汎用自然言語ChatAIに適合したとはしない。
  BETA_COMPLETE=false。

## 言語機能拡充 — 対話入口での統合

- 意味構造化（`chat_semantic.c`）：複合対象・関係群、明示的な関係結合、値照合、逆引き、
  語彙と文法境界の分離。順序付き参照対象群と現在選択された対象を分けて保持。
- 表現生成（`chat_surface.c`）：確定・競合・不足を保持し、文章・箇条書き・表へ変換。
- 前提導出（`chat_logic.c`）：明示単項述語の肯定・否定、全称含意、成立・反証の根拠経路、
  両立しない前提の競合、同じ前提の明示参照。一般一階述語論理ではない。
- 資料読解（`chat_passage.c`）：提示資料の明示関係を抽出し原文を根拠化。内蔵知識とは
  別の適用域とし、未解析記述がある場合は資料全体の確定を保留。
- 対訳（`chat_translate.c`）：文の意味座標と対訳語彙から質問文を再構成。任意の自由文翻訳ではない。
- 通常の `md_chat_turn` と実行ファイルに接続。混在する独立した読み取り要求は一対話として処理。
  既存の判断機構と知識・記憶を置換せず、語彙308件、知識343件。
- 既存30対話を含むE2E 98ターン（うち32件は新規記号を生成）、検索応答2形式、
  従来C3試験が合格。対話モジュールASan/UBSan（判断アーカイブ未計装・リーク検査無効）も合格。
- 原版未移植部、自由言語能力、広域知識、一般推論、取得資料の意味統合および要求性能は未完。
  GPT-4水準の合格を主張しない。BETA_COMPLETE=false。

## 事象・形態・談話構成の統合

- `chat_morph.c`：語彙の活用型・時制・否定から日英動詞形を分析・実現する。
- `chat_event.c`：叙述の主体・対象・移動先・起点・場所・時刻・手段・理由を分離し、
  発話の原文とともに会話内事象として保持。受け渡しの逆関係と意味役割質問を処理。
- `chat_explain.c`：説明対象とデータ上の属性から判断座標を計画し、確定結果を談話として構成。
- `chat_compose.c`：明示的な文面生成に対し、提示内容と修辞的役割を使って下書きを組み立てる。
- 上記はすべて通常の対話入口・判断APIと接続。知識343件・語彙594件。C17厳格ビルド、
  対話126ターン（新規記号44件）、既存3試験、検索応答2形式合格。
- 外部観測：IFEval 541入力を実行、外部の原採点器の依存不要部分で344問比較。
  厳格プロンプト合格 C 41/344、公開GPT-4応答282/344。ランタイムエラー11件。
  詳細・再現条件・データ版は [EVALUATION.md](EVALUATION.md)。
- 任意の自由自然言語理解・生成、一般対話品質、原版未移植部の完成は未達。
  BETA_COMPLETE=false。既存凍結木には変更なし。

## 要求構造化の分離

- `chat_request.c`：明示的な文書・資料要約・原文再構成を事実質問・会話事象から分離する。
  制御文と提示内容を分離し、既知主題に対する説明座標構成、箇条書き選択、原文抽出と再構成を
  通常の判断経路に接続。未対応の創作・一部の厳密な追加条件は未確定とする。
- Unicode約物を含む英語経路、縮約形、意味分割の不成立時の保留を修正。C17統合対話135件・
  既存C3試験・検索応答2形式が合格。
- 同じIFEval原データと同じ採点器で541問を再実行し、処理エラー11→0件。
  厳格プロンプト41→43/344、緩和プロンプト49→45/344。公開GPT-4厳格282/344。
  後退も記録し、合格扱いしない。BETA_COMPLETE=false。

## 関係推論・状態計画・創作・取得資料意味処理

- `chat_relation.c`：変数束縛、複数条件の連言、任意の関係名、正負命題、範囲制限された規則、
  会話内前提の継続、対象の逆引き、原文根拠付きの導出と中間命題の自然文実現。
  静的包含・前後関係のみ定義上の推移性を使用し、所有・親族等の推移を無条件に仮定しない。
- `chat_plan.c`：前提条件・禁止状態・効果を持つ任意の行為集合に対し、有限状態探索で行為列を得る。
- `chat_narrative.c`：創作専用の状態計画で、主人公・対象・目標から行為列と意味役割を構成し、
  活用モジュールを通じ文章化。実在事実や会話内事象として記憶しない。六種の目的に限定。
- `chat_retrieve.c`：検索資料の明示属性を原文とURL付きで意味座標化、複数資料の競合を判断APIへ渡し、
  抽出不能時は関連抜粋を選択。外部真偽を保証しない。
- C17厳格ビルド、統合対話177件（新規記号60件）、検索応答2形式、独立状態計画と取得資料の
  実判断API競合試験、従来3試験合格。対話モジュールASan/UBSan合格（判断ライブラリ未計装、
  本環境のptrace制約でリーク検証不可）。実ネット検索とWindows実行は未確認。
- 同一IFEval条件で541問実行。比較344問の厳格43/344、緩和45/344、処理エラー0。
  前工程から形式指示スコアの改善は観測されなかった。自由言語・一般推論・生成に範囲制約あり。
  BETA_COMPLETE=false。

## 出力要求の独立判断

- `chat_contract.c`：内容要求と明示出力条件を分離。文・段落・語・文字・箇条書き数の
  範囲、JSON、引用、境界リテラル、必要・禁止語などの一部を構造化し、内容生成後に評価。
  条件充足の実測を独立の判断座標とする。未充足と未解析条件は閉じない。
- 形式変換で生成内容を捏造せず、原指示と最終応答を履歴に保持。
  会話履歴取得を事象質問より優先。関係推論に未対応の義務表現・連言結論を誤認しない制御を追加。
- C17統合対話187件、従来3試験、状態計画・取得資料競合試験合格。
  対話コードASan/UBSan合格（判断ライブラリ未計装、リーク検証は実行環境制約で無効）。
- 同じ公開IFEval 541入力・344問比較で厳格43/344、緩和45/344、処理エラー0。
  形式スコアの改善は観測されていない。一般的出力制約・自由文章生成・知識・推論は未達。
- 新Cベータ専用のLinux/WindowsオフラインCI定義を追加。実行結果はGitHub Actions別途確認が必要。
  BETA_COMPLETE=false。


## 継続検証環境の更新（2026-12-22 JST）

- 前工程の未検証記載は当時の記録。commit
  `2ec16b99307d9ba859e151cb50c18f3c7d8977c1` の
  [GitHub Actions run 50884324249](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/50884324249)
  で Linux/GCC・Windows/MSVC のオフラインビルドおよび全 C 試験が合格。
  Windows/MSVC のアリーナアラインメント互換性修正後の結果。実ネット検索の検証ではない。
- C17全翻訳単位（判断ライブラリを含む）と試験実行ファイルを
  ASan/UBSanで計装し、LSan有効のLinux CIを追加。意図的なリークを持つ独立した
  小試験がLSanによって検知されることも確認する。検査実行の成否はActions記録を正本とする。
- IFEvalは6種の除外なしで実行する独立評価環境を追加。541問のC単独評価と
  公開GPT-4との540問完全一致比較を分け、既存344問の観測値を保持する。
  評価のためのPython/NLTKは製品の実行依存ではない。詳細は[EVALUATION.md](EVALUATION.md)。
- BETA_COMPLETE=false。完成条件、判断モジュール、自由言語処理の要求は変更しない。

### CI実行結果（確定）

- [run 50885500310](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/50885500310)、
  commit `cf2d9a7942c6e8080d6b4505f0d4e342412e6b8d`：
  Linux、Windows、sanitizersの3ジョブ合格。全コード計装・リーク検査有効の状態で
  従来3試験、対話187ターン、検索応答2形式を通過。独立した意図的リーク123バイトも
  LSanが検出し、検査が有効であることを確認。全入力のリーク不存在の証明ではない。
- 全IFEval初回ワークフローはジョブ開始前に失敗。ランナー固有のデータディレクトリ設定を
  ステップで行うよう修正し、[run 50885602093](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/50885602093)、
  commit `e5d5a3035076f46d380a2be9ee380a6320704545` で成功。
- 541問全入力・全25種採点器：C厳格63/541、緩和65/541、処理エラー0。
  直接比較540問：C厳格63/540、公開GPT-4厳格417/540。評価範囲の変更であり
  性能改善ではない。既存344問の再測定は厳格43/344、緩和45/344と不変。
  [集計結果](evidence/ifeval-full-e5d5a30.json) と [評価記録](EVALUATION.md) を参照。
- 以上は検証環境の改善。製品実装・凍結木は変更せず、BETA_COMPLETE=false。

### WebRun 標準接続（2026-12-22）
- WEB=1 / MD_WEB=ON の標準ビルド、通常CLIの既定ネット有効化、独立した `--offline` 制御。
- 公開事実の不足座標ごとに検索・取得・原文/URL付き根拠抽出・既存判断APIへ接続。
  関係が直接得られない場合は関連抜粋を独立座標として提示し、要求関係を確定しない。
- Wikimedia TextExtracts で資料導入本文を取得。SearXNG JSON 対応は既存契約を維持し、
  環境変数でも指定可能にした。後者の一般ウェブ接続は検索提供先設定に依存する。
- 通信失敗・空結果と判断閉包を分離し、検索回数・取得資料数・失敗回数をターン単位で記録。
  自動検索は現入力の事実座標に限定（私的情報判定は限定的で、機密作業はオフラインを使用）。
- ローカルC17ネット有効ビルド・187対話・検索3形式・私的質問の非通信・既存3試験通過。
  実外部ネット通信はローカル環境からタイムアウトするため、独立GitHub Actionsで検証する。
  IFEvalは従来のオフライン条件を維持。BETA_COMPLETE=false。
- 第1回実ネット検証: [Actions 50902005545](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/50902005545)
  (bc13ac3e76cb3e03c37616f288b51a130b750707) 成功。通常の日英質問で各1検索・5資料・0失敗。
  アイスランド首都の明記された本文とURLを取得したが、当時の関係抽出は未確定。
  オフライン・私的質問は0通信、閉じた接続先は1失敗・未確定を確認。一般ウェブ提供先
  未設定のためSearXNG実接続は未試験。
- 第1回観測から、名詞述語の明示所有/属性関係を語彙に基づき正規化する処理を追加。
  日本語/英語の任意記号・否定除外の回帰試験を追加し、実ネット試験は取得成功だけでなく
  判断閉包まで要求するよう引き上げた。


### ローカルPC前提のWebRun（2026-12-22）
- 前回修正版 [Actions 50902526179](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/50902526179)
  は日英の通常質問から外部資料5件ずつを取得し、判断閉包・出典付き回答まで実ネットで成功。
- 今回: C17のネット境界を独立モジュール化。Windows標準WinHTTP（OSプロキシ・証明書）、
  Linux libcurl。明示設定された127.0.0.1 HTTP検索サービスに直接接続可能、外部HTTP・認証情報付き
  URL・自動リダイレクトを禁止。WindowsのUTF-8入力/ファイル経路とポータブルインストールを追加。
- 既定autoは百科資料で不足する座標を一般検索へ補完、明示検索/最新質問は一般検索を優先する。
  一般検索先はDuckDuckGo HTML（公開HTML仕様・可用性に依存）、設定SearXNG JSONは優先。
  一般検索制限/応答形式変更時は未取得を保持し、アクセス制御を回避しない。
- 187対話、検索4形式、接続先境界、乱数主体のループバック日英通信・判断・失敗/非通信制御は
  Linuxローカルで合格。Windows実行・外部一般検索は独立CIで検証。GPT-4水準達成は未宣言。
- 第1回ローカル対応版CI [50909433161](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/50909433161):
  Linux HTTPS、一般インデックス独立実通信（Microsoft LearnのURLを含む5資料、検索1・失敗0、
  Wikipedia代替なし）、既存CI/IFEval成功。Windows C17ビルドと4試験、英語ループバック実通信成功。
  日本語ログのPython stdout CP1252エンコードエラーで後続Windows試験が停止したため、
  試験器をUTF-8明示に補正し再検証する。Windows一般インデックス実通信も別枠で観測する。


### 自然言語対話の応答生成（2026-12-22）
- 要求の主軸は通常の自然言語入力に対する応答文生成。独立機能の追加数や知識問題の
  局所成績を完成条件としない。一般の発言を外部知識の不足として処理する経路を分離。
- `chat_converse.c/h` を追加。任意の命題文字列の発話行為、意味関係、原文・主体、
  理由・条件・対比・区別・優先・嗜好・意図・範囲限定等を構成し、既存判断APIへ投入。
- 実際の発話内に示された理由・条件と外部世界の真偽を区別。会話の明示接続、
  条件の適用・連結、理由の連鎖を構成。訂正対象だけ明示された場合は旧解釈を
  保留し、訂正内容を推定しない。会話発言から自動的に外部検索や事実記憶を行わない。
- Linux C17 WEB=1: 261対話（従前187＋追加74）、既存3試験、検索4形式、私的発言の
  非通信、ネイティブHTTPループバック検証に合格。新規語彙を入れ替えた日英試験を含む。
- 文法・意味演算は限定的であり、自由な意味理解・任意文章の生成・長期文脈保持能力の
  到達度は未確立。局所の対話適合試験とGPT-4水準比較を混同しない。BETA_COMPLETE=false。


### 会話文脈の再構成・応答生成の拡充（2026-12-22）
- 初回対話版 `ef8111b7908d0209f8f0ba871c5f66a97b1b89c1`:
  [Linux/Windows/サニタイザCI](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/50926179416)、
  [実WebRun](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/50926179622)、
  [IFEval](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/50926179334) 全成功。
  ローカルWEB=0でも261対話・既存3試験合格。ASan/UBSanはリーク検出無効で合格。
  ローカルLeakSanitizerはptrace環境で停止したため、その実行のリーク検査は未成立。
- 初回実会話で観測した課題から、直前ターンの複数命題保持、終助詞の発話行為用正規化、
  指示語の先行命題との結合、再整理、規範文処理、経過記述、優先質問、会話停止/転換を実装。
  条件構造は前提適用を維持し、同じ「たら」でも文末時制等によって事象経過と区別する。
- 追加20対話を含む281対話（旧187＋94）、WEB=1の既存3試験・ローカルHTTP、
  日本語/英語の連続対話、主体・意味関係・非通信フラグを検証。
  長期の意味保持、曖昧性解消、任意の知識を用いた自由な文章生成は残課題である。

- 文脈拡充版 `7ec94b9d6bee2aa5d81d63d20a7147fcf5449f23` の独立CI:
  [Linux・Windows・ASan/UBSan/LeakSanitizer](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/50927142417)、
  [Linux・Windows実WebRun](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/50927142437)、
  [全541問IFEval](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/50927142429) の各ジョブに合格。
  CIではリーク検出を有効にした281対話の実行と意図的リークの検出確認が成功。
  IFEval厳密62/541、緩和64/541で従前63/541・65/541から各1問低下。
  合格とはビルド・試験・評価の完走を指し、品質目標への適合を意味しない。

### 会話意味グラフ・根拠付き説明生成（2026-12-22）
- `chat_meaning.c/h` を実チャット経路に統合。原文・発話ターンと任意命題間の関係を
  最大96件保持し、非隣接ターンの条件適用、理由と優先関係の連鎖、競合検出、
  訂正時の撤回と文脈の再構成を既存判断機構へ接続。外部事実との混同を禁止。
- `chat_ground.c/h` を統合。発言中の明示事実と内蔵知識の照合、公開説明質問への
  WebRun、検索文書中の明示的説明関係と焦点・役割の対応に基づく出典付き応答を追加。
  文書内容の独立した真偽検証とは区別し、私的・文脈依存質問の通信を抑制する。
- ローカル Linux C17 WEB=1: 全341対話（従前281＋60）、既存3試験、検索4形式、
  私的質問の非通信、エンドポイント境界、HTTPループバックに合格。
- 語順・文法・命題照合は限定的。任意の意味理解・自由な文章生成は未達成。
  この改訂の独立CIと外部評価は別途実測する。BETA_COMPLETE=false。

- 意味グラフ統合版 `e1dfc80aa25c1d4f017e298f896f911d31c6ae4f`:
  [C17 Linux/Windows・ASan/UBSan/LeakSanitizer](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/50940065224)、
  [実WebRun Linux/Windows](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/50940065213)、
  [IFEval全541問](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/50940065261) 全成功。
  リーク検出有効下の341対話と意図的リーク検出の双方を確認。
  Linux libcurl／Windows WinHTTPの実HTTPSおよび一般検索成功、Windows配布物
  [minidora-c-beta-windows-local](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/50940065213/artifacts/17498340066)
  を生成。IFEval厳密62/541、緩和64/541で前版と同点。BETA_COMPLETE=false。

### 複合命題・分類関係の会話内推論（2026-12-22）
- `chat_infer.c/h` を通常の入力経路へ接続。任意の命題文字列を最大256個の
  符号付き命題と明示AND/OR式に構成し、複数発言から条件適用・選言消去・帰結の連鎖を
  有限閉包として計算。未確認の前提を示し、独立した成立済み帰結は保持する。
  反対根拠と依存関係を原文付きで再評価。仮定は一時的作用、訂正は原文撤回に基づき
  閉包を再構成。発言と条件の投入順序に依存しない。
- `chat_categorical.c/h` を追加し、既存の `chat_logic.c` 分類証明機構を
  会話意味グラフの原文と連結。明示的な量化・所属関係の推移、否定と前提競合、
  既知語彙・未知概念名の応答を生成。決定は既存のHDS判断モジュールを使用する。
- Linux C17 WEB=1 全452対話（前版341＋111）、既存3試験、検索形式・通信境界、
  HTTPループバック合格。非通信の複合推論、仮定非永続化、訂正、否定・競合、
  言い回し変換、順序入替え、独立帰結、未知語の置換も検証。
- 構文は明示された完全文中心で、一般的な意味同一性、曖昧性解消、任意文章の
  自由生成は未確立。独立CIと外部評価を別途計測する。BETA_COMPLETE=false。

- 複合命題・分類推論版 `ed57de2d28a82b9c6e3bc9e85a2a72bb8663138b` の独立CI:
  [Linux/Windows・サニタイザ](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/50943972978)、
  [Linux/Windows実WebRun](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/50943972997)、
  [IFEval全541問](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/50943973052) 全成功。
  リーク検出有効下で452対話、意図的リーク検出を確認。
  一般検索はLinux libcurlとWindows WinHTTPの双方で実HTTPS通信成功。
  [Windowsネイティブ配布物](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/50943972997/artifacts/17498079422)。
  IFEval厳密62/541、緩和64/541（前版同点）。自由な自然言語応答の品質目標は未達。

### 意味座標・文章構成・複数Web資料統合（2026-12-22）
- `chat_concept.c/h`: 主体・状態述語・対象・時制・極性・根拠を分離。
  会話で明示された別名定義と既知の状態語彙を通常の推論に接続。
  別名競合は未確定、否定・時制は別の座標、定義の出典を証明に含める。
- `chat_discussion.c/h` と `chat_textplan.c/h`: 会話の主張・具体例・
  根拠・判断軸・反例成立条件・行動提案を独立した論述単位から構成。
  一般行動知識は準備・初動・検証の座標として追加。
- `chat_scene.c/h`: 登場人物・主題・場面・対話・状態変化から創作する
  場面計画を追加。旧六目的の物語計画と併存し、創作用の描写語彙は
  世界事実と分離。
- `chat_synthesis.c/h`: 検索資料の明示関係を連結し、各資料のURLと
  原文を保持。属性の競合は未確定として説明。代名詞の資料間同一視を禁止。
- 全体を既存C17通常応答経路・判断モジュール・ローカルWebRunに統合。
  旧452対話に56対話を追加（508対話）。Linux WEB=1のポート・値・状態・
  対話試験とローカルHTTP統合試験合格。未知名称の置換、別名競合、時制・
  極性、会話内論旨、場面創作、複数資料の結合・属性競合を検証。
- 未確立: 任意構文の理解・意味同一性、自由な長文生成、任意の創作・
  反例生成、外部品質目標。今回の機能試験をGPT-4同等の証明とはしない。
  BETA_COMPLETE=false。独立CI・外部評価は別途記録。

### 開放語彙・会話内属性・汎用比較・目的計画
- `chat_openverb.c/h`: 日英の明示文法から辞書外動詞を一時座標へ結合。
  出来事グラフで主体・対象・場所・時間を再利用し、短い省略質問、訂正と
  話題終了を反映。未知語の定義・翻訳は捏造しない。
- `chat_sessionfact.c/h`: 会話中の明示属性を一時コーパスへ投影。
  知識・永続記憶と分離し、同一属性の競合は未確定。話者が述べた内容と
  外部知識を区別し、私的対象を自動WebRunしない。
- `chat_deliberate.c/h`: 任意名称の選択肢、明示的な数値評価軸と大小方向から
  支配関係・トレードオフを計算。重み・未知数値は補完しない。
- `chat_goalplan.c/h`: 目的・障害に基づく条件付き経路を既存計画機構で構成。
  前提解消、代替・範囲縮小の成立条件と目的保持を区別。
- `chat_synthesis.c`: 質問対象に直接結び付く検索資料の定義・挙動・属性を
  文章化し、出典と競合を保持。一般説明と対応する解説文要求を統合。
- Linux C17 WEB=1で既存3試験、626対話（508+118）、出典競合、私的検索境界、
  実HTTPループバック合格。任意構文・任意言語・自由な長文生成の保証は未達。
  BETA_COMPLETE=false。外部評価は同一版の独立CIにて別途計測。

## C対話モジュール拡充（制約・単位・会話焦点）

- 比較判断：必須上下限と最適化基準を分離。明示された未測定候補を排除しない。
  既存の単位変換係数を共有し、異次元、欠測、競合、条件不成立を区別する。
- 会話属性：明示属性の主体・関係・値を応答に反映し、指示語による参照を保持。
  独立属性の部分解決と会話内スコープを維持し、公知の値で代用しない。
- 出力条件：ASCII大文字・小文字の明示指示を内容要求から分離し、実測判定。
  競合・保護対象の改変は未適合として扱う。
- Linux C17 WEB=1の対話744件（626+118）、既存3ネイティブ試験、
  HTTPループバック合格。独立CI・全IFEvalは同一版で別途計測。
  旧系統・判断コアは変更していない。BETA_COMPLETE=false。


### Dimensioned writer continuation

Implementation `3fe2eb83d513cba36d7dc880074f6b62a6a359b5`: added shared topic/dimension plan and
bounded creative/proposal generation. Public C17 module tests 1,103/1,103,
Linux/Windows/sanitizer and real WebRun CI successful. Existing legacy
systems remain frozen. Scores and remaining requirements are tracked in
BENCHMARKS.md and SYSTEM_COMPLETION.md; arbitrary response and writing
are not complete.


### Coordinated source discourse continuation

Implementation `7f1f0dad69dd89966a2ff2221a9716ac389b4249`: bounded source clause chains, nonrestrictive
subject relatives, attribute-of-subject query interpretation and ambiguity
retention. All 1,112 normal-entry regressions/requirements cases passed;
Linux/Windows, sanitizer and live WebRun CI passed. No completion
declaration; see SYSTEM_COMPLETION.md and BENCHMARKS.md.


### Owned workflow results continuation

Implementation `6f25d8af98e7b65659b73fb53247afd5ac424e0c`: explicit earlier-step dependencies,
retained typed results and document snapshots, multi-owner composition
and failure isolation. 1,134 independent regression/requirements cases
passed. Native C17/Linux/Windows/sanitizers and actual WebRun verified
(the general-index provider initially returned HTTP 202; rerun succeeded
without changes). Completion remains open.


### Conditional workflow continuation

Implementation `4977bee40518ec8bcb02af8a48c2e189dbd78622`:
observed-state guards, HDS-controlled branch selection, inactive states,
and typed optional edges for aggregate results. 1,144 ordinary API
acceptance/regression turns. Linux/Windows/sanitizers and real WebRun
all succeeded. BETA_COMPLETE=false; frozen systems untouched.


### Explicit source discourse edge continuation

Implementation `0dc6167b47c762c8d8f3645cc8756d9e25cca767`: document-scoped directed causality,
chronology/co-occurrence and exact source-span anchor traversal.
1,156 normal-entry requirement/regression turns passed. Linux/Windows,
sanitizers and WebRun passed; actual provider retry documented.
No change to the decision core or frozen systems. BETA_COMPLETE=false.


### Shared discourse semantics continuation

Implementation `1be251364d53bcb5b5358e44484a80285bd2f7f9`: shared actual source relation semantics
in reading and integrated authorship with immutable typed content
ownership and draft rollback on non-unique chronology. All 1,163
ordinary API regressions/requirements passed. Linux/Windows/sanitizers
and actual WebRun passed; initial provider failure retained.
BETA_COMPLETE=false; decision core and frozen systems unchanged.


### Source participant identity continuation

Implementation `2b948b84996dacc561018961d0c709a67455f1d8`: sorted source-local identity groups,
definite description/participant matching across clauses and
causal/temporal queries, proof retention, competing identities and
question scope exclusion. All 1,180 ordinary API regressions and
requirements passed including Linux/Windows/sanitizers and actual
WebRun. BETA_COMPLETE=false; frozen systems unchanged.


### Contract-aware semantic rewrite continuation

Implementation `31d307bafae7a6825952bbb9576537ccc68495ff`: source-unit meaning coverage, grammatical
agreement, alternate clause and discourse realization, composition of
tested semantic alternatives with output contracts, and safe material
snapshot ownership. All 1,193 independent ordinary API tests passed,
including Linux/Windows/sanitizers and actual WebRun. BETA_COMPLETE=false;
decision core and frozen systems unchanged.


### Retained output and versioned document contract continuation

Implementation `bd89b916b74358e93b2adc184bfb0290359d836b`: distinct accepted content, contract, printed
response and typed result; scoped revision, additive and reset operations;
named version contract identity, retained-constraint content revision,
and deictic draft selection. All 1,248 independent ordinary API tests
passed, including Linux/Windows/sanitizers and actual WebRun.
BETA_COMPLETE=false; decision core and frozen systems unchanged.


### Curated lexical concepts continuation

Implementation `1a665cdf3a5127d730169f296963728227d813e9`: C17 runtime and build-only compiler for pinned
bilingual lexical concepts, explicitly scoped sense lookups and conservative
shared-verb-sense matching, vendored corpus licenses. Native and actual
WebRun CI passed 1,253 ordinary dialogue requirements/regressions. No
benchmark-driven development and no learned model. BETA_COMPLETE=false.


### Compositional lexical observation continuation

Implementation `04f1141141e73d36c6e9bd745ab4e8733d11b51d`: explicit taxonomy paths, all-source-sense
classification, explicit sense narrowing, shared normal semantic lookup,
comparison, source-local reading and explanatory authorship grounding.
1,264 independent normal-entry turns and all native/sanitizer/live WebRun
CI jobs passed. BETA_COMPLETE=false; frozen systems unchanged.


### Japanese source-local discourse continuation

Implementation `e5958ce40b9bbacb08f279641d64487e1aed63a9`: reverse/forward dictionary-attested morphology, explicit Japanese document-local event and state discourse, time and negation, source focus, retained conditional inference. 1,276 independent normal-entry dialogue turns, native Linux/Windows/sanitizers and actual WebRun all passed. Frozen systems unchanged; BETA_COMPLETE=false. Independent scores unchanged; see BENCHMARKS.md.


### Attributed proposition and purpose continuation

Implementation `fbc0ba7a19524da6fabe5543920491a865889ad6`: attributed and intentional content, purpose/destination separation, compositional interrogatives and lexical POS observations integrated in the source graph and authoring observation. All 1,299 independent normal-entry dialogue turns, Linux/Windows/sanitizer and actual WebRun CI passed. Frozen systems unchanged; BETA_COMPLETE=false. Public scores unchanged; see BENCHMARKS.md.


### Productive composition continuation

Implementation `382bf973b31211892dc3f7168ef204b1e62f8566`: ordered meaning units, lexical scene-role selection, independent contract verification of full candidate surfaces, bounded product search, shared with explicit practical authoring. 1,302 independent ordinary-entry turns and all native, sanitizer and actual WebRun CI jobs passed. Legacy implementations unchanged. The public scores remain unchanged; BETA_COMPLETE=false.


### Relative-clause projection continuation

Implementation `99710890562f9f3a7f8125e7d7ab08ddd0955a3c`: restrictive subject/object-gap reference binding, nonrestrictive supplements and content-plan observation, scope/ambiguity preservation. 1,313 independent normal-entry turns and all native, sanitizer and live WebRun jobs passed. Frozen systems unchanged. BETA_COMPLETE=false.


### Outer request and composite-output continuation

Implementation `50165f49dff54d56814d53790d92ad380e31eb7a`: outer speech-act compilation, independent implicit workflow edges, owned source-list disambiguation, per-step and aggregate contract intersection and compact calculation surface. 1,326 independent dialogue turns and Linux/Windows/ASan/UBSan/leak detection passed. Actual WebRun: all jobs passed. Frozen systems unchanged. BETA_COMPLETE=false.


### Shared clause grammar continuation

Implementation `4b487a76e69d57ebb6dc1ce4ee61c1e31fabe473`: grammatical lemma versus concept identifier separation, fully accounted clause group semantics, transfer participant and interrogative coordination, plural evidence sets, reversible group surfaces. 1,344 ordinary-entry requirement/regression turns, Linux/Windows/ASan/UBSan/leak and actual WebRun CI passed. Frozen systems unchanged. Official benchmark scores unchanged; BETA_COMPLETE=false.


### Public source-coordinate continuation

Implementation `a12a3986ac900fde67688cd41dc9e1feebe941dc`: shared English public event inversion, strict source-scoped clause/identity graph, HDS conflict handling, private automatic search guard and retained source-answer coordinate. 1,357 ordinary-entry requirement/regression turns, Linux/Windows/ASan/UBSan/leak and actual WebRun CI passed. Frozen systems unchanged. Public scores unchanged. BETA_COMPLETE=false.


### Typed evidence authoring continuation

Implementation `86fe345332b6f48b3163868b79c502042858b1bf`: direct result-to-content composition, scoped qualified descriptions/calculations, equivalent event consolidation with all proof records, retained source-question/answer conflict check and clone preservation. 1,360 ordinary-entry requirement/regression turns and Linux/Windows/ASan/UBSan/leak and actual WebRun CI passed. Frozen systems unchanged. Public scores remain unchanged; BETA_COMPLETE=false.


### Japanese source-evidence continuation

Implementation `509836a1ce4d785bc85abe66b3a8db75503f43e6`: shared source graph projection for explicit Japanese role/predicate/time/polarity coordinates, inverse transfer perspective, strict source admission and private-scope guard, typed source evidence and integrated report composition; empty-alias-table memory safety correction. 1,372 ordinary-entry requirement/regression turns and Linux/Windows/ASan/UBSan/leak and actual WebRun CI passed. Frozen systems unchanged. Public scores unchanged; BETA_COMPLETE=false.


### Source-grounded prose and joint realization continuation

Implementation `70a7053d9ce4f959c62a2e34bba82c19eaed9139`: body realization with source-scoped polarity, competing values, rhetorical role preservation and joint verified surface choice; corrected compiled-contract routing to ordinary source composition. [Native CI](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51308437512): 1,378 requirement/regression turns; Linux/Windows/ASan/UBSan/leak checks passed. [Actual WebRun](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51308437440) passed. [Independent fixed-oracle CI 51308737513](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51308737513): all 23,510 inputs returned, scores and internal closure counts unchanged; maximum attainable scores unmet. Frozen systems unchanged. BETA_COMPLETE=false.


### Compositional request and source workflows continuation

Implementation `42114d597dea64ed696429573182a7e69441ccba`: quoted source admission, independent interrogative coordination, source-owner dependencies, aggregate factual focus, complete typed result transfer and calculation shell normalization. [Native CI](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51311602464): 1,393 requirement/regression turns; Linux/Windows/ASan/UBSan/leak checks passed. [Actual WebRun](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51311602504) passed. [Independent fixed-oracle CI 51311881328](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51311881328): all 23,510 inputs returned, scores and internal closure counts unchanged; maximum attainable scores unmet. Frozen systems unchanged. BETA_COMPLETE=false.


### Source-bound query cursors, answer archives and modifier boundaries continuation

Implementation `a634aeac9d57d86142fb527b974391862c7fe9d8`: accepted document-local query cursor, role-only follow-ups and participant substitution, bounded accepted-answer archives for ordinary source-grounded authoring, isolated hypothesis adoption and modifier boundary correction. [Native CI](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51323443487): 1,418 requirement/regression turns; Linux, Windows and ASan/UBSan/leak checks passed. [Actual WebRun](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51323443439) passed. [Independent fixed-oracle CI 51323870752](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51323870752) succeeded. All 23,510 inputs returned, zero API rejections, runtime WebRun calls or transport errors. CoQA EM 0.5%, F1 0.9%; Multi-IF pooled four-metric mean 17.01160254990843%; COLLIE 102/2080 (4.903846153846154%). Scores are unchanged from main. Internal closures: CoQA 109/7,983 (previously 110), Multi-IF 1,235/13,447, COLLIE 0/2,080. Internal closure is not correctness. Maximum attainable scores are unmet. The broader pronoun-resolution candidates (`f0bcc0c`, `a71ff2ac`) passed their native tests but measured CoQA EM 0.4% / F1 0.8%, below the verified main 0.5% / 0.9%; other official scores remained unchanged. They remain on separate verification branches, not released. The new cursor/archive and modifier grammar were independently integrated on main, retaining the hypothesis-isolation correction but not the broader pronoun-resolution change. Aggregate evidence for the rejected candidates is preserved; no individual benchmark input or output was consulted. Frozen systems unchanged. BETA_COMPLETE=false.


### Session-scoped response contracts and finite-lifetime overrides continuation

Implementation `a50fab022badaa9ec09860f0a692342b123d0858`: separate HDS-adopted session format, temporary overlay/expiration, exact one-answer exception, independent add/replace/remove/clear operations, scope ownership and contract intersection for the ordinary top-level response and aggregate workflow. [Native CI](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51330462861): 1,468 independent requirement/regression turns; Linux, Windows, ASan/UBSan/leak checks passed. [Actual WebRun](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51330462841) passed. [Independent fixed-oracle CI 51330590342](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51330590342) succeeded. All 23,510 inputs returned, zero API rejections, runtime WebRun calls or transport errors. CoQA EM 0.5%, F1 0.9%; Multi-IF pooled four-metric mean 17.01160254990843%; COLLIE 102/2080 (4.903846153846154%). All scores remain unchanged from the verified main. Internal closures: CoQA 109/7,983, Multi-IF 1,235/13,447, COLLIE 0/2,080 (unchanged); internal closure is not correctness. Maximum attainable scores remain unmet. The independently developed finite-boundary/nominal grammar candidate [161cfad](https://github.com/gatchimuchio/MINIDORA-BETA/commit/161cfada6fe3631b986482a1644a6bfb036caf8f) passed 1,428 native requirement/regression turns and actual WebRun, but CoQA EM decreased to 0.4% (F1 0.9%, other scores unchanged). It remains on its separate verification branch. Its aggregate evidence is preserved in [finite grammar candidate](evidence/oracle-observation-20261223-finite-grammar-candidate). The session-scoped response contract implementation was developed from the verified main, not by adopting that candidate. Frozen systems unchanged. BETA_COMPLETE=false.


### Versioned multiple-reference ownership and source synthesis continuation

The reference registry separates the current working reference from up to 16 named reference owners, 8 retained versions per name, 32 retained versions total, and 2 MiB of retained source text. Each version owns its text, passage facts, event graph, discourse/reading index, cursor and accepted result archive. Selection is an explicit owner/version transition; a question to a particular version does not select it. A save of the working source moves its read state; a save under another name, update, or restoration creates a new version with a fresh reading state. Old versions remain intact until explicit deletion. Capacity rejection never evicts existing material. Clearing an active named reference detaches it rather than deleting it; an independent working reference can be reselected. Named reference raw material and accepted answers are distinct sources for analysis, comparison and composition, with precise version labels and duplicate resolved-owner rejection. Conflicting source observations are reported as competing claims, not a reconciled world fact. The user must explicitly quote each colon-delimited payload inside a composite workflow; unbounded payload clauses stay data, not commands. Registry acknowledgements preserve prior accepted content and do not consume temporary format-answer counts. State is session-local, not cross-process durable storage. HDS validates requested transition and source digests before state mutation.

Implementation `9762d4d75923047ddb631c4dc7136e933e125243`. [Native CI](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51334533050): 1,502 independent requirement/regression turns, Linux, Windows, ASan/UBSan/leak checks passed. [Actual WebRun](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51334532943): public general-index, HTTPS and Windows-local jobs passed. [Independent fixed-oracle CI 51334653129](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51334653129) passed. Same fixed official datasets, checkers, ordinary API, WEB=0, lexical digest and seed. All 23,510 inputs returned, zero API rejections, runtime WebRun calls or transport errors. CoQA EM 0.5%, F1 0.9%; Multi-IF pooled four-metric mean 17.01160254990843%; COLLIE 102/2080 (4.903846153846154%). All scores and internal closures (109/7,983; 1,235/13,447; 0/2,080) remain unchanged; maximum attainable scores remain unmet. Internal closure is not correctness.

The new functionality is bounded by explicit selectors and existing read/synthesis semantics. Arbitrary cross-source anaphora, open paraphrases, arbitrary requests, persistent storage and unrestricted prose remain incomplete. The initial independent fixture incorrectly required closure for conflicting source values; the corrected oracle checks both values, named provenance, unresolved status, and the explicit conflict. The compound fixture uses the existing fully quoted payload boundary. Frozen systems unchanged. BETA_COMPLETE=false.

## Generalized source workflows and named artifact operations (2026-12-23 JST)

The source workflow partition preserves original data ownership. An explicitly sequenced request can start with independent actions, use completely quoted or standalone-line-fenced intermediate source operands, and finish with an unquoted source/question/structured-edit operand. The final unbounded operand owns the entire remaining input; apparent commands inside it are data (or, for an explicitly declared edit, the edit module's own operand syntax). Standalone-line fences are required: embedded backtick sequences cannot authorize a later action. Only a recognized source shell and an explicit outer transition license the supplemental partition; ordinary legacy single-source requests remain unchanged. Named reference, accepted named-reference answers and named draft selectors now work at the ordinary summary, rephrase, format and authoring entry, without changing the active reference or selecting the named draft. The artifact ticket binds the resolved owner/version and exact source digest. Expository document genres can integrate multiple exact source owners in the shared composition engine; source labels and competing observations are retained. Workflow dependencies bind named material saves/editions and the accepted source-answer archive, so an unresolved requested read cannot be silently substituted with an older answer set.

This does not infer arbitrary payload boundaries from unquoted prose: intermediate sources still need explicit closure, and the final unbounded source cannot be followed by executable requests. Named selectors are explicit, multi-source composition is currently expository, and underlying meaning and genre quality remain bounded. The test fixture initially expected the word "prerequisite"; the observed valid diagnostic was "preceding required action is unresolved". It was corrected to verify non-execution and the actual TASK_UNRESOLVED / TASK_BLOCKED states, not a particular wording. A subsequent boundary audit tightened fence closure and added an independent inline-backtick safety fixture.

Implementation [`2bb53febfbb2faf347d580fedb63323954290e1e`](https://github.com/gatchimuchio/MINIDORA-BETA/commit/2bb53febfbb2faf347d580fedb63323954290e1e). [Native CI](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51339197746): 1,528 independent requirement/regression turns; Linux, Windows, ASan/UBSan/leak checks passed. [Actual WebRun](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51339197733): live HTTPS and Windows-local passed; general-index-live failed twice (provider HTTP 202 rejected, as required by the existing response validation; fallback Wikipedia material was retrieved). [Earlier candidate live WebRun](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51338092118) passed all jobs, and the final revision did not change WebRun code. General-index availability on the final revision remains unverified: this is a development integration, not a fully green release. [Independent fixed-oracle CI](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51339529182) passed all jobs with the same fixed official datasets, checkers, ordinary API, WEB=0, lexical digest and seed. All 23,510 inputs returned, zero API rejections, runtime WebRun calls or transport errors. CoQA EM 0.5%, F1 0.9%; Multi-IF pooled four-metric mean 17.01160254990843%; COLLIE 102/2080 (4.903846153846154%). All official aggregate scores unchanged; internal closures: CoQA 109/7,983, Multi-IF 1,232/13,447 (previous 1,235), COLLIE 0/2,080. Internal closure is not correctness; maximum attainable scores remain unmet. The earlier candidate `0eddabd228f4cc4044967d8bb1e5efac6a37e259` passed 1,526 native turns and [its oracle run](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51338441796) returned the same scores.

R01–R13 remain OPEN; BETA_COMPLETE=false. Remaining domains: open request/meaning acquisition and disambiguation, cross-source discourse and evidence selection, productive reasoning, long-form/creative document planning, arbitrary semantic edits, multilingual realization, semantic standing conditions and authorized durable state. Frozen systems unchanged.

## Cross-owner source questions and evidence retention (2026-12-23 JST)

The shared typed selector grammar now supports multi-source reading, including a retained reference or exact named reference revision and a current or named draft version. The same request is evaluated independently in a fresh index for each source, with no previous document cursor or implicit referent imported. No document body becomes a command or WebRun request. Each independently accepted answer is retained with the source statement, owner, revision and source digest; accepted reference records are appended to the source's own archive without changing its selected reference or read focus. A separate HDS decision binds the exact request, source identities/digests, per-source evidence and aggregate answer. Per-source mode requires all answers and provenance to be available; common-answer mode additionally requires identical answer surfaces across sources. This is agreement of returned answers, not proof of external truth or cross-source entity identity. Missing or conflicting values remain visible and unresolved; a missing selector or duplicate resolved owner is rejected before reading. A failed required multi-source read prevents a later workflow step from silently using its old accepted-answer archive. Standing output constraints cannot discard or transform source evidence.

Explicit source selection, bounded source indexes/retained answers and exact common-answer comparison are still required. The reader does not establish cross-document coreference, semantic equivalence of differently worded answers, or arbitrary multi-document inference. Reference answer archives remain session-local; drafts have no independent persistent reading archive. The initial candidate failed strict C17 compilation because of a misleadingly indented cleanup statement; the corrected candidate passed 1,549 turns and the final candidate added duplicate-owner, polarity and connected private-source isolation tests (1,556 turns).

Implementation [`9fc9e06d46b469d7719f4e10be59b5d06e3edff8`](https://github.com/gatchimuchio/MINIDORA-BETA/commit/9fc9e06d46b469d7719f4e10be59b5d06e3edff8). [Native CI](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51343453456): 1,556 independent requirement/regression turns; all Linux, Windows, ASan/UBSan/leak jobs passed. [Actual WebRun](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51343453487): all live general-index, HTTPS and Windows-local jobs passed. The previously reported general-index HTTP 202 failure of the preceding development integration also cleared on its [main CI](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51341159962); the [main native CI](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51341159742) passed. [Independent fixed-oracle CI](https://github.com/gatchimuchio/MINIDORA-BETA/actions/runs/51343640590): all three scoring jobs passed, with the same fixed public datasets, checkers, ordinary API, WEB=0, lexical digest and seed. All 23,510 input turns returned; zero API rejections, runtime WebRun calls or transport errors. CoQA EM 0.5%, F1 0.9%; Multi-IF pooled four-metric mean 17.01160254990843%; COLLIE 102/2080 (4.903846153846154%). All official aggregate scores and internal closures (109/7,983; 1,232/13,447; 0/2,080) remain unchanged; internal closure is not correctness. Maximum attainable scores remain unmet.

R01–R13 remain OPEN; BETA_COMPLETE=false. Next integrated construction: expose typed proposition roles/tense/modality/polarity and original source coordinates across reading, content material and authoring (rather than string-based event keys), preserving exact opaque spans, causality, owner identity and accepted evidence. Open request/meaning acquisition, broad inference, productive long-form and creative planning, semantic edits, multilingual realization, standing semantic conditions and authorized durable state remain incomplete. Frozen systems unchanged.
