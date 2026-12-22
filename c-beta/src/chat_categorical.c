/* SPDX-License-Identifier: Apache-2.0 */
#include "chat_internal.h"
static bool at(const char *s,const char *p){
    while(*p){if(!*s||tolower((unsigned char)*s++)!=tolower((unsigned char)*p++))return false;}return true;
}
static const char *loc(const char *s,const char *p){for(;*s;s++)if(at(s,p))return s;return NULL;}
static bool end(const char *s,const char *p){size_t n=strlen(s),m=strlen(p);return n>=m&&at(s+n-m,p);}
static bool quantified(const char *s,bool en){
    return en?(at(s,"all ")||at(s,"no ")):(at(s,"すべての")||at(s,"全ての")||at(s,"どの"));
}
static bool clean(const char *s){
    const char *const markers[]={" and "," or "," but "," because "," if "," except "," not all ","「","『","\"","（","(", "かつ","または","けれど","なので","ただし","以外","とは限らない","とは言えない","と思う"};
    for(size_t i=0;i<sizeof(markers)/sizeof(*markers);i++)if(loc(s,markers[i]))return false;
    return true;
}
static bool explicit_instance(const char *s,bool en){
    if(en)return loc(s," is a ")||loc(s," is an ")||loc(s," is not a ")||loc(s," is not an ");
    return loc(s,"の一種")||loc(s,"に属")||end(s,"である")||end(s,"です")||end(s,"ではない")||end(s,"ではありません");
}
static bool category_known(const LogicTask *t,const char *s){
    for(size_t i=0;i<t->n;i++)if(t->premises[i].universal&&(chat_equal(t->premises[i].subject,s)||chat_equal(t->premises[i].predicate,s)))return true;
    return false;
}
static bool append(const Knowledge *k,LogicTask *t,const char *literal,const char *doc,bool universal){
    if(t->n==LOGIC_MAX||!literal||!clean(literal))return true;
    if(universal!=quantified(literal,t->english)||(!universal&&!explicit_instance(literal,t->english)))return true;
    LogicTerm x={0};if(!logic_term_parse(k,literal,t->english,false,&x))return true;
    if(x.universal!=universal||(!universal&&!category_known(t,x.predicate))){logic_term_free(&x);return true;}
    free(x.source);x.source=chat_dup(doc);if(!x.source){logic_term_free(&x);return false;}
    t->premises[t->n++]=x;return true;
}
static bool load(const Knowledge *k,const MeaningGraph *g,LogicTask *t,bool en){
    *t=(LogicTask){0};t->english=en;t->handled=t->valid=true;
    /* Quantified rules establish the category vocabulary first. Do not turn
       arbitrary copular properties into category membership. */
    for(size_t pass=0;pass<2;pass++)for(size_t i=0;i<g->count;i++){
        const MeaningRecord *r=&g->records[i];if(r->withdrawn||r->english!=en||r->relation!=ME_ASSERT||!r->literal)continue;
        if(!append(k,t,r->literal,r->source,pass==0)){logic_free(t);return false;}
    }
    return true;
}
static bool has_rules(const LogicTask *t){for(size_t i=0;i<t->n;i++)if(t->premises[i].universal)return true;return false;}
static bool values(const Evidence *e,bool *yes,bool *no){
    *yes=*no=false;for(size_t i=0;i<e->n;i++){if(chat_equal(e->e[i].value,"成立"))*yes=true;else if(chat_equal(e->e[i].value,"反証"))*no=true;}return *yes||*no;
}
static bool explain(MeaningAnswer *a,const LogicTask *t,const Evidence *e,const char *target,bool continuation,const Evidence *conflicts){
    bool conflicted=conflicts->n>0;
    bool yes,no;if(!values(e,&yes,&no))return true;
    ChatBuf b={0},d={0};a->conflict|=(yes&&no)||conflicted;
    if((yes&&no)||conflicted)cb_fmt(&b,t->english?"The category premises conflict; I cannot establish \"%s\" without resolving them.":"分類の前提に競合があり、「%s」を確定できません。",target);
    else if(yes)cb_fmt(&b,t->english?(continuation?"Combining your earlier category statements with the new membership, %s.":"Under the stated category premises, %s."):(continuation?"以前の分類条件と今の発言を組み合わせると、「%s」と結論できます。":"提示された分類の前提から「%s」と結論できます。"),target);
    else cb_fmt(&b,t->english?"The category premises entail the negation of \"%s\".":"提示された分類の前提から「%s」の否定が成立します。",target);
    cb_add(&b,t->english?"\nSupporting premises:":"\n根拠となる発言：");
    for(size_t i=0;i<e->n;i++){if(d.n)cb_add(&d,"\n");cb_add(&d,e->e[i].document);cb_fmt(&b,"\n- %s",e->e[i].document);}
    for(size_t i=0;i<conflicts->n;i++){
        if(!d.s||!strstr(d.s,conflicts->e[i].document)){
            cb_add(&d,"\n");cb_add(&d,conflicts->e[i].document);cb_fmt(&b,"\n- %s",conflicts->e[i].document);
        }
    }
    cb_add(&b,t->english?"\nThe result is conditional on the supplied premises.":"\n会話中に提示された前提の範囲での結論です。");
    return meaning_answer_add(a,&b,&d);
}
/* A contradictory intermediate category is not allowed to justify a
 * definitive conclusion. Conservatively block if *any* reachable category
 * for the queried individual is inconsistent, even if another independent
 * proof might survive. */
static bool inconsistent(LogicTask *t,Evidence *conflicts){
    LogicTerm q=t->question;bool ok=true;
    for(size_t i=0;i<t->n&&ok&&!conflicts->n;i++)if(t->premises[i].universal){
        const char *terms[]={t->premises[i].subject,t->premises[i].predicate};
        for(size_t j=0;j<2&&ok&&!conflicts->n;j++){
            t->question=q;t->question.predicate=(char*)terms[j];t->question.negative=false;
            Evidence e={0};ok=logic_evidence(t,&e);bool y,n;(void)values(&e,&y,&n);if(y&&n)for(size_t z=0;z<e.n&&ok;z++)ok=evidence_add(conflicts,e.e[z].value,e.e[z].origin,e.e[z].document,e.e[z].version);evidence_free(&e);
        }
    }
    t->question=q;return ok;
}
static char *display(const Knowledge *k,const LogicTerm *q,bool en){
    const char *s=kb_label(k,"entity",q->subject,en),*p=kb_label(k,"entity",q->predicate,en);
    ChatBuf b={0};
    if(en&&q->universal)cb_fmt(&b,q->negative?"no %s are members of %s":"every %s is a member of %s",s,p);
    else if(!en&&q->universal)cb_fmt(&b,q->negative?"どの%sも%sに属さない":"すべての%sは%sに属する",s,p);
    else if(en)cb_fmt(&b,q->negative?"%s is not a member of %s":"%s is a member of %s",s,p);
    else cb_fmt(&b,q->negative?"%sは%sに属さない":"%sは%sに属する",s,p);
    return cb_take(&b);
}
bool categorical_continue(const Knowledge *k,const MeaningGraph *g,const ConvPlan *p,MeaningAnswer *a){
    *a=(MeaningAnswer){0};a->english=p->english;
    if(p->contextual||p->ambiguous||p->act!=CV_RESPOND||p->count!=1||p->frames[0].relation!=CV_REPORT)return true;
    LogicTask t={0};if(!load(k,g,&t,p->english))return false;
    const ConvFrame *f=&p->frames[0];size_t n=t.n;
    if(!has_rules(&t)||quantified(f->left,p->english)){logic_free(&t);return true;}
    if(!append(k,&t,f->left,f->document,false)){logic_free(&t);return false;}
    if(t.n==n){logic_free(&t);return true;}
    const LogicTerm *inst=&t.premises[n];t.question=(LogicTerm){chat_dup(inst->subject),chat_dup(inst->predicate),chat_dup(f->document),false,false};
    bool ok=t.question.subject&&t.question.predicate&&t.question.source;Evidence conflicts={0};
    if(ok)ok=inconsistent(&t,&conflicts);
    for(size_t i=0;i<n&&ok&&a->count<MEAN_RESULTS;i++)if(t.premises[i].universal){
        const LogicTerm *r=&t.premises[i];if(chat_equal(r->predicate,inst->predicate))continue;
        char *x=chat_dup(r->predicate);if(!x){ok=false;break;}free(t.question.predicate);t.question.predicate=x;t.question.negative=false;
        Evidence e={0};ok=logic_evidence(&t,&e);bool relevant=false;
        /* Reject a conclusion whose retained proof does not use the current
           statement. It belongs to a prior dialogue turn. */
        for(size_t j=0;j<e.n;j++)if(strstr(e.e[j].document,f->document))relevant=true;
        bool y,no;if(ok&&relevant&&values(&e,&y,&no)){
            char *target=display(k,&t.question,t.english);ok=target&&explain(a,&t,&e,target,true,&conflicts);free(target);
        }
        evidence_free(&e);
    }
    a->handled=a->count>0;a->truncated|=t.n==LOGIC_MAX;a->complete=a->handled&&!a->conflict&&!a->truncated;
    evidence_free(&conflicts);logic_free(&t);if(!ok)meaning_answer_free(a);return ok;
}
bool categorical_query(const Knowledge *k,const MeaningGraph *g,const char *input,MeaningAnswer *a){
    *a=(MeaningAnswer){0};a->english=chat_is_english(input);const char *p=input;
    if(a->english){
        const char *const scope[]={"based on our discussion, ","from our discussion, ","given our premises, ","based on what i said, "};
        bool scoped=false;for(size_t i=0;i<sizeof(scope)/sizeof(*scope);i++)if(at(p,scope[i])){p+=strlen(scope[i]);scoped=true;break;}
        if(!scoped)return true;
    }else{
        const char *const scope[]={"これまでの話から","これまでの前提から","会話の前提から","今までの前提から","この会話から","これまでの会話から"};
        bool scoped=false;for(size_t i=0;i<sizeof(scope)/sizeof(*scope);i++)if(at(p,scope[i])){p+=strlen(scope[i]);scoped=true;break;}
        if(!scoped)return true;
        while(at(p,"、")||*p==' ')p+=at(p,"、")?3:1;
    }
    if(!clean(p))return true;
    LogicTask t={0};if(!load(k,g,&t,a->english))return false;if(!has_rules(&t)){logic_free(&t);return true;}
    char *q=chat_dup(p);if(!q){logic_free(&t);return false;}
    if(!a->english){
        const char *const tail[]={"と結論づけられる？","と結論できる？","と言える？","といえる？","と判断できる？"};
        for(size_t i=0;i<sizeof(tail)/sizeof(*tail);i++)if(end(q,tail[i])){
            q[strlen(q)-strlen(tail[i])]=0;ChatBuf b={0};cb_add(&b,q);
            if(!end(q,"である")&&!end(q,"ではない")&&!end(q,"に属する")&&!end(q,"の一種"))cb_add(&b,"です");
            cb_add(&b,"か？");char *z=cb_take(&b);free(q);q=z;break;
        }
    }
    if(!q){logic_free(&t);return false;}
    bool parsed=logic_term_parse(k,q,t.english,true,&t.question);free(q);
    if(!parsed||!category_known(&t,t.question.predicate)){logic_free(&t);return true;}
    a->handled=true;a->missing_en="The recorded category premises do not establish that conclusion.";a->missing_ja="会話中の分類前提からは、その結論を導けません。";
    Evidence conflicts={0},e={0};bool ok=inconsistent(&t,&conflicts);
    if(ok)ok=logic_evidence(&t,&e);
    if(ok&&e.n){
        char *target=display(k,&t.question,t.english);ok=target&&explain(a,&t,&e,target,false,&conflicts);free(target);
    }
    a->truncated|=t.n==LOGIC_MAX;a->complete=a->count>0&&!a->conflict&&!a->truncated;
    evidence_free(&e);evidence_free(&conflicts);logic_free(&t);if(!ok)meaning_answer_free(a);return ok;
}
