/* SPDX-License-Identifier: Apache-2.0 */
#include "chat_hds_valency_forms.h"

/* Explicit evaluation and attribution relations. Comparison does not by
 * itself establish equality, causality, ranking, or an accepted result.
 * Attribution describes the source actor's action, not objective truth. */
static const HmValencyRule rules[] = {
    HV3("比較・比較対象","compare","compared","compares","compared","to","what","what"),
    HV3("対比・比較対象","contrast","contrasted","contrasts","contrasted","with","what","what"),
    HV3("区別・比較対象","distinguish","distinguished","distinguishes","distinguished","from","what","what"),
    HV3("識別・比較対象","differentiate","differentiated","differentiates","differentiated","from","what","what"),
    HV3("弁別・比較対象","discriminate","discriminated","discriminates","discriminated","from","what","what"),
    HV3("関連付け・相関先","relate","related","relates","related","to","what","what"),
    HV3("関連付け・相関先","correlate","correlated","correlates","correlated","to","what","what"),
    HV3("同一視・比較対象","equate","equated","equates","equated","with","what","what"),
    HV3("混同・比較対象","confuse","confused","confuses","confused","with","what","what"),
    HV3("誤認・比較対象","mistake","mistook","mistakes","mistaken","for","what","what"),
    HV3("嗜好・比較対象","prefer","preferred","prefers","preferred","to","what","what"),
    HV3("嗜好・比較対象","prefer","preferred","prefers","preferred","over","what","what"),
    HV3("優先・比較対象","prioritize","prioritized","prioritizes","prioritized","over","what","what"),
    HV3("優先英・比較対象","prioritise","prioritised","prioritises","prioritised","over","what","what"),
    HV3("評価比較・基準","benchmark","benchmarked","benchmarks","benchmarked","against","what","what"),
    HV3("照合・基準","check","checked","checks","checked","against","what","what"),
    HV3("照合・基準","verify","verified","verifies","verified","against","what","what"),
    HV3("検証・基準","validate","validated","validates","validated","against","what","what"),
    HV3("試験・基準","test","tested","tests","tested","against","what","what"),
    HV3("比較照合・基準","match","matched","matches","matched","against","what","what"),
    HV3("較正・基準","calibrate","calibrated","calibrates","calibrated","against","what","what"),
    HV3("正規化・基準","normalize","normalized","normalizes","normalized","against","what","what"),
    HV3("換算・基準","scale","scaled","scales","scaled","against","what","what"),
    HV3("帰属判断・原因候補","attribute","attributed","attributes","attributed","to","what","what"),
    HV3("帰属判断・原因候補","ascribe","ascribed","ascribes","ascribed","to","what","what"),
    HV3("遡及・原因候補","trace","traced","traces","traced","to","what","what"),
    HV3("根拠付け・基礎","base","based","bases","based","on","what","what"),
    HV3("根拠付け・基礎","ground","grounded","grounds","grounded","in","what","what"),
    HV3("解釈・表現","characterize","characterized","characterizes","characterized","as","what","what"),
    HV3("解釈英・表現","characterise","characterised","characterises","characterised","as","what","what"),
    HV3("参照・表現","cite","cited","cites","cited","as","what","what"),
};
HV_TABLE(evaluation)
