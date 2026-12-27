/* SPDX-License-Identifier: Apache-2.0 */
#include "chat_hds_valency_forms.h"
/* Independently declared participant/adjunct frames. */
static const HmValencyRule rules[]={
    HV3("製作・材料","make","made","makes","made","from","what","what"),
    HV3("建設・材料","build","built","builds","built","from","what","what"),
    HV3("製造・材料","manufacture","manufactured","manufactures","manufactured","from","what","what"),
    HV3("調整・材料","prepare","prepared","prepares","prepared","from","what","what"),
    HV3("作成・素材","create","created","creates","created","from","what","what"),
    HV3("鋳造・材料","cast","cast","casts","cast","from","what","what"),
    HV3("彫刻・材料","carve","carved","carves","carved","from","what","what"),
    HV3("編成・材料","weave","wove","weaves","woven","from","what","what"),
    HV3("調合・材料","mix","mixed","mixes","mixed","from","what","what"),
    HV3("生産・材料","produce","produced","produces","produced","from","what","what"),
    HV3("組立・材料","assemble","assembled","assembles","assembled","from","what","what"),
    HV3("抽出・材料","derive","derived","derives","derived","from","what","what"),
    HV3("加工・材料","fashion","fashioned","fashions","fashioned","from","what","what"),
    HV3("成形・材料","shape","shaped","shapes","shaped","from","what","what"),
    HV3("制作・材料","craft","crafted","crafts","crafted","from","what","what"),
    HV3("描画・使用物","draw","drew","draws","drawn","with","what","what"),
    HV3("塗装・使用物","paint","painted","paints","painted","with","what","what"),
    HV3("筆記・使用物","write","wrote","writes","written","with","what","what"),
    HV3("修理・使用物","repair","repaired","repairs","repaired","with","what","what"),
    HV3("縫製・使用物","sew","sewed","sews","sewn","with","what","what"),
    HV3("装飾・使用物","decorate","decorated","decorates","decorated","with","what","what"),
    HV3("建設・使用物","build","built","builds","built","with","what","what"),
    HV3("製作・使用物","make","made","makes","made","with","what","what"),
    HV3("接合・使用物","join","joined","joins","joined","with","what","what"),
    HV3("刻印・使用物","engrave","engraved","engraves","engraved","with","what","what"),
    HV3("包装・使用物","wrap","wrapped","wraps","wrapped","with","what","what"),
    HV3("結束・使用物","bind","bound","binds","bound","with","what","what"),
};
HV_TABLE(creation)
