# C-beta CI 検証時間と復旧記録

2027-01-02 JST。候補 9e399143241fb1c4aded05f7d4de63d4a9f07a81 の C17 検証 run 53254777423 では Linux/Windows が成功したが、sanitizers は全試験を完了する前に設定済みの20分で打ち切られた（05:34:05 UTC開始、05:54:17 UTC取消）。取消までの成功を全体合格とみなさない。

C-beta専用CIのsanitizersジョブの制限を40分へ変更した。ASan/UBSan/LSan、コンパイルフラグ、全回帰試験、意図的リーク検出の確認は変更しない。所要時間や合格は次の実測で判定する。

再現: `make -C c-beta WEB=0 CFLAGS="-O1 -g -std=c17 -Wall -Wextra -Wpedantic -Werror -fno-omit-frame-pointer -fsanitize=address,undefined -fno-sanitize-recover=all" test`。同一候補SHAでC17とWebRunの全6ジョブが成功するまでmain反映しない。採点器、正規ベンチマーク、判断コア、凍結系統は変更対象外。
