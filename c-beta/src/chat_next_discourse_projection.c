/* SPDX-License-Identifier: Apache-2.0 */
#include "chat_next_discourse.h"

/* 資料内部の語の意味・参照表現を観測する。
 * 定義の文と現実の事実を混合しない。former/latter は直前の明示二項
 * 列だけを指示候補とし、複数列・否定・条件で未確定なら出力しない。 */
typedef enum {NDP_NONE,NDP_REFERENT,NDP_MEANING} NDPMode;
typedef struct {NDPMode mode;NDSpan term,anchor;} NDPRequest;
static NDSpan ndp_unquote(NDSpan s){
    s=nd_trim(s);
    if(s.z-s.a>=2&&((*s.a=='"'&&s.z[-1]=='"')||(*s.a=='\''&&s.z[-1]=='\''))){s.a++;s.z--;return nd_trim(s);}
    if(s.z-s.a>=6&&(!strncmp(s.a,"“",3)&&!strncmp(s.z-3,"”",3))){s.a+=3;s.z-=3;return nd_trim(s);}
    return s;
}
static NDSpan ndp_term(NDSpan s){
    s=nd_trim(s);
    static const char*const head[]={"the word ","the phrase ","the term ","the expression ","the pronoun ","the abbreviation ", "the acronym ",NULL};
    for(size_t i=0;head[i];i++)if(nd_prefix(s,head[i])){s.a+=strlen(head[i]);break;}
    return ndp_unquote(s);
}
static const char*ndp_find(NDSpan s,const char*key){
    size_t n=strlen(key);
    for(const char*p=s.a;(size_t)(s.z-p)>=n;p++){
        if(nd_eq((NDSpan){p,p+n},key))return p;
    }
    return NULL;
}
static NDPRequest ndp_request(const char*q){
    NDPRequest r={0};NDSpan s=nd_question(nd_text(q));
    if(strlen(q)>CHAT_QUERY_MAX)return r;
    /* Source metalinguistic wrappers may not be stripped as ordinary
       event questions. Only these explicit relation roles are supported. */
    const char*const means_head[]={"what is meant by ","what was meant by ","what is the meaning of ","what was the meaning of ",NULL};
    const char*const refs_head[]={"who is referred to by ","what is referred to by ","who was referred to by ","what was referred to by ",NULL};
    for(size_t j=0;means_head[j];j++)if(nd_prefix(s,means_head[j])){
        r.mode=NDP_MEANING;r.term=ndp_term((NDSpan){s.a+strlen(means_head[j]),s.z});return r;
    }
    for(size_t j=0;refs_head[j];j++)if(nd_prefix(s,refs_head[j])){
        r.mode=NDP_REFERENT;r.term=ndp_term((NDSpan){s.a+strlen(refs_head[j]),s.z});return r;
    }
    const char*const intro[]={"what does ","who does ","what did ","who did ",NULL};
    const char*rest=NULL;
    for(size_t j=0;intro[j];j++)if(nd_prefix(s,intro[j])){rest=s.a+strlen(intro[j]);break;}
    if(!rest)return r;
    static const struct{const char*tail;NDPMode mode;} marks[]={
        {" refer to",NDP_REFERENT},{" point to",NDP_REFERENT},{" mean",NDP_MEANING},{" stand for",NDP_MEANING},{" denote",NDP_MEANING}
    };
    for(size_t j=0;j<sizeof marks/sizeof*marks;j++){
        const char*p=ndp_find((NDSpan){rest,s.z},marks[j].tail);
        if(!p)continue;
        const char*z=p+strlen(marks[j].tail);
        NDSpan tail=nd_trim((NDSpan){z,s.z});
        if(tail.a<tail.z){
            const char*const scope[]={"in the sentence ","in the phrase ","in the quotation ","in the line ",NULL};
            bool ok=false;
            for(size_t k=0;scope[k];k++)if(nd_prefix(tail,scope[k])){
                r.anchor=ndp_unquote((NDSpan){tail.a+strlen(scope[k]),tail.z});ok=r.anchor.a<r.anchor.z;break;
            }
            if(!ok&&!(nd_eq(tail,"in the passage")||nd_eq(tail,"in the text")||nd_eq(tail,"in the story")))continue;
        }
        r.mode=marks[j].mode;r.term=ndp_term((NDSpan){rest,p});return r;
    }
    return r;
}
static bool ndp_equal(NDSpan x,NDSpan y){
    NDWord a[ND_WORD_LIMIT],b[ND_WORD_LIMIT];size_t n=nd_words(x,a,ND_WORD_LIMIT),m=nd_words(y,b,ND_WORD_LIMIT);
    return nd_words_equal(a,n,b,m);
}
static bool ndp_risk(NDSpan s){
    NDWord w[ND_WORD_LIMIT];size_t n=nd_words(s,w,ND_WORD_LIMIT);
    if(!n||nd_suffix(s,"?"))return true;
    for(size_t j=0;j<n;j++)if(ND_IS(w[j].key,"if","unless","whether","might","could","would","may","perhaps","possibly",
        "not","never","no","either","neither","or","allegedly","probably","sometimes","claimed","supposed","thought")||
        strstr(w[j].key,"n't"))return true;
    return false;
}
static bool ndp_def(NDSpan s,NDSpan term,NDSpan*value){
    if(ndp_risk(s))return false;
    NDWord w[ND_WORD_LIMIT],key[ND_WORD_LIMIT];size_t n=nd_words(s,w,ND_WORD_LIMIT),m=nd_words(term,key,ND_WORD_LIMIT);
    if(!n||!m||m>15)return false;
    size_t a=0;
    /* The definition can quote its term or explicitly label it. */
    if(n>2&&!strcmp(w[0].key,"the")&&ND_IS(w[1].key,"word","phrase","term","expression","abbreviation","acronym"))a=2;
    if(n>m+a&&nd_words_equal(w+a,m,key,m)){
        size_t p=a+m;
        static const char*const direct[]={"means","denotes","designates","signifies","indicates",NULL};
        if(nd_in(w[p].key,direct))p++;
        else if(p+1<n&&(ND_IS(w[p].key,"refers","referred")&&!strcmp(w[p+1].key,"to")))p+=2;
        else if(p+1<n&&!strcmp(w[p].key,"stands")&&!strcmp(w[p+1].key,"for"))p+=2;
        else if(p+2<n&&ND_IS(w[p].key,"is","was")&&!strcmp(w[p+1].key,"defined")&&!strcmp(w[p+2].key,"as"))p+=3;
        else if(p+2<n&&ND_IS(w[p].key,"is","was")&&!strcmp(w[p+1].key,"short")&&!strcmp(w[p+2].key,"for"))p+=3;
        else return false;
        if(p==n)return false;
        *value=(NDSpan){w[p].s.a,w[n-1].s.z};return true;
    }
    /* "By X, we mean Y" requires the literal term, comma and explicit
       defining predicate. A preceding arbitrary statement is not a
       definition. */
    if(n>=m+4&&!strcmp(w[0].key,"by")&&nd_words_equal(w+1,m,key,m)){
        size_t p=m+1;
        if(!ND_IS(w[p].key,"we","i")||!ND_IS(w[p+1].key,"mean","meant"))return false;
        bool comma=false;
        for(const char*t=w[p-1].s.z;t<w[p].s.a;t++)if(*t==',')comma=true;
        if(!comma)return false;
        p+=2;if(p>=n)return false;
        *value=(NDSpan){w[p].s.a,w[n-1].s.z};return true;
    }
    return false;
}
static bool ndp_aux(const char*s){return ND_IS(s,"is","are","was","were","be","been","being","do","does","did","have","has","had");}
static bool ndp_nominal(const Knowledge*k,const NDWord*w,size_t a,size_t z){
    if(a>=z||z-a>10)return false;
    if(ND_IS(w[z-1].key,"the","a","an","and"))return false;
    for(size_t j=a;j<z;j++){
        if(ndp_aux(w[j].key)||ND_IS(w[j].key,"who","which","that","what","when","where","why","or","and","he","she","it","they","their","his","her","its","former","latter","there","here","both"))return false;
        if(j>a&&ND_IS(w[j].key,"in","on","at","to","from","with","by","for","about"))return false;
        if(!isupper((unsigned char)*w[j].s.a)&&lexical_verb_known(k,w[j].key,LX_PAST|LX_THIRD|LX_ING)){
            LexSenses senses={0};
            if(!k->lexicon||!lexicon_nominal_senses(k->lexicon,w[j].key,LEX_EN,&senses)||!senses.n||senses.limited)return false;
        }
    }
    return true;
}
static bool ndp_finite(const Knowledge*k,const NDWord*w){
    if(ndp_aux(w->key))return true;
    return !isupper((unsigned char)*w->s.a)&&lexical_verb_known(k,w->key,LX_PAST|LX_THIRD);
}
static bool ndp_pair(const Knowledge*k,NDSpan s,NDSpan*one,NDSpan*two){
    if(ndp_risk(s))return false;
    NDWord w[ND_WORD_LIMIT];size_t n=nd_words(s,w,ND_WORD_LIMIT);
    if(n<3||n>36)return false;
    /* Exactly one and, no serial comma or separate coordination. */
    size_t join=n;for(size_t j=0;j<n;j++)if(!strcmp(w[j].key,"and")){if(join<n)return false;join=j;}
    if(join==0||join+1>=n)return false;
    for(const char*p=s.a;p<s.z;p++)if(*p==','||*p==';'||*p=='"'||*p==':')return false;
    size_t a=0,z=n;
    /* Nominal list following copular enumeration, e.g., the options
       were bronze and silver, preserves the list order. */
    size_t cop=n;
    for(size_t j=0;j<join;j++)if(ND_IS(w[j].key,"are","were","is","was")){if(cop<n)return false;cop=j;}
    if(cop<n){
        if(!ndp_nominal(k,w,0,cop))return false;
        a=cop+1;
        if(a<join&&ND_IS(w[a].key,"both","only"))a++;
    }else{
        /* Subject coordination before a finite predicate, or a bare
           coordinated list. The latter is allowed only if both terms
           are capitalized or determiners introduce them. */
        if(ND_IS(w[0].key,"both"))a++;
        for(size_t j=join+2;j<n;j++)if(ndp_finite(k,w+j)){z=j;break;}
        if(z==n&&!(isupper((unsigned char)*w[a].s.a)&&isupper((unsigned char)*w[join+1].s.a))&&
           !(ND_IS(w[a].key,"a","an","the")&&ND_IS(w[join+1].key,"a","an","the")))return false;
    }
    if(!ndp_nominal(k,w,a,join)||!ndp_nominal(k,w,join+1,z))return false;
    *one=(NDSpan){w[a].s.a,w[join-1].s.z};
    *two=(NDSpan){w[join+1].s.a,w[z-1].s.z};
    return !ndp_equal(*one,*two);
}
static bool ndp_pair_ref(const Knowledge*k,NDSpan s,bool latter){
    NDWord w[ND_WORD_LIMIT];size_t n=nd_words(s,w,ND_WORD_LIMIT);
    const char*key=latter?"latter":"former";
    /* Reference as nominal, not "the former president" or another
       attributive modifier. Require following auxiliary/finite context
       or end-of-sentence punctuation. */
    for(size_t j=1;j<n;j++)if(!strcmp(w[j-1].key,"the")&&!strcmp(w[j].key,key)){
        if(j+1==n)return true;
        if(ndp_aux(w[j+1].key)||ndp_finite(k,w+j+1))return true;
        return false;
    }
    return false;
}
bool reading_next_discourse_projection(const Knowledge*k,const char*body,const ReadIndex*idx,const char*q,Evidence*out,bool*polar){
    (void)idx;
    if(!k||!q||!body||!out||!polar||out->n)return true;
    *polar=false;
    NDPRequest r=ndp_request(q);if(r.mode==NDP_NONE||r.term.a>=r.term.z||r.term.z-r.term.a>220||strlen(body)>CHAT_DOCUMENT_MAX)return true;
    NDSpan key=nd_trim(r.term);
    bool former=nd_eq(key,"the former")||nd_eq(key,"former");
    bool latter=nd_eq(key,"the latter")||nd_eq(key,"latter");
    const char*p=body,*end=body+strlen(body);NDSpan prev={0},s,best={0},proof={0};bool conflict=false;
    size_t n=0;
    while(nd_next_sentence(&p,end,&s)){
        if(++n>ND_UNIT_LIMIT){conflict=true;break;}
        NDSpan candidate={0},licensed=s;
        if(r.anchor.a&&!nd_text_contains(s,r.anchor)){prev=s;continue;}
        if(former||latter){
            if(prev.a&&ndp_pair_ref(k,s,latter)){
                NDSpan first={0},second={0};
                if(ndp_pair(k,prev,&first,&second)){candidate=latter?second:first;licensed.a=prev.a;}
            }
        }else ndp_def(s,key,&candidate);
        if(candidate.a&&candidate.a<candidate.z){
            if(best.a&&!ndp_equal(candidate,best)){conflict=true;break;}
            if(!best.a){best=candidate;proof=licensed;}
        }
        prev=s;
    }
    if(conflict||!best.a)return true;
    char*v=nd_slice(best),*d=nd_slice(proof);
    bool ok=v&&d&&evidence_add(out,v,"提示資料の定義・明示順序参照座標",d,"reading-next-discourse-projection-v1");
    free(v);free(d);return ok;
}
