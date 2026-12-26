/* SPDX-License-Identifier: Apache-2.0 */
#include "chat_next_infer_private.h"

/* Calendar durations are formed from explicit start/end intervals or two
 * independently anchored lifecycle events. Imprecise years are never
 * treated as January 1st for a day-resolution question. */
typedef struct{int y,m,d,precision;} NtdDate;
typedef struct{NiSpan actor,theme;char verb[80];int tense;bool state;} NtdCoord;
typedef enum{NTD_DURATION,NTD_AGE,NTD_BEFORE,NTD_AFTER,NTD_IN,NTD_DATE} NtdMode;
typedef enum{NTD_AUTO,NTD_YEARS,NTD_MONTHS,NTD_DAYS} NtdUnit;
typedef struct{NtdCoord c;NtdMode mode;NtdUnit unit;NtdDate wanted;bool born,died;} NtdQuery;
typedef struct{NtdDate a,b;NiSpan proof;bool found,conflict;} NtdInterval;
static bool ntd_leap(int y){return !(y%4)&&(y%100||!(y%400));}
static int ntd_days(int y,int m){
    static const int days[]={0,31,28,31,30,31,30,31,31,30,31,30,31};
    return m==2?days[m]+ntd_leap(y):m>=1&&m<=12?days[m]:0;
}
static int ntd_int(const NiWord*w,int lo,int hi){
    if(!w->key[0])return 0;
    for(const char*p=w->key;*p;p++)if(!isdigit((unsigned char)*p))return 0;
    long n=strtol(w->key,NULL,10);return n>=lo&&n<=hi?(int)n:0;
}
static int ntd_month(const NiWord*w){
    static const char*const m[]={"january","february","march","april","may","june","july","august","september","october","november","december"};
    for(size_t j=0;j<12;j++)if(ni_eq(w,m[j])||(strlen(w->key)==3&&!strncmp(w->key,m[j],3)))return(int)j+1;
    return 0;
}
static bool ntd_date(const NiText*t,size_t a,size_t z,NtdDate*out){
    if(a>=z||z-a>3)return false;
    NtdDate d={0};const NiWord*w=t->w;
    if(z-a==1){
        /* yyyy or ISO yyyy-mm-dd, both requiring an explicit four-digit year. */
        if(strlen(w[a].key)==4&&(d.y=ntd_int(w+a,1000,9999)))d.precision=1;
        else if(strlen(w[a].key)==10&&w[a].key[4]=='-'&&w[a].key[7]=='-'){
            for(size_t j=0;j<10;j++)if(j!=4&&j!=7&&!isdigit((unsigned char)w[a].key[j]))return false;
            int y=0,m=0,day=0;if(sscanf(w[a].key,"%4d-%2d-%2d",&y,&m,&day)!=3||y<1000||m<1||m>12||day<1||day>ntd_days(y,m))return false;
            d=(NtdDate){y,m,day,3};
        }else return false;
    }else if(z-a==2){
        int m=ntd_month(w+a),y=ntd_int(w+a+1,1000,9999);
        if(!m||!y)return false;
        d=(NtdDate){y,m,0,2};
    }else{
        int m=ntd_month(w+a),day=ntd_int(w+a+1,1,31),y=ntd_int(w+a+2,1000,9999);
        if(!m){day=ntd_int(w+a,1,31);m=ntd_month(w+a+1);}
        if(!m||!day||!y||day>ntd_days(y,m))return false;
        d=(NtdDate){y,m,day,3};
    }
    *out=d;return true;
}
static int ntd_compare(NtdDate a,NtdDate b){
    if(a.y!=b.y)return a.y>b.y?1:-1;
    if(a.precision>=2&&b.precision>=2&&a.m!=b.m)return a.m>b.m?1:-1;
    if(a.precision>=3&&b.precision>=3&&a.d!=b.d)return a.d>b.d?1:-1;
    return 0;
}
static bool ntd_equal(NtdDate a,NtdDate b){return a.precision==b.precision&&!ntd_compare(a,b);}
static long ntd_ordinal(NtdDate a){
    long y=(long)a.y-1,days=y*365+y/4-y/100+y/400;
    for(int m=1;m<a.m;m++)days+=ntd_days(a.y,m);
    return days+a.d;
}
static bool ntd_delta(NtdDate a,NtdDate b,NtdUnit u,bool age,long double*out,const char**unit){
    if(!a.precision||!b.precision||ntd_compare(a,b)>0)return false;
    if(u==NTD_AUTO)u=a.precision==1&&b.precision==1?NTD_YEARS:a.precision==2&&b.precision==2?NTD_MONTHS:NTD_DAYS;
    if(u==NTD_DAYS){
        if(a.precision!=3||b.precision!=3)return false;
        *out=(long double)(ntd_ordinal(b)-ntd_ordinal(a));*unit="days";return true;
    }
    if(u==NTD_MONTHS){
        if(a.precision<2||b.precision<2||a.precision!=b.precision)return false;
        long n=(long)(b.y-a.y)*12+b.m-a.m;
        if(a.precision==3){if(b.d<a.d)n--;if(!age&&a.d!=b.d)return false;}
        *out=(long double)n;*unit="months";return n>=0;
    }
    if(a.precision!=b.precision)return false;
    if(age&&a.precision==1)return false; /* age at event needs birthdays */
    if(age&&a.precision==2)return false;
    int n=b.y-a.y;
    if(a.precision>=2&&b.m<a.m)n--;
    else if(a.precision==3&&a.m==b.m&&b.d<a.d)n--;
    if(!age&&((a.precision>=2&&a.m!=b.m)||(a.precision==3&&a.d!=b.d)))return false;
    *out=(long double)n;*unit="years";return n>=0;
}
static bool ntd_nominal(NiSpan s){
    if(!ni_nominal(s))return false;
    NiText t=ni_tokens(s);
    for(size_t j=0;j<t.n;j++)if(NI_IS(t.w+j,"from","through","until","before","after","between","during","since","born","died","last","first","year","years","month","months","day","days"))return false;
    return true;
}
static bool ntd_coord_question(const Knowledge*k,const NiText*t,size_t a,size_t z,NtdCoord*out){
    if(a+2>=z)return false;
    const NiWord*w=t->w;
    if(NI_IS(w+a,"did","does","do")){
        size_t v=a+2;
        for(;v<z;v++){
            char verb[80];NiSpan actor=ni_range(t,a+1,v),theme=ni_range(t,v+1,z);
            if(!ntd_nominal(actor)||!ni_verb(k,w+v,LX_BASE,verb)||(!ni_empty(theme)&&!ntd_nominal(theme)))continue;
            NtdCoord c={actor,theme,"",ni_tense(w+a),false};strcpy(c.verb,verb);*out=c;return true;
        }
    }
    if(ni_be(w+a)){
        for(size_t v=a+2;v<z;v++){
            NiSpan actor=ni_range(t,a+1,v),theme=ni_range(t,v,z);
            if(!ntd_nominal(actor))continue;
            if(ni_eq(w+v,"born")&&v+1==z){*out=(NtdCoord){actor,{0},"born",ni_tense(w+a),true};return true;}
            if(!ntd_nominal(theme))continue;
            /* An explicit noun/state with determiner, or common temporal
             * activity ending in -ing; arbitrary actor splitting is not
             * inferred from a multiword description. */
            if(v!=a+2&&!ni_det(w+v))continue;
            *out=(NtdCoord){actor,theme,"be",ni_tense(w+a),true};return true;
        }
    }
    return false;
}
static bool ntd_query(const Knowledge*k,const char*q,NtdQuery*out){
    NiText t=ni_tokens(ni_str(q));const NiWord*w=t.w;if(t.bad||t.n<4)return false;
    size_t a=0;NtdQuery r={0};
    if(ni_eq(w,"how")&&ni_eq(w+1,"long")){a=2;r.mode=NTD_DURATION;r.unit=NTD_AUTO;}
    else if(ni_eq(w,"for")&&ni_eq(w+1,"how")&&ni_eq(w+2,"long")){a=3;r.mode=NTD_DURATION;r.unit=NTD_AUTO;}
    else if(ni_eq(w,"how")&&ni_eq(w+1,"many")&&NI_IS(w+2,"years","months","days")){
        a=3;r.mode=NTD_DURATION;r.unit=ni_eq(w+2,"years")?NTD_YEARS:ni_eq(w+2,"months")?NTD_MONTHS:NTD_DAYS;
    }else if(t.n>=6&&ni_eq(w,"how")&&ni_eq(w+1,"old")&&ni_eq(w+2,"was")){
        size_t when=3;while(when<t.n&&!ni_eq(w+when,"when"))when++;
        if(when>=t.n-2)return false;
        NiSpan akey=ni_range(&t,3,when),bkey=ni_range(&t,when+1,t.n-1);
        if(!ntd_nominal(akey)||!ni_same(akey,bkey)||!NI_IS(w+t.n-1,"died","passed"))return false;
        if(ni_eq(w+t.n-1,"passed"))return false;
        r.mode=NTD_AGE;r.unit=NTD_YEARS;r.c=(NtdCoord){akey,{0},"",1,false};*out=r;return true;
    }else if(NI_IS(w,"did","does","do")||ni_be(w)){
        for(size_t j=3;j+1<t.n;j++)if(NI_IS(w+j,"before","after","in","on")){
            NtdDate date;if(!ntd_date(&t,j+1,t.n,&date))continue;
            if(!ntd_coord_question(k,&t,0,j,&r.c))continue;
            r.mode=ni_eq(w+j,"before")?NTD_BEFORE:ni_eq(w+j,"after")?NTD_AFTER:NTD_IN;r.wanted=date;*out=r;return true;
        }
        return false;
    }else return false;
    if(a>=t.n||!ntd_coord_question(k,&t,a,t.n,&r.c))return false;
    *out=r;return true;
}
static bool ntd_match_coord(const Knowledge*k,const NiText*t,size_t end,const NtdCoord*c){
    const NiWord*w=t->w;
    for(size_t v=1;v<end;v++){
        if(!ni_same(c->actor,ni_range(t,0,v)))continue;
        if(c->state){
            if(ni_be(w+v)&&ni_tense(w+v)==c->tense){
                if(!strcmp(c->verb,"born")&&v+2==end&&ni_eq(w+v+1,"born"))return true;
                if(!strcmp(c->verb,"be")&&ni_same(c->theme,ni_range(t,v+1,end)))return true;
            }
            continue;
        }
        char verb[80];if(!ni_verb(k,w+v,c->tense==1?LX_PAST:LX_BASE|LX_THIRD,verb)||strcmp(verb,c->verb))continue;
        NiSpan theme=ni_range(t,v+1,end);
        if(ni_empty(c->theme)?ni_empty(theme):ni_same(c->theme,theme))return true;
    }
    return false;
}
static void ntd_add(NtdInterval*dest,NtdDate a,NtdDate b,NiSpan proof){
    if(!dest->found){*dest=(NtdInterval){a,b,proof,true,false};return;}
    if(!ntd_equal(dest->a,a)||dest->b.precision!=b.precision||(b.precision&&!ntd_equal(dest->b,b)))dest->conflict=true;
}
static bool ntd_clean(const NiText*t){
    if(t->bad||!t->n)return false;
    for(size_t j=0;j<t->n;j++)if(ni_prohibited(t->w+j)||NI_IS(t->w+j,"not","never","no","approximately","around","about","since"))return false;
    return true;
}
static bool ntd_explicit_duration(const Knowledge*k,const NiText*t,NiSpan proof,const NtdQuery*q,Evidence*out,bool*found){
    if(q->mode!=NTD_DURATION)return true;
    const NiWord*w=t->w;
    for(size_t j=2;j+2<t->n;j++)if(ni_eq(w+j,"for")&&ntd_match_coord(k,t,j,&q->c)){
        long double n;size_t next;
        if(!ni_read_number(t,j+1,t->n,&n,&next)||next+1!=t->n)continue;
        NtdUnit u=NI_IS(w+next,"year","years")?NTD_YEARS:NI_IS(w+next,"month","months")?NTD_MONTHS:NI_IS(w+next,"day","days")?NTD_DAYS:NTD_AUTO;
        if(u==NTD_AUTO||(q->unit!=NTD_AUTO&&q->unit!=u))continue;
        const char*unit=u==NTD_YEARS?"years":u==NTD_MONTHS?"months":"days";
        *found=true;return ni_answer_number(out,n,q->unit==NTD_AUTO?unit:NULL,proof,"提示資料（明示継続期間）","reading-next-time-duration-v1");
    }
    return true;
}
bool reading_next_infer_time(const Knowledge*k,const char*body,const ReadIndex*i,const char*q,Evidence*out,bool*polar){
    (void)i;*polar=false;
    if(!ni_safe_source(body,q))return true;
    NtdQuery query={0};if(!ntd_query(k,q,&query))return true;
    const char*p=body;NiSpan s;NtdInterval interval={0},birth={0},death={0},point={0};Evidence explicit={0};bool bad=false;
    while(ni_next(&p,&s)){
        if(ni_empty(s)||ni_quoted(s))continue;
        NiText t=ni_tokens(s);const NiWord*w=t.w;if(t.n<3||!ntd_clean(&t))continue;
        if(query.mode==NTD_AGE){
            for(size_t j=2;j+1<t.n;j++)if(NI_IS(w+j,"in","on")){
                NtdDate date;if(!ntd_date(&t,j+1,t.n,&date))continue;
                if(j>=3&&ni_eq(w+j-1,"born")&&ni_eq(w+j-2,"was")&&ni_same(query.c.actor,ni_range(&t,0,j-2)))ntd_add(&birth,date,(NtdDate){0},s);
                if(ni_eq(w+j-1,"died")&&ni_same(query.c.actor,ni_range(&t,0,j-1)))ntd_add(&death,date,(NtdDate){0},s);
            }
            continue;
        }
        if(query.mode==NTD_DURATION){
            Evidence e={0};bool found=false;
            if(!ntd_explicit_duration(k,&t,s,&query,&e,&found)){evidence_free(&e);evidence_free(&explicit);return false;}
            if(found&&e.n){
                if(explicit.n&&!chat_equal(explicit.e[0].value,e.e[0].value))bad=true;
                else if(!explicit.n){explicit=e;e=(Evidence){0};}
            }
            evidence_free(&e);
        }
        for(size_t j=2;j+1<t.n;j++){
            if(!ntd_match_coord(k,&t,j,&query.c))continue;
            if(query.mode==NTD_DURATION&&NI_IS(w+j,"from","between")){
                size_t start=j+1;
                for(size_t z=start+1;z+1<t.n;z++)if(NI_IS(w+z,"to","through","until","and")){
                    if((ni_eq(w+j,"between")&&!ni_eq(w+z,"and"))||(ni_eq(w+j,"from")&&ni_eq(w+z,"and")))continue;
                    /* "through" may count the end inclusively; it is not
                     * a duration endpoint with elapsed-time semantics. */
                    if(ni_eq(w+z,"through"))continue;
                    NtdDate a,b;
                    if(ntd_date(&t,start,z,&a)&&ntd_date(&t,z+1,t.n,&b)&&ntd_compare(a,b)<=0)ntd_add(&interval,a,b,s);
                }
            }else if(query.mode!=NTD_DURATION&&NI_IS(w+j,"in","on")){
                NtdDate date;if(ntd_date(&t,j+1,t.n,&date))ntd_add(&point,date,(NtdDate){0},s);
            }
        }
    }
    if(bad||interval.conflict||birth.conflict||death.conflict||point.conflict){evidence_free(&explicit);return true;}
    const char*label="提示資料（暦日・経過時間の照合）",*version="reading-next-time-v1";
    bool ok=true;
    if(query.mode==NTD_DURATION||query.mode==NTD_AGE){
        NtdDate a=query.mode==NTD_AGE?birth.a:interval.a,b=query.mode==NTD_AGE?death.a:interval.b;
        NiSpan proof=query.mode==NTD_AGE?ni_union(birth.proof,death.proof):interval.proof;
        long double delta;const char*unit;
        if(ntd_delta(a,b,query.unit,query.mode==NTD_AGE,&delta,&unit)){
            Evidence e={0};ok=ni_answer_number(&e,delta,query.unit==NTD_AUTO?unit:NULL,proof,label,version);
            if(ok&&e.n&&(!explicit.n||chat_equal(e.e[0].value,explicit.e[0].value))){*out=e;e=(Evidence){0};}
            evidence_free(&e);
        }else if(explicit.n){*out=explicit;explicit=(Evidence){0};}
    }else if(point.found){
        int cmp=ntd_compare(point.a,query.wanted),value=0;
        if(query.mode==NTD_IN){
            if(cmp){if(!strcmp(query.c.verb,"born")||!strcmp(query.c.verb,"die"))value=-1;}
            else if(point.a.precision>=query.wanted.precision)value=1;
        }else{
            if(cmp){if(query.mode==NTD_BEFORE?cmp<0:cmp>0)value=1;else if(!strcmp(query.c.verb,"born")||!strcmp(query.c.verb,"die"))value=-1;}
            else if(point.a.precision==query.wanted.precision&&point.a.precision==3&&(!strcmp(query.c.verb,"born")||!strcmp(query.c.verb,"die")))value=-1;
        }
        ok=ni_polar(out,value,point.proof,label,version,polar);
    }
    evidence_free(&explicit);return ok;
}
