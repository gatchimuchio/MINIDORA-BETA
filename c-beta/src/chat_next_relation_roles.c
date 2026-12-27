/* SPDX-License-Identifier: Apache-2.0 */
#include "chat_next_relation_private.h"

/* Open-domain event role slot completion. Parse the question as a missing
 * participant in an asserted event, match the other participants on their
 * respective grammatical coordinates, and retain the source of the event.
 * In particular a recipient must not be confused with the agent or a place. */
typedef enum {NRR_AGENT,NRR_THEME,NRR_TO,NRR_FROM,NRR_WITH,NRR_BY,NRR_FOR,NRR_AT,NRR_WHEN} NrrRole;
typedef struct{
    char verb[80];NrxSpan actor,theme,recipient;NrrRole gap;unsigned forms;
    bool passive,person,place;
} NrrQuery;
typedef struct{
    NrxSpan agent,theme,recipient,from,with,by,for_,at,when;
    bool passive,ambiguous;
} NrrFrame;
static bool nrr_verb_dative(const char*s){
    return NRX_IS(s,"give","send","mail","hand","lend","offer","award","sell","show","teach","bring","pass","pay","grant","present","promise","deliver","write","read","serve","assign","return","forward","ship","tell","explain","provide");
}
static bool nrr_instrument(const char*s){
    return NRX_IS(s,"cut","carve","saw","slice","chop","write","draw","paint","repair","fix","open","unlock","seal","fasten","lift","move","dig","drill","clean","wash","wipe","measure","weigh","record","photograph","mark","strike","hit","break","crush","mix","stir","scoop","fill","cover","tie","connect");
}
static bool nrr_movement(const char*s){
    return NRX_IS(s,"go","travel","come","move","return","walk","run","fly","drive","ride","sail","depart","arrive","leave","ship","send","deliver","carry","transport","walk","relocate","transfer","bring","take","lead","journey","march","escape","flee","emigrate","immigrate","migrate");
}
static bool nrr_locative(const char*s){
    return nrr_movement(s)||NRX_IS(s,"live","reside","stay","work","sleep","meet","gather","hold","happen","occur","stand","sit","lie","remain","settle","operate","assemble","perform","wait","stop","rest","camp","store","keep","place","put","hide","park","build","study","teach","train","visit","be","land","play","eat","shop","celebrate","find","recover");
}
static bool nrr_timeword(const char*s){
    return isdigit((unsigned char)s[0])||NRX_IS(s,"monday","tuesday","wednesday","thursday","friday","saturday","sunday","morning","afternoon","evening","night","noon","midnight","dawn","sunset","spring","summer","autumn","fall","winter","january","february","march","april","may","june","july","august","september","october","november","december","yesterday","today","tomorrow");
}
static bool nrr_time(const NrxTokens*t,NrxSpan x){
    x=nrx_strip(t,x);
    for(size_t j=x.a;j<x.z;j++)if(nrr_timeword(t->w[j].k))return true;
    return false;
}
static NrrRole nrr_prep_role(const char*s){
    if(NRX_IS(s,"to","into","onto","toward","towards"))return NRR_TO;
    if(!strcmp(s,"from"))return NRR_FROM;
    if(!strcmp(s,"with"))return NRR_WITH;
    if(!strcmp(s,"by"))return NRR_BY;
    if(!strcmp(s,"for"))return NRR_FOR;
    return NRR_AT;
}
static bool nrr_prep_supported(const char*s){return NRX_IS(s,"to","into","onto","towards","toward","from","with","by","for","in","at","on","near","inside","outside","under","behind","over","within","during","after","before","since","until");}
static size_t nrr_findverb(const Knowledge*k,const NrxTokens*t,size_t a,unsigned forms,char out[80]){
    for(size_t j=a+1;j<t->n&&j-a<=16;j++){
        if(nrx_conj(t->w[j].k)||nrx_prep(t->w[j].k))break;
        if(nrx_lemma(k,t,j,forms,out)&&!nrx_det(t->w[j-1].k)&&!t->w[j].name)return j;
    }
    return t->n;
}
static bool nrr_parseq(const Knowledge*k,const NrxTokens*t,NrrQuery*q){
    if(t->overflow||t->n<3||nrx_risky(t))return false;
    size_t a=0;const char*prep=NULL;
    if(nrr_prep_supported(t->w[a].k)){prep=t->w[a].k;a++;}
    bool who=NRX_IS(t->w[a].k,"who","whom"),what=nrx_eq(t,a,"what"),where=nrx_eq(t,a,"where"),when=nrx_eq(t,a,"when");
    if(!who&&!what&&!where&&!when)return false;
    q->person=who;q->place=where;
    a++;
    if(a>=t->n)return false;
    if(what&&prep&&NRX_IS(t->w[a].k,"time","date","year","month","day")){when=true;a++;}
    if(what&&nrx_eq(t,a,"time")&&!prep){when=true;a++;}
    if(a>=t->n)return false;
    if(!prep&&t->n>a+2&&nrr_prep_supported(t->w[t->n-1].k))prep=t->w[t->n-1].k;
    size_t end=t->n;
    if(prep&&t->w[t->n-1].k==prep)end--;
    size_t v=a;
    q->gap=prep?nrr_prep_role(prep):where?NRR_AT:when?NRR_WHEN:NRR_THEME;
    if(when)q->gap=NRR_WHEN;
    if(nrx_do(t->w[a].k)){
        q->forms=nrx_eq(t,a,"did")?LX_PAST:LX_THIRD|LX_BASE;
        v=nrr_findverb(k,t,a+1,LX_BASE,q->verb);
        if(v>=end)return false;
        q->actor=(NrxSpan){a+1,v};
    }else if(nrx_cop(t->w[a].k)){
        q->forms=NRX_IS(t->w[a].k,"was","were")?LX_PAST:LX_THIRD|LX_BASE;
        v=nrr_findverb(k,t,a+1,LX_PART|LX_ING,q->verb);
        if(v>=end||!nrx_match(k,t,v,LX_PART,q->verb))return false;
        q->passive=true;q->theme=(NrxSpan){a+1,v};
        if(!prep&&!where&&!when&&who)q->gap=NRR_AGENT;
    }else {
        if(!who&&!what)return false;
        if(prep||!nrx_lemma(k,t,a,LX_PAST|LX_THIRD|LX_BASE,q->verb))return false;
        v=a;q->forms=nrx_match(k,t,a,LX_PAST,q->verb)?LX_PAST:LX_THIRD|LX_BASE;q->gap=NRR_AGENT;
    }
    if(q->gap==NRR_WITH&&!what)return false;
    if(q->gap==NRR_WITH&&!nrr_instrument(q->verb))return false;
    if(where&&q->gap!=NRR_FROM&&q->gap!=NRR_TO&&q->gap!=NRR_AT)return false;
    if(where&&!nrr_locative(q->verb))return false;
    if(q->gap==NRR_TO&&who&&!nrr_verb_dative(q->verb))return false;
    if(v+1<end){
        if(q->passive)return false;
        size_t split=v+1;
        while(split<end&&!nrx_prep(t->w[split].k)){
            if(nrx_conj(t->w[split].k))return false;
            split++;
        }
        if(split<end){
            if(!nrx_eq(t,split,"to")||!nrr_verb_dative(q->verb))return false;
            q->recipient=(NrxSpan){split+1,end};
            if(q->gap==NRR_THEME){if(split>v+1)return false;}
            else if(q->gap==NRR_AGENT){if(split==v+1)return false;q->theme=(NrxSpan){v+1,split};}
            else return false;
        }else if(q->gap==NRR_THEME&&nrr_verb_dative(q->verb))q->recipient=(NrxSpan){v+1,end};
        else q->theme=(NrxSpan){v+1,end};
    }
    if(q->actor.a&& !nrx_np(t,q->actor))return false;
    if(q->theme.a&& !nrx_np(t,q->theme))return false;
    if(q->recipient.a&& !nrx_np(t,q->recipient))return false;
    if(q->gap==NRR_AGENT&&q->theme.a==q->theme.z)return false;
    return true;
}
static bool nrr_span(NrxSpan s){return s.a<s.z;}
static bool nrr_bind(NrxSpan*dst,NrxSpan x){
    if(nrr_span(*dst))return false;
    *dst=x;return true;
}
static bool nrr_pp(const NrxTokens*t,size_t a,const char*verb,NrrFrame*f){
    for(size_t j=a;j<t->n;){
        if(!nrr_prep_supported(t->w[j].k))return false;
        size_t e=j+1;
        while(e<t->n&&!nrr_prep_supported(t->w[e].k)&&!nrx_conj(t->w[e].k)&&!nrx_gap(t,e,",:;()"))e++;
        NrxSpan x={j+1,e};
        if(!nrx_np(t,x))return false;
        NrrRole r=nrr_prep_role(t->w[j].k);
        NrxSpan*target=NULL;
        if(r==NRR_TO)target=&f->recipient;
        else if(r==NRR_FROM)target=&f->from;
        else if(r==NRR_WITH)target=&f->with;
        else if(r==NRR_FOR)target=&f->for_;
        else if(r==NRR_BY)target=f->passive&&!nrr_time(t,x)?&f->agent:&f->by;
        else if(nrr_time(t,x))target=&f->when;
        else if(nrr_locative(verb))target=&f->at;
        if(target&&!nrr_bind(target,x))return false;
        j=e;
    }
    return true;
}
static bool nrr_parse_event(const Knowledge*k,const NrxTokens*t,const NrrQuery*q,NrrFrame*f){
    if(t->overflow|| t->n<2||nrx_risky(t))return false;
    size_t v=t->n,start=0;
    /* Only one main finite relation; adjuncts must not introduce another
       agent. The surface of a noun is not licensed as a predicate. */
    for(size_t j=1;j<t->n&&j<=16;j++){
        if(nrx_conj(t->w[j].k)||nrx_prep(t->w[j].k))return false;
        if(nrx_cop(t->w[j].k)){
            if(j+1>=t->n||!nrx_match(k,t,j+1,LX_PART,q->verb))return false;
            bool past=NRX_IS(t->w[j].k,"was","were");
            if((past&&!(q->forms&LX_PAST))||(!past&&!(q->forms&(LX_THIRD|LX_BASE))))return false;
            f->passive=true;v=j+1;start=j;break;
        }
        if(!t->w[j].name&&nrx_match(k,t,j,q->forms,q->verb)&&!nrx_det(t->w[j-1].k)){v=start=j;break;}
        if(nrx_finite(k,t,j)&&!nrx_det(t->w[j-1].k))return false;
    }
    if(v>=t->n)return false;
    NrxSpan subject={0,start};
    if(!nrx_np(t,subject))return false;
    if(f->passive)f->theme=subject;else f->agent=subject;
    size_t e=v+1;
    while(e<t->n&&!nrx_prep(t->w[e].k)&&!nrx_conj(t->w[e].k)&&!nrx_gap(t,e,",:;()"))e++;
    if(v+1<e){
        NrxSpan obj={v+1,e};
        if(!nrx_np(t,obj))return false;
        if(f->passive){
            /* Recipient-promoted passive: X was given Y (by Z). */
            if(!nrr_verb_dative(q->verb))return false;
            f->recipient=subject;f->theme=obj;
        }else{
            size_t split=e;
            if(nrr_verb_dative(q->verb)){
                for(size_t j=v+2;j<e;j++){
                    if(nrx_det(t->w[j].k)&&!nrx_det(t->w[j-1].k)){
                        if(j==v+2&&t->w[v+1].name){split=j;break;}
                        if(j>v+2&&nrx_det(t->w[v+1].k)){split=j;break;}
                    }
                }
                if(split==e&&v+3<e&&t->w[v+1].name&&t->w[v+2].name&&nrx_det(t->w[v+3].k))split=v+3;
            }
            if(split<e){
                f->recipient=(NrxSpan){v+1,split};f->theme=(NrxSpan){split,e};
            }else f->theme=obj;
        }
    }
    if(e<t->n&&!nrr_pp(t,e,q->verb,f))return false;
    return true;
}
static bool nrr_theme_match(const Knowledge*k,const NrxTokens*q,NrxSpan a,const NrxTokens*t,NrxSpan b){
    if(nrx_same(q,a,t,b))return true;
    a=nrx_strip(q,a);b=nrx_strip(t,b);
    if(a.z-a.a!=1||b.z-b.a<2||b.z-b.a>5||q->w[a.a].name||!k->lexicon||
       strcmp(q->w[a.a].k,t->w[b.z-1].k))return false;
    for(size_t j=b.a;j+1<b.z;j++){
        LexSenses sense={0};
        if(t->w[j].name||!lexicon_senses(k->lexicon,t->w[j].k,LEX_EN,LEX_ADJ,&sense)||!sense.n||sense.limited)return false;
    }
    return true;
}
static bool nrr_constraints(const Knowledge*k,const NrxTokens*query,const NrrQuery*q,const NrxTokens*t,const NrrFrame*f){
    if(nrr_span(q->actor)&&!nrx_same(query,q->actor,t,f->agent))return false;
    if(nrr_span(q->theme)&&!nrr_theme_match(k,query,q->theme,t,f->theme)){
        if(!q->passive||q->gap==NRR_TO||!nrx_same(query,q->theme,t,f->recipient))return false;
    }
    if(nrr_span(q->recipient)&&!nrx_same(query,q->recipient,t,f->recipient))return false;
    return true;
}
static NrxSpan nrr_answer(const NrrQuery*q,const NrrFrame*f){
    switch(q->gap){
    case NRR_AGENT:return f->agent;
    case NRR_THEME:return f->theme;
    case NRR_TO:return f->recipient;
    case NRR_FROM:return f->from;
    case NRR_WITH:return f->with;
    case NRR_BY:return q->passive?f->agent:f->by;
    case NRR_FOR:return f->for_;
    case NRR_WHEN:return f->when;
    case NRR_AT:return nrr_span(f->at)?f->at:nrr_movement(q->verb)?f->recipient:(NrxSpan){0};
    }return (NrxSpan){0};
}
static bool nrr_person(const Knowledge*k,const NrxTokens*t,NrxSpan s){
    s=nrx_strip(t,s);if(s.a>=s.z)return false;
    const NrxWord*h=t->w+s.z-1;
    LexClassResult c=LEX_UNOBSERVED;
    if(k->lexicon&&lexicon_classify(k->lexicon,h->k,"person",&c,NULL)&&c==LEX_CONFIRMED)return true;
    if(NRX_IS(h->k,"person","people","man","men","woman","women","child","children","boy","girl","friend","mother","father","parent","student","teacher","doctor","nurse","engineer","worker","librarian","manager","courier","messenger","assistant","customer","resident","visitor","neighbor","neighbour","sailor","artist","driver","guard","captain","reporter","technician","mechanic"))return true;
    /* A proper name is a source-local participant. Global senses of
       the same spelling cannot identify that participant as a place. */
    if(t->w[s.a].name)return true;
    return false;
}
bool reading_next_relation_roles(const Knowledge*k,const char*body,const ReadIndex*idx,const char*q,Evidence*out,bool*polar){
    (void)idx;*polar=false;if(!k||!body||!q||out->n||strlen(body)>CHAT_DOCUMENT_MAX)return true;
    NrxTokens query=nrx_tokenize(q,q+strlen(q));NrrQuery request={0};
    if(!nrr_parseq(k,&query,&request))return true;
    /* This module supplements existing generic extraction on explicit
       role-marked queries. It does not invent unobserved people/places. */
    const char*p=body,*a,*z;NrxPick pick={0};
    while(!pick.conflict&&!pick.failed&&nrx_sentence(&p,&a,&z)){
        NrxTokens t=nrx_tokenize(a,z);NrrFrame f={0};
        if(!nrr_parse_event(k,&t,&request,&f)||!nrr_constraints(k,&query,&request,&t,&f))continue;
        NrxSpan answer=nrr_answer(&request,&f);
        if(!nrr_span(answer))continue;
        if(request.person&&!nrr_person(k,&t,answer))continue;
        if(request.place&&(nrr_time(&t,answer)||(!t.w[answer.a].name&&nrr_person(k,&t,answer))))continue;
        if(request.gap==NRR_WITH&&(t.w[answer.a].name||nrr_person(k,&t,answer)))continue;
        if(NRX_IS(t.w[answer.a].k,"he","she","it","they","we","i","you","him","her","them","us","me","there","here"))continue;
        nrx_accept(&pick,&t,answer,a,z);
    }
    return nrx_finish(&pick,out,"reading-role-slots-v1");
}

/* Correct an established candidate only when it is demonstrably the
 * wrong participant coordinate of the same source event. Mere disagreement
 * between two language parsers is not authority to replace a result. */
bool reading_next_role_correction(const Knowledge*k,const char*body,const ReadIndex*idx,const char*q,const Evidence*old,Evidence*out){
    if(!k||!body||!q||!old||!old->n||out->n)return true;
    NrxTokens query=nrx_tokenize(q,q+strlen(q));NrrQuery request={0};
    if(!nrr_parseq(k,&query,&request)||
       (request.gap!=NRR_TO&&request.gap!=NRR_FROM&&request.gap!=NRR_WITH&&request.gap!=NRR_BY&&request.gap!=NRR_FOR))return true;
    Evidence candidate={0};bool polar=false;
    if(!reading_next_relation_roles(k,body,idx,q,&candidate,&polar)){evidence_free(&candidate);return false;}
    if(candidate.n!=1||polar){evidence_free(&candidate);return true;}
    const char*p=body,*a,*z;bool proven=false;
    NrxTokens want=nrx_tokenize(candidate.e[0].value,candidate.e[0].value+strlen(candidate.e[0].value));
    while(!proven&&nrx_sentence(&p,&a,&z)){
        NrxTokens t=nrx_tokenize(a,z);NrrFrame f={0};
        if(!nrr_parse_event(k,&t,&request,&f)||!nrr_constraints(k,&query,&request,&t,&f))continue;
        NrxSpan answer=nrr_answer(&request,&f);
        if(!nrr_span(answer)||!nrx_same(&want,(NrxSpan){0,want.n},&t,answer))continue;
        if(request.gap==NRR_TO&&request.passive&&!nrr_theme_match(k,&query,request.theme,&t,f.theme))continue;
        NrxSpan roles[]={f.agent,f.theme,f.recipient,f.from,f.with,f.by,f.for_,f.at,f.when};
        bool all=true;
        for(size_t j=0;j<old->n;j++){
            const char*s=old->e[j].value;
            if(!s){all=false;break;}
            NrxTokens v=nrx_tokenize(s,s+strlen(s));
            if(nrx_same(&v,(NrxSpan){0,v.n},&t,answer)){all=false;break;}
            bool wrong=false;for(size_t r=0;r<sizeof roles/sizeof*roles;r++)
                if(nrr_span(roles[r])&&nrx_same(&v,(NrxSpan){0,v.n},&t,roles[r]))wrong=true;
            if(!wrong){all=false;break;}
        }
        if(all)proven=true;
    }
    if(proven){*out=candidate;candidate=(Evidence){0};}
    evidence_free(&candidate);return true;
}
