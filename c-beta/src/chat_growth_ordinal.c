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
        size_t val=j+1;bool neg=false;
        if(tense){
            neg=nrx_eq(t,val,"not");if(neg)val++;
        }else if(NRX_IS(t->w[j].k,"consists","consisted")&&nrx_eq(t,val,"of")){
            tense=nrx_eq(t,j,"consisted")?1:2;val++;
        }else if(NRX_IS(t->w[j].k,"does","did")&&j+3<t->n&&
                 nrx_eq(t,j+1,"not")&&nrx_eq(t,j+2,"consist")&&nrx_eq(t,j+3,"of")){
            tense=nrx_eq(t,j,"did")?1:2;neg=true;val=j+4;
        }else continue;
        if(j>a+1&&(!NRX_IS(t->w[a+1].k,"of","for")||!rg_np(k,t,(NrxSpan){a+2,j})))continue;
        GoFrame x={.title={a,j},.tense=tense,.neg=neg};
        if(!rg_text_safe_at(t,true,val))continue;
        if(!rg_list(k,t,val,t->n,true,&x.entries)||x.entries.n<2||!rg_unique(t,&x.entries))continue;
        if(++found>1)return false;
        *f=x;
    }
    return found==1;
}
static void go_typed_wh(NrxTokens*q){
    if(q->n<4||!NRX_IS(q->w[0].k,"which","what")||
       !NRX_IS(q->w[1].k,"entry","item","element"))return;
    strcpy(q->w[0].k,"what");
    q->w[0].z=q->w[1].z;
    memmove(q->w+1,q->w+2,(q->n-2)*sizeof q->w[0]);
    q->n--;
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
/* Reverse rank is an ordinal measured from the explicit terminal
 * boundary, not a temporal offset. Keep out-of-range queries in scope. */
static bool go_reverse_rank_query(const NrxTokens*q,const char*title,
                                  size_t rank,unsigned tense,bool human){
    if(rank==0||rank>RG_LIST_MAX)return false;
    const char*cop=tense==1?"was":"is",*come=tense==1?"came":"comes";
    const char*forms[]={go_ord[rank-1],go_num[rank-1]};
    const char*subjects[]={"what","who"};
    const char*directions[]={"from last","to last","from the end"};
    for(size_t h=0;h<(human?2u:1u);h++) {
        for(size_t f=0;f<2;f++)for(size_t d=0;d<3;d++)
            if(rg_qfmt(q,"%s %s %s %s in the %s",subjects[h],cop,forms[f],directions[d],title)||
               rg_qfmt(q,"%s %s the %s %s in the %s",subjects[h],cop,forms[f],directions[d],title)||
               rg_qfmt(q,"%s %s %s %s in the %s",subjects[h],come,forms[f],directions[d],title))return true;
        if(rank==2&&(rg_qfmt(q,"%s %s penultimate in the %s",subjects[h],cop,title)||
                     rg_qfmt(q,"%s %s the penultimate in the %s",subjects[h],cop,title)))return true;
    }
    return false;
}
static bool go_neighbor_query(const NrxTokens*q,const char*anchor,const char*title,const char*direction,unsigned tense,bool human,bool unique){
    const char*cop=tense==1?"was":"is",*come=tense==1?"came":"comes";
    const char*const adjacent[]={"directly","right"};
    const char*subjects[]={"what","who"};
    const char*verb=!strcmp(direction,"before")?
        (tense==1?"preceded":"precedes"):(tense==1?"followed":"follows");
    for(size_t h=0;h<(human?2u:1u);h++){
        if(rg_qfmt(q,"%s immediately %s %s in the %s",subjects[h],verb,anchor,title)||
           rg_qfmt(q,"%s %s immediately %s in the %s",subjects[h],verb,anchor,title))return true;
        for(size_t a=0;a<2;a++)
            if(rg_qfmt(q,"%s %s %s %s in the %s",subjects[h],adjacent[a],verb,anchor,title)||
               rg_qfmt(q,"%s %s %s %s %s in the %s",subjects[h],cop,adjacent[a],direction,anchor,title)||
               rg_qfmt(q,"%s %s %s %s %s in the %s",subjects[h],come,adjacent[a],direction,anchor,title))return true;
    }
    return rg_qfmt(q,"what %s immediately %s %s in the %s",cop,direction,anchor,title)||
       rg_qfmt(q,"what %s immediately %s %s in the %s",come,direction,anchor,title)||
       (unique&&rg_qfmt(q,"what %s %s %s in the %s",come,direction,anchor,title))||
       (human&&(rg_qfmt(q,"who %s immediately %s %s in the %s",cop,direction,anchor,title)||
                rg_qfmt(q,"who %s immediately %s %s in the %s",come,direction,anchor,title)||
                (unique&&rg_qfmt(q,"who %s %s %s in the %s",come,direction,anchor,title))));
}
/* Explicit rank comparison is over the named order only; it does not
 * assert chronological events, or any ordering of unlisted entities. */
static bool go_compare_query(const NrxTokens*q,const char*left,const char*right,
                             const char*title,unsigned tense,bool*before,bool*adjacent,bool*negated){
    const char*cop=tense==1?"was":"is",*aux=tense==1?"did":"does";
    *adjacent=false;*negated=false;
    /* Transitive lexical relations use the same ordered coordinates as
     * before/after; they do not mean immediate adjacency by default. */
    const char*const verbs[]={"precede","follow"};
    for(size_t v=0;v<2;v++)for(size_t a=0;a<2;a++)for(size_t n=0;n<2;n++){
        if(rg_qfmt(q,"%s %s%s %s%s %s in the %s",aux,left,n?" not":"",
                   verbs[v],a?" immediately":"",right,title)||
           (a&&rg_qfmt(q,"%s %s%s immediately %s %s in the %s",aux,left,n?" not":"",
                       verbs[v],right,title))){
            *before=v==0;*adjacent=a!=0;*negated=n!=0;return true;
        }
    }
    /* Directly preceding/following is an adjacent rank relation.
     * The same modifier can follow the verb without changing scope. */
    for(size_t v=0;v<2;v++)for(size_t n=0;n<2;n++){
        if(rg_qfmt(q,"%s %s%s directly %s %s in the %s",aux,left,n?" not":"",verbs[v],right,title)||
           rg_qfmt(q,"%s %s%s %s directly %s in the %s",aux,left,n?" not":"",verbs[v],right,title)){
            *before=v==0;*adjacent=true;*negated=n!=0;return true;
        }
    }
    /* Explicit adjacency and comparative rank paraphrases are scoped
     * by the same named ordering, never by unstated temporal intervals. */
    const char*const modifiers[]={"directly","right"};
    const char*const relation[]={"before","after"};
    const char*const relative[]={"earlier than","later than","ahead of","behind"};
    for(size_t n=0;n<2;n++){
        const char*notword=n?" not":"";
        for(size_t a=0;a<2;a++)for(size_t d=0;d<2;d++)
            if(rg_qfmt(q,"%s %s%s %s %s %s in the %s",cop,left,notword,modifiers[a],relation[d],right,title)||
               rg_qfmt(q,"%s %s%s come %s %s %s in the %s",aux,left,notword,modifiers[a],relation[d],right,title)){
                *before=d==0;*adjacent=true;*negated=n!=0;return true;
            }
        for(size_t d=0;d<4;d++)
            if(rg_qfmt(q,"%s %s%s %s %s in the %s",cop,left,notword,relative[d],right,title)){
                *before=d==0||d==2;*adjacent=false;*negated=n!=0;return true;
            }
    }
    /* Negation applies to the requested relation, not to the list. */
    const char*const sides[]={"before","after"};
    for(size_t j=0;j<2;j++)for(size_t a=0;a<2;a++){
        const char*adverb=a?" immediately":"";
        if(rg_qfmt(q,"%s %s not%s %s %s in the %s",cop,left,adverb,sides[j],right,title)||
           rg_qfmt(q,"%s %s not come%s %s %s in the %s",aux,left,adverb,sides[j],right,title)){
            *before=j==0;*adjacent=a!=0;*negated=true;return true;
        }
    }
    if(rg_qfmt(q,"%s %s immediately before %s in the %s",cop,left,right,title)||
       rg_qfmt(q,"%s %s come immediately before %s in the %s",aux,left,right,title)){
        *before=true;*adjacent=true;return true;
    }
    if(rg_qfmt(q,"%s %s immediately after %s in the %s",cop,left,right,title)||
       rg_qfmt(q,"%s %s come immediately after %s in the %s",aux,left,right,title)){
        *before=false;*adjacent=true;return true;
    }
    if(rg_qfmt(q,"%s %s before %s in the %s",cop,left,right,title)||
       rg_qfmt(q,"%s %s come before %s in the %s",aux,left,right,title)){
        *before=true;return true;
    }
    if(rg_qfmt(q,"%s %s after %s in the %s",cop,left,right,title)||
       rg_qfmt(q,"%s %s come after %s in the %s",aux,left,right,title)){
        *before=false;return true;
    }
    return false;
}
static bool go_between_query(const NrxTokens*q,const char*left,const char*right,const char*title,unsigned tense){
    const char*cop=tense==1?"were":"are";
    /* Count only the strictly intervening elements; the existential
       paraphrase does not turn this into an inclusive interval. */
    const char*const units[]={"entries","items"};
    for(size_t u=0;u<2;u++)
        if(rg_qfmt(q,"how many %s %s between %s and %s in the %s",units[u],cop,left,right,title)||
           rg_qfmt(q,"how many %s %s there between %s and %s in the %s",units[u],cop,left,right,title)||
           rg_qfmt(q,"how many %s %s %s and %s in the %s",units[u],
                   tense==1?"separated":"separate",left,right,title))return true;
    return false;
}
/* Distinguish distance in ranks from cardinality of an inclusive
 * forward interval. Neither implies distance in time or space. */
static bool go_distance_query(const NrxTokens*q,const char*left,const char*right,const char*title,unsigned tense){
    const char*cop=tense==1?"were":"are";
    return rg_qfmt(q,"how many positions apart %s %s and %s in the %s",cop,left,right,title)||
           rg_qfmt(q,"how many places apart %s %s and %s in the %s",cop,left,right,title);
}
static bool go_inclusive_query(const NrxTokens*q,const char*left,const char*right,const char*title,unsigned tense){
    const char*cop=tense==1?"were":"are";
    return rg_qfmt(q,"how many entries %s there from %s through %s in the %s",cop,left,right,title)||
           rg_qfmt(q,"how many items %s there from %s through %s in the %s",cop,left,right,title);
}
/* Count only the entries strictly on the requested side of a known anchor. */
static bool go_side_count_query(const NrxTokens*q,const char*anchor,const char*title,unsigned tense,bool*before){
    const char*cop=tense==1?"were":"are";
    const char*const units[]={"entries","items"};
    const char*const sides[]={"before","after"};
    for(size_t i=0;i<2;i++)for(size_t j=0;j<2;j++)
        if(rg_qfmt(q,"how many %s %s %s %s in the %s",units[i],cop,sides[j],anchor,title)||
           rg_qfmt(q,"how many %s %s there %s %s in the %s",units[i],cop,sides[j],anchor,title)){
            *before=j==0;return true;
        }
    return false;
}
/* A relative offset is a displacement in the stated collection, not
 * an elapsed time. Recognition includes out-of-range offsets so a
 * generic reader cannot silently turn them into adjacency. */
static bool go_offset_query(const NrxTokens*q,const char*anchor,const char*title,
                            unsigned tense,size_t distance,bool before,bool human){
    static const char*const words[]={"zero","one","two","three","four","five","six","seven",
        "eight","nine","ten","eleven","twelve","thirteen","fourteen","fifteen","sixteen"};
    if(distance==0||distance>RG_LIST_MAX)return false;
    char number[24];int n=snprintf(number,sizeof number,"%zu",distance);
    if(n<0||(size_t)n>=sizeof number)return false;
    const char*forms[]={number,words[distance]};
    const char*subjects[]={"what","who"};
    const char*units[]={distance==1?"position":"positions",distance==1?"entry":"entries",
                         distance==1?"place":"places"};
    const char*cop=tense==1?"was":"is",*come=tense==1?"came":"comes",
              *direction=before?"before":"after";
    for(size_t f=0;f<2;f++)for(size_t h=0;h<(human?2u:1u);h++)for(size_t u=0;u<3;u++){
        if(rg_qfmt(q,"%s %s %s %s %s %s in the %s",subjects[h],cop,forms[f],units[u],direction,anchor,title)||
           rg_qfmt(q,"%s %s %s %s %s %s in the %s",subjects[h],come,forms[f],units[u],direction,anchor,title))return true;
    }
    return false;
}
/* A rank proposition tests the named element against a stated rank.
 * Explicit negation changes the proposition, not the ordering itself. */
static unsigned go_rank_query(const NrxTokens*q,const char*anchor,const char*title,
                              const char*rank,unsigned tense){
    const char*cop=tense==1?"was":"is";
    if(rg_qfmt(q,"%s %s %s in the %s",cop,anchor,rank,title)||
       rg_qfmt(q,"%s %s the %s in the %s",cop,anchor,rank,title))return 1;
    if(rg_qfmt(q,"%s %s not %s in the %s",cop,anchor,rank,title)||
       rg_qfmt(q,"%s %s not the %s in the %s",cop,anchor,rank,title))return 2;
    return 0;
}
/* A reverse-rank proposition binds the anchor, terminal boundary
 * and polarity. It is not the same coordinate as a forward rank. */
static unsigned go_reverse_rank_proposition(const NrxTokens*q,const char*anchor,
                                            const char*title,size_t rank,unsigned tense){
    if(!rank||rank>RG_LIST_MAX)return 0;
    if(rank==2){
        unsigned form=go_rank_query(q,anchor,title,"penultimate",tense);
        if(form)return form;
    }
    const char*forms[]={go_ord[rank-1],go_num[rank-1]};
    const char*directions[]={"from last","to last","from the end"};
    for(size_t f=0;f<2;f++)for(size_t d=0;d<3;d++){
        char phrase[80];int n=snprintf(phrase,sizeof phrase,"%s %s",forms[f],directions[d]);
        if(n<0||(size_t)n>=sizeof phrase)continue;
        unsigned form=go_rank_query(q,anchor,title,phrase,tense);
        if(form)return form;
    }
    return 0;
}
static bool go_position_query(const NrxTokens*q,const char*anchor,const char*title,unsigned tense){
    const char*cop=tense==1?"was":"is";
    return rg_qfmt(q,"what position %s %s in the %s",cop,anchor,title)||
           rg_qfmt(q,"what rank %s %s in the %s",cop,anchor,title)||
           rg_qfmt(q,"which rank %s %s in the %s",cop,anchor,title)||
           rg_qfmt(q,"which position %s %s in the %s",cop,anchor,title)||
           rg_qfmt(q,"what %s the position of %s in the %s",cop,anchor,title)||
           rg_qfmt(q,"what %s the rank of %s in the %s",cop,anchor,title)||
           rg_qfmt(q,"what position %s %s occupy in the %s",tense==1?"did":"does",anchor,title)||
           rg_qfmt(q,"which position %s %s occupy in the %s",tense==1?"did":"does",anchor,title)||
           rg_qfmt(q,"what rank %s %s hold in the %s",tense==1?"did":"does",anchor,title);
}
/* Rank from the terminal boundary is a separate coordinate. */
static bool go_reverse_position_query(const NrxTokens*q,const char*anchor,const char*title,unsigned tense){
    const char*cop=tense==1?"was":"is";
    return rg_qfmt(q,"what position from the end %s %s in the %s",cop,anchor,title)||
           rg_qfmt(q,"which position from the end %s %s in the %s",cop,anchor,title)||
           rg_qfmt(q,"what %s the rank of %s from the end in the %s",cop,anchor,title);
}
static bool go_count_query(const NrxTokens*q,const char*title,unsigned tense){
    const char*cop=tense==1?"were":"are";
    const char*const units[]={"entries","items","elements"};
    for(size_t j=0;j<3;j++)
        if(rg_qfmt(q,"how many %s %s in the %s",units[j],cop,title)||
           rg_qfmt(q,"how many %s %s there in the %s",units[j],cop,title))return true;
    return false;
}
/* Quantified cardinality is a proposition about the complete named
 * collection. Parse the observed numeric operand; do not enumerate
 * answers or infer a quantity from an unbound list. */
typedef enum { GO_CARD_NONE, GO_CARD_EQ, GO_CARD_GE, GO_CARD_LE, GO_CARD_GT, GO_CARD_LT } GoCard;
static bool go_card_number(const char*s,size_t*out){
    static const char*const words[]={"zero","one","two","three","four","five","six",
        "seven","eight","nine","ten","eleven","twelve","thirteen","fourteen",
        "fifteen","sixteen","seventeen","eighteen","nineteen","twenty"};
    for(size_t j=0;j<sizeof words/sizeof *words;j++)
        if(!strcmp(s,words[j])){*out=j;return true;}
    if(!*s)return false;
    size_t n=0;
    for(const unsigned char*p=(const unsigned char*)s;*p;p++){
        if(*p<'0'||*p>'9')return false;
        /* Every value above the list capacity has the same comparison
         * result. Saturation also prevents numeric overflow. */
        if(n<=RG_LIST_MAX)n=n*10u+(size_t)(*p-'0');
        if(n>RG_LIST_MAX)n=RG_LIST_MAX+1u;
    }
    *out=n;return true;
}
static GoCard go_cardinality_query(const NrxTokens*q,const char*title,unsigned tense,size_t*out){
    const char*cop=tense==1?"were":"are";
    const char*units[]={"entries","items","elements"};
    static const struct {const char*modifier;size_t words;GoCard op;} forms[]={
        {"",0,GO_CARD_EQ},{"exactly ",1,GO_CARD_EQ},
        {"at least ",2,GO_CARD_GE},{"at most ",2,GO_CARD_LE},
        {"more than ",2,GO_CARD_GT},{"fewer than ",2,GO_CARD_LT},
        {"no fewer than ",3,GO_CARD_GE},{"no more than ",3,GO_CARD_LE}
    };
    for(size_t f=0;f<sizeof forms/sizeof *forms;f++){
        size_t p=2+forms[f].words,n=0;
        if(p>=q->n||!go_card_number(q->w[p].k,&n))continue;
        for(size_t u=0;u<sizeof units/sizeof *units;u++){
            if(rg_qfmt(q,"%s there %s%s %s in the %s",cop,forms[f].modifier,q->w[p].k,units[u],title)){
                *out=n;return forms[f].op;
            }
        }
    }
    return GO_CARD_NONE;
}
static bool go_cardinality_truth(GoCard op,size_t actual,size_t requested){
    switch(op){
        case GO_CARD_EQ:return actual==requested;
        case GO_CARD_GE:return actual>=requested;
        case GO_CARD_LE:return actual<=requested;
        case GO_CARD_GT:return actual>requested;
        case GO_CARD_LT:return actual<requested;
        default:return false;
    }
}
/* A closed, explicitly named ordered enumeration also establishes
 * membership of a definite entity. Never interpret an indefinite
 * description or an arbitrary unbound role as a missing member. */
/* A rank complement is not part of the subject's identity. A bare
 * membership question requires a proper name or definite nominal, not
 * an arbitrary nominal-shaped subject plus predicate. */
static bool go_member_np(const Knowledge*k,const NrxTokens*q,NrxSpan s){
    if(!rg_np(k,q,s))return false;
    if(!nrx_eq(q,s.a,"the")){
        for(size_t j=s.a;j<s.z;j++)if(!q->w[j].name)return false;
    }
    const char*last=q->w[s.z-1].k;
    if(NRX_IS(last,"last","penultimate","end","included","listed"))return false;
    for(size_t j=0;j<RG_LIST_MAX;j++)
        if(!strcmp(last,go_ord[j])||!strcmp(last,go_num[j]))return false;
    return true;
}
static bool go_membership_query(const Knowledge*k,const NrxTokens*q,const char*title,
                                unsigned tense,NrxSpan*entity,bool*neg){
    if(q->n<5||(!q->w[1].name&&!nrx_eq(q,1,"the")))return false;
    for(size_t z=2;z+2<q->n;z++){
        NrxSpan span={1,z};
        if(!go_member_np(k,q,span))continue;
        const char*cop=tense==1?(rg_plural(q,span)?"were":"was"):
                                (rg_plural(q,span)?"are":"is");
        if(!nrx_eq(q,0,cop))continue;
        char*name=rg_copy(q,span);
        if(!name)return false;
        bool yes=rg_qfmt(q,"%s %s in the %s",cop,name,title)||
                 rg_qfmt(q,"%s %s included in the %s",cop,name,title)||
                 rg_qfmt(q,"%s %s listed in the %s",cop,name,title);
        bool no=rg_qfmt(q,"%s %s not in the %s",cop,name,title)||
                rg_qfmt(q,"%s %s not included in the %s",cop,name,title)||
                rg_qfmt(q,"%s %s not listed in the %s",cop,name,title);
        free(name);
        if(yes||no){*entity=span;*neg=no;return true;}
    }
    return false;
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
    go_typed_wh(&ask);
    ExScan scan={b,b+strlen(b),false,false};ExText s;size_t count=0;
    while(ex_next(&scan,&s)){
        if(++count>1024)return false;
        if(!rg_proof(&scan,s))continue;
        NrxTokens t=nrx_tokenize(s.a,s.z);GoFrame f={0};if(!go_observe(k,&t,&f))continue;
        char*title=rg_copy(&t,f.title);if(!title)return false;
        size_t requested=0;
        NrxSpan member={0,0};bool neg_member=false;
        bool hit=go_membership_query(k,&ask,title,f.tense,&member,&neg_member)||go_ordinal_query(&ask,title,"last",f.tense,true)||go_count_query(&ask,title,f.tense)||
            go_cardinality_query(&ask,title,f.tense,&requested)!=GO_CARD_NONE;
        /* A requested ordinal outside this finite list is still a
           recognized operation, without inventing a missing element. */
        for(size_t j=0;j<RG_LIST_MAX&&!hit;j++)hit=go_ordinal_query(&ask,title,go_ord[j],f.tense,true)||go_ordinal_query(&ask,title,go_num[j],f.tense,true);
        for(size_t rank=1;rank<=RG_LIST_MAX&&!hit;rank++)
            hit=go_reverse_rank_query(&ask,title,rank,f.tense,true);
        for(size_t j=0;j<f.entries.n&&!hit;j++){
            char*anchor=rg_copy(&t,f.entries.item[j]);if(!anchor){free(title);return false;}
            bool side_before=false;
            hit=go_side_count_query(&ask,anchor,title,f.tense,&side_before)||
                go_position_query(&ask,anchor,title,f.tense)||
                go_reverse_position_query(&ask,anchor,title,f.tense)||
                go_distance_query(&ask,anchor,anchor,title,f.tense)||
                go_between_query(&ask,anchor,anchor,title,f.tense)||
                go_inclusive_query(&ask,anchor,anchor,title,f.tense)||
                go_neighbor_query(&ask,anchor,title,"before",f.tense,true,true)||
                go_neighbor_query(&ask,anchor,title,"after",f.tense,true,true);
            bool self_before=false,self_adjacent=false,self_negated=false;
            if(!hit)hit=go_compare_query(&ask,anchor,anchor,title,f.tense,&self_before,&self_adjacent,&self_negated);
            if(!hit)hit=go_rank_query(&ask,anchor,title,"last",f.tense)!=0;
            for(size_t rank=0;rank<RG_LIST_MAX&&!hit;rank++)
                hit=go_rank_query(&ask,anchor,title,go_ord[rank],f.tense)!=0||
                    go_rank_query(&ask,anchor,title,go_num[rank],f.tense)!=0||
                    go_reverse_rank_proposition(&ask,anchor,title,rank+1,f.tense)!=0;
            if(!hit)for(size_t d=1;d<=RG_LIST_MAX&&!hit;d++)
                hit=go_offset_query(&ask,anchor,title,f.tense,d,true,true)||
                    go_offset_query(&ask,anchor,title,f.tense,d,false,true);
            for(size_t k2=0;k2<f.entries.n&&!hit;k2++)if(j!=k2){
                char*other=rg_copy(&t,f.entries.item[k2]);bool before=false,adjacent=false,negated=false;
                if(!other){free(anchor);free(title);return false;}
                hit=go_compare_query(&ask,anchor,other,title,f.tense,&before,&adjacent,&negated)||
                    go_between_query(&ask,anchor,other,title,f.tense)||
                    go_distance_query(&ask,anchor,other,title,f.tense)||
                    go_inclusive_query(&ask,anchor,other,title,f.tense);
                free(other);
            }
            free(anchor);
        }
        free(title);if(hit)return true;
    }
    return false;
}
bool reading_growth_ordinal(const Knowledge*k,const char*b,const ReadIndex*i,const char*q,Evidence*out,bool*polar){
    (void)i;if(!k||!b||!q||!out||!polar||out->n||!rg_query_safe(q)||strlen(b)>65536)return true;
    *polar=false;NrxTokens ask=nrx_tokenize(q,q+strlen(q));if(ask.overflow||ask.n<3)return true;
    go_typed_wh(&ask);
    ExScan scan={b,b+strlen(b),false,false};ExText s;NrxPick pick={0};bool denied=false,vote=false;size_t count=0;
    while(!pick.conflict&&!pick.failed&&ex_next(&scan,&s)){
        if(++count>1024){pick.conflict=true;break;}
        if(!rg_proof(&scan,s))continue;
        NrxTokens t=nrx_tokenize(s.a,s.z);GoFrame f={0};if(!go_observe(k,&t,&f))continue;
        char*title=rg_copy(&t,f.title);if(!title){pick.failed=true;break;}
        for(size_t rank=1;rank<=RG_LIST_MAX&&!pick.conflict&&!pick.failed;rank++){
            bool valid=rank<=f.entries.n;
            NrxSpan target=f.entries.item[valid?f.entries.n-rank:0];
            bool human=valid&&rg_human_compatible(k,&t,target);
            /* A shorter competing list cannot corroborate an element
             * at a forward rank it does not contain. */
            if(!valid&&(go_ordinal_query(&ask,title,go_ord[rank-1],f.tense,true)||
                        go_ordinal_query(&ask,title,go_num[rank-1],f.tense,true)))denied=true;
            if(go_reverse_rank_query(&ask,title,rank,f.tense,valid?human:true)){
                if(valid)go_offer(&t,&f,target,NULL,s,&pick,&denied);
                else denied=true;
            }
        }
        NrxSpan member={0,0};bool neg_member=false;
        if(go_membership_query(k,&ask,title,f.tense,&member,&neg_member)){
            bool present=false;
            for(size_t j=0;j<f.entries.n;j++)
                if(rg_same(&ask,member,&t,f.entries.item[j]))present=true;
            go_offer(&t,&f,f.entries.item[0],present!=neg_member?"一致":"反証",s,&pick,&denied);
            vote=true;
        }
        size_t requested=0;
        GoCard card=go_cardinality_query(&ask,title,f.tense,&requested);
        if(card!=GO_CARD_NONE){
            bool truth=go_cardinality_truth(card,f.entries.n,requested);
            go_offer(&t,&f,f.entries.item[0],truth?"一致":"反証",s,&pick,&denied);
            vote=true;
        }
        if(go_count_query(&ask,title,f.tense)){
            char number[24];int n=snprintf(number,sizeof number,"%zu",f.entries.n);
            if(n<0||(size_t)n>=sizeof number)pick.failed=true;
            else go_offer(&t,&f,f.entries.item[0],number,s,&pick,&denied);
        }
        for(size_t j=0;j<f.entries.n&&!pick.conflict&&!pick.failed;j++){
            NrxSpan v=f.entries.item[j];bool human=rg_human_compatible(k,&t,v);
            if(go_ordinal_query(&ask,title,go_ord[j],f.tense,human)||
               go_ordinal_query(&ask,title,go_num[j],f.tense,human)||
               (j+1==f.entries.n&&go_ordinal_query(&ask,title,"last",f.tense,human)))
                go_offer(&t,&f,v,NULL,s,&pick,&denied);
            char*anchor=rg_copy(&t,v);if(!anchor){pick.failed=true;break;}
            bool side_before=false;
            if(go_side_count_query(&ask,anchor,title,f.tense,&side_before)){
                size_t side_count=side_before?j:f.entries.n-j-1;
                char number[24];int n=snprintf(number,sizeof number,"%zu",side_count);
                if(n<0||(size_t)n>=sizeof number)pick.failed=true;
                else go_offer(&t,&f,v,number,s,&pick,&denied);
            }
            if(go_position_query(&ask,anchor,title,f.tense))
                go_offer(&t,&f,v,go_ord[j],s,&pick,&denied);
            if(go_reverse_position_query(&ask,anchor,title,f.tense))
                go_offer(&t,&f,v,go_ord[f.entries.n-j-1],s,&pick,&denied);
            /* The inclusive interval of one known element is one; its
             * displacement from itself is zero. */
            if(go_distance_query(&ask,anchor,anchor,title,f.tense)||
               go_between_query(&ask,anchor,anchor,title,f.tense))
                go_offer(&t,&f,v,"0",s,&pick,&denied);
            if(go_inclusive_query(&ask,anchor,anchor,title,f.tense))
                go_offer(&t,&f,v,"1",s,&pick,&denied);
            /* Strict order and strict adjacency are irreflexive. */
            bool self_before=false,self_adjacent=false,self_negated=false;
            if(go_compare_query(&ask,anchor,anchor,title,f.tense,&self_before,&self_adjacent,&self_negated)){
                go_offer(&t,&f,v,self_negated?"一致":"反証",s,&pick,&denied);vote=true;
            }
            for(size_t rank=0;rank<RG_LIST_MAX&&!pick.conflict&&!pick.failed;rank++){
                unsigned form=go_rank_query(&ask,anchor,title,go_ord[rank],f.tense);
                if(!form)form=go_rank_query(&ask,anchor,title,go_num[rank],f.tense);
                if(form){
                    bool truth=(j==rank)==(form==1);
                    go_offer(&t,&f,v,truth?"一致":"反証",s,&pick,&denied);vote=true;
                }
                unsigned reverse=go_reverse_rank_proposition(&ask,anchor,title,rank+1,f.tense);
                if(reverse){
                    bool truth=(f.entries.n-j==rank+1)==(reverse==1);
                    go_offer(&t,&f,v,truth?"一致":"反証",s,&pick,&denied);vote=true;
                }
            }
            unsigned last=go_rank_query(&ask,anchor,title,"last",f.tense);
            if(last){
                bool truth=(j+1==f.entries.n)==(last==1);
                go_offer(&t,&f,v,truth?"一致":"反証",s,&pick,&denied);vote=true;
            }
            if(j+1<f.entries.n&&go_neighbor_query(&ask,anchor,title,"after",f.tense,
                  rg_human_compatible(k,&t,f.entries.item[j+1]),j+2==f.entries.n))
                go_offer(&t,&f,f.entries.item[j+1],NULL,s,&pick,&denied);
            if(j&&go_neighbor_query(&ask,anchor,title,"before",f.tense,
                  rg_human_compatible(k,&t,f.entries.item[j-1]),j==1))
                go_offer(&t,&f,f.entries.item[j-1],NULL,s,&pick,&denied);
            for(size_t d=1;d<=RG_LIST_MAX&&!pick.conflict&&!pick.failed;d++){
                for(size_t side=0;side<2;side++){
                    bool before=side==0,valid=before?d<=j:d<f.entries.n-j;
                    size_t target=valid?(before?j-d:j+d):0;
                    bool person=valid&&rg_human_compatible(k,&t,f.entries.item[target]);
                    if(go_offset_query(&ask,anchor,title,f.tense,d,before,person)){
                        if(valid)go_offer(&t,&f,f.entries.item[target],NULL,s,&pick,&denied);
                        else denied=true;
                    }
                }
            }
            for(size_t k2=0;k2<f.entries.n&&!pick.conflict&&!pick.failed;k2++)if(j!=k2){
                char*other=rg_copy(&t,f.entries.item[k2]);bool before=false,adjacent=false,negated=false;
                if(!other){pick.failed=true;break;}
                if(go_between_query(&ask,anchor,other,title,f.tense)){
                    size_t between=(j<k2?k2-j:j-k2)-1;
                    char number[24];int n=snprintf(number,sizeof number,"%zu",between);
                    if(n<0||(size_t)n>=sizeof number)pick.failed=true;
                    else go_offer(&t,&f,v,number,s,&pick,&denied);
                }
                bool distance=go_distance_query(&ask,anchor,other,title,f.tense);
                bool inclusive=go_inclusive_query(&ask,anchor,other,title,f.tense);
                if(distance||inclusive){
                    if(inclusive&&j>k2)denied=true;
                    else{
                        size_t amount=(j<k2?k2-j:j-k2)+(inclusive?1u:0u);
                        char number[24];int n=snprintf(number,sizeof number,"%zu",amount);
                        if(n<0||(size_t)n>=sizeof number)pick.failed=true;
                        else go_offer(&t,&f,v,number,s,&pick,&denied);
                    }
                }
                if(go_compare_query(&ask,anchor,other,title,f.tense,&before,&adjacent,&negated)){
                    bool truth=(before?(adjacent?j+1==k2:j<k2):(adjacent?k2+1==j:j>k2))!=negated;
                    go_offer(&t,&f,v,truth?"一致":"反証",s,&pick,&denied);
                    vote=true;
                }
                free(other);
            }
            free(anchor);
        }
        free(title);
    }
    if(denied)pick.conflict=true;
    bool ok=nrx_finish(&pick,out,"reading-growth-ordinal-v1");
    if(ok&&out->n)*polar=vote;
    return ok;
}
