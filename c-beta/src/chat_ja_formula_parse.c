/* SPDX-License-Identifier: Apache-2.0 */
#include "chat_ja_formula.h"
typedef struct {JfDim d;const char*name;long double factor,offset;} Unit;
#define U(d,n,f) {JF_##d,n,f,0}
static const Unit units[]={
 U(LENGTH,"m",1),U(LENGTH,"cm",.01L),U(LENGTH,"mm",.001L),U(LENGTH,"km",1000),U(LENGTH,"メートル",1),U(LENGTH,"センチメートル",.01L),U(LENGTH,"ミリメートル",.001L),
 U(AREA,"m²",1),U(AREA,"m2",1),U(AREA,"cm²",.0001L),U(AREA,"cm2",.0001L),U(AREA,"mm²",.000001L),U(AREA,"mm2",.000001L),U(AREA,"平方メートル",1),
 U(VOLUME,"m³",1),U(VOLUME,"m3",1),U(VOLUME,"L",.001L),U(VOLUME,"l",.001L),U(VOLUME,"mL",.000001L),U(VOLUME,"ml",.000001L),U(VOLUME,"リットル",.001L),
 U(MASS,"kg",1),U(MASS,"g",.001L),U(MASS,"mg",.000001L),U(MASS,"t",1000),U(MASS,"キログラム",1),U(MASS,"グラム",.001L),
 U(TIME,"s",1),U(TIME,"秒",1),U(TIME,"min",60),U(TIME,"分",60),U(TIME,"h",3600),U(TIME,"時間",3600),U(TIME,"ms",.001L),
 U(SPEED,"m/s",1),U(SPEED,"km/h",1/3.6L),U(SPEED,"cm/s",.01L),U(ACCEL,"m/s²",1),U(ACCEL,"m/s2",1),U(ACCEL,"cm/s²",.01L),
 U(FORCE,"N",1),U(FORCE,"kN",1000),U(FORCE,"ニュートン",1),U(PRESSURE,"Pa",1),U(PRESSURE,"kPa",1000),U(PRESSURE,"MPa",1000000),
 U(ENERGY,"J",1),U(ENERGY,"kJ",1000),U(ENERGY,"MJ",1000000),U(ENERGY,"Wh",3600),U(ENERGY,"kWh",3600000),U(POWER,"W",1),U(POWER,"kW",1000),U(POWER,"MW",1000000),
 U(DENSITY,"kg/m³",1),U(DENSITY,"kg/m3",1),U(DENSITY,"g/cm³",1000),U(DENSITY,"g/cm3",1000),U(DENSITY,"g/mL",1000),
 U(VOLTAGE,"V",1),U(VOLTAGE,"mV",.001L),U(VOLTAGE,"kV",1000),U(VOLTAGE,"ボルト",1),U(CURRENT,"A",1),U(CURRENT,"mA",.001L),U(CURRENT,"μA",.000001L),U(CURRENT,"アンペア",1),
 U(RESISTANCE,"Ω",1),U(RESISTANCE,"kΩ",1000),U(RESISTANCE,"MΩ",1000000),U(RESISTANCE,"オーム",1),U(RESISTIVITY,"Ω·m",1),U(RESISTIVITY,"Ωm",1),
 U(CHARGE,"C",1),U(CHARGE,"mC",.001L),U(CHARGE,"μC",.000001L),U(CAPACITANCE,"F",1),U(CAPACITANCE,"mF",.001L),U(CAPACITANCE,"μF",.000001L),U(CAPACITANCE,"nF",.000000001L),U(CAPACITANCE,"pF",.000000000001L),
 U(FREQ,"Hz",1),U(FREQ,"kHz",1000),U(FREQ,"MHz",1000000),U(TORQUE,"N·m",1),U(TORQUE,"Nm",1),U(IMPULSE,"N·s",1),U(IMPULSE,"Ns",1),
 U(HEATCAP,"J/(kg·K)",1),U(HEATCAP,"J/(kgK)",1),U(HEATCAP,"kJ/(kg·K)",1000),U(HEATCAP,"J/(g·K)",1000),
 U(TEMPDIFF,"K",1),U(TEMPDIFF,"℃",1),U(TEMPDIFF,"°C",1),U(TEMPERATURE,"K",1),{JF_TEMPERATURE,"℃",1,273.15L},{JF_TEMPERATURE,"°C",1,273.15L},
 U(MOLES,"mol",1),U(MOLES,"mmol",.001L),U(EXPANSION,"1/K",1),U(EXPANSION,"K⁻¹",1),U(FLOW,"m³/s",1),U(FLOW,"m3/s",1),U(FLOW,"L/s",.001L),U(FLOW,"L/min",.001L/60),U(FLOW,"m³/h",1.0L/3600),
 U(CONCENTRATION,"mol/m³",1),U(CONCENTRATION,"mol/m3",1),U(CONCENTRATION,"mol/L",1000),U(CONCENTRATION,"mmol/L",1)
};
static const char*const si[]={"m","m²","m³","kg","s","m/s","m/s²","N","Pa","J","W","kg/m³","V","A","Ω","Ω·m","C","F","Hz","N·m","N·s","J/(kg·K)","K","K","mol","1/K","m³/s","mol/m³"};
const char*jf_unit(JfDim d){return d<JF_COUNT?si[d]:NULL;}
bool jf_measure(JqSpan s,JfDim d,long double*out){
    long double n;JqSpan r;if(!jq_number(s,&n,&r))return false;
    r=jq_trim(r);
    for(size_t i=0;i<sizeof units/sizeof*units;i++)if(units[i].d==d&&jq_is(r,units[i].name)){
        *out=n*units[i].factor+units[i].offset;return isfinite(*out)&&fabsl(*out)<=1e15L;
    }
    return false;
}
size_t jf_catalog_count(void){return jf_physics_count()+jf_engineering_count();}
const JfFormula*jf_catalog(size_t i){return i<jf_physics_count()?jf_physics(i):jf_engineering(i-jf_physics_count());}
const JfFormula*jf_find(JqSpan name){for(size_t i=0;i<jf_catalog_count();i++){const JfFormula*f=jf_catalog(i);if(jq_is(name,f->name)||jq_is(name,f->alias))return f;}return NULL;}
static bool remove_request(JqSpan*s){
    static const char*const tails[]={"を求めてください","を計算してください","を求めて","を計算して","を求めよ","を算出して","を算出してください"};
    for(size_t i=0;i<sizeof tails/sizeof*tails;i++)if(jq_cut_suffix(s,tails[i]))return true;
    return false;
}
static size_t var(const JfFormula*f,JqSpan s){for(size_t i=0;i<f->n;i++)if(jq_is(s,f->v[i].label))return i;return JF_MAX_VAR;}
static const char*sep(JqSpan s,size_t*w,const char*const*a,size_t n){
    const char*p=NULL;*w=0;for(size_t i=0;i<n;i++){const char*q=jq_find(s,a[i]);if(q&&(!p||q<p||(q==p&&strlen(a[i])>*w))){p=q;*w=strlen(a[i]);}}return p;
}
bool jf_parse(const char*input,JfPlan*p){
    *p=(JfPlan){0};if(!input||strlen(input)>CHAT_QUERY_MAX||!chat_utf8(input))return true;
    JqSpan text=jq_trim(jq_span(input));(void)jq_cut_suffix(&text,"。");
    if(!remove_request(&text))return true;
    const char*names[]={"で、","により、","を使って、","で"};
    size_t w=0;const char*a=sep(text,&w,names,sizeof names/sizeof*names);if(!a)return true;
    JqSpan name=jq_trim((JqSpan){text.a,a});p->f=jf_find(name);if(!p->f)return true;
    p->recognized=true;JqSpan rest=jq_trim((JqSpan){a+w,text.z});
    /* Final target follows explicit causal delimiter; operands precede it. */
    const char*split[]={"から、","から","。","より、"};
    const char*b=sep(rest,&w,split,sizeof split/sizeof*split);if(!b)return true;
    JqSpan target=jq_trim((JqSpan){b+w,rest.z}),coordinates=jq_trim((JqSpan){rest.a,b});
    p->target=var(p->f,target);if(p->target>=p->f->n)return true;
    const char*const fields[]={"、","，",",","；",";"};const char*const bind[]={"＝","=","：",":","は","が"};
    while(jq_len(coordinates)){
        size_t fw=0;const char*q=sep(coordinates,&fw,fields,sizeof fields/sizeof*fields);
        if(!q)q=coordinates.z;
        JqSpan field=jq_trim((JqSpan){coordinates.a,q});
        size_t bw=0;const char*r=sep(field,&bw,bind,sizeof bind/sizeof*bind);if(!r)return true;
        JqSpan key=jq_trim((JqSpan){field.a,r}),value=jq_trim((JqSpan){r+bw,field.z});
        size_t i=var(p->f,key);if(i>=p->f->n||i==p->target||p->present[i]||!jf_measure(value,p->f->v[i].dim,&p->x[i])||
            p->x[i]<0||(p->f->v[i].positive&&p->x[i]<=0))return true;
        p->present[i]=true;p->input[i]=field;
        if(q==coordinates.z)break;
        coordinates=jq_trim((JqSpan){q+fw,coordinates.z});
    }
    for(size_t i=0;i<p->f->n;i++)if(i!=p->target&&!p->present[i])return true;
    p->valid=true;return true;
}
