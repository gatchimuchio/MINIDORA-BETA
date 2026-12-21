/* SPDX-License-Identifier: Apache-2.0 */
#include "chat_internal.h"
_Static_assert(REL_ARGS==EV_ROLES,"role dimensions must agree");
/* The parser produces scoped propositions. The solver has no dependency on
 * text, name, relation vocabulary, or a benchmark. Rules are range restricted
 * and explicit negation is independent of positive evidence. */
static bool at(const char *s,const char *q){while(*q){if(!*s||tolower((unsigned char)*s++)!=tolower((unsigned char)*q++))return false;}return true;}
static const char *find(const char *s,const char *q){for(;*s;s++)if(at(s,q))return s;return NULL;}
static bool cut(char *s,const char *q){size_t a=strlen(s),b=strlen(q);if(a<b||!at(s+a-b,q))return false;s[a-b]=0;return true;}
static void trim_in(char *s){char *p=chat_trim(s);if(p){memmove(s,p,strlen(p)+1);free(p);}}
static void clean(char *s){trim_in(s);while(cut(s,"?")||cut(s,"？")||cut(s,".")||cut(s,"。")||cut(s,"!")||cut(s,"！"))trim_in(s);}
static int symbol(RelProgram *p,const char *s){
    if(!s||!*s||strlen(s)>CHAT_TEXT_MAX)return 0;
    for(size_t i=0;i<p->symbols;i++)if(chat_equal(p->symbol[i],s))return (int)i+1;
    if(p->symbols==REL_SYMBOLS)return 0;
    char *v=chat_dup(s);if(!v)return 0;
    p->symbol[p->symbols++]=v;return (int)p->symbols;
}
static const char *name(const RelProgram *p,int id){return id>0&&(size_t)id<=p->symbols?p->symbol[id-1]:"";}
static void program_free(RelProgram *p){if(p){for(size_t i=0;i<p->symbols;i++)free(p->symbol[i]);free(p);}}
void relation_free(RelTask *t){program_free(t->program);*t=(RelTask){0};}
static RelProgram *clone(const RelProgram *p){
    RelProgram *r=calloc(1,sizeof(*r));if(!r)return NULL;
    r->rules=p->rules;r->facts=p->facts;memcpy(r->rule,p->rule,sizeof(r->rule));memcpy(r->fact,p->fact,sizeof(r->fact));
    for(size_t i=0;i<p->symbols;i++){r->symbol[i]=chat_dup(p->symbol[i]);if(!r->symbol[i]){program_free(r);return NULL;}r->symbols++;}
    return r;
}
typedef enum {P_FACT,P_RULE,P_QUERY} ParseMode;
static bool interrogative(const char *s){return chat_equal(s,"who")||chat_equal(s,"what")||chat_equal(s,"whom")||chat_equal(s,"where")||chat_equal(s,"誰")||chat_equal(s,"だれ")||chat_equal(s,"何")||chat_equal(s,"どこ");}
static int variable(const char *s){
    /* Uppercase placeholders and explicitly co-referential noun phrases.
       A name such as X occurring in a supplied ground fact is a constant. */
    static const char *const vars[]={"X","Y","Z","W","U","V"};
    for(size_t i=0;i<6;i++)if(!strcmp(s,vars[i]))return -(int)(i+1);
    if(chat_equal(s,"someone")||chat_equal(s,"that person")||chat_equal(s,"anyone")||chat_equal(s,"ある人")||chat_equal(s,"その人"))return -1;
    if(chat_equal(s,"something")||chat_equal(s,"that object")||chat_equal(s,"that thing")||chat_equal(s,"ある物")||chat_equal(s,"その物"))return -2;
    if(chat_equal(s,"another person")||chat_equal(s,"the other person")||chat_equal(s,"別の人")||chat_equal(s,"その別の人"))return -3;
    return 0;
}
static int term(const Knowledge *k,RelProgram *p,const char *raw,ParseMode mode,bool en){
    char *s=chat_trim(raw);if(!s)return 0;clean(s);
    int v=mode==P_RULE?variable(s):mode==P_QUERY&&interrogative(s)?-1:0;
    if(!v&&en){
        const char *const a[]={"a ","an ","the "};for(size_t i=0;i<3;i++)if(at(s,a[i])){memmove(s,s+strlen(a[i]),strlen(s+strlen(a[i]))+1);break;}
        trim_in(s);
        v=mode==P_RULE?variable(s):mode==P_QUERY&&interrogative(s)?-1:0;
    }
    if(!v&&*s&&strlen(s)<=256)v=symbol(p,kb_alias(k,"entity",s));
    free(s);return v;
}
static int predicate(RelProgram *p,const char *prefix,const char *s){
    ChatBuf b={0};cb_fmt(&b,"%s%s",prefix,s);char *v=cb_take(&b);int id=v?symbol(p,v):0;free(v);return id;
}
static int rel_pred(const Knowledge *k,RelProgram *p,const char *raw,bool en){
    char *s=chat_trim(raw);if(!s)return 0;
    if(en){const char *const a[]={"the ","a ","an "};for(size_t i=0;i<3;i++)if(at(s,a[i])){memmove(s,s+strlen(a[i]),strlen(s+strlen(a[i]))+1);break;}}
    clean(s);int id=*s&&strlen(s)<=100?predicate(p,"rel:",kb_alias(k,"rel-term",s)):0;free(s);return id;
}
static bool binary(const Knowledge *k,RelProgram *p,RelAtom *a,int pred,const char *s,const char *o,ParseMode mode,bool en){
    a->predicate=pred;a->arg[0]=term(k,p,s,mode,en);a->arg[1]=term(k,p,o,mode,en);return pred&&a->arg[0]&&a->arg[1];
}
static bool has(const RelAtom *a){return a->predicate!=0;}
static bool copular_en(const Knowledge *k,RelProgram *p,char *s,ParseMode mode,RelAtom *a){
    char *subject=NULL,*tail=NULL;bool ok=false;
    /* Declarative or inverted yes/no forms with a clear relational boundary. */
    if(mode==P_QUERY&&at(s,"is ")){
        const char *x=s+3,*edge=NULL;size_t width=0;
        const char *const sep[]={" not "," the "," a "," an "," inside "," before "," part of "," in "};
        for(size_t i=0;i<sizeof(sep)/sizeof(*sep);i++){const char *z=find(x,sep[i]);if(z&&(!edge||z<edge)){edge=z;width=1;}}
        if(edge){subject=chat_slice(x,(size_t)(edge-x));tail=chat_dup(edge+width);}
    }else{
        const char *x=find(s," is ");size_t w=4;if(!x){x=find(s," are ");w=5;}
        if(x){subject=chat_slice(s,(size_t)(x-s));tail=chat_dup(x+w);}
    }
    if(!subject||!tail)goto done;
    trim_in(subject);trim_in(tail);
    if(at(tail,"not ")){a->negative=true;memmove(tail,tail+4,strlen(tail+4)+1);}
    const char *poss=find(subject,"'s ");size_t pw=3;if(!poss){poss=find(subject,"’s ");pw=strlen("’s ");}
    if(poss){
        * (subject+(poss-subject))=0;
        ok=binary(k,p,a,rel_pred(k,p,poss+pw,true),tail,subject,mode,true);goto done;
    }
    const char *const special[]={"inside ","before ","part of "};
    const char *const canonical[]={"inside","before","part"};
    for(size_t i=0;i<3;i++)if(at(tail,special[i])){
        ok=binary(k,p,a,rel_pred(k,p,canonical[i],true),subject,tail+strlen(special[i]),mode,true);goto done;
    }
    const char *owned=find(tail,"'s ");size_t ow=3;if(!owned){owned=find(tail,"’s ");ow=strlen("’s ");}
    if(owned){tail[owned-tail]=0;ok=binary(k,p,a,rel_pred(k,p,owned+ow,true),subject,tail,mode,true);goto done;}
    const char *of=find(tail," of ");
    if(of){
        char *r=chat_slice(tail,(size_t)(of-tail));if(!r)goto done;
        ok=binary(k,p,a,rel_pred(k,p,r,true),subject,of+4,mode,true);free(r);goto done;
    }
    /* A property/class assertion with a full noun phrase, not a free text
       command. It participates in a rule only under supplied premises. */
    ok=binary(k,p,a,predicate(p,"type:",at(tail,"a ")||at(tail,"an ")||at(tail,"the ")?"member":"state"),subject,tail,mode,true);
done:free(subject);free(tail);return ok;
}
static bool copular_ja(const Knowledge *k,RelProgram *p,char *s,ParseMode mode,RelAtom *a){
    if(cut(s,"ではありませんか")||cut(s,"ではないですか")||cut(s,"ではないか")||cut(s,"ではない")||cut(s,"ではありません")||cut(s,"でない"))a->negative=true;
    else if(!(cut(s,"であるか")||cut(s,"ですか")||cut(s,"である")||cut(s,"です")||cut(s,"だ")||cut(s,"なのか")))return false;
    trim_in(s);
    const char *wa=strstr(s,"は");if(!wa)wa=strstr(s,"が");if(!wa||wa==s||!wa[3])return false;
    char *sub=chat_slice(s,(size_t)(wa-s)),*obj=chat_dup(wa+3);if(!sub||!obj){free(sub);free(obj);return false;}
    bool ok=false;const char *no=strstr(sub,"の");
    if(no&&!strstr(no+3,"の")){
        sub[no-sub]=0;ok=binary(k,p,a,rel_pred(k,p,no+3,false),obj,sub,mode,false);
    }else if((no=strstr(obj,"の"))!=NULL&&!strstr(no+3,"の")){
        obj[no-obj]=0;ok=binary(k,p,a,rel_pred(k,p,no+3,false),sub,obj,mode,false);
    }else if(!no)ok=binary(k,p,a,predicate(p,"type:","member"),sub,obj,mode,false);
    free(sub);free(obj);return ok;
}
static bool event_atom(const Knowledge *k,RelProgram *p,const char *raw,ParseMode mode,RelAtom *a){
    EventFrame f={0};if(!event_parse(k,raw,&f))return false;
    bool ok=!f.modal&&(mode==P_QUERY||f.ask==-2);
    if(ok){
        char prefix[32];snprintf(prefix,sizeof(prefix),"event%d:",(int)f.tense);
        a->predicate=predicate(p,prefix,f.predicate);a->negative=f.negative;ok=a->predicate!=0;
        for(size_t i=0;i<REL_ARGS&&ok;i++){
            if(mode==P_QUERY&&(int)i==f.ask)a->arg[i]=-1;
            else if(f.role[i]){a->arg[i]=term(k,p,f.role[i],mode,f.english);ok=a->arg[i]!=0;}
        }
        /* Preserve every role in the atom. No time or actor is silently
           discarded. A query can explicitly bind a single missing role. */
    }
    event_frame_free(&f);return ok;
}
static bool parse_atom(const Knowledge *k,RelProgram *p,const char *raw,ParseMode mode,bool en,RelAtom *a){
    *a=(RelAtom){0};char *s=chat_trim(raw);if(!s)return false;clean(s);
    if(at(s,"all ")||at(s,"no ")||at(s,"すべての")||at(s,"全ての")||at(s,"どの")||find(s," must ")||find(s," should ")||find(s," might ")||strstr(s,"なければならない")){free(s);return false;}
    bool ok=false;
    if(en){
        if(mode==P_QUERY&&at(s,"where is ")&&s[9])ok=binary(k,p,a,rel_pred(k,p,"inside",true),s+9,"where",mode,true);
        /* Copular predicates before event matching (e.g. "is a teacher"). */
        if(!ok&&(find(s," is ")||find(s," are ")||(mode==P_QUERY&&at(s,"is "))))ok=copular_en(k,p,s,mode,a);
    }else{
        /* Japanese spatial phrases have a clear semantic relation even
           when the copular morphology differs from an entity property. */
        const char *const tails[]={"の中にある","の中にありますか","の前にある","の前にありますか","の一部である","の一部ですか"};
        const char *const pred[]={"inside","inside","before","before","part","part"};
        for(size_t i=0;i<6&&!ok;i++){
            char *c=chat_dup(s);if(!c)break;
            if(cut(c,tails[i])){const char *wa=strstr(c,"は");if(!wa)wa=strstr(c,"が");
                if(wa){c[wa-c]=0;ok=binary(k,p,a,rel_pred(k,p,pred[i],false),c,wa+3,mode,false);}}
            free(c);
        }
        if(!ok)ok=copular_ja(k,p,s,mode,a);
    }
    if(!ok){*a=(RelAtom){0};ok=event_atom(k,p,raw,mode,a);}
    free(s);if(!ok)*a=(RelAtom){0};return ok;
}
static unsigned varmask(const RelAtom *a){unsigned m=0;for(size_t i=0;i<REL_ARGS;i++)if(a->arg[i]<0&&a->arg[i]>=-REL_VARS)m|=1u<<(unsigned)(-a->arg[i]-1);return m;}
static bool atom_equal(const RelAtom *a,const RelAtom *b){return a->predicate==b->predicate&&a->negative==b->negative&&!memcmp(a->arg,b->arg,sizeof(a->arg));}
static bool append_fact(RelProgram *p,const RelFact *f,bool *added){
    *added=false;for(size_t i=0;i<p->facts;i++)if(atom_equal(&p->fact[i].atom,&f->atom))return true;
    if(p->facts==REL_FACTS)return false;
    p->fact[p->facts++]=*f;*added=true;return true;
}
static bool add_ground(RelProgram *p,RelAtom *a,const char *raw){
    if(!has(a)||varmask(a))return false;
    int source=symbol(p,raw);bool added=false;
    RelFact f={0};f.atom=*a;f.source=source;f.rule=-1;return source&&append_fact(p,&f,&added);
}
static bool add_rule(RelProgram *p,RelRule *r,const char *raw){
    if(!r->n||!has(&r->head)||p->rules==REL_RULES)return false;
    unsigned bound=0;for(size_t i=0;i<r->n;i++)bound|=varmask(&r->body[i]);
    if(varmask(&r->head)&~bound)return false; /* no unbound existential creation */
    r->source=symbol(p,raw);if(!r->source)return false;p->rule[p->rules++]=*r;return true;
}
static bool conditional(const char *s,bool en){return en?at(s,"if "):at(s,"もし")||strstr(s,"なら、")||strstr(s,"ならば、")||strstr(s,"であれば、");}
static bool parse_rule(const Knowledge *k,RelProgram *p,const char *raw,bool en){
    char *s=chat_trim(raw);if(!s)return false;clean(s);char *start=s;const char *sep=NULL;size_t width=0;
    if(en){
        if(!at(start,"if "))goto bad;
        start+=3;
        sep=find(start,", then ");width=7;if(!sep){sep=find(start," then ");width=6;}if(!sep){sep=strchr(start,',');width=1;}
    }else{
        if(at(start,"もし"))start+=strlen("もし");
        const char *const seps[]={"ならば、","であれば、","なら、","ならば","なら"};
        for(size_t i=0;i<5;i++)if((sep=strstr(start,seps[i]))!=NULL){width=strlen(seps[i]);break;}
    }
    if(!sep||sep==start||!sep[width])goto bad;
    if(find(start," or ")||find(start," unless ")||strstr(start,"または")||strstr(start,"あるいは")||strstr(start,"もしくは"))goto bad;
    char *body=chat_slice(start,(size_t)(sep-start));if(!body)goto bad;
    RelRule r={0};bool ok=true;
    const char *part=body;
    while(*part&&ok){
        const char *split=en?find(part," and "):strstr(part,"かつ");size_t z=en?5:strlen("かつ");
        if(!split&&!en){split=strstr(part,"、");z=3;}
        char *clause=split?chat_slice(part,(size_t)(split-part)):chat_dup(part);
        if(!clause||r.n==REL_BODY)ok=false;
        else{trim_in(clause);ok=parse_atom(k,p,clause,P_RULE,en,&r.body[r.n]);if(ok)r.n++;}
        free(clause);if(!split)break;part=split+z;
    }
    if(ok&&(find(sep+width," and ")||strstr(sep+width,"かつ")))ok=false;
    if(ok)ok=parse_atom(k,p,sep+width,P_RULE,en,&r.head)&&add_rule(p,&r,raw);
    free(body);free(s);return ok;
bad:free(s);return false;
}
static bool is_relation(const RelProgram *p,const RelAtom *a){const char *s=name(p,a->predicate);return at(s,"rel:")||at(s,"event");}
static bool add_schema(RelProgram *p){
    /* Only explicitly compositional mere containment and precedence.
       Ownership, kinship, causal responsibility, etc. are NOT transitive. */
    const char *const rel[]={"inside","before"};
    for(size_t i=0;i<2;i++){
        char key[32];snprintf(key,sizeof(key),"rel:%s",rel[i]);int id=0;
        for(size_t j=0;j<p->symbols;j++)if(chat_equal(p->symbol[j],key)){id=(int)j+1;break;}
        if(!id)continue;
        RelRule r={0};r.n=2;r.body[0]=(RelAtom){.predicate=id,.arg={-1,-2}};r.body[1]=(RelAtom){.predicate=id,.arg={-2,-3}};r.head=(RelAtom){.predicate=id,.arg={-1,-3}};
        char source[128];snprintf(source,sizeof(source),"関係定義 / relation schema: %s is transitive in the supplied static scope",rel[i]);
        if(!add_rule(p,&r,source))return false;
    }return true;
}
static const char *query_prefix(const char *s){
    const char *const q[]={"質問:","質問：","結論:","結論：","Question:","Conclusion:","なぜ","理由は","Why "};
    for(size_t i=0;i<sizeof(q)/sizeof(*q);i++)if(at(s,q[i]))return s+strlen(q[i]);
    return s;
}
static bool set_query(const Knowledge *k,RelTask *t,const char *s){
    char *q=chat_trim(query_prefix(s));if(!q)return false;
    if(at(q,"なぜ")||at(q,"Why ")){char *x=chat_trim(query_prefix(q));free(q);q=x;if(!q)return false;}
    /* Surface constraints are not part of the proposition. */
    const char *const styles[]={"、簡潔に","、箇条書きで"," briefly"," in bullet points"};
    char *copy=chat_dup(q);if(!copy){free(q);return false;}clean(copy);
    for(size_t i=0;i<4;i++)if(cut(copy,styles[i])){
        t->brief=i==0||i==2;t->bullet=!t->brief;
        ChatBuf z={0};cb_fmt(&z,"%s%s",copy,t->english?"?":"？");char *next=cb_take(&z);if(!next){free(copy);free(q);return false;}free(q);q=next;break;
    }free(copy);
    bool ok=parse_atom(k,t->program,q,P_QUERY,t->english,&t->query);free(q);
    t->ask=-1;int n=0;for(size_t i=0;i<REL_ARGS;i++)if(t->query.arg[i]<0){t->ask=(int)i;n++;}
    return ok&&n<=1;
}
static bool question_like(const char *s){
    if(query_prefix(s)!=s)return true;
    size_t n=strlen(s);
    if(n&&(s[n-1]=='?'||(n>=3&&!strcmp(s+n-3,"？"))))return true;
    const char *const q[]={"ですか","ますか","であるか","なのか"};
    for(size_t i=0;i<4;i++){size_t z=strlen(q[i]);if(n>=z&&!strcmp(s+n-z,q[i]))return true;}
    return false;
}
bool relation_parse(const Knowledge *k,const char *input,const RelTask *prior,RelTask *t){
    *t=(RelTask){0};t->english=chat_is_english(input);t->ask=-1;
    const char *const continuations[]={"この前提で、","同じ前提で、","この前提で:","同じ前提で:","Under the same premises, "};
    for(size_t i=0;i<5;i++)if(at(input,continuations[i])){
        if(!prior||!prior->valid||!prior->program)return true;
        t->handled=true;t->continuation=true;t->english=chat_is_english(input+strlen(continuations[i]));t->program=clone(prior->program);if(!t->program)return false;
        t->valid=set_query(k,t,input+strlen(continuations[i]));return true;
    }
    const char *s=input;const char *const marks[]={"前提:","前提：","仮定:","仮定：","Premises:","Assume:"};bool scoped=false;
    for(size_t i=0;i<6;i++)if(at(s,marks[i])){s+=strlen(marks[i]);scoped=true;break;}
    t->english=chat_is_english(s);
    /* Never consume arbitrary user prose as a premise. Only explicitly
       scoped data or a complete conditional argument is admitted. */
    /* A conditional may occur after its ground facts. For unmarked text,
       only complete argument sequences, not arbitrary narratives, activate. */
    if(!scoped&&!chat_contains(s,"if ")&&!chat_contains(s,"もし")&&!chat_contains(s,"なら、")&&!chat_contains(s,"ならば、"))return true;
    char *parts[REL_RULES+REL_BODY+1]={0};size_t n=lang_sentences(s,parts,sizeof(parts)/sizeof(*parts));
    if(!n)return true;
    bool has_question=question_like(parts[n-1]);
    if(!scoped&&(!has_question||n<2)){for(size_t i=0;i<n;i++)free(parts[i]);return true;}
    t->register_only=scoped&&!has_question;
    t->program=calloc(1,sizeof(*t->program));if(!t->program){for(size_t i=0;i<n;i++)free(parts[i]);return false;}
    bool feature=false,ok=true;
    for(size_t i=0;i<n-(has_question?1u:0u);i++){
        if(conditional(parts[i],t->english)){feature=true;if(!parse_rule(k,t->program,parts[i],t->english))ok=false;}
        else{
            RelAtom a={0};
            if(parse_atom(k,t->program,parts[i],P_FACT,t->english,&a)){
                feature|=is_relation(t->program,&a);if(!add_ground(t->program,&a,parts[i]))ok=false;
            }else ok=false;
        }
    }
    t->handled=feature;t->valid=feature&&ok&&(t->register_only||set_query(k,t,parts[n-1]))&&add_schema(t->program);
    /* A legacy unary argument must remain in the legacy unary path. */
    for(size_t i=0;i<n;i++)free(parts[i]);
    if(!feature)relation_free(t);
    return true;
}
/* Unification. Zero is an absent role, not a wildcard; query variable
 * positions can match any positive interned symbol. */
static bool unify(const RelAtom *a,const RelAtom *b,int bind[REL_VARS],bool polarity){
    if(a->predicate!=b->predicate||(polarity&&a->negative!=b->negative))return false;
    for(size_t i=0;i<REL_ARGS;i++){
        int x=a->arg[i],y=b->arg[i];
        if(x<0){if(y<=0||x < -REL_VARS)return false;int *v=&bind[-x-1];if(*v&&*v!=y)return false;*v=y;}
        else if(x!=y)return false;
    }return true;
}
typedef struct {RelProgram *p;size_t work,limit;bool exhausted;} Closure;
static void join(Closure *c,const RelRule *r,size_t rule,size_t pos,const int b[REL_VARS],int parents[REL_BODY],size_t snapshot,bool *changed){
    if(c->exhausted)return;
    if(pos==r->n){
        RelFact f={0};f.atom=r->head;f.source=r->source;f.rule=(int)rule;f.parent_count=r->n;memcpy(f.parent,parents,r->n*sizeof(int));
        for(size_t i=0;i<REL_ARGS;i++)if(f.atom.arg[i]<0){f.atom.arg[i]=b[-f.atom.arg[i]-1];if(!f.atom.arg[i]){c->exhausted=true;return;}}
        bool added=false;if(!append_fact(c->p,&f,&added))c->exhausted=true;*changed|=added;return;
    }
    for(size_t i=0;i<snapshot&&!c->exhausted;i++){
        if(++c->work>c->limit){c->exhausted=true;break;}
        int next[REL_VARS];memcpy(next,b,sizeof(next));
        if(unify(&r->body[pos],&c->p->fact[i].atom,next,true)){parents[pos]=(int)i;join(c,r,rule,pos+1,next,parents,snapshot,changed);}
    }
}
static bool closure(RelProgram *p){
    Closure c={p,0,200000,false};bool changed=true;
    while(changed&&!c.exhausted){changed=false;size_t snapshot=p->facts;
        for(size_t i=0;i<p->rules&&!c.exhausted;i++){int b[REL_VARS]={0},parents[REL_BODY]={0};join(&c,&p->rule[i],i,0,b,parents,snapshot,&changed);}
    }return !c.exhausted;
}
static bool proof(const RelProgram *p,int index,bool seen[REL_FACTS],ChatBuf *b){
    if(index<0||(size_t)index>=p->facts)return false;
    if(seen[index])return true;
    seen[index]=true;const RelFact *f=&p->fact[index];
    for(size_t i=0;i<f->parent_count;i++)if(!proof(p,f->parent[i],seen,b))return false;
    if(b->n)cb_add(b,"\n");
    return cb_add(b,name(p,f->source));
}
static bool evidence_proof(const RelProgram *p,int index,const char *label,Evidence *e){
    bool seen[REL_FACTS]={0};ChatBuf b={0};bool ok=proof(p,index,seen,&b);char *s=cb_take(&b);
    ok=ok&&s&&*s&&strlen(s)<=CHAT_TEXT_MAX&&evidence_add(e,label,"提示前提・関係推論",s,"relational-closure-v1");free(s);return ok;
}
bool relation_evidence(RelTask *t,Evidence *e){
    if(!t->valid)return true;
    RelProgram *p=t->program;
    if(!closure(p)){t->exhausted=true;return true;}
    if(t->register_only){
        ChatBuf b={0};for(size_t i=0;i<p->facts;i++)if(p->fact[i].rule<0)cb_fmt(&b,"%s%s",b.n?"\n":"",name(p,p->fact[i].source));
        for(size_t i=0;i<p->rules;i++)cb_fmt(&b,"%s%s",b.n?"\n":"",name(p,p->rule[i].source));
        char *raw=cb_take(&b);if(!raw)return false;
        if(strlen(raw)>CHAT_TEXT_MAX){free(raw);t->exhausted=true;return true;}
        bool ok=*raw&&evidence_add(e,"前提登録","会話限定の提示前提",raw,"relational-scope-v1");free(raw);return ok;
    }
    int yes=-1,no=-1,answer[REL_FACTS],contra[REL_FACTS];size_t n=0,cn=0;
    for(size_t i=0;i<p->facts;i++){
        int b[REL_VARS]={0};if(!unify(&t->query,&p->fact[i].atom,b,false))continue;
        bool positive=t->query.negative==p->fact[i].atom.negative;
        if(t->ask<0){if(positive&&yes<0)yes=(int)i;if(!positive&&no<0)no=(int)i;}
        else if(positive)answer[n++]=(int)i;else contra[cn++]=(int)i;
    }
    if(t->ask<0)return (yes<0||evidence_proof(p,yes,"成立",e))&&(no<0||evidence_proof(p,no,"反証",e));
    if(!n)return true;
    ChatBuf values={0},docs={0};bool seen[REL_FACTS]={0};size_t accepted=0;
    for(size_t i=0;i<n;i++){
        int v=p->fact[answer[i]].atom.arg[t->ask];bool conflict=false,dup=false;
        for(size_t j=0;j<cn;j++)if(p->fact[contra[j]].atom.arg[t->ask]==v)conflict=true;
        for(size_t j=0;j<i;j++)if(p->fact[answer[j]].atom.arg[t->ask]==v)dup=true;
        if(dup)continue;
        if(conflict)t->answer_conflict=true;
        if(accepted++)cb_add(&values,t->english?", ":"、");
        cb_add(&values,name(p,v));if(conflict)cb_add(&values,t->english?" (conflicting)":"（競合）");
        if(!proof(p,answer[i],seen,&docs))values.failed=true;
        if(conflict)for(size_t j=0;j<cn;j++)if(p->fact[contra[j]].atom.arg[t->ask]==v)if(!proof(p,contra[j],seen,&docs))values.failed=true;
    }
    char *v=cb_take(&values),*d=cb_take(&docs);
    bool ok=v&&d&&strlen(v)<=CHAT_TEXT_MAX&&strlen(d)<=CHAT_TEXT_MAX&&evidence_add(e,v,"提示前提・関係推論",d,"relational-bindings-v1");free(v);free(d);return ok;
}
static bool realize(ChatBuf *b,const Knowledge *k,const RelProgram *p,const RelAtom *a,bool en){
    const char *pred=name(p,a->predicate),*s=name(p,a->arg[0]),*o=name(p,a->arg[1]);
    if(at(pred,"type:")){
        if(!en)return cb_fmt(b,"%sは%s%s。",s,o,a->negative?"ではない":"である");
        const char *article=chat_equal(pred+5,"member")?(strchr("aeiouAEIOU",o[0])?"an ":"a "):"";
        return cb_fmt(b,"%s is %s%s%s.",s,a->negative?"not ":"",article,o);
    }
    if(at(pred,"rel:")){
        if(chat_equal(pred+4,"inside"))return en?cb_fmt(b,"%s is %sinside %s.",s,a->negative?"not ":"",o):cb_fmt(b,"%sは%sの中に%s。",s,o,a->negative?"ない":"ある");
        if(chat_equal(pred+4,"before"))return en?cb_fmt(b,"%s is %sbefore %s.",s,a->negative?"not ":"",o):cb_fmt(b,"%sは%sの前に%s。",s,o,a->negative?"ない":"ある");
        const char *r=kb_label(k,"rel-term",pred+4,en);
        return en?cb_fmt(b,"%s is %sthe %s of %s.",s,a->negative?"not ":"",r,o):cb_fmt(b,"%sは%sの%s%s。",s,o,r,a->negative?"ではない":"である");
    }
    if(at(pred,"event")){
        const char *colon=strchr(pred,':');if(!colon)return false;
        EventFrame f={0};f.predicate=(char*)(colon+1);f.tense=(EvTense)atoi(pred+5);f.negative=a->negative;f.ask=-2;
        for(size_t i=0;i<REL_ARGS;i++)if(a->arg[i])f.role[i]=(char*)name(p,a->arg[i]);
        return event_realize(b,k,&f,en);
    }
    return false;
}
static bool steps(ChatBuf *b,const Knowledge *k,const RelProgram *p,int index,bool visited[REL_FACTS],bool en,bool bullet,size_t *count){
    if(index<0||(size_t)index>=p->facts)return false;
    if(visited[index])return true;
    visited[index]=true;const RelFact *f=&p->fact[index];
    for(size_t i=0;i<f->parent_count;i++)if(!steps(b,k,p,f->parent[i],visited,en,bullet,count))return false;
    if(*count>=24)return true;
    (*count)++;
    cb_add(b,bullet?"\n- ":"\n");
    if(f->rule<0)cb_add(b,en?"Given: ":"前提として、");
    else if(f->parent_count==1)cb_add(b,en?"Applying the stated condition to that proposition: ":"この命題に提示条件を適用すると、");
    else cb_add(b,en?"The following bound conditions jointly satisfy the rule: ":"次の条件が同時に成立します。");
    if(f->parent_count>1){
        for(size_t j=0;j<f->parent_count;j++){if(j)cb_add(b,en?" Also, ":" また、");if(!realize(b,k,p,&p->fact[f->parent[j]].atom,en))return false;}
        cb_add(b,en?" Therefore, ":" したがって、");
    }
    return realize(b,k,p,&f->atom,en);
}
bool relation_render(ChatBuf *b,const Knowledge *k,const RelTask *t,const Evidence *e,const MdDecisionItem *d){
    bool en=t->english;
    if(!t->valid)return cb_add(b,en?"I could not bind every premise and condition unambiguously.":"すべての前提と条件を一意に意味構成できません。");
    if(t->exhausted)return cb_add(b,en?"The bounded relational search did not finish; no conclusion is asserted.":"関係探索が上限に達したため、結論を確定しません。");
    if(d->kind==MD_DECISION_UNKNOWN)return cb_add(b,en?"The supplied relations do not establish the conclusion. Lack of proof is not a disproof.":"提示された関係からは結論を導けません。未観測は反証ではありません。");
    if(t->register_only)return cb_add(b,en?"I have retained the supplied relations and conditions for this premise scope. What conclusion would you like to test?":"提示された関係と条件を、この会話内の前提として保持しました。確認したい結論を指定してください。");
    if(d->kind==MD_DECISION_CONFLICT)cb_add(b,en?"Both the conclusion and its negation follow. The premises conflict.":"結論とその否定の双方が導かれます。前提が競合しています。");
    else if(t->ask>=0&&d->value_count)cb_fmt(b,en?"From the supplied conditions: %s.":"提示条件から導かれる対象は%sです。",d->values[0]);
    else if(d->value_count){
        bool positive=chat_equal(d->values[0],"成立");RelAtom proposition=t->query;if(!positive)proposition.negative=!proposition.negative;
        cb_add(b,en?"From the supplied conditions, ":"提示条件から導出できます。");
        if(!realize(b,k,t->program,&proposition,en))return false;
    }
    /* Grounded discourse is realized from the accepted entailments, with
       the original proof sources kept separately. */
    if(!t->brief){
        bool visited[REL_FACTS]={0};size_t count=0;bool found_polarity[2]={0};
        for(size_t i=0;i<t->program->facts;i++){
            int bind[REL_VARS]={0};const RelFact *f=&t->program->fact[i];
            if(!unify(&t->query,&f->atom,bind,false))continue;
            bool positive=t->query.negative==f->atom.negative;
            if(t->ask<0){
                if(found_polarity[positive?1:0])continue;
                if(d->kind!=MD_DECISION_CONFLICT&&d->value_count&&positive!=chat_equal(d->values[0],"成立"))continue;
                found_polarity[positive?1:0]=true;
            }else if(!positive&&!t->answer_conflict)continue;
            if(!steps(b,k,t->program,(int)i,visited,en,t->bullet,&count))return false;
        }
        if(count==24)cb_add(b,en?"\nThe source proof below retains the evidence; step display is bounded.":"\n推論段階の表示は上限付きです。原根拠を以下に保持します。");
    }
    for(size_t i=0;i<d->value_count;i++)for(size_t j=0;j<e->n;j++)if(chat_equal(d->values[i],e->e[j].value))cb_fmt(b,en?"\nBasis (%s):\n%s":"\n根拠（%s）:\n%s",d->values[i],e->e[j].document);
    return !b->failed;
}
