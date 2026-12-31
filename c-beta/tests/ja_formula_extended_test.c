/* SPDX-License-Identifier: Apache-2.0 */
#include "../src/chat_ja_formula.h"
#include <assert.h>

typedef struct{const char*formula,*input,*target;long double expected;} Case;
/* 独立に求めた教育用の期待値。定数の値・単位変換をも検査する。 */
static const Case cases[]={
 {"運動量の式","質量=2kg、速さ=3m/s","運動量",6},
 {"静止からの等加速度変位","加速度=2m/s²、時間=3s","変位",9},
 {"静止出発の速度と変位","速さ=6m/s、加速度=3m/s²","変位",6},
 {"向心加速度の式","速さ=6m/s、半径=2m","加速度",18},
 {"向心力の式","質量=2kg、速さ=6m/s、半径=2m","向心力",36},
 {"角速度と周波数","周波数=2Hz","角速度",12.566370614359172954L},
 {"角速度と周期","角速度=60rpm","周期",1},
 {"円運動の接線速度","角速度=60rpm、半径=2m","接線速度",12.566370614359172954L},
 {"角変位の式","角速度=2rad/s、時間=3s","角変位",6},
 {"角速度変化の式","角加速度=3rad/s²、時間=2s","角速度変化",6},
 {"回転運動エネルギー","慣性モーメント=2kg·m²、角速度=3rad/s","エネルギー",9},
 {"角運動量の式","慣性モーメント=2kg·m²、角速度=3rad/s","角運動量",6},
 {"回転運動方程式","慣性モーメント=2kg·m²、角加速度=3rad/s²","トルク",6},
 {"質点の慣性モーメント","質量=2kg、軸距離=3m","慣性モーメント",18},
 {"円板の慣性モーメント","質量=2kg、半径=3m","慣性モーメント",9},
 {"球の慣性モーメント","質量=2kg、半径=3m","慣性モーメント",7.2L},
 {"フックの法則","ばね定数=2N/mm、変位=5cm","弾性力",100},
 {"ばねの弾性エネルギー","ばね定数=2kN/m、変位=10cm","エネルギー",10},
 {"ばね振子の周期関係","質量=2kg、周期=2s","ばね定数",19.739208802178717238L},
 {"単振子の周期関係","振子長=1m、周期=2s","重力加速度",9.869604401089358619L},
 {"標準重力の自由落下距離","時間=2s","落下距離",19.6133L},
 {"万有引力の法則","質量1=2e20kg、質量2=3e18kg、中心間距離=200km","引力",1.001145e18L},
 {"万有引力の重力加速度","中心質量=6e24kg、中心距離=6400km","重力加速度",9.776806640625L},
 {"円軌道速度の関係","中心質量=6e24kg、公転速度=8km/s","軌道半径",6257156.25L},
 {"脱出速度の関係","中心質量=6e24kg、脱出速度=11km/s","中心距離",6619140.495867768595L},
 {"ケプラー第三法則の質量関係","軌道長半径=1e8m、公転周期=2e4s","中心質量",1.4787474942824503e27L},
 {"重力ポテンシャルエネルギーの大きさ","質量1=2e20kg、質量2=3e18kg、中心間距離=200km","エネルギーの大きさ",2.00229e23L},
 {"引張応力の式","軸力=100N、断面積=2cm²","引張応力",500000},
 {"ひずみの式","伸び=2mm、基準長=2m","ひずみ",.001L},
 {"ヤング率の式","引張応力=200MPa、ひずみ=0.1%","ヤング率",2e11L},
 {"軸力による弾性伸び","軸力=100N、長さ=2m、ヤング率=200GPa、断面積=1cm²","伸び",1e-5L},
 {"長方形断面の断面二次モーメント","幅=20cm、高さ=30cm","断面二次モーメント",.00045L},
 {"円形断面の断面二次モーメント","半径=2cm","断面二次モーメント",1.2566370614359172954e-7L},
 {"円形断面の極二次モーメント","半径=2cm","極二次モーメント",2.5132741228718345908e-7L},
 {"線形弾性のせん断応力","せん断弾性率=80GPa、せん断ひずみ=0.1%","せん断応力",8e7L},
 {"弦の線密度","質量=2g、長さ=2m","線密度",.001L},
 {"張力と弦の波速","線密度=10g/m、波速=20m/s","張力",4},
 {"電場の力の式","電荷量=2μC、電場強度=3kV/m","電気力",.006L},
 {"一様電場と電位差","電位差=12V、距離=2cm","電場強度",600},
 {"クーロンの法則","電荷量1=2μC、電荷量2=3μC、距離=50cm","電気力",.2157012430152L},
 {"点電荷の電場","電荷量=2μC、距離=50cm","電場強度",71900.4143384L},
 {"点電荷の電位","電荷量=2μC、距離=50cm","電位の大きさ",35950.2071692L},
 {"表面電荷密度の式","電荷量=2μC、面積=20cm²","表面電荷密度",.001L},
 {"体積電荷密度の式","電荷量=3μC、体積=2L","体積電荷密度",.0015L},
 {"磁場のローレンツ力","電荷量=2μC、速さ=3km/s、磁束密度=50mT","磁気力",.0003L},
 {"電流と磁場の力","磁束密度=50mT、電流=2A、導体長=50cm","磁気力",.05L},
 {"磁束の式","磁束密度=20mT、面積=0.5m²","磁束",.01L},
 {"ファラデーの電磁誘導","巻数=100回、磁束変化=2mWb、時間=20ms","誘導起電力",10},
 {"直線電流の磁束密度","透磁率=2μH/m、電流=5A、距離=50cm","磁束密度",3.1830988618379067154e-6L},
 {"ソレノイド内部の磁束密度","透磁率=2μH/m、巻数=100巻、電流=2A、長さ=50cm","磁束密度",.0008L},
 {"インダクタのエネルギー","インダクタンス=10mH、電流=2A","エネルギー",.02L},
 {"平行板コンデンサの容量","誘電率=20pF/m、面積=0.2m²、板間距離=1mm","静電容量",4e-9L},
 {"電場エネルギー密度","誘電率=20pF/m、電場強度=10kV/m","エネルギー密度",.001L},
 {"磁場エネルギー密度","磁束密度=20mT、透磁率=2μH/m","エネルギー密度",100},
 {"導電率と抵抗率","抵抗率=2μΩ·m","導電率",500000},
 {"コンダクタンスの式","抵抗=2kΩ","コンダクタンス",.0005L},
 {"電流密度の式","電流=2A、断面積=2mm²","電流密度",1e6L},
 {"局所オーム則","導電率=2S/m、電場強度=3V/m","電流密度",6},
 {"RC時定数","抵抗=2kΩ、静電容量=3μF","時定数",.006L},
 {"RL時定数","インダクタンス=4mH、抵抗=2Ω","時定数",.002L},
 {"真空中の波長","周波数=5e14Hz","波長",5.99584916e-7L},
 {"屈折率の定義","位相速度=149896229m/s","屈折率",2},
 {"凸レンズの屈折力","焦点距離=50cm","屈折力",2},
 {"薄いレンズの倍率","像距離=20cm、物体距離=10cm","倍率",2},
 {"点光源の照度","光度=4cd、距離=2m","照度",1},
 {"光子のエネルギーと周波数","周波数=5e14Hz","光子エネルギー",3.313035075e-19L},
 {"光子のエネルギーと波長","波長=500nm","光子エネルギー",3.972891714297857e-19L},
 {"ドブロイ波長","運動量=2e-24kg·m/s","波長",3.313035075e-10L},
 {"光子の運動量","波長=500nm","運動量",1.32521403e-27L},
 {"角波数の式","波長=2m","角波数",3.1415926535897932385L},
 {"分光波数の式","波長=500nm","波数",2e6L},
 {"質量流量の式","密度=1000kg/m³、体積流量=3L/s","質量流量",3},
 {"動粘度の式","粘度=2mPa·s、密度=1000kg/m³","動粘度",2e-6L},
 {"レイノルズ数の式","密度=1000kg/m³、代表速度=0.2m/s、代表長=5cm、粘度=1mPa·s","レイノルズ数",10000},
 {"動圧の式","密度=1000kg/m³、流速=2m/s","動圧",2000},
 {"アルキメデスの原理","流体密度=1000kg/m³、重力加速度=10m/s²、排除体積=2L","浮力",20},
 {"ストークス抵抗の式","粘度=10mPa·s、半径=5mm、相対速度=2cm/s","抵抗力",1.884955592153875943e-5L},
 {"ハーゲンポアズイユの法則","圧力差=1kPa、半径=1cm、粘度=10mPa·s、長さ=2m","体積流量",.000196349540849362077L},
 {"毛細管上昇の理想式","表面張力=70mN/m、流体密度=1000kg/m³、重力加速度=10m/s²、半径=1mm","上昇高さ",.014L},
 {"表面エネルギーの式","表面張力=70mN/m、面積増分=0.2m²","エネルギー",.014L},
 {"熱伝導の式","熱伝導率=2W/(m·K)、面積=3m²、温度差=10K、厚さ=50cm","熱流率",120},
 {"伝導熱流束の式","熱伝導率=2W/(m·K)、温度差=10℃、厚さ=50cm","熱流束",40},
 {"熱拡散率の式","熱伝導率=2W/(m·K)、密度=1000kg/m³、比熱容量=4kJ/(kg·K)","熱拡散率",5e-7L},
 {"等温可逆過程のエントロピー","可逆熱量=600J、絶対温度=300K","エントロピー変化",2},
 {"潜熱の式","質量=2kg、比潜熱=300kJ/kg","熱量",600000},
 {"熱容量と比熱","質量=2kg、比熱容量=4kJ/(kg·K)","熱容量",8000},
 {"モル熱容量の熱量","物質量=2mol、モル熱容量=20J/(mol·K)、温度差=10K","熱量",400},
 {"単原子理想気体の内部エネルギー","物質量=2mol、絶対温度=300K","内部エネルギー",7483.016356337916L},
 {"分子の平均並進運動エネルギー","絶対温度=300K","平均運動エネルギー",6.2129205e-21L},
 {"黒体放射の表面放射束","絶対温度=300K","放射束密度",459.300327939L},
 {"黒体放射の全放射電力","面積=2m²、絶対温度=300K","放射電力",918.600655878L},
 {"ウィーンの変位則","絶対温度=300K","ピーク波長",9.65923985e-6L},
 {"モル質量の式","物質量=2mol、モル質量=18g/mol","質量",.036L},
 {"アボガドロ定数の式","物質量=2mol","粒子数",1.204428152e24L},
 {"粒子数密度の式","粒子数=6e20個、体積=2L","粒子数密度",3e23L},
 {"質量モル濃度の式","物質量=2mol、溶媒質量=4kg","質量モル濃度",.5L},
 {"質量濃度の式","溶質質量=2g、溶液体積=4L","質量濃度",.5L},
 {"溶質保存の濃度関係","初濃度=2mol/L、初体積=2L、終体積=4L","終濃度",1000},
 {"希薄溶液の浸透圧","物質量濃度=2mol/m³、絶対温度=300K","浸透圧",4988.677570891944L},
 {"ボイルの法則","初圧力=100kPa、初体積=2L、終体積=4L","終圧力",50000},
 {"シャルルの法則","初体積=2L、終絶対温度=600K、初絶対温度=300K","終体積",.004L},
 {"定容気体の圧力温度関係","初圧力=100kPa、終絶対温度=600K、初絶対温度=300K","終圧力",200000}
};
static size_t total,passed;
static void check(bool ok,const char*s){total++;if(ok)passed++;else fprintf(stderr,"FAIL %s\n",s);}
static bool near(long double a,long double b){return fabsl(a-b)<=1e-10L*fmaxl(fabsl(b),1e-100L);}
static bool display_ok(const JfAnswer*a,const JfFormula*f,long double expected){
    if(!a->complete||!a->value||!a->text||!a->proof)return false;
    char*end=NULL;long double x=strtold(a->value,&end);const char*u=jf_unit(f->v[0].dim);
    if(!end||end==a->value||!u||!near(x,expected))return false;
    if(*u>='0'&&*u<='9'){if(*end!=' ')return false;end++;}
    return !strcmp(end,u)&&strstr(a->text,a->value)&&strstr(a->proof,f->condition);
}
static void reverse(const JfPlan*p,const Case*c,size_t target){
    const JfFormula*f=p->f;char q[2048];size_t n=0;
    int z=snprintf(q,sizeof q,"%sで、%s=%.18Le %s",f->name,f->v[0].label,c->expected,jf_unit(f->v[0].dim));
    if(z<=0||(size_t)z>=sizeof q){check(false,f->name);return;}n=(size_t)z;
    for(size_t j=1;j<f->n;j++)if(j!=target){
        z=snprintf(q+n,sizeof q-n,"、%.*s",(int)jq_len(p->input[j]),p->input[j].a);
        if(z<0||(size_t)z>=sizeof q-n){check(false,f->name);return;}n+=(size_t)z;
    }
    z=snprintf(q+n,sizeof q-n,"から%sを求めて",f->v[target].label);
    if(z<0||(size_t)z>=sizeof q-n){check(false,f->name);return;}
    JfPlan r;long double x=0;bool ok=jf_parse(q,&r)&&r.recognized&&r.valid&&jf_solve(&r,&x)&&near(x,p->x[target]);
    if(!ok)fprintf(stderr,"逆解 got %.18Lg expected %.18Lg valid=%d\n",x,p->x[target],r.valid);
    check(ok,q);
}
static const char*const bad[]={
 "向心加速度の式で、速さ=3m/s、半径=0mから加速度を求めて",
 "向心加速度の式で、速さ=3m、半径=2mから加速度を求めて",
 "万有引力の法則で、質量1=2e20kg、質量2=3e18kg、中心間距離=0mから引力を求めて",
 "万有引力の法則で、質量1=1e101kg、質量2=1kg、中心間距離=1mから引力を求めて",
 "万有引力の法則で、質量1=1e-999kg、質量2=2kg、中心間距離=1mから引力を求めて",
 "運動量の式で、質量=2kg、質量=3kg、速さ=3m/sから運動量を求めて",
 "フックの法則で、ばね定数=-2N/m、変位=2mから弾性力を求めて",
 "ファラデーの電磁誘導で、巻数=1.5回、磁束変化=2mWb、時間=20msから誘導起電力を求めて",
 "ファラデーの電磁誘導で、巻数=100%、磁束変化=2mWb、時間=20msから誘導起電力を求めて",
 "ファラデーの電磁誘導で、誘導起電力=1.5V、磁束変化=1Wb、時間=1sから巻数を求めて",
 "薄いレンズの倍率で、像距離=2m、物体距離=0mから倍率を求めて",
 "光子のエネルギーと周波数で、周波数=5e+Hzから光子エネルギーを求めて",
 "黒体放射の表面放射束で、絶対温度=-300℃から放射束密度を求めて",
 "黒体放射の表面放射束で、絶対温度=0Kから放射束密度を求めて",
 "黒体放射の全放射電力で、面積=1m²、絶対温度=1e100Kから放射電力を求めて",
 "質量モル濃度の式で、物質量=2mol、溶媒質量=0kgから質量モル濃度を求めて",
 "粒子数密度の式で、粒子数=3mol、体積=2Lから粒子数密度を求めて",
 "熱拡散率の式で、熱伝導率=2W/(m·K)、密度=1000kg/m³、比熱容量=4Wから熱拡散率を求めて",
 "伝導熱流束の式で、熱流束=0W/m²、温度差=0K、厚さ=50cmから熱伝導率を求めて",
 "シャルルの法則で、初体積=2L、終絶対温度=600K、初絶対温度=0Kから終体積を求めて"
};
int main(int argc,char**argv){
    const size_t n=sizeof cases/sizeof*cases;
    check(n==102&&jf_extended_mechanics_count()==37&&jf_extended_field_count()==34&&jf_extended_thermal_count()==31&&jf_catalog_count()==139,"新規102/全139式の登録");
    for(size_t i=0;i<jf_catalog_count();i++){
        const JfFormula*f=jf_catalog(i);bool unique=f&&f->n>=2&&f->n<=JF_MAX_VAR&&f->factor>0&&isfinite(f->factor)&&f->condition&&*f->condition;
        if(!unique){check(false,"式の型");continue;}
        for(size_t j=0;j<i;j++){
            const JfFormula*g=jf_catalog(j);
            if(!strcmp(f->name,g->name)||!strcmp(f->name,g->alias)||!strcmp(f->alias,g->name)||!strcmp(f->alias,g->alias))unique=false;
        }
        for(size_t j=0;j<f->n;j++)if(!jf_unit(f->v[j].dim)||(j&&f->v[j].exp==0)||(!j&&f->v[j].exp!=0))unique=false;
        check(unique&&jf_find(jq_span(f->name))==f&&jf_find(jq_span(f->alias))==f,f->name);
    }
    for(size_t i=0;i<n;i++){
        const Case*c=cases+i;char q[2048];snprintf(q,sizeof q,"%sで、%sから%sを求めて",c->formula,c->input,c->target);
        JfPlan p;long double x=0;bool ok=jf_parse(q,&p)&&p.recognized&&p.valid&&p.target==0&&p.f==jf_catalog(37+i)&&jf_solve(&p,&x)&&near(x,c->expected);
        if(!ok)fprintf(stderr,"直接 got %.18Lg expected %.18Lg valid=%d\n",x,c->expected,p.valid);
        check(ok,q);
        JfAnswer a={0};check(ja_formula_construct(q,&a)&&p.f&&display_ok(&a,p.f,c->expected),q);ja_formula_free(&a);
        if(ok)for(size_t j=1;j<p.f->n;j++)reverse(&p,c,j);
    }
    for(size_t i=0;i<sizeof bad/sizeof*bad;i++){
        JfAnswer a={0};check(ja_formula_construct(bad[i],&a)&&a.recognized&&!a.complete,bad[i]);ja_formula_free(&a);
    }
    {JfAnswer a={0};check(ja_formula_construct("光子のエネルギーと周波数で、光子エネルギー=1eVから周波数を求めて",&a)&&a.complete&&a.value&&strstr(a.value,"Hz"),"eVは指数記号でない");ja_formula_free(&a);}
    {JfAnswer a={0};check(ja_formula_construct("分光波数の式で、波長=25cmから波数を求めて",&a)&&a.complete&&!strcmp(a.value,"4 1/m"),"数値開始単位は区切る");ja_formula_free(&a);}
    {JfAnswer a={0};check(ja_formula_construct("薄いレンズの倍率で、像距離=20cm、物体距離=10cmから倍率を求めて",&a)&&a.complete&&!strcmp(a.value,"2"),"無次元値は2であり21ではない");ja_formula_free(&a);}
    {long double x=0;check(jf_measure(jq_span("1AU"),JF_LENGTH,&x)&&near(x,149597870700.L),"天文単位");check(jf_measure(jq_span("1光年"),JF_LENGTH,&x)&&near(x,9460730472580800.L),"光年");check(jf_measure(jq_span("180度"),JF_ANGLE,&x)&&near(x,3.1415926535897932385L),"角度からラジアン");}
    printf("Japanese extended formula independent cases %zu/%zu (new %zu, total %zu formulas)\n",passed,total,n,jf_catalog_count());
    if(argc>1&&!strcmp(argv[1],"independent"))return passed==total?0:1;
    MdChatConfig cfg={"data/knowledge.tsv","data/vocabulary.tsv",NULL,false,NULL,MD_WEB_AUTO};
    MdChat*c=md_chat_open(&cfg);assert(c);size_t op=0,on=0;
    for(size_t i=0;i<n;i++){
        const Case*v=cases+i;char q[2048];snprintf(q,sizeof q,"%sで、%sから%sを求めて",v->formula,v->input,v->target);
        JfAnswer a={0};MdChatReply r={0};
        bool good=ja_formula_construct(q,&a)&&a.complete&&md_chat_turn(c,q,&r)&&r.resolved&&r.decision_actions&&!r.web_searches&&strstr(r.text,a.value);
        if(!good)fprintf(stderr,"ordinary FAIL %s [%s]\n",q,r.text?r.text:"");
        on++;op+=good;md_chat_reply_free(&r);ja_formula_free(&a);
    }
    for(size_t i=0;i<sizeof bad/sizeof*bad;i++){
        MdChatReply r={0};bool good=md_chat_turn(c,bad[i],&r)&&!r.resolved&&r.decision_actions&&!r.web_searches;
        if(!good)fprintf(stderr,"ordinary invalid FAIL %s [%s]\n",bad[i],r.text?r.text:"");
        on++;op+=good;md_chat_reply_free(&r);
    }
    md_chat_close(c);printf("Japanese extended formula ordinary entry %zu/%zu\n",op,on);return passed==total&&op==on?0:1;
}
