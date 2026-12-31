/* SPDX-License-Identifier: Apache-2.0 */
#include "../src/chat_ja_formula.h"
#include <assert.h>
static size_t total,passed;
static void check(bool ok,const char*s){total++;if(ok)passed++;else fprintf(stderr,"FAIL %s\n",s);}
typedef struct{const char*formula,*input,*target;long double expect;} Case;
static const Case cases[]={
 {"平均速度","距離=3km、時間=10分","速さ",5},
 {"等加速度運動","加速度=3m/s²、時間=4s","速度変化",12},
 {"運動方程式","質量=2kg、加速度=3m/s²","力",6},
 {"密度の式","質量=2kg、体積=1L","密度",2000},
 {"仕事の式","力=12N、距離=50cm","仕事",6},
 {"仕事率の式","仕事=900J、時間=3s","仕事率",300},
 {"運動エネルギー","質量=2kg、速さ=3m/s","運動エネルギー",9},
 {"位置エネルギー","質量=2kg、重力加速度=10m/s²、高さ=3m","位置エネルギー",60},
 {"力積の式","力=5N、時間=4s","力積",20},
 {"圧力の式","力=100N、面積=20cm²","圧力",50000},
 {"静水圧の式","密度=1000kg/m³、重力加速度=10m/s²、深さ=2m","圧力差",20000},
 {"長方形の面積","縦=2m、横=30cm","面積",.6L},
 {"三角形の面積","底辺=8m、高さ=5m","面積",20},
 {"円の面積","半径=2m","面積",12.56637061435917295385L},
 {"円周の長さ","半径=3m","円周",18.84955592153875943077L},
 {"直方体の体積","縦=2m、横=3m、高さ=4m","体積",24},
 {"円柱の体積","半径=2m、高さ=3m","体積",37.69911184307751886155L},
 {"円錐の体積","半径=2m、高さ=3m","体積",12.56637061435917295385L},
 {"球の体積","半径=3m","体積",113.09733552923255658466L},
 {"球の表面積","半径=3m","面積",113.09733552923255658466L},
 {"周波数と周期","周期=20ms","周波数",50},
 {"波の速さ","周波数=2kHz、波長=50cm","速さ",1000},
 {"オームの法則","電流=3A、抵抗=4Ω","電圧",12},
 {"直流電力の式","電圧=24V、電流=500mA","電力",12},
 {"電力量の式","電力=2kW、時間=1h","電力量",7200000},
 {"抵抗発熱の式","電流=2A、抵抗=5Ω、時間=10s","電力量",200},
 {"比抵抗の式","抵抗率=2Ω·m、長さ=3m、断面積=2m²","抵抗",3},
 {"電荷量の式","電流=2A、時間=5s","電荷量",10},
 {"静電容量の式","静電容量=2μF、電圧=12V","電荷量",.000024L},
 {"コンデンサのエネルギー","静電容量=4μF、電圧=10V","エネルギー",.0002L},
 {"トルクの式","力=20N、腕の長さ=25cm","トルク",5},
 {"比熱の式","質量=2kg、比熱容量=4kJ/(kg·K)、温度差=5K","熱量",40000},
 {"理想気体の状態方程式","物質量=1mol、絶対温度=300K、体積=24L","圧力",103930.7827269155L},
 {"線膨張の式","線膨張係数=0.001 1/K、長さ=2m、温度差=10K","伸び",.02L},
 {"体積流量の式","断面積=2m²、平均流速=3m/s","体積流量",6},
 {"流量と時間","体積流量=8L/min、時間=3分","体積",.024L},
 {"物質量濃度の式","物質量=2mol、体積=4L","物質量濃度",500},
 {"オームの法則","電圧=12V、抵抗=4Ω","電流",3},
 {"オームの法則","電圧=12V、電流=3A","抵抗",4},
 {"運動エネルギー","運動エネルギー=9J、質量=2kg","速さ",3},
 {"球の体積","体積=113.097335529233m³","半径",3},
 {"静水圧の式","圧力差=20000Pa、密度=1000kg/m³、重力加速度=10m/s²","深さ",2},
 {"物質量濃度の式","物質量濃度=2mol/L、体積=4L","物質量",8},
 {"理想気体の状態方程式","物質量=1mol、絶対温度=26.85℃、体積=24L","圧力",103930.7827269155L}
};
static bool nearly(long double a,long double b){return fabsl(a-b)<=1e-11L*fmaxl(fabsl(b),1e-12L);}
static void ordinary(const char*q,bool resolved,const char*s){
    const MdChatConfig cfg={"data/knowledge.tsv","data/vocabulary.tsv",NULL,false,NULL,MD_WEB_AUTO};
    MdChat*c=md_chat_open(&cfg);assert(c);MdChatReply r={0};
    bool ok=md_chat_turn(c,q,&r)&&r.resolved==resolved&&r.decision_actions&&r.web_searches==0&&(!s||strstr(r.text,s));
    if(!ok)fprintf(stderr," ordinary %s => [%d] %s\n",q,r.resolved,r.text?r.text:"none");
    check(ok,q);md_chat_reply_free(&r);md_chat_close(c);
}
int main(void){
    check(jf_physics_count()+jf_engineering_count()==37,"37 original independently declared formulas retained");
    for(size_t i=0;i<sizeof cases/sizeof*cases;i++){
        const Case*c=&cases[i];char q[1024];snprintf(q,sizeof q,"%sで、%sから%sを求めて",c->formula,c->input,c->target);
        JfPlan p;long double x=0;bool ok=jf_parse(q,&p)&&p.recognized&&p.valid&&jf_solve(&p,&x)&&nearly(x,c->expect);
        if(!ok)fprintf(stderr,"  got %.15Lg expected %.15Lg valid=%d\n",x,c->expect,p.valid);
        check(ok,q);
        JfAnswer a={0};check(ja_formula_construct(q,&a)&&a.complete&&a.proof&&a.value&&a.text&&strstr(a.text,c->target),q);ja_formula_free(&a);
    }
    const char*const bad[]={
        "オームの法則で、電圧=12V、抵抗=0Ωから電流を求めて",
        "オームの法則で、電圧=12A、抵抗=4Ωから電流を求めて",
        "オームの法則で、電圧=12Vから電流を求めて",
        "オームの法則で、電圧=12V、電圧=13V、抵抗=4Ωから電流を求めて",
        "オームの法則で、電圧=12V、抵抗=-4Ωから電流を求めて",
        "オームの法則で、電圧=0V、電流=0Aから抵抗を求めて",
        "理想気体の状態方程式で、絶対温度=-300℃、物質量=1mol、体積=24Lから圧力を求めて",
        "圧力の式で、力=3N、面積=0m²から圧力を求めて",
        "オームの法則で、電圧は約12V、抵抗は4Ωから電流を求めて",
        "オームの法則で、電圧=12V、抵抗=4Ω、電流=3Aから電流を求めて",
    };
    for(size_t i=0;i<sizeof bad/sizeof*bad;i++){JfAnswer a={0};check(ja_formula_construct(bad[i],&a)&&a.recognized&&!a.complete,bad[i]);ja_formula_free(&a);}
    ordinary("オームの法則で、電圧=12V、抵抗=4Ωから電流を求めて",true,"3A");
    ordinary("長方形の面積で、縦=2m、横=30cmから面積を求めて",true,"0.6m²");
    ordinary("電力量の式で、電力=2kW、時間=1hから電力量を求めて",true,"7200000J");
    ordinary("静電容量の式で、静電容量=2μF、電圧=12Vから電荷量を求めて",true,"電荷量");
    ordinary("オームの法則で、電圧=12A、抵抗=4Ωから電流を求めて",false,"確定");
    printf("Japanese typed formula evaluation %zu/%zu (%zu formulas)\n",passed,total,jf_catalog_count());return passed==total?0:1;
}
