/* SPDX-License-Identifier: Apache-2.0 */
#include "chat_internal.h"
#include "chat_hds_meaning.h"
#include "chat_exp5_ref_private.h"
#include "chat_exp4_source_private.h"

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

/* Source-continuity adapter. Original independent clause observations are
 * replayed as role coordinates; no generated sentence is passed to a
 * decision provider. The former local referent parser's types and the R5
 * paragraph/barrier rules are reused. Identity witnesses are graph parents. */
#define HC_MENTIONS 96u
#define HC_WINDOW 3u
typedef struct {
    const char *name,*label;
    size_t root,proof,unit;
    unsigned type;
    HmTime tense;
    bool class_label;
} HcMention;
typedef struct {HcMention m[HC_MENTIONS];size_t n;bool limited;} HcWindow;
static RaSpan hc_text(const char*s){return s?(RaSpan){s,s+strlen(s)}:(RaSpan){0};}
static bool hc_equal(const char*a,const char*b){return a&&b&&ra_same(hc_text(a),hc_text(b));}
static bool hc_location(size_t r){return r==HM_PLACE||r==HM_ORIGIN||r==HM_DESTINATION;}
static bool hc_role(size_t r){return r==HM_SUBJECT||r==HM_OBJECT||r==HM_RECIPIENT||hc_location(r)||r==HM_INSTRUMENT;}
/* Preposition belongs to the role, not to referent identity. */
static const char*hc_entity(const char*raw){
    if(!raw)return NULL;
    RaText t=ra_text(hc_text(raw));if(t.n>1&&ra_prep(t.w))return t.w[1].s.a;
    return raw;
}
static unsigned hc_type(const Knowledge*k,const char*name,size_t role){
    RaSpan x=hc_text(name);if(ra_empty(x))return 0;
    unsigned type=ra_type(k,x,hc_location(role)?RA_LOC:role==HM_SUBJECT?RA_SUB:role==HM_RECIPIENT?RA_REC:RA_OBJ);
    /* R5's explicit lexical classes prevent capitalized common nouns
       from turning into people just because they begin a sentence. */
    R5Entity e=r5_entity(k,(NDSpan){x.a,x.z},(NDSpan){x.a,x.z});
    if(e.valid){
        if(e.type==EC_INANIMATE&&!(type&(RA_MALE|RA_FEMALE)))type=(type&~RA_PERSON)|RA_THING;
        if(e.type==EC_HUMAN&&!(type&RA_PLACE))type=(type&~RA_THING)|RA_PERSON;
        if(e.type==EC_PLURAL)type|=RA_PLURAL;
        if(e.gender==1)type|=RA_MALE;
        if(e.gender==2)type|=RA_FEMALE;
    }
    return type;
}
static bool hc_nominal(const char*name){
    if(!name||!*name||strlen(name)>256||strpbrk(name,"\n;:!?()\""))return false;
    RaText t=ra_text(hc_text(name));if(!t.n||t.n==RA_W||!ra_nominal(&t,0,t.n))return false;
    if(ra_time(t.w)||RA_IS(t.w,"i","me","you","we","us","someone","something","anyone","anything","nothing","nobody","there"))return false;
    return !ra_ref_span(hc_text(name));
}
static bool hc_indef(const char*s){RaText t=ra_text(hc_text(s));return t.n&&RA_IS(t.w,"a","an","some","another");}
static bool hc_definite(const char*s){RaText t=ra_text(hc_text(s));return t.n>1&&RA_IS(t.w,"the","this","that","these","those");}
static bool hc_name(const char*s){RaText t=ra_text(hc_text(s));return t.n&&t.w[0].cap&&!ra_det(t.w);}
static void hc_prune(HcWindow*w,size_t unit){
    size_t n=0;for(size_t j=0;j<w->n;j++)if(unit-w->m[j].unit<=HC_WINDOW)w->m[n++]=w->m[j];w->n=n;
}
static bool hc_push(HcWindow*w,HcMention m){
    if(!m.name||!m.label||!m.type)return true;
    for(size_t j=0;j<w->n;j++)if(w->m[j].root==m.root&&w->m[j].class_label==m.class_label&&hc_equal(w->m[j].label,m.label)){
        if(m.unit>=w->m[j].unit)w->m[j]=m;
        return true;
    }
    if(w->n==HC_MENTIONS){w->limited=true;return true;}
    w->m[w->n++]=m;return true;
}
static bool hc_compatible(unsigned ref,unsigned type){
    if(ref==RA_PLACE)return (type&RA_PLACE)!=0;
    if((ref&(RA_MALE|RA_FEMALE))&&(type&(RA_MALE|RA_FEMALE))==(RA_MALE|RA_FEMALE))return false;
    return ra_match_type(ref,type);
}
/* Preserve ambiguity of two separate introductions even when their labels
   match; repeated mention of one known identity is not another candidate. */
static const HcMention*hc_unique(const HcWindow*w,const char*label,unsigned ref,HmTime tense,size_t exclude){
    if(w->limited)return NULL;
    const HcMention*found=NULL;
    for(size_t j=0;j<w->n;j++){
        const HcMention*m=w->m+j;
        if(m->root==exclude)continue;
        if(ref){if(m->class_label||!hc_compatible(ref,m->type))continue;}
        else if(!hc_equal(label,m->label)||(m->class_label&&tense!=HM_TENSE_ANY&&m->tense!=HM_TENSE_ANY&&tense!=m->tense))continue;
        if(found&&found->root!=m->root)return NULL;
        if(!found||m->unit>found->unit)found=m;
    }
    return found;
}
static size_t hc_mention_root(const HcWindow*w,const char*label){
    if(!hc_name(label))return SIZE_MAX;
    const HcMention*m=hc_unique(w,label,0,HM_TENSE_ANY,SIZE_MAX);return m?m->root:SIZE_MAX;
}
static bool hc_plain(const HmFrame*f){
    return f->predicate&&f->scope==HM_ASSERT&&!f->speech&&!f->qualifier&&!f->modal&&!f->japanese&&
        (f->relation==HM_PREDICATE||f->relation==HM_PROPERTY||f->relation==HM_STATE||f->relation==HM_CLASS||f->relation==HM_EQUAL||f->relation==HM_TRANSFER);
}

typedef struct {char*value;const HcMention*m;unsigned ref;bool ambiguous,possessive,failed;} HcBinding;
static HcBinding hc_bind(const HcWindow*w,const char*raw,HmTime tense,size_t exclude){
    HcBinding b={0};const char*entity=hc_entity(raw);
    if(!entity)return b;
    RaText t=ra_text(hc_text(entity));if(!t.n)return b;
    unsigned ref=0;bool possessive=false;
    if(t.n==1&&RA_IS(t.w,"he","she","it","they","him","her","them"))ref=ra_ref(t.w);
    else if(t.n==1&&ra_eq(t.w,"there"))ref=RA_PLACE;
    else if(t.n>1&&ra_poss(t.w)){ref=ra_ref(t.w);possessive=true;}
    b.ref=ref;b.possessive=possessive;
    if(possessive)exclude=SIZE_MAX; /* owner may be the current actor */
    if(ref){b.m=hc_unique(w,NULL,ref,tense,exclude);b.ambiguous=!b.m;}
    else if(hc_definite(entity))b.m=hc_unique(w,entity,0,tense,SIZE_MAX);
    if(!b.m)return b;
    if(!ref&&hc_equal(entity,b.m->name))return b; /* same referent, keep literal surface */
    ChatBuf buf={0};bool ok=cb_addn(&buf,raw,(size_t)(entity-raw))&&cb_add(&buf,b.m->name);
    if(ok&&possessive)ok=cb_add(&buf,"'s")&&cb_add(&buf,t.w[0].s.z);
    if(!ok){free(buf.s);return (HcBinding){.failed=true};}
    b.value=cb_take(&buf);return b;
}
static bool hc_class(const Knowledge*k,const HmFrame*f){
    const char*x=f->role[HM_OBJECT];if(!x||!hc_indef(x)||!hc_nominal(x))return false;
    if(f->relation==HM_CLASS)return true;
    if(!chat_equal(f->predicate,"be"))return false;
    RaText t=ra_text(hc_text(x));if(t.n<2)return false;
    LexSenses ls={0};return hc_type(k,x,HM_OBJECT)&RA_PERSON||
        (k->lexicon&&lexicon_nominal_senses(k->lexicon,t.w[t.n-1].key,LEX_EN,&ls)&&ls.n&&!ls.limited);
}
/* One exact current source observation plus one or more antecedent parents.
   The support node itself is not a new factual claim. */
static bool hc_derive(HmGraph*g,const HmFrame*f,size_t raw,HcBinding bind[HM_ROLES],size_t*result){
    size_t a=SIZE_MAX,start=g->v[raw].source_offset;
    HmFrame bundle={.predicate="source-reference-support",.qualifier="source-reference-support",.relation=HM_PROPERTY,.scope=HM_ASSERT};
    for(size_t r=0;r<HM_ROLES;r++){
        if(!bind[r].value||!bind[r].m)continue;
        size_t p=bind[r].m->proof;if(p>=g->n||!g->v[p].source_positioned)return true;
        if(g->v[p].source_offset<start)start=g->v[p].source_offset;
        if(a==SIZE_MAX)a=p;
        else if(a!=p){
            /* Bundle existing source proofs without treating a pronoun as
               a global equality relation usable elsewhere. */
            bundle.source=g->v[p].source;
            size_t old=g->n;if(!hm_graph_derive(g,&bundle,a,p))return false;
            if(g->n<=old)return true;
            a=g->n-1;
        }
    }
    if(a==SIZE_MAX)return true;
    HmFrame x=*f;x.projection=true;x.derived=true;x.parent[0]=raw;x.parent[1]=a;x.source_offset=start;x.source_positioned=true;
    for(size_t r=0;r<HM_ROLES;r++)if(bind[r].value)x.role[r]=bind[r].value;
    size_t end=g->v[raw].source_offset+strlen(g->v[raw].source);
    if(end<start||end-start>8192)return true;
    x.source=chat_slice(g->body+start,end-start);if(!x.source)return false;
    bool ok=hm_graph_add(g,&x);if(ok)*result=hm_graph_locate(g,&x);
    free(x.source);return ok;
}
static bool hc_collect(const Knowledge*k,HcWindow*current,const HcWindow*prior,const HmGraph*g,size_t idx,size_t unit,HcBinding bind[HM_ROLES]){
    if(idx>=g->n)return true;
    const HmFrame*f=g->v+idx;if(f->negative)return true;
    bool cls=hc_class(k,f);size_t subject_root=SIZE_MAX;unsigned subject_type=0;
    const char*subject_name=NULL;
    for(size_t r=0;r<HM_ROLES;r++){
        if(!hc_role(r)||(r==HM_OBJECT&&chat_equal(f->predicate,"be")))continue;
        const char*surface=hc_entity(f->role[r]);if(!hc_nominal(surface))continue;
        unsigned ty=hc_type(k,surface,r);if(!ty||ty&RA_TIME)continue;
        size_t root=idx*HM_ROLES+r;const char*name=surface;
        if(bind[r].m&&!bind[r].possessive){
            root=bind[r].m->root;name=bind[r].m->name;ty=bind[r].m->type;
            /* A uniquely resolved explicit pronoun is itself a local
               type observation. Refine ambiguous lexical senses instead
               of letting "it" become the subject of a later "she". */
            if(bind[r].ref==RA_THING)ty=(ty&~(RA_PERSON|RA_MALE|RA_FEMALE))|RA_THING;
            else if(bind[r].ref&RA_PERSON)ty=(ty&~RA_THING)|bind[r].ref;
            else if(bind[r].ref&RA_PLURAL)ty|=RA_PLURAL;
        }
        else if(!hc_indef(surface)){
            size_t known=hc_mention_root(prior,surface);if(known!=SIZE_MAX){root=known;const HcMention*found=hc_unique(prior,surface,0,HM_TENSE_ANY,SIZE_MAX);if(found){name=found->name;ty|=found->type;}}
        }
        if(r==HM_SUBJECT&&cls)ty|=hc_type(k,f->role[HM_OBJECT],HM_OBJECT);
        HcMention m={name,surface,root,idx,unit,ty,f->tense,false};
        if(!hc_push(current,m))return false;
        if(r==HM_SUBJECT){subject_root=root;subject_type=ty;subject_name=name;}
    }
    if(cls&&subject_name&&subject_root!=SIZE_MAX){
        HcMention alias={subject_name,f->role[HM_OBJECT],subject_root,idx,unit,subject_type,f->tense,true};
        if(!hc_push(current,alias))return false;
    }
    return true;
}

static bool hc_text_equal(const char*a,const char*b){return a&&b?chat_equal(a,b):a==b;}
static bool hc_same_frame(const HmFrame*a,const HmFrame*b){
    if(!chat_equal(a->predicate,b->predicate)||a->tense!=b->tense||a->scope!=b->scope||a->negative!=b->negative||
       a->speech!=b->speech||a->aspect!=b->aspect||a->relation!=b->relation||a->projection!=b->projection||a->dative!=b->dative||
       a->complement!=b->complement||a->multiple_roles!=b->multiple_roles||a->japanese!=b->japanese||
       !hc_text_equal(a->action,b->action)||!hc_text_equal(a->modal,b->modal)||!hc_text_equal(a->qualifier,b->qualifier)||
       !hc_text_equal(a->alias,b->alias)||!hc_text_equal(a->relative_head,b->relative_head)||!hc_text_equal(a->relative_full,b->relative_full))return false;
    for(size_t r=0;r<HM_ROLES;r++)if(!((!a->role[r]&&!b->role[r])||chat_equal(a->role[r],b->role[r])))return false;
    return true;
}
static bool hc_raw(HmGraph*g,const HmFrame*f,NDSpan s,const char*copy,size_t limit,size_t*out){
    *out=SIZE_MAX;
    /* Reuse an existing exact source frame wherever its location is fixed,
       otherwise publish the independent original sentence's observation. */
    for(size_t j=0;j<limit;j++){
        HmFrame*x=g->v+j;if(x->derived||x->projection||!x->source||!hc_same_frame(f,x))continue;
        size_t len=strlen(x->source);const char*p=strstr(s.a,x->source);
        if(!p||p>=s.z||len>(size_t)(s.z-p))continue;
        if(x->source_positioned&&x->source_offset!=(size_t)(p-g->body))continue;
        if(!x->source_positioned){
            const char*first=strstr(g->body,x->source);
            if(first!=p||strstr(p+1,x->source))continue;
            x->source_offset=(size_t)(p-g->body);x->source_positioned=true;
        }
        *out=j;return true;
    }
    HmFrame x=*f;x.source=(char*)copy;x.source_positioned=true;x.source_offset=(size_t)(s.a-g->body);
    if(!hm_graph_add(g,&x))return false;
    *out=hm_graph_locate(g,&x);return true;
}
static bool hc_apply_frame(const Knowledge*k,HmGraph*g,const HmFrame*f,size_t raw,const HcWindow*prior,HcWindow*current,size_t unit,bool*barrier){
    HcBinding bind[HM_ROLES]={0};size_t actor=SIZE_MAX,result=raw;bool unresolved=false,changed=false,ok=true;
    for(size_t r=0;r<HM_ROLES;r++)if(hc_role(r)){
        bind[r]=hc_bind(prior,f->role[r],f->tense,r==HM_SUBJECT?SIZE_MAX:actor);
        if(bind[r].failed)ok=false;
        if(r==HM_SUBJECT){if(bind[r].m)actor=bind[r].m->root;else actor=hc_mention_root(prior,hc_entity(f->role[r]));}
    }
    /* Non-reflexive argument and actor cannot be one referent.
       A uniquely bound argument can disambiguate an otherwise
       ambiguous actor through this relation, not textual recency. */
    if(bind[HM_SUBJECT].ambiguous&&bind[HM_SUBJECT].ref){
        for(size_t r=HM_OBJECT;r<HM_ROLES;r++)if(hc_role(r)&&bind[r].m&&bind[r].ref&&!bind[r].possessive){
            HcBinding actor_bind=hc_bind(prior,f->role[HM_SUBJECT],f->tense,bind[r].m->root);
            if(actor_bind.failed){ok=false;break;}
            if(actor_bind.m){bind[HM_SUBJECT]=actor_bind;break;}
            free(actor_bind.value);
        }
    }
    if(bind[HM_SUBJECT].m){
        size_t selected=bind[HM_SUBJECT].m->root;
        for(size_t r=HM_OBJECT;r<HM_ROLES;r++)if(hc_role(r)&&bind[r].m&&bind[r].ref&&!bind[r].possessive&&bind[r].m->root==selected){
            free(bind[r].value);bind[r]=hc_bind(prior,f->role[r],f->tense,selected);if(bind[r].failed)ok=false;
        }
    }
    for(size_t r=0;r<HM_ROLES;r++){if(bind[r].ambiguous)unresolved=true;if(bind[r].value)changed=true;}
    if(!unresolved&&changed&&ok){result=SIZE_MAX;ok=hc_derive(g,f,raw,bind,&result);}
    if(!unresolved&&result!=SIZE_MAX&&ok)ok=hc_collect(k,current,prior,g,result,unit,bind);
    else *barrier=true;
    if(f->negative)*barrier=true;
    for(size_t r=0;r<HM_ROLES;r++)free(bind[r].value);
    return ok;
}
static bool hc_merge(HcWindow*prior,const HcWindow*current){
    for(size_t j=0;j<current->n;j++){
        for(size_t z=0;z<prior->n;z++)if(prior->m[z].root==current->m[j].root)prior->m[z].type=current->m[j].type;
        if(!hc_push(prior,current->m[j]))return false;
    }
    return true;
}
/* A sequence of licensed grammar views has independently observed
   clause roles. The reconstructed surfaces are parser-only; each
   frame's source coordinate is the same original sentence occurrence.
   Process explicit serial clauses in their written order. In particular,
   an overt actor and theme can license pronouns in the next conjunct;
   bound pronouns are never guessed from a later clause. */
static bool hc_sequence(const Knowledge*k,HmGraph*g,NDSpan s,HcWindow*prior,size_t unit,bool*handled){
    *handled=false;NrxTokens t=nrx_tokenize(s.a,s.z);
    if(t.overflow||t.n<5||nrx_risky(&t))return true;
    SX4Views views={0};bool ok=sx4_coord(k,&t,&views);
    if(ok&&!views.count)ok=sx4_supplement(k,&t,&views);
    if(!ok||views.limited||views.count<2){
        for(size_t j=0;j<views.count;j++)free(views.text[j]);
        return ok;
    }
    HmGraph local[SX4_MAX]={{0}};bool valid=true;
    for(size_t j=0;j<views.count&&ok&&valid;j++){
        DocGraph*d=NULL;local[j].body=views.text[j];
        ok=doc_graph_build_observed(k,views.text[j],&d)&&hm_observe_docgraph(d,local+j);doc_graph_free(d);d=NULL;
        /* A licensed single finite clause may require the complete
           lexical parser (e.g. an irregular verb). A second parse of
           this isolated clause cannot import another document sentence. */
        if(ok&&!local[j].limited&&!local[j].n){
            ok=doc_graph_build(k,views.text[j],&d)&&hm_observe_docgraph(d,local+j);doc_graph_free(d);
        }
        if(local[j].limited||!local[j].n)valid=false;
        for(size_t z=0;z<local[j].n&&valid;z++){const HmFrame*f=local[j].v+z;
            if(!hc_plain(f)||f->projection||f->derived||f->negative||!f->role[HM_SUBJECT])valid=false;
        }
    }
    if(ok&&valid){
        *handled=true;
        char*proof=nd_slice(s);if(!proof)ok=false;
        bool barrier=false;HcWindow running=*prior;
        for(size_t j=0;j<views.count&&ok&&!barrier;j++){
            HcWindow current={0};
            for(size_t z=0;z<local[j].n&&ok&&!barrier;z++){
                HmFrame f=local[j].v[z];f.source=proof;f.source_positioned=true;f.source_offset=(size_t)(s.a-g->body);f.projection=true;
                ok=hm_graph_add(g,&f);
                size_t raw=ok?hm_graph_locate(g,&f):SIZE_MAX;
                if(raw==SIZE_MAX){barrier=true;break;}
                ok=hc_apply_frame(k,g,&f,raw,&running,&current,unit,&barrier);
            }
            if(current.limited||running.limited){barrier=true;break;}
            if(ok&&!barrier)ok=hc_merge(&running,&current);
        }
        if(ok&&!barrier&&!running.limited)*prior=running;
        else *prior=(HcWindow){0};
        free(proof);
    }
    for(size_t j=0;j<views.count;j++){hm_graph_free(local+j);free(views.text[j]);}
    return ok;
}
static bool hc_quote_next(const char**cursor,const char*end,NDSpan*out){
    const char*p=*cursor;
    while(p<end){
        size_t width=0;const char*close=NULL;
        if(*p=='"'){width=1;close="\"";}
        else if(end-p>=3&&!strncmp(p,"“",3)){width=3;close="”";}
        else if(end-p>=3&&!strncmp(p,"‘",3)){width=3;close="’";}
        else if(end-p>=3&&!strncmp(p,"「",3)){width=3;close="」";}
        if(width){const char*z=strstr(p+width,close);z=z?z+strlen(close):end;*out=(NDSpan){p,z};*cursor=z;return true;}
        p++;
    }
    *cursor=end;return false;
}
static bool hc_quarantine(HmGraph*g,size_t before){
    for(size_t j=0;j<before;j++){
        HmFrame*f=g->v+j;
        if(!f->projection||f->derived||f->source_positioned||f->japanese||!f->action||!f->source||!strchr(f->source,'\n')||strstr(g->body,f->source))continue;
        /* The compatibility DocGraph parser generates cross-sentence
           role-replacement views. Its old pronoun heuristic alone is not
           a witness. Retain these coordinates for observation/audit, but
           exclude them from bare assertion projection. */
        ChatBuf q={0};bool ok=cb_add(&q,"unverified-source-reference");
        if(ok&&f->qualifier)ok=cb_add(&q,": ")&&cb_add(&q,f->qualifier);
        if(!ok){free(q.s);return false;}free(f->qualifier);f->qualifier=cb_take(&q);
    }
    return true;
}
bool hm_expand_source_continuity(const Knowledge*k,HmGraph*g){
    if(!k||!g||!g->body)return false;
    size_t before=g->n;const char*body=g->body,*end=body+strlen(body),*p=body,*qp=body;
    if(!chat_ascii_word_match(body,"he")&&!chat_ascii_word_match(body,"she")&&!chat_ascii_word_match(body,"it")&&
       !chat_ascii_word_match(body,"they")&&!chat_ascii_word_match(body,"him")&&!chat_ascii_word_match(body,"her")&&
       !chat_ascii_word_match(body,"them")&&!chat_ascii_word_match(body,"his")&&!chat_ascii_word_match(body,"its")&&
       !chat_ascii_word_match(body,"their")&&!chat_ascii_word_match(body,"there")&&!chat_ascii_word_match(body,"the"))return true;
    HcWindow prior={0};NDSpan s={0},prev={0},quote={0};bool quoted=hc_quote_next(&qp,end,&quote),ok=true;size_t unit=0;
    while(ok&&nd_next_sentence(&p,end,&s)){
        if(++unit>RA_S)break;
        if(prev.a&&!r5_same_paragraph(prev,s))prior=(HcWindow){0};
        prev=s;hc_prune(&prior,unit);
        while(quoted&&quote.z<=s.a)quoted=hc_quote_next(&qp,end,&quote);
        if((quoted&&quote.a<s.z&&s.a<quote.z)||s.z-s.a>1800||!r5_assertive(s)){prior=(HcWindow){0};continue;}
        bool coordinated=false;ok=hc_sequence(k,g,s,&prior,unit,&coordinated);
        if(!ok)return false;
        if(coordinated)continue;
        char*copy=nd_slice(s);if(!copy)return false;
        DocGraph*d=NULL;HmGraph local={.body=copy};
        ok=doc_graph_build(k,copy,&d)&&hm_observe_docgraph(d,&local);doc_graph_free(d);
        HcWindow current={0};bool barrier=!local.n||local.limited,plain_seen=false,only_views=local.n&& !local.limited;
        for(size_t j=0;j<local.n&&ok;j++){
            HmFrame f=local.v[j];if(!hc_plain(&f)||f.projection||f.derived||!f.role[HM_SUBJECT]){
                if(!(hc_plain(&f)&&f.projection&&!f.negative))only_views=false;
                barrier=true;continue;
            }
            plain_seen=true;only_views=false;
            size_t raw=SIZE_MAX;ok=hc_raw(g,&f,s,copy,before,&raw);if(!ok||raw==SIZE_MAX){barrier=true;break;}
            ok=hc_apply_frame(k,g,&f,raw,&prior,&current,unit,&barrier);
        }
        /* A restrictive relative observation can be the only explicit
           finite source view. Reuse its exact original position, rather
           than treating the enclosing noun string as an atomic entity. */
        if(!plain_seen&&only_views&&ok){
            for(size_t j=0;j<before&&ok;j++){
                const HmFrame*f=g->v+j;
                if(!hc_plain(f)||!f->projection||f->derived||f->negative||!f->source_positioned||
                   f->source_offset!=(size_t)(s.a-g->body)||strlen(f->source)>(size_t)(s.z-s.a))continue;
                HcBinding empty[HM_ROLES]={0};ok=hc_collect(k,&current,&prior,g,j,unit,empty);
            }
            if(current.n)barrier=false;
        }
        hm_graph_free(&local);free(copy);
        if(barrier||current.limited){prior=(HcWindow){0};continue;}
        ok=ok&&hc_merge(&prior,&current);
        if(prior.limited)prior=(HcWindow){0};
    }
    return ok&&hc_quarantine(g,before);
}
