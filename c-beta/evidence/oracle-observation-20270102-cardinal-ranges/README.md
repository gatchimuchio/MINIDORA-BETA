# 多言語数量・出力範囲能力増築

対象測定: 53236945178 / main 5bc6a681b6bdba165d500397fd4d6dc77d269250

CoQA 7.346862 EM / 10.288958 F1、Multi-IF overall 28.382516、COLLIE 2080/2080。Multi-IFの語数、段落数、箇条書き数等の条件理解に不足があるため、数量座標の言語入口を統合する。

- 9言語の有限数詞辞書・合成数詞、ASCII/全角/Devanagari数字を上限付きで解析。
- 入力の範囲・比較・単位を既存OutContractへ統合。判断コア・評価器は不変。
- 英語の桁・連言とCJKの降順単位・ゼロを検証。生成数の上限を数詞の全解析後に適用。
- 合成試験は独立数詞・数量・境界・範囲で構成。公式設問は未使用。

独立資料: https://dictionary.cambridge.org/grammar/british-grammar/number ; https://yalelibrary.atlassian.net/wiki/spaces/YMD/pages/202030860 ; https://nith.ac.in/library/hindi/hindi_count.php ; https://francais.lingolia.com/en/vocabulary/numbers-dates-time/cardinal-numbers ; https://www.ielanguages.com/romance_numbers.html

CI結果・正規再測定は別途確定。数詞対応の増加を得点向上と同一視しない。
