/* SPDX-License-Identifier: Apache-2.0 */
#ifndef MD_EXP_EXTRACT_PRIVATE_H
#define MD_EXP_EXTRACT_PRIVATE_H
#include "chat_next_relation_private.h"

/* Extraction coordinates are byte spans. The new scanner keeps ordinary
 * narration outside paired quotation marks; it never turns quoted speech
 * into asserted world facts. A question mark, unclosed quote, or conditional
 * source segment is not treated as evidence for an ordinary event. */
typedef struct{const char *a,*z;} ExText;
typedef struct{const char *p,*end;bool quoted,bad;} ExScan;
typedef struct{NrxTokens t;const char*a,*z;} ExClause;
typedef enum{EX_AGENT,EX_OBJECT,EX_PREP,EX_PLACE,EX_TIME,EX_MANNER} ExGap;
typedef struct{NrxTokens t;NrxSpan agent,object,type,tail;char verb[80],prep[24],modal[24],particle[24];ExGap gap;unsigned forms;bool passive,perfect,progressive,who,be;} ExQuery;

static inline bool ex_eq(const char*a,const char*b){return !strcmp(a,b);}
static inline bool ex_span(NrxSpan s){return s.a<s.z;}
static inline bool ex_proper(const NrxTokens*t,NrxSpan s){for(size_t j=s.a;j<s.z;j++)if(t->w[j].name&&!nrx_det(t->w[j].k))return true;return false;}
static inline bool ex_pronoun(const char*s){return NRX_IS(s,"i","you","he","she","it","we","they","me","him","her","us","them","mine","yours","hers","ours","theirs","this","that","these","those","there","here");}
static inline bool ex_modal(const char*s){return NRX_IS(s,"can","could","would","will","may","might","must","should","shall");}
static inline bool ex_have(const char*s){return NRX_IS(s,"has","have","had");}
static inline bool ex_adverb(const char*s){size_t n=strlen(s);return NRX_IS(s,"also","already","still","then","just","ever","often","always","sometimes","never","recently","soon","now","again","not","even","finally","together","instead")||(n>3&&!strcmp(s+n-2,"ly"));}
static inline bool ex_particle(const char*s){return NRX_IS(s,"up","down","out","off","away","back","over","around","along","through","apart");}
static inline bool ex_join(const char*s){return NRX_IS(s,"and","but","yet","then","or","nor","because","although","though","while","when","whereas","that","which","who","whom","unless","if","as","so");}
static inline bool ex_risk(const char*s){
    size_t n=strlen(s);return NRX_IS(s,"not","never","no","neither","nor","if","unless","whether","or","perhaps","maybe","possibly","probably","allegedly","supposedly","apparently","hypothetically","pretend","pretends","pretended","imagine","imagines","imagined")||(n>=3&&!strcmp(s+n-3,"n't"));
}
static inline bool ex_unasserted(const char*s){return NRX_IS(s,"said","says","say","told","tell","tells","claimed","claims","claim","thought","thinks","think","believed","believes","believe","hoped","hopes","hope","wanted","wants","want","planned","plans","plan","imagined","expected","expects","expect","asked","asks","ask","wondered","wonders","wonder","seemed","seems","appear","appeared","wished","wishes","wish","reported","reports","report","suggested","suggests","suggest");}
static inline unsigned ex_quote(const char*p,const char*z){if(p>=z)return 0;if(*p=='"')return 1;if(z-p>=3&&(!memcmp(p,"“",3)||!memcmp(p,"”",3)||!memcmp(p,"「",3)||!memcmp(p,"」",3)))return 3;return 0;}
static inline bool ex_boundary(const char*a,const char*p,const char*z){
    if(*p=='\n'||*p==';'||*p=='?'||*p=='!')return true;
    if(*p!='.')return false;
    if(p>a&&p+1<z&&isdigit((unsigned char)p[-1])&&isdigit((unsigned char)p[1]))return false;
    const char*b=p;while(b>a&&isalpha((unsigned char)b[-1]))b--;
    if(p-b<=3&&p>b){char k[8]={0};for(size_t j=0;j<(size_t)(p-b);j++)k[j]=(char)tolower((unsigned char)b[j]);if(NRX_IS(k,"mr","ms","mrs","dr","st","prof","sr","jr","vs")||(p-b==1&&isupper((unsigned char)*b)))return false;}
    return true;
}
static inline bool ex_next(ExScan*s,ExText*x){
    while(s->p<s->end){
        const char*p=s->p;
        if(s->quoted){unsigned q=ex_quote(p,s->end);if(q){s->quoted=false;s->p+=q;}else s->p++;continue;}
        while(p<s->end&&(isspace((unsigned char)*p)||strchr(".,;:?!",*p)))p++;
        if(p>=s->end){s->p=s->end;break;}
        unsigned q=ex_quote(p,s->end);if(q){s->quoted=true;s->p=p+q;continue;}
        const char*a=p;
        for(;p<s->end;p++)if(ex_quote(p,s->end)||ex_boundary(a,p,s->end))break;
        x->a=a;x->z=p;while(x->z>x->a&&isspace((unsigned char)x->z[-1]))x->z--;
        if(p<s->end){q=ex_quote(p,s->end);s->p=p+(q?q:1);if(q)s->quoted=true;}else s->p=p;
        if(p<s->end&&*p=='?')continue;
        if(nrx_span_valid(x->a,x->z))return true;
    }
    return false;
}
static inline int ex_num(const char*s){if(!*s)return 0;for(const char*p=s;*p;p++)if(!isdigit((unsigned char)*p)&&*p!=','&&*p!='.')return 0;return 1;}
static inline bool ex_timeword(const char*s){return ex_num(s)||NRX_IS(s,"monday","tuesday","wednesday","thursday","friday","saturday","sunday","morning","afternoon","evening","night","noon","midnight","dawn","sunrise","sunset","spring","summer","autumn","fall","winter","january","february","march","april","may","june","july","august","september","october","november","december","yesterday","today","tomorrow","week","month","year","decade","century","hours","minutes","seconds","weeks","months","years","days","day","hour","minute","second","o'clock","a.m","p.m","am","pm");}
static inline bool ex_time(const NrxTokens*t,NrxSpan s){for(size_t j=s.a;j<s.z;j++)if(ex_timeword(t->w[j].k))return true;return false;}
static inline bool ex_quantstart(const NrxTokens*t,size_t a,size_t z){return a+1<z&&NRX_IS(t->w[a].k,"about","around","approximately","roughly","nearly","almost","at","over","under")&&(ex_num(t->w[a+1].k)||NRX_IS(t->w[a+1].k,"one","two","three","four","five","six","seven","eight","nine","ten","eleven","twelve","thirteen","fourteen","fifteen","sixteen","seventeen","eighteen","nineteen","twenty","thirty","forty","fifty","sixty","seventy","eighty","ninety","hundred","thousand","million","least","most"));}
static inline bool ex_noun(const Knowledge*k,const NrxTokens*t,NrxSpan s){
    NrxSpan check=s;if(ex_span(s)&&ex_quantstart(t,s.a,s.z))check.a++;
    if(!nrx_np(t,check)||!ex_span(nrx_strip(t,check)))return false;
    if(s.z-s.a==1&&ex_pronoun(t->w[s.a].k))return true;
    for(size_t j=s.a;j<s.z;j++)if(ex_risk(t->w[j].k)||ex_modal(t->w[j].k))return false;
    /* The final word is the head. Determiners and adverbs alone cannot supply a role. */
    const char*z=t->w[s.z-1].k;
    if(nrx_det(z)||ex_adverb(z))return false;
    (void)k;return true;
}
static inline bool ex_np_equal(const NrxTokens*t,NrxSpan a,const NrxTokens*q,NrxSpan b){
    a=nrx_strip(t,a);b=nrx_strip(q,b);if(!ex_span(a)||!ex_span(b)||a.z-a.a!=b.z-b.a)return false;
    for(size_t j=0;j<a.z-a.a;j++){
        const char*x=t->w[a.a+j].k,*y=q->w[b.a+j].k;
        if(ex_eq(x,y))continue;
        if(t->w[a.a+j].name||q->w[b.a+j].name||!lexical_noun_equal(x,y))return false;
    }return true;
}
static inline NrxSpan ex_object(const NrxTokens*t,size_t a,size_t z){
    while(a<z&&ex_adverb(t->w[a].k)&&!ex_quantstart(t,a,z))a++;
    size_t e=a;
    for(;e<z;e++){
        const char*s=t->w[e].k;
        if(ex_quantstart(t,e,z)&&e==a)continue;
        if(ex_join(s)||(nrx_prep(s)&&!ex_eq(s,"of"))||ex_modal(s)||nrx_aux(s)||ex_adverb(s)||NRX_IS(s,"using","yesterday","today","tomorrow","tonight","now")||nrx_gap(t,e,",:;()[]"))break;
    }
    return (NrxSpan){a,e};
}
static inline NrxSpan ex_preposition(const NrxTokens*t,size_t j,size_t z){
    size_t a=j+1,e=a;
    for(;e<z;e++)if(ex_join(t->w[e].k)||(nrx_prep(t->w[e].k)&&!ex_eq(t->w[e].k,"of"))||nrx_gap(t,e,",:;()[]"))break;
    return (NrxSpan){a,e};
}
static inline bool ex_prev_boundary(const NrxTokens*t,size_t a,size_t p){
    if(a&&nrx_gap(t,a,",;:()[]"))return true;
    if(a&&ex_join(t->w[a-1].k)&&a<p)return true;
    return a==0;
}
static inline bool ex_safe_coord(const NrxTokens*t,size_t a,size_t z){
    for(size_t j=a;j<z;j++)if(ex_risk(t->w[j].k))return false;
    for(size_t j=0;j<a;j++)if(NRX_IS(t->w[j].k,"if","unless","whether","pretend","pretends","pretended","imagined"))return false;
    /* No nested claim or desire is promoted to a fact. */
    for(size_t j=0;j<a;j++)if(ex_unasserted(t->w[j].k)&&!(a>1&&NRX_IS(t->w[a-1].k,"and","but","yet")&&nrx_gap(t,a-1,",;")))return false;
    return true;
}
static inline bool ex_type_token(const char*s){return !nrx_aux(s)&&!ex_modal(s)&&!ex_join(s)&&!nrx_prep(s)&&!ex_pronoun(s)&&!nrx_det(s)&&!ex_risk(s);}
static inline bool ex_type_match(const Knowledge*k,const NrxTokens*t,NrxSpan value,const ExQuery*q,const char*body,ExText*proof){
    if(!ex_span(value)||!ex_noun(k,t,value)||ex_pronoun(t->w[value.a].k))return false;
    const char*head=t->w[value.z-1].k;
    if(q->who){if(ex_proper(t,value))return true;LexClassResult r=LEX_UNOBSERVED;ChatBuf p={0};bool ok=k->lexicon&&lexicon_classify(k->lexicon,head,"person",&r,&p);free(p.s);if(ok&&r==LEX_CONFIRMED)return true;return NRX_IS(head,"person","man","woman","boy","girl","student","teacher","worker","doctor","engineer","captain","driver","officer","friend","mother","father","sister","brother","son","daughter","owner","manager","director","author","writer","artist","scientist","actor","actress","leader","president","king","queen","child");}
    if(!ex_span(q->type))return true;
    const char*cls=q->t.w[q->type.z-1].k;
    if(lexical_noun_equal(head,cls)||ex_eq(head,cls))return true;
    if(q->type.z-q->type.a>1)return false;
    LexClassResult r=LEX_UNOBSERVED;ChatBuf p={0};bool ok=k->lexicon&&lexicon_classify(k->lexicon,head,cls,&r,&p);free(p.s);if(ok&&r==LEX_CONFIRMED)return true;
    /* Named members need explicit local classification, not capitalization. */
    ExScan scan={body,body+strlen(body),false,false};ExText x;
    while(ex_next(&scan,&x)){
        NrxTokens s=nrx_tokenize(x.a,x.z);if(s.overflow||!ex_safe_coord(&s,0,s.n))continue;
        for(size_t j=1;j+1<s.n;j++)if(nrx_cop(s.w[j].k)){
            NrxSpan a={0,j},b=ex_object(&s,j+1,s.n);
            if(ex_span(b)&&ex_np_equal(&s,a,t,value)&&lexical_noun_equal(s.w[b.z-1].k,cls)){if(x.a<proof->a)proof->a=x.a;if(x.z>proof->z)proof->z=x.z;return nrx_span_valid(proof->a,proof->z);}
        }
        for(size_t j=1;j<s.n;j++)if(ex_eq(s.w[j].k,"of")&&lexical_noun_equal(s.w[j-1].k,cls)){
            NrxSpan b=ex_object(&s,j+1,s.n);if(ex_span(b)&&ex_np_equal(&s,b,t,value)){if(x.a<proof->a)proof->a=x.a;if(x.z>proof->z)proof->z=x.z;return nrx_span_valid(proof->a,proof->z);}
        }
    }
    return false;
}
static inline bool ex_add_span(NrxPick*p,const NrxTokens*t,NrxSpan v,ExText proof,bool articles){
    if(!ex_span(v)||v.z>t->n)return true;
    if(!articles)v=nrx_strip(t,v);
    if(!ex_span(v))return true;
    char*a=chat_slice(t->w[v.a].a,(size_t)(t->w[v.z-1].z-t->w[v.a].a));if(!a){p->failed=true;return false;}nrx_accept_value(p,a,proof.a,proof.z);free(a);return !p->failed;
}
/* A query may have multiple lexical predicate readings; the provider only
 * commits a common answer if all grounded readings agree. */
#define EX_MAX_QUERY 12
static inline size_t ex_queries(const Knowledge*k,const char*q,ExQuery*out,size_t cap){
    NrxTokens t=nrx_tokenize(q,q+strlen(q));if(t.overflow||t.n<2||t.n>30)return 0;
    const char*w=t.w[0].k;bool who=NRX_IS(w,"who","whom"),obj=NRX_IS(w,"what","which"),where=ex_eq(w,"where"),when=ex_eq(w,"when"),how=ex_eq(w,"how"),why=ex_eq(w,"why");if(!who&&!obj&&!where&&!when&&!how&&!why)return 0;
    for(size_t j=1;j<t.n;j++)if(ex_risk(t.w[j].k))return 0;
    size_t a=1;NrxSpan type={0};
    if(obj&&a<t.n&&!nrx_aux(t.w[a].k)&&!ex_modal(t.w[a].k)){
        if(a+2<t.n&&NRX_IS(t.w[a].k,"kind","type","sort")&&ex_eq(t.w[a+1].k,"of"))a+=2;
        size_t j=a;
        while(j<t.n&&!nrx_aux(t.w[j].k)&&!ex_modal(t.w[j].k)&&!lexical_verb_known(k,t.w[j].k,LX_PAST|LX_THIRD)&&!ex_join(t.w[j].k)&&!nrx_prep(t.w[j].k))j++;
        if(j>a&&j<t.n){type=(NrxSpan){a,j};a=j;}
    }
    if(a>=t.n)return 0;
    bool direct=!nrx_aux(t.w[a].k)&&!ex_modal(t.w[a].k);
    if(direct&&!(who||obj))return 0;
    size_t n=0;
    /* Direct gap: subject omitted. Auxiliary forms may also be subject gap
       ("who has finished", "which train was delayed") or inversion. */
    for(size_t v=direct?a:a+1;v<t.n&&n<cap;v++){
        if(direct&&v!=a)break;
        ExQuery r={0};r.t=t;r.who=who;r.type=type;r.gap=direct?EX_AGENT:(where?EX_PLACE:when?EX_TIME:(how||why)?EX_MANNER:EX_OBJECT);
        const char*aux=t.w[a].k;unsigned f=0;
        if(direct){f=LX_PAST|LX_THIRD|LX_BASE;r.forms=f;}
        else if(nrx_do(aux)){f=LX_BASE;r.forms=ex_eq(aux,"did")?LX_PAST:LX_BASE|LX_THIRD;}
        else if(ex_have(aux)){f=LX_PART;r.forms=f;r.perfect=true;}
        else if(ex_modal(aux)){f=LX_BASE;r.forms=f;strcpy(r.modal,aux);}
        else if(nrx_cop(aux)){
            f=LX_PART|LX_ING;r.forms=f;r.be=true;
        }else continue;
        if(v==a+1&&!direct){
            if(!(who||obj)||nrx_do(aux))continue;
            r.gap=EX_AGENT;
        }else if(!direct){
            r.agent=(NrxSpan){a+1,v};if(!ex_noun(k,&t,r.agent))continue;
        }
        if(!nrx_lemma(k,&t,v,f,r.verb))continue;
        if(r.be){r.progressive=nrx_match(k,&t,v,LX_ING,r.verb);r.passive=nrx_match(k,&t,v,LX_PART,r.verb)&&!r.progressive;if(!r.progressive&&!r.passive)continue;}
        if(r.passive&&r.gap==EX_OBJECT)r.gap=EX_AGENT;
        size_t b=v+1,end=t.n;
        if(b<end&&ex_particle(t.w[b].k)){strncpy(r.particle,t.w[b].k,sizeof r.particle-1);b++;}
        if(end>b&&nrx_prep(t.w[end-1].k)&&(who||obj)){strncpy(r.prep,t.w[end-1].k,sizeof r.prep-1);r.gap=EX_PREP;end--;}
        if(b<end){NrxSpan x=ex_object(&t,b,end);if(ex_span(x)){if(!ex_noun(k,&t,x))continue;r.object=x;}if(x.z<end){if(!nrx_prep(t.w[x.z].k)||!ex_span(ex_preposition(&t,x.z,end)))continue;r.tail=(NrxSpan){x.z,end};}}
        if(r.gap==EX_OBJECT&&ex_span(r.object))continue;
        if(r.gap==EX_PREP&&r.passive&&ex_eq(r.prep,"by"))r.gap=EX_AGENT;
        if(r.gap==EX_AGENT&&r.passive&&ex_span(r.agent)&&ex_span(r.object))continue;
        if(direct||ex_span(r.agent)||r.gap==EX_AGENT)out[n++]=r;
    }
    /* Copular adjunct: "Where was the workshop?" (no action verb). */
    if((where||when||how)&&nrx_cop(t.w[a].k)&&n<cap&&ex_noun(k,&t,(NrxSpan){a+1,t.n})){
        ExQuery r={0};r.t=t;r.agent=(NrxSpan){a+1,t.n};r.be=true;r.forms=ex_eq(t.w[a].k,"was")||ex_eq(t.w[a].k,"were")?LX_PAST:LX_THIRD|LX_BASE;r.gap=where?EX_PLACE:when?EX_TIME:EX_MANNER;strcpy(r.verb,"be");out[n++]=r;
    }
    return n;
}
typedef struct{NrxSpan actor,obj;size_t verb,aux,left,right;} ExMatch;
/* Locate matching predicate and grammatical subject; clause-local roles are
 * never filled by an unrelated prior mention. */
static inline bool ex_match(const Knowledge*k,const ExQuery*q,const NrxTokens*t,size_t v,ExMatch*m){
    if(t->overflow||v==0||v>=t->n||!nrx_match(k,t,v,q->forms,q->verb))return false;
    size_t p=v;
    while(p&&ex_adverb(t->w[p-1].k)&&!ex_eq(t->w[p-1].k,"not"))p--;
    size_t aux=p;
    if(q->passive||q->progressive){if(!p||!nrx_cop(t->w[p-1].k))return false;aux=--p;}
    else if(q->perfect){if(!p||!ex_have(t->w[p-1].k))return false;aux=--p;}
    else if(*q->modal){if(!p||!ex_eq(t->w[p-1].k,q->modal))return false;aux=--p;}
    else if(p&&nrx_aux(t->w[p-1].k)&&!ex_eq(q->verb,"be"))return false;
    else if(p&&ex_modal(t->w[p-1].k))return false;
    while(p&&ex_adverb(t->w[p-1].k)&&!ex_eq(t->w[p-1].k,"not"))p--;
    if(!p)return false;
    size_t l=p-1;
    while(l&&!ex_prev_boundary(t,l,p))l--;
    NrxSpan actor={l,p};while(actor.a<actor.z&&ex_adverb(t->w[actor.a].k))actor.a++;
    if(!ex_noun(k,t,actor))return false;
    size_t z=t->n;for(size_t j=v+1;j<z;j++)if(ex_join(t->w[j].k)||nrx_gap(t,j,",;:()[]")){z=j;break;}
    if(!ex_safe_coord(t,l,z))return false;
    /* A preceding finite non-coordinate predicate denotes embedding, not
       another asserted main predicate. */
    for(size_t j=actor.a;j<actor.z;j++)if(j>actor.a&&nrx_finite(k,t,j)&&!t->w[j].name&&!nrx_det(t->w[j-1].k))return false;
    size_t b=v+1;
    if(b<z&&ex_particle(t->w[b].k)){if(!*q->particle||!ex_eq(q->particle,t->w[b].k))return false;b++;}else if(*q->particle)return false;
    NrxSpan obj=ex_object(t,b,z);
    if(ex_span(obj)&&!ex_noun(k,t,obj))return false;
    if(q->gap==EX_AGENT&&q->passive&&ex_span(q->agent)&&!ex_np_equal(t,actor,&q->t,q->agent))return false;
    if(q->gap!=EX_AGENT&&ex_span(q->agent)&&!ex_np_equal(t,actor,&q->t,q->agent))return false;
    if(ex_span(q->object)&&(!ex_span(obj)||!ex_np_equal(t,obj,&q->t,q->object)))return false;
    if(ex_span(q->tail)){
        bool found=false;for(size_t j=v+1;j<z;j++)if(ex_eq(t->w[j].k,q->t.w[q->tail.a].k)){NrxSpan x=ex_preposition(t,j,z);if(ex_np_equal(t,x,&q->t,(NrxSpan){q->tail.a+1,q->tail.z}))found=true;}
        if(!found)return false;
    }
    *m=(ExMatch){actor,obj,v,aux,l,z};return true;
}
#endif
