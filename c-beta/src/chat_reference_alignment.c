/* SPDX-License-Identifier: Apache-2.0 */
#include "chat_internal.h"

/* Independent source/question reference alignment. Resolve candidate
 * participants through grammatical roles and explicit type observations,
 * then submit the resulting proposition to the existing polar provider.
 * The latter is responsible for tense, negation, scope and polarity.
 * Original text including antecedents remains the evidence document. */
#define RA_W 96u
#define RA_S 512u
#define RA_M 12u
typedef struct{const char*a,*z;} RaSpan;
typedef struct{RaSpan s;char key[80];bool cap;} RaWord;
typedef struct{RaWord w[RA_W];size_t n;} RaText;
enum{RA_PERSON=1,RA_THING=2,RA_MALE=4,RA_FEMALE=8,RA_PLURAL=16,RA_PLACE=32,RA_TIME=64};
enum{RA_SUB=1,RA_OBJ=2,RA_REC=3,RA_LOC=4,RA_ATTR=5};
typedef struct{RaSpan raw,name,proof;unsigned type,role;} RaMention;
typedef struct{RaText t;RaMention m[RA_M];size_t n;RaSpan proof,source;char lemma[80];size_t pred;bool cop,valid;} RaClause;
typedef struct{RaText t;RaMention m[RA_M];size_t n;RaSpan source;char lemma[80];bool cop,valid;} RaQuestion;
typedef struct{RaSpan s;unsigned type;} RaHistory;
static bool ra_empty(RaSpan s){return !s.a||!s.z||s.a>=s.z;}
static bool ra_eq(const RaWord*w,const char*s){return !strcmp(w->key,s);}
static bool ra_in(const RaWord*w,const char*const*v){for(;*v;v++)if(ra_eq(w,*v))return true;return false;}
#define RA_IS(w,...) ra_in(w,(const char*const[]){__VA_ARGS__,NULL})
static bool ra_char(unsigned char c){return isalnum(c)||c>=128;}
static RaText ra_text(RaSpan s){
    RaText t={0};if(ra_empty(s))return t;const char*p=s.a;
    while(p<s.z&&t.n<RA_W){while(p<s.z&&!ra_char((unsigned char)*p))p++;if(p==s.z)break;
        RaWord*w=t.w+t.n++;w->s.a=p;w->cap=isupper((unsigned char)*p)!=0;size_t n=0;
        while(p<s.z&&(ra_char((unsigned char)*p)||((*p=='-'||*p=='\'')&&p+1<s.z&&ra_char((unsigned char)p[1])))){if(n+1<sizeof w->key)w->key[n++]=(char)tolower((unsigned char)*p);p++;}
        w->key[n]=0;w->s.z=p;
    }return t;
}
static RaSpan ra_part(const RaText*t,size_t a,size_t z){return a<z&&z<=t->n?(RaSpan){t->w[a].s.a,t->w[z-1].s.z}:(RaSpan){0};}
static RaSpan ra_union(RaSpan a,RaSpan b){if(ra_empty(a))return b;if(ra_empty(b))return a;return(RaSpan){a.a<b.a?a.a:b.a,a.z>b.z?a.z:b.z};}
static bool ra_det(const RaWord*w){return RA_IS(w,"the","a","an","some","any","each","every","all","both");}
static bool ra_aux(const RaWord*w){return RA_IS(w,"is","are","am","was","were","be","been","being","do","does","did","have","has","had","will","would","could","can","may","might","must","should","isn't","aren't","wasn't","weren't","didn't","doesn't","don't","hasn't","haven't","hadn't","can't","couldn't","won't","wouldn't","shouldn't");}
static bool ra_be(const RaWord*w){return RA_IS(w,"is","are","am","was","were","isn't","aren't","wasn't","weren't");}
static bool ra_do(const RaWord*w){return RA_IS(w,"did","does","do","didn't","doesn't","don't");}
static bool ra_prep(const RaWord*w){return RA_IS(w,"in","on","at","to","from","with","by","for","about","of","into","onto","inside","outside","over","under","near","before","after","during","through","without","around","since");}
static bool ra_join(const RaWord*w){return RA_IS(w,"and","or","but","because","if","unless","when","while","where","whether","that","who","which","although","though","then","so");}
static bool ra_adverb(const RaWord*w){return RA_IS(w,"not","never","already","again","really","very","also","still","just","now","later","earlier","then","always","often","usually","sometimes","only","previously","finally","yesterday","today","tomorrow");}
static bool ra_time(const RaWord*w){return RA_IS(w,"monday","tuesday","wednesday","thursday","friday","saturday","sunday","morning","afternoon","night","evening","today","tomorrow","yesterday","january","february","march","april","may","june","july","august","september","october","november","december")||isdigit((unsigned char)w->key[0]);}
static unsigned ra_ref(const RaWord*w){
    if(RA_IS(w,"he","him","his","himself"))return RA_PERSON|RA_MALE;
    if(RA_IS(w,"she","her","hers","herself"))return RA_PERSON|RA_FEMALE;
    if(RA_IS(w,"it","its","itself","this","that"))return RA_THING;
    if(RA_IS(w,"they","them","their","theirs","themselves","these","those"))return RA_PLURAL;
    return 0;
}
static bool ra_poss(const RaWord*w){return RA_IS(w,"his","her","its","their");}
static unsigned ra_type(const Knowledge*k,RaSpan s,unsigned role){
    RaText t=ra_text(s);size_t a=0;while(a<t.n&&ra_det(t.w+a))a++;
    if(a>=t.n)return 0;
    const RaWord*w=t.w;unsigned u=0;
    if(t.n-a==1&&ra_ref(w+a))return ra_ref(w+a);
    if(ra_time(w+a))return RA_TIME;
    if(lexical_nominal_plural(w[t.n-1].key)&&!w[t.n-1].cap)u|=RA_PLURAL;
    for(size_t j=a;j<t.n;j++)if(ra_eq(w+j,"and"))u|=RA_PLURAL;
    const RaWord*h=w+t.n-1;
    if(RA_IS(h,"man","boy","father","son","brother","husband","uncle","grandfather","king","prince","gentleman")||RA_IS(w+a,"mr","sir"))u|=RA_PERSON|RA_MALE;
    if(RA_IS(h,"woman","girl","mother","daughter","sister","wife","aunt","grandmother","queen","princess","lady")||RA_IS(w+a,"mrs","ms","miss"))u|=RA_PERSON|RA_FEMALE;
    if(role==RA_LOC)u|=RA_THING|RA_PLACE;
    else if(!(u&RA_PERSON)&&k->lexicon){
        LexSenses x={0};if(lexicon_narrow(k->lexicon,h->key,"person",&x)&&x.n){
            u|=RA_PERSON;LexClassResult cls=LEX_UNOBSERVED;
            if(!lexicon_classify(k->lexicon,h->key,"person",&cls,NULL)||cls!=LEX_CONFIRMED)u|=RA_THING;
        }
    }
    /* Names imply a possible person in a participant role, not a sex.
       Obvious place/time roles are not persons merely because capitalized. */
    if(w[a].cap&&role!=RA_LOC)u|=RA_PERSON;
    if(!(u&RA_PERSON))u|=RA_THING;
    return u;
}
static bool ra_match_type(unsigned ref,unsigned type){
    if(!ref)return true;
    if(ref&RA_PLURAL)return (type&RA_PLURAL)!=0;
    if(type&RA_PLURAL)return false;
    if(ref&RA_PERSON){
        if(!(type&RA_PERSON)||type&RA_PLACE||type&RA_TIME)return false;
        if((ref&RA_MALE)&&(type&RA_FEMALE)&&!(type&RA_MALE))return false;
        if((ref&RA_FEMALE)&&(type&RA_MALE)&&!(type&RA_FEMALE))return false;
        return true;
    }
    return (type&RA_THING)&&!(type&RA_TIME);
}
static bool ra_same(RaSpan a,RaSpan b){
    if(ra_empty(a)||ra_empty(b))return ra_empty(a)&&ra_empty(b);
    RaText x=ra_text(a),y=ra_text(b);size_t i=0,j=0;while(i<x.n&&ra_det(x.w+i))i++;while(j<y.n&&ra_det(y.w+j))j++;
    if(x.n-i!=y.n-j||i==x.n)return false;
    while(i<x.n&&j<y.n)if(strcmp(x.w[i++].key,y.w[j++].key))return false;
    return true;
}
static bool ra_verb(const Knowledge*k,const RaWord*w,unsigned forms,char out[80]){
    if(w->cap||ra_aux(w)||ra_prep(w)||ra_join(w)||ra_adverb(w)||ra_ref(w))return false;
    LexVerbs v={0};LexVerb x={0};if(!lexical_verbs(k,w->key,&v)||v.limited||!lexical_select(&v,forms,NULL,&x)||!x.known)return false;
    snprintf(out,80,"%s",x.lemma);return true;
}
static bool ra_nominal(const RaText*t,size_t a,size_t z){
    if(a>=z||z-a>10||ra_det(t->w+z-1))return false;
    for(size_t i=a;i<z;i++)if(ra_aux(t->w+i)||ra_adverb(t->w+i)||(ra_prep(t->w+i)&&!ra_eq(t->w+i,"of"))||(ra_join(t->w+i)&&!ra_eq(t->w+i,"and")))return false;
    return true;
}
static bool ra_add(const Knowledge*k,const RaText*t,RaMention*m,size_t*n,size_t a,size_t z,unsigned role,RaSpan proof){
    if(*n>=RA_M||!ra_nominal(t,a,z))return false;
    RaSpan s=ra_part(t,a,z);m[(*n)++]=(RaMention){s,s,proof,ra_type(k,s,role),role};return true;
}
static bool ra_dative(const char*lemma){static const char*const a[]={"give","send","hand","lend","offer","show","tell","teach","bring","pay","pass","write","read","buy","make",NULL};for(size_t i=0;a[i];i++)if(!strcmp(lemma,a[i]))return true;return false;}
static bool ra_location(const RaWord*w){return RA_IS(w,"in","on","at","inside","outside","near","under","over","into","onto","from");}
static bool ra_roles(const Knowledge*k,const RaText*t,RaMention*m,size_t*n,size_t a,size_t z,const char*lemma,bool cop,RaSpan proof){
    while(a<z&&ra_adverb(t->w+a))a++;
    if(a>=z)return true;
    size_t b=a;while(b<z&&!ra_prep(t->w+b)&&!ra_join(t->w+b)&&!ra_adverb(t->w+b))b++;
    if(b>a){
        size_t split=b;
        if(!cop&&ra_dative(lemma))for(size_t j=a+1;j<b;j++)if(ra_det(t->w+j)){split=j;break;}
        if(split<b){
            if(!ra_add(k,t,m,n,a,split,RA_REC,proof)||!ra_add(k,t,m,n,split,b,RA_OBJ,proof))return false;
        }else if(!ra_add(k,t,m,n,a,b,cop?RA_ATTR:RA_OBJ,proof))return false;
    }
    for(size_t j=b;j<z;){
        if(ra_join(t->w+j))return false; /* one finite proposition only */
        if(ra_adverb(t->w+j)){j++;continue;}
        if(!ra_prep(t->w+j))return false;
        size_t end=j+1;while(end<z&&!ra_prep(t->w+end)&&!ra_join(t->w+end)&&!ra_adverb(t->w+end))end++;
        if(end==j+1)return false;
        unsigned role=ra_location(t->w+j)?RA_LOC:RA_REC;
        if(ra_eq(t->w+j,"to")&&ra_dative(lemma))role=RA_REC;
        else if(ra_eq(t->w+j,"to"))role=RA_LOC;
        if(!ra_add(k,t,m,n,j+1,end,role,proof))return false;
        j=end;
    }
    return true;
}
static bool ra_sentence(const char**p,RaSpan*s){
    const char*a=*p;while(*a&&isspace((unsigned char)*a))a++;if(!*a)return false;
    const char*z=a;while(*z){
        if(*z=='?'||*z=='!'||*z=='\n'||*z==';')break;
        if(*z=='.'&&!(z>a&&isdigit((unsigned char)z[-1])&&isdigit((unsigned char)z[1]))){
            const char*x=z;while(x>a&&isalpha((unsigned char)x[-1]))x--;
            if((z-x==2&&(!strncmp(x,"Mr",2)||!strncmp(x,"Ms",2)||!strncmp(x,"Dr",2)))||(z-x==3&&!strncmp(x,"Mrs",3))){z++;continue;}
            break;
        }z++;
    }
    *p=*z?z+1:z;*s=(RaSpan){a,z};return true;
}
static bool ra_source_parse(const Knowledge*k,RaSpan s,RaClause*c){
    memset(c,0,sizeof*c);c->source=c->proof=s;c->t=ra_text(s);const RaText*t=&c->t;const RaWord*w=t->w;
    if(t->n<2||t->n==RA_W||s.z-s.a>1500)return false;
    for(const char*p=s.a;p<s.z;p++)if(*p=='"'||*p=='?'||!strncmp(p,"“",3)||!strncmp(p,"”",3))return false;
    size_t a=0;while(a<t->n&&RA_IS(w+a,"then","later","finally","afterwards","next","however"))a++;
    size_t v=SIZE_MAX,tail=SIZE_MAX;
    for(size_t j=a+1;j<t->n&&j-a<12;j++){
        if(ra_aux(w+j)){
            v=j;tail=j+1;
            if(ra_be(w+j)){c->cop=true;strcpy(c->lemma,"be");}
            else if(RA_IS(w+j,"have","has","had","haven't","hasn't","hadn't"))strcpy(c->lemma,"have");
            else {
                while(tail<t->n&&ra_adverb(w+tail))tail++;
                if(tail>=t->n||!ra_verb(k,w+tail,LX_BASE,c->lemma))return false;
                tail++;
            }
            break;
        }
        if(ra_verb(k,w+j,LX_PAST|LX_THIRD,c->lemma)){v=j;tail=j+1;break;}
    }
    if(v==SIZE_MAX||!ra_add(k,t,c->m,&c->n,a,v,RA_SUB,s))return false;
    /* Copular/progressive/passive/perfect complement: its lexical action
       is a matching pivot, but the original auxiliary chain remains intact. */
    if((c->cop||!strcmp(c->lemma,"have"))&&tail<t->n){
        size_t x=tail;while(x<t->n&&ra_adverb(w+x))x++;
        char l[80];
        if(x<t->n&&ra_verb(k,w+x,LX_PART|LX_ING,l)){strcpy(c->lemma,l);tail=x+1;c->cop=false;}
    }
    c->pred=v;
    if(!ra_roles(k,t,c->m,&c->n,tail,t->n,c->lemma,c->cop,s))return false;
    if(c->cop){
        for(size_t j=1;j<c->n;j++)if(c->m[j].role==RA_ATTR&&c->m[j].type&RA_PERSON){
            c->m[0].type|=c->m[j].type;c->m[0].type&=~RA_THING;
        }
    }
    c->valid=true;return true;
}
static bool ra_question_parse(const Knowledge*k,const char*q,RaQuestion*x,bool history){
    memset(x,0,sizeof*x);x->source=(RaSpan){q,q+strlen(q)};x->t=ra_text(x->source);
    const RaText*t=&x->t;const RaWord*w=t->w;size_t a=0;
    if(t->n<3||t->n==RA_W)return false;
    if(history&&RA_IS(w,"what","where","when","who","whom","which","why","how")){
        while(a<t->n&&!ra_aux(w+a))a++;
    }
    if(a>=t->n||!ra_aux(w+a)||a+2>=t->n)return false;
    bool action=ra_do(w+a)||!ra_be(w+a);size_t start=++a,end=SIZE_MAX,tail=SIZE_MAX;
    if(action){
        for(size_t j=start+1;j<t->n&&j-start<11;j++){
            if(ra_verb(k,w+j,LX_BASE|LX_PART|LX_ING,x->lemma)){
                end=j;tail=j+1;break;
            }
        }
    }else{
        if(ra_ref(w+start)&&!ra_poss(w+start))end=start+1;
        else if(ra_poss(w+start)&&start+2<t->n&&ra_ref(w+start)&&!ra_aux(w+start+1))end=start+2;
        else if(ra_det(w+start)&&start+2<t->n)end=start+2;
        else{end=start+1;while(end<t->n&&w[end].cap&&!ra_aux(w+end)&&end-start<4)end++;}
        tail=end;
        x->cop=true;strcpy(x->lemma,"be");
        size_t j=tail;while(j<t->n&&ra_adverb(w+j))j++;
        char l[80];if(j<t->n&&ra_verb(k,w+j,LX_PART|LX_ING,l)){strcpy(x->lemma,l);tail=j+1;x->cop=false;}
    }
    if(end==SIZE_MAX||tail==SIZE_MAX||!ra_add(k,t,x->m,&x->n,start,end,RA_SUB,x->source))return false;
    if(!ra_roles(k,t,x->m,&x->n,tail,t->n,x->lemma,x->cop,x->source))return false;
    x->valid=true;return true;
}
static unsigned ra_ref_span(RaSpan s){
    RaText t=ra_text(s);
    if(t.n==1)return ra_ref(t.w);
    if(t.n>1&&ra_poss(t.w))return ra_ref(t.w);
    return 0;
}
static bool ra_source_resolve(RaClause*c,const RaClause*prev){
    for(size_t i=0;i<c->n;i++){
        RaMention*m=c->m+i;unsigned ref=ra_ref_span(m->raw);
        if(!ref||m->role==RA_ATTR)continue;
        RaText words=ra_text(m->raw);if(words.n!=1||(ra_poss(words.w)&&!RA_IS(words.w,"her")))return false;
        if(!prev||!prev->valid)return false;
        const RaMention*found=NULL;
        for(size_t j=0;j<prev->n;j++){
            const RaMention*p=prev->m+j;
            if(p->role==RA_ATTR||!ra_match_type(ref,p->type)||ra_ref_span(p->name))continue;
            if(found&&!ra_same(found->name,p->name))return false;
            found=p;
        }
        if(!found)return false;
        m->name=found->name;m->type=found->type;m->proof=found->proof;c->proof=ra_union(c->proof,found->proof);
    }
    return true;
}
static char*ra_rewrite(RaSpan src,const RaMention*m,size_t n){
    ChatBuf b={0};const char*p=src.a;
    for(size_t i=0;i<n;i++){
        if(ra_same(m[i].name,m[i].raw))continue;
        if(m[i].raw.a<p||m[i].raw.z>src.z||ra_empty(m[i].name)){free(b.s);return NULL;}
        if(!cb_addn(&b,p,(size_t)(m[i].raw.a-p))||!cb_addn(&b,m[i].name.a,(size_t)(m[i].name.z-m[i].name.a))){free(b.s);return NULL;}
        p=m[i].raw.z;
    }
    if(!cb_addn(&b,p,(size_t)(src.z-p))){free(b.s);return NULL;}return cb_take(&b);
}
static const char*ra_prior_answer(const ReadIndex*idx){
    if(!idx||!idx->recent_question)return NULL;
    const char*v=idx->recent_answer;
    for(size_t i=idx->accepted.n;i>0;i--){
        const ResultItem*r=idx->accepted.items+i-1;
        if(r->kind!=RESULT_SOURCE_ANSWER||!r->supplied||!r->subject||!r->document||!r->value||!chat_equal(idx->recent_question,r->subject))continue;
        if(v&&!chat_equal(v,r->value))return NULL;
        v=r->value;
    }return v;
}
static size_t ra_history(const Knowledge*k,const ReadIndex*idx,RaHistory*h,bool*unresolved){
    *unresolved=true;if(!idx||!idx->recent_question)return 0;size_t n=0;
    RaQuestion old={0};
    if(ra_question_parse(k,idx->recent_question,&old,true)){
        for(size_t i=0;i<old.n&&n<RA_M;i++){
            RaMention*m=old.m+i;if(!ra_ref_span(m->raw)&&m->role!=RA_ATTR)h[n++]=(RaHistory){m->raw,m->type};
        }
    }
    const char*v=ra_prior_answer(idx);
    if(v&&*v){
        *unresolved=false;
        if(!chat_equal(v,"Yes")&&!chat_equal(v,"No")&&!chat_equal(v,"一致")&&!chat_equal(v,"反証")&&strlen(v)<160&&n<RA_M){
            RaSpan s={v,v+strlen(v)};RaText t=ra_text(s);if(ra_nominal(&t,0,t.n)&&!ra_ref_span(s)){
                unsigned ty=ra_type(k,s,RA_OBJ);
                if(old.valid&&RA_IS(old.t.w,"where"))ty=RA_PLACE|RA_THING;
                if(old.valid&&RA_IS(old.t.w,"when"))ty=RA_TIME;
                h[n++]=(RaHistory){s,ty};
            }
        }
    }
    return n;
}
static bool ra_history_ok(const RaHistory*h,size_t n,bool unresolved,unsigned ref,RaSpan candidate){
    size_t compatible=0;bool matches=false;
    for(size_t i=0;i<n;i++)if(ra_match_type(ref,h[i].type)){
        bool duplicate=false;for(size_t j=0;j<i;j++)if(ra_same(h[i].s,h[j].s))duplicate=true;
        if(!duplicate)compatible++;
        if(ra_same(h[i].s,candidate))matches=true;
    }
    /* An unresolved explicit alternative is not erased when it has no
       source occurrence. Conversely an explicit unique question topic may
       be licensed by a new, independently observed event. */
    if(unresolved&&compatible>1)return false;
    return !compatible||matches;
}
static bool ra_possessive_owner(RaSpan source,RaSpan query,RaSpan*owner){
    RaText s=ra_text(source),q=ra_text(query);
    if(s.n<2||q.n!=s.n||!ra_poss(q.w))return false;
    for(size_t i=1;i<s.n;i++)if(strcmp(s.w[i].key,q.w[i].key))return false;
    size_t n=strlen(s.w[0].key);if(n<3||strcmp(s.w[0].key+n-2,"'s"))return false;
    *owner=(RaSpan){s.w[0].s.a,s.w[0].s.z-2};return true;
}
static bool ra_question_bind(const Knowledge*k,RaQuestion*q,const RaClause*c,const RaHistory*h,size_t nh,bool unresolved,bool*changed){
    *changed=false;
    for(size_t i=0;i<q->n;i++){
        RaMention*m=q->m+i;unsigned ref=ra_ref_span(m->raw);
        if(!ref)continue;
        const RaMention*found=NULL;
        for(size_t j=0;j<c->n;j++){
            const RaMention*p=c->m+j;
            if(p->role!=m->role||ra_ref_span(p->name))continue;
            RaText qt=ra_text(m->raw);
            if(qt.n>1){
                RaSpan owner={0};
                if(!ra_possessive_owner(p->name,m->raw,&owner)||!ra_match_type(ref,ra_type(k,owner,RA_SUB))||
                   !ra_history_ok(h,nh,unresolved,ref,owner))continue;
            }else if(!ra_match_type(ref,p->type)||!ra_history_ok(h,nh,unresolved,ref,p->name))continue;
            if(found&&!ra_same(found->name,p->name))return false;
            found=p;
        }
        if(!found)return false;
        m->name=found->name;*changed=true;
    }
    return true;
}
static bool ra_polar_result(Evidence*e,bool p,int*value){
    *value=0;if(!p||!e->n)return true;
    for(size_t i=0;i<e->n;i++){
        int v=chat_equal(e->e[i].value,"一致")||chat_equal(e->e[i].value,"Yes")?1:
              chat_equal(e->e[i].value,"反証")||chat_equal(e->e[i].value,"No")?-1:0;
        if(!v||(*value&&*value!=v))return false;
        *value=v;
    }return true;
}
bool reading_reference_alignment(const Knowledge*k,const char*body,const ReadIndex*idx,const char*question,Evidence*out,bool*polar){
    if(!k||!body||!question||!out||!polar||out->n||strlen(body)>CHAT_DOCUMENT_MAX)return true;
    *polar=false;RaQuestion q={0};if(!ra_question_parse(k,question,&q,false))return true;
    bool query_ref=false;for(size_t i=0;i<q.n;i++)query_ref|=ra_ref_span(q.m[i].raw)!=0;
    RaHistory h[RA_M]={0};bool unresolved=false;size_t nh=ra_history(k,idx,h,&unresolved);
    RaClause previous={0};const char*cur=body;RaSpan s,proof={0};size_t count=0;
    int answer=0;char*identity=NULL;bool conflict=false,ok=true;
    while(ra_sentence(&cur,&s)&&++count<=RA_S){
        RaClause c={0};
        if(!ra_source_parse(k,s,&c)||!ra_source_resolve(&c,&previous)){previous=(RaClause){0};continue;}
        bool source_ref=false;for(size_t i=0;i<c.n;i++)source_ref|=!ra_same(c.m[i].raw,c.m[i].name);
        if(strcmp(q.lemma,c.lemma)||(!query_ref&&!source_ref)){previous=c;continue;}
        RaQuestion bound=q;bool changed=false;
        if(!ra_question_bind(k,&bound,&c,h,nh,unresolved,&changed)){previous=c;continue;}
        if(!changed&&!source_ref){previous=c;continue;}
        char*surface=ra_rewrite(c.source,c.m,c.n),*query=ra_rewrite(bound.source,bound.m,bound.n);
        if(!surface||!query){free(surface);free(query);ok=false;break;}
        Evidence e={0};bool p=false;
        ok=reading_broad_polar(k,surface,query,&e,&p);int v=0;
        if(ok&&!ra_polar_result(&e,p,&v))conflict=true;
        if(ok&&v){
            if(answer&&(answer!=v||!chat_equal(identity,query)))conflict=true;
            else if(!answer){identity=chat_dup(query);if(!identity)ok=false;else{answer=v;proof=c.proof;}}
            else proof=ra_union(proof,c.proof);
        }
        evidence_free(&e);free(surface);free(query);previous=c;
        if(!ok||conflict)break;
    }
    if(count>RA_S)conflict=true;
    free(identity);
    if(ok&&!conflict&&answer&&!ra_empty(proof)&&proof.z-proof.a<=12000){
        char*p=chat_slice(proof.a,(size_t)(proof.z-proof.a));if(!p)return false;
        ok=evidence_add(out,answer>0?"一致":"反証","提示資料（参与者照応・役割一致）",p,"reading-reference-alignment-v1");free(p);
        if(ok)*polar=true;
    }
    return ok;
}
