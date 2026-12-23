/* SPDX-License-Identifier: Apache-2.0 */
#include "chat_internal.h"
/* Source-local clause graph. Tokens are exact byte spans. Auxiliary,
 * polarity, scope and participants remain independent coordinates.
 * A successful parse licenses extraction, not external truth. */
#define DG_TOKENS 256
#define DG_FRAMES 4096
typedef struct {const char *a,*z;char word[80];bool quote;} DT;
typedef struct {DT t[DG_TOKENS];size_t n;bool limited;} Tokens;
enum {ACTOR,THEME,PLACE,TIME,DEST,ORIGIN,RECIP,CAUSE,MANNER,TOOL,COMP,PURPOSE,TOPIC,ROLE_N};
enum {S_ASSERT,S_MODAL,S_CONDITION,S_REPORT};
enum {T_ANY,T_PRESENT,T_PAST,T_FUTURE};
enum {A_SIMPLE=0,A_PROGRESS=1,A_PERFECT=2,A_PASSIVE=4};
enum {C_NONE,C_INFINITIVE,C_DECLARATIVE,C_INTERROGATIVE,C_QUOTATION};
typedef struct {
    char lemma[80];char *role[ROLE_N],*source,*action,*alias,*relative_head,*relative_full;
    unsigned tense,aspect,scope,complement;
    bool negative,speech,projection;
    char modal_word[16];
} Clause;
/* Directed, explicitly stated discourse relation; orientation is always
 * earlier->later, cause->effect, or subordinate->main (co-occurrence).
 * Store exact source spans separately from semantic frame references. */
typedef enum { EDGE_BEFORE,EDGE_CAUSE,EDGE_WHEN } EdgeKind;
typedef struct {size_t from,to;EdgeKind kind;char *from_text,*to_text;} DiscourseEdge;
/* A description is a candidate identity link scoped to a source and a
 * stated temporal form. It is not a global class->person mapping. */
typedef struct {const char *name,*description,*source;unsigned tense;bool denied,opposed;} IdentityBinding;
typedef struct {const char *description,*name,*source;unsigned tense;size_t begin,end;bool ambiguous;} IdentityGroup;
struct DocGraph {Clause *v;size_t n,cap;DiscourseEdge *edges;size_t en,ecap;IdentityBinding *identities;IdentityGroup *groups;size_t idn,groupn,relative_count;bool limited;Lexicon *lexicon;};
static bool one(const char *s,const char *list){
    size_t n=strlen(s);for(const char *p=list;*p;){const char *z=strchr(p,'|');if(!z)z=p+strlen(p);if((size_t)(z-p)==n&&!strncmp(p,s,n))return true;p=*z?z+1:z;}return false;
}
static bool eq(const Tokens *t,size_t i,const char *s){return i<t->n&&!strcmp(t->t[i].word,s);}
static bool in(const Tokens *t,size_t i,const char *s){return i<t->n&&one(t->t[i].word,s);}
static bool wordbyte(unsigned char c){return isalnum(c)||c>=128||c=='_'||c=='-'||c=='\'';}
static bool quote_at(const char *p){return *p=='"'||!strncmp(p,"“",3)||!strncmp(p,"”",3);}
static size_t quote_width(const char *p){return *p=='"'?1:3;}
static void tokens(const char *s,Tokens *t){
    *t=(Tokens){0};bool quoted=false;
    while(*s){if(isspace((unsigned char)*s)){s++;continue;}if(t->n==DG_TOKENS){t->limited=true;break;}
        DT *x=&t->t[t->n++];x->a=s;
        if(quote_at(s)){s+=quote_width(s);x->quote=true;quoted=!quoted;strcpy(x->word,"\"");}
        else {if(wordbyte((unsigned char)*s)){while(*s&&wordbyte((unsigned char)*s)&&!quote_at(s))s++;}else s++;
            size_t n=(size_t)(s-x->a);if(n>=sizeof(x->word)){t->limited=true;n=sizeof(x->word)-1;}
            for(size_t i=0;i<n;i++)x->word[i]=(char)tolower((unsigned char)x->a[i]);
            x->word[n]=0;x->quote=quoted;
        }x->z=s;
    }
    if(quoted)t->limited=true;
}
static char *slice(const Tokens *t,size_t a,size_t z){
    if(a>=z||z>t->n)return NULL;
    return chat_slice(t->t[a].a,(size_t)(t->t[z-1].z-t->t[a].a));
}
static bool punct(const Tokens *t,size_t i){return in(t,i,",|;|:|.|!|?|\"|(|)|[|]");}
static const char *bare(const char *s){
    if(!s)return "";
    if(strlen(s)>4&&tolower((unsigned char)s[0])=='t'&&tolower((unsigned char)s[1])=='h'&&tolower((unsigned char)s[2])=='e'&&s[3]==' ')return s+4;
    if((s[0]=='A'||s[0]=='a')&&s[1]==' ')return s+2;
    if((s[0]=='A'||s[0]=='a')&&tolower((unsigned char)s[1])=='n'&&s[2]==' ')return s+3;
    return s;
}
static bool same(const char *a,const char *b){return a&&b&&chat_equal(bare(a),bare(b));}
static bool pron(const char *s){return s&&(chat_equal(s,"he")||chat_equal(s,"she")||chat_equal(s,"it")||chat_equal(s,"they"));}
static bool named(const char *s){return s&&isupper((unsigned char)s[0])&&bare(s)==s&&!pron(s);}
static void clause_free(Clause *c){for(size_t i=0;i<ROLE_N;i++)free(c->role[i]);free(c->source);free(c->action);free(c->alias);free(c->relative_head);free(c->relative_full);*c=(Clause){0};}
void doc_graph_free(DocGraph *g){if(!g)return;for(size_t i=0;i<g->n;i++)clause_free(&g->v[i]);for(size_t i=0;i<g->en;i++){free(g->edges[i].from_text);free(g->edges[i].to_text);}free(g->groups);free(g->identities);free(g->edges);free(g->v);free(g);}
static bool put(Clause *c,unsigned role,const Tokens *t,size_t a,size_t z){if(a>=z)return true;if(c->role[role])return false;c->role[role]=slice(t,a,z);return c->role[role]!=NULL;}
static bool aux(const char *w){
    return one(w,"am|is|are|was|were|has|have|had|do|does|did|will|shall|can|could|may|might|must|should|would|isn't|aren't|wasn't|weren't|hasn't|haven't|hadn't|don't|doesn't|didn't|won't|can't|couldn't|mightn't|mustn't|shouldn't|wouldn't|shan't");
}
static unsigned tense(const char *w){if(one(w,"was|were|had|did"))return T_PAST;if(one(w,"will|shall"))return T_FUTURE;return T_PRESENT;}
static bool modal(const char *w){return one(w,"can|could|may|might|must|should|would|shall");}
static bool adverb(const char *w){size_t n=strlen(w);return (n>3&&!strcmp(w+n-2,"ly"))||one(w,"never|not|also|still|already|just|then|often|sometimes|always|now");}
static bool timeword(const char *w){return one(w,"yesterday|today|tomorrow|tonight|monday|tuesday|wednesday|thursday|friday|saturday|sunday|morning|afternoon|evening|night|january|february|march|april|may|june|july|august|september|october|november|december|noon|midnight|week|month|year|hours|days|weeks|months|years");}
static bool timephrase(const Tokens *t,size_t a,size_t z){
    for(size_t i=a;i<z;i++)if(timeword(t->t[i].word)||(strlen(t->t[i].word)==4&&isdigit((unsigned char)t->t[i].word[0])&&isdigit((unsigned char)t->t[i].word[1])&&isdigit((unsigned char)t->t[i].word[2])&&isdigit((unsigned char)t->t[i].word[3])))return true;
    return false;
}
static bool np(const Tokens *t,size_t a,size_t z){
    if(a>=z||z-a>18)return false;
    if(z==a+1&&(isdigit((unsigned char)t->t[a].word[0])||in(t,a,"one|two|three|four|five|six|seven|eight|nine|ten|eleven|twelve|several|some|many")))return false;
    if(in(t,z-1,"the|a|an|of|and|or|to|in|on|at|by|with|from|for|his|her|their|its"))return false;
    for(size_t i=a;i<z;i++){
        if(t->t[i].quote||punct(t,i)||in(t,i,"if|unless|because|when|while|although|that|which|who|where|whether|not"))return false;
        if(aux(t->t[i].word)&&!isupper((unsigned char)*t->t[i].a))return false;
    }return true;
}
static bool grammatical_function(const char*w){
    return one(w,"the|a|an|this|that|these|those|my|your|his|her|its|our|their|some|any|every|each|no|all|both|one|two|three|me|he|she|you|him|them|us|it|they|we|i|and|or|of|in|on|at|from|with|by|for|as|if|whether|who|which|where|when|why|how|what|to");
}
static bool explicit_verb(const Knowledge*k,const char*lemma){
    for(size_t i=0;i<k->alias_count;i++)if(!strcmp(k->aliases[i].kind,"verb-en")&&chat_equal(k->aliases[i].alias,lemma))return true;
    return false;
}
/* Hunspell affix licences do not determine part of speech. Combine
   their productive morphology with the independent lexical concept
   inventory. An attested verb reading outranks nominal-only readings;
   unresolved competing verbs are not selected by word order. */
static bool verb(const Knowledge*k,const Tokens*t,size_t i,unsigned forms,LexVerb*v){
    if(i>=t->n||grammatical_function(t->t[i].word))return false;
    LexVerbs x={0},licensed={0},open={0};
    if(!lexical_verbs(k,t->t[i].word,&x)||x.limited)return false;
    for(size_t j=0;j<x.count;j++){
        LexVerb c=x.candidates[j];if(!(c.forms&forms)||grammatical_function(c.lemma))continue;
        LexSenses vset={0},nom={0},adj={0};
        if(!lexicon_senses(k->lexicon,c.lemma,LEX_EN,LEX_VERB,&vset)||!lexicon_senses(k->lexicon,c.lemma,LEX_EN,LEX_NOUN,&nom)||!lexicon_senses(k->lexicon,c.lemma,LEX_EN,LEX_ADJ,&adj))return false;
        if(vset.n||explicit_verb(k,c.lemma))licensed.candidates[licensed.count++]=c;
        else if(!nom.n&&!adj.n)open.candidates[open.count++]=c; /* new productive form */
    }
    return lexical_select(licensed.count?&licensed:&open,forms,NULL,v);
}
typedef struct {size_t end,head,lexpos;char lemma[80],modal_word[16];unsigned tense,aspect,scope;bool negative,modified;} Pred;
static bool predicate(const Knowledge *k,const Tokens *t,size_t p,size_t z,unsigned allowed,Pred *v){
    *v=(Pred){0};v->head=v->lexpos=p;
    if(p>=z||t->t[p].quote||punct(t,p))return false;
    const char *w=t->t[p].word;LexVerb x={0};
    bool contracted=false,neg=false;char base[80];size_t n=strlen(w);
    if(n>3&&!strcmp(w+n-3,"n't")){memcpy(base,w,n-3);base[n-3]=0;w=base;contracted=neg=true;if(!strcmp(w,"ca"))w="can";if(!strcmp(w,"wo"))w="will";if(!strcmp(w,"sha"))w="shall";}
    if(aux(w)){
        v->tense=tense(w);v->scope=modal(w)?S_MODAL:S_ASSERT;v->negative=neg;
        if(modal(w))strcpy(v->modal_word,w);
        const char *prev=one(w,"is|am|are|was|were")?"be":one(w,"has|have|had")?"have":one(w,"do|does|did")?"do":"modal";
        size_t j=p+1;unsigned depth=0;
        for(;;){
            while(j<z&&adverb(t->t[j].word)){if(in(t,j,"not|never"))v->negative=true;if(!eq(t,j,"not"))v->modified=true;j++;}
            unsigned forms=!strcmp(prev,"be")?LX_ING|LX_PART:!strcmp(prev,"have")?LX_PART:LX_BASE;
            bool licensed=false;
            if(j<z&&depth<4){
                /* In an auxiliary chain these are explicit grammatical
                   auxiliaries, not competing lexical noun homographs. */
                if((forms&LX_ING)&&eq(t,j,"being")){x=(LexVerb){"be",LX_ING,true};licensed=true;}
                else if((forms&LX_PART)&&eq(t,j,"been")){x=(LexVerb){"be",LX_PART,true};licensed=true;}
                else licensed=verb(k,t,j,forms,&x);
            }
            if(licensed){
                if(forms==(LX_ING|LX_PART))v->aspect|=(x.forms&LX_ING)?A_PROGRESS:A_PASSIVE;
                else if(forms==LX_PART)v->aspect|=A_PERFECT;
                strcpy(v->lemma,x.lemma);v->lexpos=j;v->end=++j;depth++;
                if(!strcmp(x.lemma,"be")||!strcmp(x.lemma,"have")){prev=!strcmp(x.lemma,"be")?"be":"have";continue;}
                return true;
            }
            if(depth)return true;
            if(one(prev,"be|have|do")&&(!contracted||v->negative)){
                strcpy(v->lemma,prev);v->end=j;return true;
            }
            return false;
        }
    }
    if(!verb(k,t,p,allowed,&x))return false;
    strcpy(v->lemma,x.lemma);v->tense=(x.forms&LX_PAST)?T_PAST:T_PRESENT;v->end=p+1;return true;
}
static int adjunct(const Tokens *t,size_t i,size_t z,bool speech,bool passive){
    if(in(t,i,"because"))return CAUSE;
    if(in(t,i,"before|after|during|since|until"))return TIME;
    if(in(t,i,"in|at|on")&&timephrase(t,i+1,z))return TIME;
    if(in(t,i,"in|at|on|under|over|inside|outside|near|beside|behind|between|among|across|through|around"))return PLACE;
    if(eq(t,i,"from"))return ORIGIN;
    if(eq(t,i,"to"))return speech?RECIP:DEST;
    if(eq(t,i,"with")||eq(t,i,"using"))return TOOL;
    if(eq(t,i,"by"))return passive?ACTOR:MANNER;
    if(timeword(t->t[i].word))return TIME;
    return -1;
}
static bool speechverb(const char *s){return one(s,"say|tell|ask|reply|answer|announce|explain|claim|report|state|write|shout|whisper|mention|command|request|order|advise|warn|promise|suggest|recommend|admit|deny|inform|remind|instruct|respond");}
/* Complement licencing is a grammatical frame, not a factual inference.
   Matrix verbs select a proposition or infinitive instead of a destination.
   The embedded material is retained intact; it is never an assertion. */
static bool contentverb(const char*s){
    return speechverb(s)||one(s,"think|believe|hope|expect|know|understand|remember|forget|realize|recognize|notice|suspect|assume|imagine|learn|discover|conclude|infer|wonder|suppose|doubt|fear|observe|see|hear|feel|wish|decide|agree|pretend|regret|predict|prove|consider|find");
}
static bool infinitiveverb(const char*s){
    return speechverb(s)||one(s,"want|need|plan|intend|try|attempt|aim|hope|expect|wish|decide|choose|agree|refuse|offer|prepare|manage|fail|learn|forget|remember|start|begin|continue|prefer|like|love|hate|desire|seek|arrange|hesitate|volunteer|allow|enable|encourage|persuade|force|require|permit|invite|teach|help|cause|seem|appear|tend|pretend");
}
static bool nominal_word(const Knowledge*k,const char*s){
    LexSenses x={0};return lexicon_senses(k->lexicon,s,LEX_EN,LEX_NOUN,&x)&&x.n;
}
static size_t infinitive_start(const Knowledge*k,const Tokens*t,size_t i,size_t z,bool explicit_frame){
    size_t j=i;
    if(in(t,i,"in|so")&&i+3<z&&((eq(t,i,"in")&&eq(t,i+1,"order"))||(eq(t,i,"so")&&eq(t,i+1,"as")))&&eq(t,i+2,"to"))j+=2;
    if(!eq(t,j,"to")||j+1>=z)return 0;
    size_t v=j+1;if(eq(t,v,"not"))v++;
    LexVerb x={0};if(v>=z||t->t[v].quote||isupper((unsigned char)*t->t[v].a)||
       in(t,v,"the|a|an|this|that|these|those|my|your|his|her|its|our|their|some|any|every|each|no|all|both|one|two|three|me|you|him|them|us|it|and|or|of|in|on|at|from|with|by|for|as|if|whether")||
       !verb(k,t,v,LX_BASE,&x))return 0;
    /* A bare ambiguous nominal at a motion destination is not enough
       to establish purpose. Explicit governing/control frames and
       'in order to' disambiguate the infinitive. */
    if(!explicit_frame&&j==i&&nominal_word(k,t->t[v].word)&&(v+1==z||in(t,v+1,"in|at|on|from|near|with")))return 0;
    return j+1-i;
}
static int tail_slot(const Knowledge*k,const Tokens*t,size_t i,size_t z,const Clause*c){
    if(i>=z)return -1;
    if(contentverb(c->lemma)&&(eq(t,i,"that")||eq(t,i,"whether")||(eq(t,i,"if")&&one(c->lemma,"ask|wonder|know|check|see"))||eq(t,i,"\"")))return COMP;
    if(infinitive_start(k,t,i,z,infinitiveverb(c->lemma)))return infinitiveverb(c->lemma)&&eq(t,i,"to")?COMP:PURPOSE;
    if(eq(t,i,"about")&&contentverb(c->lemma))return TOPIC;
    return adjunct(t,i,z,c->speech,(c->aspect&A_PASSIVE));
}
static bool roles(const Knowledge*k,const Tokens*t,size_t a,size_t z,Clause*c,size_t*embedded){
    if(embedded)*embedded=z;
    if(a>=z)return true;
    size_t b=a;int role=THEME;
    while(b<z){
        if(punct(t,b)&&!eq(t,b,"\"")){b++;continue;}
        int next=tail_slot(k,t,b,z,c);if(next>=0)role=next;
        size_t start=b,j=b+1;
        if(role==COMP||role==PURPOSE){
            if(embedded)*embedded=b;
            if(role==COMP){
                if(eq(t,b,"\""))c->complement=C_QUOTATION;
                else if(in(t,b,"that"))c->complement=C_DECLARATIVE;
                else if(in(t,b,"whether|if"))c->complement=C_INTERROGATIVE;
                else c->complement=C_INFINITIVE;
            }
            if(!put(c,(unsigned)role,t,b,z))return false;
            /* An object-control speech verb's bare pre-complement NP
               is the addressee, not the proposition being reported. */
            if(c->speech&&c->role[THEME]&&!c->role[RECIP]&&!(c->aspect&A_PASSIVE)){
                c->role[RECIP]=c->role[THEME];c->role[THEME]=NULL;
            }
            return true;
        }
        if(role==CAUSE)j=z;
        else while(j<z&&!punct(t,j)&&(tail_slot(k,t,j,z,c)<0||(role==TIME&&timeword(t->t[j].word))))j++;
        if(role==ACTOR&&eq(t,start,"by"))start++;
        if(role==CAUSE&&eq(t,start,"because"))start++;
        if(role==RECIP&&eq(t,start,"to"))start++;
        if(!put(c,(unsigned)role,t,start,j))return false;
        b=j;role=THEME;
    }
    return true;
}
static size_t endpunct(const Tokens *t,size_t z){while(z&&in(t,z-1,".|?|!|;|,"))z--;return z;}
static bool clause(const Knowledge *k,const Tokens *t,size_t a,size_t z,const char *subject,const char *source,Clause *c){
    *c=(Clause){0};while(z>a&&in(t,z-1,".|?|!|;|,"))z--;
    if(a>=z||t->limited)return false;
    size_t start=a,front_end=a;int front_role=-1;
    if(in(t,a,"if|unless|whether|although")){c->scope=S_CONDITION;for(size_t i=a+1;i<z;i++)if(eq(t,i,",")){a=i+1;break;}if(a==start)return false;}
    else if(in(t,a,"because|after|before|in|on|at|yesterday|today|tomorrow|during|so")){
        for(size_t i=a+1;i<z;i++)if(eq(t,i,",")){front_role=(in(t,a,"in|so")&&a+2<i&&in(t,a+1,"order|as")&&eq(t,a+2,"to")&&infinitive_start(k,t,a,i,true))?PURPOSE:eq(t,a,"because")?CAUSE:timephrase(t,a,i)?TIME:PLACE;front_end=i;a=i+1;break;}
    }
    size_t pi=z,subend=z;Pred p={0};
    if(subject){
        size_t i=a;while(i<z&&adverb(t->t[i].word))i++;
        unsigned forms=LX_PAST|LX_THIRD;
        Tokens st;tokens(subject,&st);
        bool plural=st.n&&(!named(subject)&&lexical_nominal_plural(st.t[st.n-1].word));
        if(plural||chat_equal(subject,"I")||chat_equal(subject,"you")||chat_equal(subject,"we")||chat_equal(subject,"they")||chat_contains(subject," and "))forms|=LX_BASE;
        if(predicate(k,t,i,z,forms,&p)){pi=i;subend=a;}
    }
    else{
        /* Finite forms outrank uninflected homographs inside noun phrases.
           Base forms require an explicit plural/pronominal subject. */
        for(unsigned pass=0;pass<2&&pi==z;pass++)for(size_t i=a+1;i<z;i++){
            if(t->t[i].quote)break;
            size_t se=i;while(se>a&&adverb(t->t[se-1].word))se--;
            if(!np(t,a,se))continue;
            if(pass&&!(lexical_nominal_plural(t->t[se-1].word)||in(t,a,"i|you|we|they")||in(t,a+1,"and")))continue;
            Pred x={0};if(!predicate(k,t,i,z,pass?LX_BASE:LX_PAST|LX_THIRD,&x))continue;
            if(i+1<z&&in(t,i+1,"of|and")&&!aux(t->t[i].word))continue;
            pi=i;subend=se;p=x;break;
        }
    }
    if(pi==z)return false;
    strcpy(c->lemma,p.lemma);c->tense=p.tense;c->aspect=p.aspect;c->negative=p.negative;c->speech=speechverb(p.lemma);strcpy(c->modal_word,p.modal_word);
    if(p.scope&&c->scope==S_ASSERT)c->scope=p.scope;
    char *actor=subject?chat_dup(subject):slice(t,a,subend);
    if(!actor)goto bad;
    if((c->aspect&A_PASSIVE))c->role[THEME]=actor;else c->role[ACTOR]=actor;
    if(front_role>=0&&!put(c,(unsigned)front_role,t,start+(front_role==CAUSE?1:0),front_end))goto bad;
    if(subend<pi&&!subject&&!put(c,MANNER,t,subend,pi))goto bad;
    size_t embedded=z;
    if(!roles(k,t,p.end,z,c,&embedded))goto bad;
    /* Scope of the governing proposition ends before its selected
       complement. Modality and conditions within that complement remain
       literal parts of the content, rather than qualifying the report. */
    for(size_t i=a;i<embedded;i++)if(!t->t[i].quote){
        if(in(t,i,"if|unless|whether"))c->scope=S_CONDITION;
        else if(!c->speech&&i>=p.end&&in(t,i,"that|which|who|although|while")&&c->scope==S_ASSERT)c->scope=S_REPORT;
        else if(in(t,i,"possibly|probably|perhaps|maybe|allegedly|reportedly")&&c->scope==S_ASSERT)c->scope=S_REPORT;
        else if(i<pi&&in(t,i,"not|never"))c->negative=true;
    }
    if(!c->speech&&c->scope==S_ASSERT)for(size_t i=p.end;i<embedded;i++)if(t->t[i].quote){c->scope=S_REPORT;break;}
    c->source=chat_dup(source);c->action=slice(t,pi,z);
    if(!c->source||!c->action)goto bad;
    return true;
bad:clause_free(c);return false;
}
static bool append(DocGraph *g,Clause *c){
    if(g->n==DG_FRAMES){g->limited=true;clause_free(c);return true;}
    if(g->n==g->cap){size_t n=g->cap?g->cap*2:32;Clause *v=realloc(g->v,n*sizeof(*v));if(!v)return false;g->v=v;g->cap=n;}
    if(c->relative_full)g->relative_count++;
    g->v[g->n++]=*c;*c=(Clause){0};return true;
}
static bool resolve(DocGraph *g,Clause *c){
    if(!g->n||c->scope!=S_ASSERT||c->speech)return true;
    Clause *p=&g->v[g->n-1];if(p->scope!=S_ASSERT||p->speech||p->role[COMP]||p->role[PURPOSE])return true;
    char *a=c->role[ACTOR];const char *prior=NULL;
    if(a&&pron(a)){
        if(chat_equal(a,"it")){
            if(p->role[THEME]&&named(p->role[ACTOR])&&!named(p->role[THEME])&&!p->role[RECIP]&&!p->role[DEST]&&!p->role[PLACE])prior=p->role[THEME];
        }else if(chat_equal(a,"they")){
            if(p->role[ACTOR]&&(strstr(p->role[ACTOR]," and ")||lexical_nominal_plural(p->role[ACTOR]))&&!p->role[RECIP])prior=p->role[ACTOR];
        }else if(named(p->role[ACTOR])&&!p->role[RECIP]&&!p->role[THEME]&&!p->role[DEST])prior=p->role[ACTOR];
        if(prior){char *r=chat_dup(prior);ChatBuf b={0};cb_add(&b,p->source);cb_add(&b,"\n");cb_add(&b,c->source);char *proof=cb_take(&b);if(!r||!proof){free(r);free(proof);return false;}free(c->role[ACTOR]);c->role[ACTOR]=r;free(c->source);c->source=proof;}
    }return true;
}
/* Build a bounded coordinated clause group before publishing any frame.
 * The second clause must license its own finite predicate or inherit
 * only the explicit actor of an asserted, nonnegative first clause.
 * A disjunction and an object enumeration do not license extra facts. */
#define DG_CHAIN 12
typedef struct {Clause clauses[DG_CHAIN];size_t n;} ClauseChain;
static void chain_free(ClauseChain *c){
    for(size_t i=0;i<c->n;i++)clause_free(&c->clauses[i]);
    *c=(ClauseChain){0};
}
static bool chain_parse(const Knowledge *k,const Tokens *t,size_t a,size_t z,const char *shared,const char *source,ClauseChain *out,unsigned depth,unsigned *budget){
    if(a>=z||depth==DG_CHAIN||!*budget)return false;
    --*budget;
    for(size_t i=a+1;i+1<z;i++)if(!t->t[i].quote&&in(t,i,"and|but|;")){
        if(!*budget)break;
        --*budget;
        Clause left={0};ClauseChain right={0};
        if(!clause(k,t,a,i,shared,source,&left))continue;
        if(left.scope!=S_ASSERT||left.speech||left.role[COMP]||left.role[PURPOSE]){clause_free(&left);continue;}
        bool ok=chain_parse(k,t,i+1,z,NULL,source,&right,depth+1,budget);
        if(!ok&&!left.negative&&left.role[ACTOR]&&!eq(t,i,";"))
            ok=chain_parse(k,t,i+1,z,left.role[ACTOR],source,&right,depth+1,budget);
        if(ok&&right.n<DG_CHAIN){
            out->clauses[0]=left;
            for(size_t j=0;j<right.n;j++)out->clauses[j+1]=right.clauses[j];
            out->n=1+right.n;return true;
        }
        chain_free(&right);clause_free(&left);
    }
    if(!*budget)return false;
    Clause c={0};
    if(!clause(k,t,a,z,shared,source,&c))return false;
    out->clauses[0]=c;out->n=1;return true;
}
static bool append_chain(DocGraph *g,ClauseChain *chain){
    bool ok=true;
    for(size_t i=0;i<chain->n&&ok;i++)ok=resolve(g,&chain->clauses[i])&&append(g,&chain->clauses[i]);
    chain_free(chain);return ok;
}
/* Split only two independently finite, actual clauses. A conditional,
 * reported, modal, coordinated or negated premise is not evidence that its
 * embedded event occurred. This is document-local semantic composition,
 * not chronological inference from sentence order. */
static bool discourse_operand(const Knowledge *k,const Tokens *t,size_t a,size_t z,const char *source,Clause *c){
    if(a>=z)return false;
    for(size_t i=a;i<z;i++)if(t->t[i].quote||in(t,i,"and|or|but|if|unless|whether|although|because|before|after|when|while|that|who|which|,|;|:"))return false;
    if(!clause(k,t,a,z,NULL,source,c))return false;
    if(c->scope!=S_ASSERT||c->speech||c->role[COMP]||c->role[PURPOSE]||c->negative||!c->role[ACTOR]||pron(c->role[ACTOR])||c->tense==T_FUTURE){
        clause_free(c);return false;
    }
    return true;
}
static bool discourse_pair(const Knowledge *k,DocGraph *g,const Tokens *t,size_t z,const char *source,bool *used){
    *used=false;
    size_t split=z,comma=z;
    for(size_t i=0;i<z;i++){
        if(t->t[i].quote)return true;
        if(in(t,i,"because|before|after|when")){
            if(split!=z)return true;
            split=i;
        }
        if(eq(t,i,",")){if(comma!=z)return true;comma=i;}
    }
    if(split==z)return true;
    bool front=split==0;
    if((front&&(comma<=1||comma+1>=z))||(!front&&(comma!=z||split+1>=z)))return true;
    size_t sa=front?1:split+1,sz=front?comma:z;
    size_t ma=front?comma+1:0,mz=front?z:split;
    Clause sub={0},main={0};
    bool parsed=discourse_operand(k,t,sa,sz,source,&sub)&&discourse_operand(k,t,ma,mz,source,&main);
    EdgeKind kind=eq(t,split,"because")?EDGE_CAUSE:eq(t,split,"when")?EDGE_WHEN:EDGE_BEFORE;
    if(parsed&&kind!=EDGE_CAUSE&&(sub.tense!=T_PAST||main.tense!=T_PAST))parsed=false;
    if(!parsed){clause_free(&sub);clause_free(&main);return true;}
    if(g->n>DG_FRAMES-2||g->en==DG_FRAMES){g->limited=true;clause_free(&sub);clause_free(&main);return true;}
    char *sub_text=slice(t,sa,sz),*main_text=slice(t,ma,mz);
    if(!sub_text||!main_text){free(sub_text);free(main_text);clause_free(&sub);clause_free(&main);return false;}
    /* The governing event also retains its explicit reason/time role for
       ordinary slot queries. Preserve the original preposition for time. */
    unsigned role=kind==EDGE_CAUSE?CAUSE:TIME;
    if(main.role[role]){free(sub_text);free(main_text);clause_free(&sub);clause_free(&main);return true;}
    ChatBuf adjunct_text={0};
    if(kind!=EDGE_CAUSE){cb_add(&adjunct_text,t->t[split].word);cb_add(&adjunct_text," ");}
    cb_add(&adjunct_text,sub_text);main.role[role]=cb_take(&adjunct_text);
    if(!main.role[role]){free(sub_text);free(main_text);clause_free(&sub);clause_free(&main);return false;}
    if(g->en==g->ecap){
        size_t cap=g->ecap?g->ecap*2:16;
        DiscourseEdge *p=realloc(g->edges,cap*sizeof(*p));
        if(!p){free(sub_text);free(main_text);clause_free(&sub);clause_free(&main);return false;}
        g->edges=p;g->ecap=cap;
    }
    size_t a=g->n;
    bool ok=append(g,&sub)&&append(g,&main);
    clause_free(&sub);clause_free(&main);
    if(!ok){free(sub_text);free(main_text);return false;}
    bool reverse=eq(t,split,"before");
    DiscourseEdge edge={reverse?a+1:a,reverse?a:a+1,kind,reverse?main_text:sub_text,reverse?sub_text:main_text};
    g->edges[g->en++]=edge;*used=true;return true;
}
/* Authoring and dialogue consume the same verified edge semantics.
 * This observation describes supplied text only, never global truth. */
void doc_discourse_observation_free(DocDiscourseObservation *o){
    free(o->from);free(o->to);*o=(DocDiscourseObservation){0};
}
bool doc_discourse_observation(const Knowledge *k,const char *source,DocDiscourseObservation *o){
    *o=(DocDiscourseObservation){0};
    if(!source||!chat_is_english(source)||strlen(source)>CHAT_TEXT_MAX||strchr(source,'?'))return true;
    Tokens t;tokens(source,&t);if(t.limited)return true;
    size_t z=endpunct(&t,t.n);if(!z)return true;
    DocGraph *g=calloc(1,sizeof(*g));if(!g)return false;
    bool used=false,ok=discourse_pair(k,g,&t,z,source,&used);
    if(ok&&used&&g->en==1){
        DiscourseEdge *ed=&g->edges[0];o->from=ed->from_text;o->to=ed->to_text;ed->from_text=ed->to_text=NULL;
        o->kind=ed->kind==EDGE_CAUSE?DOC_EDGE_CAUSE:ed->kind==EDGE_BEFORE?DOC_EDGE_BEFORE:DOC_EDGE_WHEN;
    }
    doc_graph_free(g);if(!ok)doc_discourse_observation_free(o);return ok;
}
/* Fully accounted relative projections share the strict realization grammar.
 * The noun phrase remains the identity operand, not just its head. */
typedef struct {
    Clause main,relative;
    char *head,*full,*main_text,*relative_text;
    unsigned main_role,relative_role;
    bool restrictive,recognized,subject_relative;
} RelativePlan;
static void relative_free(RelativePlan *p);
static bool relative_parse(const Knowledge *k,const char *s,RelativePlan *p);
static bool relative_atomic(const Knowledge *k,const char *raw,Clause *c);
static bool relative_publish(DocGraph *g,RelativePlan *p,const char *source);
static bool sentence(const Knowledge *k,DocGraph *g,const char *s){
    Tokens t;tokens(s,&t);if(t.limited){g->limited=true;return true;}size_t z=endpunct(&t,t.n);if(!z)return true;
    bool paired=false;if(!discourse_pair(k,g,&t,z,s,&paired))return false;if(paired)return true;
    RelativePlan rp={0};
    if(!relative_parse(k,s,&rp)){relative_free(&rp);return false;}
    if(rp.recognized){bool ok=relative_publish(g,&rp,s);relative_free(&rp);return ok;}
    relative_free(&rp);
    unsigned budget=512;
    /* A paired, nonrestrictive subject relative binds the same NP in
     * both clauses: 'Neri, who measured X, inspected Y'. A restrictive
     * relative, condition, quotation or missing relative predicate is
     * not converted into an independent assertion. */
    for(size_t i=1;i+4<z;i++)if(eq(&t,i,",")&&np(&t,0,i)&&in(&t,i+1,"who|which")){
        size_t j=i+2;while(j<z&&!eq(&t,j,","))j++;
        if(j+1>=z||j<=i+2)break;
        char *sub=slice(&t,0,i);if(!sub)return false;
        ClauseChain relative={0},main={0};
        bool parsed=chain_parse(k,&t,i+2,j,sub,s,&relative,0,&budget)&&chain_parse(k,&t,j+1,z,sub,s,&main,0,&budget);
        free(sub);
        if(parsed){
            bool valid=true;
            /* A condition in the relative must not be promoted; the
             * whole source is retained and only licensed frames used. */
            for(size_t k2=0;k2<relative.n;k2++)if(relative.clauses[k2].scope!=S_ASSERT||relative.clauses[k2].speech)valid=false;
            for(size_t k2=0;k2<main.n;k2++)if(main.clauses[k2].scope==S_CONDITION||main.clauses[k2].scope==S_REPORT)valid=false;
            if(valid){bool ok=append_chain(g,&relative)&&append_chain(g,&main);chain_free(&relative);chain_free(&main);return ok;}
        }
        chain_free(&relative);chain_free(&main);break;
    }
    ClauseChain chain={0};if(chain_parse(k,&t,0,z,NULL,s,&chain,0,&budget))return append_chain(g,&chain);
    /* Apposition is only normalized for a paired comma-delimited NP.
       The alias stays attached to the explicit participant. */
    for(size_t i=1;i+3<z;i++)if(eq(&t,i,",")&&np(&t,0,i)){
        size_t j=i+1;while(j<z&&!eq(&t,j,","))j++;
        if(j+1>=z||!np(&t,i+1,j))break;
        char *sub=slice(&t,0,i);
        if(!sub)return false;
        bool ok=chain_parse(k,&t,j+1,z,sub,s,&chain,0,&budget);free(sub);
        if(ok){
            for(size_t k2=0;k2<chain.n&&ok;k2++){
                /* An alias is not transferable to a different actor
                 * introduced by coordination. */
                if(k2==0||(chain.clauses[0].role[ACTOR]&&same(chain.clauses[k2].role[ACTOR],chain.clauses[0].role[ACTOR]))){
                    chain.clauses[k2].alias=slice(&t,i+1,j);ok=chain.clauses[k2].alias!=NULL;
                }
            }
            if(ok)return append_chain(g,&chain);
            chain_free(&chain);return false;
        }
        break;
    }
    return true;
}
/* Identity compilation is performed after all source frames are present.
 * A new competing description can therefore prevent an earlier tentative
 * link from being selected. No gender or occupational knowledge is guessed. */
static bool definite(const char *s){return s&&strlen(s)>4&&tolower((unsigned char)s[0])=='t'&&tolower((unsigned char)s[1])=='h'&&tolower((unsigned char)s[2])=='e'&&s[3]==' ';}
static bool indefinite(const char *s){return s&&bare(s)!=s&&!definite(s);}
static bool description(const char *s){
    if(!s||bare(s)==s||strlen(s)>160)return false;
    Tokens t;tokens(s,&t);
    if(t.limited||t.n<2||!np(&t,0,t.n))return false;
    for(size_t i=0;i<t.n;i++)if(in(&t,i,"and|or|but|of|to|in|on|at|with|from|by|not|never|no|other|another|former|future|possible|alleged|only|each|every|all|some|any|who|which|that|than")||adverb(t.t[i].word))return false;
    return true;
}
static bool copular_identity(const Clause *c){
    return chat_equal(c->lemma,"be")&&!c->aspect&&description(c->role[THEME])&&
        !c->role[RECIP]&&!c->role[DEST]&&!c->role[ORIGIN]&&!c->role[PLACE]&&!c->role[CAUSE]&&!c->role[MANNER]&&!c->role[TOOL];
}
static int identity_order(const char *a,const char *b){
    for(;*a&&*b;a++,b++){
        int x=tolower((unsigned char)*a),y=tolower((unsigned char)*b);if(x!=y)return x-y;
    }
    return (unsigned char)*a-(unsigned char)*b;
}
static int description_order(const char *a,unsigned t,const char *b,unsigned u){
    int c=identity_order(bare(a),bare(b));return c?c:t<u?-1:t>u?1:0;
}
static int binding_order(const void *a,const void *b){
    const IdentityBinding *x=a,*y=b;
    int c=description_order(x->description,x->tense,y->description,y->tense);
    return c?c:identity_order(x->name,y->name);
}
static size_t identity_group_find(const DocGraph *g,const char *s,unsigned t){
    if(!s)return SIZE_MAX;
    size_t a=0,z=g->groupn;
    while(a<z){
        size_t m=a+(z-a)/2;const IdentityGroup *x=&g->groups[m];
        int c=description_order(s,t,x->description,x->tense);
        if(c<0)z=m;else if(c>0)a=m+1;else return m;
    }
    return SIZE_MAX;
}
static bool identity_build(DocGraph *g){
    if(!g->n)return true;
    g->identities=calloc(g->n*2,sizeof(*g->identities));if(!g->identities)return false;
    for(size_t i=0;i<g->n;i++){
        const Clause *c=&g->v[i];
        if(c->scope!=S_ASSERT||c->speech||!named(c->role[ACTOR])||c->tense==T_FUTURE)continue;
        if(description(c->alias))g->identities[g->idn++]=(IdentityBinding){c->role[ACTOR],c->alias,c->source,c->tense,false,false};
        if(copular_identity(c))g->identities[g->idn++]=(IdentityBinding){c->role[ACTOR],c->role[THEME],c->source,c->tense,c->negative,false};
    }
    if(!g->idn)return true;
    g->groups=calloc(g->idn,sizeof(*g->groups));if(!g->groups)return false;
    qsort(g->identities,g->idn,sizeof(*g->identities),binding_order);
    for(size_t a=0;a<g->idn;){
        const IdentityBinding *head=&g->identities[a];size_t z=a+1;
        while(z<g->idn&&!description_order(head->description,head->tense,g->identities[z].description,g->identities[z].tense))z++;
        IdentityGroup *x=&g->groups[g->groupn++];
        *x=(IdentityGroup){head->description,NULL,NULL,head->tense,a,z,g->limited};
        for(size_t i=a;i<z;){
            size_t j=i+1;while(j<z&&!identity_order(g->identities[i].name,g->identities[j].name))j++;
            bool denied=false;const IdentityBinding *positive=NULL;
            for(size_t k=i;k<j;k++)if(g->identities[k].denied)denied=true;else if(!positive)positive=&g->identities[k];
            if(positive){
                if(!x->name){x->name=positive->name;x->source=positive->source;}
                else x->ambiguous=true;
                if(denied){x->ambiguous=true;for(size_t k=i;k<j;k++)g->identities[k].opposed=true;}
            }
            i=j;
        }
        a=z;
    }
    /* One pass over source role occurrences records additional competing
       indefinite introductions. Lookup then needs no whole-graph rescan. */
    for(size_t i=0;i<g->n;i++){
        const Clause *c=&g->v[i];if(c->scope!=S_ASSERT||c->speech||c->negative)continue;
        for(size_t j=0;j<ROLE_N;j++)if(indefinite(c->role[j])){
            if(j==THEME&&copular_identity(c)&&named(c->role[ACTOR]))continue;
            size_t k=identity_group_find(g,c->role[j],c->tense);
            if(k!=SIZE_MAX)g->groups[k].ambiguous=true;
        }
    }
    return true;
}
bool doc_graph_build(const Knowledge *k,const char *body,DocGraph **out){
    *out=NULL;DocGraph *g=calloc(1,sizeof(*g));if(!g)return false;g->lexicon=k->lexicon;
    const char *a=body,*p=body;bool quote=false,ok=true;
    while(*p&&ok){
        if(quote_at(p)){quote=!quote;p+=quote_width(p);continue;}
        bool boundary=!quote&&(*p=='\n'||((*p=='.'||*p=='!'||*p=='?')&&(!p[1]||isspace((unsigned char)p[1]))));
        if(boundary){char *s=chat_slice(a,(size_t)(p-a));if(!s){ok=false;break;}if(*p!='?'&&chat_is_english(s))ok=sentence(k,g,s);free(s);a=p+1;}
        p++;
    }
    if(ok&&p>a&&!quote){char *s=chat_slice(a,(size_t)(p-a));ok=s&&(!chat_is_english(s)||sentence(k,g,s));free(s);}
    if(quote)g->limited=true;
    if(ok)ok=identity_build(g);
    if(!ok){doc_graph_free(g);return false;}*out=g;return true;
}
/* Query inversion uses the same predicate and adjunct parser. It binds
 * only explicit coordinates; it cannot create a missing participant. */
typedef struct {Clause c;int ask;char *class_name;bool polar,open,passive,count,person;} DQuery;
static void dg_query_free(DQuery *q){clause_free(&q->c);free(q->class_name);*q=(DQuery){0};}
/* Preserve the literal participant, canonical candidate and proof
 * separately. Ambiguity blocks only matching coordinates, not unrelated
 * facts. Descriptions with an independent indefinite introduction do not
 * license a unique person merely because one named member is known. */
typedef enum {IDREF_NONE,IDREF_MATCH,IDREF_AMBIGUOUS} RefMatch;
typedef struct {const char *docs[2*ROLE_N+2];size_t n;const char *predicate_a,*predicate_b,*class_term,*class_name;bool category_count;} IdentityProof;
typedef struct {const char *name,*source;bool ambiguous;} RefTarget;
static void identity_proof(IdentityProof *p,const char *source){
    if(!p||!source)return;
    for(size_t i=0;i<p->n;i++)if(chat_equal(p->docs[i],source))return;
    if(p->n<sizeof(p->docs)/sizeof(*p->docs))p->docs[p->n++]=source;
}
static bool binding_denied(const IdentityBinding *b){return b->opposed;}
static RefTarget referent(const DocGraph *g,const char *s,unsigned t){
    RefTarget r={0};if(!definite(s))return r;
    size_t i=identity_group_find(g,s,t);
    if(i!=SIZE_MAX){const IdentityGroup *x=&g->groups[i];r=(RefTarget){x->name,x->source,x->ambiguous};}
    return r;
}
static bool named_candidate(const DocGraph *g,const char *label,const char *name,unsigned tense){
    if(!definite(label)||!name)return false;
    size_t k=identity_group_find(g,label,tense);
    if(k==SIZE_MAX)return false;
    const IdentityGroup *x=&g->groups[k];size_t a=x->begin,z=x->end;
    while(a<z){size_t m=a+(z-a)/2;int c=identity_order(name,g->identities[m].name);if(c>0)a=m+1;else z=m;}
    for(;a<x->end&&!identity_order(name,g->identities[a].name);a++)if(!g->identities[a].denied)return true;
    return false;
}
/* A short definite reference binds to a restrictive description only
 * when the document supplies one unambiguous relative referent. Literal
 * full descriptions never collapse to the same noun head. */
static RefMatch relative_match(const DocGraph *g,const char *a,const char *b,IdentityProof *proof){
    if(!g->relative_count||!a||!b)return IDREF_NONE;
    const char *head=NULL,*full=NULL,*source=NULL;
    for(size_t i=0;i<g->n;i++){
        const Clause *c=&g->v[i];if(!c->relative_full)continue;
        if(same(c->relative_full,a)&&definite(b)&&same(c->relative_head,b)){head=c->relative_head;full=c->relative_full;source=c->source;break;}
        if(same(c->relative_full,b)&&definite(a)&&same(c->relative_head,a)){head=c->relative_head;full=c->relative_full;source=c->source;break;}
    }
    if(!head)return IDREF_NONE;
    for(size_t i=0;i<g->n;i++){
        const Clause *c=&g->v[i];if(c->relative_full&&same(c->relative_head,head)&&!same(c->relative_full,full))return IDREF_AMBIGUOUS;
        /* An unattached repetition may denote the same object or a
           different one; do not manufacture a unique binding. */
        for(size_t r=0;r<ROLE_N;r++)if((r==ACTOR||r==THEME||r==RECIP||r==DEST||r==ORIGIN) && c->role[r]&&same(c->role[r],head))return IDREF_AMBIGUOUS;
    }
    identity_proof(proof,source);return IDREF_MATCH;
}
static RefMatch identity_match(const DocGraph *g,const char *a,const char *b,unsigned tense,IdentityProof *proof){
    if(!a||!b)return a==b?IDREF_MATCH:IDREF_NONE;
    RefTarget x=referent(g,a,tense),y=referent(g,b,tense);
    if(same(a,b)){
        if(x.ambiguous||y.ambiguous)return IDREF_AMBIGUOUS;
        return IDREF_MATCH;
    }
    if(x.ambiguous||y.ambiguous){
        if(named_candidate(g,a,b,tense)||named_candidate(g,b,a,tense)||
           (x.name&&y.name&&(named_candidate(g,a,y.name,tense)||named_candidate(g,b,x.name,tense))))return IDREF_AMBIGUOUS;
        return IDREF_NONE;
    }
    if(!same(x.name?x.name:a,y.name?y.name:b))return relative_match(g,a,b,proof);
    identity_proof(proof,x.source);identity_proof(proof,y.source);
    return IDREF_MATCH;
}
static char *identity_document(const DocGraph*g,const char *source,const IdentityProof *proof){
    ChatBuf b={0};cb_add(&b,source);
    for(size_t i=0;i<proof->n;i++)if(!chat_equal(source,proof->docs[i])){
        cb_add(&b,"\nIdentity evidence (same document): ");cb_add(&b,proof->docs[i]);
    }
    if(proof->predicate_a&&proof->predicate_b)cb_fmt(&b,"\nWordNet 3.0 predicate sense: %s = %s (unique shared verb sense)",proof->predicate_a,proof->predicate_b);
    if(proof->category_count)cb_add(&b,"\nWordNet lexical taxonomy: explicit quantity belongs to the requested class.");
    if(proof->class_term&&proof->class_name){
        LexClassResult r;ChatBuf p={0};
        bool ok=lexicon_classify(g->lexicon,proof->class_term,proof->class_name,&r,&p);
        if(!ok||r!=LEX_CONFIRMED){free(p.s);free(b.s);return NULL;}
        cb_add(&b,"\n");cb_add(&b,p.s);free(p.s);
    }
    return cb_take(&b);
}
static bool predicate_match(const DocGraph*g,const char*a,const char*b,IdentityProof*proof){
    if(chat_equal(a,b))return true;
    LexSenses x,y;
    if(!lexicon_senses(g->lexicon,a,LEX_EN,LEX_VERB,&x)||!lexicon_senses(g->lexicon,b,LEX_EN,LEX_VERB,&y)||
       x.limited||y.limited||x.n!=1||y.n!=1||x.id[0]!=y.id[0])return false;
    if(proof){proof->predicate_a=a;proof->predicate_b=b;}
    return true;
}
static bool participant_role(size_t role){return role==ACTOR||role==THEME||role==RECIP||role==DEST||role==ORIGIN||role==TOOL||role==PLACE;}
static RefMatch role_match(const DocGraph *g,size_t role,const char *a,const char *b,unsigned t,IdentityProof *proof){
    return participant_role(role)?identity_match(g,a,b,t,proof):same(a,b)?IDREF_MATCH:IDREF_NONE;
}
static RefMatch query_match(const DocGraph *g,const Clause *c,const DQuery *q,IdentityProof *proof){
    const Clause *x=&q->c;
    if(!q->open&&!predicate_match(g,c->lemma,x->lemma,proof))return IDREF_NONE;
    if(x->tense!=T_ANY&&c->tense!=x->tense)return IDREF_NONE;
    if((x->aspect&(A_PROGRESS|A_PERFECT))!=(c->aspect&(A_PROGRESS|A_PERFECT)))return IDREF_NONE;
    if(q->passive&&!(c->aspect&A_PASSIVE))return IDREF_NONE;
    if(x->complement&&x->complement!=c->complement)return IDREF_NONE;
    bool ambiguous=false;
    for(size_t i=0;i<ROLE_N;i++)if(x->role[i]){
        RefMatch m=role_match(g,i,c->role[i],x->role[i],c->tense,proof);
        if(i==ACTOR&&m==IDREF_NONE&&same(c->alias,x->role[i])&&!definite(x->role[i]))m=IDREF_MATCH;
        if(m==IDREF_NONE)return IDREF_NONE;
        if(m==IDREF_AMBIGUOUS)ambiguous=true;
    }
    return ambiguous?IDREF_AMBIGUOUS:IDREF_MATCH;
}
static bool class_matches(const DocGraph*g,const char *value,const char *name,IdentityProof*proof){
    if(!name||!*name)return true;
    const char *b=bare(value),*p=strrchr(b,' ');
    if(same(b,name)||lexical_noun_equal(p?p+1:b,name))return true;
    /* Taxonomic substitution uses only the complete explicit noun phrase.
       Never use the final noun alone: toy car and former president are
       not licensed by the bare heads. No named entity classification. */
    if(named(value)||!*b)return false;
    LexClassResult r;
    if(!lexicon_classify(g->lexicon,b,name,&r,NULL)||r!=LEX_CONFIRMED)return false;
    if(proof){proof->class_term=b;proof->class_name=name;}
    return true;
}
static const char *answer_role(const Clause *c,const DQuery *q){
    if(q->open)return c->action;
    if(q->ask==PLACE)return c->role[PLACE]?c->role[PLACE]:c->role[DEST]?c->role[DEST]:c->role[ORIGIN];
    if(q->ask==MANNER)return c->role[MANNER]?c->role[MANNER]:c->role[TOOL];
    if(q->ask==CAUSE)return c->role[CAUSE]?c->role[CAUSE]:c->role[PURPOSE];
    if(q->ask==THEME&&!c->role[THEME]&&!q->class_name&&!q->count&&!q->person)return c->role[COMP];
    if(q->ask>=0&&q->ask<ROLE_N)return c->role[q->ask];
    return NULL;
}
static bool set_focus(DocAnswer *a,const char *s){
    if(!s||pron(s)||a->focus_ambiguous)return true;
    if(a->focus&&!same(a->focus,s)){free(a->focus);a->focus=NULL;a->focus_ambiguous=true;return true;}
    if(!a->focus){a->focus=chat_dup(s);return a->focus!=NULL;}return true;
}
static bool same_fact(const DocGraph *g,const Clause *a,const Clause *b){
    if(!predicate_match(g,a->lemma,b->lemma,NULL)||a->tense!=b->tense||a->complement!=b->complement||(a->aspect&(A_PROGRESS|A_PERFECT))!=(b->aspect&(A_PROGRESS|A_PERFECT)))return false;
    for(size_t i=0;i<ROLE_N;i++)if((a->role[i]||b->role[i])&&role_match(g,i,a->role[i],b->role[i],a->tense,NULL)!=IDREF_MATCH)return false;
    return true;
}
/* Exact explicit quantity only; no inferred count from a list. */
static char *quantity(const DocGraph*g,const char *value,const char *name,IdentityProof*proof){
    if(!value||!name)return NULL;
    Tokens t;tokens(value,&t);
    size_t a=0;
    while(a<t.n){
        size_t z=a;while(z<t.n&&!in(&t,z,"and|,"))z++;
        if(z>a+1){
            size_t j=a;
            while(j<z-1&&(isdigit((unsigned char)t.t[j].word[0])||one(t.t[j].word,"one|two|three|four|five|six|seven|eight|nine|ten|eleven|twelve|thirteen|fourteen|fifteen|sixteen|seventeen|eighteen|nineteen|twenty|hundred|thousand|million|zero")))j++;
            if(j>a){
                if(lexical_noun_equal(t.t[z-1].word,name))return slice(&t,a,j);
                /* For graph-backed classification, the exact complete
                   noun phrase is used, not its head or an invented sum. */
                char *term=slice(&t,j,z);
                if(!term)return NULL;
                LexClassResult r;bool ok=lexicon_classify(g->lexicon,term,name,&r,NULL);
                free(term);
                if(ok&&r==LEX_CONFIRMED){
                    /* The original value is retained in the evidence;
                       no dangling pointers to the sliced term. */
                    if(proof)proof->category_count=true;
                    return slice(&t,a,j);
                }
            }
        }
        a=z+1;
    }
    return NULL;
}
/* Class-constrained questions are bound only to explicitly described
 * participant classes. A named entity is not classified from its name. */
static bool described_class(const DocGraph *g,const Clause *c,const char *value,const char *name,IdentityProof *proof){
    const char *classified=value;
    if(g->relative_count)for(size_t i=0;i<g->n;i++)if(g->v[i].relative_full&&same(g->v[i].relative_full,value)){classified=g->v[i].relative_head;identity_proof(proof,g->v[i].source);break;}
    if(class_matches(g,classified,name,proof))return true;
    RefTarget target=referent(g,value,c->tense);
    if(target.ambiguous)return false;
    const char *actual=target.name?target.name:value;
    for(size_t i=0;i<g->idn;i++){
        const IdentityBinding *b=&g->identities[i];
        if(!b->denied&&b->tense==c->tense&&same(b->name,actual)&&!binding_denied(b)&&class_matches(g,b->description,name,proof)){
            identity_proof(proof,b->source);identity_proof(proof,target.source);return true;
        }
    }
    return false;
}
static bool collect(const DocGraph *g,const DQuery *q,Evidence *e,DocAnswer *r){
    bool possible=false,exact=false;
    for(size_t i=0;i<g->n;i++){
        const Clause *c=&g->v[i];IdentityProof proof={0};
        RefMatch m=query_match(g,c,q,&proof);
        if(m==IDREF_NONE)continue;
        if(c->projection)r->semantic_used=true;
        if(c->scope!=q->c.scope||(c->scope!=S_ASSERT&&(c->scope!=S_MODAL||strcmp(c->modal_word,q->c.modal_word)))){possible=true;continue;}
        if(m==IDREF_AMBIGUOUS){r->identity_blocked=true;continue;}
        const char *val=q->polar?(c->negative==q->c.negative?"一致":"反証"):answer_role(c,q);
        if(!val||(!q->polar&&(c->negative!=q->c.negative||(!q->count&&!described_class(g,c,val,q->class_name,&proof))||(q->ask==ACTOR&&pron(val)))))continue;
        if(q->polar&&c->negative!=q->c.negative){
            bool extra=false;for(size_t role=THEME;role<ROLE_N;role++)if(c->role[role]&&!q->c.role[role])extra=true;
            if(extra)continue;
        }
        if(!q->polar&&!q->open&&(q->ask==ACTOR||q->ask==RECIP||(q->ask==THEME&&q->person))){
            RefTarget target=referent(g,val,c->tense);
            if(target.ambiguous){r->identity_blocked=true;continue;}
            if(target.name){val=target.name;identity_proof(&proof,target.source);}
        }
        char *qty=q->count?quantity(g,val,q->class_name,&proof):NULL;
        if(q->count&&!qty)continue;
        if(qty)val=qty;
        if(!q->polar)for(size_t j=0;j<g->n;j++)if(g->v[j].scope==S_ASSERT&&g->v[j].negative!=c->negative&&same_fact(g,c,&g->v[j])){r->conflict=true;break;}
        exact=true;r->handled=true;r->polar=q->polar;
        const char *shown=q->polar||q->ask!=THEME||q->open||c->speech?val:bare(val);
        char *literal=NULL;
        if(!q->polar&&c->role[COMP]&&val==c->role[COMP]){
            if(c->complement==C_DECLARATIVE&&strlen(val)>5)shown=val+5;
            else if(c->complement==C_QUOTATION){size_t n=strlen(val),w=quote_width(val);if(n>2*w){literal=chat_slice(val+w,n-2*w);if(!literal){free(qty);return false;}shown=literal;}}
        }
        if(c->role[COMP]||c->role[PURPOSE]||c->role[TOPIC])r->semantic_used=true;
        char *document=identity_document(g,c->source,&proof);
        bool added=document&&(r->conflict||evidence_add(e,shown,"提示資料（節・参与者）",document,"docgraph-v2"));
        free(literal);free(document);free(qty);if(!added)return false;
        if(proof.n)r->identity_used=true;
        if(proof.predicate_a||proof.class_term||proof.category_count)r->lexical_used=true;
        const char *focus=q->ask==ACTOR?c->role[ACTOR]:q->c.role[ACTOR]?q->c.role[ACTOR]:c->role[ACTOR];
        RefTarget f=referent(g,focus,c->tense);
        if(!set_focus(r,f.name&&!f.ambiguous?f.name:focus))return false;
    }
    if(r->identity_blocked){r->handled=r->blocked=true;if(e->n)r->conflict=true;}
    if(r->conflict||r->identity_blocked){evidence_free(e);free(r->focus);r->focus=NULL;}
    if(possible&&!exact&&!e->n){r->blocked=true;r->handled=true;}
    return true;
}
/* The anchor is parsed as a proposition, then bound to explicit edges.
 * Missing constraints do not manufacture an ordering; contradictory source
 * propositions block the result. No transitive causation is assumed. */
static RefMatch edge_anchor_match(const DocGraph *g,const Clause *c,const Clause *q,IdentityProof *proof){
    if(c->scope!=S_ASSERT||c->negative!=q->negative||(q->tense!=T_ANY&&c->tense!=q->tense)||!predicate_match(g,c->lemma,q->lemma,proof)||
       (c->aspect&(A_PROGRESS|A_PERFECT))!=(q->aspect&(A_PROGRESS|A_PERFECT)))return IDREF_NONE;
    bool ambiguity=false;
    for(size_t i=0;i<ROLE_N;i++)if(q->role[i]){
        RefMatch m=role_match(g,i,c->role[i],q->role[i],c->tense,proof);
        if(m==IDREF_NONE)return IDREF_NONE;
        if(m==IDREF_AMBIGUOUS)ambiguity=true;
    }
    return ambiguity?IDREF_AMBIGUOUS:IDREF_MATCH;
}
static bool opposed(const DocGraph *g,const Clause *c){
    for(size_t i=0;i<g->n;i++){
        const Clause *p=&g->v[i];
        if(p->scope!=S_ASSERT||p->negative==c->negative||p->tense!=c->tense||!predicate_match(g,p->lemma,c->lemma,NULL)||
           (p->aspect&(A_PROGRESS|A_PERFECT))!=(c->aspect&(A_PROGRESS|A_PERFECT)))continue;
        bool equal=true;
        for(size_t j=0;j<ROLE_N;j++)if(j!=CAUSE&&j!=TIME&&((p->role[j]||c->role[j])&&role_match(g,j,p->role[j],c->role[j],c->tense,NULL)!=IDREF_MATCH))equal=false;
        if(equal)return true;
    }
    return false;
}
bool doc_graph_discourse_query(const Knowledge *k,const DocGraph *g,const char *question,Evidence *e,DocAnswer *r){
    *r=(DocAnswer){0};
    if(!g)return true;
    Tokens t;tokens(question,&t);size_t z=endpunct(&t,t.n),a=0;bool reverse=false;
    EdgeKind kind=EDGE_BEFORE;
    if(z>3&&eq(&t,0,"what")&&in(&t,1,"happened|occurred")){
        if(in(&t,2,"before|after|when")){kind=eq(&t,2,"when")?EDGE_WHEN:EDGE_BEFORE;reverse=eq(&t,2,"before");a=3;}
        else if(z>4&&eq(&t,2,"because")&&eq(&t,3,"of")){kind=EDGE_CAUSE;a=4;}
        else if(eq(&t,2,"because")){kind=EDGE_CAUSE;a=3;}
    }else if(z>2&&eq(&t,0,"what")&&eq(&t,1,"caused")){kind=EDGE_CAUSE;reverse=true;a=2;}
    if(!a)return true;
    Clause q={0};
    bool parsed=false;
    if(kind==EDGE_CAUSE&&reverse){
        /* "What caused <subject> to <base verb> ...?" is an
           infinitival anchor, not a claim about a specific tense. */
        for(size_t i=a+1;i+1<z;i++)if(eq(&t,i,"to")&&np(&t,a,i)){
            char *sub=slice(&t,a,i),*tail=slice(&t,i+1,z);ChatBuf b={0};
            if(!sub||!tail){free(sub);free(tail);return false;}
            cb_fmt(&b,"%s did %s",sub,tail);free(sub);free(tail);
            if(b.failed){free(b.s);return false;}
            Tokens st;tokens(b.s,&st);
            parsed=discourse_operand(k,&st,0,st.n,question,&q);free(b.s);
            if(parsed){q.tense=T_ANY;break;}
        }
    }else parsed=discourse_operand(k,&t,a,z,question,&q);
    if(!parsed)return true;
    r->handled=true;
    for(size_t i=0;i<g->en;i++){
        const DiscourseEdge *ed=&g->edges[i];if(ed->kind!=kind)continue;
        unsigned orientations=kind==EDGE_WHEN?2u:1u;
        for(unsigned j=0;j<orientations;j++){
            bool rev=j?!reverse:reverse;
            const Clause *anchor=&g->v[rev?ed->to:ed->from],*answer=&g->v[rev?ed->from:ed->to];
            IdentityProof proof={0};RefMatch m=edge_anchor_match(g,anchor,&q,&proof);
            if(m==IDREF_NONE)continue;
            if(m==IDREF_AMBIGUOUS){r->identity_blocked=r->blocked=true;continue;}
            if(opposed(g,anchor)||opposed(g,answer)){r->conflict=true;continue;}
            char *document=identity_document(g,anchor->source,&proof);
            bool ok=document&&evidence_add(e,rev?ed->from_text:ed->to_text,"提示資料（節間関係）",document,"discourse-edge-v2")&&set_focus(r,answer->role[ACTOR]);
            free(document);if(!ok){clause_free(&q);return false;}
            if(proof.n)r->identity_used=true;
            if(proof.predicate_a||proof.class_term)r->lexical_used=true;
        }
    }
    clause_free(&q);
    if(r->conflict||r->identity_blocked){evidence_free(e);free(r->focus);r->focus=NULL;}
    return true;
}
static bool interrogative(const Tokens *t,size_t *start,DQuery *q){
    size_t i=0;q->ask=-1;q->polar=true;
    if(in(t,i,"who|what|which|where|when|why|how|whom")){
        q->polar=false;
        if(eq(t,i,"where"))q->ask=PLACE;else if(eq(t,i,"when"))q->ask=TIME;else if(eq(t,i,"why"))q->ask=CAUSE;else if(eq(t,i,"how"))q->ask=MANNER;else if(eq(t,i,"whom"))q->ask=RECIP;else q->ask=THEME;
        i++;
        if(eq(t,0,"how")&&eq(t,1,"many")){
            q->count=true;q->ask=THEME;i++;
            size_t j=i;while(j<t->n&&!aux(t->t[j].word)&&!punct(t,j))j++;
            if(j<=i||j==t->n)return true;
            q->class_name=slice(t,i,j);if(!q->class_name)return false;i=j;
        }
        if(eq(t,0,"which")||eq(t,0,"what")){
            size_t j=i;while(j<t->n&&!aux(t->t[j].word)&&!punct(t,j))j++;
            if(j>i&&j<t->n&&aux(t->t[j].word)){q->class_name=slice(t,i,j);if(!q->class_name)return false;i=j;}
        }
    }
    *start=i;return true;
}
static bool query_np(const DocGraph *g,const Tokens *t,size_t a,size_t z){
    if(np(t,a,z))return true;
    if(!g->relative_count||a>=z)return false;
    char *v=slice(t,a,z);if(!v)return false;
    bool found=false;for(size_t i=0;i<g->n;i++)if(g->v[i].relative_full&&same(v,g->v[i].relative_full)){found=true;break;}
    free(v);return found;
}
bool doc_graph_query(const Knowledge *k,const DocGraph *g,const char *question,Evidence *e,DocAnswer *r){
    *r=(DocAnswer){0};if(!g||!g->n)return true;
    Tokens t;tokens(question,&t);size_t z=endpunct(&t,t.n);if(t.limited||!z)return true;
    DQuery pattern={0};size_t a=0;if(!interrogative(&t,&a,&pattern)){dg_query_free(&pattern);return false;}
    if(a>=z){dg_query_free(&pattern);return true;}
    bool ok=true;
    /* Subject interrogative: Who repaired the chamber? Who was
       repairing it?  No subject is invented. */
    if(!pattern.polar&&(eq(&t,0,"who")||eq(&t,0,"what")||eq(&t,0,"which"))){
        Pred p={0};
        if(predicate(k,&t,a,z,LX_BASE|LX_THIRD|LX_PAST,&p)&&
           (!aux(t.t[a].word)||p.end>a+1)&&p.end<=z){
            DQuery q={0};q.ask=(p.aspect&A_PASSIVE)?THEME:ACTOR;q.class_name=pattern.class_name?chat_dup(pattern.class_name):NULL;q.person=eq(&t,0,"who")||eq(&t,0,"whom");
            strcpy(q.c.lemma,p.lemma);q.c.tense=p.tense;q.c.aspect=p.aspect;q.c.negative=p.negative;q.c.scope=p.scope;strcpy(q.c.modal_word,p.modal_word);q.c.speech=speechverb(p.lemma);
            if(roles(k,&t,p.end,z,&q.c,NULL))ok=collect(g,&q,e,r);
            dg_query_free(&q);
            if(!ok||e->n||r->conflict||r->blocked){dg_query_free(&pattern);return ok;}
        }
    }
    /* An interrogative noun phrase can itself be the subject. Enumerate
       its boundary before the finite predicate; adoption requires the
       understood source role and explicit class description. */
    if(!pattern.polar&&!pattern.class_name&&(eq(&t,0,"which")||eq(&t,0,"what"))){
        for(size_t j=a+1;j<z&&ok;j++){
            if(!np(&t,a,j))continue;
            Pred p={0};if(!predicate(k,&t,j,z,LX_THIRD|LX_PAST|LX_BASE,&p))continue;
            DQuery q={0};q.ask=(p.aspect&A_PASSIVE)?THEME:ACTOR;q.class_name=slice(&t,a,j);
            if(!q.class_name){ok=false;break;}
            strcpy(q.c.lemma,p.lemma);q.c.tense=p.tense;q.c.aspect=p.aspect;q.c.negative=p.negative;q.c.scope=p.scope;strcpy(q.c.modal_word,p.modal_word);q.c.speech=speechverb(p.lemma);
            if(roles(k,&t,p.end,z,&q.c,NULL))ok=collect(g,&q,e,r);
            dg_query_free(&q);
        }
        if(!ok||e->n||r->conflict||r->blocked){dg_query_free(&pattern);return ok;}
    }
    if(!aux(t.t[a].word)){dg_query_free(&pattern);return true;}
    /* Inverted clause: enumerate the grammatical subject boundary, but
       only adopt a parse whose exact participant and predicate match
       source-local evidence. */
    for(size_t i=a+2;i<=z&&ok;i++){
        if(!query_np(g,&t,a+1,i))continue;
        char *subject=slice(&t,a+1,i);if(!subject){ok=false;break;}
        ChatBuf b={0};cb_add(&b,subject);cb_add(&b," ");cb_add(&b,t.t[a].word);
        if(i<z){char *tail=slice(&t,i,z);if(!tail){free(subject);free(b.s);ok=false;break;}cb_add(&b," ");cb_add(&b,tail);free(tail);}
        char *raw=cb_take(&b);Tokens st;if(raw)tokens(raw,&st);Clause c={0};
        /* Analyze the inverted predicate directly at its known position;
           a noun inside the subject must never become the verb. */
        if(raw){
            size_t pos=i-a-1;Pred p={0};
            if(predicate(k,&st,pos,st.n,LX_BASE|LX_THIRD|LX_PAST,&p)){
                strcpy(c.lemma,p.lemma);c.tense=p.tense;c.aspect=p.aspect;c.negative=p.negative;c.scope=p.scope;strcpy(c.modal_word,p.modal_word);c.speech=speechverb(p.lemma);
                if((p.aspect&A_PASSIVE))c.role[THEME]=chat_dup(subject);else c.role[ACTOR]=chat_dup(subject);
                size_t tail=st.n;int ask=pattern.ask;
                if(!pattern.polar&&tail>p.end&&in(&st,tail-1,"from|to|by|with")){
                    if(eq(&st,tail-1,"from"))ask=ORIGIN;
                    else if(eq(&st,tail-1,"by"))ask=ACTOR;
                    else if(eq(&st,tail-1,"with"))ask=TOOL;
                    else ask=c.speech?RECIP:DEST;
                    tail--;
                }
                if((c.role[ACTOR]||c.role[THEME])&&roles(k,&st,p.end,tail,&c,NULL)){
                    DQuery q={0};q.c=c;c=(Clause){0};q.ask=ask;q.polar=pattern.polar;q.open=!q.polar&&eq(&t,0,"what")&&chat_equal(q.c.lemma,"do")&&!q.c.role[THEME];
                    q.class_name=pattern.class_name?chat_dup(pattern.class_name):NULL;q.count=pattern.count;q.person=eq(&t,0,"who")||eq(&t,0,"whom");
                    /* A pro-verb is a missing embedded action, not an
                       assertion that the source action was 'do'. */
                    if(!q.polar&&eq(&t,0,"what")&&!q.class_name){
                        if(q.c.role[COMP]&&chat_equal(q.c.role[COMP],"to do")){
                            free(q.c.role[COMP]);q.c.role[COMP]=NULL;q.ask=COMP;
                            if(q.c.speech&&q.c.role[THEME]&&!q.c.role[RECIP]){q.c.role[RECIP]=q.c.role[THEME];q.c.role[THEME]=NULL;}
                        }else if(q.c.role[PURPOSE]&&(chat_equal(q.c.role[PURPOSE],"to do")||chat_equal(q.c.role[PURPOSE],"in order to do")||chat_equal(q.c.role[PURPOSE],"so as to do"))){
                            free(q.c.role[PURPOSE]);q.c.role[PURPOSE]=NULL;q.ask=PURPOSE;
                        }
                    }
                    if(q.c.speech&&q.ask==THEME&&q.c.role[THEME]&&!q.c.role[RECIP]){q.c.role[RECIP]=q.c.role[THEME];q.c.role[THEME]=NULL;}
                    if((p.aspect&A_PASSIVE)&&q.ask==THEME&&eq(&t,0,"who"))q.ask=ACTOR;
                    ok=collect(g,&q,e,r);
                    dg_query_free(&q);
                }
            }
        }
        clause_free(&c);free(subject);free(raw);
    }
    dg_query_free(&pattern);return ok;
}
bool doc_graph_identity_query(const Knowledge *k,const DocGraph *g,const char *question,Evidence *e,DocAnswer *r){
    *r=(DocAnswer){0};
    if(!g||(!g->idn&&!g->lexicon))return true;
    return doc_graph_query(k,g,question,e,r);
}

/* A constructive clause surface has a stricter contract than extraction:
 * all tokens must bind to an explicit subject, finite chain, or role.
 * In particular, it may not silently drop adverbs, modality, articles or
 * an embedded clause to manufacture a new grammatical sentence. */
static bool participant(const char *s){
    if(!s||!*s)return false;
    Tokens t;tokens(s,&t);
    if(t.limited||!np(&t,0,t.n))return false;
    for(size_t i=0;i<t.n;i++)if(in(&t,i,"and|or|but|to|in|at|on|from|with|by|of|not|no|any|never|every|each|either|neither|all|some|only|also|that|when|where|who|which")||adverb(t.t[i].word))return false;
    return true;
}
static const char *pron_case(const char *s,bool nominative){
    static const struct{const char *sub,*obj;} map[]={{"I","me"},{"he","him"},{"she","her"},{"we","us"},{"they","them"},{"you","you"},{"it","it"}};
    for(size_t i=0;i<sizeof(map)/sizeof(*map);i++)if(chat_equal(s,map[i].sub)||chat_equal(s,map[i].obj))return nominative?map[i].sub:map[i].obj;
    return s;
}
static bool contextual_role(const char *s){
    if(!s)return false;
    if(pron_case(s,true)!=s)return true;
    Tokens t;tokens(s,&t);
    for(size_t i=0;i<t.n;i++)if(in(&t,i,"my|your|our|his|her|its|their|this|that|these|those|here|there|today|yesterday|tomorrow|now|then"))return true;
    return false;
}
static bool subject_surface(ChatBuf *b,const char *s,bool subject){
    s=pron_case(s,subject);size_t n=strlen(s);if(!n)return false;
    bool det=(n>2&&tolower((unsigned char)s[0])=='a'&&s[1]==' ')||(n>3&&tolower((unsigned char)s[0])=='a'&&tolower((unsigned char)s[1])=='n'&&s[2]==' ')||(n>4&&tolower((unsigned char)s[0])=='t'&&tolower((unsigned char)s[1])=='h'&&tolower((unsigned char)s[2])=='e'&&s[3]==' ');
    char first=(char)(subject?toupper((unsigned char)s[0]):det?tolower((unsigned char)s[0]):s[0]);
    return cb_addn(b,&first,1)&&cb_add(b,s+1);
}
static int agreement(const char *s){
    /* 1 first-person singular, 2 second/plural, 3 third singular. */
    s=pron_case(s,true);
    if(chat_equal(s,"I"))return 1;
    if(one(s,"you|we|they"))return 2;
    if(one(s,"he|she|it"))return 3;
    Tokens t;tokens(s,&t);if(!t.n||t.limited)return 0;
    if(in(&t,0,"a|an|this|that"))return 3;
    if(in(&t,0,"these|those"))return 2;
    if(isupper((unsigned char)*t.t[0].a)&&!eq(&t,0,"the")&&!isdigit((unsigned char)*t.t[0].a))return 3;
    int number=lexical_nominal_number(t.t[t.n-1].word);return number==2?2:number==1?3:0;
}
/* A semantic equality check also requires grammatical agreement of
 * the finite chain. In particular, a wrong auxiliary is not licensed
 * just because the parser recovered the intended roles. */
static bool finite_agreement(const Knowledge *k,const Tokens *t,const Pred *p,const char *subject){
    int person=agreement(subject);if(!person)return false;
    if(p->head>=t->n)return false;
    if(in(t,p->head,"was|wasn't"))return person!=2;
    if(in(t,p->head,"were|weren't"))return person==2;
    if(p->tense==T_PAST||p->tense==T_FUTURE||p->scope==S_MODAL)return true;
    if(in(t,p->head,"is|isn't|has|hasn't|does|doesn't"))return person==3;
    if(eq(t,p->head,"am"))return person==1;
    if(in(t,p->head,"are|aren't"))return person==2;
    if(in(t,p->head,"have|haven't|do|don't"))return person!=3;
    LexVerb check={0};return verb(k,t,p->head,person==3?LX_THIRD:LX_BASE,&check);
}
static bool strict_role_match(const Tokens *t,size_t a,size_t z,const char *value,size_t *next){
    Tokens v;tokens(value,&v);if(v.limited||!v.n||a+v.n>z)return false;
    for(size_t j=0;j<v.n;j++)if(strcmp(t->t[a+j].word,v.t[j].word))return false;
    *next=a+v.n;return true;
}
static bool strict_clause(const Knowledge *k,const char *s,Clause *c,Pred *p,char original[80]){
    Tokens t;tokens(s,&t);size_t z=endpunct(&t,t.n);if(!z||t.limited)return false;
    for(size_t i=0;i<z;i++)if(t.t[i].quote||punct(&t,i)||in(&t,i,"and|or|but|although|unless|if|whether|which|who|that|notwithstanding"))return false;
    if(!clause(k,&t,0,z,NULL,s,c))return false;
    if(!participant(c->role[ACTOR])||!participant(c->role[THEME])||c->role[COMP]||c->role[PURPOSE]||c->role[TOPIC]||c->speech||c->alias||c->scope==S_REPORT||c->scope==S_CONDITION||c->role[CAUSE]||c->role[MANNER]||one(c->lemma,"be|have|do|lack|resemble|fit|cost|weigh|contain|comprise|mean|suit|belong|exist|seem|become|remain|own|possess|know"))goto bad;
    const char *subject=c->role[(c->aspect&A_PASSIVE)?THEME:ACTOR];size_t pi=0;
    if(!strict_role_match(&t,0,z,subject,&pi)||pi>=z||!predicate(k,&t,pi,z,LX_BASE|LX_PAST|LX_THIRD,p)||p->modified||strcmp(c->lemma,p->lemma)||p->negative!=c->negative||p->aspect!=c->aspect)goto bad;
    if(!finite_agreement(k,&t,p,subject))goto bad;
    if(!p->negative&&in(&t,pi,"do|does|did"))goto bad;
    if((c->negative||c->scope!=S_ASSERT)&&((bare(c->role[ACTOR])!=c->role[ACTOR]&&tolower((unsigned char)*c->role[ACTOR])=='a')||(bare(c->role[THEME])!=c->role[THEME]&&tolower((unsigned char)*c->role[THEME])=='a')))goto bad; /* emphatic do */
    /* Reject a second viable finite boundary. This deliberately gives
       priority to neither a noun/verb homograph nor the earliest scan. */
    for(size_t i=1;i<pi;i++){
        Pred v={0};if(!np(&t,0,i)||!predicate(k,&t,i,z,LX_PAST|LX_THIRD,&v)||v.end>=pi)continue;
        char *candidate=slice(&t,0,i);bool plausible=participant(candidate);free(candidate);
        if(plausible)goto bad;
    }
    size_t a=p->end;bool used[ROLE_N]={false};used[(c->aspect&A_PASSIVE)?THEME:ACTOR]=true;
    while(a<z){
        bool found=false;
        for(unsigned r=0;r<ROLE_N;r++)if(!used[r]&&c->role[r]){
            size_t start=a,end=0;
            if(r==ACTOR&&(c->aspect&A_PASSIVE)){if(!eq(&t,start,"by"))continue;start++;}
            if(r==RECIP){if(eq(&t,start,"to"))start++;else if(!c->speech||!c->role[COMP])continue;}
            if(strict_role_match(&t,start,z,c->role[r],&end)){used[r]=true;a=end;found=true;break;}
        }
        if(!found)goto bad;
    }
    for(unsigned r=0;r<ROLE_N;r++)if(c->role[r]&&!used[r])goto bad;
    strcpy(original,t.t[p->lexpos].word);return true;
bad:clause_free(c);return false;
}
static bool add_inflected(const Knowledge *k,ChatBuf *b,const char *lemma,unsigned form,int person,const char *observed){
    if(form==LX_BASE)return cb_add(b,lemma);
    if(!strcmp(lemma,"be")&&form==LX_PAST)return cb_add(b,person==2?"were":"was");
    if(!strcmp(lemma,"be")&&form==LX_THIRD)return cb_add(b,"is");
    if(observed&&*observed){LexVerbs v={0};LexVerb x={0};if(lexical_verbs(k,observed,&v)&&lexical_select(&v,form,lemma,&x))return cb_add(b,observed);}
    char *v=NULL;bool ok=lexical_realize(k,lemma,form,&v)&&v&&cb_add(b,v);free(v);return ok;
}
static bool realize_voice(const Knowledge *k,const Clause *c,const char *observed,ChatBuf *b){
    bool passive=!(c->aspect&A_PASSIVE);const char *sub=c->role[passive?THEME:ACTOR],*obj=c->role[passive?ACTOR:THEME];
    int person=agreement(sub);if(!person)return false;
    if(!subject_surface(b,sub,true)||!cb_add(b," "))return false;
    const char *chain[4]={0};unsigned forms[4]={0};size_t n=0;
    unsigned form=c->tense==T_PAST?LX_PAST:person==3?LX_THIRD:LX_BASE;
    const char *modal_value=*c->modal_word?c->modal_word:c->tense==T_FUTURE?"will":NULL;
    if(modal_value){if(!cb_add(b,modal_value)||!cb_add(b,c->negative?" not ":" "))return false;form=LX_BASE;}
    if(c->aspect&A_PERFECT){chain[n]="have";forms[n++]=form;form=LX_PART;}
    if(c->aspect&A_PROGRESS){chain[n]="be";forms[n++]=form;form=LX_ING;}
    if(passive){chain[n]="be";forms[n++]=form;form=LX_PART;}
    if(c->negative&&!n&&!modal_value){chain[n]="do";forms[n++]=form;form=LX_BASE;}
    chain[n]=c->lemma;forms[n++]=form;
    for(size_t i=0;i<n;i++){
        if(i&&!cb_add(b," "))return false;
        if(i==0&&!modal_value&&c->tense==T_PRESENT&&person!=3&&!strcmp(chain[i],"be")&&forms[i]==LX_BASE){if(!cb_add(b,person==1?"am":"are"))return false;}
        else if(!add_inflected(k,b,chain[i],forms[i],person,i+1==n?observed:NULL))return false;
        if(i==0&&c->negative&&!modal_value&&!cb_add(b," not"))return false;
    }
    if(!cb_add(b,passive?" by ":" ")||!subject_surface(b,obj,false))return false;
    /* Preserve all original explicit adjunct phrases. Do not synthesize
       relationships not present in the source. */
    for(unsigned r=PLACE;r<ROLE_N;r++)if(c->role[r]){
        if(!cb_add(b,r==RECIP?" to ":" ")||!cb_add(b,c->role[r]))return false;
    }
    return cb_add(b,".");
}
static bool strict_equal(const Clause *a,const Clause *b,bool polarity){
    if(strcmp(a->lemma,b->lemma)||a->scope!=b->scope||a->tense!=b->tense||a->complement!=b->complement||strcmp(a->modal_word,b->modal_word)||(a->aspect&(A_PROGRESS|A_PERFECT))!=(b->aspect&(A_PROGRESS|A_PERFECT))||(polarity&&a->negative!=b->negative))return false;
    for(unsigned r=0;r<ROLE_N;r++){
        const char *x=a->role[r],*y=b->role[r];if(!x&&!y)continue;if(!x||!y)return false;
        if(r==ACTOR||r==THEME){x=pron_case(x,true);y=pron_case(y,true);}
        if(!chat_equal(x,y))return false;
    }
    return true;
}
static bool full_surface_clause(const Knowledge *k,const char *s,Clause *c,Pred *p,size_t *front);
void doc_observation_free(DocObservation *o){free(o->key);free(o->alternate);free(o->actor);*o=(DocObservation){0};}
static bool relative_observation(const Knowledge *k,const char *source,DocObservation *o){
    RelativePlan rp={0};if(!relative_parse(k,source,&rp))return false;
    if(!rp.recognized){relative_free(&rp);return true;}
    ChatBuf key={0};bool ok=cb_fmt(&key,"relative|restrictive=%d|matrix-slot=%u|gap-slot=%u|%zu:%s",
        (int)rp.restrictive,rp.main_role,rp.relative_role,strlen(rp.full),rp.full);
    const Clause *frames[]={&rp.main,&rp.relative};
    for(size_t i=0;i<2&&ok;i++){
        const Clause *c=frames[i];
        ok=cb_fmt(&key,"|%s|%u|%u|%u|%d",c->lemma,c->tense,c->aspect,c->scope,(int)c->negative);
        for(size_t r=0;r<ROLE_N&&ok;r++){const char *v=c->role[r]?c->role[r]:"";ok=cb_fmt(&key,"|%zu:%s",strlen(v),v);if(contextual_role(v))o->contextual=true;}
    }
    if(ok){o->key=cb_take(&key);o->actor=chat_dup(rp.main.role[ACTOR]?rp.main.role[ACTOR]:rp.head);ok=o->key&&o->actor;}else free(key.s);
    /* The two observations are kept together. Their polarity is recorded
       individually in the key, never reduced to one negation bit. */
    o->qualified=true;
    if(ok&&!rp.restrictive&&named(rp.head)&&!o->contextual){
        /* A nonrestrictive supplement on a named referent licenses two
           complete assertions. A restrictive modifier never licenses
           this rewrite: it would lose referent selection. */
        const char *first=rp.subject_relative?rp.relative_text:rp.main_text,*second=rp.subject_relative?rp.main_text:rp.relative_text;
        Clause a={0},b={0};const Clause *x=rp.subject_relative?&rp.relative:&rp.main,*y=rp.subject_relative?&rp.main:&rp.relative;
        if(relative_atomic(k,first,&a)&&relative_atomic(k,second,&b)&&strict_equal(x,&a,true)&&strict_equal(y,&b,true)&&x->aspect==a.aspect&&y->aspect==b.aspect){
            ChatBuf v={0};ok=cb_fmt(&v,"%s. %s.",first,second);if(ok){o->alternate=cb_take(&v);ok=o->alternate!=NULL;}else free(v.s);
        }
        clause_free(&a);clause_free(&b);
    }
    if(ok)o->recognized=true;else doc_observation_free(o);
    relative_free(&rp);return ok;
}
bool doc_observation(const Knowledge *k,const char *source,DocObservation *o){
    *o=(DocObservation){0};
    if(!source||!chat_is_english(source)||strlen(source)>CHAT_TEXT_MAX||strchr(source,'?'))return true;
    Clause c={0},d={0};Pred p={0},q={0};char surface[80]={0},next[80]={0};
    bool reversible_voice=strict_clause(k,source,&c,&p,surface);size_t front=0;
    if(!reversible_voice){
        if(!full_surface_clause(k,source,&c,&p,&front))return relative_observation(k,source,o);
        if(!c.role[ACTOR]||(!c.role[COMP]&&!c.role[PURPOSE]&&!c.role[TOPIC])){clause_free(&c);return true;}
    }
    ChatBuf key={0},alt={0};
    cb_fmt(&key,"%s|%u|%u|%u|%s|%u",c.lemma,c.tense,c.aspect&(A_PROGRESS|A_PERFECT),c.scope,c.modal_word,c.complement);
    for(unsigned r=0;r<ROLE_N;r++){
        const char *v=c.role[r]?c.role[r]:"";if(r==ACTOR||r==THEME)v=pron_case(v,true);
        if(contextual_role(v))o->contextual=true;
        cb_fmt(&key,"|%zu:%s",strlen(v),v);
    }
    o->key=cb_take(&key);o->actor=chat_dup(c.role[ACTOR]);o->negative=c.negative;o->qualified=c.scope!=S_ASSERT||c.role[COMP]||c.role[PURPOSE];
    bool ok=o->key&&o->actor;
    if(ok&&reversible_voice&&realize_voice(k,&c,surface,&alt)&&strict_clause(k,alt.s,&d,&q,next)&&strict_equal(&c,&d,true)&&((c.aspect^d.aspect)&A_PASSIVE)){
        o->alternate=cb_take(&alt);ok=o->alternate!=NULL;
    }
    if(alt.failed)ok=false;
    free(alt.s);clause_free(&c);clause_free(&d);
    if(!ok){doc_observation_free(o);return false;}o->recognized=true;return true;
}

/* Productive source realization uses the same coordinate and morphology
 * grammar. Unlike loose extraction, every input token must be accounted
 * for; this path permits only reversible transformations. */
static bool full_surface_clause(const Knowledge *k,const char *s,Clause *c,Pred *p,size_t *front){
    Tokens t;tokens(s,&t);size_t z=endpunct(&t,t.n);*front=0;
    if(!z||t.limited||strchr(s,'?'))return false;
    if(!clause(k,&t,0,z,NULL,s,c))return false;
    if(c->scope!=S_ASSERT||(c->speech&&!c->role[COMP])||c->alias||c->role[CAUSE])goto bad;
    /* The selected complement is an opaque, fully retained source span.
       Its internal syntax is not a second asserted proposition. */
    size_t opaque=z;
    if(c->role[COMP]||c->role[PURPOSE]){
        const char *payload=c->role[COMP]?c->role[COMP]:c->role[PURPOSE];
        for(size_t j=0;j<z;j++){size_t end=0;if(strict_role_match(&t,j,z,payload,&end)&&end==z){opaque=j;break;}}
    }
    size_t comma=z;
    for(size_t j=0;j<opaque;j++){
        if(eq(&t,j,",")){if(comma!=z)goto bad;comma=j;continue;}
        if(t.t[j].quote||punct(&t,j)||in(&t,j,"and|or|but|although|unless|if|whether|which|who|that|because|notwithstanding"))goto bad;
    }
    const char *subject=c->role[(c->aspect&A_PASSIVE)?THEME:ACTOR];
    if(!participant(subject))goto bad;
    size_t a=comma<z?comma+1:0,pi=0;
    bool used[ROLE_N]={false};used[(c->aspect&A_PASSIVE)?THEME:ACTOR]=true;
    if(comma<z){
        bool found=false;size_t end=0;
        for(unsigned r=PLACE;r<ROLE_N;r++)if((r==PLACE||r==TIME||r==PURPOSE)&&c->role[r]&&strict_role_match(&t,0,comma,c->role[r],&end)&&end==comma){
            used[r]=true;*front=r;found=true;break;
        }
        if(!found)goto bad;
    }
    if(!strict_role_match(&t,a,z,subject,&pi)||pi>=z||!predicate(k,&t,pi,z,LX_BASE|LX_PAST|LX_THIRD,p)||p->modified||
       strcmp(c->lemma,p->lemma)||p->negative!=c->negative||p->aspect!=c->aspect)goto bad;
    if(!finite_agreement(k,&t,p,subject))goto bad;
    for(size_t j=a+1;j<pi;j++){
        Pred other={0};if(!np(&t,a,j)||!predicate(k,&t,j,z,LX_PAST|LX_THIRD,&other)||other.end>=pi)continue;
        char *sub=slice(&t,a,j);bool plausible=participant(sub);free(sub);if(plausible)goto bad;
    }
    a=p->end;
    while(a<z){
        bool found=false;
        for(unsigned r=0;r<ROLE_N;r++)if(!used[r]&&c->role[r]){
            size_t start=a,end=0;
            if(r==ACTOR&&(c->aspect&A_PASSIVE)){if(!eq(&t,start,"by"))continue;start++;}
            if(r==RECIP){if(!eq(&t,start,"to"))continue;start++;}
            if(strict_role_match(&t,start,z,c->role[r],&end)){used[r]=true;a=end;found=true;break;}
        }
        if(!found)goto bad;
    }
    for(unsigned r=0;r<ROLE_N;r++)if(c->role[r]&&!used[r])goto bad;
    return true;
bad:clause_free(c);return false;
}
/* Relative syntax is compiled from reversible atomic projections. Each
 * candidate accounts for all original tokens, and the gap is an actual
 * role occupied by the modified noun phrase. No head-only world fact. */
static void relative_free(RelativePlan *p){
    clause_free(&p->main);clause_free(&p->relative);free(p->head);free(p->full);
    free(p->main_text);free(p->relative_text);*p=(RelativePlan){0};
}
static bool relative_atomic(const Knowledge *k,const char *raw,Clause *c){
    Pred p={0};size_t front=0;
    if(!full_surface_clause(k,raw,c,&p,&front))return false;
    if(front||c->scope!=S_ASSERT||c->speech||c->role[COMP]||c->role[PURPOSE]||c->role[TOPIC]||c->role[CAUSE]||c->role[MANNER]){
        clause_free(c);return false;
    }
    return true;
}
static char *relative_join(const char *a,const char *b){
    ChatBuf out={0};cb_fmt(&out,"%s %s",a,b);return cb_take(&out);
}
/* Verify a candidate in both subject-gap and object-gap orientation.
 * The chosen orientation must be unique. No dropped or inserted content
 * other than the explicit shared noun phrase is permitted. */
static bool relative_gap(const Knowledge *k,const char *head,const char *tail,Clause *out,char **surface,unsigned *role,bool *found){
    *found=false;*surface=NULL;*out=(Clause){0};
    for(unsigned order=0;order<2;order++){
        char *raw=order?relative_join(tail,head):relative_join(head,tail);if(!raw)return false;
        Clause c={0};bool parsed=relative_atomic(k,raw,&c);
        unsigned r=order?THEME:((c.aspect&A_PASSIVE)?THEME:ACTOR);
        if(parsed&&(!c.role[r]||!same(c.role[r],head)))parsed=false;
        if(parsed&&order&&(c.aspect&A_PASSIVE))parsed=false;
        if(parsed&&order&&c.role[ACTOR]&&same(c.role[ACTOR],head))parsed=false;
        if(parsed){
            if(*found){free(raw);clause_free(&c);free(*surface);*surface=NULL;clause_free(out);*found=false;return true;}
            *out=c;c=(Clause){0};*surface=raw;raw=NULL;*role=r;*found=true;
        }
        clause_free(&c);free(raw);
    }
    return true;
}
static bool relative_candidate(const Knowledge *k,const char *head,const char *full,const char *main_text,const char *tail,unsigned expected,bool restrictive,RelativePlan *p){
    *p=(RelativePlan){0};if(!participant(head)||pron(head)||contextual_role(head))return true;
    if(!relative_atomic(k,main_text,&p->main))return true;
    unsigned r=expected==ROLE_N?((p->main.aspect&A_PASSIVE)?THEME:ACTOR):expected;
    if(!p->main.role[r]||!same(p->main.role[r],head)){relative_free(p);return true;}
    bool found=false;
    if(!relative_gap(k,head,tail,&p->relative,&p->relative_text,&p->relative_role,&found)){relative_free(p);return false;}
    if(!found){relative_free(p);return true;}
    p->head=chat_dup(head);p->full=chat_dup(full);p->main_text=chat_dup(main_text);p->main_role=r;p->restrictive=restrictive;p->subject_relative=expected==ROLE_N;
    if(!p->head||!p->full||!p->main_text){relative_free(p);return false;}
    p->recognized=true;return true;
}
static bool relative_consider(RelativePlan *out,RelativePlan *trial,bool *ambiguous){
    if(!trial->recognized){relative_free(trial);return true;}
    if(out->recognized){*ambiguous=true;relative_free(out);relative_free(trial);}
    else if(!*ambiguous){*out=*trial;*trial=(RelativePlan){0};}
    else relative_free(trial);
    return true;
}
static bool relative_parse(const Knowledge *k,const char *s,RelativePlan *p){
    *p=(RelativePlan){0};
    Tokens t;tokens(s,&t);size_t z=endpunct(&t,t.n);
    if(t.limited||z<5)return true;
    size_t m=z,commas=0;for(size_t j=0;j<z;j++){
        if(t.t[j].quote||in(&t,j,"if|unless|whether|although|or|;|:|?"))return true;
        if(eq(&t,j,","))commas++;
        if(in(&t,j,"who|whom|which|that")){
            if(m!=z)return true;
            m=j;
        }
    }
    if(m==z||!m||m+1>=z)return true;
    bool restrictive=!eq(&t,m-1,",");size_t endhead=restrictive?m:m-1;
    if(!endhead||(restrictive&&commas)||(!restrictive&&(commas<1||commas>2)))return true;
    bool ok=true,ambiguous=false;
    /* Relative phrase attached to the matrix subject. Enumerate only
       finite boundaries after the relative predicate, not arbitrary
       substring matching. An uncertain boundary cannot establish facts. */
    if(np(&t,0,endhead)){
        char *head=slice(&t,0,endhead);if(!head)return false;
        for(size_t j=m+2;j<z&&ok&&!ambiguous;j++){
            size_t re=j,ma=j;
            if(!restrictive){if(!eq(&t,j,","))continue;ma=j+1;if(ma>=z)continue;}
            Pred pred={0};if(!predicate(k,&t,ma,z,LX_BASE|LX_THIRD|LX_PAST,&pred))continue;
            char *tail=slice(&t,m+1,re),*matrix=slice(&t,ma,z),*full=restrictive?slice(&t,0,re):chat_dup(head);
            char *main=matrix?relative_join(head,matrix):NULL;
            RelativePlan trial={0};
            if(!tail||!matrix||!full||!main)ok=false;
            else ok=relative_candidate(k,head,full,main,tail,ROLE_N,restrictive,&trial)&&relative_consider(p,&trial,&ambiguous);
            free(tail);free(matrix);free(full);free(main);relative_free(&trial);
        }free(head);
    }
    /* Relative phrase attached to a matrix object/recipient or explicit
       passive agent. The role must coincide with the final NP span. */
    if(ok&&!ambiguous&&(restrictive||commas==1)){
        char *main=slice(&t,0,endhead),*tail=slice(&t,m+1,z);Clause c={0};
        if(!main||!tail)ok=false;
        else if(relative_atomic(k,main,&c)){
            unsigned candidates[]={THEME,RECIP,ACTOR};
            for(size_t j=0;j<sizeof candidates/sizeof *candidates&&ok&&!ambiguous;j++){
                unsigned r=candidates[j];
                if(r==ACTOR&&!(c.aspect&A_PASSIVE))continue;
                if(r==THEME&&(c.aspect&A_PASSIVE))continue;
                if(!c.role[r])continue;
                Tokens h;tokens(c.role[r],&h);size_t q=0;
                if(!h.n||h.n>=endhead||!strict_role_match(&t,endhead-h.n,endhead,c.role[r],&q)||q!=endhead)continue;
                char *full=restrictive?slice(&t,endhead-h.n,z):chat_dup(c.role[r]);
                RelativePlan trial={0};if(!full)ok=false;
                else ok=relative_candidate(k,c.role[r],full,main,tail,r,restrictive,&trial)&&relative_consider(p,&trial,&ambiguous);
                free(full);relative_free(&trial);
            }
        }
        clause_free(&c);free(main);free(tail);
    }
    if(!ok||ambiguous)relative_free(p);
    return ok;
}
static bool projection_metadata(Clause *c,const RelativePlan *p,unsigned role,const char *source){
    if(!chat_text(&c->source,source))return false;
    c->projection=true;
    if(p->restrictive){
        if(!chat_text(&c->role[role],p->full))return false;
        c->relative_head=chat_dup(p->head);c->relative_full=chat_dup(p->full);
        if(!c->relative_head||!c->relative_full)return false;
    }return true;
}
static bool relative_publish(DocGraph *g,RelativePlan *p,const char *source){
    if(g->n>DG_FRAMES-2){g->limited=true;return true;}
    /* A negative or future matrix does not establish the existence of
       a restrictive referent. Preserve its predicate in a nonasserted
       scope so a later unqualified question is not answered as fact. */
    if(p->restrictive&&(p->main.negative||p->main.scope!=S_ASSERT||p->main.tense==T_FUTURE))p->relative.scope=S_REPORT;
    if(!projection_metadata(&p->relative,p,p->relative_role,source)||!projection_metadata(&p->main,p,p->main_role,source))return false;
    /* Main assertion last: discourse focus follows the matrix, not a
       subordinate grammatical role. Both retain identical literal proof. */
    return append(g,&p->relative)&&append(g,&p->main);
}

void doc_rewrite_variants_free(DocRewriteVariants *v){
    for(size_t i=0;i<v->n;i++)free(v->text[i]);
    *v=(DocRewriteVariants){0};
}
static bool rewrite_add(DocRewriteVariants *v,char *text,const char *source){
    if(!text)return false;
    if(!*text||chat_equal(text,source)||v->n==DOC_REWRITE_VARIANTS){free(text);return true;}
    for(size_t i=0;i<v->n;i++)if(chat_equal(v->text[i],text)){free(text);return true;}
    v->text[v->n++]=text;return true;
}
static bool rewrite_case(ChatBuf *b,const char *s,bool initial){
    if(!s||!*s)return false;
    Tokens t;tokens(s,&t);if(!t.n)return false;
    char first=*s;
    if(initial)first=(char)toupper((unsigned char)first);
    else if(in(&t,0,"the|a|an|he|she|it|they|we|you|this|that|these|those|in|on|at|before|after|during|yesterday|today|tomorrow"))first=(char)tolower((unsigned char)first);
    return cb_addn(b,&first,1)&&cb_add(b,s+1);
}
static bool checked_atomic_variant(const Knowledge *k,const Clause *original,const char *source,ChatBuf *b,DocRewriteVariants *out){
    if(b->failed){free(b->s);*b=(ChatBuf){0};return false;}
    if(!b->n){free(b->s);*b=(ChatBuf){0};return true;}
    Clause other={0};Pred p={0};size_t front=0;
    bool equivalent=full_surface_clause(k,b->s,&other,&p,&front)&&strict_equal(original,&other,true)&&original->aspect==other.aspect;
    clause_free(&other);
    if(equivalent){char *text=cb_take(b);return rewrite_add(out,text,source);}
    free(b->s);*b=(ChatBuf){0};return true;
}
static bool front_variants(const Knowledge *k,const char *s,const Clause *c,const Pred *p,size_t front,DocRewriteVariants *out){
    if(c->negative||c->scope!=S_ASSERT)return true;
    Tokens t;tokens(s,&t);size_t z=endpunct(&t,t.n);
    if(front){
        size_t comma=0;while(comma<z&&!eq(&t,comma,","))comma++;
        char *tail=slice(&t,comma+1,z);
        if(!tail)return false;
        ChatBuf b={0};cb_fmt(&b,"%s ",tail);rewrite_case(&b,c->role[front],false);cb_add(&b,".");free(tail);
        return checked_atomic_variant(k,c,s,&b,out);
    }
    for(unsigned role=PLACE;role<ROLE_N;role++)if(c->role[role]&&(role==PLACE||role==TIME||(role==PURPOSE&&(!strncmp(c->role[role],"in order to ",12)||!strncmp(c->role[role],"so as to ",9))))){
        for(size_t j=p->end;j<z;j++){
            size_t end=0;if(!strict_role_match(&t,j,z,c->role[role],&end)||j==0)continue;
            char *left=slice(&t,0,j),*right=end<z?slice(&t,end,z):NULL;
            if(!left||(end<z&&!right)){free(left);free(right);return false;}
            ChatBuf b={0};rewrite_case(&b,c->role[role],true);cb_add(&b,", ");rewrite_case(&b,left,false);
            if(right){cb_add(&b," ");cb_add(&b,right);}cb_add(&b,".");
            free(left);free(right);
            if(!checked_atomic_variant(k,c,s,&b,out))return false;
            break;
        }
    }
    return true;
}
static bool contraction_variant(const Knowledge *k,const char *s,const Clause *c,const Pred *p,DocRewriteVariants *out){
    if(!c->negative)return true;
    static const struct {const char *shorter,*longer;} words[]={
        {"isn't","is not"},{"aren't","are not"},{"wasn't","was not"},{"weren't","were not"},
        {"hasn't","has not"},{"haven't","have not"},{"hadn't","had not"},
        {"doesn't","does not"},{"don't","do not"},{"didn't","did not"}};
    Tokens t;tokens(s,&t);size_t z=endpunct(&t,t.n);
    if(p->head>=z)return true;
    for(size_t i=0;i<sizeof(words)/sizeof(*words);i++)if(eq(&t,p->head,words[i].shorter)){
        ChatBuf b={0};cb_addn(&b,s,(size_t)(t.t[p->head].a-s));cb_add(&b,words[i].longer);cb_add(&b,t.t[p->head].z);
        return checked_atomic_variant(k,c,s,&b,out);
    }
    return true;
}
static bool discourse_variants(const Knowledge *k,const char *source,DocRewriteVariants *out){
    DocDiscourseObservation d={0};if(!doc_discourse_observation(k,source,&d))return false;
    bool ok=true;
    if(d.kind){
        for(unsigned i=0;i<2&&ok;i++){
            ChatBuf b={0};
            if(d.kind==DOC_EDGE_CAUSE){
                if(!i){cb_add(&b,"Because ");rewrite_case(&b,d.from,false);cb_add(&b,", ");rewrite_case(&b,d.to,false);}
                else{rewrite_case(&b,d.to,true);cb_add(&b," because ");rewrite_case(&b,d.from,false);}
            }else if(d.kind==DOC_EDGE_BEFORE){
                if(!i){cb_add(&b,"Before ");rewrite_case(&b,d.to,false);cb_add(&b,", ");rewrite_case(&b,d.from,false);}
                else{rewrite_case(&b,d.to,true);cb_add(&b," after ");rewrite_case(&b,d.from,false);}
            }else{
                if(!i){cb_add(&b,"When ");rewrite_case(&b,d.from,false);cb_add(&b,", ");rewrite_case(&b,d.to,false);}
                else{rewrite_case(&b,d.to,true);cb_add(&b," when ");rewrite_case(&b,d.from,false);}
            }
            cb_add(&b,".");DocDiscourseObservation re={0};
            ok=!b.failed&&doc_discourse_observation(k,b.s,&re);
            if(ok&&re.kind==d.kind&&chat_equal(re.from,d.from)&&chat_equal(re.to,d.to)){
                char *text=cb_take(&b);ok=rewrite_add(out,text,source);
            }
            free(b.s);doc_discourse_observation_free(&re);
        }
    }
    doc_discourse_observation_free(&d);return ok;
}
static bool actual_atomic(const Clause *c){
    if(c->scope!=S_ASSERT||c->speech||c->role[COMP]||c->role[PURPOSE]||c->negative||c->tense==T_FUTURE)return false;
    for(size_t i=0;i<ROLE_N;i++)if(c->role[i]&&contextual_role(c->role[i]))return false;
    return true;
}
/* A plain conjunction is a list of asserted propositions, not necessarily
 * an ordered or causal relationship. Preserve exact participant identity
 * even when the surface shares an actor. */
static bool split_pair(const Knowledge *k,const char *s,char **first,char **second,Clause *a,Clause *b){
    *first=*second=NULL;*a=(Clause){0};*b=(Clause){0};
    Tokens t;tokens(s,&t);size_t z=endpunct(&t,t.n);if(t.limited||strchr(s,'?'))return true;
    for(size_t i=1;i+1<z;i++)if(eq(&t,i,"and")&&!t.t[i].quote){
        if(*first)break;
        char *left=slice(&t,0,i),*right=slice(&t,i+1,z);
        if(!left||!right){free(left);free(right);return false;}
        Pred p={0},q={0};size_t f=0,ff=0;
        bool ok=full_surface_clause(k,left,a,&p,&f)&&actual_atomic(a)&&!f;
        bool both=ok&&full_surface_clause(k,right,b,&q,&ff)&&actual_atomic(b)&&!ff;
        if(ok&&!both&&a->role[ACTOR]&&!(a->aspect&A_PASSIVE)){
            clause_free(b);
            /* A shared subject is licensed only by a finite predicate
               immediately following the conjunction. */
            Pred tail={0};unsigned forms=LX_PAST|LX_THIRD;
            int person=agreement(a->role[ACTOR]);if(person!=3)forms|=LX_BASE;
            if(predicate(k,&t,i+1,z,forms,&tail)){
                ChatBuf v={0};cb_fmt(&v,"%s %s",a->role[ACTOR],right);free(right);right=cb_take(&v);
                if(!right){free(left);clause_free(a);return false;}
                both=full_surface_clause(k,right,b,&q,&ff)&&actual_atomic(b)&&!ff&&chat_equal(a->role[ACTOR],b->role[ACTOR]);
            }
        }
        if(both){*first=left;*second=right;return true;}
        free(left);free(right);clause_free(a);clause_free(b);
    }
    return true;
}
static bool coordination_variant(const Knowledge *k,const char *source,DocRewriteVariants *out){
    char *a=NULL,*b=NULL;Clause ca={0},cb={0};bool ok=split_pair(k,source,&a,&b,&ca,&cb);
    if(ok&&a&&b){
        ChatBuf text={0};rewrite_case(&text,a,true);cb_add(&text,". ");rewrite_case(&text,b,true);cb_add(&text,".");
        char *v=cb_take(&text);ok=rewrite_add(out,v,source);
    }
    free(a);free(b);clause_free(&ca);clause_free(&cb);return ok;
}
bool doc_rewrite_variants(const Knowledge *k,const char *source,DocRewriteVariants *out){
    *out=(DocRewriteVariants){0};if(!source||!chat_is_english(source)||strlen(source)>CHAT_TEXT_MAX||strchr(source,'?')||strchr(source,'!'))return true;
    bool ok=discourse_variants(k,source,out);
    DocObservation o={0};if(ok)ok=doc_observation(k,source,&o);
    if(ok&&o.alternate){char *v=o.alternate;o.alternate=NULL;ok=rewrite_add(out,v,source);}
    doc_observation_free(&o);
    Clause c={0};Pred p={0};size_t front=0;
    if(ok&&full_surface_clause(k,source,&c,&p,&front)){
        ok=front_variants(k,source,&c,&p,front,out)&&contraction_variant(k,source,&c,&p,out);
    }
    clause_free(&c);
    if(ok)ok=coordination_variant(k,source,out);
    if(!ok)doc_rewrite_variants_free(out);
    return ok;
}
bool doc_rewrite_join(const Knowledge *k,const char *left,const char *right,char **candidate){
    *candidate=NULL;Clause a={0},b={0};Pred pa={0},pb={0};size_t fa=0,fb=0;bool ok=true;
    if(!full_surface_clause(k,left,&a,&pa,&fa)||!full_surface_clause(k,right,&b,&pb,&fb)||fa||fb||!actual_atomic(&a)||!actual_atomic(&b))goto done;
    Tokens t,u;tokens(left,&t);tokens(right,&u);size_t tz=endpunct(&t,t.n),uz=endpunct(&u,u.n);
    char *l=slice(&t,0,tz),*r=slice(&u,0,uz);
    if(!l||!r){free(l);free(r);ok=false;goto done;}
    ChatBuf text={0};rewrite_case(&text,l,true);cb_add(&text," and ");rewrite_case(&text,r,false);cb_add(&text,".");free(l);free(r);
    if(text.failed){free(text.s);ok=false;goto done;}
    char *p=NULL,*q=NULL;Clause ca={0},cb={0};
    ok=split_pair(k,text.s,&p,&q,&ca,&cb);
    if(ok&&p&&q&&strict_equal(&a,&ca,true)&&strict_equal(&b,&cb,true)&&a.aspect==ca.aspect&&b.aspect==cb.aspect){*candidate=cb_take(&text);ok=*candidate!=NULL;}
    free(p);free(q);clause_free(&ca);clause_free(&cb);free(text.s);
done:
    clause_free(&a);clause_free(&b);return ok;
}
