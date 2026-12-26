/* SPDX-License-Identifier: Apache-2.0 */
#include "chat_exp_polar_private.h"

/* Local anaphora is a coordinate transformation with source evidence,
 * not a guess based on a name's gender or the last noun in a sentence. */
typedef struct {EpRange actor,object;size_t verb,tail;bool valid,cop;} EprFrame;
typedef struct {char*value;EpSpan proof;int kind;bool conflict,failed;} EprAnchor;
enum {EPR_PERSON=1,EPR_MALE,EPR_FEMALE,EPR_OBJECT,EPR_PLURAL};
bool reading_exp_polar_clause(const Knowledge*,const char*,const ReadIndex*,const char*,Evidence*,bool*);
static int epr_pron_kind(const char*s){
    if(EP_IS(s,"he","him"))return EPR_MALE;
    if(EP_IS(s,"she","her"))return EPR_FEMALE;
    if(EP_IS(s,"it"))return EPR_OBJECT;
    if(EP_IS(s,"they","them"))return EPR_PLURAL;
    return 0;
}
static bool epr_class(const Knowledge*k,const char*s,const char*category){
    LexClassResult r=LEX_UNOBSERVED;
    return k->lexicon&&lexicon_classify(k->lexicon,s,category,&r,NULL)&&r==LEX_CONFIRMED;
}
static int epr_kind(const Knowledge*k,const EpTokens*t,EpRange r){
    if(!ep_np(t,r,false))return 0;
    const char*h=t->w[r.z-1].k;
    if(lexical_nominal_plural(h))return EPR_PLURAL;
    if(EP_IS(h,"man","boy","father","son","brother","husband","king","uncle","grandfather","gentleman"))return EPR_MALE;
    if(EP_IS(h,"woman","girl","mother","daughter","sister","wife","queen","aunt","grandmother","lady"))return EPR_FEMALE;
    if(EP_IS(h,"person","child","teacher","student","worker","doctor","nurse","driver","mechanic","officer","friend","neighbor","neighbour","captain","scientist")||epr_class(k,h,"person"))return EPR_PERSON;
    if(t->w[r.a].name&&!ep_det(t->w[r.a].k))return EPR_PERSON;
    if(epr_class(k,h,"animal"))return 0; /* sex cannot be inferred */
    if(EP_IS(h,"book","novel","bag","parcel","radio","car","instrument","letter","door","gate","bicycle","phone","box","key","clothing","camera","vase","apple","sandwich","umbrella","chair","plate","cup","pencil","note","document","report","motor","engine","clock","desk")||epr_class(k,h,"artifact")||epr_class(k,h,"object")||epr_class(k,h,"substance"))return EPR_OBJECT;
    return 0;
}
static bool epr_compatible(int k,int ref){return k==ref||((ref==EPR_MALE||ref==EPR_FEMALE)&&k==EPR_PERSON);}
static EprFrame epr_frame(const Knowledge*k,const EpTokens*t){
    EprFrame f={0};if(t->bad||t->n<2)return f;
    for(size_t j=0;j<t->n;j++)if(ep_conj(t->w[j].k)||ep_uncertain(t->w[j].k)||ep_report(t->w[j].k)||t->w[j].comma||EP_IS(t->w[j].k,"who","which","that","whom"))return f;
    for(size_t j=1;j<t->n&&j<=10;j++){
        size_t a=j;while(a&&ep_adv(t->w[a-1].k))a--;
        if(!ep_np(t,(EpRange){0,a},true))continue;
        const char*s=t->w[j].k;bool be=ep_be(s);
        unsigned forms=LX_PAST|LX_THIRD|(lexical_nominal_plural(t->w[a-1].k)||EP_IS(t->w[a-1].k,"they","we","you","i")?LX_BASE:0u);
        if(!ep_aux(s)&&(!ep_lemma(k,s,forms,NULL,NULL)||t->w[j].name))continue;
        size_t tail=j+1;
        while(tail<t->n&&(ep_adv(t->w[tail].k)||ep_neg(t->w[tail].k)))tail++;
        bool cop=be;
        if(ep_aux(s)&&(!be||(tail<t->n&&ep_lemma(k,t->w[tail].k,LX_PART|LX_ING,NULL,NULL)))){
            if(tail>=t->n)continue;
            cop=false;tail++;
            while(tail<t->n&&(ep_adv(t->w[tail].k)||ep_neg(t->w[tail].k)))tail++;
        }
        f.actor=(EpRange){0,a};f.verb=j;f.tail=tail;f.cop=cop;f.valid=true;
        if(!cop&&tail<t->n){
            size_t z=tail;
            while(z<t->n&&!ep_prep(t->w[z].k)&&!ep_adv(t->w[z].k))z++;
            if(ep_np(t,(EpRange){tail,z},true))f.object=(EpRange){tail,z};
        }return f;
    }return f;
}
static bool epr_same_text(const char*a,const char*b){
    EpTokens x=ep_tokens((EpSpan){a,a+strlen(a)}),y=ep_tokens((EpSpan){b,b+strlen(b)});
    return ep_same(&x,(EpRange){0,x.n},&y,(EpRange){0,y.n},false);
}
static char*epr_range(const EpTokens*t,EpRange r){
    ChatBuf b={0};if(!ep_range_add(&b,t,r)){free(b.s);return NULL;}return cb_take(&b);
}
static void epr_anchor_candidate(EprAnchor*a,const Knowledge*k,const EpTokens*t,EpRange r,int ref,EpSpan proof){
    if(!epr_compatible(epr_kind(k,t,r),ref))return;
    char*v=epr_range(t,r);if(!v){a->failed=true;return;}
    if(a->value&&!epr_same_text(a->value,v))a->conflict=true;
    if(!a->value){a->value=v;a->proof=proof;a->kind=ref;}
    else free(v);
}
/* Additional overt noun phrases after a preposition are competing
 * antecedents, not discarded source text. If more than one compatible
 * candidate exists, the pronoun is not a resolved coordinate. */
static EprAnchor epr_anchor(const Knowledge*k,const EpTokens*t,const EprFrame*f,int ref,EpSpan proof){
    EprAnchor a={0};
    if(!f->valid)return a;
    epr_anchor_candidate(&a,k,t,f->actor,ref,proof);
    if(f->object.a<f->object.z)epr_anchor_candidate(&a,k,t,f->object,ref,proof);
    for(size_t j=f->tail;j<t->n;j++){
        if(!ep_prep(t->w[j].k)||j+1>=t->n)continue;
        size_t e=j+1;while(e<t->n&&!ep_prep(t->w[e].k)&&!ep_adv(t->w[e].k))e++;
        epr_anchor_candidate(&a,k,t,(EpRange){j+1,e},ref,proof);
    }
    if(a.conflict){free(a.value);a.value=NULL;}
    return a;
}
static bool epr_proof(const char*body,const char*proof){
    if(!proof||!*proof)return false;
    if(strstr(body,proof))return true;
    const char*p=proof;size_t count=0;
    while(*p){const char*z=strchr(p,'\n');if(!z)z=p+strlen(p);char*s=chat_slice(p,(size_t)(z-p));bool ok=s&&*s&&strstr(body,s);free(s);if(!ok)return false;count++;p=*z?z+1:z;}
    return count>0;
}
static bool epr_contains(const EpTokens*whole,const EpTokens*part){
    if(!part->n||whole->n<part->n)return false;
    for(size_t j=0;j+part->n<=whole->n;j++)if(ep_same(whole,(EpRange){j,j+part->n},part,(EpRange){0,part->n},false))return true;
    return false;
}
static EprAnchor epr_prior(const Knowledge*k,const char*body,const ReadIndex*i,int ref){
    EprAnchor a={0};
    if(!i||!i->accepted.complete||i->hard_limited||!i->recent_question)return a;
    EpTokens q=ep_tokens((EpSpan){i->recent_question,i->recent_question+strlen(i->recent_question)});
    if(q.bad||q.n<2)return a;
    for(size_t j=0;j<i->accepted.n;j++){
        const ResultItem*r=i->accepted.items+j;
        if(r->kind!=RESULT_SOURCE_ANSWER||!r->supplied||!r->value||!r->subject||!chat_equal(r->subject,i->recent_question)||!epr_proof(body,r->document))continue;
        if(strlen(r->value)>320)continue;
        EpTokens v=ep_tokens((EpSpan){r->value,r->value+strlen(r->value)});
        /* The prior proof may be multiline. Recover exact contiguous
           source evidence rather than attaching its synthesized string. */
        const char*p=body;EpSpan s={0};size_t n=0;
        while(ep_sentence(&p,&s)&&++n<=1024){
            char*raw=chat_slice(s.a,(size_t)(s.z-s.a));if(!raw){a.failed=true;break;}
            bool used=strstr(r->document,raw)!=NULL||strstr(raw,r->document)!=NULL;
            free(raw);if(!used||!ep_clean(s))continue;
            EpTokens t=ep_tokens(s);EprFrame f=epr_frame(k,&t);
            if(!f.valid)continue;
            if(EP_IS(q.w[0].k,"who","whom")){
                if(ep_np(&v,(EpRange){0,v.n},false)&&epr_contains(&t,&v))epr_anchor_candidate(&a,k,&v,(EpRange){0,v.n},ref,s);
                continue;
            }
            /* An explicitly requested subject coordinate remains bound
               when its prior answer names a noncompeting entity. */
            EpTokens actor=ep_tokens((EpSpan){t.w[f.actor.a].raw.a,t.w[f.actor.z-1].raw.z});
            if(!epr_contains(&q,&actor))continue;
            if(epr_compatible(epr_kind(k,&v,(EpRange){0,v.n}),ref)&&!ep_same(&actor,(EpRange){0,actor.n},&v,(EpRange){0,v.n},false))continue;
            epr_anchor_candidate(&a,k,&t,f.actor,ref,s);
        }
    }
    if(a.conflict){free(a.value);a.value=NULL;}return a;
}
static bool epr_bound_add(ChatBuf*b,const char*name){
    /* An introduced indefinite is the same referent when subsequently
       mentioned through a pronoun: "a book" -> "the book". */
    if((name[0]=='a'||name[0]=='A')&&name[1]==' ')return cb_add(b,"the ")&&cb_add(b,name+2);
    if((name[0]=='a'||name[0]=='A')&&(name[1]=='n'||name[1]=='N')&&name[2]==' ')return cb_add(b,"the ")&&cb_add(b,name+3);
    return cb_add(b,name);
}
static char*epr_question(const EpTokens*q,size_t at,const char*name){
    ChatBuf b={0};
    for(size_t j=0;j<q->n;j++){
        if(j&&!cb_add(&b," "))goto fail;
        if(j==at){if(!epr_bound_add(&b,name))goto fail;}
        else if(!ep_range_add(&b,q,(EpRange){j,j+1}))goto fail;
    }if(!cb_add(&b,"?"))goto fail;return cb_take(&b);
fail:free(b.s);return NULL;
}
static char*epr_sentence(const EpTokens*t,const EprFrame*f,const EprAnchor*actor,const EprAnchor*object){
    ChatBuf b={0};size_t j=0;
    while(j<t->n){
        if(j&&!cb_add(&b," "))goto fail;
        if(j==f->actor.a&&actor&&actor->value){if(!epr_bound_add(&b,actor->value))goto fail;j=f->actor.z;continue;}
        if(j==f->object.a&&object&&object->value){if(!epr_bound_add(&b,object->value))goto fail;j=f->object.z;continue;}
        if(!ep_range_add(&b,t,(EpRange){j,j+1}))goto fail;
        j++;
    }if(!cb_add(&b,"."))goto fail;return cb_take(&b);
fail:free(b.s);return NULL;
}
static int epr_eval(const Knowledge*k,const char*s,const char*q,bool*failed){
    int a=ep_validate(k,s,q,failed);if(a||*failed)return a;
    Evidence e={0};bool p=false;
    bool ok=reading_exp_polar_clause(k,s,NULL,q,&e,&p);
    if(ok&&p&&e.n)a=chat_equal(e.e[0].value,"一致")?1:chat_equal(e.e[0].value,"反証")?-1:0;
    evidence_free(&e);if(!ok)*failed=true;return a;
}
bool reading_exp_polar_reference(const Knowledge*k,const char*body,const ReadIndex*i,const char*q,Evidence*out,bool*polar){
    if(!k||!body||!q||!out||!polar||out->n||strlen(body)>65536||strlen(q)>4096)return true;
    *polar=false;
    EpTokens qt=ep_tokens((EpSpan){q,q+strlen(q)});if(qt.bad||qt.n<3||!ep_aux(qt.w[0].k))return true;
    size_t at=1;if(ep_eq(&qt,at,"not"))at++;
    int ref=at<qt.n?epr_pron_kind(qt.w[at].k):0;
    if(ref&&qt.n<=at+1)return true;
    if(ref==EPR_MALE&&!ep_eq(&qt,at,"he"))return true;
    if(ref==EPR_FEMALE&&!ep_eq(&qt,at,"she"))return true;
    if(ref==EPR_PLURAL&&!ep_eq(&qt,at,"they"))return true;
    for(size_t j=1;j<qt.n;j++)if(ep_conj(qt.w[j].k)||ep_uncertain(qt.w[j].k))return true;
    EprAnchor prior=ref?epr_prior(k,body,i,ref):(EprAnchor){0};
    if(prior.failed){free(prior.value);return false;}
    EpPick pick={0};char*identity=NULL;
    const char*p=body;EpSpan s={0},last={0};EpTokens previous={0};EprFrame pf={0};size_t count=0;
    while(ep_sentence(&p,&s)&&++count<=1024){
        if(!ep_clean(s)){
            pf=(EprFrame){0};last=(EpSpan){0};continue;
        }
        EpTokens t=ep_tokens(s);EprFrame f=epr_frame(k,&t);
        if(!f.valid){pf=(EprFrame){0};last=(EpSpan){0};continue;}
        int ar=epr_pron_kind(t.w[f.actor.a].k),ob=f.object.a<f.object.z?epr_pron_kind(t.w[f.object.a].k):0;
        bool contiguous=last.a!=NULL;
        if(contiguous){size_t lines=0;for(const char*x=last.z;x<s.a;x++)if(*x=='\n')lines++;if(lines||last.z[-1]=='\n')contiguous=false;}
        EprAnchor aa={0},oo={0};
        if(contiguous&&ar)aa=epr_anchor(k,&previous,&pf,ar,last);
        if(contiguous&&ob)oo=epr_anchor(k,&previous,&pf,ob,last);
        if(aa.failed||oo.failed){pick.failed=true;free(aa.value);free(oo.value);break;}
        const EprAnchor*binding=prior.value?&prior:(ref&&ar==ref&&aa.value?&aa:NULL);
        if(ref&&!prior.value&&ar==ref){
            if(!aa.value){pick.conflict=true;}
            else if(identity&&!epr_same_text(identity,aa.value))pick.conflict=true;
            else if(!identity){identity=chat_dup(aa.value);if(!identity)pick.failed=true;}
        }
        if(!ref||binding){
            if((!ar||aa.value)&&(!ob||oo.value)){
                char*qq=ref?epr_question(&qt,at,binding->value):chat_dup(q);
                char*ss=epr_sentence(&t,&f,ar?&aa:NULL,ob?&oo:NULL);
                if(!qq||!ss)pick.failed=true;
                else if(ref||ar||ob){
                    int v=epr_eval(k,ss,qq,&pick.failed);
                    if(v){
                        if(ref&&identity&&!epr_same_text(identity,binding->value))pick.conflict=true;
                        if(ref&&!identity){identity=chat_dup(binding->value);if(!identity)pick.failed=true;}
                        EpSpan proof=ar||ob?last:prior.proof;
                        if((ar||ob)&&prior.value&&prior.proof.a&&prior.proof.a!=proof.a&&prior.proof.a!=s.a){
                            /* Two distinct anchors plus current assertion
                               require all coordinates; this two-span
                               provider abstains rather than truncate. */
                            if(!epr_same_text(prior.value,ar&&aa.value?aa.value:ob&&oo.value?oo.value:prior.value))v=0;
                        }
                        ep_pick(&pick,v,s,proof);
                    }
                }
                free(qq);free(ss);
            }
        }
        /* No unqualified inference across an ambiguous or pronominal
           antecedent. The most recent explicit frame is local only. */
        if(!ar&&!ob){previous=t;pf=f;last=s;}else{pf=(EprFrame){0};last=(EpSpan){0};}
        free(aa.value);free(oo.value);
        if(pick.failed||pick.conflict)break;
    }
    if(!ref&&pick.truth&&!pick.conflict&&!pick.failed){
        const char*x=body;EpSpan u;size_t n=0;
        while(ep_sentence(&x,&u)&&++n<=1024){
            if(!ep_clean(u))continue;
            char*raw=chat_slice(u.a,(size_t)(u.z-u.a));if(!raw){pick.failed=true;break;}
            int v=epr_eval(k,raw,q,&pick.failed);free(raw);
            if(v&&v!=pick.truth){pick.conflict=true;break;}
        }
    }
    free(identity);free(prior.value);
    return ep_finish(&pick,out,polar,"提示資料（代名詞・先行詞の根拠保持）","reading-exp-polar-reference-v1");
}
