/* SPDX-License-Identifier: Apache-2.0 */
#include "chat_exp_polar_private.h"

bool reading_exp_polar_clause(const Knowledge*,const char*,const ReadIndex*,const char*,Evidence*,bool*);
bool reading_exp_polar_class(const Knowledge*,const char*,const ReadIndex*,const char*,Evidence*,bool*);
bool reading_exp_polar_quantified(const Knowledge*,const char*,const ReadIndex*,const char*,Evidence*,bool*);
bool reading_exp2_polar_actuality(const Knowledge*,const char*,const ReadIndex*,const char*,Evidence*,bool*);

/* Explicit both/either/neither operators. An ambiguous bare "or" is
 * not silently changed from a choice question into a yes/no question. */
typedef enum {B2_AND=1,B2_OR,B2_NONE} B2Op;
typedef struct {B2Op op;char*a,*b;} B2Pair;
static void b2_free(B2Pair*p){free(p->a);free(p->b);*p=(B2Pair){0};}
static int b2_vote(const Knowledge*k,const char*body,const char*q,bool*failed){
    bool(*const ops[])(const Knowledge*,const char*,const ReadIndex*,const char*,Evidence*,bool*)={
      reading_next_assertion,reading_exp_polar_event,reading_exp_polar_clause,
      reading_exp_polar_class,reading_exp_polar_quantified,reading_exp2_polar_actuality};
    int v=0;
    for(size_t j=0;j<sizeof ops/sizeof*ops;j++){
        Evidence e={0};bool p=false;
        bool ok=ops[j](k,body,NULL,q,&e,&p);
        if(!ok)*failed=true;
        if(ok&&p&&e.n){
            int x=chat_equal(e.e[0].value,"一致")?1:chat_equal(e.e[0].value,"反証")?-1:0;
            if(v&&x&&v!=x){evidence_free(&e);return 0;}
            if(x)v=x;
        }evidence_free(&e);
        if(*failed)return 0;
    }return v;
}
static bool b2_verb(const Knowledge*k,const EpTokens*t,size_t j,bool question){
    if(j>=t->n||ep_det(t->w[j].k)||ep_prep(t->w[j].k)||t->w[j].name)return false;
    if(!question&&ep_aux(t->w[j].k))return true;
    if(question&&ep_be(t->w[0].k))return true;
    unsigned f=question?(EP_IS(t->w[0].k,"has","have","had")?LX_PART:LX_BASE):LX_BASE|LX_THIRD|LX_PAST;
    return ep_lemma(k,t->w[j].k,f,NULL,NULL);
}
static bool b2_add(ChatBuf*b,const EpTokens*t,EpRange r){
    if(r.a>=r.z)return true;
    if(b->n&&!cb_add(b," "))return false;
    return ep_range_add(b,t,r);
}
static bool b2_safe(const EpTokens*t){
    if(t->bad||t->n<4)return false;
    for(size_t j=0;j<t->n;j++){
        const char*s=t->w[j].k;
        if(EP_IS(s,"if","unless","whether","not","never","no","perhaps","possibly","probably","maybe","apparently","allegedly","together","jointly","collectively","mixed","mix","mixes","combine","combined","combines","blend","blended","blends","compare","compared","compares","connect","connected","connects","join","joined","joins")||ep_report(s))return false;
    }return true;
}
static B2Pair b2_split(const Knowledge*k,const EpTokens*t,bool question){
    B2Pair out={0};if(!b2_safe(t))return out;
    if(question&&!ep_aux(t->w[0].k))return out;
    size_t m=t->n,c=t->n;const char*join=NULL;
    for(size_t j=0;j<t->n;j++){
        const char*s=t->w[j].k;
        if(EP_IS(s,"both","either","neither")){
            if(m!=t->n)return out;
            m=j;out.op=ep_eq(t,j,"both")?B2_AND:ep_eq(t,j,"either")?B2_OR:B2_NONE;
            join=out.op==B2_AND?"and":out.op==B2_OR?"or":"nor";
        }
    }if(m==t->n||m+2>=t->n)return out;
    for(size_t j=m+1;j<t->n;j++)if(EP_IS(t->w[j].k,"and","or","nor")){
        if(c!=t->n||strcmp(t->w[j].k,join))return(B2Pair){0};
        c=j;
    }
    if(c==t->n||m+1>=c||c+1>=t->n)return(B2Pair){0};
    size_t prefix=question?1:0;
    ChatBuf a={0},b={0};bool ok=false;
    if(m==prefix){
        /* Shared predicate with two explicit nominal subjects. */
        size_t v=t->n;
        for(size_t j=c+2;j<t->n;j++){
            if(!ep_np(t,(EpRange){m+1,c},false)||!ep_np(t,(EpRange){c+1,j},false)||!b2_verb(k,t,j,question))continue;
            v=j;break;
        }
        if(v==t->n)return(B2Pair){0};
        ok=b2_add(&a,t,(EpRange){0,prefix})&&b2_add(&a,t,(EpRange){m+1,c})&&b2_add(&a,t,(EpRange){v,t->n})&&
           b2_add(&b,t,(EpRange){0,prefix})&&b2_add(&b,t,(EpRange){c+1,v})&&b2_add(&b,t,(EpRange){v,t->n});
    }else{
        /* Shared left prefix before the explicit operator. It may hold
           the subject only, or the subject plus a distributive verb. */
        ok=b2_add(&a,t,(EpRange){0,m})&&b2_add(&a,t,(EpRange){m+1,c})&&
           b2_add(&b,t,(EpRange){0,m})&&b2_add(&b,t,(EpRange){c+1,t->n});
    }
    if(ok)ok=cb_add(&a,question?"?":".")&&cb_add(&b,question?"?":".");
    if(ok){out.a=cb_take(&a);out.b=cb_take(&b);}
    else {free(a.s);free(b.s);out=(B2Pair){0};}
    return out;
}
static int b2_operator(B2Op op,int a,int b){
    if(op==B2_AND){if(a<0||b<0)return -1;if(a>0&&b>0)return 1;return 0;}
    if(op==B2_OR){if(a>0||b>0)return 1;if(a<0&&b<0)return -1;return 0;}
    if(a>0||b>0)return -1;
    if(a<0&&b<0)return 1;
    return 0;
}
static int b2_group_entails(B2Op source,B2Op question){
    if(source==question)return 1;
    if(source==B2_AND&&question==B2_OR)return 1;
    if(source==B2_AND&&question==B2_NONE)return -1;
    if(source==B2_OR&&question==B2_NONE)return -1;
    if(source==B2_NONE)return -1;
    return 0;
}
/* Negating a proposition requires identical coordinates, not a positive
 * entailment to a more general proposition (no red dog != no dog). */
static int b2_exact(const Knowledge*k,const char*source,const char*question){
    EpTokens s=ep_tokens((EpSpan){source,source+strlen(source)});
    EpTokens q=ep_tokens((EpSpan){question,question+strlen(question)});
    if(s.bad||q.bad||s.n<2||q.n<3||!ep_aux(q.w[0].k))return 0;
    const char*aux=q.w[0].k;
    size_t a=1;bool initialneg=ep_eq(&q,a,"not");if(initialneg)a++;
    int result=0;
    for(size_t z=a+1;z<q.n;z++){
        size_t n=z-a;if(n>=s.n||!ep_np(&q,(EpRange){a,z},true))continue;
        bool same=true;for(size_t j=0;j<n;j++)if(strcmp(s.w[j].k,q.w[a+j].k)){same=false;break;}
        if(!same)continue;
        size_t p=z;bool neg=initialneg;
        if(ep_eq(&q,p,"not")){if(neg)continue;neg=true;p++;}
        if(p>=q.n)continue;
        size_t t=n;
        if(ep_do(aux)){
            unsigned form=!strcmp(aux,"did")?LX_PAST:!strcmp(aux,"does")?LX_THIRD:LX_BASE;
            char lemma[80];if(!ep_lemma(k,q.w[p].k,LX_BASE,NULL,lemma))continue;
            if(ep_eq(&s,t,aux)){t++;if(t>=s.n||!ep_lemma(k,s.w[t].k,LX_BASE,lemma,NULL))continue;}
            else if(!ep_lemma(k,s.w[t].k,form,lemma,NULL))continue;
            t++;p++;
        }else{
            if(!ep_eq(&s,t,aux))continue;
            t++;
        }
        if(s.n-t!=q.n-p)continue;
        for(size_t j=0;j<s.n-t;j++)if(strcmp(s.w[t+j].k,q.w[p+j].k)){same=false;break;}
        if(!same)continue;
        result=neg?-1:1;
    }return result;
}
static int b2_atom(const Knowledge*k,B2Op source,const char*s,const char*q,bool*failed){
    if(source==B2_NONE)return -b2_exact(k,s,q);
    return b2_vote(k,s,q,failed);
}
static bool b2_same_pair(const Knowledge*k,const B2Pair*s,const B2Pair*q,bool*failed){
    if(s->op==B2_NONE)return (b2_exact(k,s->a,q->a)==1&&b2_exact(k,s->b,q->b)==1)||(b2_exact(k,s->a,q->b)==1&&b2_exact(k,s->b,q->a)==1);
    int aa=b2_vote(k,s->a,q->a,failed),bb=b2_vote(k,s->b,q->b,failed);
    if(aa==1&&bb==1)return true;
    return b2_vote(k,s->a,q->b,failed)==1&&b2_vote(k,s->b,q->a,failed)==1;
}
bool reading_exp2_polar_boolean(const Knowledge*k,const char*body,const ReadIndex*i,const char*q,Evidence*out,bool*polar){
    (void)i;if(!k||!body||!q||!out||!polar||out->n||strlen(body)>65536||strlen(q)>4096)return true;
    *polar=false;EpTokens qt=ep_tokens((EpSpan){q,q+strlen(q)});
    if(qt.bad||qt.n<3||!ep_aux(qt.w[0].k))return true;
    B2Pair request=b2_split(k,&qt,true);
    bool compound=request.a&&request.b;
    if(!compound){for(size_t j=1;j<qt.n;j++)if(ep_conj(qt.w[j].k)||EP_IS(qt.w[j].k,"both","either","neither"))return true;}
    EpPick x={0},y={0},group={0};
    const char*p=body;EpSpan s;size_t count=0;
    while(ep_sentence(&p,&s)&&++count<=1024){
        if(!ep_clean(s))continue;
        EpTokens t=ep_tokens(s);B2Pair source=b2_split(k,&t,false);
        if(source.a&&source.b){
            if(compound&&b2_same_pair(k,&source,&request,&group.failed))
                ep_pick(&group,b2_group_entails(source.op,request.op),s,(EpSpan){0});
            if(source.op==B2_AND||source.op==B2_NONE){
                int a=b2_atom(k,source.op,source.a,compound?request.a:q,&x.failed),b=b2_atom(k,source.op,source.b,compound?request.a:q,&x.failed);
                ep_pick(&x,a,s,(EpSpan){0});ep_pick(&x,b,s,(EpSpan){0});
                if(compound){a=b2_atom(k,source.op,source.a,request.b,&y.failed);b=b2_atom(k,source.op,source.b,request.b,&y.failed);ep_pick(&y,a,s,(EpSpan){0});ep_pick(&y,b,s,(EpSpan){0});}
            }
        }else if(compound){
            char*raw=chat_slice(s.a,(size_t)(s.z-s.a));if(!raw){x.failed=true;break;}
            int a=b2_vote(k,raw,request.a,&x.failed),b=b2_vote(k,raw,request.b,&y.failed);free(raw);
            ep_pick(&x,a,s,(EpSpan){0});ep_pick(&y,b,s,(EpSpan){0});
        }
        b2_free(&source);
        if(x.failed||y.failed||group.failed)break;
    }
    EpPick r=group;
    if(!compound){
        r=x;
        if(r.truth&&!r.conflict&&!r.failed){
            bool failed=false;int literal=b2_vote(k,body,q,&failed);if(failed)r.failed=true;if(literal&&literal!=r.truth)r.conflict=true;
        }
    }else if(!x.conflict&&!y.conflict){
        int v=b2_operator(request.op,x.truth,y.truth);
        EpSpan a=x.a.a?x.a:y.a,b=x.a.a&&y.a.a?y.a:(EpSpan){0};
        if(v)ep_pick(&r,v,a,b);
    }else r.conflict=true;
    if(x.failed||y.failed||group.failed)r.failed=true;
    b2_free(&request);
    return ep_finish(&r,out,polar,"提示資料（明示連言・選言・否定選言）","reading-exp2-polar-boolean-v1");
}
