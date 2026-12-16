# MINIDORA C17 利用案内

版: `0.1.0-dev.C90`（`MINIDORA C 0.1.0-dev.C90 (JSONL 1)`）。開発中のC17スナップショットであり、継承対象のBETA能力すべてが完了したという意味ではありません。Python版とRust版は独立した凍結系統です。

## Windowsへ導入して起動

Visual Studio 2022 Build ToolsとWindows SDKで実行物をビルドし、NSIS 3.13を利用できる状態で次を実行します。

```bat
c\package\windows\build.cmd
```

インストーラは `c\dist\MINIDORA-C-0.1.0-dev.C90-<SOURCE_SHORT>-Setup.exe` に生成されます。`SOURCE_SHORT` はコミット済みソースSHAの先頭12桁です。実行物は `bin`、同梱の知識JSONLと索引は `data\knowledge` に入り、利用案内と出典表示も同梱されます。スタートメニューのショートカットが通常の起動口です。既定の主体・会話では `%LOCALAPPDATA%\MINIDORA-C-BETA\state\local\default.jsonl` に保存され、ショートカットとコマンドラインの既定起動で同じ会話を再開します。

インストール完了画面から、その保存先を使ってCLIを起動できます。

ソースからビルドする場合は、Visual Studio 2022 Build ToolsのC++ワークロードとWindows SDKを用意し、`c\build.cmd` を実行します。実行物は `c\build\minidora.exe` です。

## コマンドラインから起動・再開

リポジトリ直下から:

```powershell
.\c\build\minidora.exe
```

Ctrl+Cまたは標準入力の終了で閉じます。既定の会話は `%LOCALAPPDATA%\MINIDORA-C-BETA\state\local\default.jsonl` に保存され、同じコマンドで再起動すると再開します。明示的に保存先を選ぶ場合は `--state` を指定してください。英語出力は `--lang en`、日本語出力は `--lang ja` です。`--help` に利用可能な入口を表示します。対応する旧Rust SQLiteファイルまたは `state.sqlite3` を含む状態ディレクトリは、継承履歴として読み取り専用で開きます。新しいCのターンは隣接する別JSONLへ保存し、元DBとblobは変更しません。未対応・破損状態は元を変更せず拒否し、インプレース移行はしません。

Windowsの対話CLIでは、起動時に `--asr-assets DIR` を指定すると `/listen WAV_PATH` でWAVを送信できます。`/record [秒]` は既定のマイクから1～10秒（既定5秒）をメモリ上に録音し、`/record send` で既存の音声認識・会話経路へ送り、`/record off` で破棄します。

## ローカルブラウザー

一人用のローカル入口:

```powershell
.\c\build\minidora.exe --browser --state "$env:LOCALAPPDATA\MINIDORA-C-BETA\state\local\default.jsonl"
```

表示されたloopback URLを開きます。CLIと同じ保存会話を使い、プロセス終了で待受を停止します。画面からUTF-8テキスト、CSV、PDF、XLSX、PNG、JPEGを最大8件・合計2 MiBまで添付できます。添付はCLIと同じC文書読取器・会話コアに渡します。画像OCRには起動時の `--ocr-assets` 指定が必要です。ホスト型プレビューでは添付を受け付けません。リモート接続も提供しません。

## ホスト型プレビュー候補

`package\huggingface\stage.ps1` はC言語だけのDocker Space候補を `c\dist\huggingface-preview` に組み立てます。そのディレクトリをDockerでビルドし、7860番ポートを割り当てます。起動入口は `minidora --preview 7860 --lang en` で、CLIと同じCセッションコアを呼びます。

訪問者ごとにランダムなHttpOnly cookieと一時JSONL状態を分けます。最大16訪問者、入力4KiBです。APIは開く時点で1MiB以下の状態を受け付けます。処理済みの一回の入力で上限を超える場合があり、その後のAPI要求は拒否されます。30分間操作がない訪問者は無効になり、期限切れファイルは次の訪問者受付時または正常終了時に削除されます。プレビューではウェブ接続先を許可せず、ローカルファイル、文書添付、ローカルoutboxを露出しません。これらはプレビュー入口の制約であり、デスクトップ製品の能力を変更しません。リポジトリにあるのはローカル候補で、公開・配備はしていません。

## C APIへの組込み

先にビルドし、C17アプリケーションで `c\include\minidora.h` を読み込み、`c\build\minidora.lib` をリンクします。主な公開入口は `md_session_open`、`md_session_open_configured`、`md_session_step`、`md_session_history`、`md_session_cancel`、`md_result_release`、`md_session_close` です。入力はUTF-8です。各 `MdResult` は `md_result_release` で解放します。戻り文字列は入力バッファを借用しません。実行物と静的ライブラリは同じCソース集合から作られます。

音声入力には、固定したJulius資材のディレクトリとWAVパスを渡す `md_voice_recognize`、または呼出側が保持するWAVバイト列を渡す `md_voice_recognize_bytes` を使います。認識結果 `MdUtterance` は文字列・原音SHA-256・フレーム数を持ち、`md_session_submit_voice`／`md_session_submit_voice_keyed` がテキスト入力と同じ会話コアへ渡します。採用済み回答を音声化するときは、まず `md_session_answer_text` に判断IDを渡し、その返却テキストを `md_speech_wave` に渡します。返却テキストとWAVバイト列は、CRTをまたぐ解放の不整合を避けるため `md_memory_release` で解放します。これらのAPIはWAVファイルを書き出さず、Windowsではインストール済みのデスクトップ音声を使います。

## 通信とローカルデータ

通常起動は待受をせず、外部ホストも許可しません。Windows CLIでは `--allow-web HOST` でホストを明示できます。取得の可否はコアの既存認可が引き続き判断します。初期知識は `data\knowledge` に同梱されます。Cの会話状態はローカルJSONLです。旧Rust SQLiteは履歴参照元として読み取り専用で扱い、C側は別のJSONLを使います。凍結Rustの保存状態は変更しません。

任意のWindows PDFium/OCR資材はアプリが取得せず、通常会話にも不要です。詳しい挙動と出典は[C17 README](../README.md)、[知識パック案内](../data/knowledge/README.md)、[NOTICE](../NOTICE)を参照してください。

## 結果とエラー

C APIは呼出結果として `MD_OK`、`MD_REJECTED`、`MD_ERROR` を返します。コア判断は返却された判断・状態・作用JSONLで確認します。保留または拒否された判断を通常回答の成功とは扱いません。ブラウザー入口は不正・未対応・資源上限にHTTP 4xx、内部処理または状態保存の失敗に5xxを返し、失敗を通常の会話回答へ置き換えません。

## ビルド時と実行時の依存

Windows CLIはMSVCのC17、Windows SDK、システムWinHTTPとWindows ICUライブラリを使います。インストーラ作成にはNSIS 3.13を追加で使います。NSISはビルド時のみで、MINIDORAの実行時依存ではありません。POSIX CLIはC17コンパイラとシステムICUを使い、HTTPS取得には利用可能なlibcurl 8.5以降を使います。Docker候補はUbuntu 24.04でビルドし、最終イメージには対応する実行時ライブラリだけを入れます。製品経路にPython、Rust、LLMランタイムは不要です。

