/* SPDX-License-Identifier: Apache-2.0 */
#include "chat_growth_semantic_private.h"

/* Only explicitly identified ordered collections license ordinal and
 * adjacent-element projection. A generic enumeration is not a rank or a
 * timeline. Keep the scope label, tense and full original list together. */
typedef struct {NrxSpan title;RgList entries;unsigned tense;bool neg;} GoFrame;
static const char*const go_ord[]={
    "first","second","third","fourth","fifth","sixth","seventh","eighth",
    "ninth","tenth","eleventh","twelfth","thirteenth","fourteenth","fifteenth","sixteenth"
};
static const char*const go_num[]={
    "1st","2nd","3rd","4th","5th","6th","7th","8th",
    "9th","10th","11th","12th","13th","14th","15th","16th"
};
static bool go_observe(const Knowledge*k,const NrxTokens*t,GoFrame*f){
    if(t->overflow||t->n<5)return false;
    size_t a=nrx_eq(t,0,"the")?1:0;
    if(!NRX_IS(t->w[a].k,"order","sequence","ranking","lineup","line-up"))return false;
    size_t found=0;
    for(size_t j=a+1;j+2<t->n;j++){
        unsigned tense=rg_cop_tense(t->w[j].k);
        if(!tense)continue;
        if(j>a+1&&(!NRX_IS(t->w[a+1].k,"of","for")||!rg_np(k,t,(NrxSpan){a+2,j})))continue;
        size_t val=j+1;bool neg=nrx_eq(t,val,"not");if(neg)val++;
        GoFrame x={.title={a,j},.tense=tense,.neg=neg};
        if(!rg_text_safe_at(t,true,val))continue;
        if(!rg_list(k,t,val,t->n,true,&x.entries)||x.entries.n<2||!rg_unique(t,&x.entries))continue;
        if(++found>1)return false;
        *f=x;
    }
    return found==1;
}
static bool go_ordinal_query(const NrxTokens*q,const char*title,const char*ordinal,unsigned tense,bool human){
    const char*cop=tense==1?"was":"is",*come=tense==1?"came":"comes";
    return rg_qfmt(q,"what %s %s in the %s",cop,ordinal,title)||
       rg_qfmt(q,"what %s the %s in the %s",cop,ordinal,title)||
       rg_qfmt(q,"what %s %s in the %s",come,ordinal,title)||
       (human&&(rg_qfmt(q,"who %s %s in the %s",cop,ordinal,title)||
                rg_qfmt(q,"who %s the %s in the %s",cop,ordinal,title)||
                rg_qfmt(q,"who %s %s in the %s",come,ordinal,title)));
}
static bool go_neighbor_query(const NrxTokens*q,const char*anchor,const char*title,const char*direction,unsigned tense,bool human,bool unique){
    const char*cop=tense==1?"was":"is",*come=tense==1?"came":"comes";
    return rg_qfmt(q,"what %s immediately %s %s in the %s",cop,direction,anchor,title)||
       rg_qfmt(q,"what %s immediately %s %s in the %s",come,direction,anchor,title)||
       (unique&&rg_qfmt(q,"what %s %s %s in the %s",come,direction,anchor,title))||
       (human&&(rg_qfmt(q,"who %s immediately %s %s in the %s",cop,direction,anchor,title)||
                rg_qfmt(q,"who %s immediately %s %s in the %s",come,direction,anchor,title)||
                (unique&&rg_qfmt(q,"who %s %s %s in the %s",come,direction,anchor,title))));
}
static void go_offer(const NrxTokens*t,const GoFrame*f,NrxSpan v,const char*value,ExText proof,NrxPick*r,bool*denied){
    if(f->neg){*denied=true;return;}
    if(value)nrx_accept_value(r,value,proof.a,proof.z);
    else rg_role_value(t,v,proof,r);
}
bool reading_growth_ordinal_scope(const Knowledge*k,const char*b,const char*q){
    if(!k||!b||!q||!rg_query_safe(q)||strlen(b)>65536||
       (!chat_contains(q,"in the order")&&!chat_contains(q,"in the sequence")&&!chat_contains(q,"in the ranking")&&!chat_contains(q,"in the lineup")&&!chat_contains(q,"in the line-up")))return false;
    NrxTokens ask=nrx_tokenize(q,q+strlen(q));if(ask.overflow||ask.n<3)return false;
    ExScan scan={b,b+strlen(b),false,false};ExText s;size_t count=0;
    while(ex_next(&scan,&s)){
        if(++count>1024)return false;
        if(!rg_proof(&scan,s))continue;
        NrxTokens t=nrx_tokenize(s.a,s.z);GoFrame f={0};if(!go_observe(k,&t,&f))continue;
        char*title=rg_copy(&t,f.title);if(!title)return false;
        const char*cop=f.tense==1?"was":"is";bool hit=go_ordinal_query(&ask,title,"last",f.tense,true);
        /* A requested ordinal outside this finite list is still a
           recognized operation, without inventing a missing element. */
        for(size_t j=0;j<RG_LIST_MAX&&!hit;j++)hit=go_ordinal_query(&ask,title,go_ord[j],f.tense,true)||go_ordinal_query(&ask,title,go_num[j],f.tense,true);
        for(size_t j=0;j<f.entries.n&&!hit;j++){
            char*anchor=rg_copy(&t,f.entries.item[j]);if(!anchor){free(title);return false;}
            hit=rg_qfmt(&ask,"what position %s %s in the %s",cop,anchor,title)||
                rg_qfmt(&ask,"which position %s %s in the %s",cop,anchor,title)||
                go_neighbor_query(&ask,anchor,title,"before",f.tense,true,true)||
                go_neighbor_query(&ask,anchor,title,"after",f.tense,true,true);
            free(anchor);
        }
        free(title);if(hit)return true;
    }
    return false;
}
bool reading_growth_ordinal(const Knowledge*k,const char*b,const ReadIndex*i,const char*q,Evidence*out,bool*polar){
    (void)i;if(!k||!b||!q||!out||!polar||out->n||!rg_query_safe(q)||strlen(b)>65536)return true;
    *polar=false;NrxTokens ask=nrx_tokenize(q,q+strlen(q));if(ask.overflow||ask.n<3)return true;
    ExScan scan={b,b+strlen(b),false,false};ExText s;NrxPick pick={0};bool denied=false;size_t count=0;
    while(!pick.conflict&&!pick.failed&&ex_next(&scan,&s)){
        if(++count>1024){pick.conflict=true;break;}
        if(!rg_proof(&scan,s))continue;
        NrxTokens t=nrx_tokenize(s.a,s.z);GoFrame f={0};if(!go_observe(k,&t,&f))continue;
        char*title=rg_copy(&t,f.title);if(!title){pick.failed=true;break;}
        const char*cop=f.tense==1?"was":"is";
        for(size_t j=0;j<f.entries.n&&!pick.conflict&&!pick.failed;j++){
            NrxSpan v=f.entries.item[j];bool human=rg_human_compatible(k,&t,v);
            if(go_ordinal_query(&ask,title,go_ord[j],f.tense,human)||
               go_ordinal_query(&ask,title,go_num[j],f.tense,human)||
               (j+1==f.entries.n&&go_ordinal_query(&ask,title,"last",f.tense,human)))
                go_offer(&t,&f,v,NULL,s,&pick,&denied);
            char*anchor=rg_copy(&t,v);if(!anchor){pick.failed=true;break;}
            if(rg_qfmt(&ask,"what position %s %s in the %s",cop,anchor,title)||
               rg_qfmt(&ask,"which position %s %s in the %s",cop,anchor,title))
                go_offer(&t,&f,v,go_ord[j],s,&pick,&denied);
            if(j+1<f.entries.n&&go_neighbor_query(&ask,anchor,title,"after",f.tense,
                  rg_human_compatible(k,&t,f.entries.item[j+1]),j+2==f.entries.n))
                go_offer(&t,&f,f.entries.item[j+1],NULL,s,&pick,&denied);
            if(j&&go_neighbor_query(&ask,anchor,title,"before",f.tense,
                  rg_human_compatible(k,&t,f.entries.item[j-1]),j==1))
                go_offer(&t,&f,f.entries.item[j-1],NULL,s,&pick,&denied);
            free(anchor);
        }
        free(title);
    }
    if(denied)pick.conflict=true;
    return nrx_finish(&pick,out,"reading-growth-ordinal-v1");
}
