/* SPDX-License-Identifier: Apache-2.0 */
/* Document-wide clause search. Source spans, not synthesized assertions. */
#include "chat_internal.h"
#include "chat_hds_meaning.h"
size_t reading_exp5_query_embed(const Knowledge*,const char*,char**,size_t);

#define SR_WORD 48
#define SR_LIMIT 65536
#define SR_QMAX 96
typedef struct {const char *a,*z;char key[SR_WORD],root[SR_WORD];int sentence;bool upper,num,verb;} SrWord;
typedef struct {int a,z;double score;bool conflict;int context_a,context_z,offer_a,offer_z;} SrPick;
typedef enum {SR_NONE,SR_WHO,SR_WHERE,SR_WHEN,SR_COUNT,SR_WHY,SR_HOW,SR_WHAT,SR_WHICH} SrKind;
typedef struct {SrWord w[SR_QMAX];int n,start,predicate,aux,subject,subject_end,target;SrKind kind;bool passive,copular,object;int anchors[SR_QMAX],na;} SrQuery;

static bool sr_in(const char *key,const char *list){
    size_t n=strlen(key);
    for(const char *p=list;*p;){const char *e=strchr(p,'|');if(!e)e=p+strlen(p);
        if((size_t)(e-p)==n&&!memcmp(p,key,n))return true;
        p=*e?e+1:e;}
    return false;
}
static void sr_root(char *r,const char *w){
    static const char *const pairs[][2]={{"was","be"},{"were","be"},{"is","be"},{"are","be"},{"am","be"},{"been","be"},{"had","have"},{"has","have"},{"did","do"},{"does","do"},{"went","go"},{"gone","go"},{"came","come"},{"bought","buy"},{"brought","bring"},{"built","build"},{"made","make"},{"told","tell"},{"said","say"},{"took","take"},{"taken","take"},{"gave","give"},{"given","give"},{"sold","sell"},{"found","find"},{"wrote","write"},{"written","write"},{"saw","see"},{"seen","see"},{"ran","run"},{"met","meet"},{"left","leave"},{"lost","lose"},{"won","win"},{"ate","eat"},{"eaten","eat"},{"felt","feel"},{"kept","keep"},{"began","begin"},{"begun","begin"},{"spoke","speak"},{"spoken","speak"},{"got","get"},{"gotten","get"},{"sent","send"},{"paid","pay"},{"thought","think"},{"knew","know"},{"known","know"},{"read","read"},{"sat","sit"},{"stood","stand"},{"drove","drive"},{"driven","drive"},{"flew","fly"},{"grown","grow"},{"grew","grow"},{"held","hold"},{"children","child"},{"people","person"},{"men","man"},{"women","woman"},{"mice","mouse"},{"feet","foot"},{"teeth","tooth"},{"died","die"},{"dies","die"},{"lives","live"},{"lived","live"},{"arrived","arrive"},{"moved","move"},{"marries","marry"},{"married","marry"},{"purchased","purchase"},{"rescued","rescue"},{"delivered","deliver"},{"picked","pick"},{"carried","carry"},{"stayed","stay"},{"remained","remain"},{"gathered","gather"},{"packed","pack"},{"opened","open"},{"visited","visit"},{"prepared","prepare"},{"called","call"},{"named","name"},{"wrapped","wrap"},{"handed","hand"},{"traveled","travel"},{"baked","bake"},{"saved","save"},{"drove","drive"},{"stopped","stop"}};
    for(size_t i=0;i<sizeof(pairs)/sizeof(pairs[0]);i++)if(!strcmp(w,pairs[i][0])){strcpy(r,pairs[i][1]);return;}
    strcpy(r,w);size_t n=strlen(r);
    if(n>4&&!strcmp(r+n-3,"ies")){strcpy(r+n-3,"y");return;}
    if(n>5&&!strcmp(r+n-3,"ing")){r[n-3]=0;n-=3;if(n>2&&r[n-1]==r[n-2]&&!strchr("aeiou",r[n-1]))r[n-1]=0;return;}
    if(n>4&&!strcmp(r+n-2,"ed")){r[n-2]=0;n-=2;if(n>2&&r[n-1]==r[n-2]&&!strchr("aeiou",r[n-1]))r[n-1]=0;return;}
    if(n>4&&!strcmp(r+n-2,"es")&&(r[n-3]=='s'||r[n-3]=='x'||r[n-3]=='h'||r[n-3]=='z')){r[n-2]=0;return;}
    if(n>3&&r[n-1]=='s'&&r[n-2]!='s')r[n-1]=0;
}
static bool sr_equiv(const SrWord *a,const SrWord *b){
    if(!strcmp(a->key,b->key)||!strcmp(a->root,b->root))return true;
    size_t na=strlen(a->root),nb=strlen(b->root);
    if(na>=3&&nb==na+1&&b->root[nb-1]=='e'&&!strncmp(a->root,b->root,na))return true;
    if(nb>=3&&na==nb+1&&a->root[na-1]=='e'&&!strncmp(a->root,b->root,nb))return true;
    return false;
}
static int sr_match(const SrWord *a,const SrWord *b){
    static const char *const syn[]={"buy|purchase|acquire","make|create|produce","start|begin|commence","finish|complete|end","leave|depart","arrive|reach","live|reside|dwell","choose|select|pick","call|name|title","say|tell|state|mention","give|offer|provide|hand","receive|get|obtain","find|discover|locate","walk|stroll","run|jog","write|author|compose","travel|journey|go","kill|murder|slay","die|perish","build|construct","help|assist|aid","speak|talk","like|enjoy|love","want|wish|desire","ask|request","answer|reply|respond","return|come","become|turn","look|watch|observe","take|bring|carry","rescue|save","house|home|residence","city|town","child|kid","mom|mother","dad|father","job|occupation|profession","story|tale","illness|disease","money|cash","big|large","small|little","stay|remain","prepare|make","depart|leave","repair|fix","great|large"};
    if(sr_equiv(a,b))return 3;
    if(a->upper||a->num||b->num)return 0;
    for(size_t i=0;i<sizeof(syn)/sizeof(*syn);i++)if(sr_in(a->root,syn[i])&&sr_in(b->root,syn[i]))return 2;
    return 0;
}
static bool sr_aux(const char *w){return sr_in(w,"am|is|are|was|were|be|been|being|do|does|did|have|has|had|can|could|will|would|should|shall|may|might|must");}
static bool sr_pronoun(const char *w){return sr_in(w,"he|she|it|they|them|him|her|we|us|i|you|his|their|our|its|your|my|me|hers|theirs|ours|himself|herself|itself|themselves");}
static bool sr_article(const char *w){return sr_in(w,"the|a|an|some|any|this|that|these|those|each|both|all|another");}
static bool sr_prep(const char *w){return sr_in(w,"in|at|on|to|from|for|by|with|about|of|into|onto|under|over|through|inside|outside|near|beside|behind|above|below|around|before|after|during|until|since|between|among|across|toward|towards|within|without|upon|off|against");}
static bool sr_join(const char *w){return sr_in(w,"and|or|but|yet|because|although|though|while|whereas|so|then|however|when|where|if|unless|that|which|who");}
static bool sr_stop(const char *w){return sr_aux(w)||sr_pronoun(w)||sr_article(w)||sr_prep(w)||sr_join(w)||sr_in(w,"who|whom|whose|what|which|where|when|why|how|many|much|long|often|old|kind|type|one|ones|else|there|also|please");}
static bool sr_number(const SrWord *w){return w->num||sr_in(w->key,"zero|one|two|three|four|five|six|seven|eight|nine|ten|eleven|twelve|thirteen|fourteen|fifteen|sixteen|seventeen|eighteen|nineteen|twenty|thirty|forty|fifty|sixty|seventy|eighty|ninety|hundred|thousand|million|billion|half|quarter|dozen");}
static bool sr_time(const SrWord *w){return sr_number(w)||sr_in(w->key,"january|february|march|april|may|june|july|august|september|october|november|december|jan|feb|mar|apr|jun|jul|aug|sep|oct|nov|dec|monday|tuesday|wednesday|thursday|friday|saturday|sunday|morning|afternoon|evening|night|noon|midnight|today|tomorrow|yesterday|dawn|dusk|sunrise|sunset|summer|winter|spring|autumn|fall|day|days|week|weeks|month|months|year|years|hour|hours|minute|minutes|second|seconds|century|decade|later|ago|early|late|then");}
static bool sr_verb(const Knowledge *k,const SrWord *w){return sr_aux(w->key)||sr_in(w->root,"go|come|leave|find|buy|give|take|bring|make|have|say|tell|write|live|arrive|depart|die|born|grow|meet|start|begin|finish|end|move|read|ask|answer|reply|work|play|win|lose|catch|eat|drink|sell|build|walk|run|name|call|visit|travel|open|close|keep|feel|think|know|see|want|need|love|like|marry|send|pay|cost|get|become|turn|help|happen|stand|sit|speak|talk|choose|hold|fly|drive|wear|save|stop|show|follow|join|kill|teach|study|use|look|sleep|return|carry|listen|put|purchase|discover|construct|create|own|lead|respect|hide|hear|meet|reside|destroy|invent|launch|celebrate|announce|serve|contain|receive|include|offer|describe|explain|warn|promise|remember|decide|forget|prefer|believe|learn|try|cut|break|reach|occur|appear|prepare|cook|wash|dance|sing|draw|paint|fight|jump|laugh|cry|shout|smile|discuss|thank|attend|order|save|push|pull|study|fall|watch|wait|deliver")||(k&&k->lexicon&&!sr_stop(w->key)&&lexical_verb_known(k,w->key,LX_BASE|LX_THIRD|LX_PAST|LX_PART|LX_ING));}
static int sr_scan(const Knowledge *k,const char *s,SrWord *w,int cap){
    int n=0,sentence=0;
    for(const char *p=s;*p;){
        if(!isalnum((unsigned char)*p)){if(*p=='.'||*p=='?'||*p=='!'||*p=='\n')sentence++;p++;continue;}
        if(n==cap)return -1;
        const char *a=p;while(isalnum((unsigned char)*p)||((*p=='-'||*p=='\'')&&isalnum((unsigned char)p[1]))||((*p=='.'||*p==',')&&p>a&&isdigit((unsigned char)p[-1])&&isdigit((unsigned char)p[1])))p++;
        SrWord *t=w+n++;memset(t,0,sizeof(*t));t->a=a;t->z=p;t->sentence=sentence;t->upper=isupper((unsigned char)*a)!=0;t->num=isdigit((unsigned char)*a)!=0;
        size_t z=(size_t)(p-a);if(z>=SR_WORD)z=SR_WORD-1;for(size_t i=0;i<z;i++)t->key[i]=(char)tolower((unsigned char)a[i]);t->key[z]=0;
        if(z>2&&!strcmp(t->key+z-2,"'s"))t->key[z-2]=0;
        sr_root(t->root,t->key);t->verb=sr_verb(k,t);
    }
    return n;
}
static bool sr_gap(const SrWord *a,const SrWord *b,const char *punc){for(const char *p=a->z;p<b->a;p++)if(strchr(punc,*p))return true;
    return false;}
static bool sr_verb_at(const SrWord *w,int i,int a,int z){
    if(!w[i].verb||(w[i].upper&&i>a))return false;
    if(i>a&&(sr_article(w[i-1].key)||sr_prep(w[i-1].key))&&strcmp(w[i-1].key,"to"))return false;
    if(i+1<z&&sr_aux(w[i].key)&&sr_aux(w[i+1].key))return false;
    return true;
}
static bool sr_suffix(const char *w,const char *suffix){
    size_t n=strlen(w),m=strlen(suffix);return n>m&&!strcmp(w+n-m,suffix);
}
static bool sr_progressive(const SrWord *w){return sr_suffix(w->key,"ing");}
static bool sr_past(const Knowledge *k,const SrWord *w){
    return sr_in(w->key,"was|were|did|had")||sr_suffix(w->key,"ed")||sr_in(w->key,"went|came|bought|brought|built|made|told|said|took|gave|sold|found|wrote|saw|ran|met|left|lost|won|ate|felt|kept|began|spoke|got|sent|paid|thought|knew|sat|stood|drove|flew|grew|held")||
           (k&&k->lexicon&&lexical_verb_known(k,w->key,LX_PAST)&&!lexical_verb_known(k,w->key,LX_BASE));
}
static bool sr_participle(const Knowledge *k,const SrWord *w){
    return sr_past(k,w)||(k&&k->lexicon&&lexical_verb_known(k,w->key,LX_PART)&&!lexical_verb_known(k,w->key,LX_BASE));
}
static bool sr_question(const Knowledge *k,const char *question,SrQuery *q){
    memset(q,0,sizeof(*q));q->n=sr_scan(k,question,q->w,SR_QMAX);q->predicate=q->aux=q->subject=q->subject_end=q->target=-1;
    if(q->n<2)return false;
    const char *wh=q->w[0].key;int first=1;
    if(!strcmp(wh,"what")&&sr_in(q->w[1].root,"happen|occur"))for(int j=2;j<q->n;j++)if(sr_in(q->w[j].key,"before|after"))return false;
    if(sr_in(wh,"who|whom|whose"))q->kind=SR_WHO;
    else if(!strcmp(wh,"where"))q->kind=SR_WHERE;
    else if(!strcmp(wh,"when"))q->kind=SR_WHEN;
    else if(!strcmp(wh,"why"))q->kind=SR_WHY;
    else if(!strcmp(wh,"how")){
        q->kind=SR_HOW;
        if(sr_in(q->w[1].key,"many|much|old|long|far|often")){q->kind=SR_COUNT;first=2;}
    }else if(!strcmp(wh,"what")||!strcmp(wh,"which")){
        q->kind=!strcmp(wh,"which")?SR_WHICH:SR_WHAT;
        if(q->n>2&&sr_in(q->w[1].key,"year|date|time|day|month|century")){q->kind=SR_WHEN;first=2;}
        else if(q->n>2&&sr_in(q->w[1].key,"city|country|place|state|location|area|region")){q->kind=SR_WHERE;first=2;}
        else if(q->n>2&&sr_in(q->w[1].key,"person|man|woman|individual")){q->kind=SR_WHO;first=2;}
        else if(q->n>2&&sr_in(q->w[1].key,"number|percentage|age|price|amount|distance")){q->kind=SR_COUNT;first=2;}
    }else return false;
    q->start=first;
    for(int i=first;i<q->n;i++)if(sr_aux(q->w[i].key)){q->aux=i;break;}
    if(q->aux>=0){
        for(int i=q->aux+1;i<q->n;i++)if(sr_verb_at(q->w,i,q->aux+1,q->n)&&(!sr_in(q->w[q->aux].root,"be")||(i>q->aux+1&&!sr_in(q->w[i].key,"job|title|name|place|type|kind|color|temperature|age|role|occupation")))&&!sr_aux(q->w[i].key)&&!sr_pronoun(q->w[i].key)&&!sr_in(q->w[i].key,"name|type|kind|color|age|job|place|time|part|day|cause|reason")){q->predicate=i;break;}
        if(q->predicate<0&&q->kind==SR_WHAT&&q->n>q->aux+2&&!strcmp(q->w[q->n-1].root,"do"))q->predicate=q->n-1;
        if(q->predicate<0){q->predicate=q->aux;q->copular=!strcmp(q->w[q->aux].root,"be");}
        q->subject=q->aux+1;q->subject_end=q->predicate>q->aux?q->predicate:q->n;
        if(q->subject>=q->subject_end)q->subject=q->subject_end=-1;
        q->object=q->predicate>q->aux+1;
        q->passive=!strcmp(q->w[q->aux].root,"be")&&q->predicate>q->aux&&!sr_progressive(q->w+q->predicate);
        if(first<q->aux&&!sr_stop(q->w[q->aux-1].key))q->target=q->aux-1;
    }else{
        for(int i=first;i<q->n;i++)if(sr_verb_at(q->w,i,first,q->n)&&i!=q->target){q->predicate=i;break;}
        if(q->predicate>=0&&first<q->predicate)q->target=q->predicate-1;
    }
    if(q->kind==SR_COUNT&&q->target<0&&first<q->n&&!sr_stop(q->w[first].key)&&!sr_aux(q->w[first].key)&&!q->w[first].verb)q->target=first;
    if(q->kind==SR_WHAT&&first<q->n&&sr_in(q->w[first].key,"color|name|kind|type|shape|size|job|role|occupation|nationality|title|language|material|species|animal|instrument|sport|food"))q->target=first;
    for(int i=first;i<q->n;i++)if(!sr_stop(q->w[i].key)&&i!=q->target)q->anchors[q->na++]=i;
    return q->predicate>=0||q->na>0;
}
static bool sr_match_q(const SrQuery *q,const SrWord *w){for(int j=0;j<q->na;j++)if(sr_match(q->w+q->anchors[j],w))return true;
    return false;}
static bool sr_subject(const SrQuery *q,const SrWord *w,int a,int z){
    if(q->subject<0)return true;
    for(int i=q->subject;i<q->subject_end;i++){
        if(sr_stop(q->w[i].key)&&!sr_pronoun(q->w[i].key))continue;
        if(q->copular&&sr_in(q->w[i].key,"name|title|job|occupation"))continue;
        bool found=false;for(int j=a;j<z;j++)if(sr_match(q->w+i,w+j)){found=true;break;}
        if(!found)return false;
    }
    return true;
}
static int sr_np(const SrWord *w,int a,int z){
    int n=a;
    for(;n<z&&n<a+14;n++){
        if(n>a&&sr_gap(w+n-1,w+n,",;:!?"))break;
        if(n>a&&((sr_join(w[n].key)&&!(sr_in(w[n].key,"and|or")&&n+1<z&&!sr_aux(w[n+1].key)&&!sr_pronoun(w[n+1].key)&&!w[n+1].upper))||(sr_prep(w[n].key)&&strcmp(w[n].key,"of"))))break;
        if(n>a&&sr_aux(w[n].key))break;
        if(n>a&&sr_pronoun(w[n].key))break;
    }
    return n;
}
static int sr_clause(const SrWord *w,int a,int z){
    int n=a;
    for(;n<z&&n<a+45;n++)if(n>a&&(sr_gap(w+n-1,w+n,";!?")||sr_in(w[n].key,"but|however|although|whereas")))break;
    return n;
}
static bool sr_named_span(const SrWord *w,int a,int z){
    for(int j=a;j<z;j++)if(w[j].upper&&!sr_article(w[j].key)&&!sr_pronoun(w[j].key)&&!sr_time(w+j))return true;
    return false;
}
static bool sr_person_span(const SrWord *w,int a,int z){
    if(a>=z||sr_pronoun(w[a].key))return false;
    if(sr_in(w[a].key,"mr|mrs|ms|dr|professor|sir|lady|king|queen|president|captain|lord|saint"))return true;
    if(sr_named_span(w,a,z))return true;
    for(int j=a;j<z;j++)if(sr_in(w[j].root,"man|woman|person|child|girl|boy|mother|father|friend|brother|sister|uncle|aunt|grandmother|grandfather|wife|husband|teacher|doctor|student|king|queen|president|soldier|police|worker|driver|farmer|firefighter|paramedic|villager|resident|visitor|neighbor|owner|author|writer|employee|manager|director|scientist|engineer|minister|leader|people|family|agent|nurse|artist|actor|actress|player|coach|son|daughter|prince|princess|mother|father"))return true;
    return false;
}
static bool sr_novel(const SrQuery *q,const SrWord *w,int a,int z){
    for(int i=a;i<z;i++)if(!sr_stop(w[i].key)&&!sr_match_q(q,w+i))return true;
    return false;
}
static void sr_offer(const SrQuery *q,const SrWord *w,SrPick *pick,int a,int z,double s){
    if(z<=a||z-a>45)return;
    while(a<z&&sr_in(w[a].key,"and|or|but|then|also|that"))a++;
    if(a>=z||!sr_novel(q,w,a,z))return;
    if(q->kind!=SR_COUNT&&q->kind!=SR_WHEN&&q->kind!=SR_WHERE&&q->kind!=SR_WHY&&q->kind!=SR_HOW&&sr_pronoun(w[a].key)&&z==a+1)return;
    if(pick->a<0||s>pick->score+.24){pick->a=a;pick->z=z;pick->score=s;pick->conflict=false;pick->context_a=pick->offer_a;pick->context_z=pick->offer_z;return;}
    if(fabs(s-pick->score)<=.24){
        if(a==pick->a){if(z<pick->z)pick->z=z;return;}
        if(z==pick->z){if(a>pick->a)pick->a=a;return;}
        if(z-a==pick->z-pick->a){bool same=true;for(int j=0;j<z-a;j++)if(!sr_equiv(w+a+j,w+pick->a+j)){same=false;break;}if(same)return;}
        pick->conflict=true;
    }
}
static int sr_prev_bound(const SrWord *w,int a,int p){for(int i=p-1;i>=a;i--)if((i+1<p&&sr_gap(w+i,w+i+1,",;:"))||sr_join(w[i].key)||(sr_prep(w[i].key)&&strcmp(w[i].key,"of")))return i+1;return a;}
static bool sr_neg(const SrWord *w,int a,int z){for(int i=a;i<z;i++)if(sr_in(w[i].key,"not|never|no|neither|nor|didn't|doesn't|don't|isn't|wasn't|weren't|cannot|can't|if|unless"))return true;
    return false;}
static bool sr_assertive(const SrWord *w,int a,int z,int n){
    const char *end=w[z-1].z,*limit=z<n?w[z].a:NULL;
    for(const char *p=end;*p&&(!limit||p<limit);p++){if(*p=='?')return false;if(*p=='.'||*p=='!')break;}
    if(sr_in(w[a].key,"who|what|when|where|why|how|which|whose"))return false;
    return true;
}
/* Delimit clause coordination without treating an embedded prepositional object
 * as the agent. Inherit a subject only across a subjectless coordinate. */
static int sr_clause_left(const SrWord *w,int a,int p){
    for(int j=p-1;j>=a;j--){
        if(sr_in(w[j].key,"and|or|but|yet|so|because|while|when|whereas|although|that|who|which|then|however|if|unless"))return j+1;
        if(j+1<p&&sr_gap(w+j,w+j+1,",;:"))return j+1;
    }
    return a;
}
static int sr_clause_right(const SrWord *w,int p,int z){
    for(int j=p+1;j<z;j++){
        if(sr_in(w[j].key,"but|yet|whereas|although|however|because|while|so"))return j;
        if(j+1<z&&sr_in(w[j].key,"and|or|then")&&(w[j+1].upper||sr_pronoun(w[j+1].key)||sr_aux(w[j+1].key)))return j;
    }
    return z;
}
static bool sr_same_subject(const SrQuery *q,const SrWord *w,int a,int z,int p){
    if(q->subject<0)return true;
    int l=sr_clause_left(w,a,p),e=p;
    while(e>l&&(sr_aux(w[e-1].key)||sr_suffix(w[e-1].key,"ly")))e--;
    /* In copular name/possessive phrases the referent may be inside the
     * subject NP; otherwise a prepositional complement is not its head. */
    if(!q->copular){
        for(int j=l;j<e;j++)if(sr_prep(w[j].key)&&strcmp(w[j].key,"of")){e=j;break;}
    }
    if(e<=l){
        /* The coordinate has no new subject; use preceding clause's subject
         * only, never the object of the preceding predicate. */
        if(l==a)return false;
        int before=l-1;while(before>a&&sr_in(w[before-1].key,"and|then"))before--;
        int prior=sr_clause_left(w,a,before);
        for(int j=prior;j<before;j++)if(sr_verb_at(w,j,prior,before)&&j>prior){l=prior;e=j;break;}
        if(e>l&&e<=p)while(e>l&&sr_aux(w[e-1].key))e--;
    }
    if(e<=l)return false;
    /* A named predicate with another overt coordinated actor cannot support
     * a question assigning the event to just one named agent. */
    for(int j=l+1;j+1<e;j++)if(!strcmp(w[j].key,"and")&&w[j-1].upper&&w[j+1].upper){
        if(!sr_match_q(q,w+j-1)||!sr_match_q(q,w+j+1))return false;
    }
    if(!sr_subject(q,w,l,e))return false;
    /* Explicit secondary subject is not licensed by an unrelated prior
     * mention; pronoun resolution belongs to the discourse provider. */
    (void)z;return true;
}
static bool sr_tense(const Knowledge *k,const SrQuery *q,const SrWord *w,int a,int p){
    if(q->predicate<0)return true;
    int l=sr_clause_left(w,a,p),aux=-1;
    for(int j=p-1;j>=l&&j>=p-5;j--){
        if(sr_aux(w[j].key)){aux=j;break;}
        if(!sr_suffix(w[j].key,"ly")&&w[j].verb&&j>l)break;
    }
    /* In a source clause, the predicate itself may be the auxiliary. */
    const SrWord *qa=q->aux>=0?q->w+q->aux:NULL,*qp=q->w+q->predicate;
    bool be=aux>=0&&!strcmp(w[aux].root,"be"),have=aux>=0&&!strcmp(w[aux].root,"have");
    bool prog=be&&sr_progressive(w+p),perfect=have&&sr_participle(k,w+p);
    if(!qa)return true;
    if(sr_in(qa->key,"may|might|can|could|should|would|will|must|shall"))return aux>=0&&!strcmp(w[aux].key,qa->key);
    if(!strcmp(qa->root,"be")&&q->predicate!=q->aux){
        if(sr_progressive(qp)&&!prog)return false;
        if(!sr_progressive(qp)&&(!be||!sr_participle(k,w+p))&&!sr_in(qp->root,"call|name"))return false;
    }
    if(!strcmp(qa->root,"have")&&q->predicate!=q->aux&&!perfect)return false;
    bool query_past=sr_in(qa->key,"did|was|were|had"),query_present=sr_in(qa->key,"do|does|is|are|am|has|have");
    bool source_past=aux>=0?sr_past(k,w+aux):sr_past(k,w+p);
    if(query_present&&source_past)return false;
    if(query_past&&!source_past&&sr_in(w[p].key,"is|are|am|has|have|do|does")){
        bool naming=false;for(int j=0;j<q->n;j++)if(sr_in(q->w[j].key,"name|title"))naming=true;
        if(!naming)return false;
    }
    return true;
}
static bool sr_asserted_event(const SrQuery *q,const SrWord *w,int a,int p){
    int l=sr_clause_left(w,a,p);
    for(int j=a;j<p;j++){
        bool attitude=sr_in(w[j].root,"want|wish|plan|intend|hope|expect|try|promise|agree|pretend|decide|propose|suggest|ask|order|tell|refuse|threaten|claim|allege|suppose|imagine|think|believe|report");
        if(attitude){
            bool embedded=false;
            for(int h=j+1;h<p;h++){
                if(sr_in(w[h].key,"but|yet|so|however")||sr_gap(w+h-1,w+h,";")){embedded=false;break;}
                if(sr_in(w[h].key,"to|that"))embedded=true;
            }
            if(j+1<p&&sr_progressive(w+p)&&sr_in(w[j].root,"want|expect|imagine|pretend"))embedded=true;
            if(embedded)return false;
        }
    }
    for(int j=l;j<p;j++){
        if(sr_in(w[j].key,"would|may|might|could|should|can|will|must|shall")&&(q->aux<0||strcmp(q->w[q->aux].key,w[j].key)))return false;
        if(sr_in(w[j].root,"want|wish|plan|intend|hope|expect|try|promise|agree|pretend|decide|propose|suggest|ask|order|tell|refuse|threaten")&&
           j+1<p&&!strcmp(w[j+1].key,"to"))return false;
    }
    return true;
}
static bool sr_post_arguments(const SrQuery *q,const SrWord *w,int p,int z){
    if(q->predicate<0||q->copular||q->kind==SR_WHAT||q->kind==SR_WHICH||(q->kind==SR_WHO&&!q->object&&!q->passive))return true;
    /* Every specified object/modifier after an overt predicate must be
     * present in that predicate's clause, rather than elsewhere in the text. */
    int e=sr_clause_right(w,p,z);
    for(int i=q->predicate+1;i<q->n;i++){
        if(sr_stop(q->w[i].key))continue;
        bool found=false;for(int j=p+1;j<e;j++)if(sr_match(q->w+i,w+j)){found=true;break;}
        if(!found)return false;
    }
    return true;
}
static bool sr_name_question(const SrQuery *q){
    for(int i=0;i<q->n;i++)if(sr_in(q->w[i].root,"name|title|call"))return true;
    return false;
}
static bool sr_name_value(const SrWord *w,int a,int z){
    if(a>=z)return false;
    if(!w[a].upper&&sr_in(w[a].key,"home|back|inside|outside|up|down|in|out|over|off|again|there|here|away|forward|together|loudly|quietly|aloud|today|yesterday|tomorrow"))return false;
    for(int j=a;j<z;j++)if(sr_in(w[j].key,"to|from|into|onto|toward|towards|by")||sr_aux(w[j].key))return false;
    return true;
}
static void sr_extract(const SrQuery *q,const SrWord *w,int a,int z,int p,double base,SrPick *pick){
    int right=p>=a?p+1:a;
    if(p>=a&&sr_in(w[p].key,"is|are|was|were")&&right<z&&sr_aux(w[right].key))right++;
    int b=sr_prev_bound(w,a,p>=a?p:z);
    bool relation=p>=a;
    if(q->kind==SR_WHO){
        if(!relation)return;
        if(!q->object&&!q->passive&&!sr_prep(q->w[q->n-1].key)){
            int e=p;while(e>b&&(sr_aux(w[e-1].key)||sr_in(w[e-1].key,"also|already|just|finally|then|often|never")))e--;
            if(sr_person_span(w,b,e)&&e-b<=8&&!(b>a&&sr_in(w[b-1].key,"by|for|to|with")))sr_offer(q,w,pick,b,e,base+5);
        }
        for(int j=right;j<z-1;j++)if(sr_in(w[j].key,"by|to|with|for")){
            if(sr_prep(q->w[q->n-1].key)&&strcmp(w[j].key,q->w[q->n-1].key))continue;
            int e=sr_np(w,j+1,z);if(sr_person_span(w,j+1,e))sr_offer(q,w,pick,j+1,e,base+((!strcmp(w[j].key,"by"))?6:3)-.08*(j-right));
        }
        if((q->object||q->passive||q->copular)&&!sr_prep(q->w[q->n-1].key)){int e=sr_np(w,right,z);if(sr_person_span(w,right,e))sr_offer(q,w,pick,right,e,base+4);}
        return;
    }
    if(q->kind==SR_WHERE||q->kind==SR_WHEN){
        for(int j=right;j<z;j++){
            bool pre=sr_prep(w[j].key);int c=pre?j+1:j;
            if(c>=z)continue;
            if(q->kind==SR_WHERE){
                if(pre&&!sr_in(w[j].key,"in|at|on|to|from|into|onto|near|inside|outside|under|over|behind|beside|between|among|across|through|around|toward|towards|within|above|below"))continue;
                if(!pre&&(j!=right||!sr_named_span(w,j,sr_np(w,j,z))))continue;
                if(pre&&sr_in(q->w[q->n-1].key,"from|to")&&strcmp(w[j].key,q->w[q->n-1].key))continue;
                if(sr_time(w+c)||sr_pronoun(w[c].key))continue;
                int e=sr_np(w,c,z);if(e<=c||(!sr_named_span(w,c,e)&&sr_person_span(w,c,e))||(!sr_named_span(w,c,e)&&!(pre&&sr_in(w[j].key,"in|at|on|to|from|into|onto|near|inside|outside|under|over|behind|beside|between|among|across|through|around|toward|towards|within|above|below")&&sr_article(w[c].key))))continue;
                sr_offer(q,w,pick,c,e,base+3+(pre?1:0)+(sr_named_span(w,c,e)?1.5:0)-.05*(j-right));
            }else{
                if(!sr_time(w+c))continue;
                if(w[c].num&&strlen(w[c].key)<4&&!(c+1<z&&sr_time(w+c+1)))continue;
                int e=c+1;while(e<z&&e<c+7&&(sr_time(w+e)||sr_in(w[e].key,"of|and"))&&!sr_gap(w+e-1,w+e,";:"))e++;
                while(e>c+1&&sr_in(w[e-1].key,"of|and"))e--;
                sr_offer(q,w,pick,c,e,base+3+(pre?1:0)-.05*(j-right));
            }
        }
        /* Leading temporal/location modifiers before an overt subject. */
        for(int j=a;j<right-1;j++)if(sr_in(w[j].key,"in|on|at|during|from|before|after")){
            int c=j+1,e=sr_np(w,c,p>=a?p:z);if(c<e&&sr_time(w+c)==(q->kind==SR_WHEN)&&sr_gap(w+e-1,w+e,","))sr_offer(q,w,pick,c,e,base+3);
        }
        return;
    }
    if(q->kind==SR_COUNT){
        for(int j=a;j<z;j++)if(sr_number(w+j)){
            int e=j+1;while(e<z&&(sr_number(w+e)||(!strcmp(w[e].key,"and")&&e+1<z&&sr_number(w+e+1))))e++;
            double s=base+3-.025*abs(j-right);
            if(sr_in(q->w[1].key,"old")){
                bool age_unit=e<z&&sr_in(w[e].root,"year|month|week|day");
                bool explicit_age=(j>a&&sr_in(w[j-1].root,"age"))||(e+1<z&&!strcmp(w[e+1].key,"old"));
                if(!age_unit&&!explicit_age){j=e-1;continue;}
            }
            if(sr_in(q->w[1].key,"far")&&!(e<z&&sr_in(w[e].root,"mile|kilometer|kilometre|metre|meter|foot|yard|inch"))){j=e-1;continue;}
            if(sr_in(q->w[1].key,"often")&&!(e<z&&sr_in(w[e].root,"time|day|week|month|year"))){j=e-1;continue;}
            if(q->target>=0){int t=-1;for(int h=e;h<z&&h<e+5;h++)if(sr_match(q->w+q->target,w+h)){t=h;break;}
                if(t<0){for(int h=j-1;h>=a&&h>=j-3;h--)if(sr_match(q->w+q->target,w+h)){t=h;break;}}if(t<0){j=e-1;continue;}s+=4-.2*abs(t-e);
            }else if(sr_in(q->w[1].key,"old|long|far|often")&&e<z&&sr_in(w[e].root,"year|month|day|hour|minute|week|mile|kilometer|metre|meter|time")){s+=3;e++;}
            else if(e<z&&sr_in(w[e].root,"dollar|pound|euro|yen|percent|cent"))e++;
            sr_offer(q,w,pick,j,e,s);j=e-1;
        }return;
    }
    if(q->kind==SR_WHY||q->kind==SR_HOW){
        if(q->kind==SR_WHY)for(int j=a+1;j<p;j++)if(sr_in(w[j].key,"so|therefore|thus|consequently")&&sr_gap(w+j-1,w+j,",;"))sr_offer(q,w,pick,a,j,base+6);
        for(int j=a;j<z-1;j++){
            bool reason=sr_in(w[j].key,"because|since")||(!strcmp(w[j].key,"due")&&!strcmp(w[j+1].key,"to"));
            bool purpose=!strcmp(w[j].key,"to")&&j>=right&&sr_verb_at(w,j+1,a,z);
            bool means=sr_in(w[j].key,"by|with|through|via|using");
            bool result=!strcmp(w[j].key,"so")&&!strcmp(w[j+1].key,"that");
            if(q->kind==SR_WHY&&(reason||purpose||result)){
                int c=j+1;if(!strcmp(w[j].key,"due")||result)c++;if(c<z&&!strcmp(w[c].key,"of"))c++;
                sr_offer(q,w,pick,c,sr_clause(w,c,z),base+(reason?6:3)-.02*abs(j-right));
            }
            if(q->kind==SR_HOW&&means&&j>=right){int c=j+1;sr_offer(q,w,pick,c,sr_clause(w,c,z),base+5-.05*(j-right));}
        }
        if(q->kind==SR_HOW&&relation&&p>a){const char *k=w[p-1].key;size_t l=strlen(k);if(l>3&&!strcmp(k+l-2,"ly"))sr_offer(q,w,pick,p-1,p,base+5);}
        if(q->kind==SR_HOW&&right<z&&relation){const char *k=w[right].key;size_t l=strlen(k);if(l>3&&!strcmp(k+l-2,"ly"))sr_offer(q,w,pick,right,right+1,base+4);}
        return;
    }
    if(!relation)return;
    if(q->aux<0&&q->kind==SR_WHAT){int e=p;while(e>b&&sr_aux(w[e-1].key))e--;if(e>b&&e-b<=10)sr_offer(q,w,pick,b,e,base+6);return;}
    /* Explicit answer-role labels from ordinary copular and naming clauses. */
    if(q->target>=0){
        for(int j=a;j<z;j++)if(sr_match(q->w+q->target,w+j)){
            int c=j+1;if(c<z&&sr_in(w[c].key,"of"))continue;
            if(c<z&&sr_aux(w[c].key)){c++;int e=sr_np(w,c,z);if(!sr_name_question(q)||sr_name_value(w,c,e))sr_offer(q,w,pick,c,e,base+6);}
            if(j>right&&sr_in(w[j-1].key,"as|named|called"))sr_offer(q,w,pick,j,sr_np(w,j,z),base+5);
            if(j>right&&!strcmp(w[j].root,"color")&&!sr_prep(w[j-1].key)&&!sr_aux(w[j-1].key))sr_offer(q,w,pick,j-1,j,base+5);
        }
    }
    if(right>=z)return;
    int c=right;
    while(c<z&&sr_in(w[c].key,"to|as|that|also|just|really|very|already|called|named"))c++;
    if(c==z)return;
    if(sr_name_question(q)){
        bool explicit_label=false;for(int j=sr_clause_left(w,a,p);j<c;j++)if(sr_in(w[j].root,"name|title|call"))explicit_label=true;
        if(!explicit_label)return;
    }
    if(q->kind==SR_WHAT&&q->predicate>=0&&!strcmp(q->w[q->predicate].root,"do")){
        sr_offer(q,w,pick,p,sr_clause(w,p,z),base+4);return;
    }
    if(q->target>=0&&!strcmp(q->w[q->target].root,"color")){
        if(c<z&&sr_in(w[c].root,"paint|color"))c++;
        if(c>=z||!sr_in(w[c].key,"red|orange|yellow|green|blue|indigo|violet|purple|pink|brown|white|black|gray|grey|silver|gold|golden|beige|tan|turquoise|teal|navy|cream|maroon|magenta|cyan|crimson|scarlet|amber|lavender|dark|light|pale|bright|deep"))return;
    }
    if(c>=z||sr_prep(w[c].key)||sr_join(w[c].key))return;
    int e=sr_np(w,c,z);
    if(q->predicate>=0&&sr_in(q->w[q->predicate].root,"say|tell|think|believe|decide|explain|want|ask|promise|remember|know")){
        if(c<z)e=sr_clause(w,c,z);
    }
    if(e>c&&(!sr_name_question(q)||sr_name_value(w,c,e)))sr_offer(q,w,pick,c,e,base+3);
}
bool reading_semantic_retrieval(const Knowledge *k,const char *body,const char *question,Evidence *out){
    if(!body||!question||!out)return false;
    SrQuery q;if(!sr_question(k,question,&q))return true;
    size_t bytes=strlen(body);if(!bytes||bytes>CHAT_DOCUMENT_MAX)return true;
    size_t cap=bytes+1;if(cap>SR_LIMIT)cap=SR_LIMIT;
    SrWord *w=calloc(cap,sizeof(*w));if(!w)return false;
    int n=sr_scan(k,body,w,(int)cap);if(n<=0){free(w);return true;}
    SrPick best={.a=-1,.z=-1};
    for(int a=0;a<n;){
        int z=a+1;while(z<n&&w[z].sentence==w[a].sentence)z++;
        int total=0,matched=0;double coverage=0;bool missing_name=false;
        for(int h=0;h<q.na;h++){
            int u=q.anchors[h];if(u==q.predicate)continue;
            int match=0;for(int j=a;j<z;j++){int r=sr_match(q.w+u,w+j);if(r>match)match=r;}
            total++;if(match){matched++;coverage+=match;}else if(q.w[u].upper&&u>0)missing_name=true;
        }
        if(missing_name||matched*2<total||(!matched&&total>0)||!sr_subject(&q,w,a,z)||sr_neg(w,a,z)||!sr_assertive(w,a,z,n)){a=z;continue;}
        double base=coverage+((matched==total)?2:0)-.25*(total-matched);
        best.offer_a=a;best.offer_z=z;
        if(q.predicate>=0){
            for(int p=a;p<z;p++){
                int pm=sr_match(q.w+q.predicate,w+p);
                if(q.kind==SR_WHAT&&!strcmp(q.w[q.predicate].root,"do")&&w[p].verb&&!sr_aux(w[p].key))pm=2;
                if(!pm&&q.kind==SR_WHERE&&q.copular&&sr_in(w[p].root,"lie|lay|stand|sit|rest|remain|stay|hang|locate"))pm=2;
                if(!pm)continue;
                if(!sr_verb_at(w,p,a,z)&&!sr_aux(w[p].key))continue;
                /* Subject placement is a relation constraint for explicit object questions. */
                if(q.subject>=0&&!sr_same_subject(&q,w,a,z,p))continue;
                if(!sr_tense(k,&q,w,a,p)||!sr_asserted_event(&q,w,a,p)||!sr_post_arguments(&q,w,p,z))continue;
                bool qualifier=false;for(int j=sr_clause_left(w,a,p);j<sr_clause_right(w,p,z);j++)if(sr_in(w[j].key,"former|previous|prospective|future|alleged|supposed|possible|planned|potential")){
                    bool requested=false;for(int h=0;h<q.n;h++)if(!strcmp(w[j].key,q.w[h].key))requested=true;if(!requested)qualifier=true;
                }
                if(qualifier)continue;
                if(q.kind==SR_WHICH&&q.target>=0){bool class_match=false;for(int j=p+1;j<z;j++)if(sr_match(q.w+q.target,w+j))class_match=true;if(!class_match)continue;}
                sr_extract(&q,w,a,z,p,base+pm*2,&best);
                if(q.kind==SR_WHY&&z+2<n&&sr_in(w[z].key,"this|that|it")&&sr_aux(w[z+1].key)&&!strcmp(w[z+2].key,"because")){int e=z+3;while(e<n&&w[e].sentence==w[z].sentence)e++;sr_offer(&q,w,&best,z+3,e,base+pm*2+6);}
                if(q.kind==SR_WHY&&a>0&&sr_in(w[a].key,"therefore|thus|consequently")){int c=a-1;while(c>0&&w[c-1].sentence==w[a-1].sentence)c--;sr_offer(&q,w,&best,c,a,base+pm*2+6);}
            }
        }else if(total>=1&&matched==total)sr_extract(&q,w,a,z,-1,base,&best);
        a=z;
    }
    bool ok=true;
    if(best.a>=0&&!best.conflict){
        int a=best.a,z=best.z;if(q.kind!=SR_WHY&&q.kind!=SR_HOW&&q.kind!=SR_COUNT&&q.kind!=SR_WHEN&&a+1<z&&sr_in(w[a].key,"the|a|an"))a++;
        int s=a,e=z;while(s>0&&w[s-1].sentence==w[a].sentence)s--;while(e<n&&w[e].sentence==w[z-1].sentence)e++;
        if(best.context_a<s)s=best.context_a;
        if(best.context_z>e)e=best.context_z;
        char *value=chat_slice(w[a].a,(size_t)(w[z-1].z-w[a].a));char *proof=chat_slice(w[s].a,(size_t)(w[e-1].z-w[s].a));
        ok=value&&proof&&evidence_add(out,value,"提示資料の全文意味・文節座標",proof,"reading-semantic-retrieval-v1");free(value);free(proof);
    }
    free(w);return ok;
}

/* Request-only HDS bridge. Reuse existing complete-clause inversion grammar.
 * Lexical retrieval observes coverage; DocGraph supplies the typed roles.
 * No ranked source sentence is turned into an answer by this operator. */
static bool sr_hm_token(const SrWord*a,const SrWord*b){
    size_t n=(size_t)(a->z-a->a);
    if(n!=(size_t)(b->z-b->a))return false;
    for(size_t j=0;j<n;j++)if(tolower((unsigned char)a->a[j])!=tolower((unsigned char)b->a[j]))return false;
    return true;
}
static bool sr_hm_role(const Knowledge*k,const SrQuery*q,const char*s,bool*used){
    SrWord v[SR_QMAX];int n=sr_scan(k,s,v,SR_QMAX);if(n<1)return false;
    bool found=false;
    for(int j=0;j+n<=q->n;j++){
        bool same=true;
        for(int x=0;x<n;x++)if(!sr_hm_token(q->w+j+x,v+x))same=false;
        if(same){found=true;for(int x=0;x<n;x++)used[j+x]=true;}
    }
    return found;
}
static bool sr_hm_aux(const HmFrame*f,const char*s){
    if(sr_in(s,"did|was|were"))return f->tense==HM_PAST;
    if(sr_in(s,"do|does|is|are|am"))return f->tense==HM_PRESENT;
    if(sr_in(s,"has|have"))return f->tense==HM_PRESENT&&(chat_equal(f->predicate,"have")||(f->aspect&HM_PERFECT));
    if(!strcmp(s,"had"))return f->tense==HM_PAST&&(chat_equal(f->predicate,"have")||(f->aspect&HM_PERFECT));
    if(sr_in(s,"be|been|being"))return (f->aspect&(HM_PERFECT|HM_PROGRESS|HM_PASSIVE))!=0;
    if(f->modal&&chat_equal(f->modal,s))return true;
    return !strcmp(s,"will")&&f->tense==HM_FUTURE;
}
static bool sr_hm_stranded(const char*s,int role){
    return (role==HM_ORIGIN&&!strcmp(s,"from"))||
        ((role==HM_DESTINATION||role==HM_RECIPIENT)&&!strcmp(s,"to"))||
        (role==HM_INSTRUMENT&&sr_in(s,"with|by"))||
        (role==HM_PLACE&&sr_in(s,"in|on|at|near"));
}
static bool sr_hm_accounted(const Knowledge*k,const SrQuery*q,bool wh,const HmRequest*r){
    const HmFrame*f=&r->frame;bool used[SR_QMAX]={0};
    if(!f->predicate||q->n<2||(wh?r->polar:!r->polar))return false;
    int pred=q->predicate;
    if(!wh){
        pred=0;
        for(int j=1;j<q->n;j++)if(!sr_aux(q->w[j].key)&&sr_verb_at(q->w,j,1,q->n)&&!q->w[j].upper){pred=j;break;}
    }
    if(pred<0||pred>=q->n||
        !(chat_equal(f->predicate,q->w[pred].root)||hm_predicate_same(k,f->predicate,q->w[pred].root)))return false;
    if(wh){
        if(q->kind==SR_WHERE&&r->ask!=HM_PLACE&&r->ask!=HM_ORIGIN&&r->ask!=HM_DESTINATION)return false;
        if(q->kind==SR_WHEN&&r->ask!=HM_TIME)return false;
        if(q->kind==SR_WHY&&r->ask!=HM_CAUSE&&r->ask!=HM_PURPOSE)return false;
        used[0]=true;
        if(q->start>1){
            if(q->kind==SR_COUNT){if(!r->measure&&!r->count)return false;}
            else if(!r->class_name||!chat_equal(r->class_name,q->w[1].key))return false;
            used[1]=true;
        }
        if(r->class_name&&!sr_hm_role(k,q,r->class_name,used))return false;
    }
    for(size_t role=0;role<HM_ROLES;role++)if(f->role[role]&&!sr_hm_role(k,q,f->role[role],used))return false;
    if(f->qualifier&&!sr_hm_role(k,q,f->qualifier,used))return false;
    bool predicate=false;
    for(int j=wh?q->start:0;j<q->n;j++)if(!used[j]&&
        (chat_equal(f->predicate,q->w[j].root)||hm_predicate_same(k,f->predicate,q->w[j].root))){
        used[j]=true;predicate=true;break;
    }
    if(!predicate)return false;
    for(int j=0;j<q->n;j++)if(!used[j]){
        const char*s=q->w[j].key;
        if(sr_aux(s)&&sr_hm_aux(f,s))used[j]=true;
        else if(!strcmp(s,"not")&&f->negative)used[j]=true;
        else if(wh&&j+1==q->n&&sr_hm_stranded(s,r->ask))used[j]=true;
        if(!used[j])return false;
    }
    return true;
}
bool hm_retrieval_requests(const Knowledge*k,const char*question,HmRequests*out){
    if(!k||!question||!out)return false;
    char*variants[16]={0};size_t n=reading_exp5_query_embed(k,question,variants,16);
    HmRequests accepted={0};bool ok=true;
    /* Competing inversion hypotheses are not interchangeable. */
    if(n==1){
        SrQuery q={0};bool wh=sr_question(k,variants[0],&q);
        bool finite=!wh&&q.n>=2&&sr_aux(q.w[0].key);
        if(wh||finite){
            HmRequests r={0};ok=hm_request_docgraph(k,NULL,variants[0],&r);
            for(size_t z=0;z<r.n&&ok&&!r.limited;z++){
                HmRequest x=r.v[z];if(!sr_hm_accounted(k,&q,wh,&x))continue;
                /* A normalized clause is a syntax hypothesis, not a
                 * substitute for the original request text. */
                x.frame.source=(char*)question;
                ok=hm_request_add(&accepted,&x);
            }
            hm_requests_free(&r);
        }
    }
    for(size_t j=0;j<n;j++)free(variants[j]);
    if(ok&&accepted.n==1&&!accepted.limited)ok=hm_request_add(out,&accepted.v[0]);
    hm_requests_free(&accepted);return ok;
}
