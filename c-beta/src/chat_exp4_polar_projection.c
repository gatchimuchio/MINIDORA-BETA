/* SPDX-License-Identifier: Apache-2.0 */
#include "chat_exp4_polar_private.h"

/* Affirmative factive predicates and nonrestrictive relative clauses
 * introduce actual asserted/presupposed propositions. This is not
 * extraction from belief, instruction, hope, condition or quotation. */
static bool z4_factive(const Knowledge*k,const char*s,unsigned forms){
    static const char*const v[]={"discover","learn","realize","realise","notice","recognize","recognise","remember","forget","regret","know"};
    for(size_t j=0;j<sizeof v/sizeof*v;j++)if(ep_lemma(k,s,forms,v[j],NULL))return true;
    return false;
}
static bool z4_whole_safe(const EpTokens*t){
    if(t->bad)return false;
    for(size_t j=0;j<t->n;j++)if(p4_block(t->w[j].k)||EP_IS(t->w[j].k,"will","would","might","may","could","must","should","if","unless","whether","or","nor"))return false;
    return true;
}
static bool z4_assertive(const EpTokens*t,EpRange r){
    if(r.z-r.a<2)return false;
    for(size_t j=r.a;j<r.z;j++)if(t->w[j].comma&&j!=r.a)return false;
    const char*first=t->w[r.a].k;
    return !EP_IS(first,"what","who","whom","which","where","when","why","how","whether");
}
static void z4_range_vote(const Knowledge*k,const EpTokens*t,EpRange r,const char*q,EpSpan proof,EpPick*pick){
    if(!z4_assertive(t,r))return;
    ChatBuf b={0};
    if(ep_range_add(&b,t,r))p4_project(k,&b,q,proof,pick);else pick->failed=true;
    free(b.s);
}
static void z4_facts(const Knowledge*k,const EpTokens*t,const char*q,EpSpan proof,EpPick*pick){
    if(!z4_whole_safe(t))return;
    size_t that=t->n;
    for(size_t j=1;j<t->n;j++)if(ep_eq(t,j,"that")){that=j;break;}
    if(that==t->n||that+2>=t->n)return;
    if(ep_eq(t,0,"it")){
        bool explicit_fact=(that==4&&(ep_be(t->w[1].k)&&
            EP_IS(t->w[2].k,"a","the")&&EP_IS(t->w[3].k,"fact","truth")))||
            (that==3&&ep_be(t->w[1].k)&&ep_eq(t,2,"true"))||
            (that==3&&ep_eq(t,1,"turned")&&ep_eq(t,2,"out"));
        if(explicit_fact)z4_range_vote(k,t,(EpRange){that+1,t->n},q,proof,pick);
        return;
    }
    bool valid=false;
    for(size_t v=1;v<that&&v<=10;v++){
        if(!p4_subject(t,(EpRange){0,v}))continue;
        size_t p=v;
        while(p<that&&p4_adv(t->w[p].k))p++;
        unsigned forms=LX_PAST|LX_THIRD|LX_BASE;
        if(p>=that)continue;
        if(EP_IS(t->w[p].k,"has","have","had")){forms=LX_PART;p++;}
        else if(ep_do(t->w[p].k)){forms=LX_BASE;p++;}
        while(p<that&&p4_adv(t->w[p].k))p++;
        if(p>=that||ep_neg(t->w[p].k))continue;
        if(p+1==that&&z4_factive(k,t->w[p].k,forms)){valid=true;break;}
        if(p+2==that&&ep_eq(t,p+1,"out")&&ep_lemma(k,t->w[p].k,forms,"find",NULL)){valid=true;break;}
        if(p+2==that&&ep_eq(t,p+1,"aware")&&ep_be(t->w[p].k)){valid=true;break;}
    }
    if(valid)z4_range_vote(k,t,(EpRange){that+1,t->n},q,proof,pick);
}
static bool z4_relative_subject(const Knowledge*k,const EpTokens*t,size_t a,size_t z){
    if(a>=z)return false;
    size_t p=a;while(p<z&&p4_adv(t->w[p].k))p++;
    if(p>=z)return false;
    return ep_aux(t->w[p].k)||ep_lemma(k,t->w[p].k,LX_PAST|LX_THIRD,NULL,NULL);
}
static bool z4_relative_object(const Knowledge*k,const EpTokens*t,size_t a,size_t z){
    if(z-a<2)return false;
    /* A complete object gap has an explicit finite transitive predicate,
       not an arbitrary dangling substring or an intransitive clause. */
    size_t p=z-1;
    unsigned forms=LX_PAST|LX_THIRD;
    char lemma[80];
    if(!ep_lemma(k,t->w[p].k,forms,NULL,lemma)||!p4_action_safe(lemma))return false;
    if(!p4_subject(t,(EpRange){a,p}))return false;
    static const char*const trans[]={"write","read","buy","sell","make","build","create","repair","design","construct","see","meet","visit","help","choose","select","discover","find","lose","catch","hire","teach","call","carry","paint","notice","like","love","hate","collect","open","close","clean","finish","receive","inspect","examine","review","introduce","invite","name","photograph","publish","develop","invent","compose"};
    for(size_t j=0;j<sizeof trans/sizeof*trans;j++)if(!strcmp(lemma,trans[j]))return true;
    return false;
}
static void z4_relative(const Knowledge*k,const EpTokens*t,const char*q,EpSpan proof,EpPick*pick){
    if(!z4_whole_safe(t))return;
    size_t a=0;while(a<t->n&&!t->w[a].comma)a++;
    if(a<1||a+2>=t->n||!EP_IS(t->w[a].k,"who","which","whom","whose")||!p4_subject(t,(EpRange){0,a}))return;
    size_t z=a+1;while(z<t->n&&!t->w[z].comma)z++;
    if(z==t->n)return; /* require both appositive boundaries */
    ChatBuf b={0};
    bool ok=ep_range_add(&b,t,(EpRange){0,a})&&cb_add(&b," ")&&ep_range_add(&b,t,(EpRange){z,t->n});
    if(ok)p4_project(k,&b,q,proof,pick);else pick->failed=true;free(b.s);b=(ChatBuf){0};
    if(!ep_eq(t,a,"whom")&&!ep_eq(t,a,"whose")&&z4_relative_subject(k,t,a+1,z)){
        ok=ep_range_add(&b,t,(EpRange){0,a})&&cb_add(&b," ")&&ep_range_add(&b,t,(EpRange){a+1,z});
        if(ok)p4_project(k,&b,q,proof,pick);else pick->failed=true;free(b.s);b=(ChatBuf){0};
    }else if(!ep_eq(t,a,"whose")&&z4_relative_object(k,t,a+1,z)){
        ok=ep_range_add(&b,t,(EpRange){a+1,z})&&cb_add(&b," ")&&ep_range_add(&b,t,(EpRange){0,a});
        if(ok)p4_project(k,&b,q,proof,pick);else pick->failed=true;free(b.s);b=(ChatBuf){0};
    }else if(ep_eq(t,a,"whose")){
        /* Possessive relative: "Mira, whose brother left, ...".
           The relative's first nominal remains attached to the named
           owner, rather than attributed to Mira. */
        if(a==1&&t->w[0].name&&a+3<z&&p4_subject(t,(EpRange){a+1,a+2})){
            ok=ep_range_add(&b,t,(EpRange){0,a})&&cb_add(&b,"'s ")&&ep_range_add(&b,t,(EpRange){a+1,z});
            if(ok)p4_project(k,&b,q,proof,pick);else pick->failed=true;free(b.s);
        }
    }
}
static void z4_temporal(const Knowledge*k,const EpTokens*t,const char*q,EpSpan proof,EpPick*pick){
    if(!z4_whole_safe(t)||t->n<5||!EP_IS(t->w[0].k,"after","once"))return;
    size_t z=1;while(z<t->n&&!t->w[z].comma)z++;
    if(z>=t->n-1)return;
    /* Only factual past clauses, never future plans or expectations.
       Both clauses must have an actual past finite verb. */
    bool past[2]={false,false};EpRange r[2]={{1,z},{z,t->n}};
    for(size_t j=0;j<2;j++){
        for(size_t p=r[j].a+1;p<r[j].z;p++)if(p4_subject(t,(EpRange){r[j].a,p})&&
           (EP_IS(t->w[p].k,"was","were","did","had")||ep_lemma(k,t->w[p].k,LX_PAST,NULL,NULL))&&!ep_report(t->w[p].k)){
            past[j]=true;break;
        }
    }
    if(past[0]&&past[1])for(size_t j=0;j<2;j++)z4_range_vote(k,t,r[j],q,proof,pick);
}
bool reading_exp4_polar_projection(const Knowledge*k,const char*body,const ReadIndex*i,const char*q,Evidence*out,bool*polar){
    (void)i;if(!p4_input(k,body,q,out,polar))return true;*polar=false;
    EpTokens qt=ep_tokens((EpSpan){q,q+strlen(q)});
    if(qt.bad||qt.n<3||!p4_aux(qt.w[0].k).aspect)return true;
    const char*p=body;EpSpan s;EpPick pick={0};size_t count=0;
    while(ep_sentence(&p,&s)&&++count<=1024){
        if(!ep_clean(s))continue;
        EpTokens t=ep_tokens(s);if(t.bad||t.n<4)continue;
        z4_facts(k,&t,q,s,&pick);z4_relative(k,&t,q,s,&pick);z4_temporal(k,&t,q,s,&pick);
        if(pick.failed||pick.conflict)break;
    }
    if(pick.truth&&!pick.failed&&!pick.conflict){
        p=body;count=0;
        while(ep_sentence(&p,&s)&&++count<=1024)if(ep_clean(s))p4_original(k,s,q,&pick);
    }
    return ep_finish(&pick,out,polar,"提示資料（事実性補文・非制限関係節・実現時間節の投影）","reading-exp4-polar-projection-v1");
}
