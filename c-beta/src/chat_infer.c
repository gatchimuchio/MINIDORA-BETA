/* SPDX-License-Identifier: Apache-2.0 */
#include "chat_internal.h"

/* A bounded, open-vocabulary propositional algebra. Literals include
 * subject, predicate, modality and time in the shared normalization key.
 * Disjunctions stay as alternatives, not as asserted individual facts.
 * Every proof carries source and dependency sets. */
#define IP_ATOMS 256
#define IP_PARTS 8
#define IP_SOURCES (MEAN_MAX+CONV_MAX+1)
#define IP_RULES (MEAN_MAX+CONV_MAX+1)
#define IP_WORDS ((IP_SOURCES+63)/64)
#define IP_DEPS ((IP_ATOMS+63)/64)
typedef enum {IP_SINGLE,IP_AND,IP_OR} Connective;
typedef struct {size_t atom;bool neg;} Lit;
typedef struct {Lit v[IP_PARTS];size_t n;Connective op;} Expr;
typedef struct {uint64_t source[IP_WORDS],deps[IP_DEPS],alt_deps[IP_WORDS];bool found,derived,complex;} Proof;
typedef struct {char *key,*surface[2],*legacy[2];Proof proof[2];uint64_t naming[IP_WORDS];bool reworded;} Atom;
typedef struct {Expr a,b;size_t source;} Rule;
typedef struct {Expr expression;Proof proof;} Alternative;
typedef struct {
    Atom atoms[IP_ATOMS];size_t count;
    Rule rules[IP_RULES];size_t rule_count;
    Alternative either[IP_RULES];size_t either_count;
    const char *sources[IP_SOURCES];size_t source_count,initial_sources;
    bool english,limited,complex;const Knowledge *knowledge;const MeaningGraph *graph;
} Space;

static bool at(const char *s,const char *p){
    while(*p){if(!*s||tolower((unsigned char)*s++)!=tolower((unsigned char)*p++))return false;}return true;
}
static const char *loc(const char *s,const char *p){for(;*s;s++)if(at(s,p))return s;return NULL;}
static bool end(const char *s,const char *p){size_t n=strlen(s),m=strlen(p);return n>=m&&at(s+n-m,p);}
static bool strip_end(char *s,const char *p){if(!end(s,p))return false;s[strlen(s)-strlen(p)]=0;return true;}
static void set_bit(uint64_t *b,size_t i){b[i/64]|=UINT64_C(1)<<(i%64);}
static bool bit(const uint64_t *b,size_t i){return (b[i/64]&(UINT64_C(1)<<(i%64)))!=0;}
static void combine(Proof *p,const Proof *q){
    for(size_t i=0;i<IP_WORDS;i++){p->source[i]|=q->source[i];p->alt_deps[i]|=q->alt_deps[i];}
    for(size_t i=0;i<IP_DEPS;i++)p->deps[i]|=q->deps[i];
    p->found=p->found||q->found;p->derived=p->derived||q->derived;p->complex=p->complex||q->complex;
}
static Proof basis(size_t src){Proof p={0};p.found=true;set_bit(p.source,src);return p;}
static void space_free(Space *s){for(size_t i=0;i<s->count;i++){free(s->atoms[i].key);free(s->atoms[i].surface[0]);free(s->atoms[i].surface[1]);free(s->atoms[i].legacy[0]);free(s->atoms[i].legacy[1]);}free(s);}
static Space *space_new(const Knowledge *k,const MeaningGraph *g,bool en){Space *s=calloc(1,sizeof(*s));if(s){s->english=en;s->knowledge=k;s->graph=g;}return s;}
static size_t source(Space *s,const char *raw){
    for(size_t i=0;i<s->source_count;i++)if(s->sources[i]==raw)return i;
    if(s->source_count>=IP_SOURCES){s->limited=true;return SIZE_MAX;}
    size_t n=s->source_count++;s->sources[n]=raw;return n;
}
/* Complete-clause check is deliberately conservative at connective
 * boundaries. "bread and butter" is an entity phrase, not two premises. */
static bool clause(const char *s,bool en){
    if(en){
        const char *const ops[]={" is "," are "," was "," were "," has "," have "," had "," can "," could "," will "," would "," does "," do "," did "," must "," should "," cannot "};
        for(size_t i=0;i<sizeof(ops)/sizeof(*ops);i++){const char *p=loc(s,ops[i]);if(p&&p>s&&p[strlen(ops[i])])return true;}
        return false;
    }
    const char *p=loc(s,"は");if(!p)p=loc(s,"が");
    return p&&p>s&&p[3];
}
/* Quoted/connective-bearing spans are not treated as parsed clauses.
 * Mixed unparenthesized AND/OR is intentionally not assigned precedence. */
static bool connectors(const char *p,bool en,Connective *op,size_t *n){
    const char *const ja_and[]={"、かつ、","、かつ","かつ、","かつ","、そして、","、そして","そして、","そして"};
    const char *const ja_or[]={"、または、","、または","または、","または","、もしくは、","、もしくは","もしくは、","もしくは"};
    if(en){
        if(at(p," and ")){*op=IP_AND;*n=5;return true;}
        if(at(p," or ")){*op=IP_OR;*n=4;return true;}
        return false;
    }
    for(size_t i=0;i<sizeof(ja_and)/sizeof(*ja_and);i++)if(at(p,ja_and[i])){*op=IP_AND;*n=strlen(ja_and[i]);return true;}
    for(size_t i=0;i<sizeof(ja_or)/sizeof(*ja_or);i++)if(at(p,ja_or[i])){*op=IP_OR;*n=strlen(ja_or[i]);return true;}
    return false;
}
bool infer_has_connective(const char *text,bool en){
    if(!text)return false;
    for(const char *p=text;*p;p++){Connective op;size_t n;if(connectors(p,en,&op,&n))return true;}
    return false;
}
static bool forbidden(const char *s){
    const char *const markers[]={"「","」","『","』","“","”","\"","(",")","（","）","\n","?","？"," not only "," not just ","だけでなく","に限らず"};
    for(size_t i=0;i<sizeof(markers)/sizeof(*markers);i++)if(loc(s,markers[i]))return true;
    return false;
}
/* Limited, structure-preserving paraphrase normalization for explicit
 * Japanese state predicates. Topic-vs-subject alternation is not normalized
 * in arbitrary compound sentences or contrast/categorical statements. */
static char *literal_key(const char *raw,bool en,bool *neg){
    char *v=meaning_assertion_key(raw,en,neg);if(!v)return NULL;
    if(!en){
        const char *const states[]={"ている","ていた","できる","がある","がない","高い","低い","多い","少ない","大きい","小さい"};
        bool state=false;for(size_t i=0;i<sizeof(states)/sizeof(*states);i++)if(end(v,states[i])){state=true;break;}
        const char *topic=loc(v,"は"),*subject=loc(v,"が");
        if(state&&topic&&topic>v&&!subject&&!loc(topic+3,"は")&&!loc(v,"とは")&&!loc(v,"では")){
            ChatBuf b={0};cb_addn(&b,v,(size_t)(topic-v));cb_add(&b,"が");cb_add(&b,topic+3);
            char *x=cb_take(&b);free(v);v=x;
        }
    }
    return v;
}
static bool literal(Space *s,const char *raw,Lit *l){
    bool neg=false;char *legacy=literal_key(raw,s->english,&neg);if(!legacy)return false;
    if(!*legacy||strlen(legacy)>512){free(legacy);return false;}
    Concept c={0};if(!concept_parse(s->knowledge,s->graph,raw,s->english,&c)){free(legacy);return false;}
    char *k=c.structured?concept_key(&c):chat_dup(legacy);
    if(!k){free(legacy);concept_free(&c);return false;}
    if(c.structured)neg=c.negative;
    size_t i=0;for(;i<s->count;i++)if(chat_equal(s->atoms[i].key,k))break;
    if(i==s->count){
        if(i==IP_ATOMS){s->limited=true;free(k);free(legacy);concept_free(&c);return false;}
        s->atoms[i].key=k;s->count++;
    }else free(k);
    Atom *atom=&s->atoms[i];
    if(atom->legacy[neg]&&!chat_equal(atom->legacy[neg],legacy)){
        atom->reworded=true;s->complex=true;
    }
    if(!atom->legacy[neg])atom->legacy[neg]=legacy;else free(legacy);
    if(c.source_count&&c.structured){
        atom->reworded=true;s->complex=true;
        for(size_t j=0;j<c.source_count;j++){size_t src=source(s,c.sources[j]);if(src!=SIZE_MAX)set_bit(atom->naming,src);}
    }
    concept_free(&c);
    if(!atom->surface[neg]){
        atom->surface[neg]=meaning_key(raw);
        if(!atom->surface[neg])return false;
    }
    *l=(Lit){i,neg};return true;
}
static bool lit_equal(Lit a,Lit b){return a.atom==b.atom&&a.neg==b.neg;}
static bool expression(Space *s,const char *text,Expr *out){
    *out=(Expr){0};if(!text||forbidden(text))return false;
    char *parts[IP_PARTS]={0};size_t n=0;Connective op=IP_SINGLE;bool ok=true;
    const char *start=text,*p=text;
    while(*p){Connective next;size_t w=0;
        if(connectors(p,s->english,&next,&w)){
            if((op!=IP_SINGLE&&op!=next)||n>=IP_PARTS-1){ok=false;break;}
            op=next;parts[n++]=chat_slice(start,(size_t)(p-start));if(!parts[n-1]){ok=false;break;}
            p+=w;start=p;
        }else p++;
    }
    if(ok){parts[n++]=chat_dup(start);if(!parts[n-1])ok=false;}
    for(size_t i=0;i<n&&ok;i++){
        char *t=chat_trim(parts[i]);if(!t||!*t){free(t);ok=false;break;}
        if(n>1&&!clause(t,s->english)){free(t);ok=false;break;}
        Lit l={0};ok=literal(s,t,&l);free(t);if(!ok)break;
        bool duplicate=false;for(size_t j=0;j<out->n;j++)if(lit_equal(out->v[j],l))duplicate=true;
        if(!duplicate)out->v[out->n++]=l;
    }
    for(size_t i=0;i<n;i++)free(parts[i]);
    if(!ok){*out=(Expr){0};return false;}
    out->op=out->n>1?op:IP_SINGLE;
    return out->n!=0;
}
static bool alternative_subset(const Expr *a,const Expr *b){
    if(a->op!=IP_OR||b->op!=IP_OR)return false;
    for(size_t i=0;i<a->n;i++){bool match=false;for(size_t j=0;j<b->n;j++)if(lit_equal(a->v[i],b->v[j]))match=true;if(!match)return false;}
    return true;
}
static bool insert(Space *s,Lit l,const Proof *p){
    Proof *x=&s->atoms[l.atom].proof[l.neg];
    if(x->found)return false;
    *x=*p;
    for(size_t i=0;i<IP_WORDS;i++)x->source[i]|=s->atoms[l.atom].naming[i];
    return true;
}
static bool assert_expr(Space *s,const Expr *e,const Proof *p){
    bool changed=false;
    if(e->op==IP_OR){
        for(size_t i=0;i<s->either_count;i++)if(alternative_subset(e,&s->either[i].expression)&&alternative_subset(&s->either[i].expression,e))return false;
        if(s->either_count>=IP_RULES){s->limited=true;return false;}
        s->either[s->either_count++]=(Alternative){*e,*p};return true;
    }
    for(size_t i=0;i<e->n;i++)if(insert(s,e->v[i],p))changed=true;
    return changed;
}
static Proof support(const Space *s,Lit l,bool depend){
    Proof p=s->atoms[l.atom].proof[l.neg];
    if(p.found){
        if(depend)set_bit(p.deps,l.atom);
        for(size_t i=0;i<IP_WORDS;i++)p.source[i]|=s->atoms[l.atom].naming[i];
        p.complex|=s->atoms[l.atom].reworded;
    }
    return p;
}
static bool tainted(const Space *s,const Proof *p){
    for(size_t i=0;i<s->count;i++)if(bit(p->deps,i)&&s->atoms[i].proof[0].found&&s->atoms[i].proof[1].found)return true;
    for(size_t i=0;i<s->either_count;i++)if(bit(p->alt_deps,i)){
        const Expr *e=&s->either[i].expression;bool all_refuted=true;
        for(size_t j=0;j<e->n;j++)if(!s->atoms[e->v[j].atom].proof[!e->v[j].neg].found){all_refuted=false;break;}
        if(all_refuted)return true;
    }
    return false;
}
/* Include contradictory evidence itself, not only the original proof.
 * This also allows a later opposing observation to invalidate an earlier
 * composed inference without waiting for an explicit audit question. */
static void opposing_sources(const Space *s,Proof *p){
    Proof original=*p;
    for(size_t i=0;i<s->count;i++)if(bit(original.deps,i)&&s->atoms[i].proof[0].found&&s->atoms[i].proof[1].found){
        combine(p,&s->atoms[i].proof[0]);combine(p,&s->atoms[i].proof[1]);
    }
    for(size_t i=0;i<s->either_count;i++)if(bit(original.alt_deps,i)){
        const Expr *e=&s->either[i].expression;bool all_refuted=true;
        for(size_t j=0;j<e->n;j++)if(!s->atoms[e->v[j].atom].proof[!e->v[j].neg].found){all_refuted=false;break;}
        if(all_refuted)for(size_t j=0;j<e->n;j++)combine(p,&s->atoms[e->v[j].atom].proof[!e->v[j].neg]);
    }
}
static Proof expr_support(const Space *s,const Expr *e,bool opposite){
    Proof p={0};bool all=(e->op!=IP_OR)!=opposite;
    for(size_t i=0;i<e->n;i++){
        Lit l=e->v[i];if(opposite)l.neg=!l.neg;
        Proof q=support(s,l,true);
        if(all){if(!q.found)return (Proof){0};combine(&p,&q);}
        else if(q.found){/* Prefer a branch not contaminated by contradictory support. */
            if(!p.found||(!tainted(s,&q)&&tainted(s,&p)))p=q;
        }
    }
    if(!p.found&&!opposite&&e->op==IP_OR)for(size_t i=0;i<s->either_count;i++){
        if(alternative_subset(&s->either[i].expression,e)){p=s->either[i].proof;set_bit(p.alt_deps,i);break;}
    }
    return p;
}
static void saturate(Space *s){
    /* Strictly monotonic insertion of signed literals and OR alternatives.
     * No contraposition, converse, or closed-world negation. */
    bool changed=true;size_t pass=0;
    while(changed&&pass++<=2*IP_ATOMS+IP_RULES){
        changed=false;
        for(size_t i=0;i<s->rule_count;i++){
            Rule *r=&s->rules[i];Proof p=expr_support(s,&r->a,false);if(!p.found)continue;
            Proof src=basis(r->source);combine(&p,&src);p.derived=true;p.complex|=r->a.n>1||r->b.n>1;
            if(assert_expr(s,&r->b,&p))changed=true;
        }
        /* Disjunctive syllogism: an explicitly asserted disjunction yields
         * one branch only after every other branch has explicit negation. */
        for(size_t i=0;i<s->either_count;i++){
            Alternative *a=&s->either[i];
            for(size_t j=0;j<a->expression.n;j++){
                Proof p=a->proof;set_bit(p.alt_deps,i);bool rest=true;
                for(size_t k=0;k<a->expression.n;k++)if(k!=j){
                    Lit l=a->expression.v[k];l.neg=!l.neg;Proof q=support(s,l,true);
                    if(!q.found){rest=false;break;}combine(&p,&q);
                }
                if(rest){p.complex=true;p.derived=true;if(insert(s,a->expression.v[j],&p))changed=true;}
            }
        }
    }
    if(changed)s->limited=true;
}
static bool observation(Space *s,const char *text,const char *raw){
    Expr e={0};if(!expression(s,text,&e))return true;
    size_t src=source(s,raw);if(src==SIZE_MAX)return true;
    Proof p=basis(src);p.complex=e.n>1;s->complex|=p.complex;
    (void)assert_expr(s,&e,&p);return true;
}
static void rule(Space *s,const char *left,const char *right,const char *raw){
    Expr a={0},b={0};if(!expression(s,left,&a)||!expression(s,right,&b))return;
    size_t src=source(s,raw);if(src==SIZE_MAX||s->rule_count>=IP_RULES){s->limited=true;return;}
    s->rules[s->rule_count++]=(Rule){a,b,src};s->complex|=a.n>1||b.n>1;
}
static void load(Space *s,const MeaningGraph *g){
    for(size_t i=0;i<g->count;i++){
        const MeaningRecord *r=&g->records[i];if(r->withdrawn||r->english!=s->english)continue;
        if(r->relation==ME_ASSERT&&r->literal)(void)observation(s,r->literal,r->source);
        else if(r->relation==ME_IF)rule(s,r->left,r->right,r->source);
    }
    s->initial_sources=s->source_count;saturate(s);
}
static bool fresh(const Space *s,const Proof *p){
    for(size_t i=s->initial_sources;i<s->source_count;i++)if(bit(p->source,i))return true;
    return false;
}
static bool proof_doc(const Space *s,const Proof *p,ChatBuf *d){
    for(size_t i=0;i<s->source_count;i++)if(bit(p->source,i)){
        if(d->n&&!cb_add(d,"\n"))return false;
        if(!cb_add(d,s->sources[i]))return false;
    }
    return d->n!=0;
}
static const char *surface(const Space *s,Lit l){
    const Atom *a=&s->atoms[l.atom];return a->surface[l.neg]?a->surface[l.neg]:a->key;
}
static bool explain(const Space *s,const Proof *p,ChatBuf *b){
    if(!cb_add(b,s->english?"\nThis follows from:":"\n根拠となる発言は次のとおりです。"))return false;
    for(size_t i=0;i<s->source_count;i++)if(bit(p->source,i))if(!cb_fmt(b,"\n- %s",s->sources[i]))return false;
    return cb_add(b,s->english?"\nThis is a conclusion under the stated premises, not an independently verified fact.":"\n提示された前提の範囲での結論です。");
}
static bool add_result(const Space *s,MeaningAnswer *a,ChatBuf *b,const Proof *p){
    ChatBuf d={0};
    if(!proof_doc(s,p,&d)){free(b->s);free(d.s);return false;}
    return meaning_answer_add(a,b,&d);
}
static bool consequent(Space *s,MeaningAnswer *a,Lit l,bool hypothetical){
    Atom *atom=&s->atoms[l.atom];Proof p=atom->proof[l.neg],q=atom->proof[!l.neg];
    ChatBuf b={0};bool conflict=q.found||tainted(s,&p);
    if(conflict){
        if(q.found){combine(&p,&q);cb_fmt(&b,s->english?"The supplied premises conflict about \"%s\"; neither conclusion can be adopted.":"複数の前提を組み合わせると「%s」について肯定と否定が競合します。どちらかを確定することはできません。",surface(s,l));}
        else cb_fmt(&b,s->english?"The inference to \"%s\" depends on a contradictory premise; resolve that premise first.":"「%s」という帰結は矛盾する前提に依存しています。先にその前提を確定する必要があります。",surface(s,l));
        a->conflict=true;opposing_sources(s,&p);
    }else cb_fmt(&b,hypothetical?(s->english?"Under that hypothetical premise, %s.":"その仮定を以前の条件と組み合わせると、「%s」となります。"):(s->english?"Combining the conditions and your statements, %s.":"提示された条件と発言を組み合わせると、「%s」と結論できます。"),surface(s,l));
    if(!explain(s,&p,&b)){free(b.s);return false;}
    return add_result(s,a,&b,&p);
}
static bool collect_new(Space *s,MeaningAnswer *a,bool hypothetical){
    if(!s->complex)return true;
    saturate(s);
    for(size_t i=0;i<s->count;i++){
        Atom *atom=&s->atoms[i];
        for(size_t n=0;n<2;n++){
            Proof *x=&atom->proof[n];if(!x->found||!x->derived||!x->complex)continue;
            Proof checked=*x;opposing_sources(s,&checked);
            if(atom->proof[!n].found)combine(&checked,&atom->proof[!n]);
            if(!fresh(s,&checked))continue;
            if(n==1&&atom->proof[0].found&&atom->proof[0].derived&&atom->proof[0].complex)continue;
            if(!consequent(s,a,(Lit){i,n!=0},hypothetical))return false;
        }
    }
    for(size_t i=0;i<s->either_count;i++){
        const Alternative *x=&s->either[i];Proof p=x->proof;
        if(!p.derived||!p.complex||!fresh(s,&p))continue;
        bool selected=false;for(size_t j=0;j<x->expression.n;j++)if(support(s,x->expression.v[j],false).found)selected=true;
        if(selected)continue;
        Proof no=expr_support(s,&x->expression,true);ChatBuf b={0};
        if(no.found||tainted(s,&p)){
            a->conflict=true;if(no.found)combine(&p,&no);opposing_sources(s,&p);
            cb_add(&b,s->english?"The derived alternatives conflict with the supplied premises: ":"導かれる選択肢と提示された前提が競合しています：");
        }else cb_add(&b,s->english?"The combined premises yield these alternatives, without identifying a unique one: ":"複数の前提から次の選択肢の少なくとも一つが成立します。どれが成立するかまでは確定できません：");
        for(size_t j=0;j<x->expression.n;j++){
            if(j)cb_add(&b,s->english?" or ":"、または、");
            cb_add(&b,surface(s,x->expression.v[j]));
        }
        if(!explain(s,&p,&b)){free(b.s);return false;}
        if(!add_result(s,a,&b,&p))return false;
    }
    return true;
}
static bool independent_simple(Space *s,MeaningAnswer *a,bool hypothetical){
    for(size_t i=0;i<s->count&&a->count<MEAN_RESULTS;i++)for(size_t n=0;n<2;n++){
        const Proof *p=&s->atoms[i].proof[n];
        if(!p->found||!p->derived||p->complex||!fresh(s,p))continue;
        if(!consequent(s,a,(Lit){i,n!=0},hypothetical))return false;
    }
    return true;
}
/* In an incomplete combination, explain the missing or contradicted
 * operands. Do not assert the consequent's negation. */
static bool partial(Space *s,MeaningAnswer *a,bool *incomplete){
    for(size_t i=0;i<s->rule_count&&a->count<MEAN_RESULTS;i++){
        const Rule *r=&s->rules[i];if(r->a.op!=IP_AND)continue;
        Proof p=basis(r->source);bool matched=false,missing=false,conflict=false;
        ChatBuf b={0};
        for(size_t j=0;j<r->a.n;j++){
            Lit l=r->a.v[j];Proof yes=support(s,l,true);l.neg=!l.neg;Proof no=support(s,l,true);l.neg=!l.neg;
            if(yes.found){matched|=fresh(s,&yes);combine(&p,&yes);}
            if(no.found)combine(&p,&no);
            if(yes.found&&!no.found&&!tainted(s,&yes))continue;
            if(!missing)cb_add(&b,s->english?"The earlier condition is not yet established. ":"以前の条件はまだ満たされたとは確定できません。");
            else cb_add(&b,s->english?" ":"、");
            missing=true;conflict|=no.found;
            cb_fmt(&b,no.found?(s->english?"\"%s\" has contrary evidence.":"「%s」には反対の発言があります"):(s->english?"\"%s\" remains unconfirmed.":"「%s」は未確認です"),surface(s,l));
        }
        if(!matched||!missing){free(b.s);continue;}
        *incomplete=true;
        if(!s->english)cb_add(&b,"。");
        cb_add(&b,s->english?" Consequently this rule does not establish its conclusion: ":"したがって、この条件からはまだ帰結を確定できません：");
        for(size_t j=0;j<r->b.n;j++){
            if(j)cb_add(&b,r->b.op==IP_OR?(s->english?" or ":"、または、"):(s->english?" and ":"、かつ、"));
            cb_add(&b,surface(s,r->b.v[j]));
        }
        opposing_sources(s,&p);
        if(!explain(s,&p,&b)){free(b.s);return false;}
        a->conflict|=conflict;
        if(!add_result(s,a,&b,&p))return false;
    }
    return true;
}
bool infer_continue(const Knowledge *k,const MeaningGraph *g,const ConvPlan *p,MeaningAnswer *a){
    *a=(MeaningAnswer){0};a->english=p->english;
    if(p->contextual||p->ambiguous||p->act!=CV_RESPOND||!p->count||(p->frames[0].relation!=CV_REPORT&&p->frames[0].relation!=CV_CONDITION))return true;
    for(size_t i=1;i<p->count;i++)if(p->frames[i].relation!=CV_REPORT&&p->frames[i].relation!=CV_CONDITION&&p->frames[i].relation!=CV_CONDITION_APPLIED)return true;
    Space *s=space_new(k,g,p->english);if(!s)return false;load(s,g);
    for(size_t i=0;i<p->count;i++){
        const ConvFrame *f=&p->frames[i];
        if(f->relation==CV_REPORT)(void)observation(s,f->left,f->document);
        else if(f->relation==CV_CONDITION)rule(s,f->left,f->right,f->document);
    }
    bool ok=collect_new(s,a,false),incomplete=false;
    if(ok&&s->complex){ok=partial(s,a,&incomplete);}
    if(ok&&a->count)ok=independent_simple(s,a,false);
    a->handled=a->count>0;a->truncated|=s->limited;a->complete=a->handled&&!a->conflict&&!a->truncated&&!incomplete;
    space_free(s);if(!ok)meaning_answer_free(a);return ok;
}
static char *question(const char *input,bool en,bool *reason,bool *hypothetical){
    *reason=false;*hypothetical=false;char *v=meaning_key(input);if(!v)return NULL;
    const char *p=v;bool scoped=false;
    if(en){
        const char *const scope[]={"based on our discussion, ","from our discussion, ","given our premises, ","based on what i said, "};
        for(size_t i=0;i<sizeof(scope)/sizeof(*scope);i++)if(at(p,scope[i])){p+=strlen(scope[i]);scoped=true;break;}
        if(at(p,"does it follow that "))p+=strlen("does it follow that ");
        else if(at(p,"can we conclude that "))p+=strlen("can we conclude that ");
        else if(at(p,"why ")){p+=4;*reason=true;}
        else if(at(p,"what follows if ")){p+=strlen("what follows if ");*hypothetical=true;}
        else if(at(p,"what would happen if ")){p+=strlen("what would happen if ");*hypothetical=true;}
        else if(scoped&&(at(p,"is ")||at(p,"are ")||at(p,"was ")||at(p,"were ")||at(p,"has ")||at(p,"have ")||at(p,"can "))){}
        else {free(v);return NULL;}
    }else{
        const char *const scope[]={"これまでの話から","これまでの前提から","会話の前提から","今までの前提から","この会話から","これまでの会話から"};
        for(size_t i=0;i<sizeof(scope)/sizeof(*scope);i++)if(at(p,scope[i])){p+=strlen(scope[i]);scoped=true;break;}
        while(at(p,"、")||*p==' ')p+=at(p,"、")?3:1;
        if(at(p,"なぜ")){p+=6;*reason=true;}
        else if(at(p,"どうして")){p+=12;*reason=true;}
        else if(end(p,"ならどうなる")||end(p,"なら何が言える")||end(p,"ならどうなるの")){*hypothetical=true;}
        else if(!scoped){free(v);return NULL;}
    }
    if(!scoped&&!*reason&&!*hypothetical){free(v);return NULL;}
    char *t=chat_trim(p);free(v);if(!t)return NULL;
    if(!en){
        if(*hypothetical){
            const char *const tails[]={"ならどうなるの","ならどうなる","なら何が言える"};
            for(size_t i=0;i<sizeof(tails)/sizeof(*tails);i++)if(strip_end(t,tails[i]))break;
            if(at(t,"もし"))memmove(t,t+6,strlen(t+6)+1);
            return t;
        }
        const char *const suffix[]={"と結論づけられる","と結論できる","と判断できる","と言える","といえる","のはなぜ","のですか","んですか","なのか","なの","のか","ですか","の"};
        bool stripped=false;
        for(size_t i=0;i<sizeof(suffix)/sizeof(*suffix);i++)if(strip_end(t,suffix[i])){stripped=true;break;}
        if(!*reason&&!stripped){free(t);return NULL;}
    }
    if(!*t){free(t);return NULL;}return t;
}
bool infer_query(const Knowledge *k,const MeaningGraph *g,const char *input,MeaningAnswer *a){
    *a=(MeaningAnswer){0};a->english=chat_is_english(input);bool reason=false,hypothetical=false;
    char *target=question(input,a->english,&reason,&hypothetical);if(!target)return true;
    Space *s=space_new(k,g,a->english);if(!s){free(target);return false;}load(s,g);
    if(hypothetical){
        bool ok=true,incomplete=false;
        (void)observation(s,target,input);
        if(s->complex){ok=collect_new(s,a,true);
            if(ok){ok=partial(s,a,&incomplete);}
            if(ok&&a->count)ok=independent_simple(s,a,true);}
        a->handled=a->count>0;a->truncated|=s->limited;a->complete=a->handled&&!a->conflict&&!a->truncated&&!incomplete;
        space_free(s);free(target);if(!ok)meaning_answer_free(a);return ok;
    }
    Expr e={0};bool parsed=expression(s,target,&e);Proof yes={0},no={0};
    if(parsed){yes=expr_support(s,&e,false);no=expr_support(s,&e,true);}
    if(a->english&&!yes.found&&!no.found){
        const char *const verbs[]={" is "," are "," was "," were "," has "," have "," can "," could "," will "," would "};
        size_t found=SIZE_MAX,sign=0;bool ambiguous=false;
        for(size_t i=0;i<s->count;i++)for(size_t n=0;n<2;n++){
            const char *v=s->atoms[i].surface[n];if(!v||!s->atoms[i].proof[n].found)continue;
            for(size_t j=0;j<sizeof(verbs)/sizeof(*verbs);j++){
                const char *x=loc(v,verbs[j]);if(!x||x==v)continue;
                ChatBuf q={0};cb_addn(&q,verbs[j]+1,strlen(verbs[j])-1);cb_addn(&q,v,(size_t)(x-v));cb_add(&q,x+strlen(verbs[j])-1);
                char *z=cb_take(&q);bool match=z&&chat_equal(z,target);free(z);
                if(match){if(found!=SIZE_MAX&&(found!=i||sign!=n))ambiguous=true;found=i;sign=n;}
            }
        }
        if(found!=SIZE_MAX&&!ambiguous){
            e=(Expr){{{found,sign!=0}},1,IP_SINGLE};yes=expr_support(s,&e,false);no=expr_support(s,&e,true);
            char *z=chat_dup(surface(s,e.v[0]));if(!z){space_free(s);free(target);return false;}free(target);target=z;
        }
    }
    /* Unscoped why questions remain with the existing factual/explanatory
       modules unless a composed inference actually supplies an explanation. */
    if(reason&&(!yes.found||!yes.derived||!yes.complex)){space_free(s);free(target);return true;}
    a->handled=true;a->missing_en="The discussion alone does not establish this conclusion. Which premise should we add or verify?";
    a->missing_ja="会話中の前提だけでは、その結論を導けません。どの前提を追加、確認するかを整理する必要があります。";
    bool ok=true;
    if(yes.found||no.found){
        Proof p=yes.found?yes:no;ChatBuf b={0};
        if((yes.found&&no.found)||tainted(s,&p)){
            a->conflict=true;if(no.found)combine(&p,&no);opposing_sources(s,&p);
            cb_fmt(&b,a->english?"The recorded premises conflict about \"%s\"; a definite conclusion is not justified.":"「%s」について記録された前提が競合しており、結論は確定できません。",target);
        }else if(yes.found)cb_fmt(&b,reason?(a->english?"The stated reasons for concluding \"%s\" are the combined premises below.":"「%s」と結論できる理由は、次の前提の組み合わせです。"):(a->english?"Yes. Under the supplied premises, %s.":"はい。提示された前提から「%s」と結論できます。"),target);
        else cb_fmt(&b,a->english?"No. The supplied premises support the negation of \"%s\".":"いいえ。提示された前提からは「%s」の否定が成立します。",target);
        if(explain(s,&p,&b))ok=add_result(s,a,&b,&p);else{free(b.s);ok=false;}
    }
    a->truncated|=s->limited;a->complete=a->count>0&&!a->conflict&&!a->truncated;
    space_free(s);free(target);if(!ok)meaning_answer_free(a);return ok;
}
