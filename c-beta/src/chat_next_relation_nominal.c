/* SPDX-License-Identifier: Apache-2.0 */
#include "chat_next_relation_private.h"

/* Explicit naming, expansion, material, portrayal and affiliation slots.
 * These relations are not unrestricted identity edges: a title cannot be
 * substituted for an object, and a material cannot become its owner. */
typedef enum{NN_NAME,NN_ABBREVIATION,NN_MATERIAL,NN_NAMESAKE,NN_PORTRAYAL,NN_AFFILIATION,NN_SYMBOL} NnnRelation;
typedef struct{NnnRelation rel;NrxSpan anchor;bool reverse,historical;} NnnRequest;
typedef struct{NnnRelation relation;const char*pattern;bool cop;} NnnPattern;
static const NnnPattern nnn_patterns[]={
    {NN_NAME,"called",true},{NN_NAME,"named",true},{NN_NAME,"nicknamed",true},
    {NN_NAME,"known as",true},{NN_NAME,"also known as",true},{NN_NAME,"referred to as",true},
    {NN_NAME,"goes by",false},{NN_NAME,"go by",false},{NN_NAME,"was named",false},
    {NN_ABBREVIATION,"stands for",false},{NN_ABBREVIATION,"stand for",false},
    {NN_ABBREVIATION,"short for",true},{NN_ABBREVIATION,"an abbreviation for",true},
    {NN_ABBREVIATION,"an acronym for",true},
    {NN_MATERIAL,"made of",true},{NN_MATERIAL,"made from",true},{NN_MATERIAL,"composed of",true},
    {NN_MATERIAL,"consists of",false},{NN_MATERIAL,"consist of",false},{NN_MATERIAL,"consisted of",false},
    {NN_MATERIAL,"constructed from",true},{NN_MATERIAL,"formed from",true},
    {NN_MATERIAL,"manufactured from",true},{NN_MATERIAL,"built from",true},
    {NN_NAMESAKE,"named after",true},{NN_NAMESAKE,"named for",true},
    {NN_PORTRAYAL,"played",false},{NN_PORTRAYAL,"plays",false},{NN_PORTRAYAL,"play",false},
    {NN_PORTRAYAL,"portrayed",false},{NN_PORTRAYAL,"portrays",false},{NN_PORTRAYAL,"portray",false},
    {NN_PORTRAYAL,"starred as",false},{NN_PORTRAYAL,"stars as",false},{NN_PORTRAYAL,"star as",false},
    {NN_PORTRAYAL,"appeared as",false},{NN_PORTRAYAL,"appears as",false},{NN_PORTRAYAL,"appear as",false},
    {NN_AFFILIATION,"a member of",true},{NN_AFFILIATION,"part of",true},
    {NN_SYMBOL,"represents",false},{NN_SYMBOL,"represent",false},{NN_SYMBOL,"represented",false},
    {NN_SYMBOL,"symbolizes",false},{NN_SYMBOL,"symbolize",false},{NN_SYMBOL,"symbolized",false}
};
static size_t nnn_phrase(const NrxTokens*t,size_t a,const char*s){
    size_t j=a;while(*s&&j<t->n){
        const char*z=strchr(s,' ');if(!z)z=s+strlen(s);
        size_t n=(size_t)(z-s);
        if(strlen(t->w[j].k)!=n||strncmp(t->w[j].k,s,n))return 0;
        j++;s=*z?z+1:z;
    }
    return *s?0:j-a;
}
static bool nnn_parse(const NrxTokens*t,NnnRequest*q){
    if(t->overflow||t->n<3||nrx_risky(t)||!NRX_IS(t->w[0].k,"what","who","whom","which"))return false;
    size_t n=t->n;
    if(nrx_cop(t->w[1].k)){
        q->historical=NRX_IS(t->w[1].k,"was","were");
        static const struct{const char*s;NnnRelation r;bool reverse;} forms[]={
            {"the acronym for",NN_ABBREVIATION,true},{"the abbreviation for",NN_ABBREVIATION,true},
            {"the full form of",NN_ABBREVIATION,false},{"the expanded form of",NN_ABBREVIATION,false},
            {"the expansion of",NN_ABBREVIATION,false},{"the nickname of",NN_NAME,false},
            {"the name of",NN_NAME,false},{"the other name for",NN_NAME,false},
            {"the actor who played",NN_PORTRAYAL,true}
        };
        for(size_t i=0;i<sizeof forms/sizeof forms[0];i++){
            size_t m=nnn_phrase(t,2,forms[i].s);
            if(m&&2+m<n){q->rel=forms[i].r;q->reverse=forms[i].reverse;q->anchor=(NrxSpan){2+m,n};return nrx_np(t,q->anchor);}
        }
        for(size_t j=2;j<n;j++){
            for(size_t p=0;p<sizeof nnn_patterns/sizeof nnn_patterns[0];p++){
                const NnnPattern*x=nnn_patterns+p;size_t m=nnn_phrase(t,j,x->pattern);
                if(!x->cop||!m||j+m!=n||j==2)continue;
                q->rel=x->relation;q->anchor=(NrxSpan){2,j};return nrx_np(t,q->anchor);
            }
        }
        if(nnn_phrase(t,2,"played by")||nnn_phrase(t,2,"portrayed by")){
            q->rel=NN_PORTRAYAL;q->anchor=(NrxSpan){4,n};return nrx_np(t,q->anchor);
        }
    }else if(nrx_do(t->w[1].k)){
        q->historical=nrx_eq(t,1,"did");
        for(size_t j=3;j<n;j++){
            if(nrx_eq(t,j,"mean")&&j+1==n){q->rel=NN_ABBREVIATION;q->anchor=(NrxSpan){2,j};return nrx_np(t,q->anchor);}
            for(size_t p=0;p<sizeof nnn_patterns/sizeof nnn_patterns[0];p++){
                const NnnPattern*x=nnn_patterns+p;size_t m=nnn_phrase(t,j,x->pattern);
                if(x->cop||!m||j+m!=n)continue;
                q->rel=x->relation;q->anchor=(NrxSpan){2,j};return nrx_np(t,q->anchor);
            }
        }
    }else{
        if(nnn_phrase(t,1,"played")||nnn_phrase(t,1,"portrayed")||nnn_phrase(t,1,"plays")||nnn_phrase(t,1,"portrays")){
            q->rel=NN_PORTRAYAL;q->reverse=true;q->historical=NRX_IS(t->w[1].k,"played","portrayed");q->anchor=(NrxSpan){2,n};return nrx_np(t,q->anchor);
        }
    }
    return false;
}
static bool nnn_initials(const NrxTokens*t,NrxSpan full,NrxSpan abbr){
    if(abbr.z-abbr.a!=1||full.z-full.a<2||full.z-full.a>16)return false;
    const NrxWord*w=&t->w[abbr.a];char initials[24]={0};size_t n=0;
    for(const char*p=w->a;p<w->z;p++)if(!isupper((unsigned char)*p)&&!isdigit((unsigned char)*p))return false;
    for(size_t j=full.a;j<full.z;j++){
        if(NRX_IS(t->w[j].k,"of","for","and","the","a","an","in","to","on"))continue;
        if(n+1>=sizeof initials)return false;
        initials[n++]=(char)tolower((unsigned char)*t->w[j].a);
    }
    if(!strcmp(initials,w->k))return true;
    n=0;memset(initials,0,sizeof initials);
    for(size_t j=full.a;j<full.z;j++){
        if(n+1>=sizeof initials)return false;
        initials[n++]=(char)tolower((unsigned char)*t->w[j].a);
    }
    return !strcmp(initials,w->k);
}
static void nnn_emit(const NrxTokens*q,const NnnRequest*r,const NrxTokens*t,NrxSpan actor,NrxSpan value,const char*a,const char*z,NrxPick*out){
    NrxSpan key=r->reverse?value:actor,answer=r->reverse?actor:value;
    if(!nrx_same(q,r->anchor,t,key)||!nrx_np(t,answer))return;
    if(NRX_IS(t->w[answer.a].k,"he","she","it","they","we","i","you","him","her","them","us","me","here","there"))return;
    if(r->rel==NN_NAME&&NRX_IS(t->w[answer.a].k,"home","inside","outside","back","away","out","in","up","down","again")&&!t->w[answer.a].name)return;
    nrx_accept(out,t,answer,a,z);
}
static size_t nnn_end(const NrxTokens*t,size_t a){
    size_t e=a;
    for(;e<t->n;e++){
        if(e>a&&(nrx_gap(t,e,",;:()")||nrx_conj(t->w[e].k)||NRX_IS(t->w[e].k,"in","at","during","before","after","when","where","by")))break;
    }
    return e;
}
static void nnn_parenthetical(const NrxTokens*q,const NnnRequest*r,const NrxTokens*t,const char*a,const char*z,NrxPick*out){
    if(r->rel!=NN_ABBREVIATION)return;
    for(size_t j=1;j<t->n;j++){
        if(!nrx_gap(t,j,"("))continue;
        size_t end=j+1;
        while(end<t->n&&!nrx_gap(t,end,")"))end++;
        bool closed=end<t->n;
        if(!closed){for(const char*p=t->w[end-1].z;p<z;p++)if(*p==')')closed=true;}
        if(!closed)continue;
        for(size_t start=0;start<j&&j-start<=16;start++){
            NrxSpan lhs={start,j},rhs={j,end};
            if(!nrx_np(t,lhs)||!nrx_np(t,rhs))continue;
            if(nnn_initials(t,lhs,rhs))nnn_emit(q,r,t,rhs,lhs,a,z,out);
            if(nnn_initials(t,rhs,lhs))nnn_emit(q,r,t,lhs,rhs,a,z,out);
        }
    }
}
static void nnn_explicit(const Knowledge*k,const NrxTokens*q,const NnnRequest*r,const NrxTokens*t,const char*a,const char*z,NrxPick*out){
    for(size_t j=1;j+1<t->n&&j<=16;j++){
        bool has_cop=nrx_cop(t->w[j].k);size_t v=j+(has_cop?1:0);
        if(v>=t->n)continue;
        if(has_cop&&!r->historical&&NRX_IS(t->w[j].k,"was","were")&&r->rel!=NN_NAMESAKE&&r->rel!=NN_ABBREVIATION)return;
        bool appos=nrx_gap(t,j,",(");
        for(size_t p=0;p<sizeof nnn_patterns/sizeof nnn_patterns[0];p++){
            const NnnPattern*x=nnn_patterns+p;
            if(r->rel!=x->relation||(x->cop!=has_cop&&!(x->cop&&appos)))continue;
            size_t m=nnn_phrase(t,v,x->pattern);
            if(!m||v+m>=t->n)continue;
            if(r->rel==NN_NAME&&NRX_IS(t->w[v+m].k,"after","for","by"))continue;
            NrxSpan lhs={0,j},rhs={v+m,nnn_end(t,v+m)};
            if(!nrx_np(t,lhs))continue;
            if(rhs.z< t->n&&r->rel==NN_MATERIAL&&nrx_eq(t,rhs.z,"and"))continue;
            if(r->rel==NN_PORTRAYAL){
                /* Ordinary play of a sport/instrument is not acting. Only
                 * an explicit person/character slot (proper name) licenses
                 * "portrayal", plus the unambiguous starred-as expression. */
                if(!t->w[rhs.a].name&&!strcmp(x->pattern,"played"))continue;
                if(!t->w[rhs.a].name&&NRX_IS(x->pattern,"plays","play"))continue;
            }
            nnn_emit(q,r,t,lhs,rhs,a,z,out);
        }
        if(has_cop&&r->rel==NN_PORTRAYAL&&(nnn_phrase(t,v,"played by")||nnn_phrase(t,v,"portrayed by"))){
            NrxSpan role={0,j},actor={v+2,nnn_end(t,v+2)};
            nnn_emit(q,r,t,actor,role,a,z,out);
        }
        if(!appos&&nrx_finite(k,t,j)&&!nrx_det(t->w[j-1].k))break;
    }
}
bool reading_next_relation_nominal(const Knowledge*k,const char*body,const ReadIndex*idx,const char*q,Evidence*out,bool*polar){
    (void)idx;*polar=false;
    if(!k||!body||!q||out->n||strlen(body)>CHAT_DOCUMENT_MAX)return true;
    NrxTokens query=nrx_tokenize(q,q+strlen(q));NnnRequest request={0};
    if(!nnn_parse(&query,&request))return true;
    const char*p=body,*a,*z;NrxPick pick={0};
    while(!pick.conflict&&!pick.failed&&nrx_sentence(&p,&a,&z)){
        NrxTokens t=nrx_tokenize(a,z);
        if(t.overflow||nrx_risky(&t))continue;
        nnn_explicit(k,&query,&request,&t,a,z,&pick);
        nnn_parenthetical(&query,&request,&t,a,z,&pick);
    }
    return nrx_finish(&pick,out,"reading-nominal-role-expansion-v1");
}
