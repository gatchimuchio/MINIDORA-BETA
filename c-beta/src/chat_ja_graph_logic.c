/* SPDX-License-Identifier: Apache-2.0 */
#include "chat_ja_graph.h"

/* 有限個の型付き述語・個体・匿名存在証人を保持する。
 * 全称則と個体事実を混同せず、含意から逆・裏を作らない。
 * 明示した単一前件の厳密な含意の対偶だけを構成する。
 * 情報不足は偽にしない。矛盾した証人を反例として使わない。 */
#define JL_SYMBOLS 96u
#define JL_LITERALS (2u*JL_SYMBOLS)
#define JL_ENTITIES 128u
#define JL_RULES 512u
#define JL_FACTS 1024u
#define JL_ANY JL_ENTITIES
#define JL_BAD JL_LITERALS

typedef struct{JqSpan atom;bool neg;} Literal;
typedef struct{Literal v[2];size_t n;bool either,xor;} Terms;
typedef enum{LQ_NONE,LQ_FACT,LQ_ALL,LQ_IFF,LQ_EXCLUSIVE,LQ_EXISTS} LogicOp;
typedef struct{LogicOp op;JqSpan entity;Terms lhs,rhs;bool neg,ambiguous,explicit_rule;} LogicQuery;
typedef struct{unsigned in[2],n,out,owner;JqSpan proof;} LRule;
typedef struct{unsigned owner,lit;JqSpan proof;} LFact;
typedef struct{unsigned owner,a,b;bool xor;JqSpan proof;} LDisj;
typedef struct{
    JqSpan atom[JL_SYMBOLS],entity[JL_ENTITIES],empty[JL_SYMBOLS];
    bool named[JL_ENTITIES];
    size_t atoms,entities,rules,facts,disj_count;
    LRule rule[JL_RULES];
    LFact fact[JL_FACTS];
    LDisj disj[JL_RULES];
    bool invalid,has_rules,has_exists;
} LModel;
typedef struct{bool seen[JL_LITERALS],rule[JL_LITERALS];JqSpan proof[JL_LITERALS];bool conflict;} LClosure;

static bool literal(JqSpan x,Literal*out){
    bool neg=false;
    (void)jg_copula(&x,&neg);
    if(!jg_atom(x))return false;
    *out=(Literal){x,neg};return true;
}
static bool same_lit(Literal a,Literal b){return a.neg==b.neg&&jq_eq(a.atom,b.atom);}
static bool terms(JqSpan x,Terms*out){
    *out=(Terms){0};
    JqSpan whole=x;bool neg_whole=false;
    if(jg_copula(&whole,&neg_whole)){
        if(!neg_whole)x=whole;
        else if(jg_has(x,"かつ")||jg_has(x,"または")||jg_has(x,"もしくは"))return false;
    }
    (void)jq_cut_suffix(&x,"であるもの");
    JqSpan a,b;bool both=false;
    bool negative_pair=jq_cut_suffix(&x,"のどちらでもない");
    if(jq_cut_suffix(&x,"の両方"))both=true;
    else if(jq_cut_suffix(&x,"のどちらか一方だけ")||jq_cut_suffix(&x,"のいずれか一方だけ")||jq_cut_suffix(&x,"のどちらか一方")||jq_cut_suffix(&x,"の一方だけ"))out->xor=true;
    if(jq_split(x,"かつ",&a,&b)||jq_split(x,"であり",&a,&b)){
        if(out->xor||negative_pair)return false;
    }else if(jq_split(x,"または",&a,&b)||jq_split(x,"もしくは",&a,&b)||jq_split(x,"あるいは",&a,&b)){
        out->either=true;
        if(both||negative_pair)return false;
    }else if((both||out->xor||negative_pair)&&jq_split(x,"と",&a,&b)){
        out->either=out->xor;
    }else{
        if(both||out->xor||negative_pair)return false;
        if(!literal(x,out->v))return false;
        out->n=1;return true;
    }
    if(!literal(a,out->v)||!literal(b,out->v+1)||same_lit(out->v[0],out->v[1]))return false;
    if(negative_pair){if(out->v[0].neg||out->v[1].neg)return false;out->v[0].neg=out->v[1].neg=true;}
    out->n=2;return true;
}
static bool prefix(JqSpan*s,const char*t){if(!jq_starts(*s,t))return false;s->a+=strlen(t);*s=jq_trim(*s);return true;}
static bool one(JqSpan s,Terms*out){*out=(Terms){0};if(!literal(s,out->v))return false;out->n=1;return true;}
static bool logical_parse(JqSpan s,LogicQuery*q,bool from_query){
    *q=(LogicQuery){0};
    if(!jq_len(s)||jg_modal(s))return false;
    JqSpan a,b,x=s;
    /* 厳密な含意に限る。単なる「もし」の発言を事実にはしない。 */
    (void)prefix(&x,"もし");
    if(jq_split(x,"ならば",&a,&b)||jq_split(x,"であれば",&a,&b)||jq_split(x,"なら",&a,&b)){
        (void)prefix(&b,"必ず");
        (void)prefix(&b,"、");
        if(!terms(a,&q->lhs)||!terms(b,&q->rhs)||q->rhs.either||q->rhs.xor||q->lhs.xor)return false;
        q->op=LQ_ALL;q->explicit_rule=true;return true;
    }
    if(!jg_topic(s,&a,&b))return false;
    /* 必要条件と十分条件は方向が逆である。 */
    x=a;
    bool iff=jq_cut_suffix(&x,"であるための必要十分条件")||jq_cut_suffix(&x,"の必要十分条件");
    bool needed=iff;
    if(!iff)needed=jq_cut_suffix(&x,"であるための必要条件")||jq_cut_suffix(&x,"の必要条件");
    bool enough=false;
    if(!needed)enough=jq_cut_suffix(&x,"であるための十分条件")||jq_cut_suffix(&x,"の十分条件");
    if(needed||enough){
        if(!one(x,&q->lhs)||!one(b,&q->rhs))return false;
        if(enough){Terms temp=q->lhs;q->lhs=q->rhs;q->rhs=temp;}
        q->op=iff?LQ_IFF:LQ_ALL;q->explicit_rule=true;return true;
    }
    x=a;
    if(jq_cut_suffix(&x,"である場合")){
        (void)prefix(&b,"必ず");
        if(!one(x,&q->lhs)||!terms(b,&q->rhs)||q->rhs.either||q->rhs.xor)return false;
        q->op=LQ_ALL;q->explicit_rule=true;return true;
    }
    if(jq_cut_suffix(&x,"であるために")){
        JqSpan rhs=b;
        if(jq_cut_suffix(&rhs,"が必要")||jq_cut_suffix(&rhs,"が必要である")||jq_cut_suffix(&rhs,"が必要です")){
            if(!one(x,&q->lhs)||!one(rhs,&q->rhs))return false;
            q->op=LQ_ALL;q->explicit_rule=true;return true;
        }
    }
    x=b;bool outerneg=false;bool copula=jg_copula(&x,&outerneg);
    if(!copula)x=b;
    if(jq_is(x,"排他的")||jq_is(x,"互いに排他的")||jq_is(x,"両立しない")||jq_is(x,"共存しない")||jq_is(x,"同時に成立しない")){
        if(outerneg||!jq_split(a,"と",&a,&b)||!one(a,&q->lhs)||!one(b,&q->rhs)||same_lit(q->lhs.v[0],q->rhs.v[0]))return false;
        q->op=LQ_EXCLUSIVE;q->explicit_rule=true;return true;
    }
    /* 「すべてのXはYではない」は全称否定と全称の否定を区別できない。
       明示した「どのXも」「Xであるもの」だけを否定全称として許す。 */
    x=a;bool all=prefix(&x,"すべての")||prefix(&x,"全ての")||prefix(&x,"全員の")||prefix(&x,"あらゆる");
    if(all){
        if(!one(x,&q->lhs)||!terms(b,&q->rhs)||q->rhs.either||q->rhs.xor)return false;
        for(size_t j=0;j<q->rhs.n;j++)if(q->rhs.v[j].neg)return false;
        q->op=LQ_ALL;q->explicit_rule=true;return true;
    }
    x=a;
    if(jq_cut_suffix(&x,"であるもの")||jq_cut_suffix(&x,"である者")){
        if(!one(x,&q->lhs)||!terms(b,&q->rhs)||q->rhs.either||q->rhs.xor)return false;
        q->op=LQ_ALL;q->explicit_rule=true;return true;
    }
    x=a;
    if(jq_cut_suffix(&x,"であるためには"))return false;
    x=a;
    if(prefix(&x,"ある")||prefix(&x,"一部の")){
        if(!one(x,&q->lhs)||!one(b,&q->rhs))return false;
        q->op=LQ_EXISTS;q->explicit_rule=true;return true;
    }
    /* 匿名存在証人と不存在命題を区別する。 */
    x=b;
    static const char*const yes[]={"存在する","存在します","いる","います","ある","あります","存在している","存在しています",NULL};
    static const char*const no[]={"一つも存在しない","一人も存在しない","存在しない","存在しません","いない","いません","ない","ありません",NULL};
    bool exneg=false,exists=false;
    if(jg_end(&x,no)&&!jq_len(x)){exists=true;exneg=true;}
    else{x=b;if(jg_end(&x,yes)&&!jq_len(x))exists=true;}
    if(exists){
        JqSpan z=a;
        if(jq_cut_suffix(&z,"であるもの")||jq_cut_suffix(&z,"である者")){}
        else if(jq_cut_suffix(&z,"のもの")||jq_cut_suffix(&z,"の者")){}
        if(!terms(z,&q->lhs)||q->lhs.either||q->lhs.xor)return false;
        q->op=LQ_EXISTS;q->neg=exneg;q->explicit_rule=true;return true;
    }
    /* 「Xであるもの」と「Y」の条件文を個体事実に落とさない。 */
    if(!jg_atom(a))return false;
    if(!terms(b,&q->rhs))return false;
    if(from_query&&!q->rhs.n)return false;
    q->entity=a;q->op=LQ_FACT;
    q->explicit_rule=q->rhs.n>1;
    return true;
}
/* どのXもYではない / XでYのものが存在する、の非主題格。 */
static bool special_parse(JqSpan s,LogicQuery*q){
    JqSpan a,b,x=s;
    if(prefix(&x,"どの")&&jq_split(x,"も",&a,&b)){
        *q=(LogicQuery){0};
        if(!one(a,&q->lhs)||!one(b,&q->rhs))return false;
        q->op=LQ_ALL;q->explicit_rule=true;return true;
    }
    x=s;
    bool neg=false;
    if(jg_end(&x,(const char*const[]){"であるものが存在する","であるものが存在します","である者が存在する","である者がいます",NULL})||
       (neg=jg_end(&x,(const char*const[]){"であるものが存在しない","であるものが存在しません","である者が存在しない","である者がいません",NULL}))){
        *q=(LogicQuery){0};
        if(!terms(x,&q->lhs)||q->lhs.either||q->lhs.xor)return false;
        q->op=LQ_EXISTS;q->neg=neg;q->explicit_rule=true;return true;
    }
    x=s;
    if(jq_split(x,"で",&a,&b)){
        JqSpan y=b;
        bool neg=false;
        if(jq_cut_suffix(&y,"のものが存在する")||jq_cut_suffix(&y,"のものが存在します")||jq_cut_suffix(&y,"のものは存在する")||jq_cut_suffix(&y,"であるものが存在する")||jq_cut_suffix(&y,"であるものが存在します")||jq_cut_suffix(&y,"のものがいる")||jq_cut_suffix(&y,"のものがいます")){}
        else if(jq_cut_suffix(&y,"のものが存在しない")||jq_cut_suffix(&y,"のものが存在しません")||jq_cut_suffix(&y,"のものがいない")||jq_cut_suffix(&y,"のものがいません"))neg=true;
        else return false;
        *q=(LogicQuery){0};
        if(!one(a,&q->lhs)||!one(y,&q->rhs))return false;
        q->op=LQ_EXISTS;q->neg=neg;q->explicit_rule=true;return true;
    }
    return false;
}
static bool jl_parse(JqSpan s,LogicQuery*q,bool query){
    if(jg_modal(s))return false;
    if(special_parse(s,q))return true;
    if(logical_parse(s,q,query))return true;
    return false;
}
JgScope jg_logic_scope(JqSpan s){
    LogicQuery q={0};if(!jl_parse(s,&q,true))return JG_SCOPE_NONE;
    if(q.op==LQ_EXISTS&&q.lhs.n==1&&!q.rhs.n)return JG_SCOPE_PROJECTION;
    return q.explicit_rule?JG_SCOPE_EXPLICIT:JG_SCOPE_PROJECTION;
}
static unsigned symbol(LModel*m,JqSpan a,bool create){
    for(size_t j=0;j<m->atoms;j++)if(jq_eq(m->atom[j],a))return (unsigned)j;
    if(!create)return JL_SYMBOLS;
    if(m->atoms==JL_SYMBOLS){m->invalid=true;return JL_SYMBOLS;}
    m->atom[m->atoms]=a;return (unsigned)m->atoms++;
}
static unsigned lit(LModel*m,Literal x,bool create){const unsigned i=symbol(m,x.atom,create);return i==JL_SYMBOLS?JL_BAD:i*2u+(unsigned)x.neg;}
static unsigned entity(LModel*m,JqSpan name,bool create,bool anonymous){
    if(!anonymous)for(size_t j=0;j<m->entities;j++)if(m->named[j]&&jq_eq(m->entity[j],name))return (unsigned)j;
    if(!create)return JL_ENTITIES;
    if(m->entities==JL_ENTITIES){m->invalid=true;return JL_ENTITIES;}
    m->entity[m->entities]=name;m->named[m->entities]=!anonymous;return (unsigned)m->entities++;
}
static void add_fact(LModel*m,unsigned who,unsigned l,JqSpan proof){
    if(who>=JL_ENTITIES||l==JL_BAD)return;
    for(size_t j=0;j<m->facts;j++)if(m->fact[j].owner==who&&m->fact[j].lit==l)return;
    if(m->facts==JL_FACTS){m->invalid=true;return;}
    m->fact[m->facts++]=(LFact){who,l,proof};
}
static void raw_rule(LModel*m,unsigned owner,unsigned a,unsigned b,unsigned n,unsigned out,JqSpan proof){
    if(a==JL_BAD||(n==2&&b==JL_BAD)||out==JL_BAD||owner>JL_ANY)return;
    for(size_t j=0;j<m->rules;j++){
        LRule*r=m->rule+j;
        if(r->owner==owner&&r->n==n&&r->out==out&&r->in[0]==a&&(n==1||r->in[1]==b))return;
    }
    if(m->rules==JL_RULES){m->invalid=true;return;}
    m->rule[m->rules++]=(LRule){{a,b},n,out,owner,proof};
}
static void rule(LModel*m,unsigned owner,unsigned a,unsigned b,unsigned n,unsigned out,JqSpan proof){
    raw_rule(m,owner,a,b,n,out,proof);
    if(n==1&&a!=JL_BAD&&out!=JL_BAD)raw_rule(m,owner,out^1u,0,1,a^1u,proof);
    m->has_rules=true;
}
static void implication(LModel*m,Terms a,Terms b,JqSpan proof){
    unsigned in[2]={JL_BAD,JL_BAD};
    for(size_t j=0;j<a.n;j++)in[j]=lit(m,a.v[j],true);
    for(size_t j=0;j<b.n;j++){
        unsigned goal=lit(m,b.v[j],true);
        if(a.n==2&&a.either){rule(m,JL_ANY,in[0],0,1,goal,proof);rule(m,JL_ANY,in[1],0,1,goal,proof);}
        else rule(m,JL_ANY,in[0],in[1],(unsigned)a.n,goal,proof);
    }
}
static void source_fact(LModel*m,const LogicQuery*q,JqSpan proof){
    unsigned owner=entity(m,q->entity,true,false);
    if(owner>=JL_ENTITIES)return;
    unsigned a=lit(m,q->rhs.v[0],true);
    unsigned b=q->rhs.n==2?lit(m,q->rhs.v[1],true):JL_BAD;
    if(q->rhs.n==2&&(q->rhs.either||q->rhs.xor)){
        /* P∨Q から P、Q のいずれも選ばない。¬P→Q、¬Q→Pのみ追加。
           明示排他なら P→¬Q、Q→¬P も同じ個体座標で保持。 */
        if(a!=JL_BAD&&b!=JL_BAD){
            if(m->disj_count==JL_RULES){m->invalid=true;return;}
            m->disj[m->disj_count++]=(LDisj){owner,a,b,q->rhs.xor,proof};
            rule(m,owner,a^1u,0,1,b,proof);
            if(q->rhs.xor)rule(m,owner,a,0,1,b^1u,proof);
        }
    }else{
        add_fact(m,owner,a,proof);
        if(b!=JL_BAD)add_fact(m,owner,b,proof);
    }
}
static void source_exists(LModel*m,const LogicQuery*q,JqSpan proof){
    m->has_exists=true;
    if(q->neg){
        /* 単一型の不存在だけを全域の閉鎖根拠とする。
           X∧Y の不存在は排他則、それ以外を空とはみなさない。 */
        if(q->lhs.n==1&&!q->rhs.n&&!q->lhs.v[0].neg){
            unsigned i=symbol(m,q->lhs.v[0].atom,true);if(i<JL_SYMBOLS)m->empty[i]=proof;
        }else if(q->lhs.n==1&&q->rhs.n==1){
            unsigned a=lit(m,q->lhs.v[0],true),b=lit(m,q->rhs.v[0],true);
            if(a!=JL_BAD&&b!=JL_BAD)rule(m,JL_ANY,a,0,1,b^1u,proof);
        }else if(q->lhs.n==2&&!q->rhs.n){
            unsigned a=lit(m,q->lhs.v[0],true),b=lit(m,q->lhs.v[1],true);
            if(a!=JL_BAD&&b!=JL_BAD)rule(m,JL_ANY,a,0,1,b^1u,proof);
        }
        return;
    }
    unsigned owner=entity(m,(JqSpan){0},true,true);
    for(size_t j=0;j<q->lhs.n;j++)add_fact(m,owner,lit(m,q->lhs.v[j],true),proof);
    for(size_t j=0;j<q->rhs.n;j++)add_fact(m,owner,lit(m,q->rhs.v[j],true),proof);
}
static void observe(LModel*m,const LogicQuery*q,JqSpan proof){
    switch(q->op){
    case LQ_FACT:source_fact(m,q,proof);break;
    case LQ_ALL:implication(m,q->lhs,q->rhs,proof);break;
    case LQ_IFF:implication(m,q->lhs,q->rhs,proof);implication(m,q->rhs,q->lhs,proof);break;
    case LQ_EXCLUSIVE:{
        unsigned a=lit(m,q->lhs.v[0],true),b=lit(m,q->rhs.v[0],true);
        if(a!=JL_BAD&&b!=JL_BAD)rule(m,JL_ANY,a,0,1,b^1u,proof);
        break;
    }
    case LQ_EXISTS:source_exists(m,q,proof);break;
    default:break;
    }
}
static void add_closure(LClosure*c,unsigned l,JqSpan p,bool rule_used){
    if(l==JL_BAD)return;
    if(c->seen[l])return;
    c->seen[l]=true;c->proof[l]=p;c->rule[l]=rule_used;
    if(c->seen[l^1u])c->conflict=true;
}
static LClosure closure(const LModel*m,unsigned owner,const unsigned*seeds,size_t n){
    LClosure c={0};
    if(owner<JL_ENTITIES)for(size_t j=0;j<m->facts;j++)if(m->fact[j].owner==owner)add_closure(&c,m->fact[j].lit,m->fact[j].proof,false);
    for(size_t j=0;j<n;j++)add_closure(&c,seeds[j],(JqSpan){0},false);
    bool change=true;
    for(size_t step=0;change&&!c.conflict&&step<JL_LITERALS;step++){
        change=false;
        for(size_t j=0;j<m->rules;j++){
            const LRule*r=m->rule+j;
            if(r->owner!=JL_ANY&&r->owner!=owner)continue;
            if(!c.seen[r->in[0]]||c.seen[r->in[0]^1u]||(r->n==2&&(!c.seen[r->in[1]]||c.seen[r->in[1]^1u])))continue;
            if(c.seen[r->out])continue;
            JqSpan p=jq_proof_union(r->proof,c.proof[r->in[0]]);
            if(r->n==2)p=jq_proof_union(p,c.proof[r->in[1]]);
            add_closure(&c,r->out,p,true);change=true;
            if(c.conflict)break;
        }
    }
    /* 「存在しない」と明示された型を同じ証人の肯定に使った場合。 */
    if(owner<JL_ENTITIES)for(size_t j=0;j<m->atoms;j++)if(c.seen[2*j]&&jq_len(m->empty[j]))c.conflict=true;
    return c;
}
static JgTruth eval_terms(LModel*m,LClosure*c,Terms ts){
    JgTruth r={0};if(c->conflict){r.conflict=true;return r;}
    if(!ts.n)return r;
    unsigned a=lit(m,ts.v[0],false),b=ts.n==2?lit(m,ts.v[1],false):JL_BAD;
    bool t=a!=JL_BAD&&c->seen[a],f=a!=JL_BAD&&c->seen[a^1u];
    if(ts.n==1){r.pos=t;r.neg=f;r.proof=t?c->proof[a]:f?c->proof[a^1u]:(JqSpan){0};return r;}
    bool u=b!=JL_BAD&&c->seen[b],v=b!=JL_BAD&&c->seen[b^1u];
    if(ts.xor){
        r.pos=(t&&v)||(f&&u);r.neg=(t&&u)||(f&&v);
    }else if(ts.either){
        r.pos=t||u;r.neg=f&&v;
    }else{
        r.pos=t&&u;r.neg=f||v;
    }
    if(r.pos||r.neg){
        if(t)r.proof=jq_proof_union(r.proof,c->proof[a]);else if(f)r.proof=jq_proof_union(r.proof,c->proof[a^1u]);
        if(u)r.proof=jq_proof_union(r.proof,c->proof[b]);else if(v)r.proof=jq_proof_union(r.proof,c->proof[b^1u]);
    }
    return r;
}
static JgTruth combine_truth(JgTruth a,JgTruth b){
    JgTruth r={a.pos||b.pos,a.neg||b.neg,a.conflict||b.conflict,jq_proof_union(a.proof,b.proof)};
    if(r.pos&&r.neg)r.conflict=true;
    return r;
}
static JgTruth disjunction_fact(LModel*m,unsigned owner,Terms want){
    JgTruth r={0};if(want.n!=2)return r;
    unsigned a=lit(m,want.v[0],false),b=lit(m,want.v[1],false);
    if(a==JL_BAD||b==JL_BAD)return r;
    for(size_t j=0;j<m->disj_count;j++){
        LDisj*d=m->disj+j;if(d->owner!=owner)continue;
        bool same=(a==d->a&&b==d->b)||(a==d->b&&b==d->a);
        bool complement=((a^1u)==d->a&&(b^1u)==d->b)||((a^1u)==d->b&&(b^1u)==d->a);
        bool p=false,n=false;
        if(same){
            if(want.xor&&d->xor)p=true;
            else if(want.either&&!want.xor)p=true;
            else if(!want.either&&!want.xor&&d->xor)n=true;
        }else if(complement){
            if(want.xor&&d->xor)p=true;
            else if(want.either&&!want.xor&&d->xor)p=true;
            else if(!want.either&&!want.xor)n=true;
        }
        if(p||n){r.pos|=p;r.neg|=n;r.proof=jq_proof_union(r.proof,d->proof);}
    }
    if(r.pos&&r.neg)r.conflict=true;
    return r;
}
static JgTruth counterexamples(LModel*m,Terms from,Terms to){
    JgTruth r={0};
    for(size_t j=0;j<m->entities;j++){
        LClosure c=closure(m,(unsigned)j,NULL,0);
        bool inconsistent=c.conflict;c.conflict=false;
        JgTruth a=eval_terms(m,&c,from),b=eval_terms(m,&c,to);
        if(a.pos&&b.neg){
            r.neg=true;r.conflict=inconsistent;r.proof=jq_proof_union(a.proof,b.proof);return r;
        }
    }
    return r;
}
/* X→Y は仮定付きの推論。反例がある場合は明示的否定。
   逆向きの成立、単なる未観測、不整合な仮定からは導出しない。 */
static JgTruth entails(LModel*m,Terms from,Terms to){
    JgTruth r={0};
    unsigned seed[2]={JL_BAD,JL_BAD};for(size_t j=0;j<from.n;j++)seed[j]=lit(m,from.v[j],false);
    if(!from.n||!to.n)return r;
    for(size_t j=0;j<from.n;j++)if(seed[j]==JL_BAD)return r;
    if(from.either){
        LClosure a=closure(m,JL_ANY,seed,1),b=closure(m,JL_ANY,seed+1,1);
        JgTruth x=eval_terms(m,&a,to),y=eval_terms(m,&b,to);
        r.pos=x.pos&&y.pos;r.conflict=x.conflict||y.conflict;
        if(r.pos)r.proof=jq_proof_union(x.proof,y.proof);
    }else{
        LClosure c=closure(m,JL_ANY,seed,from.n);JgTruth x=eval_terms(m,&c,to);
        r.pos=x.pos;r.conflict=x.conflict;if(r.pos)r.proof=x.proof;
    }
    if(r.pos&&!jq_len(r.proof))r.pos=false;
    return combine_truth(r,counterexamples(m,from,to));
}
static JgTruth exists_query(LModel*m,LogicQuery*q){
    JgTruth r={0};Terms all=q->lhs;
    if(q->rhs.n==1&&all.n==1){all.v[1]=q->rhs.v[0];all.n=2;}
    for(size_t j=0;j<m->entities;j++){
        LClosure c=closure(m,(unsigned)j,NULL,0);JgTruth a=eval_terms(m,&c,all);
        if(a.conflict){
            bool candidate=true;for(size_t k=0;k<all.n;k++){unsigned l=lit(m,all.v[k],false);if(l==JL_BAD||!c.seen[l])candidate=false;}
            if(candidate)r.conflict=true;
        }else if(a.pos){r.pos=true;r.proof=a.proof;}
    }
    for(size_t j=0;j<all.n;j++){
        unsigned seed=lit(m,all.v[j],false);if(seed==JL_BAD)continue;
        LClosure c=closure(m,JL_ANY,&seed,1);
        if(c.conflict)continue;
        for(size_t k=0;k<m->atoms;k++)if(jq_len(m->empty[k])&&c.seen[k*2]){
            r.neg=true;r.proof=jq_proof_union(r.proof,jq_proof_union(c.proof[k*2],m->empty[k]));
        }
    }
    if(all.n==2){
        Terms lhs={0},rhs={0};lhs.v[0]=all.v[0];rhs.v[0]=all.v[1];lhs.n=rhs.n=1;
        rhs.v[0].neg=!rhs.v[0].neg;
        JgTruth t=entails(m,lhs,rhs);
        if(t.pos&&!t.conflict){r.neg=true;r.proof=jq_proof_union(r.proof,t.proof);}
    }
    if(r.pos&&r.neg)r.conflict=true;
    return r;
}
bool jg_logic_query(const char*b,const char*q,Evidence*out,bool*polar){
    *polar=false;LogicQuery request={0};
    JgScope scope=jg_logic_scope(jg_query(q));if(!scope||!jl_parse(jg_query(q),&request,true))return true;
    LModel*m=calloc(1,sizeof*m);if(!m)return false;
    JqScan scan={b,NULL,0,false};JqClause c;
    while(jq_next(&scan,&c)){
        LogicQuery x;if(jl_parse(c.text,&x,false))observe(m,&x,c.proof);
    }
    if(scan.invalid||m->invalid){free(m);return true;}
    JgTruth t={0};
    if(request.op==LQ_FACT){
        /* 単一の通常属性照合は既存読解機構が担当。
           明示論理規則または複合命題がある場合だけ追加候補を供給する。 */
        if(request.rhs.n==1&&!m->has_rules){free(m);return true;}
        unsigned owner=entity(m,request.entity,false,false);
        if(owner<JL_ENTITIES){
            LClosure x=closure(m,owner,NULL,0);
            t=eval_terms(m,&x,request.rhs);
            if(!x.conflict&&request.rhs.n==2)t=combine_truth(t,disjunction_fact(m,owner,request.rhs));
            if(request.rhs.n==1&&scope==JG_SCOPE_PROJECTION){
                unsigned l=lit(m,request.rhs.v[0],false);
                if(l==JL_BAD||(!x.rule[l]&&!x.rule[l^1u]))t=(JgTruth){0};
            }
        }
    }else if(request.op==LQ_ALL)t=entails(m,request.lhs,request.rhs);
    else if(request.op==LQ_IFF){
        JgTruth x=entails(m,request.lhs,request.rhs),y=entails(m,request.rhs,request.lhs);
        t=(JgTruth){x.pos&&y.pos,x.neg||y.neg,x.conflict||y.conflict,jq_proof_union(x.proof,y.proof)};
        if(t.pos&&t.neg)t.conflict=true;
    }else if(request.op==LQ_EXCLUSIVE){
        Terms rhs=request.rhs;rhs.v[0].neg=!rhs.v[0].neg;
        t=entails(m,request.lhs,rhs);
    }else if(request.op==LQ_EXISTS)t=exists_query(m,&request);
    bool ok=jg_emit_truth(out,t,request.op==LQ_EXISTS&&request.neg,"提示資料（日本語の含意・全称・排他・存在証人）",polar);
    free(m);return ok;
}
