/* SPDX-License-Identifier: Apache-2.0 */
#include "chat_ja_formula.h"
#define V(n,u,e,p) {n,JF_##u,e,p}
static const JfFormula catalog[]={
 {"オームの法則","オーム則","電圧＝電流×抵抗","線形抵抗素子の定常状態。非負の大きさ。",3,1,{V("電圧",VOLTAGE,0,false),V("電流",CURRENT,1,false),V("抵抗",RESISTANCE,1,true)}},
 {"直流電力の式","直流電力","電力＝電圧×電流","直流または瞬時値の非負の大きさ。交流の有効電力には無条件適用しない。",3,1,{V("電力",POWER,0,false),V("電圧",VOLTAGE,1,false),V("電流",CURRENT,1,false)}},
 {"電力量の式","電力量","電力量＝電力×時間","一定の電力。電力量はエネルギー。",3,1,{V("電力量",ENERGY,0,false),V("電力",POWER,1,false),V("時間",TIME,1,true)}},
 {"抵抗発熱の式","ジュール熱","電力量＝電流²×抵抗×時間","一定抵抗・一定電流、発生熱量。",4,1,{V("電力量",ENERGY,0,false),V("電流",CURRENT,2,false),V("抵抗",RESISTANCE,1,true),V("時間",TIME,1,true)}},
 {"比抵抗の式","導体抵抗の式","抵抗＝抵抗率×長さ÷断面積","一様断面・一定抵抗率。",4,1,{V("抵抗",RESISTANCE,0,true),V("抵抗率",RESISTIVITY,1,true),V("長さ",LENGTH,1,true),V("断面積",AREA,-1,true)}},
 {"電荷量の式","電流と電荷","電荷量＝電流×時間","一定電流の電荷の大きさ。",3,1,{V("電荷量",CHARGE,0,false),V("電流",CURRENT,1,false),V("時間",TIME,1,true)}},
 {"静電容量の式","コンデンサの電荷","電荷量＝静電容量×電圧","線形コンデンサ、静電容量正。",3,1,{V("電荷量",CHARGE,0,false),V("静電容量",CAPACITANCE,1,true),V("電圧",VOLTAGE,1,false)}},
 {"コンデンサのエネルギー","静電エネルギーの式","エネルギー＝静電容量×電圧²÷2","線形コンデンサの理想蓄積エネルギー。",3,0.5L,{V("エネルギー",ENERGY,0,false),V("静電容量",CAPACITANCE,1,true),V("電圧",VOLTAGE,2,false)}},
 {"トルクの式","回転モーメント","トルク＝力×腕の長さ","力と腕が直交する場合の大きさ。",3,1,{V("トルク",TORQUE,0,false),V("力",FORCE,1,false),V("腕の長さ",LENGTH,1,true)}},
 {"比熱の式","顕熱の式","熱量＝質量×比熱容量×温度差","一定比熱、相変化なし、温度変化量の大きさ。",4,1,{V("熱量",ENERGY,0,false),V("質量",MASS,1,true),V("比熱容量",HEATCAP,1,true),V("温度差",TEMPDIFF,1,false)}},
 {"理想気体の状態方程式","理想気体","圧力＝物質量×気体定数×絶対温度÷体積","理想気体近似。気体定数8.31446261815324 J/(mol·K)。絶対圧・絶対温度。",4,8.31446261815324L,{V("圧力",PRESSURE,0,true),V("物質量",MOLES,1,true),V("絶対温度",TEMPERATURE,1,true),V("体積",VOLUME,-1,true)}},
 {"線膨張の式","線熱膨張","伸び＝線膨張係数×長さ×温度差","小さな温度変化、一定の正の線膨張係数。",4,1,{V("伸び",LENGTH,0,false),V("線膨張係数",EXPANSION,1,true),V("長さ",LENGTH,1,true),V("温度差",TEMPDIFF,1,false)}},
 {"体積流量の式","流量の式","体積流量＝断面積×平均流速","断面に垂直な平均流速。",3,1,{V("体積流量",FLOW,0,false),V("断面積",AREA,1,true),V("平均流速",SPEED,1,false)}},
 {"流量と時間","移送量の式","体積＝体積流量×時間","一定流量、時間正。",3,1,{V("体積",VOLUME,0,false),V("体積流量",FLOW,1,false),V("時間",TIME,1,true)}},
 {"物質量濃度の式","モル濃度","物質量濃度＝物質量÷体積","溶液の体積を用いる。SI濃度 mol/m³。",3,1,{V("物質量濃度",CONCENTRATION,0,false),V("物質量",MOLES,1,false),V("体積",VOLUME,-1,true)}},
};
size_t jf_engineering_count(void){return sizeof catalog/sizeof*catalog;}
const JfFormula*jf_engineering(size_t i){return i<jf_engineering_count()?&catalog[i]:NULL;}
