/* SPDX-License-Identifier: Apache-2.0 */
#include "chat_exp4_wh_private.h"

/* Calendar field projection: keep the event's observed temporal role
 * and extract only the requested precision from a grounded date. */
typedef enum{C5_YEAR,C5_MONTH,C5_WEEKDAY,C5_DAY,C5_DATE,C5_CENTURY,C5_SEASON} C5Kind;
static const char*const c5_months[]={"January","February","March","April","May","June","July","August","September","October","November","December"};
static const char*const c5_days[]={"Sunday","Monday","Tuesday","Wednesday","Thursday","Friday","Saturday"};
static int c5_num(const char*s){int n=0;if(!*s)return -1;for(;*s;s++){if(!isdigit((unsigned char)*s)||n>100000)return -1;n=n*10+*s-'0';}return n;}
static int c5_month(const char*s){for(int m=0;m<12;m++)if(chat_equal(s,c5_months[m]))return m+1;return 0;}
static int c5_week(const char*s){for(int m=0;m<7;m++)if(chat_equal(s,c5_days[m]))return m;return -1;}
static bool c5_valid(int y,int m,int d){
    static const int n[]={31,28,31,30,31,30,31,31,30,31,30,31};
    return y>0&&y<=9999&&m>=1&&m<=12&&d>=1&&d<=n[m-1]+(m==2&&y%4==0&&(y%100!=0||y%400==0));
}
static int c5_weekday(int y,int m,int d){
    static const int t[]={0,3,2,5,0,3,5,1,4,6,2,4};y-=m<3;return (y+y/4-y/100+y/400+t[m-1]+d)%7;
}
static bool c5_parse(const NrxTokens*t,C5Kind*kind,size_t*a){
    size_t j=0;if(NRX_IS(t->w[0].k,"in","on","at"))j++;
    if(j+2>=t->n||!NRX_IS(t->w[j].k,"what","which"))return false;
    j++;
    if(nrx_eq(t,j,"year"))*kind=C5_YEAR;
    else if(nrx_eq(t,j,"month"))*kind=C5_MONTH;
    else if(nrx_eq(t,j,"weekday"))*kind=C5_WEEKDAY;
    else if(nrx_eq(t,j,"century"))*kind=C5_CENTURY;
    else if(nrx_eq(t,j,"season"))*kind=C5_SEASON;
    else if(nrx_eq(t,j,"date"))*kind=C5_DATE;
    else if(nrx_eq(t,j,"day")){
        *kind=C5_DAY;
        if(nrx_eq(t,j+1,"of")&&nrx_eq(t,j+2,"the")&&nrx_eq(t,j+3,"week")){*kind=C5_WEEKDAY;j+=3;}
        else if(nrx_eq(t,j+1,"of")&&nrx_eq(t,j+2,"the")&&nrx_eq(t,j+3,"month")){*kind=C5_DAY;j+=3;}
    }else return false;
    *a=j+1;return *a<t->n;
}
static bool c5_result(const NrxTokens*t,NrxSpan x,C5Kind kind,char*out,size_t cap){
    if(!ex_span(x)||x.z-x.a>5)return false;
    int y=0,m=0,d=0,w=-1;
    for(size_t j=x.a;j<x.z;j++){
        const char*s=t->w[j].k;int v=c5_num(s),month=c5_month(s),week=c5_week(s);
        if(month){if(m&&m!=month)return false;m=month;}
        else if(week>=0){if(w>=0&&w!=week)return false;w=week;}
        else if(v>=1000&&v<=9999){if(y&&y!=v)return false;y=v;}
        else if(v>=1&&v<=31){if(d&&d!=v)return false;d=v;}
        else if(strlen(s)==10&&sscanf(s,"%4d-%2d-%2d",&y,&m,&d)==3){}
        else if(kind==C5_SEASON&&NRX_IS(s,"spring","summer","autumn","fall","winter")&&x.z==x.a+1){snprintf(out,cap,"%s",s);return true;}
        else if(!NRX_IS(s,"the","of"))return false;
    }
    if(y&&m&&d&&!c5_valid(y,m,d))return false;
    if(y&&m&&d&&w>=0&&w!=c5_weekday(y,m,d))return false;
    if(kind==C5_YEAR&&y)snprintf(out,cap,"%d",y);
    else if(kind==C5_MONTH&&m)snprintf(out,cap,"%s",c5_months[m-1]);
    else if(kind==C5_DAY&&d&&(m||y))snprintf(out,cap,"%d",d);
    else if((kind==C5_DAY||kind==C5_WEEKDAY)&&w>=0)snprintf(out,cap,"%s",c5_days[w]);
    else if(kind==C5_WEEKDAY&&y&&m&&d)snprintf(out,cap,"%s",c5_days[c5_weekday(y,m,d)]);
    else if(kind==C5_CENTURY&&y){int n=(y-1)/100+1;const char*s=n%100>=11&&n%100<=13?"th":n%10==1?"st":n%10==2?"nd":n%10==3?"rd":"th";snprintf(out,cap,"%d%s century",n,s);}
    else if(kind==C5_DATE&&m&&d){size_t n=(size_t)(t->w[x.z-1].z-t->w[x.a].a);if(n>=cap)return false;memcpy(out,t->w[x.a].a,n);out[n]=0;}
    else return false;
    return true;
}
static void c5_scan(const Knowledge*k,const NrxTokens*t,const ExQuery*r,C5Kind kind,ExText s,NrxPick*p){
    if(t->overflow||t->n<3)return;
    NrxTokens safe=*t;
    for(size_t z=0;z<safe.n;z++)if(nrx_eq(&safe,z,"may")&&safe.w[z].name&&z&&NRX_IS(safe.w[z-1].k,"in","on","at"))strcpy(safe.w[z].k,"month");
    if(!w4_asserted(&safe))return;
    for(size_t j=1;j+1<t->n;j++)if(NRX_IS(t->w[j].k,"on","in","at")){
        NrxTokens view=*t;view.n=j;
        if(!w4_asserted(&view))continue;
        size_t z=j+1;while(z<t->n&&!nrx_prep(t->w[z].k)&&!ex_join(t->w[z].k)&&!nrx_gap(t,z,";:"))z++;
        char v[100];if(!c5_result(t,(NrxSpan){j+1,z},kind,v,sizeof v))continue;
        for(size_t u=1;u<j;u++){
            ExQuery mapped=*r;mapped.agent=(NrxSpan){0};mapped.object=(NrxSpan){0};mapped.tail=(NrxSpan){0};
            ExMatch m={0};
            if(!ex_match(k,&mapped,&view,u,&m)||!w4_anchor(k,&view,m.actor,&r->t,r->agent)||!w4_anchor(k,&view,m.obj,&r->t,r->object))continue;
            if(ex_span(r->tail)){
                bool hit=false;
                for(size_t h=u+1;h+1<j;h++)if(nrx_eq(&view,h,r->t.w[r->tail.a].k)&&w4_anchor(k,&view,w4_adjunct(k,&view,h+1,j),&r->t,(NrxSpan){r->tail.a+1,r->tail.z}))hit=true;
                if(!hit)continue;
            }
            nrx_accept_value(p,v,s.a,s.z);
        }
    }
}
bool reading_exp5_wh_calendar(const Knowledge*k,const char*b,const ReadIndex*i,const char*q,Evidence*out,bool*polar){
    (void)i;if(!k||!b||!q||!out||!polar||out->n)return true;
    *polar=false;NrxTokens ask=nrx_tokenize(q,q+strlen(q));C5Kind kind=C5_YEAR;size_t a=0;
    if(ask.overflow||!ask.n||!c5_parse(&ask,&kind,&a))return true;
    ChatBuf simple={0};if(!cb_add(&simple,"When ")||!cb_add(&simple,ask.w[a].a)){free(simple.s);return false;}
    ExQuery plans[EX_MAX_QUERY];size_t n=ex_queries(k,simple.s,plans,EX_MAX_QUERY);ExScan scan={b,b+strlen(b),false,false};ExText s;NrxPick p={0};
    while(n&&!p.conflict&&!p.failed&&ex_next(&scan,&s)){
        NrxTokens t=nrx_tokenize(s.a,s.z);
        for(size_t j=0;j<n&&!p.conflict;j++)c5_scan(k,&t,plans+j,kind,s,&p);
    }
    free(simple.s);return nrx_finish(&p,out,"reading-expanded-wh-calendar-v5");
}
