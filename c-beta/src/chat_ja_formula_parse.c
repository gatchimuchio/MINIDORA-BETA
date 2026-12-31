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
 U(CONCENTRATION,"mol/m³",1),U(CONCENTRATION,"mol/m3",1),U(CONCENTRATION,"mol/L",1000),U(CONCENTRATION,"mmol/L",1),
 U(LENGTH,"μm",1e-6L),U(LENGTH,"um",1e-6L),U(LENGTH,"nm",1e-9L),U(LENGTH,"pm",1e-12L),U(LENGTH,"AU",149597870700.L),U(LENGTH,"au",149597870700.L),U(LENGTH,"天文単位",149597870700.L),U(LENGTH,"光年",9460730472580800.L),
 U(TIME,"μs",1e-6L),U(TIME,"ns",1e-9L),U(TIME,"日",86400),U(TIME,"d",86400),U(TIME,"ユリウス年",31557600),U(TIME,"yr",31557600),U(SPEED,"km/s",1000),U(SPEED,"mm/s",.001L),U(MASS,"μg",1e-9L),
 U(ENERGY,"eV",1.602176634e-19L),U(ENERGY,"keV",1.602176634e-16L),U(ENERGY,"MeV",1.602176634e-13L),U(ENERGY,"GeV",1.602176634e-10L),U(ENERGY,"mJ",.001L),U(ENERGY,"μJ",1e-6L),U(POWER,"mW",.001L),U(POWER,"GW",1e9L),U(FREQ,"GHz",1e9L),U(FREQ,"THz",1e12L),
 U(PRESSURE,"GPa",1e9L),U(PRESSURE,"mPa",.001L),U(PRESSURE,"bar",1e5L),U(PRESSURE,"atm",101325),U(CHARGE,"nC",1e-9L),U(CHARGE,"pC",1e-12L),U(CURRENT,"nA",1e-9L),U(RESISTANCE,"mΩ",.001L),
 U(DIMLESS,"",1),U(DIMLESS,"1",1),U(DIMLESS,"無次元",1),U(DIMLESS,"倍",1),U(DIMLESS,"%",.01L),U(DIMLESS,"％",.01L),U(DIMLESS,"ppm",1e-6L),
 U(ANGLE,"rad",1),U(ANGLE,"°",.0174532925199432957692369076849L),U(ANGLE,"度",.0174532925199432957692369076849L),U(ANGLE,"deg",.0174532925199432957692369076849L),
 U(ANGULAR_SPEED,"rad/s",1),U(ANGULAR_SPEED,"rpm",.104719755119659774615421446109L),U(ANGULAR_SPEED,"回転/min",.104719755119659774615421446109L),U(ANGULAR_SPEED,"度/s",.0174532925199432957692369076849L),
 U(ANGULAR_ACCEL,"rad/s²",1),U(ANGULAR_ACCEL,"rad/s2",1),U(ANGULAR_ACCEL,"度/s²",.0174532925199432957692369076849L),
 U(MOMENTUM,"kg·m/s",1),U(MOMENTUM,"kgm/s",1),U(MOMENTUM,"N·s",1),U(MOMENTUM,"Ns",1),
 U(MOMENT_INERTIA,"kg·m²",1),U(MOMENT_INERTIA,"kg·m2",1),U(MOMENT_INERTIA,"kgm2",1),U(MOMENT_INERTIA,"g·cm²",1e-7L),
 U(ANG_MOMENTUM,"kg·m²/s",1),U(ANG_MOMENTUM,"kg·m2/s",1),U(ANG_MOMENTUM,"J·s",1),
 U(SPRING,"N/m",1),U(SPRING,"N/mm",1000),U(SPRING,"mN/m",.001L),U(SPRING,"kN/m",1000),
 U(MASS_FLOW,"kg/s",1),U(MASS_FLOW,"kg/min",1.0L/60),U(MASS_FLOW,"kg/h",1.0L/3600),U(MASS_FLOW,"g/s",.001L),
 U(DYN_VISC,"Pa·s",1),U(DYN_VISC,"Pa s",1),U(DYN_VISC,"Pas",1),U(DYN_VISC,"mPa·s",.001L),U(DYN_VISC,"cP",.001L),
 U(KIN_VISC,"m²/s",1),U(KIN_VISC,"m2/s",1),U(KIN_VISC,"mm²/s",1e-6L),U(KIN_VISC,"cm²/s",1e-4L),U(KIN_VISC,"cSt",1e-6L),
 U(THERMAL_COND,"W/(m·K)",1),U(THERMAL_COND,"W/(mK)",1),U(THERMAL_COND,"mW/(m·K)",.001L),
 U(POWER_DENSITY,"W/m²",1),U(POWER_DENSITY,"W/m2",1),U(POWER_DENSITY,"kW/m²",1000),U(POWER_DENSITY,"W/cm²",10000),
 U(MOLAR_MASS,"kg/mol",1),U(MOLAR_MASS,"g/mol",.001L),U(MOLAR_MASS,"mg/mol",1e-6L),U(MOLALITY,"mol/kg",1),U(MOLALITY,"mmol/kg",.001L),
 U(ENTROPY,"J/K",1),U(ENTROPY,"kJ/K",1000),U(LATENT_HEAT,"J/kg",1),U(LATENT_HEAT,"kJ/kg",1000),U(LATENT_HEAT,"J/g",1000),
 U(MOLAR_HEATCAP,"J/(mol·K)",1),U(MOLAR_HEATCAP,"J/(molK)",1),U(MOLAR_HEATCAP,"kJ/(mol·K)",1000),
 U(LINEAR_DENSITY,"kg/m",1),U(LINEAR_DENSITY,"g/m",.001L),U(LINEAR_DENSITY,"g/cm",.1L),
 U(AREA_MOMENT,"m⁴",1),U(AREA_MOMENT,"m4",1),U(AREA_MOMENT,"cm⁴",1e-8L),U(AREA_MOMENT,"mm⁴",1e-12L),
 U(E_FIELD,"V/m",1),U(E_FIELD,"N/C",1),U(E_FIELD,"kV/m",1000),U(E_FIELD,"V/cm",100),
 U(B_FIELD,"T",1),U(B_FIELD,"mT",.001L),U(B_FIELD,"μT",1e-6L),U(B_FIELD,"G",1e-4L),
 U(MAG_FLUX,"Wb",1),U(MAG_FLUX,"mWb",.001L),U(MAG_FLUX,"μWb",1e-6L),
 U(INDUCTANCE,"H",1),U(INDUCTANCE,"mH",.001L),U(INDUCTANCE,"μH",1e-6L),U(INDUCTANCE,"nH",1e-9L),
 U(PERMITTIVITY,"F/m",1),U(PERMITTIVITY,"pF/m",1e-12L),U(PERMEABILITY,"H/m",1),U(PERMEABILITY,"μH/m",1e-6L),
 U(CONDUCTIVITY,"S/m",1),U(CONDUCTIVITY,"mS/m",.001L),U(CONDUCTIVITY,"S/cm",100),U(CONDUCTANCE,"S",1),U(CONDUCTANCE,"mS",.001L),U(CONDUCTANCE,"μS",1e-6L),
 U(CURRENT_DENSITY,"A/m²",1),U(CURRENT_DENSITY,"A/m2",1),U(CURRENT_DENSITY,"A/mm²",1e6L),U(CURRENT_DENSITY,"mA/cm²",10),
 U(SURFACE_CHARGE,"C/m²",1),U(SURFACE_CHARGE,"C/m2",1),U(SURFACE_CHARGE,"μC/m²",1e-6L),
 U(CHARGE_DENSITY,"C/m³",1),U(CHARGE_DENSITY,"C/m3",1),U(CHARGE_DENSITY,"μC/m³",1e-6L),
 U(ENERGY_DENSITY,"J/m³",1),U(ENERGY_DENSITY,"J/m3",1),U(ENERGY_DENSITY,"kJ/m³",1000),
 U(WAVENUMBER,"1/m",1),U(WAVENUMBER,"m⁻¹",1),U(WAVENUMBER,"1/cm",100),U(WAVENUMBER,"cm⁻¹",100),
 U(OPTICAL_POWER,"1/m",1),U(OPTICAL_POWER,"m⁻¹",1),U(OPTICAL_POWER,"D",1),U(OPTICAL_POWER,"ディオプトリ",1),
 U(LUMINOUS_INTENSITY,"cd",1),U(LUMINOUS_INTENSITY,"mcd",.001L),U(ILLUMINANCE,"lx",1),U(ILLUMINANCE,"klx",1000),U(PARTICLES,"個",1),U(PARTICLES,"粒子",1),U(NUM_DENSITY,"個/m³",1),U(NUM_DENSITY,"個/m3",1),U(NUM_DENSITY,"個/L",1000),U(TURNS,"回",1),U(TURNS,"巻",1),U(TURNS,"ターン",1),U(TURNS,"",1),U(TURNS,"1",1),
 U(DENSITY,"g/L",1),U(DENSITY,"mg/L",.001L),U(DENSITY,"mg/mL",1),U(VOLUME,"cm³",1e-6L),U(VOLUME,"cm3",1e-6L),U(VOLUME,"μL",1e-9L),U(MOLES,"μmol",1e-6L),U(FLOW,"mL/s",1e-6L),U(FLOW,"mL/min",1e-6L/60),U(RESISTIVITY,"μΩ·m",1e-6L),U(RESISTIVITY,"mΩ·m",.001L)
};
static const char*const si[]={"m","m²","m³","kg","s","m/s","m/s²","N","Pa","J","W","kg/m³","V","A","Ω","Ω·m","C","F","Hz","N·m","N·s","J/(kg·K)","K","K","mol","1/K","m³/s","mol/m³",
 "","rad","rad/s","rad/s²","kg·m/s","kg·m²","kg·m²/s","N/m","kg/s","Pa·s","m²/s","W/(m·K)","W/m²",
 "kg/mol","mol/kg","J/K","J/kg","J/(mol·K)","kg/m","m⁴","V/m","T","Wb","H","F/m","H/m","S/m","S","A/m²","C/m²","C/m³","J/m³","1/m","1/m","cd","lx","個","個/m³","回"};
_Static_assert(sizeof si/sizeof*si==JF_COUNT,"全次元にSI表示が必要");
const char*jf_unit(JfDim d){return d>=0&&d<JF_COUNT?si[d]:NULL;}
/* 数量一般の整数/漢数字契約を保持し、物理量だけ明示的な
   ASCII指数表現を追加する。eV等の単位文字列を指数と誤読しない。 */
static bool scientific(JqSpan s,long double*v,JqSpan*r){
    s=jq_trim(s);const char*p=s.a;size_t digits=0;
    if(p<s.z&&(*p=='+'||*p=='-'))p++;
    while(p<s.z&&*p>='0'&&*p<='9'){p++;digits++;}
    if(p<s.z&&*p=='.'){p++;while(p<s.z&&*p>='0'&&*p<='9'){p++;digits++;}}
    if(!digits||p==s.z||(*p!='e'&&*p!='E'))return false;
    p++;if(p<s.z&&(*p=='+'||*p=='-'))p++;
    const char*exp=p;while(p<s.z&&*p>='0'&&*p<='9')p++;
    if(p==exp||p-exp>3||p-s.a>=96)return false;
    char raw[96],*end=NULL;size_t n=(size_t)(p-s.a);memcpy(raw,s.a,n);raw[n]=0;
    long double x=strtold(raw,&end);if(!end||*end||!isfinite(x)||fabsl(x)>1e100L)return false;
    /* ゼロは真のゼロと丸め/アンダーフローを区別する。 */
    if(x==0){for(const char*a=raw;*a&&*a!='e'&&*a!='E';a++)if(*a>='1'&&*a<='9')return false;}
    *v=x;*r=jq_trim((JqSpan){p,s.z});return true;
}
bool jf_measure(JqSpan s,JfDim d,long double*out){
    long double n;JqSpan r;if(!scientific(s,&n,&r)&&!jq_number(s,&n,&r))return false;
    r=jq_trim(r);
    for(size_t i=0;i<sizeof units/sizeof*units;i++)if(units[i].d==d&&jq_is(r,units[i].name)){
        /* 非零のSI値を1e-100..1e100に限定し、長倍精度の実装差による極端値の採否差を抑える。 */
        *out=n*units[i].factor+units[i].offset;
        if(d==JF_TURNS&&(*out<1||*out>1e15L||floorl(*out)!=*out))return false;
        return isfinite(*out)&&fabsl(*out)<=1e100L&&(*out==0||fabsl(*out)>=1e-100L);
    }
    return false;
}
size_t jf_catalog_count(void){return jf_physics_count()+jf_engineering_count()+jf_extended_mechanics_count()+jf_extended_field_count()+jf_extended_thermal_count();}
const JfFormula*jf_catalog(size_t i){
    if(i<jf_physics_count())return jf_physics(i);
    i-=jf_physics_count();
    if(i<jf_engineering_count())return jf_engineering(i);
    i-=jf_engineering_count();
    if(i<jf_extended_mechanics_count())return jf_extended_mechanics(i);
    i-=jf_extended_mechanics_count();
    if(i<jf_extended_field_count())return jf_extended_field(i);
    i-=jf_extended_field_count();
    return jf_extended_thermal(i);
}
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
