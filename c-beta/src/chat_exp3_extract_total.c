/* SPDX-License-Identifier: Apache-2.0 */
#include "chat_exp2_extract_private.h"

/* Explicitly requested total for one actor across separately dated
 * transactions. Duplicate descriptions of a transaction are not added;
 * different counts for one date, or an undated matching event, abstain. */
typedef struct{NrxTokens t;NrxSpan actor,type;char verb[80];unsigned forms;} X3Total;
typedef struct{char date[128];unsigned n;} X3Count;
static bool x3t_parse(const Knowledge*k,const char*q,X3Total*r){
    NrxTokens t=nrx_tokenize(q,q+strlen(q));if(t.overflow||t.n<8||!nrx_eq(&t,0,"how")||!nrx_eq(&t,1,"many")||!nrx_eq(&t,t.n-2,"in")||!nrx_eq(&t,t.n-1,"total"))return false;
    size_t a=2;while(a<t.n-3&&!nrx_do(t.w[a].k))a++;
    if(a<=2||a>=t.n-4||!ex_noun(k,&t,(NrxSpan){2,a})||!ex_noun(k,&t,(NrxSpan){a+1,t.n-3})||!nrx_lemma(k,&t,t.n-3,LX_BASE,r->verb))return false;
    r->t=t;r->type=(NrxSpan){2,a};r->actor=(NrxSpan){a+1,t.n-3};r->forms=nrx_eq(&t,a,"did")?LX_PAST:LX_BASE|LX_THIRD;
    return !ex_pronoun(t.w[r->actor.a].k);
}
static bool x3t_number(const char*s,unsigned*out){
    static const char*const words[]={"zero","one","two","three","four","five","six","seven","eight","nine","ten","eleven","twelve","thirteen","fourteen","fifteen","sixteen","seventeen","eighteen","nineteen","twenty"};
    for(unsigned j=0;j<sizeof words/sizeof*words;j++)if(!strcmp(s,words[j])){*out=j;return true;}
    if(!*s)return false;
    unsigned n=0;for(const char*p=s;*p;p++){if(!isdigit((unsigned char)*p)||n>100000)return false;n=n*10+(unsigned)(*p-'0');}
    *out=n;return true;
}
static bool x3t_weekday(const char*s){return NRX_IS(s,"monday","tuesday","wednesday","thursday","friday","saturday","sunday");}
static bool x3t_month(const char*s){return NRX_IS(s,"january","february","march","april","may","june","july","august","september","october","november","december");}
static bool x3t_date(const NrxTokens*t,size_t a,size_t z,char*out){
    if(a>=z)return false;
    unsigned d=0,yr=0;bool Week=z==a+1&&x3t_weekday(t->w[a].k);
    if(Week){snprintf(out,128,"weekday:%s",t->w[a].k);return true;}
    /* A date is a month/day pair, optionally including a year. */
    const char*m=NULL;size_t next=a+2;
    if(z<a+2||z>a+3)return false;
    if(x3t_month(t->w[a].k)&&x3t_number(t->w[a+1].k,&d))m=t->w[a].k;
    else if(x3t_number(t->w[a].k,&d)&&x3t_month(t->w[a+1].k))m=t->w[a+1].k;
    if(!m||d<1||d>31)return false;
    if(next<z&&(!x3t_number(t->w[next].k,&yr)||yr<1000||yr>9999))return false;
    snprintf(out,128,"date:%s:%u:%u",m,d,yr);return true;
}
bool reading_exp3_extract_total(const Knowledge*k,const char*body,const ReadIndex*i,const char*q,Evidence*out,bool*polar){
    (void)i;if(!k||!body||!q||out->n)return true;*polar=false;X3Total ask={0};if(!x3t_parse(k,q,&ask))return true;
    ExScan scan={body,body+strlen(body),false,false};ExText x,proof={0};X3Count counts[32]={0};size_t n=0;bool conflict=false;
    while(!conflict&&ex_next(&scan,&x)){
        NrxTokens t=nrx_tokenize(x.a,x.z);if(t.overflow||t.n<4||!ex_safe_coord(&t,0,t.n))continue;
        for(size_t v=1;v+2<t.n;v++)if(nrx_match(k,&t,v,ask.forms,ask.verb)&&ex_np_equal(&t,(NrxSpan){0,v},&ask.t,ask.actor)){
            unsigned amount=0;
            if(!x3t_number(t.w[v+1].k,&amount)){
                for(size_t w=v+1;w<t.n&&!nrx_prep(t.w[w].k);w++)if(lexical_noun_equal(t.w[w].k,ask.t.w[ask.type.z-1].k)){conflict=true;break;}
                continue;
            }
            size_t j=v+2;while(j<t.n&&!nrx_prep(t.w[j].k)&&!ex_join(t.w[j].k)&&!nrx_gap(&t,j,",;"))j++;
            if(!xp_equal(&t,(NrxSpan){v+2,j},&ask.t,ask.type))continue;
            char date[128]={0};
            if(j>=t.n||!nrx_eq(&t,j,"on")||!x3t_date(&t,j+1,t.n,date)){conflict=true;break;}
            size_t z=0;while(z<n&&strcmp(counts[z].date,date))z++;
            if(z<n){if(counts[z].n!=amount)conflict=true;continue;}
            if(n>=sizeof counts/sizeof*counts){conflict=true;break;}
            /* Mixing weekday-only and calendar dates may double-count. */
            if(n){
                bool wk=!strncmp(date,"weekday:",8),oldwk=!strncmp(counts[0].date,"weekday:",8);
                bool yr=!wk&&strcmp(strrchr(date,':'),":0"),oldyr=!oldwk&&strcmp(strrchr(counts[0].date,':'),":0");
                if(wk!=oldwk||yr!=oldyr){conflict=true;break;}
            }
            strcpy(counts[n].date,date);counts[n++].n=amount;
            if(!proof.a)proof.a=x.a;
            proof.z=x.z;
        }
    }
    if(conflict||n<2||!nrx_span_valid(proof.a,proof.z))return true;
    unsigned total=0;for(size_t j=0;j<n;j++)total+=counts[j].n;
    char value[32];snprintf(value,sizeof value,"%u",total);
    NrxPick p={0};nrx_accept_value(&p,value,proof.a,proof.z);return nrx_finish(&p,out,"reading-expanded-total-v3");
}
