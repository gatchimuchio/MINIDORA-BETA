/* SPDX-License-Identifier: Apache-2.0 */
#include "chat_exp5_polar_private.h"

/* Finite reversible event roles. Keep participants and the transferred
 * object separate, including the unexpressed query partner. Completion,
 * modality and explicit denial remain attached to the original event. */
enum {I5_SALE=1,I5_LOAN,I5_GIVE,I5_WIN,I5_MEET,I5_TALK,I5_COMPETE,I5_MARRY,I5_EXCHANGE,I5_EMPLOY};
typedef struct{int kind,variant;bool inverse,symmetric,direct_partner,dative;const char*prep;} I5Verb;
typedef struct{char a[P5_KEY],b[P5_KEY],item[P5_KEY];P4Time tm;I5Verb verb;bool negative,definite;} I5Fact;
static bool i5_verb(const Knowledge*k,const char*s,unsigned forms,I5Verb*v){
    static const struct{const char*s;I5Verb f;} m[]={
        {"sell",{I5_SALE,0,false,false,false,true,"to"}},
        {"buy",{I5_SALE,0,true,false,false,false,"from"}},
        {"purchase",{I5_SALE,0,true,false,false,false,"from"}},
        {"lend",{I5_LOAN,0,false,false,false,true,"to"}},
        {"loan",{I5_LOAN,0,false,false,false,true,"to"}},
        {"borrow",{I5_LOAN,0,true,false,false,false,"from"}},
        {"give",{I5_GIVE,1,false,false,false,true,"to"}},
        {"hand",{I5_GIVE,2,false,false,false,true,"to"}},
        {"deliver",{I5_GIVE,3,false,false,false,false,"to"}},
        {"receive",{I5_GIVE,4,true,false,false,false,"from"}},
        {"beat",{I5_WIN,0,false,false,true,false,""}},
        {"defeat",{I5_WIN,0,false,false,true,false,""}},
        {"win",{I5_WIN,0,false,false,true,false,"against"}},
        {"lose",{I5_WIN,0,true,false,true,false,"to"}},
        {"meet",{I5_MEET,0,false,true,true,false,"with"}},
        {"talk",{I5_TALK,0,false,true,true,false,"with"}},
        {"speak",{I5_TALK,0,false,true,true,false,"with"}},
        {"converse",{I5_TALK,0,false,true,true,false,"with"}},
        {"compete",{I5_COMPETE,1,false,true,true,false,"against"}},
        {"play",{I5_COMPETE,2,false,true,true,false,"against"}},
        {"marry",{I5_MARRY,0,false,true,true,false,""}},
        {"exchange",{I5_EXCHANGE,0,false,true,false,false,"with"}},
        {"employ",{I5_EMPLOY,1,false,false,true,false,""}},
        {"work",{I5_EMPLOY,2,true,false,true,false,"for"}}
    };
    bool found=false;
    for(size_t j=0;j<sizeof m/sizeof*m;j++)if(ep_lemma(k,s,forms,m[j].s,NULL)){
        if(found&&(v->kind!=m[j].f.kind||v->inverse!=m[j].f.inverse||v->variant!=m[j].f.variant))return false;
        *v=m[j].f;found=true;
    }
    return found;
}
static bool i5_item(const EpTokens*t,EpRange r,I5Fact*f){
    if(r.a>=r.z)return false;
    if(!p5_key(t,r,f->item,false))return false;
    f->definite=ep_eq(t,r.a,"the")||(!ep_det(t->w[r.a].k)&&t->w[r.a].name);
    return true;
}
static bool i5_tail(const EpTokens*t,size_t p,bool q,I5Fact*f){
    const I5Verb*v=&f->verb;
    if(v->direct_partner){
        if(ep_eq(t,p,v->prep))p++;
        else if(*v->prep&&v->kind!=I5_MEET)return false;
        return p<t->n&&p5_key(t,(EpRange){p,t->n},f->b,true);
    }
    size_t z=p;while(z<t->n&&!ep_eq(t,z,v->prep))z++;
    if(z<t->n){
        if(!p5_key(t,(EpRange){z+1,t->n},f->b,true))return false;
        if(z==p)return q; /* partner known, item intentionally omitted */
        return i5_item(t,(EpRange){p,z},f);
    }
    if(v->dative){
        for(size_t j=p+1;j<t->n&&j<=p+8;j++)if(
          (EP_IS(t->w[j].k,"a","an","the")||isdigit((unsigned char)t->w[j].k[0]))&&
           p5_key(t,(EpRange){p,j},f->b,true)&&i5_item(t,(EpRange){j,t->n},f))return true;
        f->b[0]=0;
    }
    return q&&i5_item(t,(EpRange){p,t->n},f);
}
static bool i5_parse(const Knowledge*k,const EpTokens*t,bool q,int target,I5Fact*f){
    if(t->n<3||!p5_clean(t))return false;
    size_t a=q?1:0;P4Time tm=q?p4_aux(t->w[0].k):(P4Time){0};bool neg=false;
    if(q&&ep_eq(t,a,"not")){neg=true;a++;}
    for(size_t j=a+1;j<t->n&&j<=a+10;j++){
        I5Fact x={0};if(!p5_key(t,(EpRange){a,j},x.a,true))continue;
        size_t p=j;P4Time ct=tm;x.negative=neg;
        if(!q){ct=p4_aux(t->w[p].k);if(ct.aspect)p++;}
        if(p<t->n&&ep_eq(t,p,"not")){if(x.negative)continue;x.negative=true;p++;}
        if(p>=t->n)continue;
        unsigned forms=LX_BASE;
        if(!ct.aspect){ct=(P4Time){target,P4_SIMPLE,false};forms=target==1?LX_PAST:LX_THIRD|LX_BASE;}
        else if(ct.aspect==P4_PERFECT)forms=LX_PART;
        else if(ct.aspect==P4_COPULA){forms=LX_ING;ct.aspect=P4_PROGRESS;}
        else if(ct.aspect!=P4_SIMPLE&&ct.aspect<P4_MODAL_CAN)continue;
        if(!ct.tense||!i5_verb(k,t->w[p].k,forms,&x.verb))continue;
        if(!i5_tail(t,p+1,q,&x)||(*x.b&&!strcmp(x.a,x.b)))continue;
        x.tm=ct;
        if(x.verb.inverse){char z[P5_KEY];strcpy(z,x.a);strcpy(x.a,x.b);strcpy(x.b,z);}
        *f=x;return true;
    }
    return false;
}
static bool i5_same_item(const Knowledge*k,const I5Fact*q,const I5Fact*s){
    if(!*q->item)return !s->negative||!*s->item;
    if(!*s->item|| (q->definite&&!s->definite))return false;
    if(p5_class_eq(k,q->item,s->item))return true;
    /* Generalized existential: a specific class object supports an
       unnamed broad object only in positive events. */
    return !s->negative&&!q->definite&&p5_class_entails(k,s->item,q->item);
}
static bool i5_role_match(const I5Fact*q,const I5Fact*s){
    bool d=(!*q->a||!strcmp(q->a,s->a))&&(!*q->b||!strcmp(q->b,s->b));
    bool r=q->verb.symmetric&&(!*q->a||!strcmp(q->a,s->b))&&(!*q->b||!strcmp(q->b,s->a));
    return d||r;
}
static int i5_match(const Knowledge*k,const I5Fact*q,const I5Fact*s){
    if(q->verb.kind!=s->verb.kind||!p4_time_same(q->tm,s->tm)||!i5_role_match(q,s)||!i5_same_item(k,q,s))return 0;
    if(s->negative&&(!*q->a||!*q->b))return 0;
    /* Asymmetric lexical entailments are never used under negation.
       Receiving does not imply a particular handover method; delivery
       entails receipt in a completed event, not the inverse. */
    if(q->verb.kind==I5_GIVE){
        int a=q->verb.variant,b=s->verb.variant;
        if(a!=b){
            bool entail=(a==4&&(b==1||b==2||b==3))||(a==1&&b==2);
            if(!entail||s->negative||q->tm.aspect==P4_PROGRESS||q->tm.aspect>=P4_MODAL_CAN)return 0;
        }
    }else if(q->verb.kind==I5_COMPETE){
        if(q->verb.variant==2&&s->verb.variant!=2)return 0;
        if(s->negative&&q->verb.variant!=s->verb.variant)return 0;
    }else if(q->verb.kind==I5_EMPLOY){
        if(q->verb.variant==1&&s->verb.variant!=1)return 0;
        if(s->negative&&q->verb.variant!=s->verb.variant)return 0;
    }
    return s->negative?-1:1;
}
bool reading_exp5_polar_inverse(const Knowledge*k,const char*body,const ReadIndex*i,const char*q,Evidence*out,bool*polar){
    (void)i;if(!p4_input(k,body,q,out,polar))return true;*polar=false;
    EpTokens qt=ep_tokens((EpSpan){q,q+strlen(q)});I5Fact ask={0};
    if(!i5_parse(k,&qt,true,0,&ask))return true;
    P5Result r={0};const char*p=body;EpSpan s;size_t count=0;
    while(ep_sentence(&p,&s)&&++count<=1024){
        if(!ep_clean(s))continue;
        EpTokens t=ep_tokens(s);I5Fact f={0};if(i5_parse(k,&t,false,ask.tm.tense,&f))p5_atom(&r,i5_match(k,&ask,&f),s);
    }
    /* Opposing literal evidence about the requested event, including a
       direct statement with omitted partner, must defeat an inference. */
    if((r.yes.n||r.no.n)&&!r.conflict&&!r.failed){
        I5Fact positive=ask;
        (void)positive;
        P5Result d={0};p5_direct(k,body,q,&d);
        if(d.failed)r.failed=true;
        if(d.conflict||(d.yes.n&&d.no.n))r.conflict=true;
        if(d.yes.n)p5_note(&r,ask.negative?-1:1,d.yes);
        if(d.no.n)p5_note(&r,ask.negative?1:-1,d.no);
    }
    return p5_finish(&r,ask.negative,out,polar,"提示資料（取引・授受・相互行為・逆役割）","reading-exp5-polar-inverse-v1");
}
