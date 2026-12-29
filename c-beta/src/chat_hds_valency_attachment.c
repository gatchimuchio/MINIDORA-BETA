/* SPDX-License-Identifier: Apache-2.0 */
#include "chat_hds_valency_forms.h"

/* Physical or functional attachment. B is the entity joined, suspended,
 * inserted, or routed; C is the explicit attachment point or passage.
 * Joining one entity does not itself imply its reciprocal attachment,
 * successful operation, or a particular instrument. */
static const HmValencyRule rules[] = {
    HV3("取付・接続先","attach","attached","attaches","attached","to","what","what"),
    HV3("締結・接続先","fasten","fastened","fastens","fastened","to","what","what"),
    HV3("固定・接続先","fix","fixed","fixes","fixed","to","what","what"),
    HV3("結合・接続先","join","joined","joins","joined","to","what","what"),
    HV3("連結・接続先","link","linked","links","linked","to","what","what"),
    HV3("接合・接続先","couple","coupled","couples","coupled","to","what","what"),
    HV3("接続・接続先","connect","connected","connects","connected","to","what","what"),
    HV3("ねじ締結・接続先","screw","screwed","screws","screwed","to","what","what"),
    HV3("ボルト締結・接続先","bolt","bolted","bolts","bolted","to","what","what"),
    HV3("溶接・接続先","weld","welded","welds","welded","to","what","what"),
    HV3("ろう付け・接続先","braze","brazed","brazes","brazed","to","what","what"),
    HV3("はんだ付け・接続先","solder","soldered","solders","soldered","to","what","what"),
    HV3("クランプ・接続先","clamp","clamped","clamps","clamped","to","what","what"),
    HV3("貼付・接続先","tape","taped","tapes","taped","to","what","what"),
    HV3("接着・接続先","adhere","adhered","adheres","adhered","to","what","what"),
    HV3("接着・接続先","glue","glued","glues","glued","to","what","what"),
    HV3("ピン固定・接続先","pin","pinned","pins","pinned","to","what","what"),
    HV3("釘固定・接続先","nail","nailed","nails","nailed","to","what","what"),
    HV3("縫付・接続先","stitch","stitched","stitches","stitched","to","what","what"),
    HV3("結束・接続先","tie","tied","ties","tied","to","what","what"),
    HV3("係留・接続先","moor","moored","moors","moored","to","what","what"),
    HV3("係留・接続先","anchor","anchored","anchors","anchored","to","what","what"),
    HV3("固定・接続先","secure","secured","secures","secured","to","what","what"),
    HV3("吊下・支持体","suspend","suspended","suspends","suspended","from","what","what"),
    HV3("吊下・支持体","hang","hung","hangs","hung","from","what","what"),
    HV3("抜去・支持体","unplug","unplugged","unplugs","unplugged","from","what","what"),
    HV3("切離・支持体","disconnect","disconnected","disconnects","disconnected","from","what","what"),
    HV3("取外・支持体","unfasten","unfastened","unfastens","unfastened","from","what","what"),
    HV3("結束解除・支持体","untie","untied","unties","untied","from","what","what"),
    HV3("配索・通過先","route","routed","routes","routed","through","what","what"),
    HV3("通線・通過先","thread","threaded","threads","threaded","through","what","what"),
    HV3("通送・通過先","channel","channeled","channels","channeled","through","where","what"),
    HV3("通送英・通過先","channel","channelled","channels","channelled","through","where","what"),
};
HV_TABLE(attachment)
