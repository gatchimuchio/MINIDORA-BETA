/* SPDX-License-Identifier: Apache-2.0 */
#include "chat_internal.h"
#include "chat_hds_meaning.h"
/* Source-local clause graph. Tokens are exact byte spans. Auxiliary,
 * polarity, scope and participants remain independent coordinates.
 * A successful parse licenses extraction, not external truth. */
#define DG_TOKENS 256
#define DG_FRAMES 4096
typedef struct {const char *a,*z;char word[80];bool quote;} DT;
typedef struct {DT t[DG_TOKENS];size_t n;bool limited,extended;} Tokens;
enum {ACTOR,THEME,PLACE,TIME,DEST,ORIGIN,RECIP,CAUSE,MANNER,TOOL,COMP,PURPOSE,TOPIC,ROLE_N};
enum {S_ASSERT,S_MODAL,S_CONDITION,S_REPORT};
enum {T_ANY,T_PRESENT,T_PAST,T_FUTURE};
enum {A_SIMPLE=0,A_PROGRESS=1,A_PERFECT=2,A_PASSIVE=4};
enum {C_NONE,C_INFINITIVE,C_DECLARATIVE,C_INTERROGATIVE,C_QUOTATION,C_RESULTATIVE};
typedef struct {
    char lemma[80];char *role[ROLE_N],*source,*action,*alias,*relative_head,*relative_full,*predicate_qualifier;
    unsigned tense,aspect,scope,complement,multiple_roles;
    bool negative,speech,projection,dative,japanese;
    char modal_word[16];
} Clause;
/* Directed, explicitly stated discourse relation; orientation is always
 * earlier->later, cause->effect, or subordinate->main (co-occurrence).
 * Store exact source spans separately from semantic frame references. */
typedef enum { EDGE_BEFORE,EDGE_CAUSE,EDGE_WHEN,EDGE_CONTRAST } EdgeKind;
typedef struct {size_t from,to;EdgeKind kind;char *from_text,*to_text;} DiscourseEdge;
/* A description is a candidate identity link scoped to a source and a
 * stated temporal form. It is not a global class->person mapping. */
typedef struct {const char *name,*description,*source;unsigned tense;bool denied,opposed;} IdentityBinding;
typedef struct {const char *description,*name,*source;unsigned tense;size_t begin,end;bool ambiguous;} IdentityGroup;
struct DocGraph {Clause *v;size_t n,cap;DiscourseEdge *edges;size_t en,ecap;IdentityBinding *identities;IdentityGroup *groups;size_t idn,groupn,relative_count;bool limited,observed,extended,bridge,reading_paraphrase,reading_semantic;Lexicon *lexicon;DocCursor cursor;};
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
        else {if(wordbyte((unsigned char)*s)){
                if(isdigit((unsigned char)*s))s=chat_grouped_integer_end(s);
                while(*s&&wordbyte((unsigned char)*s)&&!quote_at(s))s++;
            }else s++;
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
static bool named(const char *s){
    if(!s||!isupper((unsigned char)s[0])||bare(s)!=s||pron(s))return false;
    Tokens t;tokens(s,&t);
    return t.n&&!in(&t,0,"his|her|its|their|my|your|our|he|she|it|they|we|i|you|him|them|us|this|that|these|those")&&!strstr(s,"'s ");
}
static void clause_free(Clause *c){for(size_t i=0;i<ROLE_N;i++)free(c->role[i]);free(c->source);free(c->action);free(c->alias);free(c->relative_head);free(c->relative_full);free(c->predicate_qualifier);*c=(Clause){0};}
void doc_graph_free(DocGraph *g){if(!g)return;for(size_t i=0;i<g->n;i++)clause_free(&g->v[i]);for(size_t i=0;i<g->en;i++){free(g->edges[i].from_text);free(g->edges[i].to_text);}free(g->groups);free(g->identities);free(g->edges);free(g->v);free(g);}
/* Adjunct coordinates are nonexclusive: a clause can specify a day
 * and a time, nested locations or several instruments. Preserve every
 * explicit operand rather than dropping the whole proposition on the
 * second occurrence. Core arguments remain single-valued. */
static bool put(Clause *c,unsigned role,const Tokens *t,size_t a,size_t z){
    if(a>=z)return true;
    if(!c->role[role]){c->role[role]=slice(t,a,z);return c->role[role]!=NULL;}
    if(role!=TIME&&role!=PLACE&&role!=MANNER&&role!=TOOL&&role!=CAUSE)return false;
    char *part=slice(t,a,z);if(!part)return false;
    ChatBuf b={0};bool ok=cb_add(&b,c->role[role])&&cb_add(&b,"\n")&&cb_add(&b,part);free(part);
    char *joined=ok?cb_take(&b):NULL;if(!joined){free(b.s);return false;}
    free(c->role[role]);c->role[role]=joined;c->multiple_roles|=1u<<role;return true;
}
static bool aux(const char *w){
    return one(w,"am|is|are|was|were|has|have|had|do|does|did|will|shall|can|could|may|might|must|should|would|isn't|aren't|wasn't|weren't|hasn't|haven't|hadn't|don't|doesn't|didn't|won't|can't|couldn't|mightn't|mustn't|shouldn't|wouldn't|shan't");
}
static unsigned tense(const char *w){if(one(w,"was|were|had|did"))return T_PAST;if(one(w,"will|shall"))return T_FUTURE;return T_PRESENT;}
static bool modal(const char *w){return one(w,"can|could|may|might|must|should|would|shall");}
static bool adverb(const char *w){size_t n=strlen(w);return (n>3&&!strcmp(w+n-2,"ly"))||one(w,"never|not|also|still|already|just|then|often|sometimes|always|now");}
/* A spelling ending in -ly is not necessarily an adverb. In a
 * predicate or subject boundary it must have lexical adverb support;
 * "reply", "supply", and "family" retain their grammatical role. */
static bool grammatical_adverb(const Knowledge*k,const char*w){
    if(one(w,"never|not|also|still|already|just|then|often|sometimes|always|now|very|too|quite|rather|almost|hardly|barely|nearly|even|ever|yet"))return true;
    if(!adverb(w))return false;
    LexSenses a={0},n={0},v={0};
    if(!lexicon_senses(k->lexicon,w,LEX_EN,LEX_ADV,&a)||!a.n||a.limited)return false;
    if(!lexicon_senses(k->lexicon,w,LEX_EN,LEX_NOUN,&n)||!lexicon_senses(k->lexicon,w,LEX_EN,LEX_VERB,&v))return false;
    return !n.n&&!v.n;
}
static bool timeword(const char *w){return one(w,"yesterday|today|tomorrow|tonight|monday|tuesday|wednesday|thursday|friday|saturday|sunday|morning|afternoon|evening|night|january|february|march|april|may|june|july|august|september|october|november|december|noon|midnight|dawn|dusk|week|month|year|hours|days|weeks|months|years");}
static bool timephrase(const Tokens *t,size_t a,size_t z){
    bool marked=false;
    for(size_t i=a;i<z;i++){
        const char *w=t->t[i].word;
        if(t->t[i].quote||punct(t,i)||in(t,i,"in|at|on|under|over|inside|outside|near|beside|behind|between|among|across|through|around|from|to|with|using|by|because|before|after|during|since|until|and|or|but"))break;
        size_t n=strlen(w);bool digits=n>0;
        for(size_t j=0;j<n;j++)if(!isdigit((unsigned char)w[j]))digits=false;
        if(timeword(w)||one(w,"day|hour|minute|minutes|second|seconds|decade|decades|century|centuries|season|seasons|spring|summer|autumn|winter|am|pm")||(digits&&n==4))marked=true;
        else if(!digits&&!one(w,"the|a|an|of|last|next|this|that|every|early|late|previous|following|first|second|third|one|two|three|four|five|six|seven|eight|nine|ten|eleven|twelve|several|many|half|quarter"))return false;
    }
    return marked;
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
            while(j<z&&(t->extended?grammatical_adverb(k,t->t[j].word):adverb(t->t[j].word))){if(in(t,j,"not|never"))v->negative=true;if(!eq(t,j,"not"))v->modified=true;j++;}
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
    if(in(t,i,"before|after|during|since|until")||(eq(t,i,"for")&&timephrase(t,i+1,z)))return TIME;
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
    return speechverb(s)||one(s,"want|need|plan|intend|try|attempt|aim|hope|expect|wish|decide|choose|agree|refuse|offer|prepare|manage|fail|vote|resolve|pledge|undertake|consent|decline|elect|commit|learn|forget|remember|start|begin|continue|prefer|like|love|hate|desire|seek|arrange|hesitate|volunteer|allow|enable|encourage|persuade|force|require|permit|invite|teach|help|cause|seem|appear|tend|pretend");
}
static bool nominal_word(const Knowledge*k,const char*s){
    LexSenses x={0};return lexicon_senses(k->lexicon,s,LEX_EN,LEX_NOUN,&x)&&x.n;
}
static bool nominal_inflected(const Knowledge *k,const char *s){
    LexSenses x={0};return lexicon_nominal_senses(k->lexicon,s,LEX_EN,&x)&&x.n;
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
/* Transfer frames distinguish recipient, object and destination.
 * Motion verbs retain destination; lexical frame membership alone
 * never establishes that a particular entity participated. */
static bool recipient_verb(const char *lemma){
    return one(lemma,"give|lend|offer|show|tell|teach|pay|award|hand|pass|sell|promise|grant|feed|owe|supply");
}
static bool double_object_verb(const char *lemma){
    return recipient_verb(lemma)||one(lemma,"send|write|bring|deliver|buy|make|fetch|cook|read");
}
static bool object_pronoun(const char *s){return one(s,"me|you|him|her|it|us|them");}
static bool entity_chunk(const Knowledge *k,const Tokens *t,size_t a,size_t z){
    if(z==a+1&&object_pronoun(t->t[a].word))return true;
    if(!np(t,a,z))return false;
    if(isupper((unsigned char)*t->t[a].a)){
        for(size_t i=a;i<z;i++)if(!isupper((unsigned char)*t->t[i].a))return false;
        return true;
    }
    return in(t,a,"the|a|an|this|that|my|your|his|her|our|their|its")&&z>a+1&&nominal_word(k,t->t[z-1].word);
}
static bool object_start(const Tokens *t,size_t j){
    return in(t,j,"the|a|an|this|that|these|those|my|your|his|her|our|their|its|some|one|two|three|four|five|six|seven|eight|nine|ten")||isdigit((unsigned char)t->t[j].word[0]);
}
/* A determiner/quantity at the second NP boundary is evidence of two
 * objects. Do not split an unconstrained noun sequence or conjunction. */
static size_t double_object_boundary(const Knowledge*k,const Tokens*t,size_t a,size_t z,const Clause*c){
    if(!double_object_verb(c->lemma)||(c->aspect&A_PASSIVE)||c->role[RECIP]||c->role[THEME]||z-a<3)return z;
    for(size_t i=a;i<z;i++)if(in(t,i,"and|or|but|of|that|whether|which|who")||punct(t,i)||t->t[i].quote)return z;
    size_t found=z;
    for(size_t i=a+1;i+1<z;i++)if(object_start(t,i)&&entity_chunk(k,t,a,i)&&np(t,i,z)&&
        (nominal_word(k,t->t[z-1].word)||lexical_nominal_plural(t->t[z-1].word))){
        if(found!=z)return z;
        found=i;
    }
    return found;
}
static int tail_slot(const Knowledge*k,const Tokens*t,size_t i,size_t z,const Clause*c){
    if(i>=z)return -1;
    if(contentverb(c->lemma)&&(eq(t,i,"that")||eq(t,i,"whether")||(eq(t,i,"if")&&one(c->lemma,"ask|wonder|know|check|see"))||eq(t,i,"\"")))return COMP;
    if(infinitive_start(k,t,i,z,infinitiveverb(c->lemma)))return infinitiveverb(c->lemma)&&eq(t,i,"to")?COMP:PURPOSE;
    if(eq(t,i,"about")&&contentverb(c->lemma))return TOPIC;
    if(eq(t,i,"to")&&recipient_verb(c->lemma))return RECIP;
    if(i+1<z&&in(t,i,"shortly|immediately|just|early|late|directly")&&
       in(t,i+1,"before|after|during|since|until"))return TIME;
    if(in(t,i,"every|each|last|next|this")&&i+1<z&&timeword(t->t[i+1].word))return TIME;
    if(i+1==z&&adverb(t->t[i].word)){
        LexSenses a={0};
        if(lexicon_senses(k->lexicon,t->t[i].word,LEX_EN,LEX_ADV,&a)&&a.n)return MANNER;
    }
    return adjunct(t,i,z,c->speech,(c->aspect&A_PASSIVE));
}
/* A comma-delimited nominal list with an explicit final coordinator is
 * one argument. Never promote its members to separate assertions. */
static size_t nominal_list(const Knowledge *k,const Tokens *t,size_t a,size_t z){
    size_t item=a,commas=0;bool joined=false;
    for(size_t i=a;i<=z;i++){
        if(i<z&&!in(t,i,",|and|or"))continue;
        if(i==z&&!joined)return a;
        if(i==item&&i<z&&commas&&in(t,i,"and|or")&&!joined){joined=true;item=i+1;continue;}
        if(i==item||!np(t,item,i))return a;
        for(size_t j=item;j<i;j++){
            LexVerb v={0};
            if(aux(t->t[j].word)||adjunct(t,j,i,false,false)>=0||
               (verb(k,t,j,LX_PAST|LX_THIRD,&v)&&!nominal_inflected(k,t->t[j].word)))return a;
        }
        if(i==z)return commas?z:a;
        if(joined)return a;
        if(eq(t,i,","))commas++;
        else joined=true;
        item=i+1;
    }
    return a;
}
/* A nominal enumeration can be followed by an independently typed
 * adjunct. Prefer the complete list and never split it into duplicate
 * themes. The final coordinator and each NP are independently checked. */
static size_t nominal_list_end(const Knowledge*k,const Tokens*t,size_t a,size_t z,const Clause*c){
    bool comma=false,joined=false;
    for(size_t j=a+1;j<z;j++){
        if(eq(t,j,","))comma=true;
        if(comma&&in(t,j,"and|or"))joined=true;
        if(joined&&tail_slot(k,t,j,z,c)>=0&&nominal_list(k,t,a,j)==j)return j;
    }
    return comma&&joined&&nominal_list(k,t,a,z)==z?z:a;
}
static bool roles(const Knowledge*k,const Tokens*t,size_t a,size_t z,Clause*c,size_t*embedded){
    if(embedded)*embedded=z;
    if(a>=z)return true;
    size_t b=a;int role=THEME;
    /* A resultative adjective is a complement of an explicit passive
       result verb. It is not an additional patient or a free-standing
       proposition. Restrict to the licensed frame and a lexical
       adjective, retaining any following time or place constraints. */
    if((c->aspect&A_PASSIVE)&&c->role[THEME]&&one(c->lemma,"paint|dye|color|colour|leave|make|render|keep")){
        LexSenses adj={0};
        if(!punct(t,a)&&lexicon_senses(k->lexicon,t->t[a].word,LEX_EN,LEX_ADJ,&adj)&&adj.n&&
           (a+1==z||tail_slot(k,t,a+1,z,c)>=0)){
            if(!put(c,COMP,t,a,a+1))return false;
            c->complement=C_RESULTATIVE;b=a+1;
        }
    }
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
        /* Quantified copular age retains its entire adjective phrase,
           rather than treating its internal time unit as an adjunct. */
        if(role==THEME&&!strcmp(c->lemma,"be")&&eq(t,z-1,"old")&&
           (isdigit((unsigned char)t->t[b].word[0])||in(t,b,"one|two|three|four|five|six|seven|eight|nine|ten"))&&z>b+2)j=z;
        else if(role==THEME&&t->extended&&nominal_list_end(k,t,b,z,c)>b)j=nominal_list_end(k,t,b,z,c);
        else if(role==THEME&&nominal_list(k,t,b,z)==z)j=z;
        else if(role==CAUSE)j=z;
        else while(j<z&&!punct(t,j)&&(tail_slot(k,t,j,z,c)<0||(role==TIME&&(timeword(t->t[j].word)||
            (j==b+1&&in(t,b,"shortly|immediately|just|early|late|directly")&&in(t,j,"before|after|during|since|until"))))))j++;
        if(role==ACTOR&&eq(t,start,"by"))start++;
        if(role==CAUSE&&eq(t,start,"because"))start++;
        if(role==RECIP&&eq(t,start,"to"))start++;
        size_t split=role==THEME?double_object_boundary(k,t,start,j,c):j;
        if(split<j){
            if(!put(c,RECIP,t,start,split)||!put(c,THEME,t,split,j))return false;
            c->dative=true;
        }else if(!put(c,(unsigned)role,t,start,j))return false;
        b=j;role=THEME;
    }
    return true;
}
static size_t endpunct(const Tokens *t,size_t z){while(z&&in(t,z-1,".|?|!|;|,"))z--;return z;}
/* Scope ends before a selected complement. Reused by declarative frames
 * and the request-coordinate collector so neither treats content as a
 * separate assertion. The ordinary legacy query path is unchanged. */
static void clause_scope(const Tokens *t,size_t a,size_t embedded,size_t pi,size_t pend,Clause *c){
    for(size_t i=a;i<embedded;i++)if(!t->t[i].quote){
        if(in(t,i,"if|unless|whether"))c->scope=S_CONDITION;
        else if(!c->speech&&i>=pend&&in(t,i,"that|which|who|although|while")&&c->scope==S_ASSERT)c->scope=S_REPORT;
        else if(in(t,i,"possibly|probably|perhaps|maybe|allegedly|reportedly")&&c->scope==S_ASSERT)c->scope=S_REPORT;
        else if(i<pi&&in(t,i,"not|never"))c->negative=true;
    }
    if(!c->speech&&c->scope==S_ASSERT)for(size_t i=pend;i<embedded;i++)if(t->t[i].quote){c->scope=S_REPORT;break;}
}
static bool clause(const Knowledge *k,const Tokens *t,size_t a,size_t z,const char *subject,const char *source,Clause *c){
    *c=(Clause){0};while(z>a&&in(t,z-1,".|?|!|;|,"))z--;
    if(a>=z||t->limited)return false;
    size_t start=a,front_end=a;int front_role=-1;
    if(in(t,a,"there|here|then")&&a+2<z&&!aux(t->t[a+1].word)&&!eq(t,a+1,",")){
        front_role=eq(t,a,"then")?TIME:PLACE;front_end=a+1;a++;
    }
    else if(eq(t,a,"however")&&eq(t,a+1,",")&&a+2<z){a+=2;}
    else if(in(t,a,"if|unless|whether|although")){c->scope=S_CONDITION;for(size_t i=a+1;i<z;i++)if(eq(t,i,",")){a=i+1;break;}if(a==start)return false;}
    else{
        for(size_t i=a+1;i<z;i++)if(eq(t,i,",")){
            if(timephrase(t,a,i)){front_role=TIME;front_end=i;a=i+1;}
            break;
        }
    }
    if(a==start&&in(t,a,"because|after|before|in|on|at|yesterday|today|tomorrow|during|so")){
        for(size_t i=a+1;i<z;i++)if(eq(t,i,",")){front_role=(in(t,a,"in|so")&&a+2<i&&in(t,a+1,"order|as")&&eq(t,a+2,"to")&&infinitive_start(k,t,a,i,true))?PURPOSE:eq(t,a,"because")?CAUSE:in(t,a,"before|after|during")||timephrase(t,a+(in(t,a,"in|on|at")?1u:0u),i)?TIME:PLACE;front_end=i;a=i+1;break;}
    }
    size_t pi=z,subend=z;Pred p={0};
    if(subject){
        size_t i=a;while(i<z&&(t->extended?grammatical_adverb(k,t->t[i].word):adverb(t->t[i].word)))i++;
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
            size_t se=i;while(se>a&&(t->extended?grammatical_adverb(k,t->t[se-1].word):adverb(t->t[se-1].word)))se--;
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
    if(front_role>=0){
        if(front_role==CAUSE||front_role==PURPOSE){if(!put(c,(unsigned)front_role,t,start+(front_role==CAUSE?1:0),front_end))goto bad;}
        else if(in(t,start,"in|on|at|before|after|during|yesterday|today|tomorrow")){
            if(!roles(k,t,start,front_end,c,NULL)||(!c->role[PLACE]&&!c->role[TIME]))goto bad;
        }else if(!put(c,(unsigned)front_role,t,start,front_end))goto bad;
    }
    if(subend<pi&&!subject){
        /* A bare negation is a polarity coordinate, not an extra
           manner operand. Keeping it in both makes exact negative
           questions fail the argument-completeness check. */
        if(pi==subend+1&&in(t,subend,"not|never"))c->negative=true;
        else if(!put(c,MANNER,t,subend,pi))goto bad;
    }
    size_t embedded=z;
    if(!roles(k,t,p.end,z,c,&embedded))goto bad;
    /* An unanchored per-unit tariff in a plural nominal statement is a
       stated rate, not a uniquely inflected past event (cost/cost). */
    if(c->tense==T_PAST&&!strcmp(c->lemma,"cost")&&!aux(t->t[pi].word)&&
       c->role[ACTOR]&&c->role[THEME]&&!c->role[TIME]){
        Tokens a1,v1;tokens(c->role[ACTOR],&a1);tokens(c->role[THEME],&v1);
        if(a1.n&&lexical_nominal_plural(a1.t[a1.n-1].word))
            for(size_t v=0;v<v1.n;v++)if(eq(&v1,v,"per")){c->tense=T_PRESENT;break;}
    }
    /* Scope of the governing proposition ends before its selected
       complement. Modality and conditions within that complement remain
       literal parts of the content, rather than qualifying the report. */
    clause_scope(t,a,embedded,pi,p.end,c);
    /* Keep qualified auxiliary chains as an independent exact coordinate.
       A rewrite may move another adjunct, but cannot discard this span. */
    if(p.modified){c->predicate_qualifier=slice(t,pi,p.end);if(!c->predicate_qualifier)goto bad;}
    c->source=chat_dup(source);c->action=slice(t,pi,z);
    if(!c->source||!c->action)goto bad;
    return true;
bad:clause_free(c);return false;
}
static bool append(DocGraph *g,Clause *c){
    if(g->n==DG_FRAMES){g->limited=true;clause_free(c);return true;}
    if(g->n==g->cap){size_t n=g->cap?g->cap*2:32;Clause *v=realloc(g->v,n*sizeof(*v));if(!v)return false;g->v=v;g->cap=n;}
    if(c->relative_full)g->relative_count++;
    g->v[g->n++]=*c;*c=(Clause){0};g->bridge=true;return true;
}
/* Resolve only local antecedents supported by participant coordinates.
 * A second possible person blocks a person pronoun; a non-person
 * reference requires an unambiguous prior subject or object. */
static bool possible_person(const DocGraph *g,const char *s){
    if(!s)return false;
    if(named(s)||chat_equal(s,"he")||chat_equal(s,"she")||chat_equal(s,"him")||chat_equal(s,"her"))return true;
    Tokens t;tokens(s,&t);
    for(size_t i=0;i<t.n;i++)if(isupper((unsigned char)*t.t[i].a)&&i>0)return true;
    LexClassResult r=LEX_UNOBSERVED;
    if(lexicon_classify(g->lexicon,bare(s),"person",&r,NULL)&&r!=LEX_UNOBSERVED)return true;
    if(t.n&&lexicon_classify(g->lexicon,t.t[t.n-1].word,"person",&r,NULL)&&r!=LEX_UNOBSERVED)return true;
    return false;
}
static bool person_antecedent(const DocGraph *g,const Clause *p){
    return named(p->role[ACTOR])&&!possible_person(g,p->role[RECIP])&&!possible_person(g,p->role[DEST])&&
        !possible_person(g,p->role[THEME])&&!possible_person(g,p->role[TOOL]);
}
/* Document-scale narrative prominence is a different question from an
 * event slot. Count distinct asserted source events for each explicit
 * participant, not the number of parser projections or answer tokens.
 * A unique recurrent protagonist is a source interpretation; equal
 * prominence leaves the narrative question unresolved. */
static bool plural_ref(const char *s);
static unsigned human_gender(const DocGraph*g,const char*s);
bool doc_graph_narrative_focus(const DocGraph*g,const char*body,Evidence*e){
    if(!g||g->observed||g->limited||!body)return true;
    typedef struct {const char *actor;size_t count;bool human;} Focus;
    Focus f[128]={0};size_t n=0;
    for(size_t i=0;i<g->n;i++){
        const Clause*c=g->v+i;const char *a=c->role[ACTOR];
        if(!a||c->japanese||c->speech||c->scope!=S_ASSERT||c->negative||c->aspect&A_PASSIVE||pron(a)||plural_ref(a))continue;
        if(!possible_person(g,a))continue;
        bool duplicate=false;
        for(size_t j=0;j<i;j++)if(same(a,g->v[j].role[ACTOR])&&chat_equal(c->source,g->v[j].source)&&chat_equal(c->lemma,g->v[j].lemma)){duplicate=true;break;}
        if(duplicate)continue;
        size_t j=0;while(j<n&&!same(f[j].actor,a))j++;
        if(j==n){if(n==128)return true;f[n++].actor=a;}
        f[j].count++;
        if(human_gender(g,a)||one(c->lemma,"think|remember|decide|want|hope|wonder|smile|laugh|cry|dream|sleep|eat|drink|read|write|wear|marry|learn|study|teach|play|walk|run|speak"))f[j].human=true;
    }
    size_t winner=SIZE_MAX,best=0,second=0;
    for(size_t j=0;j<n;j++)if(f[j].count>best){second=best;best=f[j].count;winner=j;}else if(f[j].count>second)second=f[j].count;
    if(winner==SIZE_MAX||best<2||best<=second||!f[winner].human)return true;
    /* Competing protagonists with nearly equal event presence do not
       become a single main character by an arbitrary tie-break. */
    if(second&&best<second+2)return true;
    return evidence_add(e,f[winner].actor,"提示資料（物語全体の主体出現と行為関係）",body,"reading-narrative-prominence-v1");
}
static bool replace_role(Clause *c,unsigned role,const char *prefix,const char *suffix){
    ChatBuf b={0};if(!cb_add(&b,prefix)||(suffix&&!cb_add(&b,suffix))){free(b.s);return false;}
    char *r=cb_take(&b);if(!r)return false;free(c->role[role]);c->role[role]=r;return true;
}
/* Stative spatial predicates make their matrix subject the located
 * entity and their complement a location, not a second discourse topic.
 * This deliberately excludes action verbs such as acquire or damage. */
static bool locative_predicate(const char *lemma){
    return one(lemma,"stand|sit|lie|reside|live|remain|stay|occupy|locate|situate|base");
}
static bool group_reference(const DocGraph *g,const char *s){
    if(!s)return false;
    Tokens t;tokens(s,&t);if(!t.n)return false;
    LexClassResult r=LEX_UNOBSERVED;
    if(lexicon_classify(g->lexicon,bare(s),"social group",&r,NULL)&&r==LEX_CONFIRMED)return true;
    size_t head=t.n-1;for(size_t i=1;i<t.n;i++)if(eq(&t,i,"of")){head=i-1;break;}
    return one(t.t[head].word,"team|group|society|association|committee|organization|organisation|company|foundation|staff|council|board");
}
static const char *nonperson_topic(const DocGraph *g,const Clause *p){
    const char *a=p->role[(p->aspect&A_PASSIVE)?THEME:ACTOR];
    if(!a||pron(a)||p->role[RECIP]||p->role[DEST]||p->role[TOOL])return NULL;
    if(possible_person(g,a)){
        if(named(a)||strcmp(p->lemma,"occupy")||!p->role[PLACE])return NULL;
        /* The head of an institutional noun phrase may itself have
           a person sense (e.g. a sports position). A partial head
           sense is not proof that the complete noun phrase is human. */
        LexClassResult r=LEX_UNOBSERVED;Tokens t;tokens(a,&t);
        if(lexicon_classify(g->lexicon,bare(a),"person",&r,NULL)&&r==LEX_CONFIRMED)return NULL;
        if(t.n&&lexicon_classify(g->lexicon,t.t[t.n-1].word,"person",&r,NULL)&&r==LEX_CONFIRMED)return NULL;
    }
    if(p->aspect&A_PASSIVE){
        const char *agent=p->role[ACTOR];
        if(agent&&p->relative_head&&same(agent,p->relative_full))agent=p->relative_head;
        return !agent||possible_person(g,agent)||group_reference(g,agent)?a:NULL;
    }
    if(!p->role[THEME])return a;
    if(!strcmp(p->lemma,"occupy")&&p->role[PLACE])return a;
    if(one(p->lemma,"contain|include")&&strstr(p->role[THEME]," and "))return a;
    return NULL;
}
static bool plural_ref(const char *s){
    if(!s)return false;
    Tokens t;tokens(s,&t);return t.n&&(lexical_nominal_plural(t.t[t.n-1].word)||strstr(s," and "));
}
/* Resolve human reference by compatible nominal senses rather than
 * treating every human participant as interchangeable. Unknown gender
 * remains compatible with both and therefore blocks a competing candidate.
 * Never infer gender from spelling of a proper name. */
static unsigned human_gender(const DocGraph *g,const char *s){
    if(!s||named(s)||pron(s)||strstr(s,"'s "))return 0;
    Tokens t;tokens(s,&t);if(!t.n||t.limited)return 0;
    const char *term=bare(s);LexSenses human={0},male={0},female={0};
    if(!lexicon_narrow(g->lexicon,term,"person",&human))return 0;
    if(!human.n){term=t.t[t.n-1].word;if(!lexicon_narrow(g->lexicon,term,"person",&human))return 0;}
    if(!human.n||human.limited||
       !lexicon_narrow(g->lexicon,term,"male person",&male)||
       !lexicon_narrow(g->lexicon,term,"female person",&female)||male.limited||female.limited)return 0;
    bool m=true,f=true;
    for(size_t i=0;i<human.n;i++){
        bool mm=false,ff=false;
        for(size_t j=0;j<male.n;j++)if(human.id[i]==male.id[j])mm=true;
        for(size_t j=0;j<female.n;j++)if(human.id[i]==female.id[j])ff=true;
        m=m&&mm;f=f&&ff;
    }
    return m!=f?(m?1u:2u):0u;
}
static const char *human_reference(const DocGraph *g,const Clause *p,const char *pronoun,const char *exclude){
    unsigned want=(chat_equal(pronoun,"he")||chat_equal(pronoun,"him")||chat_equal(pronoun,"his"))?1u:2u;
    const char *unique=NULL;unsigned roles[]={ACTOR,THEME,RECIP,DEST,TOOL};
    for(size_t j=0;j<sizeof roles/sizeof *roles;j++){
        const char *candidate=p->role[roles[j]];
        if(!candidate||pron(candidate)||object_pronoun(candidate)||plural_ref(candidate)||
           (exclude&&same(candidate,exclude))||!possible_person(g,candidate))continue;
        unsigned gender=human_gender(g,candidate);
        if(gender&&gender!=want)continue;
        if(unique&&!same(unique,candidate))return NULL;
        unique=candidate;
    }
    return unique;
}
static const char *object_reference(const DocGraph *g,const Clause *p,const Clause *c,const char *pronoun){
    const char *unique=NULL;unsigned roles[]={ACTOR,THEME,RECIP,TOOL};
    if(!c->role[ACTOR]||pron(c->role[ACTOR]))return NULL;
    for(size_t j=0;j<sizeof roles/sizeof *roles;j++){
        const char *candidate=p->role[roles[j]];
        if(!candidate||pron(candidate)||object_pronoun(candidate)||same(candidate,c->role[ACTOR]))continue;
        bool plural=plural_ref(candidate),human=possible_person(g,candidate);
        bool match=chat_equal(pronoun,"them")?plural:chat_equal(pronoun,"it")?!plural&&!human:!plural&&human;
        if(match&&one(pronoun,"him|her")){unsigned gender=human_gender(g,candidate);if(gender&&gender!=(chat_equal(pronoun,"him")?1u:2u))match=false;}
        if(!match)continue;
        if(unique&&!same(unique,candidate))return NULL;
        unique=candidate;
    }
    return unique;
}
static bool resolve(DocGraph *g,Clause *c){
    if(!g->n||!g->bridge||c->scope!=S_ASSERT||c->speech)return true;
    Clause *p=&g->v[g->n-1];if(p->japanese||c->japanese||p->scope!=S_ASSERT||p->speech||(p->role[COMP]&&p->complement!=C_RESULTATIVE)||p->role[PURPOSE])return true;
    unsigned subject_role=(c->aspect&A_PASSIVE)?THEME:ACTOR;
    char *a=c->role[subject_role];const char *prior=NULL;
    bool changed=false;
    if(a&&pron(a)){
        if(chat_equal(a,"it")){
            if((p->aspect&A_PASSIVE)&&p->role[THEME]&&!possible_person(g,p->role[THEME])&&
               (!p->role[ACTOR]||possible_person(g,p->role[ACTOR]))&&!p->role[RECIP]&&!p->role[DEST]&&!p->role[TOOL])prior=p->role[THEME];
            else if(p->role[THEME]&&named(p->role[ACTOR])&&!named(p->role[THEME])&&!p->role[RECIP]&&!p->role[DEST]&&!p->role[PLACE])prior=p->role[THEME];
            else if(p->role[ACTOR]&&bare(p->role[ACTOR])!=p->role[ACTOR]&&!p->role[THEME]&&!p->role[RECIP]&&!p->role[DEST]&&
                !possible_person(g,p->role[ACTOR]))prior=p->role[ACTOR];
            if(!prior&&!g->observed){
                prior=nonperson_topic(g,p);
                const char *subject=p->role[ACTOR];
                if(!prior&&named(subject)&&one(p->lemma,"be|stand|sit|lie|occupy|reside|live|remain|stay")&&p->role[PLACE]&&
                   !p->role[THEME]&&!p->role[RECIP]&&!p->role[DEST]&&!p->role[TOOL]){
                    /* A named station/building is not a person merely
                       because its name begins with a capital. Do not
                       resolve it when a lexical person reading exists. */
                    Tokens nt;tokens(subject,&nt);LexClassResult r=LEX_UNOBSERVED;
                    if(nt.n&&lexicon_classify(g->lexicon,nt.t[nt.n-1].word,"artifact",&r,NULL)&&r==LEX_CONFIRMED)prior=subject;
                }
            }
        }else if(chat_equal(a,"they")){
            if(p->role[ACTOR]&&(strstr(p->role[ACTOR]," and ")||lexical_nominal_plural(p->role[ACTOR]))&&!p->role[RECIP])prior=p->role[ACTOR];
        }else if(person_antecedent(g,p))prior=p->role[ACTOR];
        if(!prior&&!g->observed&&(chat_equal(a,"he")||chat_equal(a,"she")))prior=human_reference(g,p,a,NULL);
        char *owner=NULL;
        if(!prior&&(chat_equal(a,"he")||chat_equal(a,"she"))&&p->role[ACTOR]&&!p->role[RECIP]&&!p->role[DEST]&&!possible_person(g,p->role[THEME])){
            const char *poss=strstr(p->role[ACTOR],"'s ");
            if(poss&&!possible_person(g,poss+3)){
                owner=chat_slice(p->role[ACTOR],(size_t)(poss-p->role[ACTOR]));
                if(owner&&named(owner))prior=owner;
            }
        }
        if(prior){if(!replace_role(c,subject_role,prior,NULL)){free(owner);return false;}changed=true;}
        free(owner);
    }
    /* An explicit possessed attribute retains its owner as part of its
       subject. It does not become the person in the next sentence. */
    if(!changed&&subject_role==ACTOR&&a){
        Tokens t;tokens(a,&t);
        const char *possessor=NULL;
        if(t.n>1&&in(&t,0,"his|her")&&!possible_person(g,t.t[1].a)){
            if(person_antecedent(g,p))possessor=p->role[ACTOR];
            else if(!g->observed)possessor=human_reference(g,p,t.t[0].word,NULL);
        }
        if(possessor){
            ChatBuf b={0};
            if(!cb_add(&b,possessor)||!cb_add(&b,"'s ")||!cb_add(&b,t.t[1].a)){free(b.s);return false;}
            char *owned=cb_take(&b);if(!owned)return false;
            free(c->role[ACTOR]);c->role[ACTOR]=owned;changed=true;
        }
    }
    /* Possessive determiners refer to a document-local owner, not to
       the previous answer or an arbitrary nearest noun. A follow-up
       attribute of an already named owner may retain that owner; do
       not transfer ownership from an unrelated object. */
    if(!g->observed&&!changed&&a){
        Tokens t;tokens(a,&t);
        if(t.n>1&&eq(&t,0,"its")){
            const char *owner=nonperson_topic(g,p);char *owned_by=NULL;
            const char *subject=p->role[(p->aspect&A_PASSIVE)?THEME:ACTOR];
            const char *poss=subject?strstr(subject,"'s "):NULL;
            if(poss&&possible_person(g,poss+3)){
                owned_by=chat_slice(subject,(size_t)(poss-subject));
                if(!owned_by)return false;
                if(!possible_person(g,owned_by))owner=owned_by;
            }
            if(owner){
                ChatBuf b={0};bool ok=cb_add(&b,owner)&&cb_add(&b,"'s ")&&cb_add(&b,t.t[1].a);
                char *value=ok?cb_take(&b):NULL;free(b.s);
                if(!value){free(owned_by);return false;}
                free(c->role[subject_role]);c->role[subject_role]=value;changed=true;
            }
            free(owned_by);
        }
    }
    /* Recipients of a subsequent transfer may refer to the unique named
       previous actor, but never to the current actor (reflexive case). */
    if(c->role[RECIP]&&one(c->role[RECIP],"him|her")&&person_antecedent(g,p)&&
       c->role[ACTOR]&&!pron(c->role[ACTOR])&&!same(c->role[ACTOR],p->role[ACTOR])){
        if(!replace_role(c,RECIP,p->role[ACTOR],NULL))return false;
        changed=true;
    }
    if(!g->observed&&!(c->aspect&A_PASSIVE)&&c->role[THEME]&&one(c->role[THEME],"it|them|him|her")){
        const char *object=object_reference(g,p,c,c->role[THEME]);
        if(object){if(!replace_role(c,THEME,object,NULL))return false;changed=true;c->projection=true;}
    }
    if(changed){
        ChatBuf b={0};
        if(!cb_add(&b,p->source)||!cb_add(&b,"\n")||!cb_add(&b,c->source)){free(b.s);return false;}
        char *proof=cb_take(&b);if(!proof)return false;free(c->source);c->source=proof;
    }
    return true;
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
static bool nominal_coordinator_tail(const Knowledge *k,const Tokens *t,size_t a,size_t z){
    if(a>=z||!np(t,a,z)||!lexical_nominal_plural(t->t[z-1].word)||
       !nominal_inflected(k,t->t[z-1].word)||isupper((unsigned char)*t->t[a].a))return false;
    for(size_t j=a;j<z;j++)if(aux(t->t[j].word)||in(t,j,"he|she|it|they|we|i|you")||
        adjunct(t,j,z,false,false)>=0)return false;
    return true;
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
        /* A coordinated plural noun phrase can end in a third-person
           verb homograph. When it parallels the matrix object and has
           no independent subject marker, preserve the enumeration. */
        if(eq(t,i,"and")&&left.role[THEME]&&nominal_coordinator_tail(k,t,i+1,z)){clause_free(&left);continue;}
        bool ok=chain_parse(k,t,i+1,z,NULL,source,&right,depth+1,budget);
        /* Coordination inherits the grammatical subject, not the
           semantic agent. A passive patient can be the subject of
           the next active finite predicate, without attributing that
           action to the optional by-phrase participant. */
        const char *subject=left.role[(left.aspect&A_PASSIVE)?THEME:ACTOR];
        if(!ok&&!left.negative&&subject&&!eq(t,i,";"))
            ok=chain_parse(k,t,i+1,z,subject,source,&right,depth+1,budget);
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
static bool full_surface_clause(const Knowledge *k,const char *s,Clause *c,Pred *p,size_t *front);
static bool strict_clause(const Knowledge *k,const char *s,Clause *c,Pred *p,char original[80]);
/* A grammatical passive subject is the patient, not an invented agent.
 * An atomic operand may retain an ordinary temporal prepositional
 * phrase, but must never absorb an unparsed finite subordinate clause. */
static bool discourse_atom(const Knowledge *k,const Tokens *t,size_t a,size_t z,const char *source,Clause *c,bool contrast){
    if(a>=z)return false;
    bool temporal=false;
    for(size_t i=a;i<z;i++){
        if(t->t[i].quote||in(t,i,"and|or|but|if|unless|whether|although|because|when|while|that|who|which|,|;|:"))return false;
        if(in(t,i,"before|after")){
            Clause tail={0};
            bool finite=clause(k,t,i+1,z,NULL,source,&tail);
            clause_free(&tail);if(finite)return false;
            temporal=true;
        }
    }
    if(temporal){
        /* Require full token accounting for a non-clausal time phrase. */
        char *raw=slice(t,a,z);if(!raw)return false;
        Pred p={0};size_t front=0;
        bool ok=full_surface_clause(k,raw,c,&p,&front);free(raw);
        if(!ok)return false;
        if(!chat_text(&c->source,source)){clause_free(c);return false;}
    }else if(!clause(k,t,a,z,NULL,source,c))return false;
    const char *subject=c->role[(c->aspect&A_PASSIVE)?THEME:ACTOR];
    if(c->scope!=S_ASSERT||c->speech||c->role[COMP]||c->role[PURPOSE]||(!contrast&&c->negative)||
       !subject||pron(subject)||c->tense==T_FUTURE||
       (c->role[ACTOR]&&pron(c->role[ACTOR]))){
        clause_free(c);return false;
    }
    return true;
}
static bool discourse_operand(const Knowledge *k,const Tokens *t,size_t a,size_t z,const char *source,Clause *c){
    return discourse_atom(k,t,a,z,source,c,false);
}
/* External propositions use the same parser, but cannot be grounded
 * by the permissive extraction fallback. */
static bool observed_operand(const Knowledge *k,const Tokens *t,size_t a,size_t z,const char *source,Clause *c){
    char *raw=slice(t,a,z);if(!raw)return false;
    Pred p={0};size_t front=0;bool ok=full_surface_clause(k,raw,c,&p,&front);free(raw);
    if(!ok)return false;
    if(front||c->scope!=S_ASSERT||c->speech||c->role[COMP]||c->role[PURPOSE]||c->negative||!c->role[ACTOR]||pron(c->role[ACTOR])||c->tense==T_FUTURE||!chat_text(&c->source,source)){
        clause_free(c);return false;
    }
    return true;
}
static bool observed_pair(const Knowledge *k,DocGraph *g,const Tokens *t,size_t z,const char *source,bool *used){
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
    bool parsed=g->observed?(observed_operand(k,t,sa,sz,source,&sub)&&observed_operand(k,t,ma,mz,source,&main)):
        (discourse_operand(k,t,sa,sz,source,&sub)&&discourse_operand(k,t,ma,mz,source,&main));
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
/* Source composition is planned before any frame is published. Each
 * node owns the exact atomic surface, each relation references nodes,
 * and matrix identifies the governing event of a composed span.
 * Fronted clauses with explicit commas bind recursively to that matrix.
 * Unpunctuated competing attachments are not selected by token order.
 * External observations retain their independent stricter pair grammar. */
typedef struct {Clause c;size_t a,z;} DiscourseNode;
typedef struct {size_t sub,main,marker;EdgeKind kind;bool reverse;} PlannedEdge;
typedef struct {
    DiscourseNode nodes[DG_CHAIN];PlannedEdge edges[DG_CHAIN];
    size_t n,en,matrix;
} DiscoursePlan;
static void discourse_plan_free(DiscoursePlan *p){
    for(size_t i=0;i<p->n;i++)clause_free(&p->nodes[i].c);
    *p=(DiscoursePlan){0};
}
static bool discourse_marker(const Tokens *t,size_t i){return in(t,i,"because|before|after|when|although");}
static EdgeKind discourse_kind(const Tokens *t,size_t i){
    return eq(t,i,"because")?EDGE_CAUSE:eq(t,i,"when")?EDGE_WHEN:eq(t,i,"although")?EDGE_CONTRAST:EDGE_BEFORE;
}
static bool discourse_leaf(const Knowledge *k,const Tokens *t,size_t a,size_t z,const char *source,DiscoursePlan *p){
    Clause c={0};
    if(!discourse_atom(k,t,a,z,source,&c,true))return false;
    p->nodes[0]=(DiscourseNode){c,a,z};p->n=1;p->matrix=0;return true;
}
static bool discourse_join(const Tokens *t,size_t marker,DiscoursePlan *sub,DiscoursePlan *main,DiscoursePlan *out){
    if(sub->n+main->n>DG_CHAIN||sub->en+main->en+1>=DG_CHAIN)return false;
    Clause *s=&sub->nodes[sub->matrix].c,*m=&main->nodes[main->matrix].c;
    EdgeKind kind=discourse_kind(t,marker);
    if(kind!=EDGE_CONTRAST&&(s->negative||m->negative))return false;
    if((kind==EDGE_BEFORE||kind==EDGE_WHEN)&&(s->tense!=T_PAST||m->tense!=T_PAST))return false;
    size_t offset=sub->n;
    for(size_t i=0;i<sub->n;i++)out->nodes[i]=sub->nodes[i];
    for(size_t i=0;i<main->n;i++)out->nodes[offset+i]=main->nodes[i];
    out->n=offset+main->n;out->matrix=offset+main->matrix;
    for(size_t i=0;i<sub->en;i++)out->edges[out->en++]=sub->edges[i];
    for(size_t i=0;i<main->en;i++){
        PlannedEdge e=main->edges[i];e.sub+=offset;e.main+=offset;out->edges[out->en++]=e;
    }
    out->edges[out->en++]=(PlannedEdge){sub->matrix,out->matrix,marker,kind,eq(t,marker,"before")};
    *sub=(DiscoursePlan){0};*main=(DiscoursePlan){0};return true;
}
static bool discourse_plan(const Knowledge *k,const Tokens *t,size_t a,size_t z,const char *source,DiscoursePlan *out,unsigned depth,unsigned *budget){
    if(a>=z||depth>=DG_CHAIN||!*budget)return false;
    --*budget;
    if(discourse_marker(t,a)){
        /* A fronted finite operand must end at an actual comma. A
         * compound governing expression is then parsed independently. */
        for(size_t i=a+2;i+2<z;i++)if(eq(t,i,",")){
            DiscoursePlan sub={0},main={0};
            bool ok=discourse_plan(k,t,a+1,i,source,&sub,depth+1,budget)&&
                discourse_plan(k,t,i+1,z,source,&main,depth+1,budget)&&discourse_join(t,a,&sub,&main,out);
            discourse_plan_free(&sub);discourse_plan_free(&main);
            if(ok)return true;
            /* Do not search across another possible attachment comma. */
            break;
        }
    }
    /* A postposed relation requires two atomic operands. Multiple
       successful candidate attachments are ambiguity, not extra facts. */
    bool ambiguous=false;DiscoursePlan chosen={0};
    for(size_t i=a+2;i+2<z&&*budget;i++)if(discourse_marker(t,i)){
        --*budget;
        DiscoursePlan sub={0},main={0},candidate={0};
        bool ok=discourse_leaf(k,t,a,i,source,&main)&&discourse_leaf(k,t,i+1,z,source,&sub)&&
            discourse_join(t,i,&sub,&main,&candidate);
        discourse_plan_free(&sub);discourse_plan_free(&main);
        if(ok){
            if(chosen.n){ambiguous=true;discourse_plan_free(&candidate);break;}
            chosen=candidate;
        }
    }
    if(ambiguous||!*budget){discourse_plan_free(&chosen);return false;}
    if(chosen.n){*out=chosen;return true;}
    return discourse_leaf(k,t,a,z,source,out);
}
static bool discourse_pair(const Knowledge *k,DocGraph *g,const Tokens *t,size_t z,const char *source,bool *used){
    *used=false;
    if(g->observed)return observed_pair(k,g,t,z,source,used);
    bool marked=false;
    for(size_t i=0;i<z;i++){if(t->t[i].quote)return true;if(discourse_marker(t,i))marked=true;}
    if(!marked)return true;
    unsigned budget=128;DiscoursePlan p={0};
    if(!discourse_plan(k,t,0,z,source,&p,0,&budget)||!p.en){discourse_plan_free(&p);return true;}
    if(g->n+p.n>DG_FRAMES||g->en+p.en>DG_FRAMES){g->limited=true;discourse_plan_free(&p);return true;}
    /* Stage exact endpoint spans and governing adjuncts before adoption. */
    DiscourseEdge prepared[DG_CHAIN]={0};bool ok=true;
    for(size_t i=0;i<p.en&&ok;i++){
        PlannedEdge *e=&p.edges[i];DiscourseNode *s=&p.nodes[e->sub],*m=&p.nodes[e->main];
        char *sub=slice(t,s->a,s->z),*main=slice(t,m->a,m->z);
        if(!sub||!main){free(sub);free(main);ok=false;break;}
        prepared[i]=(DiscourseEdge){g->n+(e->reverse?e->main:e->sub),g->n+(e->reverse?e->sub:e->main),e->kind,e->reverse?main:sub,e->reverse?sub:main};
        if(e->kind!=EDGE_CONTRAST){
            unsigned role=e->kind==EDGE_CAUSE?CAUSE:TIME;
            ChatBuf b={0};
            if(m->c.role[role])ok=cb_add(&b,m->c.role[role])&&cb_add(&b,"\n");
            if(ok&&e->kind!=EDGE_CAUSE)ok=cb_add(&b,t->t[e->marker].word)&&cb_add(&b," ");
            if(ok)ok=cb_add(&b,sub);
            char *v=ok?cb_take(&b):NULL;if(!v){free(b.s);ok=false;break;}
            if(m->c.role[role])m->c.multiple_roles|=1u<<role;
            free(m->c.role[role]);m->c.role[role]=v;
        }
    }
    if(ok&&g->n+p.n>g->cap){
        size_t cap=g->cap?g->cap:32;while(cap<g->n+p.n)cap*=2;
        Clause *v=realloc(g->v,cap*sizeof(*v));if(!v)ok=false;else{g->v=v;g->cap=cap;}
    }
    if(ok&&g->en+p.en>g->ecap){
        size_t cap=g->ecap?g->ecap:16;while(cap<g->en+p.en)cap*=2;
        DiscourseEdge *v=realloc(g->edges,cap*sizeof(*v));if(!v)ok=false;else{g->edges=v;g->ecap=cap;}
    }
    if(ok){
        for(size_t i=0;i<p.n;i++){g->v[g->n++]=p.nodes[i].c;p.nodes[i].c=(Clause){0};}
        for(size_t i=0;i<p.en;i++){g->edges[g->en++]=prepared[i];prepared[i]=(DiscourseEdge){0};}
        g->bridge=true;*used=true;
    }
    for(size_t i=0;i<p.en;i++){free(prepared[i].from_text);free(prepared[i].to_text);}
    discourse_plan_free(&p);return ok;
}
/* Authoring and dialogue consume the same verified edge semantics.
 * This observation describes supplied text only, never global truth. */
void doc_discourse_observation_free(DocDiscourseObservation *o){
    free(o->from);free(o->to);*o=(DocDiscourseObservation){0};
}
void doc_discourse_set_free(DocDiscourseSet *s){
    for(size_t i=0;i<s->n;i++)doc_discourse_observation_free(&s->v[i]);
    free(s->v);*s=(DocDiscourseSet){0};
}
bool doc_discourse_set_clone(const DocDiscourseSet *s,DocDiscourseSet *out){
    *out=(DocDiscourseSet){0};if(!s->n)return true;
    out->v=calloc(s->n,sizeof(*out->v));if(!out->v)return false;
    out->n=s->n;
    for(size_t i=0;i<s->n;i++){
        out->v[i]=(DocDiscourseObservation){s->v[i].kind,chat_dup(s->v[i].from),chat_dup(s->v[i].to)};
        if(!out->v[i].from||!out->v[i].to){doc_discourse_set_free(out);return false;}
    }
    return true;
}
bool doc_discourse_set(const Knowledge *k,const char *source,DocDiscourseSet *out){
    *out=(DocDiscourseSet){0};
    if(!source||!chat_is_english(source)||strlen(source)>CHAT_TEXT_MAX||strchr(source,'?'))return true;
    Tokens t;tokens(source,&t);if(t.limited)return true;
    size_t z=endpunct(&t,t.n);if(!z)return true;
    DocGraph *g=calloc(1,sizeof(*g));if(!g)return false;
    bool used=false,ok=discourse_pair(k,g,&t,z,source,&used);
    if(ok&&used&&g->en){
        out->v=calloc(g->en,sizeof(*out->v));if(!out->v)ok=false;
        else{
            out->n=g->en;
            for(size_t i=0;i<g->en;i++){
                DiscourseEdge *ed=&g->edges[i];DocDiscourseObservation *o=&out->v[i];
                o->from=ed->from_text;o->to=ed->to_text;ed->from_text=ed->to_text=NULL;
                o->kind=ed->kind==EDGE_CAUSE?DOC_EDGE_CAUSE:ed->kind==EDGE_BEFORE?DOC_EDGE_BEFORE:ed->kind==EDGE_WHEN?DOC_EDGE_WHEN:DOC_EDGE_CONTRAST;
            }
        }
    }
    doc_graph_free(g);if(!ok)doc_discourse_set_free(out);return ok;
}
/* The two-operand rewrite engine must never drop another relation. */
bool doc_discourse_observation(const Knowledge *k,const char *source,DocDiscourseObservation *o){
    *o=(DocDiscourseObservation){0};DocDiscourseSet s={0};
    bool ok=doc_discourse_set(k,source,&s);
    if(ok&&s.n==1){*o=s.v[0];s.v[0]=(DocDiscourseObservation){0};}
    doc_discourse_set_free(&s);return ok;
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
static bool group_publish(const Knowledge *k,DocGraph *g,const char *source,bool *used);
/* Recover a terminal relative whose matrix and relative are both
 * interpretable but whose relative has an opaque controlled complement.
 * The strict rewrite grammar quite properly cannot rewrite such a
 * complement; reading may still retain its exact literal scope. */
/* A predicative class description licenses its relative property
 * for the stated subject, not for every member of the named class.
 * Preserve the exact description as a separate matrix coordinate.
 * This is distinct from a complement of a belief or report verb. */
static bool reading_predicative_relative(const Knowledge*k,DocGraph*g,const Tokens*t,size_t z,const char*source,bool*used){
    *used=false;if(g->observed||z<5)return true;
    size_t relpos=z;
    for(size_t i=0;i<z;i++){
        if(t->t[i].quote||in(t,i,"if|unless|whether|or|either|perhaps|possibly|probably|allegedly|not|never"))return true;
        if(in(t,i,"that|which|who")){if(relpos!=z)return true;relpos=i;}
    }
    if(relpos<3||relpos+1>=z||eq(t,relpos-1,","))return true;
    Clause main={0},rel={0};
    if(!clause(k,t,0,relpos,NULL,source,&main))return true;
    if(strcmp(main.lemma,"be")||main.scope!=S_ASSERT||main.negative||main.aspect||main.tense==T_FUTURE||
       !main.role[ACTOR]||!main.role[THEME]||!(bare(main.role[THEME])!=main.role[THEME]&&(tolower((unsigned char)main.role[THEME][0])=='a'))||main.role[COMP]||
       main.role[PURPOSE]||main.role[CAUSE])goto miss_pred_relative;
    Tokens desc;tokens(main.role[THEME],&desc);
    if(desc.n<2||!np(&desc,0,desc.n)||!nominal_inflected(k,desc.t[desc.n-1].word))goto miss_pred_relative;
    for(size_t i=0;i<desc.n;i++)if(in(&desc,i,"fake|former|alleged|possible|hypothetical|imaginary|toy|would-be|and|or"))goto miss_pred_relative;
    if(!clause(k,t,relpos+1,z,main.role[ACTOR],source,&rel)||rel.scope!=S_ASSERT||rel.speech||
       !rel.role[ACTOR]||rel.negative)goto miss_pred_relative;
    /* The relative must denote the same subject; no new world entity
       or actual occurrence of an infinitival complement is asserted. */
    main.projection=rel.projection=true;
    if(g->n>DG_FRAMES-2){g->limited=true;clause_free(&main);clause_free(&rel);*used=true;return true;}
    if(!resolve(g,&main)||!append(g,&rel)||!append(g,&main)){clause_free(&main);clause_free(&rel);return false;}
    *used=true;return true;
miss_pred_relative:
    clause_free(&main);clause_free(&rel);return true;
}
static bool reading_terminal_relative(const Knowledge *k,DocGraph *g,const Tokens *t,size_t z,const char *source,bool *used){
    *used=false;
    size_t m=z;
    for(size_t i=0;i<z;i++){
        if(t->t[i].quote||in(t,i,"if|unless|whether|although|or|;|:"))return true;
        if(in(t,i,"who|which")){
            if(m!=z)return true;
            m=i;
        }
    }
    if(m<2||m+2>=z)return true;
    size_t end=eq(t,m-1,",")?m-1:m;
    bool restrictive=end==m;
    Clause main={0},rel={0};
    if(!clause(k,t,0,end,NULL,source,&main))return true;
    if(main.scope!=S_ASSERT||main.speech||main.role[COMP]||main.role[PURPOSE])goto miss;
    unsigned attach=ROLE_N;size_t head_start=0;
    unsigned candidates[]={THEME,RECIP,ACTOR,PLACE,DEST,ORIGIN,TOOL};
    for(size_t j=0;j<sizeof candidates/sizeof *candidates;j++){
        unsigned r=candidates[j];
        if((r==ACTOR&&!(main.aspect&A_PASSIVE))||(r==THEME&&(main.aspect&A_PASSIVE))||!main.role[r])continue;
        Tokens h;tokens(main.role[r],&h);
        if(!h.n||h.n>=end)continue;
        char *endspan=slice(t,end-h.n,end);
        if(!endspan){clause_free(&main);return false;}
        bool matches=chat_equal(endspan,main.role[r]);free(endspan);
        if(!matches)continue;
        if(attach!=ROLE_N)goto miss;
        attach=r;head_start=end-h.n;
    }
    if(attach==ROLE_N)goto miss;
    size_t nominal_start=head_start;
    if((attach==PLACE||attach==DEST||attach==ORIGIN||attach==TOOL)&&
        in(t,nominal_start,"in|at|on|under|over|inside|outside|near|beside|behind|between|among|across|through|around|from|to|with|using"))nominal_start++;
    if(nominal_start>=end||!np(t,nominal_start,end))goto miss;
    char *antecedent=slice(t,nominal_start,end);
    if(!antecedent){clause_free(&main);return false;}
    bool bound=!pron(antecedent)&&clause(k,t,m+1,z,antecedent,source,&rel);
    free(antecedent);
    if(!bound||rel.scope!=S_ASSERT||!rel.role[ACTOR]||rel.speech||rel.tense==T_FUTURE)goto miss;
    /* Restrictive modifier of a prepositional argument is retained by
       the existing full surface parser; don't duplicate a preposition
       as part of nominal identity in this fallback. */
    if(restrictive&&nominal_start!=head_start)goto miss;
    if(restrictive){
        char *full=slice(t,head_start,z);
        if(!full){clause_free(&main);clause_free(&rel);return false;}
        main.relative_head=chat_dup(main.role[attach]);main.relative_full=chat_dup(full);
        rel.relative_head=chat_dup(main.role[attach]);rel.relative_full=chat_dup(full);
        if(!main.relative_head||!main.relative_full||!rel.relative_head||!rel.relative_full||
           !chat_text(&rel.role[ACTOR],full)){free(full);clause_free(&main);clause_free(&rel);return false;}
        free(main.role[attach]);main.role[attach]=full;
        if(main.negative||main.tense==T_FUTURE)rel.scope=S_REPORT;
    }
    main.projection=rel.projection=true;
    *used=true;
    if(g->n>DG_FRAMES-2){g->limited=true;g->bridge=false;clause_free(&main);clause_free(&rel);return true;}
    if(!resolve(g,&main)||!append(g,&rel)||!append(g,&main)){clause_free(&main);clause_free(&rel);return false;}
    return true;
miss:
    clause_free(&main);clause_free(&rel);return true;
}
/* Recover an asserted matrix independently of an opaque subordinate
 * clause. A causal/temporal/concessive adjunct is not the complement
 * of a speech or belief verb, and does not itself establish an event.
 * Retain the complete adjunct as an operand and original source as
 * evidence. Conditional and alternative scopes are never projected. */
static bool reading_matrix_adjunct(const Knowledge*k,DocGraph*g,const Tokens*t,size_t z,const char*source,bool*used){
    *used=false;if(g->observed||z<5)return true;
    size_t marker=SIZE_MAX,start=0,end=z,aa=0,az=0;
    for(size_t i=0;i<z;i++){
        if(t->t[i].quote||in(t,i,"if|unless|whether|or|instead|rather"))return true;
        if(!in(t,i,"because|although|though|while|when|after|before"))continue;
        if(marker!=SIZE_MAX)return true;
        marker=i;
    }
    if(marker==SIZE_MAX)return true;
    bool front=marker==0;
    if(front){
        size_t sep=1;while(sep<z&&!eq(t,sep,","))sep++;
        if(sep<3||sep+2>=z)return true;
        start=sep+1;aa=1;az=sep;
    }else{
        if(marker<2||marker+2>=z)return true;
        end=marker;while(end>0&&eq(t,end-1,","))end--;
        aa=marker+1;az=z;
    }
    /* Do not turn a prepositional time phrase into a subordinate
       clause; the ordinary typed adjunct parser already handles it.
       Require a finite predicate outside the matrix span. */
    bool finite=false;
    for(size_t i=aa+1;i<az;i++){
        if(aux(t->t[i].word)){finite=true;break;}
        LexVerb v={0};
        if(verb(k,t,i,LX_PAST|LX_THIRD,&v)&&!nominal_word(k,t->t[i].word)){finite=true;break;}
    }
    if(!finite)return true;
    for(size_t j=start;j<end;j++)if(in(t,j,"that|which|who|and|but|;|:")||t->t[j].quote)return true;
    Clause c={0};
    if(!clause(k,t,start,end,NULL,source,&c))return true;
    if(c.scope!=S_ASSERT||c.speech||c.negative||c.role[COMP]||c.role[PURPOSE]||c.tense==T_FUTURE||
       !c.role[(c.aspect&A_PASSIVE)?THEME:ACTOR]){
        clause_free(&c);return true;
    }
    bool causal=eq(t,marker,"because"),contrast=in(t,marker,"although|though");
    bool ok=true;
    if(!contrast){
        unsigned role=causal?CAUSE:TIME;
        if(c.role[role]){clause_free(&c);return true;}
        ChatBuf b={0};
        if(!causal)ok=cb_add(&b,t->t[marker].word)&&cb_add(&b," ");
        if(ok)ok=cb_addn(&b,t->t[aa].a,(size_t)(t->t[az-1].z-t->t[aa].a));
        if(ok)c.role[role]=cb_take(&b);else free(b.s);
        ok=ok&&c.role[role];
    }
    c.projection=true;
    if(ok)ok=resolve(g,&c)&&append(g,&c);
    clause_free(&c);if(ok)*used=true;return ok;
}
/* Reduced predication has an explicit syntactic controller. Bind
 * the omitted participant to the independently parsed matrix subject
 * or perception object; do not select a nearby noun by token distance.
 * The nonfinite surface is realized only to reuse the same clause
 * compiler, with the original unmodified source as evidence. */
static bool controlled_participle(const Knowledge*k,const Tokens*t,size_t a,size_t z,const char*controller,unsigned time,const char*source,Clause*out){
    *out=(Clause){0};
    if(!controller||a>=z||z-a>64||time==T_FUTURE)return false;
    for(size_t i=a;i<z;i++){
        if(t->t[i].quote||in(t,i,"if|unless|whether|or|although|might|could|would|should|may|not|never|possibly|probably|perhaps|allegedly|reportedly|assuming|supposing|considering|given|provided"))return false;
    }
    LexVerb p={0};bool progressive=verb(k,t,a,LX_ING,&p);
    if(!progressive&&!verb(k,t,a,LX_PART,&p))return false;
    if(speechverb(p.lemma))return false;
    Tokens ct;tokens(controller,&ct);
    if(!ct.n||ct.limited)return false;
    bool plural=lexical_nominal_plural(ct.t[ct.n-1].word)||in(&ct,0,"we|they|you")||strstr(controller," and ");
    /* An initial past participle denotes an actual passive background
       event, not a modifier applied to the matrix verb. A present
       participle retains simultaneous aspect and matrix time. */
    const char *auxiliary=progressive&&time==T_PRESENT?(plural?"are ":"is "):(plural?"were ":"was ");
    char *tail=slice(t,a,z);if(!tail)return false;
    ChatBuf b={0};bool built=cb_add(&b,auxiliary)&&cb_add(&b,tail);free(tail);
    if(!built){free(b.s);return false;}
    Tokens st;tokens(b.s,&st);Clause c={0};
    bool parsed=clause(k,&st,0,st.n,controller,source,&c)&&c.scope==S_ASSERT&&!c.speech&&!c.negative&&
        chat_equal(c.lemma,p.lemma)&&(progressive?(c.aspect&A_PROGRESS):(c.aspect&A_PASSIVE));
    free(b.s);
    if(!parsed){clause_free(&c);return false;}
    c.projection=true;*out=c;return true;
}
static bool reading_reduced_predication(const Knowledge*k,DocGraph*g,const Tokens*t,size_t z,const char*source,bool*used){
    *used=false;if(g->observed||z<5)return true;
    /* Only a paired subject apposition or a fronted comma-closed
       participial adjunct licenses a subject-controlled proposition. */
    size_t comma=0;while(comma<z&&!eq(t,comma,","))comma++;
    if(comma>0&&comma+2<z){
        size_t a=0,b=comma,matrix=comma+1;char *subject=NULL;
        LexVerb initial={0};
        bool front=verb(k,t,0,LX_PART|LX_ING,&initial);
        if(!front&&np(t,0,comma)){
            size_t close=comma+1;while(close<z&&!eq(t,close,","))close++;
            if(close>comma+1&&close+1<z){
                a=comma+1;b=close;matrix=close+1;subject=slice(t,0,comma);
                if(!subject)return false;
            }
        }
        if(front||subject){
            Clause main={0},sub={0};
            if(clause(k,t,matrix,z,subject,source,&main)&&main.scope==S_ASSERT&&!main.speech&&!main.role[COMP]&&main.tense!=T_FUTURE){
                const char *controller=main.role[(main.aspect&A_PASSIVE)?THEME:ACTOR];
                if(controlled_participle(k,t,a,b,controller,main.tense,source,&sub)){
                    main.projection=true;
                    bool ok=resolve(g,&sub)&&append(g,&sub)&&resolve(g,&main)&&append(g,&main);
                    clause_free(&sub);clause_free(&main);free(subject);if(ok)*used=true;return ok;
                }
            }
            clause_free(&main);free(subject);
        }
    }
    /* Perception and discovery bind their direct object to an observed
       simultaneous action. A request, intention, reported proposition
       or negated discovery is not evidence that the action happened. */
    for(size_t i=3;i+1<z;i++){
        LexVerb v={0};if(!verb(k,t,i,LX_ING,&v)||t->t[i].quote)continue;
        Clause main={0},sub={0};
        if(!clause(k,t,0,i,NULL,source,&main))continue;
        if(main.scope!=S_ASSERT||main.negative||main.speech||main.role[COMP]||main.role[PURPOSE]||!main.role[THEME]||
           !one(main.lemma,"find|see|hear|watch|notice|observe|catch|discover|spot")||
           (main.aspect&A_PASSIVE)){clause_free(&main);continue;}
        Tokens object;tokens(main.role[THEME],&object);
        bool nominal=np(&object,0,object.n)&&!pron(main.role[THEME])&&!object_pronoun(main.role[THEME]);
        if(nominal&&controlled_participle(k,t,i,z,main.role[THEME],main.tense,source,&sub)){
            main.projection=true;
            bool ok=resolve(g,&main)&&append(g,&main)&&resolve(g,&sub)&&append(g,&sub);
            clause_free(&main);clause_free(&sub);if(ok)*used=true;return ok;
        }
        clause_free(&main);
    }
    return true;
}
/* A quoted utterance is an operand of its reporting clause, not a
 * world assertion. Dialogue often places that operand first. Compile
 * the attribution in either grammatical order and retain the original
 * quote as a complement; do not infer an unlabelled speaker. */
static bool reading_quote_first(const Knowledge*k,DocGraph*g,const Tokens*t,size_t z,const char*source,bool*used){
    *used=false;if(g->observed||z<5||!eq(t,0,"\""))return true;
    size_t close=1;while(close<z&&!eq(t,close,"\""))close++;
    if(close<2||close+2>=z)return true;
    size_t a=close+1;while(a<z&&in(t,a,",|:|.|!|?"))a++;
    if(a+1>=z)return true;
    for(size_t j=a;j<z;j++)if(t->t[j].quote||in(t,j,"if|unless|whether|or|and|but|not|never|possibly|probably|perhaps|maybe"))return true;
    Clause c={0};bool parsed=clause(k,t,a,z,NULL,source,&c);
    if(parsed&&(!c.speech||c.scope!=S_ASSERT||c.negative||!c.role[ACTOR]||c.role[COMP]||c.role[PURPOSE]||
        (c.role[THEME]&&!one(c.lemma,"tell|ask")))){
        clause_free(&c);parsed=false;
    }
    if(!parsed){
        Pred pp={0};
        if(!predicate(k,t,a,z,LX_PAST|LX_THIRD,&pp)||pp.scope!=S_ASSERT||pp.negative||pp.aspect||!speechverb(pp.lemma))return true;
        size_t b=pp.end,end=z,recipient=z;
        for(size_t j=b+1;j<z;j++)if(eq(t,j,"to")){if(recipient!=z)return true;recipient=j;end=j;}
        while(end>b+1&&adverb(t->t[end-1].word))end--;
        if(!np(t,b,end)||(recipient<z&&!np(t,recipient+1,z)))return true;
        /* Attributed speech cannot contain an unbound second predicate
           in the proposed speaker noun phrase. */
        for(size_t j=b+1;j<end;j++){LexVerb x={0};if(verb(k,t,j,LX_PAST|LX_THIRD,&x)&&!nominal_inflected(k,t->t[j].word))return true;}
        c.role[ACTOR]=slice(t,b,end);c.role[RECIP]=recipient<z?slice(t,recipient+1,z):NULL;
        c.source=chat_dup(source);c.action=slice(t,a,z);
        if(!c.role[ACTOR]||!c.source||!c.action||(recipient<z&&!c.role[RECIP])){clause_free(&c);return false;}
        strcpy(c.lemma,pp.lemma);c.tense=pp.tense;c.scope=S_ASSERT;c.speech=true;
        if(end<recipient&&!put(&c,MANNER,t,end,recipient)){clause_free(&c);return false;}
    }else if(c.role[THEME]&&!c.role[RECIP]){c.role[RECIP]=c.role[THEME];c.role[THEME]=NULL;}
    c.role[COMP]=slice(t,0,close+1);c.complement=C_QUOTATION;c.projection=true;
    if(!c.role[COMP]){clause_free(&c);return false;}
    *used=true;bool ok=append(g,&c);clause_free(&c);
    /* A speech turn is not a factual narrative bridge. */
    g->bridge=false;return ok;
}
/* Closed fronted discourse and time adjuncts can precede a complete
 * clause. Compile the finite matrix with its original subject, retaining
 * a typed adjunct where it qualifies the event. An unrecognized prefix
 * is never discarded just to obtain a parse. */
static bool reading_fronted_matrix(const Knowledge*k,DocGraph*g,const Tokens*t,size_t z,const char*source,bool*used){
    *used=false;if(g->observed||z<4)return true;
    size_t end=0,start=0;int role=-1;
    if(in(t,0,"then|next|finally|eventually|suddenly|immediately|later|earlier|afterwards|afterward|meanwhile|previously|subsequently")){
        end=1;role=TIME;
    }else if(in(t,0,"however|nevertheless|nonetheless|therefore|thus|consequently|moreover|furthermore|instead|otherwise")){
        /* These markers assert a discourse relation, not a new
           participant or predicate. Do not infer the referenced cause. */
        if(!eq(t,1,",")||in(t,0,"instead|otherwise"))return true;
        end=1;
    }else if(in(t,0,"one|the|that|this|next|last|every|each")&&
             in(t,1,"day|morning|afternoon|evening|night|week|month|year|summer|winter|spring|autumn")){
        end=2;role=TIME;
    }else if(in(t,0,"at|in|on")&&in(t,1,"first|last|once|the")){
        size_t j=2;while(j<z&&j<7&&!eq(t,j,","))j++;
        if(j>=z||!eq(t,j,",")||(!timephrase(t,1,j)&&!in(t,1,"first|last|once")))return true;
        end=j;role=TIME;
    }else if(adverb(t->t[0].word)&&eq(t,1,",")&&!in(t,0,"not|never|possibly|probably|perhaps|maybe|allegedly|reportedly|only|merely|apparently|supposedly|certainly|surely")){
        LexSenses adv={0};if(!lexicon_senses(k->lexicon,t->t[0].word,LEX_EN,LEX_ADV,&adv)||!adv.n)return true;
        /* The adverbial must be lexical manner, not a speaker's
           uncertainty or an unbounded propositional operator. */
        if(!in(t,0,"quickly|slowly|carefully|quietly|loudly|gently|happily|sadly|angrily|calmly|eagerly|reluctantly|patiently|silently|deliberately|accidentally|gracefully|nervously|cautiously"))return true;
        end=1;role=MANNER;
    }else return true;
    start=end;if(eq(t,start,","))start++;
    if(start+2>z)return true;
    for(size_t j=start;j<z;j++)if(t->t[j].quote||in(t,j,"if|unless|whether|or|instead|rather"))return true;
    Clause c={0};if(!clause(k,t,start,z,NULL,source,&c))return true;
    if(c.scope!=S_ASSERT||c.speech||!c.role[(c.aspect&A_PASSIVE)?THEME:ACTOR]||c.role[COMP]||c.role[PURPOSE]){
        clause_free(&c);return true;
    }
    if(role>=0&&!put(&c,(unsigned)role,t,0,end)){clause_free(&c);return false;}
    c.projection=true;*used=true;bool ok=resolve(g,&c)&&append(g,&c);clause_free(&c);return ok;
}
/* Contracted pronoun + auxiliary has two grammatical coordinates but
 * still one original source span. Ambiguous 's and 'd are not guessed.
 * Do not apply to reported, quoted or hypothetical clauses. */
static bool reading_contracted_matrix(const Knowledge*k,DocGraph*g,const Tokens*t,size_t z,const char*source,bool*used){
    *used=false;if(g->observed||z<2||t->limited||t->n>=DG_TOKENS||t->t[0].quote)return true;
    const char*w=t->t[0].word,*apos=strchr(w,'\'');if(!apos)return true;
    size_t n=(size_t)(apos-w);if(!n||n>=16)return true;
    char subject[16];memcpy(subject,w,n);subject[n]=0;
    const char*helper=NULL;
    if(!strcmp(apos,"'m")&&!strcmp(subject,"i"))helper="am";
    else if(!strcmp(apos,"'re")&&one(subject,"you|we|they"))helper="are";
    else if(!strcmp(apos,"'ve")&&one(subject,"i|you|we|they"))helper="have";
    else if(!strcmp(apos,"'ll")&&one(subject,"i|you|he|she|it|we|they"))helper="will";
    else if(!strcmp(apos,"'s")&&one(subject,"he|she|it|that|there")){
        LexVerb ing={0},part={0};
        /* An explicit progressive cannot be a perfect complement. */
        if(verb(k,t,1,LX_ING,&ing)&&!verb(k,t,1,LX_PART,&part))helper="is";
    }
    if(!helper)return true;
    Tokens x=*t;memmove(x.t+2,x.t+1,(x.n-1)*sizeof(DT));x.n++;
    x.t[0].z=x.t[0].a+n;strcpy(x.t[0].word,subject);
    x.t[1]=t->t[0];x.t[1].a=x.t[0].z;strcpy(x.t[1].word,helper);
    unsigned budget=128;ClauseChain chain={0};
    if(!chain_parse(k,&x,0,z+1,NULL,source,&chain,0,&budget))return true;
    for(size_t j=0;j<chain.n;j++)if(chain.clauses[j].speech||chain.clauses[j].scope!=S_ASSERT){
        chain_free(&chain);return true;
    }
    *used=true;return append_chain(g,&chain);
}
/* Recover a matrix whose earliest finite-looking homograph failed
 * to produce a complete clause. The nominal prefix and independent
 * finite agreement are checked before any source fact is published.
 * Multiple viable boundaries are ambiguous, not ordered preferences. */
static bool partial_nominal(const Knowledge*k,const Tokens*t,size_t a,size_t z);
static bool reading_finite_recovery(const Knowledge*k,DocGraph*g,const Tokens*t,size_t z,const char*source,bool*used){
    *used=false;if(z<3||z>64)return true;
    for(size_t i=0;i<z;i++)if(t->t[i].quote||in(t,i,"if|unless|whether|although|but|or|said|told|thought|believed|perhaps|possibly|probably|maybe|reportedly|allegedly"))return true;
    Clause chosen={0};size_t found=0;
    for(size_t i=2;i<z;i++){
        if(!partial_nominal(k,t,0,i))continue;
        /* A genuine finite predicate inside the proposed nominal is
           disqualifying unless independently licensed as nominal/adjective. */
        bool valid=true;
        for(size_t j=1;j<i;j++){
            if(aux(t->t[j].word)){valid=false;break;}
            LexVerb v={0};if(!verb(k,t,j,LX_PAST|LX_THIRD,&v))continue;
            LexSenses adj={0};
            if(!nominal_inflected(k,t->t[j].word)&&(!lexicon_senses(k->lexicon,t->t[j].word,LEX_EN,LEX_ADJ,&adj)||!adj.n||adj.limited)){valid=false;break;}
        }
        if(!valid)continue;
        char*actor=slice(t,0,i);if(!actor){clause_free(&chosen);return false;}
        Clause c={0};bool ok=clause(k,t,i,z,actor,source,&c);free(actor);
        if(!ok||c.scope!=S_ASSERT||c.speech){clause_free(&c);continue;}
        if(++found>1){clause_free(&chosen);clause_free(&c);return true;}
        chosen=c;
    }
    if(found){*used=true;bool ok=resolve(g,&chosen)&&append(g,&chosen);clause_free(&chosen);return ok;}
    return true;
}
static bool sentence_core(const Knowledge *k,DocGraph *g,const char *s){
    Tokens t;tokens(s,&t);t.extended=g->extended;if(t.limited){g->limited=true;g->bridge=false;return true;}size_t z=endpunct(&t,t.n);if(!z)return true;
    bool quote_first=false;if(g->extended&&!reading_quote_first(k,g,&t,z,s,&quote_first))return false;if(quote_first)return true;
    bool paired=false;if(!discourse_pair(k,g,&t,z,s,&paired))return false;if(paired)return true;
    RelativePlan rp={0};
    if(!relative_parse(k,s,&rp)){relative_free(&rp);return false;}
    if(rp.recognized){bool ok=relative_publish(g,&rp,s);relative_free(&rp);return ok;}
    relative_free(&rp);
    if(!g->observed){bool used=false;if(!reading_predicative_relative(k,g,&t,z,s,&used))return false;if(used)return true;if(!reading_terminal_relative(k,g,&t,z,s,&used))return false;if(used)return true;}
    bool grouped=false;if(!group_publish(k,g,s,&grouped))return false;if(grouped)return true;
    if(g->observed){
        Clause c={0};Pred p={0};size_t front=0;char original[80]={0};
        if(!full_surface_clause(k,s,&c,&p,&front)&&!strict_clause(k,s,&c,&p,original)){
            /* Never resolve a later pronoun across an unparsed sentence. */
            g->bridge=false;return true;
        }
        bool ok=resolve(g,&c)&&append(g,&c);clause_free(&c);return ok;
    }
    bool reduced=false;if(!reading_reduced_predication(k,g,&t,z,s,&reduced))return false;if(reduced)return true;
    unsigned budget=512;
    /* A self-motion event followed by a subject-controlled participial
       adjunct states two simultaneous actions. Parse the matrix and
       the nonfinite action independently, retaining the same source
       and explicit actor. An object-controlled or ambiguous attachment
       is never promoted into an asserted event. */
    for(size_t i=3;i+1<z;i++){
        LexVerb v={0};
        if(t.t[i].quote||!verb(k,&t,i,LX_ING,&v)||!object_start(&t,i+1))continue;
        Clause main={0};if(!clause(k,&t,0,i,NULL,s,&main))continue;
        if(main.scope!=S_ASSERT||main.negative||main.role[THEME]||!main.role[ACTOR]||
           (!main.role[DEST]&&!main.role[PLACE])||!one(main.lemma,"walk|run|travel|drive|fly|sail|swim|cycle|ride|hike|march|move|proceed|head|return|go|arrive|leave|enter")){
            clause_free(&main);continue;
        }
        char *tail=slice(&t,i,z);ChatBuf b={0};
        bool built=tail&&cb_add(&b,main.tense==T_PAST?"was ":"is ")&&cb_add(&b,tail);free(tail);
        if(!built){free(b.s);clause_free(&main);return false;}
        Tokens st;tokens(b.s,&st);Clause concurrent={0};
        bool parsed=clause(k,&st,0,st.n,main.role[ACTOR],s,&concurrent)&&concurrent.scope==S_ASSERT&&
            (concurrent.aspect&A_PROGRESS)&&!strcmp(concurrent.lemma,v.lemma)&&!concurrent.speech;
        free(b.s);
        if(!parsed){clause_free(&main);clause_free(&concurrent);continue;}
        bool ok=resolve(g,&main)&&append(g,&main)&&resolve(g,&concurrent)&&append(g,&concurrent);
        clause_free(&main);clause_free(&concurrent);return ok;
    }
    /* Reduced naming relative: a separately supplied name identifies
       the subject of the finite matrix clause. All candidate matrix
       boundaries must agree; the description remains source evidence. */
    for(size_t i=2;i+2<z;i++)if(in(&t,i,"called|named")&&in(&t,0,"a|an|the")&&np(&t,0,i)){
        size_t split=0;Clause chosen={0};char *label=NULL;
        for(size_t j=i+2;j<z;j++){
            if(!np(&t,i+1,j))continue;
            char *name=slice(&t,i+1,j);if(!name){clause_free(&chosen);free(label);return false;}
            Clause m={0};bool ok=clause(k,&t,j,z,name,s,&m);free(name);
            if(!ok||m.scope!=S_ASSERT||m.speech||m.aspect&A_PASSIVE){clause_free(&m);continue;}
            /* A multiword name cannot swallow an earlier finite verb. */
            bool valid=true;for(size_t h=i+1;h+1<j;h++){LexVerb v={0};if(verb(k,&t,h,LX_PAST|LX_THIRD,&v)&&!nominal_word(k,t.t[h].word))valid=false;}
            if(!valid){clause_free(&m);continue;}
            if(split){clause_free(&chosen);clause_free(&m);free(label);label=NULL;split=0;break;}
            split=j;chosen=m;label=slice(&t,0,i);
            if(!label){clause_free(&chosen);return false;}
        }
        if(split){
            chosen.alias=label;bool ok=resolve(g,&chosen)&&append(g,&chosen);clause_free(&chosen);return ok;
        }
        break;
    }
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
    bool matrix_adj=false;if(!reading_matrix_adjunct(k,g,&t,z,s,&matrix_adj))return false;if(matrix_adj)return true;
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
    bool contracted=false;if(g->extended&&!reading_contracted_matrix(k,g,&t,z,s,&contracted))return false;if(contracted)return true;
    bool fronted=false;if(g->extended&&!reading_fronted_matrix(k,g,&t,z,s,&fronted))return false;if(fronted)return true;
    bool recovered=false;if(g->extended&&!reading_finite_recovery(k,g,&t,z,s,&recovered))return false;if(recovered)return true;
    g->bridge=false;
    return true;
}
/* Retain any established canonical frame. When a full source sentence
 * did not compile at all, retry it with the additional grammar before
 * dropping the dialogue bridge. This is not a question-specific route. */
static bool sentence(const Knowledge*k,DocGraph*g,const char*s){
    size_t n=g->n,edges=g->en;bool bridge=g->bridge;
    bool ok=sentence_core(k,g,s);
    if(!ok||g->observed||g->extended||g->limited||g->n!=n||g->en!=edges||strchr(s,'"')||strstr(s,"“")||strstr(s,"”"))return ok;
    g->bridge=bridge;g->extended=true;
    ok=sentence_core(k,g,s);g->extended=false;
    return ok;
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
/* A Japanese event projected from the common particle/conjugation
 * parser occupies the same source graph and evidence selection path.
 * The language tag prevents unsupported cross-language substitutions;
 * its role mapping is explicit and shared by observation and query. */
static unsigned ja_doc_role(unsigned r){
    static const unsigned map[EV_ROLES]={ACTOR,THEME,DEST,ORIGIN,PLACE,TIME,TOOL,CAUSE};
    return r<EV_ROLES?map[r]:ROLE_N;
}
static bool ja_clause(const EventFrame *f,Clause *c){
    *c=(Clause){0};
    if(!f->predicate||strlen(f->predicate)>=sizeof(c->lemma))return false;
    memcpy(c->lemma,f->predicate,strlen(f->predicate)+1);c->japanese=true;
    c->tense=f->tense==EV_PAST?T_PAST:f->tense==EV_FUTURE?T_FUTURE:f->tense==EV_NONPAST?T_PRESENT:T_ANY;
    c->negative=f->negative;c->scope=S_ASSERT;c->source=chat_dup(f->document);
    bool ok=c->source!=NULL;
    for(unsigned r=0;r<EV_ROLES&&ok;r++)if(f->role[r]){c->role[ja_doc_role(r)]=chat_dup(f->role[r]);ok=c->role[ja_doc_role(r)]!=NULL;}
    if(!ok)clause_free(c);
    return ok;
}
static bool ja_sentence(const Knowledge *k,DocGraph *g,const char *s){
    EventFrame f={0};Clause c={0};
    if(!event_parse_strict_ja(k,s,&f)){g->bridge=false;return true;}
    bool ok=true;
    if(f.ask==-2&&f.predicate&&strlen(f.predicate)<sizeof(c.lemma)){
        ok=ja_clause(&f,&c)&&append(g,&c);
        /* No implicit actor or deictic link is licensed across clauses. */
        g->bridge=false;
    }else g->bridge=false;
    clause_free(&c);event_frame_free(&f);return ok;
}
static bool graph_build(const Knowledge *k,const char *body,bool observed,bool extended,DocGraph **out){
    *out=NULL;DocGraph *g=calloc(1,sizeof(*g));if(!g)return false;g->lexicon=k->lexicon;g->observed=observed;g->extended=extended;
    const char *a=body,*p=body;bool quote=false,ok=true;unsigned ja_quotes=0;
    while(*p&&ok){
        if(!quote&&(!strncmp(p,"「",3)||!strncmp(p,"『",3))){ja_quotes++;p+=3;continue;}
        if(!quote&&ja_quotes&&(!strncmp(p,"」",3)||!strncmp(p,"』",3))){ja_quotes--;p+=3;continue;}
        if(!ja_quotes&&quote_at(p)){
            const char *close=p;quote=!quote;p+=quote_width(p);
            if(!quote&&lang_quote_boundary(a,close,p)){
                char *part=chat_slice(a,(size_t)(p-a));if(!part){ok=false;break;}
                if(chat_is_english(part))ok=sentence(k,g,part);
                else g->bridge=false;
                free(part);a=p;
            }
            continue;
        }
        bool jp_end=!strncmp(p,"。",3)||!strncmp(p,"！",3)||!strncmp(p,"？",3);
        bool boundary=!quote&&!ja_quotes&&(jp_end||*p=='\n'||((*p=='.'||*p=='!'||*p=='?')&&(!p[1]||isspace((unsigned char)p[1]))&&(!extended||*p!='.'||!lang_nonterminal_period(a,p))));
        if(boundary){
            char *s=chat_slice(a,(size_t)(p-a));if(!s){ok=false;break;}
            bool interrogative=*p=='?'||!strncmp(p,"？",3);
            if(!interrogative&&(!observed||*p!='\n')){
                if(!jp_end&&chat_is_english(s))ok=sentence(k,g,s);
                else if(!chat_is_english(s))ok=ja_sentence(k,g,s);
                else g->bridge=false;
            }else if(observed){char *trim=chat_trim(s);if(!trim)ok=false;else if(*trim)g->bridge=false;free(trim);}
            free(s);p+=jp_end?3:1;a=p;continue;
        }
        p++;
    }
    if(ok&&p>a&&!quote&&!ja_quotes&&!observed){char *s=chat_slice(a,(size_t)(p-a));ok=s&&(chat_is_english(s)?sentence(k,g,s):ja_sentence(k,g,s));free(s);}
    if(quote||ja_quotes)g->limited=true;
    if(ok)ok=identity_build(g);
    if(!ok){doc_graph_free(g);return false;}*out=g;return true;
}
bool doc_graph_build(const Knowledge *k,const char *body,DocGraph **out){return graph_build(k,body,false,false,out);}
bool doc_graph_build_extended(const Knowledge *k,const char *body,DocGraph **out){return graph_build(k,body,false,true,out);}
bool doc_graph_build_observed(const Knowledge *k,const char *body,DocGraph **out){return graph_build(k,body,true,false,out);}
bool doc_graph_source_limited(const DocGraph *g){return !g||g->limited;}
/* Query inversion uses the same predicate and adjunct parser. It binds
 * only explicit coordinates; it cannot create a missing participant. */
typedef enum {MEASURE_NONE,MEASURE_AGE,MEASURE_EXTENT,MEASURE_AMOUNT,MEASURE_HEIGHT,MEASURE_WIDTH,MEASURE_WEIGHT,MEASURE_DISTANCE,MEASURE_SPEED} Measure;
_Static_assert((int)MEASURE_NONE==(int)HM_MEASURE_NONE&&(int)MEASURE_AGE==(int)HM_MEASURE_AGE&&
    (int)MEASURE_EXTENT==(int)HM_MEASURE_EXTENT&&(int)MEASURE_AMOUNT==(int)HM_MEASURE_AMOUNT&&
    (int)MEASURE_HEIGHT==(int)HM_MEASURE_HEIGHT&&(int)MEASURE_WIDTH==(int)HM_MEASURE_WIDTH&&
    (int)MEASURE_WEIGHT==(int)HM_MEASURE_WEIGHT&&(int)MEASURE_DISTANCE==(int)HM_MEASURE_DISTANCE&&
    (int)MEASURE_SPEED==(int)HM_MEASURE_SPEED,"DocGraph/HM measure codes");
typedef struct {Clause c;int ask;char *class_name;bool polar,open,passive,count,person,containment;Measure measure;const char *time_prep;} DQuery;
static void dg_query_free(DQuery *q){clause_free(&q->c);free(q->class_name);*q=(DQuery){0};}
/* Common meaning coordinates borrow Clause storage only until HM's owning
 * add operation clones it. Neither parsing nor answer selection is copied. */
static const HmRole hm_roles[ROLE_N]={
    HM_SUBJECT,HM_OBJECT,HM_PLACE,HM_TIME,HM_DESTINATION,HM_ORIGIN,
    HM_RECIPIENT,HM_CAUSE,HM_MANNER,HM_INSTRUMENT,HM_COMPLEMENT,HM_PURPOSE,HM_TOPIC
};
_Static_assert((int)ROLE_N==(int)HM_ROLES,"DocGraph/HM role count");
static HmFrame hm_clause_view(const Clause *c){
    HmFrame f={0};f.predicate=(char*)c->lemma;
    for(size_t i=0;i<ROLE_N;i++){
        HmRole r=hm_roles[i];f.role[r]=c->role[i];
        if(c->multiple_roles&(1u<<i))f.multiple_roles|=1u<<r;
    }
    f.source=c->source;f.action=c->action;f.alias=c->alias;
    f.qualifier=c->predicate_qualifier;f.relative_head=c->relative_head;f.relative_full=c->relative_full;
    f.modal=c->modal_word[0]?(char*)c->modal_word:NULL;
    switch(c->tense){
        case T_PRESENT:f.tense=HM_PRESENT;break;
        case T_PAST:f.tense=HM_PAST;break;
        case T_FUTURE:f.tense=HM_FUTURE;break;
        default:f.tense=HM_TENSE_ANY;break;
    }
    switch(c->scope){
        case S_MODAL:f.scope=HM_MODAL;break;
        case S_CONDITION:f.scope=HM_CONDITION;break;
        case S_REPORT:f.scope=HM_REPORT;break;
        default:f.scope=HM_ASSERT;break;
    }
    if(c->aspect&A_PROGRESS)f.aspect|=HM_PROGRESS;
    if(c->aspect&A_PERFECT)f.aspect|=HM_PERFECT;
    if(c->aspect&A_PASSIVE)f.aspect|=HM_PASSIVE;
    f.complement=c->complement;f.negative=c->negative;f.dative=c->dative;
    f.speech=c->speech;f.projection=c->projection;f.japanese=c->japanese;
    f.relation=HM_PREDICATE;f.parent[0]=f.parent[1]=SIZE_MAX;
    return f;
}
/* Publish existing source clauses, not answer-dependent views selected in
 * collect(). An explicit discourse edge's operands are its two event spans,
 * never just the names of the participants. Require the shared original
 * containing sentence and both surviving endpoint observations. */
bool hm_observe_docgraph(const DocGraph *g,HmGraph *out){
    if(!g||!out||!out->body)return false;
    out->limited|=g->limited;
    size_t *map=g->n?malloc(g->n*sizeof(*map)):NULL;
    if(g->n&&!map)return false;
    bool ok=true;
    for(size_t i=0;i<g->n&&ok;i++){
        const Clause *c=&g->v[i];map[i]=SIZE_MAX;
        if(!c->lemma[0]||!c->source||!hm_source_valid(out->body,c->source)){
            out->limited=true;continue;
        }
        HmFrame f=hm_clause_view(c);
        /* DocGraph antecedent binding retains separate source sentences
         * joined by a newline. Record that contextual projection even
         * when the older Clause flag only marked object replacement. */
        if(strchr(c->source,'\n')&&!strstr(out->body,c->source))f.projection=true;
        ok=hm_graph_add(out,&f);
        if(ok)map[i]=hm_graph_locate(out,&f);
    }
    for(size_t i=0;i<g->en&&ok;i++){
        const DiscourseEdge *e=&g->edges[i];
        if(e->from>=g->n||e->to>=g->n||
           map[e->from]==SIZE_MAX||map[e->to]==SIZE_MAX)continue;
        const Clause *a=&g->v[e->from],*b=&g->v[e->to];
        if(!a->source||!b->source||strcmp(a->source,b->source)||
           !e->from_text||!e->to_text||!strstr(a->source,e->from_text)||
           !strstr(a->source,e->to_text)||(e->kind!=EDGE_CONTRAST&&(a->negative||b->negative))||
           a->scope!=S_ASSERT||b->scope!=S_ASSERT||a->speech||b->speech)continue;
        HmFrame f={0};
        f.predicate=e->kind==EDGE_BEFORE?"before":e->kind==EDGE_CAUSE?"cause":e->kind==EDGE_WHEN?"cooccur":"contrast";
        f.relation=e->kind==EDGE_BEFORE?HM_BEFORE:e->kind==EDGE_CAUSE?HM_CAUSAL:e->kind==EDGE_WHEN?HM_COOCCURRENCE:HM_CONTRAST;
        f.role[HM_SUBJECT]=e->from_text;f.role[HM_OBJECT]=e->to_text;
        f.scope=HM_ASSERT;
        f.tense=a->tense==b->tense?out->v[map[e->from]].tense:HM_TENSE_ANY;
        f.source=a->source;f.projection=true;
        ok=hm_graph_derive(out,&f,map[e->from],map[e->to]);
    }
    free(map);return ok;
}
typedef struct {HmRequests *out;const char *original;} HmQueryCollector;
static bool hm_query_publish(const DQuery *q,HmQueryCollector *collector){
    HmRequest req={0};req.frame=hm_clause_view(&q->c);
    /* Normalized pied-piping retains the literal user request as source. */
    req.frame.source=(char*)collector->original;
    req.ask=q->polar?-1:q->open?-2:
        (q->ask>=0&&q->ask<ROLE_N?(int)hm_roles[q->ask]:q->ask);
    if(q->containment)req.frame.relation=HM_CONTAIN;
    req.class_name=q->class_name;req.time_prep=(char*)q->time_prep;
    req.measure=(unsigned)q->measure;
    req.polar=q->polar;req.open=q->open;req.passive=q->passive||(q->c.aspect&A_PASSIVE);
    req.count=q->count;req.person=q->person;req.containment=q->containment;
    return hm_request_add(collector->out,&req);
}
/* In collector mode retain the same Pred and token-span metadata used by
 * the declarative parser. The original input, not reordered inversion
 * tokens, remains the request's source. */
static bool hm_query_surface(const Tokens *t,size_t a,size_t p,size_t z,size_t embedded,const Pred *pred,Clause *c){
    if(p<z){
        c->action=slice(t,p,z);if(!c->action)return false;
    }
    if(pred->modified){
        c->predicate_qualifier=slice(t,p,pred->end);if(!c->predicate_qualifier)return false;
    }
    clause_scope(t,a,embedded,p,pred->end,c);
    return true;
}
/* Preserve the literal participant, canonical candidate and proof
 * separately. Ambiguity blocks only matching coordinates, not unrelated
 * facts. Descriptions with an independent indefinite introduction do not
 * license a unique person merely because one named member is known. */
typedef enum {IDREF_NONE,IDREF_MATCH,IDREF_AMBIGUOUS} RefMatch;
typedef struct {const char *docs[2*ROLE_N+2];size_t n;const char *predicate_a,*predicate_b,*class_term,*class_name;bool category_count,context,contextual_predicate,role_lexical;} IdentityProof;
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
    if(proof->predicate_a&&proof->predicate_b)cb_fmt(&b,proof->contextual_predicate?"\nWordNet 3.0 predicate hypothesis: %s / %s (one shared verb sense and matched explicit participant)":"\nWordNet 3.0 predicate sense: %s = %s (unique shared verb sense)",proof->predicate_a,proof->predicate_b);
    if(proof->role_lexical)cb_add(&b,"\nWordNet lexical participant relation in the matched source event.");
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
static bool short_form(const char *longer,const char *shorter){
    if(!description(longer)||!description(shorter)||!definite(shorter))return false;
    const char *a=bare(longer),*b=bare(shorter);size_t n=strlen(a),m=strlen(b);
    return n>m&&a[n-m-1]==' '&&chat_equal(a+n-m,b);
}
static RefMatch short_reference(const DocGraph *g,const Clause *c,size_t role,const char *q,IdentityProof *proof){
    if(!definite(q)||!participant_role(role))return IDREF_NONE;
    const char *candidate=c->role[role],*full=NULL;
    if(short_form(candidate,q))full=candidate;
    if(role==ACTOR&&short_form(c->alias,q))full=c->alias;
    if(!full)return IDREF_NONE;
    const char *owner=NULL;
    for(size_t i=0;i<g->n;i++){
        const Clause *x=&g->v[i];
        for(size_t j=0;j<ROLE_N;j++)if(participant_role(j)){
            const char *v=x->role[j];
            if(short_form(v,q)&&!same(v,full))return IDREF_AMBIGUOUS;
            if(indefinite(v)&&same(v,q))return IDREF_AMBIGUOUS;
        }
        if(short_form(x->alias,q)){
            if(!same(x->alias,full)||(owner&&!same(owner,x->role[ACTOR])))return IDREF_AMBIGUOUS;
            owner=x->role[ACTOR];
        }
    }
    identity_proof(proof,c->source);return IDREF_MATCH;
}
static bool per_unit_subject(const Clause *c,const DQuery *q){
    if(q->measure!=MEASURE_AMOUNT||strcmp(c->lemma,"cost")||!c->role[ACTOR]||!c->role[THEME]||!q->c.role[ACTOR])return false;
    Tokens p,v,x;tokens(bare(c->role[ACTOR]),&p);tokens(c->role[THEME],&v);tokens(q->c.role[ACTOR],&x);
    if(!p.n||x.n!=p.n+1||!in(&x,0,"a|an")||!lexical_nominal_plural(p.t[p.n-1].word)||
       !lexical_noun_equal(p.t[p.n-1].word,x.t[x.n-1].word))return false;
    for(size_t i=0;i+1<p.n;i++)if(!eq(&p,i,x.t[i+1].word))return false;
    for(size_t i=0;i+1<v.n;i++)if(eq(&v,i,"per"))return true;
    return false;
}
/* Reading-only lexical alignment is a secondary path: the exact
 * query is always tried first. It accepts a single shared predicate
 * sense only in an explicitly aligned participant context, and a
 * complete nominal class relation only under the requested predicate.
 * No approximate proposition is used to prove polar truth, global
 * identity or contradiction. */
static bool shared_verb_sense(const DocGraph *g,const char *a,const char *b){
    LexSenses x={0},y={0};size_t common=0;
    if(!lexicon_senses(g->lexicon,a,LEX_EN,LEX_VERB,&x)||!lexicon_senses(g->lexicon,b,LEX_EN,LEX_VERB,&y)||x.limited||y.limited)return false;
    for(size_t i=0;i<x.n;i++)for(size_t j=0;j<y.n;j++)if(x.id[i]==y.id[j])common++;
    return common==1;
}
static bool class_role_alignment(const DocGraph *g,const char *source,const char *question){
    if(!source||!question||named(source)||named(question)||pron(source)||pron(question)||!definite(question))return false;
    const char *a=bare(source),*b=bare(question);
    Tokens st,qt;tokens(a,&st);tokens(b,&qt);
    if(!st.n||!qt.n||st.limited||qt.limited||st.n>8||qt.n>4)return false;
    /* Non-head query modifiers must be literally present and in order.
       An adjective, numeral or possessive cannot silently disappear. */
    for(size_t i=0;i+1<qt.n;i++)if(i+1>=st.n||strcmp(qt.t[i].word,st.t[i].word))return false;
    for(size_t i=0;i<st.n;i++)if(punct(&st,i)||in(&st,i,"not|no|former|fake|toy|alleged|possible|would-be|and|or|of|with|without")||st.t[i].quote)return false;
    if(qt.n>1&&qt.n!=st.n)return false;
    /* Complete lexical phrases are preferred. Attribute-bearing
       source phrases need the exact head plus only attested adjectives. */
    const char *sa=a,*qb=b;
    if(st.n>1){
        for(size_t i=0;i+1<st.n;i++){
            LexSenses adj={0};if(!lexicon_senses(g->lexicon,st.t[i].word,LEX_EN,LEX_ADJ,&adj)||!adj.n||adj.limited)return false;
        }
        sa=st.t[st.n-1].word;
    }
    if(qt.n>1)qb=qt.t[qt.n-1].word;
    if(lexical_noun_equal(sa,qb)||lexicon_equivalent(g->lexicon,sa,qb,LEX_EN,LEX_NOUN))return true;
    LexClassResult result=LEX_UNOBSERVED;
    return lexicon_classify(g->lexicon,sa,qb,&result,NULL)&&result==LEX_CONFIRMED;
}
static bool name_fragment(const char *whole,const char *part){
    if(!named(whole)||!named(part)||chat_equal(whole,part))return false;
    Tokens w,p;tokens(whole,&w);tokens(part,&p);
    if(w.limited||p.limited||p.n!=1||w.n<2||w.n>4||strlen(p.t[0].word)<3)return false;
    for(size_t i=0;i<w.n;i++)if(!isupper((unsigned char)*w.t[i].a)||punct(&w,i)||strchr(w.t[i].word,'\''))return false;
    return eq(&w,0,p.t[0].word)||eq(&w,w.n-1,p.t[0].word);
}
static RefMatch explicit_name_fragment(const DocGraph*g,const char*a,const char*b,IdentityProof*proof){
    if(!a||!b)return IDREF_NONE;
    const char *whole=name_fragment(a,b)?a:name_fragment(b,a)?b:NULL;
    if(!whole)return IDREF_NONE;
    const char *part=whole==a?b:a;
    for(size_t i=0;i<g->n;i++)for(size_t j=0;j<ROLE_N;j++)if(participant_role(j)){
        const char *other=g->v[i].role[j];
        if(name_fragment(other,part)&&!chat_equal(other,whole))return IDREF_AMBIGUOUS;
    }
    if(proof)proof->role_lexical=true;
    return IDREF_MATCH;
}
static RefMatch query_match(const DocGraph *g,const Clause *c,const DQuery *q,IdentityProof *proof){
    const Clause *x=&q->c;
    if(c->japanese!=x->japanese)return IDREF_NONE;
    bool approx_predicate=false;
    if(!q->open&&!predicate_match(g,c->lemma,x->lemma,proof)){
        bool motion=!q->polar&&q->ask==PLACE&&!strcmp(x->lemma,"go")&&c->role[DEST]&&
            one(c->lemma,"walk|run|travel|drive|fly|sail|swim|cycle|ride|hike|march|move|proceed|head|return");
        if(!motion){
            if(!g->reading_paraphrase||q->polar||c->speech||x->speech||c->scope!=S_ASSERT||x->scope!=S_ASSERT||!shared_verb_sense(g,c->lemma,x->lemma))return IDREF_NONE;
            approx_predicate=true;
        }
    }
    if(x->tense!=T_ANY&&c->tense!=x->tense)return IDREF_NONE;
    if((x->aspect&(A_PROGRESS|A_PERFECT))!=(c->aspect&(A_PROGRESS|A_PERFECT)))return IDREF_NONE;
    if(q->passive&&!(c->aspect&A_PASSIVE))return IDREF_NONE;
    if(x->complement&&x->complement!=c->complement)return IDREF_NONE;
    if(q->time_prep){
        if(!c->role[TIME])return IDREF_NONE;
        Tokens tt;tokens(c->role[TIME],&tt);if(!eq(&tt,0,q->time_prep))return IDREF_NONE;
    }
    bool ambiguous=false;size_t exact_participants=0,lexical_participants=0;
    for(size_t i=0;i<ROLE_N;i++)if(x->role[i]){
        RefMatch m=role_match(g,i,c->role[i],x->role[i],c->tense,proof);
        if(m==IDREF_NONE&&(c->multiple_roles&(1u<<i))&&c->role[i]){
            const char *a=c->role[i],*qv=x->role[i];size_t n=strlen(qv);
            while(*a){
                const char *z=strchr(a,'\n');if(!z)z=a+strlen(a);
                if((size_t)(z-a)==n){
                    size_t j=0;while(j<n&&tolower((unsigned char)a[j])==tolower((unsigned char)qv[j]))j++;
                    if(j==n){m=IDREF_MATCH;break;}
                }
                a=*z?z+1:z;
            }
        }
        if(i==ACTOR&&m==IDREF_NONE&&same(c->alias,x->role[i])&&!definite(x->role[i]))m=IDREF_MATCH;
        if(m==IDREF_NONE)m=short_reference(g,c,i,x->role[i],proof);
        if(m==IDREF_NONE&&i==ACTOR&&!g->observed&&per_unit_subject(c,q))m=IDREF_MATCH;
        if(m==IDREF_NONE&&g->cursor.valid&&!g->cursor.ambiguous&&g->cursor.frame<g->n&&participant_role(i)&&pron(x->role[i])){
            const Clause *prior=&g->v[g->cursor.frame];
            /* An omitted participant refers to that event's explicit
               corresponding role, never the previously printed value. */
            if(same(prior->lemma,c->lemma)&&prior->scope==S_ASSERT&&prior->role[i]&&!pron(prior->role[i])&&
               (!chat_equal(x->role[i],"it")||!possible_person(g,prior->role[i]))&&
               (!one(x->role[i],"he|she")||possible_person(g,prior->role[i]))){
                m=identity_match(g,c->role[i],prior->role[i],c->tense,proof);
                if(m==IDREF_MATCH){identity_proof(proof,prior->source);if(proof)proof->context=true;}
            }
        }
        if(m==IDREF_MATCH&&participant_role(i)&&!pron(x->role[i]))exact_participants++;
        if(m==IDREF_NONE&&g->reading_paraphrase&&!q->polar&&!q->open&&participant_role(i)&&c->scope==S_ASSERT&&x->scope==S_ASSERT){
            m=explicit_name_fragment(g,c->role[i],x->role[i],proof);
            if(m==IDREF_NONE&&i==ACTOR&&c->role[i]&&!pron(c->role[i])&&pron(x->role[i])&&!(c->aspect&A_PASSIVE)&&c->source){
                Tokens raw;tokens(c->source,&raw);
                if(raw.n&&!raw.limited&&chat_equal(raw.t[0].word,x->role[i])){
                    m=IDREF_MATCH;if(proof){proof->role_lexical=true;proof->context=true;identity_proof(proof,c->source);}
                }
            }
            if(m==IDREF_NONE&&class_role_alignment(g,c->role[i],x->role[i])){m=IDREF_MATCH;if(proof)proof->role_lexical=true;}
            if(m==IDREF_MATCH)lexical_participants++;
        }
        if(m==IDREF_NONE)return IDREF_NONE;
        if(m==IDREF_AMBIGUOUS)ambiguous=true;
    }
    if(g->reading_paraphrase){
        if(approx_predicate&&(!exact_participants||lexical_participants))return IDREF_NONE;
        if(lexical_participants>1)return IDREF_NONE;
        if(approx_predicate&&proof){proof->predicate_a=c->lemma;proof->predicate_b=x->lemma;proof->contextual_predicate=true;}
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
    if(c->japanese)return q->ask>=0&&q->ask<ROLE_N?c->role[q->ask]:NULL;
    if(q->ask==PLACE){
        if(!strcmp(q->c.lemma,"go")&&c->role[DEST])return c->role[DEST];
        return c->role[PLACE]?c->role[PLACE]:c->role[DEST]?c->role[DEST]:c->role[ORIGIN];
    }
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
    if(a->japanese!=b->japanese||!predicate_match(g,a->lemma,b->lemma,NULL)||a->tense!=b->tense||a->complement!=b->complement||(a->aspect&(A_PROGRESS|A_PERFECT))!=(b->aspect&(A_PROGRESS|A_PERFECT)))return false;
    if((a->predicate_qualifier||b->predicate_qualifier)&&!same(a->predicate_qualifier,b->predicate_qualifier))return false;
    for(size_t i=0;i<ROLE_N;i++)if((a->role[i]||b->role[i])&&role_match(g,i,a->role[i],b->role[i],a->tense,NULL)!=IDREF_MATCH)return false;
    return true;
}
/* Exact explicit quantity only; no inferred count from a list. */
/* A closed conjunction of individually identified singular operands
 * licenses a cardinality. Plural classes, alternatives, open lists and
 * repeated references do not identify a finite set of distinct objects. */
static char *enumerated_quantity(const DocGraph*g,const char*value,const char*name){
    Tokens t;tokens(value,&t);
    if(t.limited||t.n<3||t.n>64)return NULL;
    char *members[16]={0};size_t n=0,start=0;bool final_and=false,valid=true;
    for(size_t i=0;i<=t.n&&valid;i++){
        if(i<t.n&&!in(&t,i,",|and")){
            if(t.t[i].quote||punct(&t,i)||in(&t,i,"or|etc|other|others|several|many|some|including|such|among|more|not|no|either|both|each|every|all"))valid=false;
            continue;
        }
        if(i==start){
            /* Oxford comma followed by AND. */
            if(i<t.n&&eq(&t,i,"and")&&i&&eq(&t,i-1,",")&&!final_and){final_and=true;start=i+1;continue;}
            valid=false;break;
        }
        if(n==16||!np(&t,start,i)||lexical_nominal_plural(t.t[i-1].word)){valid=false;break;}
        if(i<t.n&&eq(&t,i,"and")){if(final_and){valid=false;break;}final_and=true;}
        else if(i<t.n&&final_and){valid=false;break;}
        char *member=slice(&t,start,i);if(!member){valid=false;break;}
        bool typed=class_matches(g,member,name,NULL);
        for(size_t j=0;j<n;j++)if(same(members[j],member))typed=false;
        if(!typed){free(member);valid=false;break;}
        members[n++]=member;start=i+1;
    }
    for(size_t i=0;i<n;i++)free(members[i]);
    if(!valid||!final_and||n<2)return NULL;
    char number[24];snprintf(number,sizeof number,"%zu",n);return chat_dup(number);
}
static char *quantity(const DocGraph*g,const char *value,const char *name,IdentityProof*proof){
    if(!value||!name)return NULL;
    Tokens t;tokens(value,&t);
    size_t a=0;
    while(a<t.n){
        size_t z=a;while(z<t.n&&!in(&t,z,"and|,"))z++;
        if(z>a+1){
            size_t j=a;
            if(in(&t,j,"about|approximately|nearly|over|under|roughly"))j++;
            else if(in(&t,j,"at|more|less")&&in(&t,j+1,"least|most|than"))j+=2;
            size_t begin_number=j;
            while(j<z-1&&(isdigit((unsigned char)t.t[j].word[0])||one(t.t[j].word,"one|two|three|four|five|six|seven|eight|nine|ten|eleven|twelve|thirteen|fourteen|fifteen|sixteen|seventeen|eighteen|nineteen|twenty|hundred|thousand|million|zero")))j++;
            if(j>begin_number){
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
    return !g->observed?enumerated_quantity(g,value,name):NULL;
}
/* Quantities are copied from an explicit role; dimensions are not
 * inferred from its value or converted to unrelated units. */
static char *measure_value(const Clause *c,Measure kind){
    const char *fields[]={c->role[THEME],c->role[TIME],c->role[MANNER],c->role[PLACE],c->role[DEST]};
    for(size_t f=0;f<sizeof fields/sizeof *fields;f++)if(fields[f]){
        Tokens t;tokens(fields[f],&t);
        for(size_t i=0;i<t.n;i++){
            size_t a=i,j=i;
            bool currency=in(&t,i,"$|£|€|¥");
            if(currency)j++;
            if(j>=t.n)continue;
            if(!isdigit((unsigned char)t.t[j].word[0])&&!in(&t,j,"zero|one|two|three|four|five|six|seven|eight|nine|ten|eleven|twelve|thirteen|fourteen|fifteen|sixteen|seventeen|eighteen|nineteen|twenty|thirty|forty|fifty|sixty|seventy|eighty|ninety|hundred|thousand|million|half|quarter"))continue;
            j++;
            while(j<t.n&&(in(&t,j,"one|two|three|four|five|six|seven|eight|nine|ten|hundred|thousand|million")||(eq(&t,j,".")&&j+1<t.n&&isdigit((unsigned char)t.t[j+1].word[0])))){
                if(eq(&t,j,"."))j+=2;else j++;
            }
            bool duration=in(&t,j,"second|seconds|minute|minutes|hour|hours|day|days|week|weeks|month|months|year|years");
            bool length=in(&t,j,"mm|cm|m|km|millimeter|millimeters|centimeter|centimeters|meter|meters|kilometer|kilometers|inch|inches|foot|feet|yard|yards|mile|miles");
            bool mass=in(&t,j,"g|kg|gram|grams|kilogram|kilograms|pound|pounds|ounce|ounces|ton|tons");
            bool money=currency||in(&t,j,"dollar|dollars|yen|euro|euros|pence|cents|pounds");
            bool rate=length&&eq(&t,j+1,"per")&&in(&t,j+2,"second|seconds|minute|minutes|hour|hours");
            bool ok=false;
            if(kind==MEASURE_AGE)ok=duration&&eq(&t,j+1,"old");
            else if(kind==MEASURE_EXTENT)ok=(duration&&f==1)||(length&&eq(&t,j+1,"long"));
            else if(kind==MEASURE_AMOUNT)ok=money;
            else if(kind==MEASURE_HEIGHT)ok=length&&in(&t,j+1,"high|tall");
            else if(kind==MEASURE_WIDTH)ok=length&&eq(&t,j+1,"wide");
            else if(kind==MEASURE_WEIGHT)ok=mass;
            else if(kind==MEASURE_DISTANCE)ok=length;
            else if(kind==MEASURE_SPEED)ok=in(&t,j,"mph|kph|km/h")||rate;
            if(ok){
                size_t end=currency?j:j+1;
                if(kind==MEASURE_SPEED&&rate)end=j+3;
                if(kind==MEASURE_AMOUNT&&eq(&t,end,"per")&&end+1<t.n){
                    size_t r=end+2;while(r<t.n&&!punct(&t,r)&&!in(&t,r,"and|or|but|because|if"))r++;
                    end=r;
                }
                return slice(&t,a,end);
            }
        }
    }
    return NULL;
}
char *hm_measure_value(const HmFrame *f,unsigned measure){
    if(!f||!f->predicate||!f->predicate[0]||strlen(f->predicate)>=sizeof((Clause){0}.lemma)||
       measure<=HM_MEASURE_NONE||measure>HM_MEASURE_SPEED)return NULL;
    Clause c={0};strcpy(c.lemma,f->predicate);
    /* No ownership of the borrowed arguments enters this transient view:
       measure_value returns a newly allocated exact span or NULL. */
    for(size_t i=0;i<ROLE_N;i++)c.role[i]=f->role[hm_roles[i]];
    return measure_value(&c,(Measure)measure);
}
/* Class-constrained questions are bound only to explicitly described
 * participant classes. A named entity is not classified from its name. */
static bool described_class(const DocGraph *g,const Clause *c,const char *value,const char *name,IdentityProof *proof){
    const char *classified=value;
    if(g->relative_count)for(size_t i=0;i<g->n;i++)if(g->v[i].relative_full&&same(g->v[i].relative_full,value)){classified=g->v[i].relative_head;identity_proof(proof,g->v[i].source);break;}
    if(class_matches(g,classified,name,proof))return true;
    if(c->alias&&same(c->role[ACTOR],value)&&class_matches(g,c->alias,name,proof)){identity_proof(proof,c->source);return true;}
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
/* A plural class request denotes a set of observations, not mutually
 * exclusive alternatives for a scalar coordinate. Preserve all matched
 * role values and their proofs; do not turn unrelated scalar property
 * assertions into a set merely because multiple candidates exist. */
static bool plural_request(const DQuery *q){
    if(q->polar||q->count||q->open||!q->class_name||one(q->c.lemma,"be|seem|become|remain|weigh|cost|mean|equal"))return false;
    Tokens t;tokens(q->class_name,&t);return t.n&&!t.limited&&lexical_nominal_plural(t.t[t.n-1].word);
}
static bool set_evidence(Evidence *dest,const Evidence *members){
    ChatBuf values={0},proof={0};size_t distinct=0;bool ok=true;
    for(size_t i=0;i<members->n&&ok;i++){
        const MdDecisionEvidence *m=&members->e[i];bool seen=false;
        for(size_t j=0;j<i;j++)if(chat_equal(m->value,members->e[j].value))seen=true;
        if(!seen){if(distinct++)ok=cb_add(&values,"; ");if(ok)ok=cb_add(&values,m->value);}
        if(ok&&i)ok=cb_add(&proof,"\n");
        if(ok)ok=cb_add(&proof,m->document);
    }
    if(ok&&distinct)ok=evidence_add(dest,values.s,"提示資料（複数の明示的参与者）",proof.s,"docgraph-set-v1");
    free(values.s);free(proof.s);return ok;
}
static bool cursor_unbound(const Clause *c){
    for(unsigned i=0;i<ROLE_N;i++)if(participant_role(i)&&c->role[i]&&(pron(c->role[i])||object_pronoun(c->role[i])||chat_equal(c->role[i],"I")||chat_equal(c->role[i],"we")))return true;
    return false;
}
/* The candidate stores the source frame and only the query's explicitly
 * constrained roles. A role accepted as an answer is not retrospectively
 * treated as a condition of the original question. */
static bool cursor_equal(const DocCursor *a,const DocCursor *b){
    return a->valid&&b->valid&&!a->ambiguous&&!b->ambiguous&&a->frame==b->frame&&a->mask==b->mask&&a->ask==b->ask&&
        a->tense==b->tense&&a->aspect==b->aspect&&a->scope==b->scope&&a->complement==b->complement&&
        a->polar==b->polar&&a->open==b->open&&a->passive==b->passive&&a->negative==b->negative&&a->count==b->count&&a->person==b->person&&
        !strcmp(a->lemma,b->lemma)&&!strcmp(a->modal_word,b->modal_word)&&!strcmp(a->class_name,b->class_name);
}
static void cursor_note(DocAnswer *r,const Clause *c,const DQuery *q,size_t index){
    if(r->cursor.ambiguous)return;
    if(cursor_unbound(c)||(q->class_name&&strlen(q->class_name)>=sizeof(r->cursor.class_name))){r->cursor.valid=false;r->cursor.ambiguous=true;return;}
    DocCursor x={0};x.frame=index;x.valid=true;x.ask=q->ask;x.tense=q->c.tense;x.aspect=q->c.aspect;x.scope=q->c.scope;x.complement=q->c.complement;
    x.negative=q->c.negative;x.polar=q->polar;x.open=q->open;x.passive=q->passive;x.count=q->count;x.person=q->person;
    strcpy(x.lemma,q->c.lemma);strcpy(x.modal_word,q->c.modal_word);if(q->class_name)strcpy(x.class_name,q->class_name);
    for(unsigned i=0;i<ROLE_N;i++)if(q->c.role[i])x.mask|=1u<<i;
    if(!r->cursor.valid)r->cursor=x;
    else if(!cursor_equal(&r->cursor,&x)){r->cursor.valid=false;r->cursor.ambiguous=true;}
}
void doc_graph_cursor_commit(DocGraph *g,const DocCursor *cursor){
    if(!g)return;
    g->cursor=(DocCursor){0};
    if(cursor&&cursor->ambiguous)g->cursor.ambiguous=true;
    else if(cursor&&cursor->valid&&cursor->frame<g->n)g->cursor=*cursor;
}
/* Only identical independently built graphs may transfer a finite cursor. */
void doc_graph_cursor_transfer(DocGraph *dst,const DocGraph *src){
    if(!dst)return;
    if(!src||dst->n!=src->n){DocCursor blocked={0};blocked.ambiguous=true;doc_graph_cursor_commit(dst,&blocked);return;}
    doc_graph_cursor_commit(dst,&src->cursor);
}
/* Independently established answers from source-projection modules may
 * bind a continuation only when every matching evidence document is
 * exactly the source of a single graph proposition. Never reconstruct
 * the omitted query constraints from the answer. */
static bool cursor_source_equal(const char*a,const char*b){
    if(!a||!b)return false;
    while(isspace((unsigned char)*a))a++;
    while(isspace((unsigned char)*b))b++;
    size_t x=strlen(a),y=strlen(b);
    while(x&&isspace((unsigned char)a[x-1]))x--;
    while(y&&isspace((unsigned char)b[y-1]))y--;
    if(x&&(a[x-1]=='.'||a[x-1]=='!'))x--;
    if(y&&(b[y-1]=='.'||b[y-1]=='!'))y--;
    return x==y&&!memcmp(a,b,x);
}
bool doc_graph_cursor_from_evidence(const DocGraph*g,const Evidence*e,const char*value,bool polar,DocCursor*out){
    *out=(DocCursor){0};if(!g||g->observed||g->limited||!value||!e||!e->n)return true;
    size_t selected=SIZE_MAX;int ask=-1;
    for(size_t j=0;j<e->n;j++){
        const MdDecisionEvidence *ev=&e->e[j];if(!chat_equal(ev->value,value))continue;
        size_t found=SIZE_MAX;int role=-1;
        for(size_t i=0;i<g->n;i++){
            const Clause*c=&g->v[i];
            if(!c->source||!ev->document||!cursor_source_equal(c->source,ev->document)||
               c->scope!=S_ASSERT||c->speech||cursor_unbound(c)||c->predicate_qualifier)continue;
            int candidate=-1;
            if(!polar){
                for(unsigned k=0;k<ROLE_N;k++)if(c->role[k]&&(chat_equal(c->role[k],value)||chat_equal(bare(c->role[k]),value))){
                    if(candidate>=0){out->ambiguous=true;return true;}candidate=(int)k;
                }
                if(candidate<0&&(!c->action||!chat_equal(c->action,value)))continue;
            }
            if(found!=SIZE_MAX){out->ambiguous=true;return true;}found=i;role=candidate;
        }
        if(found==SIZE_MAX)return true;
        if(selected!=SIZE_MAX&&(selected!=found||ask!=role)){out->ambiguous=true;return true;}
        selected=found;ask=role;
    }
    if(selected==SIZE_MAX)return true;
    const Clause*c=&g->v[selected];out->frame=selected;out->valid=true;
    out->ask=ask;out->tense=c->tense;out->aspect=c->aspect;out->scope=c->scope;out->complement=c->complement;
    out->negative=c->negative;out->polar=polar;
    strcpy(out->lemma,c->lemma);strcpy(out->modal_word,c->modal_word);
    return true;
}
/* A source assertion can license another grammatical view of the
 * same relation. These views do not create new facts or become source
 * events in the retained cursor. Preserve polarity, time and scope. */
static bool relation_view(const DocGraph *g,const Clause *src,const DQuery *q,Clause *view){
    if(g->observed||q->polar||q->open||src->japanese||src->speech||(src->role[COMP]&&src->complement!=C_RESULTATIVE)||src->role[PURPOSE])return false;
    if(q->ask==THEME&&!strcmp(q->c.lemma,"be")&&q->class_name&&src->complement==C_RESULTATIVE&&
       src->tense==T_PRESENT&&(src->aspect&A_PASSIVE)&&!(src->aspect&(A_PROGRESS|A_PERFECT))){
        *view=*src;strcpy(view->lemma,"be");view->aspect=0;
        view->role[ACTOR]=src->role[THEME];view->role[THEME]=src->role[COMP];view->role[COMP]=NULL;
        view->complement=C_NONE;view->projection=true;return true;
    }
    if(q->ask==PLACE&&!strcmp(q->c.lemma,"be")&&locative_predicate(src->lemma)&&
       src->role[PLACE]&&!(src->aspect&(A_PROGRESS|A_PERFECT))&&
       ((src->aspect&A_PASSIVE)||!src->role[THEME]||!strcmp(src->lemma,"occupy"))){
        *view=*src;strcpy(view->lemma,"be");
        if(src->aspect&A_PASSIVE)view->role[ACTOR]=src->role[THEME];
        view->role[THEME]=NULL;view->aspect=0;view->projection=true;return true;
    }
    if(q->containment&&!strcmp(src->lemma,"be")&&!src->aspect&&src->role[ACTOR]&&src->role[PLACE]&&!src->role[THEME]&&
       !(src->multiple_roles&(1u<<PLACE))){
        Tokens t;tokens(src->role[PLACE],&t);
        if(t.n>1&&in(&t,0,"in|inside|within")){
            *view=*src;strcpy(view->lemma,"contain");
            view->role[ACTOR]=(char*)t.t[1].a;view->role[THEME]=src->role[ACTOR];
            view->role[PLACE]=NULL;view->projection=true;return true;
        }
    }
    return false;
}
static bool collect(const DocGraph *g,const DQuery *q,Evidence *e,DocAnswer *r){
    bool possible=false,reference=false,scope_mismatch=false,exact=false,plural=q->open||q->containment||plural_request(q),limited=false;
    Evidence members={0};
    for(size_t i=0;i<g->n;i++){
        const Clause *base=&g->v[i],*c=base;Clause view={0};IdentityProof proof={0};
        bool projected=relation_view(g,base,q,&view);if(projected)c=&view;
        RefMatch m=query_match(g,c,q,&proof);
        if(m==IDREF_NONE)continue;
        if(c->japanese||c->projection||c->dative||c->multiple_roles||(c->role[RECIP]&&recipient_verb(c->lemma)))r->semantic_used=true;
        if(c->scope!=q->c.scope||(c->scope!=S_ASSERT&&(c->scope!=S_MODAL||strcmp(c->modal_word,q->c.modal_word)))){possible=true;scope_mismatch=true;continue;}
        if(m==IDREF_AMBIGUOUS){r->identity_blocked=true;continue;}
        if(q->open&&cursor_unbound(c)){r->identity_blocked=true;continue;}
        char *dimension=q->measure?measure_value(c,q->measure):NULL;
        if(q->measure&&!dimension)continue;
        if(dimension)r->semantic_used=true;
        const char *val=dimension?dimension:q->polar?(c->negative==q->c.negative?"一致":"反証"):answer_role(c,q);
        if(!g->observed&&!q->polar&&!q->open&&val&&q->ask>=0&&participant_role((size_t)q->ask)&&
           (pron(val)||object_pronoun(val))&&!c->speech){possible=true;reference=true;if(c->negative!=q->c.negative)scope_mismatch=true;r->semantic_used=true;free(dimension);continue;}
        if(!g->observed&&!q->polar&&q->person&&q->ask==DEST&&!c->role[RECIP]){free(dimension);continue;}
        bool frame_class=false;
        if(projected&&val&&q->class_name&&base->complement==C_RESULTATIVE&&
           one(base->lemma,"paint|dye|color|colour")&&one(q->class_name,"color|colour")){
            LexSenses narrowed={0};
            frame_class=lexicon_narrow(g->lexicon,val,q->class_name,&narrowed)&&!narrowed.limited&&narrowed.n;
        }
        if(!val||(!q->polar&&(c->negative!=q->c.negative||(!q->count&&!frame_class&&!described_class(g,c,val,q->class_name,&proof))||(q->ask==ACTOR&&pron(val))))){free(dimension);continue;}
        if(q->polar&&c->negative!=q->c.negative){
            bool extra=false;for(size_t role=THEME;role<ROLE_N;role++)if(c->role[role]&&!q->c.role[role])extra=true;
            if(extra)continue;
        }
        if(!q->polar&&!q->open&&(q->ask==ACTOR||q->ask==RECIP||(q->ask==THEME&&q->person))){
            RefTarget target=referent(g,val,c->tense);
            if(target.ambiguous){r->identity_blocked=true;continue;}
            if(target.name){val=target.name;identity_proof(&proof,target.source);}
        }
        char *qty=q->count?quantity(g,val,q->class_name,&proof):dimension;
        if(q->count&&!qty)continue;
        if(qty)val=qty;
        if(!q->polar)for(size_t j=0;j<g->n;j++){
            const Clause *other=&g->v[j];Clause other_view={0};
            if(other->scope!=S_ASSERT||other->negative==c->negative)continue;
            bool rel=relation_view(g,other,q,&other_view);
            if(same_fact(g,base,other)||((projected||rel)&&same_fact(g,c,rel?&other_view:other))){r->conflict=true;break;}
        }
        exact=true;r->handled=true;r->polar=q->polar;if(!projected&&!q->containment&&!q->measure&&!q->time_prep)cursor_note(r,c,q,i);
        const char *shown=q->polar||q->ask!=THEME||q->open||c->speech?val:bare(val);
        char *literal=NULL;
        if(!q->polar&&c->role[COMP]&&val==c->role[COMP]){
            if(c->complement==C_DECLARATIVE&&strlen(val)>5)shown=val+5;
            else if(c->complement==C_QUOTATION){size_t n=strlen(val),w=quote_width(val);if(n>2*w){literal=chat_slice(val+w,n-2*w);if(!literal){free(qty);evidence_free(&members);return false;}shown=literal;}}
        }
        if(c->role[COMP]||c->role[PURPOSE]||c->role[TOPIC])r->semantic_used=true;
        char *document=identity_document(g,c->source,&proof);
        if(plural&&members.n==CHAT_EVIDENCE_MAX)limited=true;
        bool added=document&&(r->conflict||limited||evidence_add(plural?&members:e,shown,"提示資料（節・参与者）",document,"docgraph-v2"));
        free(literal);free(document);free(qty);if(!added){evidence_free(&members);return false;}
        if(proof.n)r->identity_used=true;
        if(proof.context)r->context_used=true;
        if(proof.predicate_a||proof.class_term||proof.category_count||proof.role_lexical)r->lexical_used=true;
        /* The grammatical topic of a passive proposition is its
           patient. Keep that entity as the next discourse subject
           rather than switching to the agent returned by a who-query. */
        const char *focus=c->role[(q->passive||(c->aspect&A_PASSIVE))?THEME:ACTOR];
        if(!focus)focus=c->role[THEME];
        RefTarget f=referent(g,focus,c->tense);
        if(!set_focus(r,f.name&&!f.ambiguous?f.name:focus)){evidence_free(&members);return false;}
    }
    if(plural&&exact){
        r->semantic_used=true;
        if(limited||g->limited){r->blocked=true;r->handled=true;evidence_free(e);}
        else if(!r->conflict&&!r->identity_blocked&&!set_evidence(e,&members)){evidence_free(&members);return false;}
    }
    evidence_free(&members);
    if(r->identity_blocked){r->handled=r->blocked=true;if(e->n)r->conflict=true;}
    if(r->conflict||r->identity_blocked){evidence_free(e);free(r->focus);r->focus=NULL;}
    if(possible&&!exact&&!e->n){r->reference_incomplete=reference&&!scope_mismatch&&!r->blocked&&!r->conflict&&!r->identity_blocked&&!g->limited;r->blocked=true;r->handled=true;}
    return true;
}
static bool participant(const char *s);
/* Context is a request transformation over an already adopted proposition,
 * never a new literal source or a guess from the last noun in a transcript. */
static int contextual_role_query(const char *raw,size_t *replacement_start,size_t *replacement_end){
    *replacement_start=*replacement_end=0;
    char *trim=chat_trim(raw);if(!trim)return -3;
    size_t n=strlen(trim);
    while(n&&(trim[n-1]=='?'||trim[n-1]=='.'||isspace((unsigned char)trim[n-1])))trim[--n]=0;
    if(n>=3&&(!strcmp(trim+n-3,"？")||!strcmp(trim+n-3,"。")))trim[n-=3]=0;
    struct {const char *word;int role;} const ja[]={{"いつ",TIME},{"どこで",PLACE},{"どこ",PLACE},{"なぜ",CAUSE},{"どうやって",TOOL},{"誰が",ACTOR}};
    const char *ja_question=!strncmp(trim,"それは",strlen("それは"))?trim+strlen("それは"):trim;
    for(size_t i=0;i<sizeof ja/sizeof *ja;i++)if(chat_equal(ja_question,ja[i].word)){int result=ja[i].role;free(trim);return result;}
    free(trim);
    Tokens t;tokens(raw,&t);size_t z=endpunct(&t,t.n),a=eq(&t,0,"and")?1:0;
    if(t.limited||a>=z)return -1;
    int ask=eq(&t,a,"where")?PLACE:eq(&t,a,"when")?TIME:eq(&t,a,"why")?CAUSE:eq(&t,a,"how")?MANNER:eq(&t,a,"who")?ACTOR:-1;
    if(ask>=0){
        if(z==a+1)return ask;
        /* The demonstrative governs an event, not a nominal subject. */
        if(z==a+4&&in(&t,a+1,"did|does")&&in(&t,a+2,"that|this|it")&&in(&t,a+3,"happen|occur"))return ask;
        return -1;
    }
    if(z>a+2&&eq(&t,a,"what")&&eq(&t,a+1,"about"))a+=2;
    else if(a!=1)return -1;
    if(a>=z||!np(&t,a,z))return -1;
    for(size_t i=a;i<z;i++)if(in(&t,i,"what|where|when|how|why|who|which|it|that|this|he|she|they|them|him|her"))return -1;
    *replacement_start=(size_t)(t.t[a].a-raw);*replacement_end=(size_t)(t.t[z-1].z-raw);return -2;
}
static unsigned requested_roles(int ask){
    unsigned mask=ask>=0&&ask<ROLE_N?1u<<(unsigned)ask:0;
    if(ask==PLACE)mask|=(1u<<DEST)|(1u<<ORIGIN);
    if(ask==MANNER)mask|=1u<<TOOL;
    if(ask==CAUSE)mask|=1u<<PURPOSE;
    return mask;
}
bool doc_graph_context_query(const DocGraph *g,const char *question,Evidence *e,DocAnswer *r){
    *r=(DocAnswer){0};size_t start=0,end=0;int ask=contextual_role_query(question,&start,&end);
    if(ask==-3)return false;
    if(ask==-1)return true;
    /* With no cursor, defer to the existing explicit contextual routes
       (notably the independent Japanese event-focus path). */
    if(g&&g->cursor.ambiguous){r->handled=r->context_used=r->semantic_used=r->blocked=true;return true;}
    if(!g||!g->cursor.valid||g->cursor.frame>=g->n)return true;
    const DocCursor *p=&g->cursor;const Clause *c=&g->v[p->frame];
    if(ask==-2&&!p->mask)return true;
    if(c->japanese!=!chat_is_english(question)&&ask!=-2)return true;
    r->handled=r->context_used=r->semantic_used=true;
    DQuery q={0};q.c.japanese=c->japanese;q.c.speech=c->speech;char *replacement=NULL;
    if(ask>=0){
        /* A role-only follow-up binds all other observed coordinates of
         * the accepted event; a different occurrence is never selected
         * merely because its predicate is the same. */
        q.ask=ask;q.c.tense=c->tense;q.c.aspect=c->aspect;q.c.scope=c->scope;q.c.negative=c->negative;
        strcpy(q.c.lemma,c->lemma);strcpy(q.c.modal_word,c->modal_word);
        unsigned excluded=requested_roles(ask);
        for(unsigned i=0;i<ROLE_N;i++)if(!(excluded&(1u<<i)))q.c.role[i]=c->role[i];
    }else{
        unsigned slot=ROLE_N;
        for(unsigned i=0;i<ROLE_N;i++)if((p->mask&(1u<<i))&&participant_role(i)){
            if(slot!=ROLE_N){r->blocked=true;return true;}slot=i;
        }
        if(slot==ROLE_N||c->japanese){r->blocked=true;return true;}
        replacement=chat_slice(question+start,end-start);if(!replacement)return false;
        if(!participant(replacement)||pron(replacement)){free(replacement);r->blocked=true;return true;}
        q.ask=p->ask;q.polar=p->polar;q.open=p->open;q.passive=p->passive;q.count=p->count;q.person=p->person;
        q.c.tense=p->tense;q.c.aspect=p->aspect;q.c.scope=p->scope;q.c.complement=p->complement;q.c.negative=p->negative;
        strcpy(q.c.lemma,p->lemma);strcpy(q.c.modal_word,p->modal_word);
        if(p->class_name[0])q.class_name=(char*)p->class_name;
        for(unsigned i=0;i<ROLE_N;i++)if(p->mask&(1u<<i))q.c.role[i]=i==slot?replacement:c->role[i];
    }
    bool ok=collect(g,&q,e,r);free(replacement);
    r->handled=r->context_used=r->semantic_used=true;
    if(!e->n)r->blocked=true;
    return ok;
}
/* Disambiguate abbreviated questions when storing them as document
 * coordinates. Use the actual adopted proposition's constraints, never
 * a transcript guess or a new factual assertion. */
bool doc_graph_cursor_label(const DocGraph *g,const DocCursor *cursor,const char *question,char **out){
    *out=NULL;
    if(!g)return true;
    if(!cursor||!cursor->valid)cursor=&g->cursor;
    if(!cursor->valid||cursor->frame>=g->n)return true;
    const Clause *c=&g->v[cursor->frame];
    const char *const labels[ROLE_N]={"actor","object","place","time","destination","origin","recipient","cause","manner","instrument","complement","purpose","topic"};
    ChatBuf b={0};bool ok=cb_fmt(&b,"%s (%s",question,cursor->lemma);
    for(unsigned i=0;i<ROLE_N&&ok;i++)if((cursor->mask&(1u<<i))&&c->role[i])ok=cb_fmt(&b,"; %s: %s",labels[i],c->role[i]);
    if(ok)ok=cb_add(&b,")");
    if(ok&&b.n<=CHAT_TEXT_MAX){*out=cb_take(&b);ok=*out!=NULL;}free(b.s);return ok;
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
/* Proximity and orientation relations cannot be reduced to the
 * landmark itself. A station near a river is not located in the river.
 * The answer is the full explicitly stated spatial relation. */
static bool spatial_relation_query(const DocGraph*g,const Tokens*q,size_t z,Evidence*e,DocAnswer*r){
    if(z<3||!eq(q,0,"where")||!in(q,1,"is|are|was|were")||!np(q,2,z))return true;
    char*subject=slice(q,2,z);if(!subject)return false;
    bool ok=true,conflict=false;const char*unique=NULL,*relation=NULL;
    for(size_t i=0;i<g->n&&ok;i++){
        const Clause*c=&g->v[i];
        if(c->japanese||c->scope!=S_ASSERT||c->negative||c->speech||c->aspect||c->predicate_qualifier||
           strcmp(c->lemma,"be")||c->tense!=tense(q->t[1].word)||!c->role[ACTOR]||!c->role[PLACE]||c->role[THEME])continue;
        IdentityProof proof={0};RefMatch m=role_match(g,ACTOR,c->role[ACTOR],subject,c->tense,&proof);
        if(m==IDREF_NONE)continue;
        if(m==IDREF_AMBIGUOUS||opposed(g,c)){conflict=true;continue;}
        Tokens place;tokens(c->role[PLACE],&place);
        if(place.n<2||place.limited)continue;
        if(!in(&place,0,"near|beside|behind|between|among|under|over|outside|inside|around")){
            /* Multiple differently qualified place assertions do not
               select a single location for an unqualified question. */
            if(relation&&!same(relation,c->role[PLACE]))conflict=true;
            continue;
        }
        if(unique&&(!same(unique,c->role[ACTOR])||!same(relation,c->role[PLACE]))){conflict=true;continue;}
        unique=c->role[ACTOR];relation=c->role[PLACE];
        if(e->n==CHAT_EVIDENCE_MAX){conflict=true;break;}
        ok=evidence_add(e,relation,"提示資料（空間関係と参照対象）",c->source,"spatial-relation-v1")&&set_focus(r,unique);
    }
    free(subject);
    if(conflict&&e->n){r->conflict=true;evidence_free(e);free(r->focus);r->focus=NULL;}
    r->handled=e->n||r->conflict;return ok;
}
bool doc_graph_discourse_query(const Knowledge *k,const DocGraph *g,const char *question,Evidence *e,DocAnswer *r){
    *r=(DocAnswer){0};
    if(!g)return true;
    Tokens t;tokens(question,&t);size_t z=endpunct(&t,t.n),a=0;bool reverse=false;
    if(!spatial_relation_query(g,&t,z,e,r))return false;
    if(r->handled)return true;
    EdgeKind kind=EDGE_BEFORE;
    if(z>3&&eq(&t,0,"what")&&in(&t,1,"happened|occurred")){
        if(in(&t,2,"before|after|when")){kind=eq(&t,2,"when")?EDGE_WHEN:EDGE_BEFORE;reverse=eq(&t,2,"before");a=3;}
        else if(z>4&&eq(&t,2,"because")&&eq(&t,3,"of")){kind=EDGE_CAUSE;a=4;}
        else if(eq(&t,2,"because")){kind=EDGE_CAUSE;a=3;}
    }else if(z>2&&eq(&t,0,"what")&&eq(&t,1,"caused")){kind=EDGE_CAUSE;reverse=true;a=2;}
    bool inverted=z>3&&eq(&t,0,"why")&&in(&t,1,"did|does|do|is|are|was|were|has|have|had");
    if(inverted){
        kind=EDGE_CAUSE;reverse=true;
        /* Restore declarative order without changing the auxiliary. Match
           every explicit source operand and keep all matching causes. */
        for(size_t split=3;split<=z;split++){
            if(!np(&t,2,split))continue;
            char *sub=slice(&t,2,split),*tail=split<z?slice(&t,split,z):NULL;ChatBuf b={0};
            bool ok=sub&&cb_fmt(&b,"%s %s",sub,t.t[1].word)&&(!tail||cb_fmt(&b," %s",tail));
            free(sub);free(tail);if(!ok){free(b.s);return false;}
            Clause anchor={0};
            Pred p={0};size_t front=0;
            bool parsed=full_surface_clause(k,b.s,&anchor,&p,&front);
            if(parsed&&(front||anchor.scope!=S_ASSERT||anchor.negative||anchor.speech||anchor.role[COMP]||anchor.role[CAUSE]||anchor.role[PURPOSE]))parsed=false;
            free(b.s);
            if(parsed)for(size_t i=0;i<g->en;i++){
                const DiscourseEdge *ed=&g->edges[i];if(ed->kind!=EDGE_CAUSE)continue;
                const Clause *effect=&g->v[ed->to],*cause=&g->v[ed->from];
                IdentityProof proof={0};RefMatch m=edge_anchor_match(g,effect,&anchor,&proof);
                if(m==IDREF_NONE)continue;
                if(m==IDREF_AMBIGUOUS){r->identity_blocked=r->blocked=true;continue;}
                if(opposed(g,effect)||opposed(g,cause)){r->conflict=true;continue;}
                if(e->n==CHAT_EVIDENCE_MAX){r->blocked=true;break;}
                if(!evidence_add(e,ed->from_text,"提示資料（明示された原因）",effect->source,"discourse-cause-inversion-v1")||
                   !set_focus(r,cause->role[(cause->aspect&A_PASSIVE)?THEME:ACTOR])){clause_free(&anchor);return false;}
            }
            clause_free(&anchor);
        }
        /* An older contextual answer route retains event distinction when
           several explicit causes share the same surface predicate. */
        if(e->n>1&&!r->blocked&&!r->conflict){evidence_free(e);free(r->focus);r->focus=NULL;*r=(DocAnswer){0};}
        r->handled=e->n||r->blocked||r->conflict;
        if(r->blocked||r->conflict){evidence_free(e);free(r->focus);r->focus=NULL;}
        return true;
    }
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
            bool ok=document&&evidence_add(e,rev?ed->from_text:ed->to_text,"提示資料（節間関係）",document,"discourse-edge-v2")&&set_focus(r,answer->role[(answer->aspect&A_PASSIVE)?THEME:ACTOR]);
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
    size_t wh=i;
    if(in(t,i,"who|what|which|where|when|why|how|whom")){
        q->polar=false;
        if(eq(t,i,"where"))q->ask=PLACE;else if(eq(t,i,"when"))q->ask=TIME;else if(eq(t,i,"why"))q->ask=CAUSE;else if(eq(t,i,"how"))q->ask=MANNER;else if(eq(t,i,"whom"))q->ask=RECIP;else q->ask=THEME;
        q->person=in(t,wh,"who|whom");
        i++;
        if(eq(t,wh,"how")&&i<t->n){
            if(eq(t,i,"old"))q->measure=MEASURE_AGE;
            else if(eq(t,i,"long"))q->measure=MEASURE_EXTENT;
            else if(eq(t,i,"much"))q->measure=MEASURE_AMOUNT;
            else if(in(t,i,"high|tall"))q->measure=MEASURE_HEIGHT;
            else if(eq(t,i,"wide"))q->measure=MEASURE_WIDTH;
            else if(eq(t,i,"heavy"))q->measure=MEASURE_WEIGHT;
            else if(eq(t,i,"far"))q->measure=MEASURE_DISTANCE;
            else if(eq(t,i,"fast"))q->measure=MEASURE_SPEED;
            if(q->measure){i++;q->ask=MANNER;}
        }
        if(eq(t,wh,"how")&&eq(t,wh+1,"many")){
            q->count=true;q->ask=THEME;i++;
            size_t j=i;while(j<t->n&&!aux(t->t[j].word)&&!punct(t,j))j++;
            if(j<=i||j==t->n)return true;
            q->class_name=slice(t,i,j);if(!q->class_name)return false;i=j;
        }
        if(eq(t,wh,"which")||eq(t,wh,"what")){
            size_t j=i;while(j<t->n&&!aux(t->t[j].word)&&!punct(t,j))j++;
            if(j>i&&j<t->n&&aux(t->t[j].word)){q->class_name=slice(t,(in(t,i,"kind|type|sort")&&eq(t,i+1,"of")&&j>i+2)?i+2:i,j);if(!q->class_name)return false;i=j;}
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
/* Pied-piping and stranding share one predicate/role grammar. Preserve
 * the original participant and predicate spans; only the interrogative
 * pronoun's case and its governing preposition can move. */
bool doc_question_surface(const char *question,char **out){
    *out=NULL;Tokens t;tokens(question,&t);size_t z=endpunct(&t,t.n);
    if(t.limited||z<4||!in(&t,0,"to|from|by|with")||!in(&t,1,"who|whom|what|which|where")||in(&t,2,"extent|degree"))return true;
    size_t a=2;while(a<z&&!aux(t.t[a].word)&&!punct(&t,a))a++;
    if(a+2>=z)return true;
    for(size_t j=0;j<z;j++)if(t.t[j].quote||in(&t,j,";|:|?"))return true;
    char *body=slice(&t,eq(&t,1,"whom")?2:1,z);if(!body)return false;
    ChatBuf b={0};bool ok=cb_fmt(&b,"%s%s %s?",eq(&t,1,"whom")?"Who ":"",body,t.t[0].word);
    free(body);if(ok){*out=cb_take(&b);ok=*out!=NULL;}else free(b.s);
    return ok;
}
/* The same inversion grammar probes an independently scoped public
 * question before any network request. No observation is created by a
 * syntactic probe, and a generic definition is not an event question. */
static bool query_adopt(const DocGraph *g,const DQuery *q,Evidence *e,DocAnswer *r,bool *probe,HmQueryCollector *collector){
    if(collector)return hm_query_publish(q,collector);
    if(!probe){
        /* The parse is a hypothesis, not a fact. Each alternative owns
           an independent query evaluation; a failed alternative cannot
           erase evidence supplied by an earlier established parse. */
        Evidence local={0};DocAnswer next={0};
        bool ok=collect(g,q,&local,&next);
        if(ok){
            bool had=e->n&&!r->conflict,got=local.n&&!next.conflict&&!next.blocked;
            if(next.conflict){
                r->handled=r->conflict=true;r->identity_blocked|=next.identity_blocked;
                r->identity_used|=next.identity_used;r->semantic_used|=next.semantic_used;r->lexical_used|=next.lexical_used;r->context_used|=next.context_used;
                evidence_free(e);free(r->focus);r->focus=NULL;
            }else if(got&&!r->conflict){
                if(!had){
                    bool semantic=r->semantic_used;
                    evidence_free(e);*e=local;local=(Evidence){0};free(r->focus);*r=next;next.focus=NULL;
                    r->semantic_used|=semantic;
                }else if(r->polar!=next.polar){
                    r->conflict=true;evidence_free(e);free(r->focus);r->focus=NULL;
                }else{
                    for(size_t i=0;i<local.n&&ok;i++){
                        const MdDecisionEvidence *v=&local.e[i];bool duplicate=false;
                        for(size_t j=0;j<e->n;j++)if(chat_equal(v->value,e->e[j].value)&&chat_equal(v->document,e->e[j].document)&&chat_equal(v->origin,e->e[j].origin))duplicate=true;
                        if(duplicate)continue;
                        if(e->n==CHAT_EVIDENCE_MAX){r->blocked=r->handled=true;evidence_free(e);break;}
                        ok=evidence_add(e,v->value,v->origin,v->document,"docgraph-v2");
                    }
                    r->identity_used|=next.identity_used;r->semantic_used|=next.semantic_used;r->lexical_used|=next.lexical_used;r->context_used|=next.context_used;
                    if(!cursor_equal(&r->cursor,&next.cursor)){r->cursor.valid=false;r->cursor.ambiguous=true;}
                    if(next.focus_ambiguous){free(r->focus);r->focus=NULL;r->focus_ambiguous=true;}
                    else if(ok&&next.focus)ok=set_focus(r,next.focus);
                }
            }else if(!had&&!r->conflict){
                if(next.blocked)r->reference_incomplete=next.reference_incomplete&&(!r->blocked||r->reference_incomplete);
                r->handled|=next.handled;r->blocked|=next.blocked;r->identity_blocked|=next.identity_blocked;
                r->identity_used|=next.identity_used;r->semantic_used|=next.semantic_used;r->lexical_used|=next.lexical_used;r->context_used|=next.context_used;
            }else r->semantic_used|=next.semantic_used;
        }
        evidence_free(&local);free(next.focus);return ok;
    }
    if(q->open||q->c.scope!=S_ASSERT||one(q->c.lemma,"be|do|have|seem|become|remain|mean|cost|weigh|equal|contain"))return true;
    for(size_t i=0;i<ROLE_N;i++)if(q->c.role[i]&&*q->c.role[i]){*probe=true;break;}
    return true;
}
static bool query_run(const Knowledge *k,const DocGraph *g,const char *question,Evidence *e,DocAnswer *r,bool *probe,HmQueryCollector *collector){
    *r=(DocAnswer){0};if(!g||(!collector&&!probe&&!g->n))return true;
    Tokens t;tokens(question,&t);size_t z=endpunct(&t,t.n);
    if(t.limited){if(collector)collector->out->limited=true;return true;}
    if(!z)return true;
    char *normalized=NULL;if(!doc_question_surface(question,&normalized))return false;
    if(normalized){bool ok=query_run(k,g,normalized,e,r,probe,collector);free(normalized);return ok;}
    /* Subject-gap locative: "what is in X?" asks for the occupant,
       not the location. It shares the same containment relation with
       explicit "X contains Y" and "Y is in X" source statements. */
    if(!probe&&!g->observed&&z>=4&&eq(&t,0,"what")&&in(&t,1,"is|are|was|were")&&in(&t,2,"in|inside|within")&&np(&t,3,z)){
        DQuery q={0};q.ask=THEME;q.containment=true;q.c.tense=tense(t.t[1].word);
        strcpy(q.c.lemma,"contain");q.c.role[ACTOR]=slice(&t,3,z);
        if(!q.c.role[ACTOR])return false;
        bool ok=query_adopt(g,&q,e,r,NULL,collector);dg_query_free(&q);
        if(!ok||(!collector&&(e->n||r->handled)))return ok;
    }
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
            if(collector&&pattern.class_name&&!q.class_name){dg_query_free(&pattern);return false;}
            strcpy(q.c.lemma,p.lemma);q.c.tense=p.tense;q.c.aspect=p.aspect;q.c.negative=p.negative;q.c.scope=p.scope;strcpy(q.c.modal_word,p.modal_word);q.c.speech=speechverb(p.lemma);
            size_t embedded=z;
            if(roles(k,&t,p.end,z,&q.c,collector?&embedded:NULL)){
                if(collector&&!hm_query_surface(&t,a,a,z,embedded,&p,&q.c))ok=false;
                else ok=query_adopt(g,&q,e,r,probe,collector);
            }
            dg_query_free(&q);
            if(!ok||(!collector&&(e->n||r->conflict||(probe&&*probe)))){dg_query_free(&pattern);return ok;}
        }
    }
    /* An interrogative noun phrase can itself be the subject. Enumerate
       its boundary before the finite predicate; adoption requires the
       understood source role and explicit class description. */
    if(!pattern.polar&&!pattern.class_name&&(eq(&t,0,"which")||eq(&t,0,"what"))){
        for(size_t j=a+1;j<z&&ok;j++){
            if(!np(&t,a,j))continue;
            Pred p={0};if(!predicate(k,&t,j,z,LX_THIRD|LX_PAST|LX_BASE,&p))continue;
            DQuery q={0};q.ask=(p.aspect&A_PASSIVE)?THEME:ACTOR;q.class_name=slice(&t,(in(&t,a,"kind|type|sort")&&eq(&t,a+1,"of")&&j>a+2)?a+2:a,j);
            if(!q.class_name){ok=false;break;}
            strcpy(q.c.lemma,p.lemma);q.c.tense=p.tense;q.c.aspect=p.aspect;q.c.negative=p.negative;q.c.scope=p.scope;strcpy(q.c.modal_word,p.modal_word);q.c.speech=speechverb(p.lemma);
            size_t embedded=z;
            if(roles(k,&t,p.end,z,&q.c,collector?&embedded:NULL)){
                if(collector&&!hm_query_surface(&t,a,j,z,embedded,&p,&q.c))ok=false;
                else ok=query_adopt(g,&q,e,r,probe,collector);
            }
            dg_query_free(&q);
        }
        if(!ok||(!collector&&(e->n||r->conflict||(probe&&*probe)))){dg_query_free(&pattern);return ok;}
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
                if(!pattern.polar&&tail>p.end&&in(&st,tail-1,"from|to|by|with|until|since")){
                    if(in(&st,tail-1,"until|since")&&ask!=TIME){clause_free(&c);free(subject);free(raw);continue;}

                    if(eq(&st,tail-1,"from"))ask=ORIGIN;
                    else if(eq(&st,tail-1,"by"))ask=ACTOR;
                    else if(eq(&st,tail-1,"with"))ask=TOOL;
                    else if(in(&st,tail-1,"until|since"))ask=TIME;
                    else ask=c.speech||recipient_verb(c.lemma)?RECIP:DEST;
                    tail--;
                }
                size_t embedded=tail;
                if((c.role[ACTOR]||c.role[THEME])&&roles(k,&st,p.end,tail,&c,collector?&embedded:NULL)){
                    DQuery q={0};q.c=c;c=(Clause){0};q.ask=ask;q.polar=pattern.polar;q.open=!q.polar&&eq(&t,0,"what")&&chat_equal(q.c.lemma,"do")&&!q.c.role[THEME];
                    q.class_name=pattern.class_name?chat_dup(pattern.class_name):NULL;q.count=pattern.count;q.person=pattern.person;q.measure=pattern.measure;
                    if(collector&&pattern.class_name&&!q.class_name){dg_query_free(&q);free(subject);free(raw);dg_query_free(&pattern);return false;}
                    if(tail<st.n&&in(&st,tail,"until|since"))q.time_prep=st.t[tail].word;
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
                    /* A question may leave either of the two objects
                       unspoken. Resolve only a grammatically licensed
                       missing role, and let source matching decide it. */
                    if(!q.polar&&!(p.aspect&A_PASSIVE)&&recipient_verb(q.c.lemma)&&q.ask==THEME&&q.c.role[THEME]&&!q.c.role[RECIP]){
                        if(q.person)q.ask=RECIP;
                        else if(eq(&t,0,"what")&&!q.class_name){
                            Tokens rt;tokens(q.c.role[THEME],&rt);LexClassResult cr=LEX_UNOBSERVED;
                            bool human=rt.n&&((rt.n==1&&object_pronoun(rt.t[0].word))||named(q.c.role[THEME])||
                                (lexicon_classify(k->lexicon,bare(q.c.role[THEME]),"person",&cr,NULL)&&cr==LEX_CONFIRMED));
                            if(human){q.c.role[RECIP]=q.c.role[THEME];q.c.role[THEME]=NULL;}
                        }
                    }
                    if((p.aspect&A_PASSIVE)&&q.ask==THEME&&eq(&t,0,"who"))q.ask=ACTOR;
                    if(collector&&!hm_query_surface(&st,0,pos,tail,embedded,&p,&q.c))ok=false;
                    else ok=query_adopt(g,&q,e,r,probe,collector);
                    dg_query_free(&q);
                }
            }
        }
        clause_free(&c);free(subject);free(raw);
    }
    dg_query_free(&pattern);return ok;
}
static bool ja_query_run(const Knowledge *k,const DocGraph *g,const char *question,Evidence *e,DocAnswer *r,bool *probe,HmQueryCollector *collector){
    *r=(DocAnswer){0};EventFrame f={0};DQuery q={0};
    if(!event_parse_strict_ja(k,question,&f))return true;
    bool ok=true;
    if(f.ask!=-2&&f.predicate&&strlen(f.predicate)<sizeof(q.c.lemma)){
        q.polar=f.ask==-1;q.ask=q.polar?ACTOR:(int)ja_doc_role((unsigned)f.ask);
        ok=ja_clause(&f,&q.c)&&query_adopt(g,&q,e,r,probe,collector);
    }
    dg_query_free(&q);event_frame_free(&f);return ok;
}
bool doc_graph_query(const Knowledge *k,const DocGraph *g,const char *question,Evidence *e,DocAnswer *r){
    if(!g||!question){*r=(DocAnswer){0};return true;}
    return chat_is_english(question)?query_run(k,g,question,e,r,NULL,NULL):ja_query_run(k,g,question,e,r,NULL,NULL);
}
/* Reuse the clause operand grammar of doc_graph_discourse_query. The
 * relation and its anchor are independent meaning coordinates. */
static bool hm_edge_request(const Knowledge*k,const char*question,HmRequests*out){
    Tokens t;tokens(question,&t);size_t z=endpunct(&t,t.n),a=0;
    bool reverse=false;HmRelation kind=HM_BEFORE;
    if(t.limited)return true;
    if(z>3&&eq(&t,0,"what")&&in(&t,1,"happened|occurred")){
        if(in(&t,2,"before|after|when")){
            reverse=eq(&t,2,"before");kind=eq(&t,2,"when")?HM_COOCCURRENCE:HM_BEFORE;a=3;
        }else if(eq(&t,2,"because")){kind=HM_CAUSAL;a=eq(&t,3,"of")?4:3;}
    }else if(z>2&&eq(&t,0,"what")&&eq(&t,1,"caused")){kind=HM_CAUSAL;reverse=true;a=2;}
    if(!a||a>=z)return true;
    Clause anchor={0};bool parsed=false;
    if(kind==HM_CAUSAL&&reverse){
        for(size_t i=a+1;i+1<z;i++)if(eq(&t,i,"to")&&np(&t,a,i)){
            char*sub=slice(&t,a,i),*tail=slice(&t,i+1,z);ChatBuf b={0};
            bool ok=sub&&tail&&cb_fmt(&b,"%s did %s",sub,tail);free(sub);free(tail);
            if(!ok){free(b.s);return false;}
            Tokens st;tokens(b.s,&st);parsed=discourse_operand(k,&st,0,st.n,question,&anchor);free(b.s);
            if(parsed){anchor.tense=T_ANY;break;}
        }
    }else parsed=discourse_operand(k,&t,a,z,question,&anchor);
    bool ok=true;
    if(parsed){
        HmRequest q={0};q.frame=hm_clause_view(&anchor);q.frame.source=(char*)question;
        q.ask=HM_OBJECT;q.edge_query=true;q.edge_relation=kind;q.edge_reverse=reverse;
        ok=hm_request_add(out,&q);
    }
    clause_free(&anchor);return ok;
}
bool hm_request_docgraph(const Knowledge *k,const DocGraph *g,const char *question,HmRequests *out){
    if(!k||!question||!out)return false;
    /* Observation of a request does not require a supplied document. */
    DocGraph empty={0};empty.lexicon=k->lexicon;
    HmQueryCollector collector={out,question};
    Evidence e={0};DocAnswer r={0};
    const DocGraph *view=g?g:&empty;
    bool en=chat_is_english(question),ok=true;
    size_t n=out->n;
    if(en)ok=hm_edge_request(k,question,out);
    if(ok&&out->n==n)ok=en?query_run(k,view,question,&e,&r,NULL,&collector):
        ja_query_run(k,view,question,&e,&r,NULL,&collector);
    if(ok&&en)ok=hm_nominal_surface_request(k,question,out);
    if(ok&&en)ok=hm_report_surface_request(k,question,out);
    evidence_free(&e);free(r.focus);return ok;
}
static bool reading_name_question(const DocGraph *g,const char *question,Evidence *e,DocAnswer *r){
    Tokens t;tokens(question,&t);size_t z=endpunct(&t,t.n);
    if(t.limited||z<4||!eq(&t,0,"what")||!in(&t,1,"is|was"))return true;
    char *desc=NULL;
    if(z>5&&eq(&t,2,"the")&&eq(&t,3,"name")&&eq(&t,4,"of")&&np(&t,5,z))desc=slice(&t,5,z);
    else if(eq(&t,z-1,"name")&&z>3){
        const char *end=t.t[z-2].z;
        if(end-t.t[2].a>2&&end[-2]=='\''&&(end[-1]=='s'||end[-1]=='S'))desc=chat_slice(t.t[2].a,(size_t)(end-t.t[2].a)-2);
    }
    if(!desc)return true;
    unsigned time=tense(t.t[1].word);
    RefTarget target=referent(g,desc,time);
    bool ok=true;r->handled=true;
    if(target.ambiguous)r->blocked=r->identity_blocked=true;
    else if(target.name&&target.source){
        ok=evidence_add(e,target.name,"提示資料（明示された名称）",target.source,"reading-name-identity-v1")&&set_focus(r,target.name);
        r->identity_used=r->lexical_used=ok;
    }
    free(desc);return ok;
}
/* Source-event retrieval without requiring a single full inversion
 * parse. The observed frame still supplies every answer role. Compile
 * the question into an interrogative gap, explicit participant span,
 * predicate and remaining role operands, and match the latter in order
 * within actual source roles. No nearest-sentence answer fabrication. */
typedef struct {int role;size_t aux,head;bool subject_gap,person,count;Measure measure;char *classification;} SlotRequest;
static bool slot_request(const Tokens*t,size_t z,SlotRequest*r){
    *r=(SlotRequest){.role=THEME,.aux=z,.head=1};
    if(z<2||t->limited)return false;
    if(eq(t,0,"where"))r->role=PLACE;
    else if(eq(t,0,"when"))r->role=TIME;
    else if(eq(t,0,"why"))r->role=CAUSE;
    else if(eq(t,0,"how")){
        r->role=MANNER;
        if(eq(t,1,"many")){r->count=true;r->role=THEME;r->head=2;}
        else if(eq(t,1,"old")){r->measure=MEASURE_AGE;r->head=2;}
        else if(eq(t,1,"long")){r->measure=MEASURE_EXTENT;r->head=2;}
        else if(eq(t,1,"much")){r->measure=MEASURE_AMOUNT;r->head=2;}
        else if(eq(t,1,"far")){r->measure=MEASURE_DISTANCE;r->head=2;}
        else if(in(t,1,"high|tall")){r->measure=MEASURE_HEIGHT;r->head=2;}
        else if(eq(t,1,"fast")){r->measure=MEASURE_SPEED;r->head=2;}
        else if(in(t,1,"wide|heavy")){r->measure=eq(t,1,"wide")?MEASURE_WIDTH:MEASURE_WEIGHT;r->head=2;}
    }else if(in(t,0,"who|whom"))r->person=true;
    else if(!in(t,0,"what|which"))return false;
    for(size_t i=r->head;i<z;i++)if(aux(t->t[i].word)){r->aux=i;break;}
    if(r->aux==z){
        if(!r->count&&!in(t,0,"who|what|which"))return false;
        r->subject_gap=true;r->role=ACTOR;r->aux=r->head;
    }else if(r->aux>r->head){
        if(!r->count&&!in(t,0,"what|which"))return false;
        size_t class_start=r->head;
        if(class_start+2<r->aux&&in(t,class_start,"kind|type|sort")&&eq(t,class_start+1,"of"))class_start+=2;
        r->classification=slice(t,class_start,r->aux);
        if(!r->classification)return false;
        if(one(r->classification,"year|date|time|day|month|century"))r->role=TIME;
        else if(one(r->classification,"place|location|city|country|town|village|region"))r->role=PLACE;
        else if(one(r->classification,"person|man|woman|people"))r->person=true;
    }
    return true;
}
static bool slot_token_equal(const DocGraph*g,const char*a,const char*b){
    return chat_equal(a,b)||lexical_noun_equal(a,b)||lexicon_equivalent(g->lexicon,a,b,LEX_EN,LEX_NOUN);
}
static bool slot_skip(const char *w){return one(w,"the|a|an");}
static bool slot_role_contains(const DocGraph*g,const char*text,const Tokens*q,size_t a,size_t z,bool subject){
    if(!text||a>=z)return false;
    char *target=slice(q,a,z);if(!target)return false;
    if(same(text,target)){free(target);return true;}
    if(subject&&explicit_name_fragment(g,text,target,NULL)==IDREF_MATCH){free(target);return true;}
    if(named(text)||named(target)){free(target);return false;}
    if(subject&&class_role_alignment(g,text,target)){free(target);return true;}
    free(target);
    Tokens s;tokens(bare(text),&s);if(!s.n||s.limited)return false;
    while(a<z&&slot_skip(q->t[a].word))a++;
    if(a==z)return false;
    size_t si=0;
    for(size_t j=a;j<z;j++){
        if(slot_skip(q->t[j].word))continue;
        while(si<s.n&&!slot_token_equal(g,s.t[si].word,q->t[j].word))si++;
        if(si>=s.n)return false;
        si++;
    }
    /* A participant cannot be reduced to a non-head nominal modifier.
       Extra source modifiers must be licensed adjectives. */
    {
        if(si!=s.n)return false;
        for(size_t i=0;i<s.n-1;i++){
            bool matched=false;for(size_t j=a;j<z;j++)if(slot_token_equal(g,s.t[i].word,q->t[j].word))matched=true;
            if(!matched){
                if(!subject&&i==0&&one(s.t[i].word,"in|on|at|near|inside|outside|under|over|from|to|with|using|by|during|before|after|since|until|because"))continue;
                LexSenses adj={0};
                if(one(s.t[i].word,"fake|toy|former|alleged|not|no|possible")||!lexicon_senses(g->lexicon,s.t[i].word,LEX_EN,LEX_ADJ,&adj)||!adj.n||adj.limited)return false;
            }
        }
    }
    return true;
}
static bool slot_predicate(const Knowledge*k,const DocGraph*g,const Clause*c,const DT*w,unsigned form,bool *exact){
    LexVerbs v={0};*exact=false;
    if(!lexical_verbs(k,w->word,&v)||v.limited)return false;
    for(size_t i=0;i<v.count;i++)if(v.candidates[i].known&&(v.candidates[i].forms&form)&&chat_equal(v.candidates[i].lemma,c->lemma)){*exact=true;return true;}
    size_t compatible=0;
    for(size_t i=0;i<v.count;i++)if(v.candidates[i].known&&(v.candidates[i].forms&form)&&
        (shared_verb_sense(g,v.candidates[i].lemma,c->lemma)||
         (g->reading_semantic&&!one(v.candidates[i].lemma,"be|do|have|act|make|get|take|go|cause")&&
          lexicon_verb_entails(g->lexicon,c->lemma,v.candidates[i].lemma))))compatible++;
    return compatible==1;
}
/* Bind each suffix constituent to one actual non-answer role. A
 * preposition explicitly chooses a role; do not exchange locations,
 * recipients or instruments because their words happen to overlap. */
static bool slot_suffix(const DocGraph*g,const Clause*c,const Tokens*q,size_t a,size_t z,int answer,bool *anchored){
    *anchored=false;
    while(a<z){
        if(punct(q,a))return false;
        int selected=-1;
        if(in(q,a,"in|on|at|near|inside|outside|under|over"))selected=adjunct(q,a,z,c->speech,(c->aspect&A_PASSIVE)!=0);
        else if(eq(q,a,"from"))selected=ORIGIN;
        else if(eq(q,a,"to"))selected=recipient_verb(c->lemma)?RECIP:DEST;
        else if(in(q,a,"with|using|by"))selected=eq(q,a,"by")&&(c->aspect&A_PASSIVE)?ACTOR:TOOL;
        else if(in(q,a,"during|before|after|since|until"))selected=TIME;
        else if(eq(q,a,"because"))selected=CAUSE;
        size_t start=a;
        if(selected>=0){
            a++;
            if(a==z)return selected==answer||(answer==PLACE&&(selected==DEST||selected==ORIGIN));
        }
        size_t end=a+1;
        while(end<z&&!in(q,end,"in|on|at|near|inside|outside|under|over|from|to|with|using|by|during|before|after|since|until|because"))end++;
        bool match=false;
        if(selected>=0&&selected!=answer){
            if(slot_role_contains(g,c->role[selected],q,start,end,false)||slot_role_contains(g,c->role[selected],q,a,end,false))match=true;
        }else if(selected<0){
            /* A bare object is a theme or recipient, not an arbitrary
               word in the clause text. */
            if(answer!=THEME&&slot_role_contains(g,c->role[THEME],q,a,end,true))match=true;
            if(!match&&answer!=RECIP&&slot_role_contains(g,c->role[RECIP],q,a,end,true))match=true;
        }
        if(!match)return false;
        *anchored=true;a=end;
    }
    return true;
}
/* Scalar adjective values are a different coordinate from noun
 * categories. Only complete explicitly attributed values qualify. */
static bool attribute_value(const char *kind,const char *value){
    if(!kind||!value)return false;
    Tokens t;tokens(value,&t);
    if(t.limited||!t.n||t.n>3)return false;
    const char *colors="red|orange|yellow|green|blue|purple|violet|pink|brown|black|white|gray|grey|beige|turquoise|indigo|cyan|magenta|silver|gold|maroon|navy|crimson|scarlet|teal";
    const char *shapes="round|circular|square|rectangular|triangular|oval|elliptical|spherical|cylindrical|conical|hexagonal|octagonal|flat";
    const char *list=one(kind,"color|colour")?colors:chat_equal(kind,"shape")?shapes:NULL;
    if(!list)return false;
    size_t i=0;
    if(t.n>1&&one(kind,"color|colour")&&in(&t,0,"light|dark|pale|bright|deep"))i++;
    if(i+1==t.n&&one(t.t[i].word,list))return true;
    return i==0&&t.n==3&&eq(&t,1,"and")&&one(t.t[0].word,list)&&one(t.t[2].word,list);
}
static const char *slot_value(const DocGraph*g,const Clause*c,const SlotRequest*r,int role,char **owned){
    *owned=NULL;
    DQuery q={0};q.ask=role;q.count=r->count;q.measure=r->measure;q.person=r->person;q.class_name=r->classification;
    memcpy(q.c.lemma,c->lemma,sizeof(q.c.lemma));
    if(r->measure){*owned=measure_value(c,r->measure);return *owned;}
    const char *value=answer_role(c,&q);
    if(!value||!*value||pron(value)||object_pronoun(value))return NULL;
    if(r->person&&!possible_person(g,value))return NULL;
    if(r->count){IdentityProof proof={0};*owned=quantity(g,value,r->classification,&proof);return *owned;}
    if(r->classification&&role!=PLACE&&role!=TIME&&!r->person){
        if(role==THEME&&one(c->lemma,"be|become|remain")&&attribute_value(r->classification,value))return value;
        if(!described_class(g,c,value,r->classification,NULL))return NULL;
    }
    if(r->classification&&role==TIME&&one(r->classification,"year|month|day")){
        Tokens t;tokens(value,&t);size_t match=SIZE_MAX;
        for(size_t i=0;i<t.n;i++){
            const char *w=t.t[i].word;bool valid=false;
            if(chat_equal(r->classification,"year"))valid=strlen(w)==4&&strspn(w,"0123456789")==4;
            if(chat_equal(r->classification,"month"))valid=one(w,"january|february|march|april|may|june|july|august|september|october|november|december");
            if(chat_equal(r->classification,"day"))valid=one(w,"monday|tuesday|wednesday|thursday|friday|saturday|sunday");
            if(valid){if(match!=SIZE_MAX)return NULL;match=i;}
        }
        if(match==SIZE_MAX)return NULL;
        *owned=slice(&t,match,match+1);return *owned;
    }
    if(r->classification&&role==PLACE&&one(r->classification,"city|country|town|village|region")){
        /* A location role is not itself proof of the finer requested
           category; named places require source classification. */
        if(!described_class(g,c,value,r->classification,NULL))return NULL;
    }
    return role==THEME?bare(value):value;
}
static bool source_slot_search(const Knowledge*k,const DocGraph*g,const char*question,Evidence*e,DocAnswer*r){
    Tokens q;tokens(question,&q);size_t z=endpunct(&q,q.n);
    SlotRequest req={0};if(!slot_request(&q,z,&req)){free(req.classification);return true;}
    for(size_t i=0;i<z;i++)if(q.t[i].quote||in(&q,i,"not|never|or|if|unless|might|would|could|should|may|whether")){free(req.classification);return true;}
    bool ok=true;unsigned best=0;
    for(size_t i=0;i<g->n&&ok;i++){
        const Clause*c=g->v+i;if(c->japanese||c->scope!=S_ASSERT||c->negative||c->speech||c->predicate_qualifier||opposed(g,c))continue;
        size_t first=req.aux,limit=z;unsigned form=LX_BASE|LX_PAST|LX_THIRD;
        if(!req.subject_gap){
            if(!in(&q,req.aux,"did|does|do"))continue;
            if(c->tense!=tense(q.t[req.aux].word)||(c->aspect&(A_PROGRESS|A_PERFECT|A_PASSIVE)))continue;
            first=req.aux+2;form=LX_BASE;
        }else{limit=first+1;if(c->aspect&(A_PROGRESS|A_PERFECT|A_PASSIVE))continue;}
        for(size_t v=first;v<limit&&v<z&&ok;v++){
            bool exact=false;if(!slot_predicate(k,g,c,q.t+v,form,&exact))continue;
            if(req.subject_gap){
                if(c->tense==T_PAST&&!lexical_verb_known(k,q.t[v].word,LX_PAST))continue;
                if(c->tense==T_PRESENT&&!lexical_verb_known(k,q.t[v].word,LX_BASE|LX_THIRD))continue;
            }else if(!slot_role_contains(g,c->role[ACTOR],&q,req.aux+1,v,true))continue;
            int role=req.role;
            if(!req.subject_gap&&req.person)role=recipient_verb(c->lemma)&&c->role[RECIP]?RECIP:THEME;
            if(v+1<z&&in(&q,z-1,"from|to|with|by")){
                if(req.role==PLACE)role=eq(&q,z-1,"from")?ORIGIN:DEST;
                else if(req.person&&eq(&q,z-1,"to"))role=RECIP;
                else if(eq(&q,z-1,"with"))role=TOOL;
            }
            bool suffix_anchor=false;if(!slot_suffix(g,c,&q,v+1,z,role,&suffix_anchor))continue;
            if(req.subject_gap&&!suffix_anchor)continue;
            char *owned=NULL;const char*answer=slot_value(g,c,&req,role,&owned);
            if(!answer){free(owned);continue;}
            unsigned score=exact?2:1;
            if(score>=best){
                if(score>best){evidence_free(e);free(r->focus);r->focus=NULL;best=score;}
                if(e->n==CHAT_EVIDENCE_MAX){r->blocked=true;evidence_free(e);free(owned);goto done;}
                ok=evidence_add(e,answer,"提示資料（質問スロットと根拠節の照合）",c->source,"reading-slot-retrieval-v1");
                if(ok)ok=set_focus(r,c->role[ACTOR]);
                r->handled=r->lexical_used=ok;
            }
            free(owned);
        }
    }
done:
    free(req.classification);return ok;
}
/* Compile inverted auxiliary chains even when the nominal boundary
 * defeats the full clause parser. Source tense, aspect, voice and
 * predicate must remain identical; only explicit source roles can
 * supply the answer. */
static bool source_aux_slot_search(const Knowledge*k,const DocGraph*g,const char*question,Evidence*e,DocAnswer*r){
    Tokens q;tokens(question,&q);size_t z=endpunct(&q,q.n);
    SlotRequest req={0};
    if(!slot_request(&q,z,&req)){free(req.classification);return true;}
    if(req.subject_gap||!in(&q,req.aux,"is|are|was|were|has|have|had")){free(req.classification);return true;}
    for(size_t i=0;i<z;i++)if(q.t[i].quote||in(&q,i,"not|never|or|if|unless|might|would|could|should|may|whether")){free(req.classification);return true;}
    bool ok=true;
    for(size_t split=req.aux+1;split<=z&&ok;split++){
        bool subject_gap=split==req.aux+1;
        if(subject_gap&&!in(&q,0,"who|what|which"))continue;
        if(!subject_gap&&!np(&q,req.aux+1,split))continue;
        ChatBuf b={0};ok=cb_add(&b,q.t[req.aux].word);
        if(ok&&split<z){char *suffix=slice(&q,split,z);ok=suffix&&cb_add(&b," ")&&cb_add(&b,suffix);free(suffix);}
        if(!ok){free(b.s);break;}
        Tokens vp;tokens(b.s,&vp);Pred p={0};
        bool parsed=!vp.limited&&predicate(k,&vp,0,vp.n,LX_BASE|LX_PAST|LX_THIRD,&p);
        free(b.s);if(!parsed||!p.end||p.negative||p.scope!=S_ASSERT||p.modified)continue;
        if(subject_gap&&p.end==1)continue;
        size_t suffix=split+p.end-1;if(suffix>z)continue;
        for(size_t i=0;i<g->n&&ok;i++){
            const Clause*c=g->v+i;
            if(c->japanese||c->scope!=S_ASSERT||c->negative||c->speech||c->predicate_qualifier||opposed(g,c)||
               c->tense!=p.tense||c->aspect!=p.aspect||!chat_equal(c->lemma,p.lemma))continue;
            int subject_role=(p.aspect&A_PASSIVE)?THEME:ACTOR;
            if(!subject_gap&&!slot_role_contains(g,c->role[subject_role],&q,req.aux+1,split,true))continue;
            int role=subject_gap?subject_role:req.role;
            if(!subject_gap&&req.person)role=(p.aspect&A_PASSIVE)?ACTOR:recipient_verb(c->lemma)&&c->role[RECIP]?RECIP:THEME;
            if(suffix<z&&in(&q,z-1,"from|to|with|by")){
                if(eq(&q,z-1,"by")&&(p.aspect&A_PASSIVE))role=ACTOR;
                else if(req.role==PLACE)role=eq(&q,z-1,"from")?ORIGIN:DEST;
                else if(req.person&&eq(&q,z-1,"to"))role=c->role[RECIP]?RECIP:DEST;
                else if(eq(&q,z-1,"with"))role=TOOL;
            }
            bool anchored=false;if(!slot_suffix(g,c,&q,suffix,z,role,&anchored))continue;
            if(subject_gap&&!anchored)continue;
            if(!subject_gap&&role==subject_role)continue;
            char *owned=NULL;const char *answer=slot_value(g,c,&req,role,&owned);
            if(!answer){free(owned);continue;}
            if(e->n==CHAT_EVIDENCE_MAX){evidence_free(e);r->blocked=true;free(owned);goto done_aux;}
            ok=evidence_add(e,answer,"提示資料（助動詞・時制・態・質問スロット）",c->source,"reading-auxiliary-slot-v1");
            if(ok)ok=set_focus(r,c->role[subject_role]);
            r->handled=r->lexical_used=ok;
            free(owned);
        }
    }
done_aux:
    free(req.classification);return ok;
}
/* Polar questions require evidence of the proposition, not the absence
 * of an answer. This fallback permits source-specific nominal modifiers
 * to be omitted when identifying a unique participant, but only an
 * exact finite predicate can prove polar truth. A possible opposing
 * source statement prevents adoption. */
static bool source_polar_search(const Knowledge*k,const DocGraph*g,const char*question,Evidence*e,DocAnswer*r){
    Tokens q;tokens(question,&q);size_t z=endpunct(&q,q.n);
    bool copula=in(&q,0,"is|are|was|were");
    if(q.limited||z<3||(!copula&&!in(&q,0,"did|does|do")))return true;
    for(size_t i=1;i<z;i++)if(q.t[i].quote||in(&q,i,"never|or|if|unless|might|would|could|should|may|whether|all|every|any|none"))return true;
    bool ok=true;
    for(size_t v=2;v<z&&ok;v++){
        bool neg=eq(&q,v-1,"not");size_t end=neg?v-1:v;
        if(end<=1)continue;
        bool valid=true;for(size_t j=1;j<z;j++)if(eq(&q,j,"not")&&(!neg||j!=v-1))valid=false;
        if(!valid)continue;
        char *actor=slice(&q,1,end);if(!actor)return false;
        if(pron(actor)||object_pronoun(actor)){free(actor);continue;}
        const char *identity=NULL;bool ambiguous=false,opposition=false;
        for(size_t j=0;j<g->n;j++){
            const Clause *c=g->v+j;
            if(c->japanese||c->scope!=S_ASSERT||!c->role[ACTOR]||!slot_role_contains(g,c->role[ACTOR],&q,1,end,true))continue;
            if(!identity)identity=c->role[ACTOR];
            else if(!same(identity,c->role[ACTOR]))ambiguous=true;
        }
        if(!identity||ambiguous){free(actor);continue;}
        for(size_t j=0;j<g->n&&ok;j++){
            const Clause *c=g->v+j;bool exact=false,anchor=false;
            if(c->japanese||c->scope!=S_ASSERT||c->speech||c->aspect||c->tense!=tense(q.t[0].word)||c->predicate_qualifier||
               !same(identity,c->role[ACTOR])||
               (copula?!chat_equal(c->lemma,"be"):(!slot_predicate(k,g,c,q.t+v,LX_BASE,&exact)||!exact))||
               !slot_suffix(g,c,&q,v+(copula?0:1),z,-1,&anchor)||(copula&&!anchor))continue;
            /* A negative specific event does not disprove every event of
               the same type. It is therefore a blocker, not a NO vote. */
            if(c->negative||opposed(g,c)){opposition=true;continue;}
            if(e->n==CHAT_EVIDENCE_MAX){opposition=true;break;}
            ok=evidence_add(e,neg?"反証":"一致","提示資料（肯否命題の直接照合）",c->source,"reading-polar-slot-v1");
            if(ok)ok=set_focus(r,c->role[ACTOR]);
        }
        free(actor);
        if(opposition){evidence_free(e);r->blocked=true;return ok;}
    }
    if(e->n){r->polar=true;r->handled=r->lexical_used=ok;}
    return ok;
}
/* Alternative grammatical partition of interrogative operands. The
 * clause remains the unit of evidence: every requested argument must
 * match a source role, and every role is used at most once. This admits
 * dative/adjunct alternations without ranking arbitrary nearby words. */
/* 名詞句の中心語・修飾語・付加句を別々に照合する。
 * 資料側だけの限定を保持し、中心語と付加句内の語を混同しない。
 * 語彙概念は一つの共有語義を独立した述語・役割照合で限定する。 */
static bool semantic_noun_word(const DocGraph*g,const char*a,const char*b){
    if(lexical_noun_equal(a,b)||chat_equal(a,b))return true;
    LexSenses x={0},y={0};size_t shared=0;
    if(!lexicon_nominal_senses(g->lexicon,a,LEX_EN,&x)||!lexicon_nominal_senses(g->lexicon,b,LEX_EN,&y)||x.limited||y.limited)return false;
    for(size_t i=0;i<x.n;i++)for(size_t j=0;j<y.n;j++)if(x.id[i]==y.id[j])shared++;
    return shared==1;
}
static bool semantic_forbidden_modifier(const char*w){
    return one(w,"not|no|other|another|former|future|fake|toy|alleged|possible|imaginary|virtual|would-be|counterfeit|pseudo|only|non");
}
static bool semantic_pp(const Tokens*t,size_t i){
    return in(t,i,"of|in|at|on|from|to|with|without|by|near|beside|under|over|behind|inside|outside|for|among|between|through");
}
static bool semantic_name_part(const char*whole,const char*part){
    if(!whole||!part||!named(whole)||!named(part))return false;
    Tokens a,b;tokens(whole,&a);tokens(part,&b);
    if(a.limited||b.limited||!b.n||b.n>=a.n||a.n>8)return false;
    for(size_t i=0;i<a.n;i++)if(!isupper((unsigned char)*a.t[i].a)||punct(&a,i)||strchr(a.t[i].word,'\''))return false;
    for(size_t i=0;i<b.n;i++)if(!isupper((unsigned char)*b.t[i].a)||punct(&b,i)||strlen(b.t[i].word)<2)return false;
    for(size_t i=0;i+b.n<=a.n;i++){
        bool same_=true;for(size_t j=0;j<b.n;j++)if(strcmp(a.t[i+j].word,b.t[j].word))same_=false;
        if(same_)return true;
    }
    return false;
}
static bool semantic_np_match(const DocGraph*g,const char*source,const char*target){
    if(!source||!target||pron(source)||pron(target)||object_pronoun(source)||object_pronoun(target))return false;
    if(same(source,target))return true;
    if(named(source)||named(target)){
        if(!semantic_name_part(source,target))return false;
        for(size_t i=0;i<g->n;i++)for(size_t r=0;r<ROLE_N;r++)if(participant_role(r)){
            const char *other=g->v[i].role[r];
            if(other&&semantic_name_part(other,target)&&!same(other,source))return false;
        }
        return true;
    }
    Tokens a,b;tokens(bare(source),&a);tokens(bare(target),&b);
    if(a.limited||b.limited||!a.n||!b.n||a.n>24||b.n>16)return false;
    size_t as=0,bs=0;
    /* 役割前置詞を構造上区別する。双方に指定があれば同一であること。 */
    if(semantic_pp(&a,0))as=1;
    if(semantic_pp(&b,0)){if(!as||strcmp(a.t[0].word,b.t[0].word))return false;bs=1;}
    if(as<a.n&&in(&a,as,"the|a|an"))as++;
    if(bs<b.n&&in(&b,bs,"the|a|an"))bs++;
    if(as>=a.n||bs>=b.n)return false;
    size_t ah=a.n,bh=b.n;
    for(size_t i=as+1;i<a.n;i++)if(semantic_pp(&a,i)){ah=i;break;}
    for(size_t i=bs+1;i<b.n;i++)if(semantic_pp(&b,i)){bh=i;break;}
    if(ah<=as||bh<=bs||!semantic_noun_word(g,a.t[ah-1].word,b.t[bh-1].word))return false;
    /* 固有名の一部を普通名詞として解釈しない。 */
    if((isupper((unsigned char)*a.t[ah-1].a)&&ah-1!=as)||(isupper((unsigned char)*b.t[bh-1].a)&&bh-1!=bs))
        if(strcmp(a.t[ah-1].word,b.t[bh-1].word))return false;
    size_t j=bs;
    for(size_t i=as;i+1<ah;i++){
        if(semantic_forbidden_modifier(a.t[i].word)||punct(&a,i)||a.t[i].quote||strchr(a.t[i].word,'\'')||in(&a,i,"and|or|but|who|which|that"))return false;
        if(j+1<bh&&(chat_equal(a.t[i].word,b.t[j].word)||
            lexicon_equivalent(g->lexicon,a.t[i].word,b.t[j].word,LEX_EN,LEX_ADJ)||
            lexicon_equivalent(g->lexicon,a.t[i].word,b.t[j].word,LEX_EN,LEX_NOUN))){j++;continue;}
        /* 複合名詞の非中心語と肯定的修飾語は資料側に残す。
           未知の機能語・数量・固有名には置換を適用しない。 */
        LexSenses noun={0},adj={0};
        if(isupper((unsigned char)*a.t[i].a)||isdigit((unsigned char)a.t[i].word[0])||
           ((!lexicon_nominal_senses(g->lexicon,a.t[i].word,LEX_EN,&noun)||!noun.n)&&
            (!lexicon_senses(g->lexicon,a.t[i].word,LEX_EN,LEX_ADJ,&adj)||!adj.n)))return false;
    }
    if(j+1!=bh)return false;
    if(bh<b.n){
        /* 要求された付加句は削除できない。語順と前置詞を保持する。 */
        if(a.n-ah!=b.n-bh)return false;
        for(size_t i=0;i<b.n-bh;i++)if(!slot_token_equal(g,a.t[ah+i].word,b.t[bh+i].word))return false;
    }
    return true;
}
/* Possessive and OF realize the same nominal relation only when
 * the owner and the whole relation phrase independently match. */
typedef struct {char *owner,*head;} RoleNominal;
static void role_nominal_free(RoleNominal *r){free(r->owner);free(r->head);*r=(RoleNominal){0};}
static bool role_nominal(const char *s,RoleNominal*r){
    Tokens t;tokens(bare(s),&t);*r=(RoleNominal){0};
    if(t.limited||t.n<2||t.n>24)return false;
    size_t pos=SIZE_MAX;bool possessive=false;
    for(size_t i=0;i<t.n;i++){
        if(t.t[i].quote||punct(&t,i)||semantic_forbidden_modifier(t.t[i].word)||in(&t,i,"and|or|who|which|that"))return false;
        size_t n=strlen(t.t[i].word);bool p=n>2&&t.t[i].word[n-2]=='\''&&t.t[i].word[n-1]=='s';
        if(p||eq(&t,i,"of")){if(pos!=SIZE_MAX)return false;pos=i;possessive=p;}
    }
    if(pos==SIZE_MAX||pos+1>=t.n||(!possessive&&!pos))return false;
    if(possessive){r->owner=chat_slice(t.t[0].a,(size_t)(t.t[pos].z-t.t[0].a)-2);r->head=slice(&t,pos+1,t.n);}
    else{r->owner=slice(&t,pos+1,t.n);r->head=slice(&t,0,pos);}
    if(!r->owner||!r->head){role_nominal_free(r);return false;}
    return true;
}
static bool nominal_relation_match(const DocGraph*g,const char*a,const char*b){
    RoleNominal x={0},y={0};bool ok=role_nominal(a,&x)&&role_nominal(b,&y)&&
        (same(x.owner,y.owner)||semantic_np_match(g,x.owner,y.owner))&&
        (same(x.head,y.head)||semantic_np_match(g,x.head,y.head));
    role_nominal_free(&x);role_nominal_free(&y);return ok;
}
/* Conjunction projection is allowed only for distributive predicates.
 * A member of a traveling group traveled, but a member of a team that
 * constructed an object need not have constructed it individually. */
static bool distributive_member(const DocGraph*g,const Clause*c,unsigned role,const char*target){
    const char *source=c->role[role];
    if(!source||!(role==ACTOR||role==THEME)||c->negative||c->scope!=S_ASSERT||c->speech)return false;
    if(!one(c->lemma,"arrive|leave|depart|travel|walk|run|fly|go|come|return|live|reside|stay|remain|stand|sit|sleep|die|wait|exist|appear|disappear")&&
       !(one(c->lemma,"be")&&c->role[PLACE]&&!c->role[THEME]))return false;
    if(c->role[COMP]||c->role[PURPOSE]||c->role[CAUSE]||c->role[RECIP])return false;
    Tokens t;tokens(source,&t);if(t.limited||t.n<3||t.n>48)return false;
    size_t start=0,n=0;bool joined=false,match=false;
    for(size_t i=0;i<=t.n;i++){
        if(i<t.n&&!in(&t,i,",|and")){
            if(t.t[i].quote||punct(&t,i)||in(&t,i,"or|other|others|together|including|such|among|not|no|each|every"))return false;
            continue;
        }
        if(i==start){if(i<t.n&&eq(&t,i,"and")&&i&&eq(&t,i-1,",")&&!joined){joined=true;start=i+1;continue;}return false;}
        if(!np(&t,start,i))return false;
        if(i<t.n&&eq(&t,i,"and")){if(joined)return false;joined=true;}else if(i<t.n&&joined)return false;
        char *member=slice(&t,start,i);if(!member)return false;
        if(same(member,target)||semantic_np_match(g,member,target))match=true;
        free(member);n++;start=i+1;
    }
    return joined&&n>=2&&match;
}
static bool anchor_role_match(const DocGraph*g,const char*source,const Tokens*q,size_t a,size_t z){
    if(!source||a>=z)return false;
    if(slot_role_contains(g,source,q,a,z,true))return true;
    char *target=slice(q,a,z);if(!target)return false;
    if(g->reading_semantic&&(semantic_np_match(g,source,target)||nominal_relation_match(g,source,target))){free(target);return true;}
    bool result=false;
    if(!named(source)&&!named(target)&&!pron(source)&&!pron(target)&&!object_pronoun(source)&&!object_pronoun(target)){
        LexClassResult cls=LEX_UNOBSERVED;
        result=lexicon_classify(g->lexicon,bare(source),bare(target),&cls,NULL)&&cls==LEX_CONFIRMED;
    }
    free(target);return result;
}
static bool anchor_actor_match(const DocGraph*g,const Clause*c,const Tokens*q,size_t a,size_t z,int role){
    if(a>=z||!c->role[role])return false;
    if(anchor_role_match(g,c->role[role],q,a,z)){
        if(g->reading_semantic&&role==ACTOR){
            for(size_t i=0;i<g->n;i++){
                const char *other=g->v[i].role[ACTOR];
                if(other&&!same(other,c->role[role])&&anchor_role_match(g,other,q,a,z))return false;
            }
        }
        return true;
    }
    if(role==ACTOR&&c->alias&&anchor_role_match(g,c->alias,q,a,z))return true;
    char *target=slice(q,a,z);if(!target)return false;
    bool match=identity_match(g,c->role[role],target,c->tense,NULL)==IDREF_MATCH;
    if(!match&&g->reading_semantic)match=distributive_member(g,c,(unsigned)role,target);
    if(!match&&z==a+1&&pron(target)&&c->source){
        const char *last=strrchr(c->source,'\n');
        Tokens raw;tokens(last?last+1:c->source,&raw);
        match=raw.n&&!raw.limited&&eq(&raw,0,q->t[a].word);
    }
    free(target);return match;
}
static int anchor_prep_role(const Clause*c,const Tokens*q,size_t a,size_t z){
    if(eq(q,a,"to")&&recipient_verb(c->lemma))return RECIP;
    if(eq(q,a,"with")||eq(q,a,"using"))return TOOL;
    if(eq(q,a,"by"))return (c->aspect&A_PASSIVE)?ACTOR:MANNER;
    if(eq(q,a,"for")&&timephrase(q,a+1,z))return TIME;
    return adjunct(q,a,z,c->speech,(c->aspect&A_PASSIVE)!=0);
}
static bool anchor_tail_search(const DocGraph*g,const Clause*c,const Tokens*q,size_t a,size_t z,int answer,unsigned used,unsigned depth,unsigned*budget,unsigned *bound){
    if(a==z){if(bound)*bound=used;return true;}
    if(a>z||depth>5||!*budget||punct(q,a))return false;
    (*budget)--;
    int role=anchor_prep_role(c,q,a,z);
    if(role>=0&&a+1==z)return role==answer||(answer==PLACE&&(role==DEST||role==ORIGIN));
    /* Bare time words may themselves be the time operand. */
    bool preposition=role>=0&&!timeword(q->t[a].word);
    const unsigned ordinary[]={THEME,RECIP,COMP,TOPIC,PLACE,TIME,MANNER,TOOL,CAUSE,PURPOSE,DEST,ORIGIN};
    size_t from=a+(preposition?1u:0u);
    if(from>=z)return false;
    for(size_t end=from+1;end<=z;end++){
        if(end<z&&punct(q,end))break;
        for(size_t i=0;i<sizeof ordinary/sizeof *ordinary+(role==ACTOR?1u:0u);i++){
            unsigned r=i==sizeof ordinary/sizeof *ordinary?ACTOR:ordinary[i];
            if((int)r==answer||(used&(1u<<r))||(role>=0&&(int)r!=role)||!c->role[r])continue;
            if(role<0&&r!=THEME&&r!=RECIP&&r!=COMP&&r!=TOPIC&&r!=TIME&&r!=MANNER)continue;
            if(!anchor_role_match(g,c->role[r],q,a,end)&&
               (!preposition||!anchor_role_match(g,c->role[r],q,from,end))){
                if(!g->reading_semantic||!participant_role(r))continue;
                char *target=slice(q,from,end);if(!target)return false;
                bool identity=identity_match(g,c->role[r],target,c->tense,NULL)==IDREF_MATCH;
                free(target);if(!identity)continue;
            }
            if(anchor_tail_search(g,c,q,end,z,answer,used|(1u<<r),depth+1,budget,bound))return true;
        }
    }
    return false;
}
/* A spatial complement is sometimes a direct object (visit a city),
 * rather than a prepositional adjunct. Its type and governing predicate
 * jointly license a location question; a visited person does not. */
static bool spatial_object(const DocGraph*g,const Clause*c){
    if(!c->role[THEME]||(c->aspect&A_PASSIVE)||!one(c->lemma,"visit|enter|reach|cross|occupy|approach|leave|pass|exit|traverse"))return false;
    Tokens t;tokens(bare(c->role[THEME]),&t);if(!t.n||t.limited)return false;
    const char *categories[]={"location","structure","geographical area"};
    for(size_t i=0;i<sizeof categories/sizeof *categories;i++){
        LexSenses loc={0};
        if(lexicon_narrow(g->lexicon,bare(c->role[THEME]),categories[i],&loc)&&loc.n&&!loc.limited)return true;
        if(!named(c->role[THEME])&&lexicon_narrow(g->lexicon,t.t[t.n-1].word,categories[i],&loc)&&loc.n&&!loc.limited){
            LexSenses person={0};
            if(lexicon_narrow(g->lexicon,t.t[t.n-1].word,"person",&person)&&!person.n&&!person.limited)return true;
        }
    }
    return false;
}
static int anchor_answer_role(const DocGraph*g,const Clause*c,const SlotRequest*r,const Tokens*q,size_t suffix,size_t z,bool subject_gap){
    int role=subject_gap?((c->aspect&A_PASSIVE)?THEME:ACTOR):r->role;
    if(!subject_gap&&role==PLACE&&!c->role[PLACE]&&!c->role[DEST]&&!c->role[ORIGIN]&&spatial_object(g,c))role=THEME;
    if(!subject_gap&&r->person)role=(c->aspect&A_PASSIVE)?ACTOR:c->role[RECIP]&&recipient_verb(c->lemma)?RECIP:THEME;
    if(suffix<z&&in(q,z-1,"from|to|with|by")){
        if(eq(q,z-1,"by")&&(c->aspect&A_PASSIVE))role=ACTOR;
        else if(r->role==PLACE)role=eq(q,z-1,"from")?ORIGIN:DEST;
        else if(r->person&&eq(q,z-1,"to"))role=c->role[RECIP]?RECIP:DEST;
        else if(eq(q,z-1,"with"))role=TOOL;
    }
    return role;
}
/* Auxiliary inversion and subject-gap copulas use the same semantic
 * participant/operand matching as simple finite questions. An exact
 * auxiliary chain and tense/voice remain required; the source frame
 * supplies the open coordinate and every other explicit operand. */
static bool anchor_aux_gap(const Knowledge*k,const DocGraph*g,const Tokens*q,size_t z,const SlotRequest*r,Evidence*e){
    if(r->subject_gap||!in(q,r->aux,"is|are|was|were|has|have|had"))return true;
    bool ok=true;
    for(size_t split=r->aux+1;split<=z&&ok;split++){
        bool gap=split==r->aux+1;
        if(gap&&!r->count&&!in(q,0,"who|what|which"))continue;
        if(!gap&&!np(q,r->aux+1,split))continue;
        ChatBuf b={0};ok=cb_add(&b,q->t[r->aux].word);
        if(ok&&split<z){char*s=slice(q,split,z);ok=s&&cb_add(&b," ")&&cb_add(&b,s);free(s);}
        if(!ok){free(b.s);break;}
        Tokens vp;tokens(b.s,&vp);Pred p={0};
        bool parsed=!vp.limited&&predicate(k,&vp,0,vp.n,LX_BASE|LX_PAST|LX_THIRD,&p);
        free(b.s);
        if(!parsed||!p.end||p.negative||p.scope!=S_ASSERT||p.modified)continue;
        size_t suffix=split+p.end-1;if(suffix>z)continue;
        if(gap&&suffix==z&&p.end==1)continue;
        int subject=(p.aspect&A_PASSIVE)?THEME:ACTOR;
        for(size_t i=0;i<g->n&&ok;i++){
            const Clause*c=g->v+i;
            if(c->japanese||c->scope!=S_ASSERT||c->negative||c->speech||c->predicate_qualifier||opposed(g,c)||c->tense!=p.tense||c->aspect!=p.aspect||!chat_equal(c->lemma,p.lemma))continue;
            if(!gap&&!anchor_actor_match(g,c,q,r->aux+1,split,subject))continue;
            int role=gap?subject:anchor_answer_role(g,c,r,q,suffix,z,false);
            if(!gap&&role==subject)continue;
            /* A copular subject-gap must bind an explicit predicate
               nominal/attribute, not merely a time or place adjunct. */
            if(gap&&p.end==1){
                if(strcmp(p.lemma,"be")||!c->role[THEME]||!anchor_role_match(g,c->role[THEME],q,suffix,z))continue;
            }else{
                unsigned budget=128;
                if(!anchor_tail_search(g,c,q,suffix,z,role,gap?0u:1u<<subject,0,&budget,NULL))continue;
            }
            char*owned=NULL;const char*answer=slot_value(g,c,r,role,&owned);
            if(!answer){free(owned);continue;}
            if(e->n==CHAT_EVIDENCE_MAX){free(owned);evidence_free(e);return true;}
            ok=evidence_add(e,answer,"提示資料（助動詞と意味役割の合成照合）",c->source,"reading-auxiliary-role-composition-v1");
            free(owned);
        }
    }
    return ok;
}

/* A disjunctive question asks which stated alternative has support,
 * not whether a proposition containing the token "or" is true.
 * Bind the common subject and finite predicate, then independently
 * compare the two alternative operands to the same source role.
 * An absent alternative is not asserted false; competing supported
 * alternatives remain separate evidence for the central decision. */
static bool choice_role_matches(const DocGraph*g,const Clause*c,int role,const Tokens*q,size_t a,size_t z){
    if(role<0||role>=ROLE_N||!c->role[role]||a>=z)return false;
    if(anchor_role_match(g,c->role[role],q,a,z))return true;
    if(a+1<z&&anchor_prep_role(c,q,a,z)==role)
        return anchor_role_match(g,c->role[role],q,a+1,z);
    if(c->role[role]&&g->reading_semantic){
        char*target=slice(q,a,z);if(!target)return false;
        bool ok=identity_match(g,c->role[role],target,c->tense,NULL)==IDREF_MATCH;free(target);return ok;
    }
    return false;
}
/* For a property question, an explicit modifier of the exact nominal
 * is evidence too. Do not treat a modifier as a new noun identity. */
static bool anchor_nominal_attribute(const DocGraph*g,const Tokens*q,size_t z,Evidence*e){
    if(z<4||!in(q,0,"what|which")||!in(q,1,"color|colour|shape")||!in(q,2,"is|are|was|were")||!np(q,3,z))return true;
    char *target=slice(q,3,z);if(!target)return false;
    bool ok=true;
    for(size_t i=0;i<g->n&&ok;i++){
        const Clause*c=g->v+i;
        if(c->japanese||c->scope!=S_ASSERT||c->negative||c->speech||c->predicate_qualifier||c->tense!=tense(q->t[2].word)||opposed(g,c))continue;
        for(size_t j=0;j<ROLE_N&&ok;j++){
            if(!participant_role(j)||!c->role[j]||named(c->role[j]))continue;
            Tokens n;tokens(bare(c->role[j]),&n);
            if(n.limited||n.n<2)continue;
            for(size_t a=1;a<n.n&&a<=3;a++){
                char *attr=slice(&n,0,a),*head=slice(&n,a,n.n);
                if(!attr||!head){free(attr);free(head);ok=false;break;}
                if(attribute_value(q->t[1].word,attr)&&same(head,target)){
                    if(e->n==CHAT_EVIDENCE_MAX){evidence_free(e);free(attr);free(head);free(target);return true;}
                    ok=evidence_add(e,attr,"提示資料（明示された属性修飾）",c->source,"nominal-attribute-v1");
                }
                free(attr);free(head);
            }
        }
    }
    free(target);return ok;
}
static bool anchor_choice_query(const Knowledge*k,const DocGraph*g,const Tokens*q,size_t z,Evidence*e){
    if(z<5||!in(q,0,"is|are|was|were|did|does|do"))return true;
    size_t sep=z;
    for(size_t i=1;i<z;i++){
        if(q->t[i].quote||punct(q,i)||in(q,i,"not|never|neither|either|if|unless|whether|and|but|always|ever|only"))return true;
        if(eq(q,i,"or")){if(sep!=z)return true;sep=i;}
    }
    if(sep<3||sep+1>=z)return true;
    bool copula=in(q,0,"is|are|was|were"),ok=true;
    for(size_t i=0;i<g->n&&ok;i++){
        const Clause*c=g->v+i;
        if(c->japanese||c->scope!=S_ASSERT||c->negative||c->speech||c->aspect||c->predicate_qualifier||opposed(g,c)||c->tense!=tense(q->t[0].word)||!c->role[ACTOR])continue;
        for(size_t v=2;v<sep&&ok;v++){
            if(!np(q,1,v)||!anchor_actor_match(g,c,q,1,v,ACTOR))continue;
            if(copula){if(strcmp(c->lemma,"be"))continue;}
            else{bool exact=false;if(!slot_predicate(k,g,c,q->t+v,LX_BASE,&exact)||!exact)continue;}
            size_t left=v+(copula?0u:1u),right=sep+1;
            if(left>=sep||!np(q,left,sep)||!np(q,right,z))continue;
            int lp=anchor_prep_role(c,q,left,sep),rp=anchor_prep_role(c,q,right,z);
            const unsigned simple[]={THEME,RECIP,COMP,MANNER,PLACE,TIME,DEST,ORIGIN,TOOL};
            for(size_t j=0;j<sizeof simple/sizeof *simple&&ok;j++){
                unsigned role=simple[j];
                if(lp>=0&&(int)role!=lp)continue;
                if(rp>=0&&(int)role!=rp)continue;
                if(lp<0&&rp<0&&role!=THEME&&role!=RECIP&&role!=COMP&&role!=MANNER)continue;
                bool chosen[2]={choice_role_matches(g,c,(int)role,q,left,sep),choice_role_matches(g,c,(int)role,q,right,z)};
                /* A shared preposition may be omitted before the second
                 * alternative. Keep it as the role selector above. */
                for(unsigned a=0;a<2&&ok;a++)if(chosen[a]){
                    size_t begin=a?right:left,end=a?z:sep;
                    if(anchor_prep_role(c,q,begin,end)==(int)role&&begin+1<end)begin++;
                    char*answer=slice(q,begin,end);if(!answer)return false;
                    bool duplicate=false;for(size_t n=0;n<e->n;n++)if(chat_equal(e->e[n].value,answer)&&chat_equal(e->e[n].document,c->source))duplicate=true;
                    if(!duplicate){
                        if(e->n==CHAT_EVIDENCE_MAX){free(answer);evidence_free(e);return true;}
                        ok=evidence_add(e,answer,"提示資料（選択肢の同一役割照合）",c->source,"reading-alternative-role-v1");
                    }
                    free(answer);
                }
            }
        }
    }
    return ok;
}
static bool scalar_choice_query(const DocGraph*g,const Tokens*q,size_t z,Evidence*e);
bool doc_graph_anchor_query(const Knowledge*k,const DocGraph*g,const char*question,Evidence*e){
    if(!g||g->observed||!question||!chat_is_english(question))return true;
    Tokens q;tokens(question,&q);size_t z=endpunct(&q,q.n);
    if(!q.limited){if(!scalar_choice_query(g,&q,z,e))return false;if(e->n)return true;}
    if(!q.limited&&z&&aux(q.t[0].word))return anchor_choice_query(k,g,&q,z,e);
    SlotRequest req={0};if(!slot_request(&q,z,&req)){free(req.classification);return true;}
    for(size_t i=0;i<z;i++)if(q.t[i].quote||in(&q,i,"not|never|or|if|unless|might|would|could|should|may|whether|next|beforehand|afterwards|then|first|last")){free(req.classification);return true;}
    if(!req.subject_gap&&!in(&q,req.aux,"did|does|do")){
        bool result=anchor_aux_gap(k,g,&q,z,&req,e);
        if(result&&!e->n)result=anchor_nominal_attribute(g,&q,z,e);
        free(req.classification);return result;
    }
    bool ok=true;unsigned best=0;
    for(size_t i=0;i<g->n&&ok;i++){
        const Clause*c=g->v+i;if(c->japanese||c->scope!=S_ASSERT||c->negative||c->predicate_qualifier||opposed(g,c))continue;
        size_t first=req.subject_gap?req.head:req.aux+2;
        if(!req.subject_gap){
            /* Voice changes surface position, not the participant roles.
             * A simple passive with an explicit agent licenses an active
             * interrogative about that same agent and patient. */
            if(!in(&q,req.aux,"did|does|do")||(c->aspect&~A_PASSIVE)||c->tense!=tense(q.t[req.aux].word))continue;
        }else if(c->aspect&~A_PASSIVE)continue;
        if((c->aspect&A_PASSIVE)&&!c->role[ACTOR])continue;
        for(size_t v=first;v<z&&ok;v++){
            if(req.subject_gap&&v>req.head&&!req.count&&!in(&q,0,"what|which"))break;
            if(req.subject_gap&&req.count&&v==req.head)continue;
            bool exact=false,open=false;
            if(!req.subject_gap&&eq(&q,0,"what")&&eq(&q,v,"do")&&!req.classification)open=true;
            if(!open&&!slot_predicate(k,g,c,q.t+v,req.subject_gap?(LX_PAST|LX_THIRD|(req.count?LX_BASE:0)):LX_BASE,&exact))continue;
            if(req.subject_gap){
                if(c->tense==T_PAST&&!lexical_verb_known(k,q.t[v].word,LX_PAST))continue;
                if(c->tense==T_PRESENT&&!lexical_verb_known(k,q.t[v].word,LX_THIRD|LX_BASE))continue;
                if(v>req.head&&!np(&q,req.head,v))continue;
                if(v+1==z&&!req.count&&!in(&q,0,"who|what"))continue;
            }else if(!anchor_actor_match(g,c,&q,req.aux+1,v,ACTOR))continue;
            if(c->speech&&(!exact||req.subject_gap||req.role!=THEME||req.classification))continue;
            int role=anchor_answer_role(g,c,&req,&q,v+1,z,req.subject_gap);
            unsigned budget=128;
            /* The complement of the governing event is a distinct
               question coordinate. Its source may have intervening
               matrix time/place adjuncts before the infinitive. */
            bool content_gap=!req.subject_gap&&!req.classification&&!req.person&&eq(&q,0,"what")&&v+3==z&&eq(&q,v+1,"to")&&eq(&q,v+2,"do")&&
                c->complement==C_INFINITIVE&&c->role[COMP]&&infinitiveverb(c->lemma);
            if(content_gap)role=COMP;
            else if(!anchor_tail_search(g,c,&q,v+1,z,open?-1:role,req.subject_gap?0u:1u<<ACTOR,0,&budget,NULL))continue;
            SlotRequest typed=req;char *class_name=NULL;
            if(req.subject_gap&&v>req.head){class_name=slice(&q,req.head,v);if(!class_name){ok=false;break;}typed.classification=class_name;}
            char *owned=NULL;const char *answer=open?c->action:slot_value(g,c,&typed,role,&owned);
            if(content_gap&&answer&&strlen(answer)>3&&tolower((unsigned char)answer[0])=='t'&&tolower((unsigned char)answer[1])=='o'&&answer[2]==' ')answer+=3;
            if(!answer||!*answer){free(class_name);free(owned);continue;}
            unsigned score=exact?3:open?1:2;
            if(score>=best){
                if(score>best){evidence_free(e);best=score;}
                if(e->n==CHAT_EVIDENCE_MAX){evidence_free(e);free(class_name);free(owned);goto done_anchor;}
                ok=evidence_add(e,answer,"提示資料（名詞参照と役割構成の照合）",c->source,"reading-role-composition-v1");
            }
            free(class_name);free(owned);
        }
    }
done_anchor:
    free(req.classification);return ok;
}
/* Interrogative inversion with a complete auxiliary chain is a
 * proposition comparison. Aspect, modality, polarity and source roles
 * remain independent. Extra asserted adjuncts do not negate a positive
 * entailment, but a negative answer requires a fully specified match. */
bool doc_graph_aux_polar_query(const Knowledge*k,const DocGraph*g,const char*question,Evidence*e,DocAnswer*r){
    *r=(DocAnswer){0};if(!g||g->observed||!chat_is_english(question))return true;
    Tokens q;tokens(question,&q);size_t z=endpunct(&q,q.n);
    if(q.limited||z<3||!aux(q.t[0].word)||in(&q,0,"did|does|do"))return true;
    for(size_t i=1;i<z;i++)if(q.t[i].quote||in(&q,i,"or|if|unless|whether|all|every|any|none"))return true;
    bool ok=true;
    for(size_t split=2;split<=z&&ok;split++){
        if(!np(&q,1,split))continue;
        char*tail=split<z?slice(&q,split,z):NULL;ChatBuf b={0};
        ok=cb_add(&b,q.t[0].word)&&(!tail||(cb_add(&b," ")&&cb_add(&b,tail)));free(tail);
        if(!ok){free(b.s);break;}
        Tokens vp;tokens(b.s,&vp);Pred p={0};
        bool parsed=!vp.limited&&predicate(k,&vp,0,vp.n,LX_BASE|LX_PAST|LX_THIRD,&p)&&!p.modified;
        free(b.s);if(!parsed||!p.end)continue;
        size_t suffix=split+p.end-1;if(suffix>z)continue;
        /* The existing exact-polar route owns plain copular questions.
           This route adds only aspect, possession and modal predicates. */
        if(!p.aspect&&p.scope==S_ASSERT&&!strcmp(p.lemma,"be"))continue;
        const char*identity=NULL;bool ambiguous=false;
        for(size_t i=0;i<g->n;i++){
            Clause*c=g->v+i;int sr=(p.aspect&A_PASSIVE)?THEME:ACTOR;
            if(!c->role[sr]||!anchor_actor_match(g,c,&q,1,split,sr))continue;
            if(!identity)identity=c->role[sr];else if(!same(identity,c->role[sr]))ambiguous=true;
        }
        if(!identity||ambiguous)continue;
        for(size_t i=0;i<g->n&&ok;i++){
            const Clause*c=g->v+i;int sr=(p.aspect&A_PASSIVE)?THEME:ACTOR;
            if(c->japanese||c->speech||c->predicate_qualifier||c->scope!=p.scope||
               c->aspect!=p.aspect||c->tense!=p.tense||strcmp(c->lemma,p.lemma)||
               strcmp(c->modal_word,p.modal_word)||!same(c->role[sr],identity))continue;
            unsigned budget=128;
            if(!anchor_tail_search(g,c,&q,suffix,z,-1,1u<<sr,0,&budget,NULL))continue;
            if(c->negative!=p.negative){
                /* Do not equate a qualified negative proposition with
                   its unqualified counterpart. */
                bool complete=true;
                for(size_t j=0;j<ROLE_N;j++)if((int)j!=sr&&c->role[j]){
                    bool mentioned=false;
                    for(size_t a=suffix;a<z&&!mentioned;a++)for(size_t end=a+1;end<=z;end++)if(anchor_role_match(g,c->role[j],&q,a,end)){mentioned=true;break;}
                    if(!mentioned)complete=false;
                }
                if(!complete)continue;
            }
            if(opposed(g,c)){r->conflict=true;continue;}
            if(e->n==CHAT_EVIDENCE_MAX){r->blocked=true;break;}
            ok=evidence_add(e,c->negative==p.negative?"一致":"反証","提示資料（助動詞・相・法と命題の照合）",c->source,"reading-auxiliary-polar-v1")&&set_focus(r,c->role[sr]);
        }
    }
    if(r->conflict||r->blocked)evidence_free(e);
    r->handled=r->polar=e->n>0;return ok;
}
/* Recover a local proposition when global clause segmentation could not
 * select its finite predicate. The question supplies a grammatical gap
 * and a predicate constraint, not a fact. Every adopted coordinate still
 * comes from the source; all competing propositions reach the same core. */
static bool partial_scope(const Tokens*t,size_t a,size_t z){
    for(size_t i=a;i<z;i++){
        if(t->t[i].quote||in(t,i,"if|unless|whether|although|perhaps|possibly|probably|allegedly|reportedly|maybe|instead|rather|or"))return false;
    }
    return true;
}
static bool partial_nominal(const Knowledge*k,const Tokens*t,size_t a,size_t z){
    if(!np(t,a,z)||in(t,a,"then|later|finally|however|there|because|before|after|while|when|as|in|on|at|with|from|to"))return false;
    for(size_t i=a;i<z;i++){
        if(in(t,i,"and|or|but|because|while|when|after|before|that|which|who|said|told|thought|believed|wanted|tried|planned|hoped|seemed"))return false;
        if(i>a&&in(t,i,"not|never|very|too"))return false;
        if(i>a&&i+1<z&&!isupper((unsigned char)*t->t[i].a)){
            LexVerb v={0};
            if(verb(k,t,i,LX_PAST|LX_THIRD,&v)&&!nominal_word(k,t->t[i].word)){
                LexSenses adj={0};if(!lexicon_senses(k->lexicon,t->t[i].word,LEX_EN,LEX_ADJ,&adj)||!adj.n)return false;
            }
        }
    }
    return true;
}
static bool partial_predicate(const Knowledge*k,const DocGraph*g,const Tokens*q,size_t qz,const Tokens*t,size_t v,size_t z,Pred*p){
    if(predicate(k,t,v,z,LX_PAST|LX_THIRD|LX_BASE,p)&&p->scope==S_ASSERT){
        for(size_t j=0;j<qz;j++){
            Clause fake={0};strcpy(fake.lemma,p->lemma);bool exact=false;
            if(slot_predicate(k,g,&fake,q->t+j,LX_BASE|LX_PAST|LX_THIRD|LX_PART|LX_ING,&exact)&&exact)return true;
            if(aux(q->t[j].word)&&aux(t->t[v].word)&&tense(q->t[j].word)==p->tense)return true;
        }
    }
    /* The interrogative operand can disambiguate a finite inflection
       which the unconstrained morphological parser could not select. */
    if(aux(t->t[v].word))return false;
    LexVerbs src={0};
    if(!lexical_verbs(k,t->t[v].word,&src)||src.limited)return false;
    for(size_t i=0;i<src.count;i++){
        LexVerb *x=src.candidates+i;if(!x->known||!(x->forms&(LX_PAST|LX_THIRD|LX_BASE)))continue;
        for(size_t j=1;j<qz;j++){
            Clause fake={0};strcpy(fake.lemma,x->lemma);bool exact=false;
            if(!slot_predicate(k,g,&fake,q->t+j,LX_BASE|LX_PAST|LX_THIRD|LX_PART|LX_ING,&exact)||!exact)continue;
            *p=(Pred){0};strcpy(p->lemma,x->lemma);p->head=p->lexpos=v;p->end=v+1;
            p->tense=(x->forms&LX_PAST)?T_PAST:T_PRESENT;return true;
        }
    }
    return false;
}
static bool partial_frame(const Knowledge*k,const DocGraph*g,const Tokens*q,size_t qz,const Tokens*t,size_t a,size_t se,size_t v,size_t z,const char*source,Clause*c){
    *c=(Clause){0};
    if(!partial_nominal(k,t,a,se)||!partial_scope(t,a,z))return false;
    Pred p={0};if(!partial_predicate(k,g,q,qz,t,v,z,&p)||p.modified||p.end>z)return false;
    if(!aux(t->t[v].word)&&p.tense==T_PRESENT){
        LexVerbs form={0};if(!lexical_verbs(k,t->t[v].word,&form))return false;
        bool plural=lexical_nominal_plural(t->t[se-1].word)||in(t,a,"i|you|we|they");
        LexVerb selected={0};if(!lexical_select(&form,plural?LX_BASE:LX_THIRD,p.lemma,&selected))return false;
    }
    if(speechverb(p.lemma))return false;
    strcpy(c->lemma,p.lemma);c->tense=p.tense;c->aspect=p.aspect;c->negative=p.negative;
    c->projection=true;
    unsigned sr=(p.aspect&A_PASSIVE)?THEME:ACTOR;
    c->role[sr]=slice(t,a,se);if(!c->role[sr])goto miss;
    if(se<v){
        for(size_t i=se;i<v;i++)if(in(t,i,"not|never"))c->negative=true;
        if(!(v==se+1&&in(t,se,"not|never"))&&!put(c,MANNER,t,se,v))goto miss;
    }
    size_t embedded=z;
    if(!roles(k,t,p.end,z,c,&embedded))goto miss;
    for(size_t i=p.end;i<embedded;i++)if(in(t,i,"that|which|who|while|although|if|unless|whether"))goto miss;
    c->source=chat_dup(source);c->action=slice(t,v,z);
    if(!c->source||!c->action)goto miss;
    return true;
miss:
    clause_free(c);return false;
}
static bool partial_actor_bound(const DocGraph*g,const Tokens*q,size_t qz,const Clause*c){
    SlotRequest r={0};bool slot=slot_request(q,qz,&r);
    size_t auxpos=slot?r.aux:0;
    if(slot&&r.subject_gap){free(r.classification);return true;}
    if(!slot&&!aux(q->t[0].word)){free(r.classification);return false;}
    if(auxpos>=qz||!aux(q->t[auxpos].word)){free(r.classification);return false;}
    const char*actor=c->role[(c->aspect&A_PASSIVE)?THEME:ACTOR];
    bool gap=slot&&in(q,0,"who|what|which")&&in(q,auxpos,"is|are|was|were|has|have|had");
    bool match=gap;
    for(size_t i=auxpos+2;i<=qz&&!match;i++)match=anchor_role_match(g,actor,q,auxpos+1,i);
    free(r.classification);return match;
}
static bool partial_add(DocGraph*g,Clause*c){
    for(size_t i=0;i<g->n;i++){
        Clause*x=g->v+i;
        if(!chat_equal(x->lemma,c->lemma)||x->tense!=c->tense||x->aspect!=c->aspect||x->scope!=c->scope||x->negative!=c->negative||!chat_equal(x->source,c->source))continue;
        bool same_roles=true;
        for(size_t j=0;j<ROLE_N;j++)if((x->role[j]||c->role[j])&&!same(x->role[j],c->role[j]))same_roles=false;
        if(same_roles){clause_free(c);return true;}
    }
    return append(g,c);
}
bool doc_graph_partial_query(const Knowledge*k,const DocGraph*original,const char*body,const char*question,Evidence*e,DocAnswer*r){
    *r=(DocAnswer){0};if(!original||original->observed||!body||!question||!chat_is_english(question))return true;
    Tokens q;tokens(question,&q);size_t qz=endpunct(&q,q.n);
    if(q.limited||qz<3||(!in(&q,0,"who|what|which|where|when|why|how")&&!aux(q.t[0].word)))return true;
    if(!partial_scope(&q,0,qz))return true;
    DocGraph g=*original;g.v=NULL;g.cap=g.n=0;
    /* Original identities retain their original frame indices. */
    if(original->n){
        g.v=malloc(original->n*sizeof(*g.v));if(!g.v)return false;
        memcpy(g.v,original->v,original->n*sizeof(*g.v));g.n=g.cap=original->n;
    }
    g.cursor=(DocCursor){0};g.bridge=false;
    char**parts=calloc(CHAT_DOCUMENT_SEGMENTS,sizeof(*parts));if(!parts){free(g.v);return false;}
    size_t n=lang_sentences(body,parts,CHAT_DOCUMENT_SEGMENTS);bool ok=true;
    for(size_t j=0;j<n&&ok&&g.n<DG_FRAMES;j++){
        Tokens t;tokens(parts[j],&t);size_t z=endpunct(&t,t.n);
        if(t.limited||z<2||eq(&t,t.n-1,"?")||!partial_scope(&t,0,z))continue;
        for(size_t a=0;a+1<z&&ok;a++){
            /* A sentence boundary, independent semicolon or an explicit
               fronted adjunct licenses a matrix subject. No free search
               for a nearby name inside an object or reported content. */
            if(a&&!(eq(&t,a-1,";")||
               (eq(&t,a-1,",")&&(in(&t,0,"in|on|at|during|after|before|later|finally|then|however|meanwhile|yesterday|today|tomorrow")||timephrase(&t,0,a-1)))||
               (a==1&&in(&t,0,"then|later|finally|subsequently|meanwhile|afterwards"))||
               (a>=2&&eq(&t,a-2,",")&&in(&t,a-1,"and|but|yet"))))continue;
            size_t limit=z;
            for(size_t i=a+1;i<z;i++)if(eq(&t,i,";")||(eq(&t,i,",")&&in(&t,i+1,"and|but|yet"))){limit=i;break;}
            for(size_t v=a+1;v<limit&&v<=a+24&&ok;v++){
                size_t se=v;while(se>a+1&&adverb(t.t[se-1].word))se--;
                Clause c={0};
                if(!partial_frame(k,original,&q,qz,&t,a,se,v,limit,parts[j],&c))continue;
                if(partial_actor_bound(original,&q,qz,&c))ok=partial_add(&g,&c);
                clause_free(&c);
            }
        }
    }
    for(size_t j=0;j<n;j++)free(parts[j]);
    free(parts);
    if(ok&&g.n>original->n){
        ok=query_run(k,&g,question,e,r,NULL,NULL);
        if(ok&&!e->n&&!r->conflict&&!r->blocked){free(r->focus);*r=(DocAnswer){0};ok=source_slot_search(k,&g,question,e,r);}
        if(ok&&!e->n&&!r->conflict&&!r->blocked){free(r->focus);*r=(DocAnswer){0};ok=source_aux_slot_search(k,&g,question,e,r);}
        if(ok&&!e->n&&!r->conflict&&!r->blocked){free(r->focus);*r=(DocAnswer){0};ok=doc_graph_anchor_query(k,&g,question,e);}
        if(ok&&!e->n&&!r->conflict&&!r->blocked){free(r->focus);*r=(DocAnswer){0};ok=source_polar_search(k,&g,question,e,r);}
    }
    /* A transient local frame is not a persistent accepted cursor. */
    r->cursor=(DocCursor){0};
    for(size_t j=original->n;j<g.n;j++)clause_free(&g.v[j]);
    free(g.v);
    if(r->conflict||r->blocked)evidence_free(e);
    return ok;
}
/* Auxiliary-aware extraction. Treat the surface subject of a passive
 * as the theme, independently of the requested role. Retain aspect and
 * tense rather than replacing a perfect or ongoing event by a completed
 * simple event. Both inverted and subject-gap questions use the same
 * observed role coordinates. */
bool doc_graph_auxiliary_roles(const Knowledge*k,const DocGraph*g,const char*question,Evidence*out){
    if(!g||g->observed||!question||!chat_is_english(question))return true;
    Tokens q;tokens(question,&q);size_t z=endpunct(&q,q.n);
    SlotRequest req={0};
    if(!slot_request(&q,z,&req)||req.subject_gap||req.aux>=z){free(req.classification);return true;}
    unsigned tense_req=tense(q.t[req.aux].word),aspect=0,form=0;
    if(in(&q,req.aux,"has|have|had")){aspect=A_PERFECT;form=LX_PART;}
    else if(!in(&q,req.aux,"is|are|was|were")){free(req.classification);return true;}
    for(size_t i=0;i<z;i++)if(q.t[i].quote||in(&q,i,"not|never|or|if|unless|might|would|could|should|may|whether|next|beforehand|afterwards|then|first|last")){
        free(req.classification);return true;
    }
    DocGraph view=*g;view.reading_semantic=true;const DocGraph *vg=&view;
    bool ok=true;unsigned best=0;
    for(size_t i=0;i<g->n&&ok;i++){
        const Clause*c=&g->v[i];
        if(c->japanese||c->scope!=S_ASSERT||c->negative||c->predicate_qualifier||opposed(g,c)||c->tense!=tense_req)continue;
        unsigned vform=form;
        if(aspect){if(c->aspect!=aspect)continue;}
        else if(c->aspect==A_PROGRESS)vform=LX_ING;
        else if(c->aspect==A_PASSIVE)vform=LX_PART;
        else continue;
        unsigned subject=(c->aspect&A_PASSIVE)?THEME:ACTOR;
        for(size_t v=req.aux+1;v<z&&ok;v++){
            bool subject_gap=v==req.aux+1;
            if(subject_gap&&!in(&q,0,"who|what|which"))continue;
            if(subject_gap&&!c->role[subject])continue;
            bool exact=false;if(!slot_predicate(k,vg,c,q.t+v,vform,&exact))continue;
            if(!subject_gap&&!anchor_actor_match(vg,c,&q,req.aux+1,v,(int)subject))continue;
            int role=anchor_answer_role(g,c,&req,&q,v+1,z,subject_gap);
            if(role==(int)subject&&!subject_gap)continue;
            if(req.person&&role==DEST)continue;
            if(c->speech&&(!exact||subject_gap||req.role!=THEME||req.classification))continue;
            unsigned budget=128;
            if(!anchor_tail_search(vg,c,&q,v+1,z,role,subject_gap?0u:1u<<subject,0,&budget,NULL))continue;
            char *owned=NULL;const char *answer=slot_value(vg,c,&req,role,&owned);
            if(answer&&*answer){
                unsigned score=exact?2u:1u;
                if(score>=best){
                    if(score>best){evidence_free(out);best=score;}
                    if(out->n==CHAT_EVIDENCE_MAX){evidence_free(out);free(owned);goto done_auxiliary;}
                    ok=evidence_add(out,answer,"提示資料（時制・相・態を保持した役割照合）",c->source,"reading-auxiliary-roles-v1");
                }
            }
            free(owned);
        }
    }
done_auxiliary:
    free(req.classification);return ok;
}
/* A relative defining description is an interrogative constraint over
 * the source event, not a new event. Preserve its class and role. */
bool doc_graph_relative_question(const Knowledge*k,const DocGraph*g,const char*question,Evidence*out){
    if(!g||g->observed||!question)return true;
    Tokens q;tokens(question,&q);size_t z=endpunct(&q,q.n);
    if(q.limited||z<6||!in(&q,0,"who|what|which")||!in(&q,1,"is|are|was|were"))return true;
    size_t a=2;if(in(&q,a,"the|a|an"))a++;
    bool name=a+2<z&&eq(&q,a,"name")&&eq(&q,a+1,"of");
    if(name){a+=2;if(in(&q,a,"the|a|an"))a++;}
    size_t rel=a+1;while(rel<z&&!in(&q,rel,"who|that|which"))rel++;
    if(rel+1>=z||!np(&q,a,rel))return true;
    for(size_t i=a;i<z;i++)if(q.t[i].quote||in(&q,i,"not|never|or|if|unless|other|another|only|first|last"))return true;
    char *category=slice(&q,a,rel);if(!category)return false;
    bool person=eq(&q,0,"who")||name||one(category,"person|man|woman|people");
    ChatBuf b={0};bool ok=cb_add(&b,person?"Who ":"What ");
    if(ok&&!person)ok=cb_add(&b,category)&&cb_add(&b," ");
    if(ok)ok=cb_addn(&b,q.t[rel+1].a,(size_t)(q.t[z-1].z-q.t[rel+1].a))&&cb_add(&b,"?");
    Evidence local={0};DocAnswer da={0};
    if(ok)ok=doc_graph_query(k,g,b.s,&local,&da);
    if(ok&&!local.n&&!da.blocked&&!da.conflict)ok=doc_graph_semantic_roles(k,g,b.s,&local);
    if(ok&&!local.n&&!da.blocked&&!da.conflict)ok=doc_graph_auxiliary_roles(k,g,b.s,&local);
    for(size_t i=0;i<local.n&&ok&&!da.blocked&&!da.conflict;i++){
        const MdDecisionEvidence *e=&local.e[i];
        if(name&&!named(e->value))continue;
        if(person&&!possible_person(g,e->value))continue;
        /* A generic person descriptor adds no restriction beyond WHO.
         * More specific classes still require the source's own identity
         * or lexical classification. */
        if(person&&!one(category,"person|people")&&!class_matches(g,e->value,category,NULL))continue;
        ok=evidence_add(out,e->value,e->origin,e->document,e->version);
    }
    free(da.focus);evidence_free(&local);free(b.s);free(category);return ok;
}
/* A question about what happened requests an event, not an occurrence
 * of the verb "happen" in the document. Match the explicitly named
 * affected participant or location against observed propositions.
 * Prefer no guessed event over multiple competing events. */
bool doc_graph_open_event(const Knowledge*k,const DocGraph*g,const char*question,Evidence*out){
    (void)k;
    if(!g||g->observed||!question)return true;
    Tokens q;tokens(question,&q);size_t z=endpunct(&q,q.n);
    if(q.limited||z<4||!eq(&q,0,"what"))return true;
    size_t at=0;unsigned time=T_ANY;
    if(eq(&q,1,"happened")){at=2;time=T_PAST;}
    else if(in(&q,1,"happens|happen")){at=2;time=T_PRESENT;}
    else if(in(&q,1,"did|does|do")&&eq(&q,2,"happen")){at=3;time=tense(q.t[1].word);}
    if(!at||at+1>=z||!in(&q,at,"to|at|in|on"))return true;
    bool place=!eq(&q,at,"to");size_t start=at+1;
    if(!np(&q,start,z))return true;
    for(size_t j=start;j<z;j++)if(q.t[j].quote||in(&q,j,"and|or|not|never|if|then|first|last"))return true;
    DocGraph view=*g;view.reading_semantic=true;
    const Clause *winner=NULL;bool affected=false;
    for(size_t i=0;i<g->n;i++){
        const Clause*c=&g->v[i];
        if(c->japanese||c->scope!=S_ASSERT||c->negative||c->speech||c->tense!=time||opposed(g,c)||c->predicate_qualifier||!strcmp(c->lemma,"be"))continue;
        bool actor=false,theme=false,match=false;
        if(place){
            match=anchor_role_match(&view,c->role[PLACE],&q,start,z)||anchor_role_match(&view,c->role[DEST],&q,start,z);
        }else{
            actor=anchor_actor_match(&view,c,&q,start,z,ACTOR);
            theme=anchor_actor_match(&view,c,&q,start,z,THEME);
            match=actor||theme;
        }
        if(!match)continue;
        if(winner&&!same_fact(g,winner,c))return true;
        winner=c;affected=theme&&!actor;
    }
    if(!winner)return true;
    /* Passive and intransitive events can be described by their explicit
       action. A distinct agent and patient require the original clause. */
    const char *value=(!place&&(!affected||(winner->aspect&A_PASSIVE)))?winner->action:winner->source;
    if(!value||!*value)return true;
    return evidence_add(out,value,"提示資料（明示された事象の抽出）",winner->source,"reading-open-event-v1");
}
/* 名詞で表現された関係を、所有者・関係名・値として観測する。
 * 所有格と of の表記差、同格、明示的なコピュラを同じ座標に
 * 射影する。関係名自体を固定の属性一覧に限定しない。 */
typedef struct {char *owner,*relation;} NominalRelation;
static void nominal_relation_free(NominalRelation*r){free(r->owner);free(r->relation);*r=(NominalRelation){0};}
static bool nominal_relation(const char*s,NominalRelation*r){
    *r=(NominalRelation){0};if(!s)return false;
    Tokens t;tokens(bare(s),&t);if(t.limited||t.n<2||t.n>24)return false;
    size_t split=SIZE_MAX;bool possessive=false;
    for(size_t i=0;i<t.n;i++){
        if(t.t[i].quote||punct(&t,i)||in(&t,i,"not|no|former|fake|alleged|other|another|or|and|who|which|that"))return false;
        size_t n=strlen(t.t[i].word);
        bool pos=n>2&&t.t[i].word[n-2]=='\''&&t.t[i].word[n-1]=='s';
        if(pos||eq(&t,i,"of")){
            if(split!=SIZE_MAX)return false;
            split=i;possessive=pos;
        }
    }
    if(split==SIZE_MAX||split+1==t.n||(!possessive&&split==0))return false;
    if(possessive){
        r->owner=chat_slice(t.t[0].a,(size_t)(t.t[split].z-t.t[0].a)-2);
        r->relation=slice(&t,split+1,t.n);
    }else{
        r->owner=slice(&t,split+1,t.n);
        r->relation=slice(&t,0,split);
    }
    if(!r->owner||!r->relation||!*r->owner||!*r->relation||pron(r->owner)||object_pronoun(r->owner)){
        nominal_relation_free(r);return false;
    }
    return true;
}
/* Shared nominal coordinate parser. A curly possessive marker is only
 * a surface spelling of the existing ASCII marker; neither operand is
 * rewritten. Ambiguous nested OF/possessive boundaries remain unresolved. */
bool hm_nominal_split(const char*s,char**owner,char**property){
    if(!owner||!property)return false;
    *owner=*property=NULL;NominalRelation r={0};
    if(!nominal_relation(s,&r)){
        const char*p=s?strstr(s,"’s "):NULL;
        if(!p||strstr(p+strlen("’s "),"’s "))return false;
        ChatBuf b={0};bool ok=cb_addn(&b,s,(size_t)(p-s))&&cb_add(&b,"'s ")&&cb_add(&b,p+strlen("’s "));
        bool parsed=ok&&nominal_relation(b.s,&r);
        free(b.s);if(!parsed)return false;
    }
    /* bare() removes the leading determiner of an OF-description, which
       is appropriate for relation labels. In a possessive phrase that
       same determiner belongs to the owner and must not disappear. */
    const char*p=s?strstr(s,"'s "):NULL;if(!p&&s)p=strstr(s,"’s ");
    if(p&&bare(s)!=s){
        char*raw=chat_slice(s,(size_t)(p-s));
        if(!raw){nominal_relation_free(&r);return false;}
        free(r.owner);r.owner=raw;
    }
    *owner=r.owner;*property=r.relation;return true;
}
static bool relation_label_same(const DocGraph*g,const char*a,const char*b){
    return same(a,b)||lexicon_equivalent(g->lexicon,bare(a),bare(b),LEX_EN,LEX_NOUN);
}
static bool relation_binding(const DocGraph*g,const NominalRelation*request,const char*value_query,bool owner_gap,bool person,const char*description,const char*value,const Clause*c,Evidence*out){
    if(!description||!value||pron(value)||object_pronoun(value))return true;
    NominalRelation rel={0};if(!nominal_relation(description,&rel))return true;
    bool match=relation_label_same(g,request->relation,rel.relation);
    if(match&&owner_gap)match=identity_match(g,value,value_query,c->tense,NULL)==IDREF_MATCH;
    if(match&&!owner_gap)match=identity_match(g,rel.owner,request->owner,c->tense,NULL)==IDREF_MATCH;
    const char*answer=owner_gap?rel.owner:value;
    if(match&&person&&!possible_person(g,answer))match=false;
    bool ok=!match||(out->n<CHAT_EVIDENCE_MAX&&evidence_add(out,bare(answer),"提示資料（名詞関係の所有者・関係名・値）",c->source,"reading-nominal-relation-v1"));
    nominal_relation_free(&rel);return ok;
}
typedef struct {NominalRelation rel;char*value,*desc;unsigned time;bool owner_gap,person;} NominalQuestion;
static void nominal_question_free(NominalQuestion*q){
    nominal_relation_free(&q->rel);free(q->value);free(q->desc);*q=(NominalQuestion){0};
}
/* Shared parsing for the legacy retrieval route and the independent
 * meaning request coordinates. No answer observation is made here. */
static bool nominal_question_parse(const char*question,NominalQuestion*out){
    *out=(NominalQuestion){0};
    Tokens q;tokens(question,&q);size_t z=endpunct(&q,q.n);
    if(q.limited||z<3)return false;
    bool owner_gap=eq(&q,0,"whose"),person=eq(&q,0,"who")||eq(&q,0,"who's");
    if(!owner_gap&&!person&&!in(&q,0,"what|what's"))return false;
    size_t aux=1,begin=2;bool contraction=in(&q,0,"what's|who's");
    if(owner_gap){while(aux<z&&!in(&q,aux,"is|was|are|were"))aux++;if(aux==z||aux<2||aux+1>=z)return false;}
    else if(contraction){aux=0;begin=1;}
    else if(!in(&q,aux,"is|was|are|were"))return false;
    out->owner_gap=owner_gap;out->person=person;out->time=contraction?T_PRESENT:tense(q.t[aux].word);
    if(owner_gap){
        out->rel.relation=slice(&q,1,aux);out->value=slice(&q,aux+1,z);
        if(!out->rel.relation||!out->value){nominal_question_free(out);return false;}
    }else{
        out->desc=slice(&q,begin,z);
        if(!out->desc||!nominal_relation(out->desc,&out->rel)){nominal_question_free(out);return false;}
    }
    return true;
}
bool hm_nominal_surface_request(const Knowledge*k,const char*question,HmRequests*out){
    if(!k||!question||!out)return false;
    NominalQuestion q={0};
    if(!nominal_question_parse(question,&q))return true;
    Tokens t;tokens(question,&t);size_t z=endpunct(&t,t.n);bool safe=!t.limited,negative=false;
    /* The legacy nominal query grammar does not classify arbitrary scope
       markers inside its operand. Do not lift such a phrase to ASSERT. */
    for(size_t j=0;j<z;j++)if(t.t[j].quote||punct(&t,j)||
        in(&t,j,"if|unless|whether|although|while|probably|possibly|perhaps|allegedly|reportedly|could|would|might|must|should|never|or|and"))safe=false;
    const char*value=q.value;size_t negatives=0;
    if(value&&strlen(value)>4&&tolower((unsigned char)value[0])=='n'&&
       tolower((unsigned char)value[1])=='o'&&tolower((unsigned char)value[2])=='t'&&value[3]==' '){
        negative=true;value+=4;
    }
    for(size_t j=0;j<z;j++)if(eq(&t,j,"not"))negatives++;
    if(negatives!=(negative?1u:0u))safe=false;
    char*owner=NULL,*label=NULL;
    if(!q.owner_gap&&safe&&!hm_nominal_split(q.desc,&owner,&label))safe=false;
    if(safe&&owner&&(bare(owner)!=owner&&!definite(owner)))safe=false;
    if(!safe){free(owner);free(label);nominal_question_free(&q);return true;}
    HmRequest request={0};request.frame.source=(char*)question;request.frame.relation=HM_PROPERTY;
    request.frame.predicate=(char*)kb_alias(k,"relation",q.owner_gap?q.rel.relation:label);
    request.frame.tense=q.time==T_PAST?HM_PAST:HM_PRESENT;
    request.frame.scope=HM_ASSERT;request.frame.negative=negative;request.frame.projection=true;
    request.frame.role[HM_SUBJECT]=owner;request.frame.role[HM_OBJECT]=(char*)value;
    request.frame.parent[0]=request.frame.parent[1]=SIZE_MAX;
    request.ask=q.owner_gap?HM_SUBJECT:HM_OBJECT;request.person=q.person;
    bool ok=hm_request_add(out,&request);
    free(owner);free(label);nominal_question_free(&q);return ok;
}
bool doc_graph_nominal_relation_query(const DocGraph*g,const char*question,Evidence*out){
    if(!g||g->observed)return true;
    NominalQuestion q={0};if(!nominal_question_parse(question,&q))return true;
    const bool owner_gap=q.owner_gap,person=q.person;unsigned time=q.time;
    bool ok=true,negative=false;
    for(size_t i=0;i<g->n&&ok;i++){
        const Clause*c=&g->v[i];
        if(c->japanese||c->scope!=S_ASSERT||c->speech||c->aspect||c->tense!=time||c->predicate_qualifier)continue;
        Evidence local={0};
        if(c->alias&&c->role[ACTOR])ok=relation_binding(g,&q.rel,q.value,owner_gap,person,c->alias,c->role[ACTOR],c,&local);
        if(ok&&!strcmp(c->lemma,"be")&&c->role[ACTOR]&&c->role[THEME]&&!c->role[PLACE]&&!c->role[COMP]&&!c->role[PURPOSE]){
            ok=relation_binding(g,&q.rel,q.value,owner_gap,person,c->role[ACTOR],c->role[THEME],c,&local);
            if(ok)ok=relation_binding(g,&q.rel,q.value,owner_gap,person,c->role[THEME],c->role[ACTOR],c,&local);
        }
        if(local.n&&(c->negative||opposed(g,c)))negative=true;
        else for(size_t j=0;j<local.n&&ok;j++){
            const MdDecisionEvidence *e=&local.e[j];
            if(out->n==CHAT_EVIDENCE_MAX){negative=true;break;}
            ok=evidence_add(out,e->value,e->origin,e->document,e->version);
        }
        evidence_free(&local);
    }
    if(negative)evidence_free(out);
    nominal_question_free(&q);return ok;
}
bool doc_graph_semantic_roles(const Knowledge*k,const DocGraph*g,const char*question,Evidence*e){
    if(!g||g->observed)return true;
    DocGraph view=*g;view.reading_semantic=true;
    return doc_graph_anchor_query(k,&view,question,e);
}
/* 肯否質問も抽出質問と同じ役割束縛で照合する。
 * 肯定の具体的事象は要求された部分命題を支持するが、否定は
 * 追加条件のない同じ事象を限定した場合だけ反証として使う。 */
typedef struct {unsigned kind,unit;unsigned long value;} ExactScalar;
static bool scalar_integer(const char *s,unsigned long *value){
    if(!s||!*s)return false;
    if(strspn(s,"0123456789")==strlen(s)){
        unsigned long n=0;for(const char*p=s;*p;p++){if(n>1000000ul)return false;n=n*10ul+(unsigned long)(*p-'0');}
        *value=n;return true;
    }
    static const char*const words[]={"zero","one","two","three","four","five","six","seven","eight","nine","ten","eleven","twelve","thirteen","fourteen","fifteen","sixteen","seventeen","eighteen","nineteen","twenty"};
    for(size_t i=0;i<sizeof words/sizeof *words;i++)if(chat_equal(s,words[i])){*value=(unsigned long)i;return true;}
    return false;
}
static bool scalar_property(const Tokens*t,size_t a,size_t z,ExactScalar*r){
    *r=(ExactScalar){0};if(z-a!=3||!scalar_integer(t->t[a].word,&r->value))return false;
    if(in(t,a+2,"old")&&in(t,a+1,"year|years|month|months|day|days")){
        r->kind=1;r->unit=in(t,a+1,"year|years")?1u:in(t,a+1,"month|months")?2u:3u;return true;
    }
    if(!in(t,a+2,"tall|high|wide|long|deep"))return false;
    r->kind=in(t,a+2,"tall|high")?2u:eq(t,a+2,"wide")?3u:eq(t,a+2,"long")?4u:5u;
    r->unit=in(t,a+1,"mm|millimeter|millimeters")?1u:in(t,a+1,"cm|centimeter|centimeters")?2u:in(t,a+1,"m|meter|meters")?3u:
        in(t,a+1,"km|kilometer|kilometers")?4u:in(t,a+1,"inch|inches")?5u:in(t,a+1,"foot|feet")?6u:in(t,a+1,"yard|yards")?7u:in(t,a+1,"mile|miles")?8u:0u;
    return r->unit!=0;
}
/* Comparison is an operation over two separately established coordinates,
 * not a guess based on proximity. Both source statements must share
 * the requested attribute, tense and measurement unit. */
static unsigned comparative_kind(const Tokens*q,size_t i,bool*greater){
    *greater=true;
    if(in(q,i,"older|younger")){*greater=eq(q,i,"older");return 1;}
    if(in(q,i,"taller|higher|shorter|lower")){*greater=in(q,i,"taller|higher");return 2;}
    if(in(q,i,"wider|narrower")){*greater=eq(q,i,"wider");return 3;}
    if(eq(q,i,"longer"))return 4;
    if(in(q,i,"deeper|shallower")){*greater=eq(q,i,"deeper");return 5;}
    return 0;
}
typedef struct {const Clause*c;ExactScalar scalar;bool ambiguous;} ScalarBinding;
static void scalar_bind(const DocGraph*g,const Tokens*q,size_t a,size_t z,unsigned time,unsigned kind,bool short_axis,ScalarBinding*r){
    *r=(ScalarBinding){0};if(a>=z||!np(q,a,z))return;
    for(size_t i=0;i<g->n;i++){
        const Clause*c=g->v+i;
        if(c->japanese||c->scope!=S_ASSERT||c->speech||c->aspect||c->predicate_qualifier||strcmp(c->lemma,"be")||
           c->tense!=time||!c->role[ACTOR]||!c->role[THEME]||!anchor_actor_match(g,c,q,a,z,ACTOR))continue;
        bool qualified=false;for(size_t j=0;j<ROLE_N;j++)if(j!=ACTOR&&j!=THEME&&c->role[j])qualified=true;
        Tokens v;tokens(c->role[THEME],&v);ExactScalar actual={0};
        if(!scalar_property(&v,0,v.n,&actual)||(actual.kind!=kind&&!(short_axis&&actual.kind==4)))continue;
        if(qualified||c->negative||opposed(g,c)||(r->c&&(!same(r->c->role[ACTOR],c->role[ACTOR])||
           r->scalar.kind!=actual.kind||r->scalar.unit!=actual.unit||r->scalar.value!=actual.value))){r->ambiguous=true;continue;}
        r->c=c;r->scalar.kind=actual.kind;r->scalar.unit=actual.unit;r->scalar.value=actual.value;
    }
}
static bool scalar_compare_pair(const DocGraph*g,const Tokens*q,size_t a,size_t az,size_t b,size_t bz,unsigned time,size_t comp,bool polar,Evidence*e){
    bool greater=false;unsigned kind=comparative_kind(q,comp,&greater);if(!kind)return true;
    bool shorter=eq(q,comp,"shorter");
    ScalarBinding x={0},y={0};scalar_bind(g,q,a,az,time,kind,shorter,&x);scalar_bind(g,q,b,bz,time,kind,shorter,&y);
    if(!x.c||!y.c||x.ambiguous||y.ambiguous||x.scalar.kind!=y.scalar.kind||x.scalar.unit!=y.scalar.unit||same(x.c->role[ACTOR],y.c->role[ACTOR]))return true;
    bool wins=greater?x.scalar.value>y.scalar.value:x.scalar.value<y.scalar.value;
    if(!polar&&x.scalar.value==y.scalar.value)return true;
    const char*answer=polar?(wins?"一致":"反証"):bare(wins?x.c->role[ACTOR]:y.c->role[ACTOR]);
    ChatBuf proof={0};bool ok=cb_fmt(&proof,"%s\n%s",x.c->source,y.c->source)&&evidence_add(e,answer,"提示資料（独立した数量属性の比較）",proof.s,"scalar-comparison-v1");
    free(proof.s);return ok;
}
static bool scalar_choice_query(const DocGraph*g,const Tokens*q,size_t z,Evidence*e){
    if(z<6||!in(q,0,"who|which|what")||!in(q,1,"is|are|was|were"))return true;
    bool gt=false;if(!comparative_kind(q,2,&gt))return true;
    size_t a=3;if(eq(q,a,","))a++;
    size_t sep=a;while(sep<z&&!eq(q,sep,"or"))sep++;
    if(sep==a||sep+1>=z)return true;
    return scalar_compare_pair(g,q,a,sep,sep+1,z,tense(q->t[1].word),2,false,e);
}
static bool scalar_comparison_polar(const DocGraph*g,const Tokens*q,size_t z,Evidence*e){
    if(z<5||!in(q,0,"is|are|was|were"))return true;
    for(size_t i=2;i+2<z;i++){bool gt=false;if(comparative_kind(q,i,&gt)&&eq(q,i+1,"than"))
        return scalar_compare_pair(g,q,1,i,i+2,z,tense(q->t[0].word),i,true,e);}
    return true;
}
static bool closed_scalar_polar(const DocGraph*g,const Tokens*q,size_t z,Evidence*e){
    if(z<5||!in(q,0,"is|are|was|were"))return true;
    ExactScalar asked={0};if(!scalar_property(q,z-3,z,&asked)||!np(q,1,z-3))return true;
    bool ok=true,conflicted=false;const char*actor=NULL;unsigned long observed=0;bool found=false;
    for(size_t i=0;i<g->n&&ok;i++){
        const Clause*c=g->v+i;
        if(c->japanese||c->scope!=S_ASSERT||c->speech||c->aspect||c->negative||c->predicate_qualifier||strcmp(c->lemma,"be")||
            c->tense!=tense(q->t[0].word)||!c->role[ACTOR]||!c->role[THEME]||!anchor_actor_match(g,c,q,1,z-3,ACTOR))continue;
        /* Reject extra temporal or spatial modifiers: a bare question
           supplies no scope for choosing one of several measurements. */
        bool qualified=false;for(size_t j=0;j<ROLE_N;j++)if(j!=ACTOR&&j!=THEME&&c->role[j])qualified=true;
        if(qualified)continue;
        Tokens v;tokens(c->role[THEME],&v);ExactScalar actual={0};
        if(!scalar_property(&v,0,v.n,&actual)||actual.kind!=asked.kind||actual.unit!=asked.unit)continue;
        if(opposed(g,c)||(found&&(!same(actor,c->role[ACTOR])||observed!=actual.value))){conflicted=true;continue;}
        actor=c->role[ACTOR];observed=actual.value;found=true;
        if(e->n==CHAT_EVIDENCE_MAX){conflicted=true;break;}
        ok=evidence_add(e,actual.value==asked.value?"一致":"反証","提示資料（同一の明示された数量属性）",c->source,"closed-scalar-polar-v1");
    }
    if(conflicted)evidence_free(e);
    return ok;
}
bool doc_graph_role_polar(const Knowledge *k,const DocGraph *g,const char *question,Evidence *e){
    if(!g||g->observed)return true;
    Tokens q;tokens(question,&q);size_t z=endpunct(&q,q.n);
    bool copula=in(&q,0,"is|are|was|were");
    if(q.limited||z<3||(!copula&&!in(&q,0,"did|does|do")))return true;
    for(size_t i=1;i<z;i++)if(q.t[i].quote||in(&q,i,"never|or|if|unless|whether|all|every|any|none|only|always|ever"))return true;
    const char *actor=NULL;bool ambiguous=false,ok=true;
    for(size_t v=2;v<z&&ok;v++){
        bool neg=eq(&q,v-1,"not");size_t end=neg?v-1:v;
        if(end<=1)continue;
        bool valid=true;
        for(size_t j=1;j<z;j++)if(eq(&q,j,"not")&&(!neg||j!=v-1))valid=false;
        if(!valid)continue;
        const char *unique=NULL;bool competing=false;
        for(size_t i=0;i<g->n;i++){
            const Clause *c=g->v+i;
            if(c->scope!=S_ASSERT||!c->role[ACTOR]||pron(c->role[ACTOR])||!anchor_actor_match(g,c,&q,1,end,ACTOR))continue;
            if(unique&&!same(unique,c->role[ACTOR]))competing=true;
            else unique=c->role[ACTOR];
        }
        if(!unique||competing)continue;
        for(size_t i=0;i<g->n&&ok;i++){
            const Clause*c=g->v+i;
            if(c->japanese||c->scope!=S_ASSERT||c->speech||c->aspect||c->predicate_qualifier||
               c->tense!=tense(q.t[0].word)||!c->role[ACTOR]||pron(c->role[ACTOR])||!anchor_actor_match(g,c,&q,1,end,ACTOR))continue;
            if(copula){if(strcmp(c->lemma,"be"))continue;}
            else{
                bool exact=false;
                if(!slot_predicate(k,g,c,q.t+v,LX_BASE,&exact))continue;
                if(!exact){
                    LexVerbs verbs={0};bool synonymous=false;
                    if(lexical_verbs(k,q.t[v].word,&verbs)&&!verbs.limited)
                        for(size_t j=0;j<verbs.count;j++)if((verbs.candidates[j].forms&LX_BASE)&&
                            lexicon_equivalent(g->lexicon,verbs.candidates[j].lemma,c->lemma,LEX_EN,LEX_VERB))synonymous=true;
                    if(!synonymous)continue;
                }
            }
            unsigned used=1u<<ACTOR,budget=128;
            if(!anchor_tail_search(g,c,&q,v+(copula?0:1),z,-1,used,0,&budget,&used))continue;
            if(c->negative||neg){
                bool missing=false;
                for(unsigned j=0;j<ROLE_N;j++)if(c->role[j]&&!(used&(1u<<j)))missing=true;
                if(missing)continue;
            }
            if(opposed(g,c)){ambiguous=true;continue;}
            if(actor&&!same(actor,c->role[ACTOR]))ambiguous=true;
            else actor=c->role[ACTOR];
            if(e->n==CHAT_EVIDENCE_MAX){ambiguous=true;break;}
            ok=evidence_add(e,c->negative==neg?"一致":"反証","提示資料（肯否と全要求役割の照合）",c->source,"reading-polar-roles-v2");
        }
    }
    if(ambiguous)evidence_free(e);
    if(ok&&!ambiguous&&!e->n)ok=closed_scalar_polar(g,&q,z,e);
    if(ok&&!ambiguous&&!e->n)ok=scalar_comparison_polar(g,&q,z,e);
    return ok;
}
bool doc_graph_paraphrase_query(const Knowledge *k,const DocGraph *g,const char *question,Evidence *e,DocAnswer *r){
    *r=(DocAnswer){0};
    if(!g||g->observed||!question||!chat_is_english(question))return true;
    /* Copy the view only; no source frames or accepted cursors change. */
    bool ok=reading_name_question(g,question,e,r);
    if(!ok||e->n||r->blocked)return ok;
    DocGraph view=*g;view.reading_paraphrase=true;
    ok=query_run(k,&view,question,e,r,NULL,NULL);
    if(ok&&(!r->lexical_used||r->conflict||r->blocked||r->polar))evidence_free(e);
    if(ok&&!e->n&&!r->conflict&&!r->blocked){
        free(r->focus);*r=(DocAnswer){0};ok=source_slot_search(k,g,question,e,r);
        if(r->blocked)evidence_free(e);
        else if(ok&&!e->n){free(r->focus);*r=(DocAnswer){0};ok=source_aux_slot_search(k,g,question,e,r);}
        if(ok&&!e->n&&!r->blocked){free(r->focus);*r=(DocAnswer){0};ok=source_polar_search(k,g,question,e,r);}
    }
    return ok;
}
bool doc_question_event(const Knowledge *k,const char *question,bool *recognized){
    *recognized=false;if(!question||strpbrk(question,"\r\n:\""))return true;
    if(!chat_is_english(question)){
        DocGraph empty={0};empty.lexicon=k->lexicon;Evidence e={0};DocAnswer r={0};
        bool ok=ja_query_run(k,&empty,question,&e,&r,recognized,NULL);
        evidence_free(&e);free(r.focus);return ok;
    }
    Tokens t;tokens(question,&t);if(t.limited||t.n<3||in(&t,0,"why|how"))return true;
    size_t z=endpunct(&t,t.n);for(size_t i=0;i<z;i++)if(in(&t,i,".|?|!|;"))return true;
    if(!in(&t,0,"who|whom|what|which|where|when|to|from|with|by")&&!aux(t.t[0].word))return true;
    DocGraph empty={0};empty.lexicon=k->lexicon;Evidence e={0};DocAnswer r={0};
    bool ok=query_run(k,&empty,question,&e,&r,recognized,NULL);
    evidence_free(&e);free(r.focus);return ok;
}
bool doc_graph_identity_query(const Knowledge *k,const DocGraph *g,const char *question,Evidence *e,DocAnswer *r){
    *r=(DocAnswer){0};
    if(!g||(!g->idn&&!g->lexicon&&chat_is_english(question)))return true;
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
/* 文の述語境界を一度で決定できなかった場合の質問指向の再解析。
 * 動詞兼名詞の語を名詞句として保持した別解を、同じ役割構文で観測する。
 * 元のグラフや採用済み状態、外部観測の契約は変更しない。 */
bool doc_graph_reparse_query(const Knowledge *k,const char *body,const char *question,Evidence *out){
    Tokens ask;tokens(question,&ask);size_t az=endpunct(&ask,ask.n);
    SlotRequest req={0};if(!slot_request(&ask,az,&req)){free(req.classification);return true;}
    for(size_t i=0;i<az;i++)if(ask.t[i].quote||in(&ask,i,"not|never|or|if|unless|whether|might|would|could|should|may")){
        free(req.classification);return true;
    }
    free(req.classification);
    DocGraph *g=calloc(1,sizeof(*g));if(!g)return false;g->lexicon=k->lexicon;
    char **parts=calloc(CHAT_DOCUMENT_SEGMENTS,sizeof(*parts));if(!parts){doc_graph_free(g);return false;}
    size_t ns=lang_sentences(body,parts,CHAT_DOCUMENT_SEGMENTS);bool ok=true;
    const char *scan=body;
    for(size_t i=0;i<ns&&ok;i++){
        const char *source=parts[i];const char *original=strstr(scan,source);
        if(!original)continue;
        scan=original+strlen(source);
        const char *end=scan;while(isspace((unsigned char)*end))end++;
        if(strchr(source,'?')||*end=='?'||!strncmp(end,"？",3))continue;
        Tokens t;tokens(source,&t);size_t z=endpunct(&t,t.n);
        if(z<3||t.limited)continue;
        /* 条件・発話・否定・従属節を別の主体に付け替えない。 */
        bool unsuitable=false;
        for(size_t j=0;j<z;j++)if(t.t[j].quote||in(&t,j,"if|unless|whether|although|who|which|that|or|but|not|never|probably|possibly|perhaps|maybe|allegedly|reportedly"))unsuitable=true;
        if(unsuitable)continue;
        size_t start=0;
        for(size_t v=1;v<z&&v<24&&ok;v++){
            if(punct(&t,v)||!np(&t,start,v))continue;
            Pred pred={0};if(!predicate(k,&t,v,z,LX_PAST|LX_THIRD|LX_BASE,&pred)||pred.scope!=S_ASSERT||pred.negative||speechverb(pred.lemma))continue;
            bool lexical=false;
            for(size_t q=req.subject_gap?req.head:req.aux+1;q<az;q++){
                LexVerbs verbs={0};if(!lexical_verbs(k,ask.t[q].word,&verbs)||verbs.limited)continue;
                for(size_t m=0;m<verbs.count;m++)if(verbs.candidates[m].known&&
                    (chat_equal(verbs.candidates[m].lemma,pred.lemma)||shared_verb_sense(g,verbs.candidates[m].lemma,pred.lemma)))lexical=true;
            }
            if(!lexical)continue;
            /* 主体内部に名詞・形容詞で説明できない述語があるなら、
               後続の動詞は同じ節の主要述語ではない。 */
            bool valid=true;
            for(size_t j=start+1;j<v;j++){
                Pred earlier={0};
                if(!predicate(k,&t,j,z,LX_PAST|LX_THIRD,&earlier))continue;
                LexSenses adj={0};
                if(aux(t.t[j].word)||(!nominal_inflected(k,t.t[j].word)&&
                   !(lexicon_senses(k->lexicon,t.t[j].word,LEX_EN,LEX_ADJ,&adj)&&adj.n)))valid=false;
            }
            if(!valid)continue;
            char *sub=slice(&t,start,v);if(!sub){ok=false;break;}
            if(!participant(sub)||!finite_agreement(k,&t,&pred,sub)){free(sub);continue;}
            Clause c={0};bool parsed=clause(k,&t,v,z,sub,source,&c);
            free(sub);
            if(!parsed)continue;
            if(c.scope!=S_ASSERT||c.speech||c.negative||c.predicate_qualifier||c.role[COMP]||c.role[PURPOSE]){
                clause_free(&c);continue;
            }
            /* 残余の有限節を客体とみなさない。名詞と動詞の両義語は
               名詞句を構成できる場合だけ残す。 */
            for(size_t j=pred.end;j<z;j++){
                if(t.t[j].quote||in(&t,j,"and|;|:")||aux(t.t[j].word)){valid=false;break;}
                Pred embedded={0};LexSenses adj={0};
                if(predicate(k,&t,j,z,LX_PAST|LX_THIRD,&embedded)&&!nominal_inflected(k,t.t[j].word)&&
                   !(lexicon_senses(k->lexicon,t.t[j].word,LEX_EN,LEX_ADJ,&adj)&&adj.n)){valid=false;break;}
            }
            if(valid)ok=append(g,&c);
            clause_free(&c);if(g->limited)break;
        }
    }
    for(size_t i=0;i<ns;i++)free(parts[i]);
    free(parts);
    if(ok&&!g->limited&&g->n)ok=identity_build(g)&&doc_graph_anchor_query(k,g,question,out);
    doc_graph_free(g);return ok;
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
    if(c->multiple_roles||!participant(c->role[ACTOR])||!participant(c->role[THEME])||c->role[COMP]||c->role[PURPOSE]||c->role[TOPIC]||c->speech||c->alias||c->scope==S_REPORT||c->scope==S_CONDITION||c->role[CAUSE]||c->role[MANNER]||one(c->lemma,"be|have|do|lack|resemble|fit|cost|weigh|contain|comprise|mean|suit|belong|exist|seem|become|remain|own|possess|know"))goto bad;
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
            if(r==RECIP){if(eq(&t,start,"to"))start++;else if(!c->dative&&(!c->speech||!c->role[COMP]))continue;}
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
    if((a->predicate_qualifier||b->predicate_qualifier)&&!same(a->predicate_qualifier,b->predicate_qualifier))return false;
    for(unsigned r=0;r<ROLE_N;r++){
        const char *x=a->role[r],*y=b->role[r];if(!x&&!y)continue;if(!x||!y)return false;
        if(r==ACTOR||r==THEME){x=pron_case(x,true);y=pron_case(y,true);}
        if(!chat_equal(x,y))return false;
    }
    return true;
}
static bool full_surface_clause(const Knowledge *k,const char *s,Clause *c,Pred *p,size_t *front);
static bool group_observation(const Knowledge *k,const char *source,DocObservation *o);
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
        if(ok&&c->predicate_qualifier)ok=cb_fmt(&key,"|qualified:%zu:%s",strlen(c->predicate_qualifier),c->predicate_qualifier);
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
static bool ja_observation(const Knowledge *k,const char *source,DocObservation *o){
    EventFrame f={0};Clause c={0};
    if(!event_parse_strict_ja(k,source,&f))return true;
    if(f.ask!=-2||!f.predicate||strlen(f.predicate)>=sizeof(c.lemma)){event_frame_free(&f);return true;}
    bool ok=ja_clause(&f,&c);ChatBuf key={0},surface={0};
    if(ok)ok=cb_fmt(&key,"ja|%s|%u",c.lemma,c.tense);
    for(unsigned i=0;i<ROLE_N&&ok;i++){
        const char *v=c.role[i]?c.role[i]:"";
        ok=cb_fmt(&key,"|%zu:%s",strlen(v),v);
    }
    if(ok){o->key=cb_take(&key);o->actor=chat_dup(c.role[ACTOR]);o->negative=c.negative;ok=o->key&&o->actor;}
    if(ok){
        size_t n=strlen(source);
        ok=cb_add(&surface,source);
        if(ok&&(n<3||strcmp(source+n-3,"。"))&&(n<3||strcmp(source+n-3,"！"))&&(n==0||source[n-1]!='!'))ok=cb_add(&surface,"。");
        if(ok){o->alternate=cb_take(&surface);ok=o->alternate!=NULL;}
    }
    free(key.s);free(surface.s);clause_free(&c);event_frame_free(&f);
    if(!ok){doc_observation_free(o);return false;}o->recognized=true;return true;
}
bool doc_observation(const Knowledge *k,const char *source,DocObservation *o){
    *o=(DocObservation){0};
    if(!source||strlen(source)>CHAT_TEXT_MAX||strchr(source,'?'))return true;
    if(!chat_is_english(source))return ja_observation(k,source,o);
    Clause c={0},d={0};Pred p={0},q={0};char surface[80]={0},next[80]={0};
    bool reversible_voice=strict_clause(k,source,&c,&p,surface);size_t front=0;
    if(!reversible_voice){
        if(!full_surface_clause(k,source,&c,&p,&front)){
            bool ok=group_observation(k,source,o);if(!ok||o->recognized)return ok;
            return relative_observation(k,source,o);
        }
        /* Intransitives, states, possession and implicit-agent passives
           also carry a fully accounted source proposition. */
        if(!c.role[ACTOR]&&!c.role[THEME]){clause_free(&c);return true;}
    }
    ChatBuf key={0},alt={0};
    cb_fmt(&key,"%s|%u|%u|%u|%s|%u",c.lemma,c.tense,c.aspect&(A_PROGRESS|A_PERFECT),c.scope,c.modal_word,c.complement);
    if(c.predicate_qualifier)cb_fmt(&key,"|qualified:%zu:%s",strlen(c.predicate_qualifier),c.predicate_qualifier);
    for(unsigned r=0;r<ROLE_N;r++){
        const char *v=c.role[r]?c.role[r]:"";if(r==ACTOR||r==THEME)v=pron_case(v,true);
        if(contextual_role(v))o->contextual=true;
        cb_fmt(&key,"|%zu:%s",strlen(v),v);
    }
    o->key=cb_take(&key);o->actor=chat_dup(c.role[ACTOR]?c.role[ACTOR]:c.role[THEME]);o->negative=c.negative;o->qualified=c.scope!=S_ASSERT||c.role[COMP]||c.role[PURPOSE]||c.predicate_qualifier;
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
    if(comma==z&&in(&t,0,"there|here|then")&&c->role[eq(&t,0,"then")?TIME:PLACE]){
        unsigned role=eq(&t,0,"then")?TIME:PLACE;size_t end=0;
        if(strict_role_match(&t,0,z,c->role[role],&end)&&end==1){a=end;used[role]=true;}
    }
    if(comma<z){
        size_t pos=0,nfront=0;
        while(pos<comma){
            bool found=false;size_t end=0;
            for(unsigned r=PLACE;r<ROLE_N;r++)if(!used[r]&&(r==PLACE||r==TIME||r==PURPOSE)&&c->role[r]&&strict_role_match(&t,pos,comma,c->role[r],&end)&&end>pos){
                used[r]=true;*front=nfront++?ROLE_N:r;pos=end;found=true;break;
            }
            if(!found)goto bad;
        }
    }
    if(!strict_role_match(&t,a,z,subject,&pi)||pi>=z||!predicate(k,&t,pi,z,LX_BASE|LX_PAST|LX_THIRD,p)||
       strcmp(c->lemma,p->lemma)||p->negative!=c->negative||p->aspect!=c->aspect)goto bad;
    if(p->modified){
        /* These aspectual particles qualify an actual event. Other
           modifiers may change assertion scope or quantified frequency. */
        if(!c->predicate_qualifier)goto bad;
        for(size_t j=pi;j<p->end;j++)if(adverb(t.t[j].word)&&!in(&t,j,"not|already|still|just"))goto bad;
    }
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
            if(r==RECIP){if(eq(&t,start,"to"))start++;else if(!c->dative)continue;}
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
    /* Resolve the matrix in the prior source context, before the
       supplement introduces a new discourse participant. */
    if(!resolve(g,&p->main))return false;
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
        char *prefix=front==ROLE_N?slice(&t,0,comma):chat_dup(c->role[front]);if(!prefix){free(tail);return false;}
        ChatBuf b={0};cb_fmt(&b,"%s ",tail);rewrite_case(&b,prefix,false);cb_add(&b,".");free(tail);free(prefix);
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
            }else if(d.kind==DOC_EDGE_CONTRAST){
                if(!i){cb_add(&b,"Although ");rewrite_case(&b,d.from,false);cb_add(&b,", ");rewrite_case(&b,d.to,false);}
                else{rewrite_case(&b,d.to,true);cb_add(&b," although ");rewrite_case(&b,d.from,false);}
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
/* Shared full-token coordination. The same parsed units are adopted
 * by reading, content analysis, and authoring; separators retain their
 * explicit relation. No split is published when another complete parse
 * exists, an operand is opaque, or the search bound is exhausted. */
typedef enum {GC_FIRST,GC_AND,GC_BUT,GC_SEMI,GC_COMMA} GroupConnector;
typedef struct {Clause c;char *surface;GroupConnector link;} GroupUnit;
typedef struct {GroupUnit u[DG_CHAIN];size_t n;} ClauseGroup;
static void group_free(ClauseGroup *g){
    for(size_t i=0;i<g->n;i++){clause_free(&g->u[i].c);free(g->u[i].surface);}*g=(ClauseGroup){0};
}
static bool group_atomic(const Knowledge *k,const char *raw,const char *shared,GroupUnit *u){
    *u=(GroupUnit){0};Pred p={0};size_t front=0;
    if(full_surface_clause(k,raw,&u->c,&p,&front)){
        u->surface=chat_dup(raw);if(!u->surface){clause_free(&u->c);return false;}return true;
    }
    if(!shared||contextual_role(shared))return false;
    Tokens t;tokens(raw,&t);if(t.limited||!t.n)return false;
    unsigned forms=LX_PAST|LX_THIRD;if(agreement(shared)!=3)forms|=LX_BASE;
    if(!predicate(k,&t,0,t.n,forms,&p))return false;
    ChatBuf b={0};if(!cb_fmt(&b,"%s %s",shared,raw)){free(b.s);return false;}
    u->surface=cb_take(&b);if(!u->surface)return false;
    if(!full_surface_clause(k,u->surface,&u->c,&p,&front)||front||!u->c.role[ACTOR]||!chat_equal(u->c.role[ACTOR],shared)){
        free(u->surface);clause_free(&u->c);*u=(GroupUnit){0};return false;
    }
    return true;
}
static GroupConnector group_separator(const Tokens *t,size_t i,size_t z,size_t *next){
    *next=i+1;if(t->t[i].quote)return GC_FIRST;
    if(in(t,i,"and|but")&&i&&eq(t,i-1,","))return GC_FIRST;
    if(eq(t,i,"and"))return GC_AND;
    if(eq(t,i,"but"))return GC_BUT;
    if(eq(t,i,";"))return GC_SEMI;
    if(eq(t,i,",")){
        if(i+1<z&&in(t,i+1,"and|but")){*next=i+2;return eq(t,i+1,"and")?GC_AND:GC_BUT;}
        /* Serial commas are allowed only when a final explicit
           coordinator occurs in this source, not for apposition. */
        for(size_t j=i+1;j<z;j++)if(!t->t[j].quote&&in(t,j,"and|but"))return GC_COMMA;
    }
    return GC_FIRST;
}
static bool group_clone(const Knowledge *k,const ClauseGroup *path,ClauseGroup *out){
    for(size_t i=0;i<path->n;i++){
        GroupUnit *v=&out->u[out->n];
        if(!group_atomic(k,path->u[i].surface,NULL,v)){group_free(out);return false;}
        v->link=path->u[i].link;out->n++;
    }return true;
}
static bool group_walk(const Knowledge *k,const Tokens *t,size_t a,size_t z,const char *shared,GroupConnector link,
                       ClauseGroup *path,ClauseGroup *out,unsigned *found,unsigned *budget){
    if(a>=z||path->n==DG_CHAIN||*found>1||!*budget)return true;
    for(size_t i=a+1;i<=z&&*found<2&&*budget;i++){
        size_t next=z;GroupConnector sep=i==z?GC_FIRST:group_separator(t,i,z,&next);
        if(i<z&&(sep==GC_FIRST||next>=z))continue;
        --*budget;
        size_t end=i;while(end>a&&eq(t,end-1,","))end--;
        char *raw=slice(t,a,end);if(!raw)return false;
        GroupUnit atom={0};bool parsed=group_atomic(k,raw,shared,&atom);free(raw);
        if(!parsed)continue;
        if(i<z&&sep==GC_AND&&atom.c.role[THEME]&&nominal_coordinator_tail(k,t,next,z)){
            clause_free(&atom.c);free(atom.surface);continue;
        }
        /* An opaque complement owns all following content. Do not
           promote an embedded coordinated clause to a matrix fact. */
        if(i<z&&(atom.c.role[COMP]||atom.c.role[PURPOSE]||atom.c.speech)){
            clause_free(&atom.c);free(atom.surface);continue;
        }
        atom.link=link;path->u[path->n++]=atom;
        bool ok=true;
        if(i==z){
            if(path->n>1){
                ++*found;
                if(*found==1)ok=group_clone(k,path,out);else group_free(out);
            }
        }else{
            const char *inherit=NULL;
            if(sep!=GC_SEMI&&atom.c.scope==S_ASSERT&&!atom.c.negative&&!(atom.c.aspect&A_PASSIVE)&&atom.c.role[ACTOR])
                inherit=atom.c.role[ACTOR];
            ok=group_walk(k,t,next,z,inherit,sep,path,out,found,budget);
        }
        GroupUnit *v=&path->u[--path->n];clause_free(&v->c);free(v->surface);*v=(GroupUnit){0};
        if(!ok)return false;
    }
    return true;
}
static bool group_parse(const Knowledge *k,const char *source,ClauseGroup *out){
    *out=(ClauseGroup){0};Tokens t;tokens(source,&t);size_t z=endpunct(&t,t.n);
    if(t.limited||z<3||strchr(source,'?')||strchr(source,'!'))return true;
    bool marker=false;
    for(size_t i=0;i<z;i++){
        if(t.t[i].quote||in(&t,i,"or|either|neither|unless|if|although|whether"))return true;
        if(in(&t,i,"and|but|;"))marker=true;
        if(eq(&t,i,"only")&&i&&eq(&t,i-1,"not"))return true;
    }
    if(!marker)return true;
    ClauseGroup path={0};unsigned found=0,budget=512;
    bool ok=group_walk(k,&t,0,z,NULL,GC_FIRST,&path,out,&found,&budget);
    group_free(&path);if(!ok||found!=1||!budget)group_free(out);
    return ok;
}
static bool group_publish(const Knowledge *k,DocGraph *g,const char *source,bool *used){
    *used=false;ClauseGroup p={0};if(!group_parse(k,source,&p))return false;
    if(!p.n)return true;
    *used=true;
    if(p.n>DG_FRAMES-g->n){g->limited=true;group_free(&p);return true;}
    bool ok=true;
    for(size_t i=0;i<p.n&&ok;i++){
        Clause *c=&p.u[i].c;ok=chat_text(&c->source,source);
        if(ok){c->projection=true;ok=resolve(g,c)&&append(g,c);}
    }
    group_free(&p);return ok;
}
static bool group_key(const ClauseGroup *p,DocObservation *o){
    ChatBuf key={0};bool ok=cb_fmt(&key,"group|%zu",p->n);const char *actor=NULL;bool multi=false;
    for(size_t i=0;i<p->n&&ok;i++){
        const Clause *c=&p->u[i].c;const char *a=c->role[ACTOR]?c->role[ACTOR]:c->role[THEME];
        if(!actor)actor=a;else if(!a||!chat_equal(actor,a))multi=true;
        ok=cb_fmt(&key,"|edge=%u|%s|%u|%u|%u|%d|%s|%u",(unsigned)p->u[i].link,c->lemma,c->tense,c->aspect&(A_PROGRESS|A_PERFECT),c->scope,(int)c->negative,c->modal_word,c->complement);
        if(ok&&c->predicate_qualifier)ok=cb_fmt(&key,"|qualified:%zu:%s",strlen(c->predicate_qualifier),c->predicate_qualifier);
        for(unsigned j=0;j<ROLE_N&&ok;j++){
            const char *v=c->role[j]?c->role[j]:"";if(j==ACTOR||j==THEME)v=pron_case(v,true);
            if(contextual_role(v))o->contextual=true;
            ok=cb_fmt(&key,"|%zu:%s",strlen(v),v);
        }
    }
    if(ok){o->key=cb_take(&key);o->actor=chat_dup(multi?"Multiple participants":actor?actor:"Source propositions");ok=o->key&&o->actor;}else free(key.s);
    o->qualified=true;return ok;
}
static bool group_observation(const Knowledge *k,const char *source,DocObservation *o){
    ClauseGroup p={0};if(!group_parse(k,source,&p))return false;
    if(!p.n)return true;
    bool ok=group_key(&p,o);
    ChatBuf alt={0};
    /* AND and serial clauses may be rendered independently. Contrast is
       retained by an explicit connective, not erased from the surface. */
    for(size_t i=0;i<p.n&&ok;i++){
        if(i&&p.u[i].link==GC_BUT)ok=cb_add(&alt," However, ")&&rewrite_case(&alt,p.u[i].surface,false);
        else{if(i)ok=cb_add(&alt," ");if(ok)ok=rewrite_case(&alt,p.u[i].surface,true);}
        if(ok)ok=cb_add(&alt,".");
    }
    if(ok){o->alternate=cb_take(&alt);ok=o->alternate!=NULL;}else free(alt.s);
    o->recognized=ok;group_free(&p);if(!ok)doc_observation_free(o);return ok;
}
/* Join any bounded set of explicit, non-contextual, actual propositions.
 * Verify the entire constructed group against every original clause. */
bool doc_rewrite_join_many(const Knowledge *k,const char *const *parts,size_t n,char **candidate){
    *candidate=NULL;if(n<2||n>DG_CHAIN)return true;
    ClauseGroup original={0};ChatBuf b={0};bool ok=true,licensed=true;
    for(size_t i=0;i<n&&ok&&licensed;i++){
        Tokens t;tokens(parts[i],&t);size_t z=endpunct(&t,t.n);char *raw=z?slice(&t,0,z):NULL;
        if(!raw){licensed=false;break;}
        GroupUnit atom={0};licensed=group_atomic(k,raw,NULL,&atom)&&actual_atomic(&atom.c);
        if(licensed){
            original.u[original.n++]=atom;
            if(i)ok=cb_add(&b,i+1==n?(n==2?" and ":", and "):", ");
            if(ok)ok=rewrite_case(&b,raw,i==0);
        }else{clause_free(&atom.c);free(atom.surface);}
        free(raw);
    }
    if(ok&&licensed&&original.n==n){
        ok=cb_add(&b,".");ClauseGroup trial={0};
        if(ok)ok=group_parse(k,b.s,&trial);
        bool equivalent=ok&&trial.n==n;
        for(size_t i=0;i<n&&equivalent;i++)equivalent=strict_equal(&original.u[i].c,&trial.u[i].c,true)&&original.u[i].c.aspect==trial.u[i].c.aspect;
        if(equivalent){*candidate=cb_take(&b);ok=*candidate!=NULL;}
        group_free(&trial);
    }
    free(b.s);group_free(&original);return ok;
}
static bool dative_variant(const Knowledge *k,const char *source,const Clause *c,const Pred *p,size_t front,DocRewriteVariants *out){
    if(front||!recipient_verb(c->lemma)||c->scope!=S_ASSERT||c->negative||(c->aspect&A_PASSIVE)||!c->role[ACTOR]||!c->role[THEME]||!c->role[RECIP])return true;
    for(unsigned r=PLACE;r<ROLE_N;r++)if(r!=RECIP&&c->role[r])return true;
    Tokens t;tokens(source,&t);if(t.limited||p->end>t.n)return true;
    char *head=slice(&t,0,p->end);if(!head)return false;
    ChatBuf b={0};bool ok=c->dative?cb_fmt(&b,"%s %s to %s.",head,c->role[THEME],c->role[RECIP]):cb_fmt(&b,"%s %s %s.",head,c->role[RECIP],c->role[THEME]);
    free(head);if(!ok){free(b.s);return false;}
    return checked_atomic_variant(k,c,source,&b,out);
}
bool doc_rewrite_variants(const Knowledge *k,const char *source,DocRewriteVariants *out){
    *out=(DocRewriteVariants){0};if(!source||!chat_is_english(source)||strlen(source)>CHAT_TEXT_MAX||strchr(source,'?')||strchr(source,'!'))return true;
    bool ok=discourse_variants(k,source,out);
    DocObservation o={0};if(ok)ok=doc_observation(k,source,&o);
    if(ok&&o.alternate){char *v=o.alternate;o.alternate=NULL;ok=rewrite_add(out,v,source);}
    doc_observation_free(&o);
    Clause c={0};Pred p={0};size_t front=0;
    if(ok&&full_surface_clause(k,source,&c,&p,&front)){
        ok=front_variants(k,source,&c,&p,front,out)&&contraction_variant(k,source,&c,&p,out)&&dative_variant(k,source,&c,&p,front,out);
    }
    clause_free(&c);
    if(!ok)doc_rewrite_variants_free(out);
    return ok;
}
bool doc_rewrite_join(const Knowledge *k,const char *left,const char *right,char **candidate){
    const char *const parts[]={left,right};return doc_rewrite_join_many(k,parts,2,candidate);
}
