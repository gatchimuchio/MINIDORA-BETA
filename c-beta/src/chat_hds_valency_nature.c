/* SPDX-License-Identifier: Apache-2.0 */
#include "chat_hds_valency_forms.h"
/* Independently declared participant/adjunct frames. */
static const HmValencyRule rules[]={
    HV3("吸収・出所","absorb","absorbed","absorbs","absorbed","from","what","what"),
    HV3("抽出・出所","extract","extracted","extracts","extracted","from","what","what"),
    HV3("取得・出所","obtain","obtained","obtains","obtained","from","what","what"),
    HV3("生産・出所","produce","produced","produces","produced","from","what","what"),
    HV3("合成・出所","synthesize","synthesized","synthesizes","synthesized","from","what","what"),
    HV3("分離・出所","separate","separated","separates","separated","from","what","what"),
    HV3("除去・出所","remove","removed","removes","removed","from","what","what"),
    HV3("濾過・出所","filter","filtered","filters","filtered","from","what","what"),
    HV3("分解・結果","decompose","decomposed","decomposes","decomposed","into","what","what"),
    HV3("消化・結果","digest","digested","digests","digested","into","what","what"),
    HV3("変換・結果","convert","converted","converts","converted","into","what","what"),
    HV3("放出・行先","release","released","releases","released","into","what","what"),
    HV3("注入・行先","inject","injected","injects","injected","into","what","what"),
    HV3("排出・行先","discharge","discharged","discharges","discharged","into","what","what"),
    HV3("浸透・行先","transport","transported","transports","transported","into","what","what"),
    HV3("変形・結果","transform","transformed","transforms","transformed","into","what","what"),
    HVI("開花・時期","bloom","bloomed","blooms","in","during","where","when"),
    HVI("開花・時期","flower","flowered","flowers","in","during","where","when"),
    HVI("成長・時期","grow","grew","grows","in","during","where","when"),
    HVI("繁殖・時期","breed","bred","breeds","in","during","where","when"),
    HVI("生活・時期","live","lived","lives","in","during","where","when"),
    HVI("移動・時期","migrate","migrated","migrates","in","during","where","when"),
    HVI("休眠・時期","hibernate","hibernated","hibernates","in","during","where","when"),
    HVI("営巣・時期","nest","nested","nests","in","during","where","when"),
    HVI("産卵・時期","spawn","spawned","spawns","in","during","where","when"),
};
HV_TABLE(nature)
