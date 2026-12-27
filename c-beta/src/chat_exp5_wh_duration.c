/* SPDX-License-Identifier: Apache-2.0 */
#include "chat_exp4_wh_private.h"

/* A continuous interval has two boundaries and one identified event.
 * Calendar subtraction is performed only at the source's explicit
 * precision. An isolated start, possible time, or unknown year does not
 * determine the duration. */
typedef struct{int year,month,day,precision;} W5Date;
typedef enum{D5_AUTO,D5_YEAR,D5_MONTH,D5_DAY,D5_WEEK} W5DurUnit;
static bool w5d_int(const char*s,int*out){
    if(!*s)return false;
    int n=0;for(;*s;s++){if(!isdigit((unsigned char)*s)||n>100000)return false;n=n*10+(*s-'0');}
    *out=n;return true;
}
static bool w5d_leap(int y){return y%4==0&&(y%100!=0||y%400==0);}
static int w5d_days(int y,int m){
    static const int days[]={31,28,31,30,31,30,31,31,30,31,30,31};
    return days[m-1]+(m==2&&w5d_leap(y));
}
static int w5d_month(const char*s){
    static const char*const m[]={"january","february","march","april","may","june","july","august","september","october","november","december"};
    for(int j=0;j<12;j++)if(ex_eq(s,m[j]))return j+1;
    return 0;
}
static bool w5d_valid(W5Date d){
    return d.year>=1&&d.year<=9999&&
        (d.precision==1||(d.month>=1&&d.month<=12&&(d.precision==2||(d.day>=1&&d.day<=w5d_days(d.year,d.month)))));
}
static bool w5d_date(const NrxTokens*t,size_t a,size_t z,W5Date*d){
    if(a>=z||z-a>3)return false;
    if(z==a+1){
        const char*s=t->w[a].k;int y=0,m=0,day=0;char rest=0;
        if(strlen(s)==10&&sscanf(s,"%4d-%2d-%2d%c",&y,&m,&day,&rest)==3)*d=(W5Date){y,m,day,3};
        else if(strlen(s)==4&&w5d_int(s,&y))*d=(W5Date){y,0,0,1};
        else return false;
    }else if(z==a+2){
        int m=w5d_month(t->w[a].k),y=0;
        if(!m||strlen(t->w[a+1].k)!=4||!w5d_int(t->w[a+1].k,&y))return false;
        *d=(W5Date){y,m,0,2};
    }else{
        int m=w5d_month(t->w[a].k),day=0,y=0;
        if(m){if(!w5d_int(t->w[a+1].k,&day))return false;}
        else{m=w5d_month(t->w[a+1].k);if(!m||!w5d_int(t->w[a].k,&day))return false;}
        if(strlen(t->w[a+2].k)!=4||!w5d_int(t->w[a+2].k,&y))return false;
        *d=(W5Date){y,m,day,3};
    }
    return w5d_valid(*d);
}
static long w5d_serial(W5Date d){
    long y=d.year-1,z=y*365+y/4-y/100+y/400;
    for(int m=1;m<d.month;m++)z+=w5d_days(d.year,m);
    return z+d.day;
}
static bool w5d_output(W5Date a,W5Date b,W5DurUnit ask,char*out,size_t cap){
    if(a.precision!=b.precision)return false;
    long n=0;W5DurUnit u=ask;
    if(a.precision==1){
        if(ask!=D5_AUTO&&ask!=D5_YEAR)return false;
        u=D5_YEAR;n=b.year-a.year;
    }else if(a.precision==2){
        long months=(b.year-a.year)*12L+b.month-a.month;
        if(ask==D5_AUTO)u=months%12==0?D5_YEAR:D5_MONTH;
        if(u==D5_YEAR){if(months%12)return false;n=months/12;}
        else if(u==D5_MONTH)n=months;else return false;
    }else{
        long days=w5d_serial(b)-w5d_serial(a);
        if(ask==D5_AUTO)u=D5_DAY;
        if(u==D5_DAY)n=days;
        else if(u==D5_WEEK){if(days%7)return false;n=days/7;}
        else if(u==D5_YEAR&&a.month==b.month&&a.day==b.day)n=b.year-a.year;
        else if(u==D5_MONTH&&a.day==b.day)n=(b.year-a.year)*12L+b.month-a.month;
        else return false;
    }
    if(n<=0)return false;
    if(ask==D5_AUTO){
        const char*word=u==D5_YEAR?"year":u==D5_MONTH?"month":u==D5_WEEK?"week":"day";
        snprintf(out,cap,"%ld %s%s",n,word,n==1?"":"s");
    }else snprintf(out,cap,"%ld",n);
    return true;
}
static bool w5d_continuous(const char*s){
    return NRX_IS(s,"last","run","continue","remain","stay","live","reside","work","serve","hold","occupy","reign","govern","rule","lead","operate","exist","wait","sleep","study","teach","train","travel","attend","participate","persist","survive","lease","rent","own","maintain");
}
static bool w5d_verb(const Knowledge*k,const NrxTokens*t,size_t v,const ExQuery*r,char*base){
    if(nrx_match(k,t,v,r->forms,r->verb)){strcpy(base,r->verb);return true;}
    if(!nrx_lemma(k,t,v,r->forms,base))return false;
    if(NRX_IS(r->verb,"last","continue","run")&&NRX_IS(base,"last","continue","run"))return true;
    if(NRX_IS(r->verb,"live","reside")&&NRX_IS(base,"live","reside"))return true;
    return w4_tensed(k,t,v,r->forms,r->verb)&&w5d_continuous(base);
}
static bool w5d_event(const Knowledge*k,const NrxTokens*t,size_t v,size_t cut,const ExQuery*r){
    if(!w5d_continuous(r->verb)||r->passive||r->perfect||r->progressive||*r->modal)return false;
    char base[80]={0};if(!w5d_verb(k,t,v,r,base))return false;
    ExQuery plan=*r;strcpy(plan.verb,base);plan.agent=(NrxSpan){0};plan.object=(NrxSpan){0};plan.tail=(NrxSpan){0};
    NrxTokens view=*t;view.n=cut;ExMatch m={0};
    if(!ex_match(k,&plan,&view,v,&m)||!w4_anchor(k,&view,m.actor,&r->t,r->agent)||!w4_anchor(k,&view,m.obj,&r->t,r->object))return false;
    if(ex_span(r->tail)){
        bool hit=false;
        for(size_t j=v+1;j+1<cut;j++)if(nrx_eq(t,j,r->t.w[r->tail.a].k)&&
            w4_anchor(k,t,w4_adjunct(k,t,j+1,cut),&r->t,(NrxSpan){r->tail.a+1,r->tail.z}))hit=true;
        if(!hit)return false;
    }
    return true;
}
static bool w5d_safe(const NrxTokens*t){
    NrxTokens copy=*t;
    for(size_t j=0;j<copy.n;j++)if(nrx_eq(&copy,j,"may")&&copy.w[j].name){
        int value=0;
        if((j+1<copy.n&&w5d_int(copy.w[j+1].k,&value))||
           (j&&w5d_int(copy.w[j-1].k,&value)))strcpy(copy.w[j].k,"month");
    }
    return w4_asserted(&copy);
}
static void w5d_scan(const Knowledge*k,const ExQuery*r,const NrxTokens*t,ExText s,W5DurUnit unit,NrxPick*p){
    if(!w5d_safe(t)||t->n<5)return;
    for(size_t j=2;j+3<t->n&&!p->conflict;j++)if(nrx_eq(t,j,"from")){
        size_t m=j+1;while(m<t->n&&!NRX_IS(t->w[m].k,"to","until","through"))m++;
        if(m+1>=t->n)continue;
        size_t end=m+1;
        while(end<t->n&&!nrx_gap(t,end,";:")&&!NRX_IS(t->w[end].k,"and","then","when","before","because")&&!nrx_prep(t->w[end].k))end++;
        W5Date a={0},b={0};char value[80];
        if(!w5d_date(t,j+1,m,&a)||!w5d_date(t,m+1,end,&b)||!w5d_output(a,b,unit,value,sizeof value))continue;
        /* "through" often means an inclusive terminal calendar period;
           don't turn it into an exclusive elapsed boundary. */
        if(nrx_eq(t,m,"through"))continue;
        for(size_t v=1;v<j;v++)if(w5d_event(k,t,v,j,r))nrx_accept_value(p,value,s.a,s.z);
    }
    /* Explicit same-event start and end predicates, not merely two
       dates associated with the same named topic. */
    if(!NRX_IS(r->verb,"last","run","continue")||ex_span(r->object)||ex_span(r->tail))return;
    for(size_t v=1;v+6<t->n;v++)if(NRX_IS(t->w[v].k,"began","started")&&
            w4_anchor(k,t,(NrxSpan){0,v},&r->t,r->agent)&&NRX_IS(t->w[v+1].k,"in","on","at")){
        size_t j=v+2;while(j<t->n&&!nrx_eq(t,j,"and"))j++;
        if(j+3>=t->n||!NRX_IS(t->w[j+1].k,"ended","finished","stopped")||!NRX_IS(t->w[j+2].k,"in","on","at"))continue;
        W5Date a={0},b={0};char value[80];
        if(w5d_date(t,v+2,j,&a)&&w5d_date(t,j+3,t->n,&b)&&w5d_output(a,b,unit,value,sizeof value))nrx_accept_value(p,value,s.a,s.z);
    }
}
bool reading_exp5_wh_duration(const Knowledge*k,const char*b,const ReadIndex*i,const char*q,Evidence*out,bool*polar){
    (void)i;if(!k||!b||!q||!out||!polar||out->n)return true;
    *polar=false;NrxTokens ask=nrx_tokenize(q,q+strlen(q));if(ask.overflow||ask.n<4||!nrx_eq(&ask,0,"how"))return true;
    size_t offset=2;W5DurUnit unit=D5_AUTO;
    if(nrx_eq(&ask,1,"many")){
        if(ask.n<5)return true;
        if(nrx_eq(&ask,2,"years"))unit=D5_YEAR;else if(nrx_eq(&ask,2,"months"))unit=D5_MONTH;
        else if(nrx_eq(&ask,2,"days"))unit=D5_DAY;else if(nrx_eq(&ask,2,"weeks"))unit=D5_WEEK;else return true;
        offset=3;
    }else if(!nrx_eq(&ask,1,"long"))return true;
    ChatBuf ask2={0};if(!cb_add(&ask2,"How ")||!cb_add(&ask2,ask.w[offset].a)){free(ask2.s);return false;}
    ExQuery plans[EX_MAX_QUERY];size_t n=ex_queries(k,ask2.s,plans,EX_MAX_QUERY);
    ExScan scan={b,b+strlen(b),false,false};ExText s;NrxPick p={0};
    while(n&&!p.conflict&&!p.failed&&ex_next(&scan,&s)){
        NrxTokens t=nrx_tokenize(s.a,s.z);
        for(size_t j=0;j<n&&!p.conflict;j++)w5d_scan(k,plans+j,&t,s,unit,&p);
    }
    free(ask2.s);return nrx_finish(&p,out,"reading-expanded-wh-duration-v5");
}
