# ミニドラ C-beta 共有施工制御プロトコル v1

対象: `gatchimuchio/MINIDORA-BETA` の C-beta の30分交互タスク。管理ブランチ `cbeta-automation-control` は施工状態専用であり、製品mainへマージしない。ナノドラ、凍結系統、採点器は対象外。

## 排他と所有
1. GitHubで管理ブランチの実HEAD Hと、そのコミットSHAをrefに指定した `minidora-automation-control/state.json` を読む。HTTP 404や不整合を空状態に置換しない。タスク個別の状態取得APIは正本としない。
2. 有効リース中は他の実行は読み取りだけを行い終了する。所有者がないか、UTC期限が過ぎた場合は、main、候補ブランチ、CI、測定実行IDとpending_actionを照合し、前実行の作用が確定したか復旧する。
3. 取得時は generation+1、スロット/実行時刻/一意トークン、現在から20分後のUTC期限を設定した新状態をHの1親コミットとして作る。管理refを expected_sha=H, force=false で更新し、実HEADと状態を再読して自分のtokenとgenerationを確認した者だけが施工可能。競合で拒否された者は現HEADを読み直すだけ。
4. 更新、リース更新、解放も常に最新管理HEADを1親とし、expected_shaによる非強制FFで行う。期限の5分前から新規外部作用禁止、必要なら期限内に同じ所有tokenで20分延長。期限経過・所有不一致なら施工停止し、再取得・現状態復旧が必要。
5. main/候補変更、測定起動等の前に、現在の所有権、対象測定ID、対象refの実HEAD、予定SHAを含む pending_action を管理refにCAS記録し、その記録を再確認してから実作用を行う。対象refには expected_sha と force=false を必須とする。結果が不明なら盲目的な再送は禁止。HEAD、CI/測定実行IDと照合して pending_action を解消する。異なるHEADや別の更新なら現物を照合し復旧または該当作用のみ停止する。
6. 処理待ちのCIやベンチのためにリースを保持し続けない。結果/候補/測定ID/段階を管理refへ記録し、リース所有欄をnullにして解放。終了直前の時限切れや応答消失の場合、次の取得者は実HEADとActionsを照合し、残った意図を回復する。競合・HTTP障害は事実に基づき再試行または復旧し、単にタスク状態APIの404を理由に施工保留しない。
7. GitHubの管理HEADを確認できない場合のみ外部変更を行わず、取得可能な読み取り・原因切り分けを継続。旧管理refの再作成、force、履歴改変は禁止。

## 開発サイクル
- mainの正規固定オラクル（CoQA、Multi-IF、COLLIE）の同版全測定/採点が完了した場合のみ、新規のモジュール大量増築を開始。結果未確定時は増築/重複測定禁止。
- 同一main・測定run IDに対する既存候補を再利用し、candidate_branch、candidate_sha、CI run IDを共有状態に記録。CI不合格なら既存不適合を是正し、通過するまで同じ候補を継続する。
- 候補の同一SHAに対するC17、WebRun全6ジョブ成功、およびmainへの非強制fast-forwardを確認して反映。mainのコード変更pushで正規測定workflow 465135866が自動起動するため、対象main SHAのrunを確認し、同じ版の測定を重複起動しない。
- 目標満点（理論上限が別に定義される場合はその上限）まで、測定→結果確定→大規模汎用能力増築→回帰試験/CI→main反映→正規全問再測定を反復。点数・測定ID・施工規模・コミットを証跡に記録。
- 実装担当はチャッピー自身。既存契約・判断コア・凍結系統を保全し、正答埋込み・設問別最適化・採点器改変を禁止。

## 次工程への受渡し
`measurement_running` の `promoted_main` と `next_measurement_run_id` が同一SHAで正規採点完了したとき、取得したリースのもとで `baseline_main=promoted_main`、`measurement_run_id=next_measurement_run_id` に更新し、前サイクル候補・次run欄をリセットして `measurement_result_ready` へ遷移する。旧サイクルは管理コミット履歴で保持する。新候補の状態は候補ブランチ実HEAD・施工台帳・Actions run IDと結び付ける。mainの同一SHA再検証CIに不合格が出た場合は、その不適合も原因究明して是正し、正常な測定そのものは中断しない。
