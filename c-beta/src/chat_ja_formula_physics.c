/* SPDX-License-Identifier: Apache-2.0 */
#include "chat_ja_formula.h"
/* Exponents encode a dimension-checked homogeneous equation:
 * v[0] = factor * product(v[i]^exp[i]), i >= 1. */
#define V(n,u,e,p) {n,JF_##u,e,p}
#define PI 3.141592653589793238462643383279502884L
static const JfFormula catalog[]={
 {"平均速度","速さの式","速さ＝距離÷時間","距離は移動距離。時間は正。",3,1,{V("速さ",SPEED,0,false),V("距離",LENGTH,1,false),V("時間",TIME,-1,true)}},
 {"等加速度運動","速度変化の式","速度変化＝加速度×時間","加速度一定、非負の大きさ。",3,1,{V("速度変化",SPEED,0,false),V("加速度",ACCEL,1,false),V("時間",TIME,1,true)}},
 {"運動方程式","ニュートンの第二法則","力＝質量×加速度","慣性系、合力の大きさ。",3,1,{V("力",FORCE,0,false),V("質量",MASS,1,true),V("加速度",ACCEL,1,false)}},
 {"密度の式","密度","密度＝質量÷体積","一様な平均密度、体積正。",3,1,{V("密度",DENSITY,0,false),V("質量",MASS,1,false),V("体積",VOLUME,-1,true)}},
 {"仕事の式","力学的仕事","仕事＝力×距離","力と変位が同方向、一定の力。",3,1,{V("仕事",ENERGY,0,false),V("力",FORCE,1,false),V("距離",LENGTH,1,false)}},
 {"仕事率の式","仕事率","仕事率＝仕事÷時間","区間平均、時間正。",3,1,{V("仕事率",POWER,0,false),V("仕事",ENERGY,1,false),V("時間",TIME,-1,true)}},
 {"運動エネルギー","運動エネルギーの式","運動エネルギー＝質量×速さ²÷2","非相対論的な並進運動。",3,0.5L,{V("運動エネルギー",ENERGY,0,false),V("質量",MASS,1,true),V("速さ",SPEED,2,false)}},
 {"位置エネルギー","重力位置エネルギー","位置エネルギー＝質量×重力加速度×高さ","基準面からの非負の高さ、一定重力。",4,1,{V("位置エネルギー",ENERGY,0,false),V("質量",MASS,1,true),V("重力加速度",ACCEL,1,true),V("高さ",LENGTH,1,false)}},
 {"力積の式","力積","力積＝力×時間","一定方向・一定の力。",3,1,{V("力積",IMPULSE,0,false),V("力",FORCE,1,false),V("時間",TIME,1,true)}},
 {"圧力の式","圧力","圧力＝力÷面積","面に垂直な力、面積正。",3,1,{V("圧力",PRESSURE,0,false),V("力",FORCE,1,false),V("面積",AREA,-1,true)}},
 {"静水圧の式","静水圧差","圧力差＝密度×重力加速度×深さ","静止流体、一定密度・一定重力。絶対圧ではない。",4,1,{V("圧力差",PRESSURE,0,false),V("密度",DENSITY,1,true),V("重力加速度",ACCEL,1,true),V("深さ",LENGTH,1,false)}},
 {"長方形の面積","長方形","面積＝縦×横","辺長は正。",3,1,{V("面積",AREA,0,true),V("縦",LENGTH,1,true),V("横",LENGTH,1,true)}},
 {"三角形の面積","三角形","面積＝底辺×高さ÷2","高さは底辺への垂直距離。",3,0.5L,{V("面積",AREA,0,true),V("底辺",LENGTH,1,true),V("高さ",LENGTH,1,true)}},
 {"円の面積","円面積","面積＝π×半径²","半径正。円周率は数値近似。",2,PI,{V("面積",AREA,0,true),V("半径",LENGTH,2,true)}},
 {"円周の長さ","円周","円周＝2×π×半径","半径正。円周率は数値近似。",2,2*PI,{V("円周",LENGTH,0,true),V("半径",LENGTH,1,true)}},
 {"直方体の体積","直方体","体積＝縦×横×高さ","辺長は正。",4,1,{V("体積",VOLUME,0,true),V("縦",LENGTH,1,true),V("横",LENGTH,1,true),V("高さ",LENGTH,1,true)}},
 {"円柱の体積","円柱","体積＝π×半径²×高さ","円柱、円周率は数値近似。",3,PI,{V("体積",VOLUME,0,true),V("半径",LENGTH,2,true),V("高さ",LENGTH,1,true)}},
 {"円錐の体積","円錐","体積＝π×半径²×高さ÷3","円錐、円周率は数値近似。",3,PI/3,{V("体積",VOLUME,0,true),V("半径",LENGTH,2,true),V("高さ",LENGTH,1,true)}},
 {"球の体積","球体積","体積＝4×π×半径³÷3","球、円周率は数値近似。",2,4*PI/3,{V("体積",VOLUME,0,true),V("半径",LENGTH,3,true)}},
 {"球の表面積","球表面積","面積＝4×π×半径²","球、円周率は数値近似。",2,4*PI,{V("面積",AREA,0,true),V("半径",LENGTH,2,true)}},
 {"周波数と周期","周期の式","周波数＝1÷周期","周期的な現象、周期正。",2,1,{V("周波数",FREQ,0,true),V("周期",TIME,-1,true)}},
 {"波の速さ","波動の式","速さ＝周波数×波長","同じ波・媒質での位相速度。",3,1,{V("速さ",SPEED,0,true),V("周波数",FREQ,1,true),V("波長",LENGTH,1,true)}},
};
size_t jf_physics_count(void){return sizeof catalog/sizeof*catalog;}
const JfFormula*jf_physics(size_t i){return i<jf_physics_count()?&catalog[i]:NULL;}
