/* SPDX-License-Identifier: Apache-2.0 */
#include "chat_growth_number.h"

/* The comparison has two identified actors, one shared action, one shared
 * counted entity type, and an explicit reference denominator. Neither a
 * different entity nor a superficially related event may supply a count. */
typedef enum {GR_MULTIPLE,GR_MORE,GR_FEWER,GR_COUNT_MORE,GR_COUNT_FEWER} GrOp;
typedef struct{GrOp op;NrxSpan type,actor[2];char lemma[80];unsigned forms;} GrQuery;
typedef struct{bool found,conflict;uint64_t count;ExText proof;} GrValue;
/* An explicit comparative auxiliary can precede the reference actor
 * (than did X) or follow it (than X did), but not both. */
static bool gr_reference(const Knowledge*k,const NrxTokens*t,size_t start,size_t aux,const GrQuery*q,NrxSpan*out){
    size_t end=t->n;
    if(start>=end)return false;
    /* A fully stated reference clause may repeat the counted object.
     * Its object, action and tense must all match the first coordinate.
     * Keep the reference actor only; never treat the repeated object as
     * part of its name. The original ellipsis rules remain available. */
    size_t width=q->type.z-q->type.a;
    if(width&&end-start>width+1){
        size_t obj=end-width,verb=obj-1;
        if(gn_count_type(t,(NrxSpan){obj,end},t,q->type)){
            size_t actor_start=start,actor_end=verb;
            bool finite=false;
            if(nrx_do(t->w[start].k)){
                if(start+1<verb&&nrx_eq(t,start,t->w[aux].k)&&
                   nrx_match(k,t,verb,LX_BASE,q->lemma)){
                    actor_start=start+1;finite=true;
                }
            }else if(verb>start&&nrx_do(t->w[verb-1].k)){
                if(verb-1>start&&nrx_eq(t,verb-1,t->w[aux].k)&&
                   nrx_match(k,t,verb,LX_BASE,q->lemma)){
                    actor_end=verb-1;finite=true;
                }
            }else if(!t->w[verb].name&&nrx_match(k,t,verb,q->forms,q->lemma)){
                finite=true;
            }
            if(finite&&actor_start<actor_end&&
               gn_query_nominal(k,t,(NrxSpan){actor_start,actor_end})){
                *out=(NrxSpan){actor_start,actor_end};return true;
            }
        }
    }
    if(nrx_do(t->w[start].k)){
        if(!nrx_eq(t,start,t->w[aux].k))return false;
        start++;
        if(start>=end||nrx_do(t->w[end-1].k))return false;
    }else if(end-start>=3&&nrx_do(t->w[end-2].k)){
        /* Repeated action after the reference auxiliary must denote the
         * exact original action, not a second comparative coordinate. */
        if(!nrx_eq(t,end-2,t->w[aux].k)||!nrx_match(k,t,end-1,LX_BASE,q->lemma))return false;
        end-=2;
    }else if(nrx_do(t->w[end-1].k)){
        if(!nrx_eq(t,end-1,t->w[aux].k))return false;
        end--;
    }else if(end-start>=2&&!t->w[end-1].name&&
             nrx_match(k,t,end-1,q->forms,q->lemma)&&
             !gn_query_nominal(k,t,(NrxSpan){start,end})&&
             gn_query_nominal(k,t,(NrxSpan){start,end-1})){
        /* A bare repeated finite action is elided only when the full
         * reference cannot itself denote a nominal actor. */
        end--;
    }
    if(start>=end)return false;
    *out=(NrxSpan){start,end};return true;
}
static bool gr_parse(const Knowledge*k,const NrxTokens*t,GrQuery*q){
    size_t a=0;const char*join=NULL;
    /* Comparative amount may follow the verb instead of preceding the
     * auxiliary. Preserve the same action and the same reference actor. */
    const bool absolute=nrx_eq(t,1,"how")&&nrx_eq(t,2,"many");
    const bool relative=nrx_eq(t,1,"what")&&t->n>2&&NRX_IS(t->w[2].k,"percent","percentage");
    if(t->n>=10&&nrx_eq(t,0,"by")&&(absolute||relative)&&nrx_do(t->w[3].k)){
        if(t->overflow||!gn_contiguous(t,0,t->n))return false;
        size_t amount=5;
        while(amount<t->n&&!NRX_IS(t->w[amount].k,"more","fewer","less"))amount++;
        if(amount<6||amount+2>=t->n||(absolute&&nrx_eq(t,amount,"less")))return false;
        size_t j=amount+2;
        while(j<t->n&&!nrx_eq(t,j,"than")&&
              !(nrx_eq(t,j,"compared")&&j+1<t->n&&NRX_IS(t->w[j+1].k,"with","to")))j++;
        if(j+1>=t->n)return false;
        q->op=absolute?(nrx_eq(t,amount,"more")?GR_COUNT_MORE:GR_COUNT_FEWER):
                       (nrx_eq(t,amount,"more")?GR_MORE:GR_FEWER);
        q->type=(NrxSpan){amount+1,j};q->actor[0]=(NrxSpan){4,amount-1};
        q->forms=nrx_eq(t,3,"did")?LX_PAST:nrx_eq(t,3,"does")?LX_THIRD:LX_BASE;
        return nrx_lemma(k,t,amount-1,LX_BASE,q->lemma)&&
            gr_reference(k,t,j+(nrx_eq(t,j,"compared")?2u:1u),3,q,&q->actor[1])&&
            gn_query_nominal(k,t,q->type)&&gn_query_nominal(k,t,q->actor[0])&&
            gn_query_nominal(k,t,q->actor[1])&&!gn_words(t,q->actor[0],t,q->actor[1]);
    }
    if(t->n>=10&&nrx_eq(t,0,"how")&&nrx_eq(t,1,"many")&&nrx_eq(t,2,"times")&&nrx_eq(t,3,"as")&&nrx_eq(t,4,"many")){
        q->op=GR_MULTIPLE;a=5;join="as";
    }else if(t->n>=8&&nrx_eq(t,0,"how")&&nrx_eq(t,1,"many")&&NRX_IS(t->w[2].k,"more","fewer")){
        /* Absolute difference, not relative percentage: same action, type,
         * tense and reference actor are required. */
        q->op=nrx_eq(t,2,"more")?GR_COUNT_MORE:GR_COUNT_FEWER;a=3;join="than";
    }else if(t->n>=8&&nrx_eq(t,0,"what")&&NRX_IS(t->w[1].k,"percent","percentage")&&NRX_IS(t->w[2].k,"more","fewer","less")){
        q->op=nrx_eq(t,2,"more")?GR_MORE:GR_FEWER;a=3;join="than";
    }else if(t->n>=8&&((nrx_eq(t,0,"how")&&nrx_eq(t,1,"many"))||
            (nrx_eq(t,0,"what")&&NRX_IS(t->w[1].k,"percent","percentage")))){
        /* A counted type can precede the comparative marker. */
        a=2;join="than";
        q->op=nrx_eq(t,0,"how")?GR_COUNT_MORE:GR_MORE;
    }else return false;
    if(t->overflow||!gn_contiguous(t,0,t->n))return false;
    size_t aux=a+1;while(aux<t->n&&!nrx_do(t->w[aux].k))aux++;
    if(aux>=t->n)return false;
    size_t type_end=aux;
    if(a==2){
        if(aux<=a+1||!NRX_IS(t->w[aux-1].k,"more","fewer","less"))return false;
        if(q->op==GR_COUNT_MORE&&nrx_eq(t,aux-1,"less"))return false;
        if(!nrx_eq(t,aux-1,"more"))q->op=q->op==GR_COUNT_MORE?GR_COUNT_FEWER:GR_FEWER;
        type_end--;
    }
    size_t j=aux+1;
    while(j<t->n&&!nrx_eq(t,j,join)&&
          !(q->op!=GR_MULTIPLE&&nrx_eq(t,j,"compared")&&j+1<t->n&&NRX_IS(t->w[j+1].k,"with","to")))j++;
    if(j<aux+3||j+1>=t->n)return false;
    size_t reference=j+(nrx_eq(t,j,"compared")?2u:1u);
    q->type=(NrxSpan){a,type_end};q->actor[0]=(NrxSpan){aux+1,j-1};
    q->forms=nrx_eq(t,aux,"did")?LX_PAST:nrx_eq(t,aux,"does")?LX_THIRD:LX_BASE;
    return nrx_lemma(k,t,j-1,LX_BASE,q->lemma)&&gr_reference(k,t,reference,aux,q,&q->actor[1])&&
           gn_query_nominal(k,t,q->type)&&gn_query_nominal(k,t,q->actor[0])&&gn_query_nominal(k,t,q->actor[1])&&
           !gn_words(t,q->actor[0],t,q->actor[1]);
}
/* Exact total qualifiers belong to the count, not to the entity type.
 * A dozen is a cardinal unit; vague plural dozens remain unsupported. */
static bool gr_number(const NrxTokens*t,size_t a,size_t z,uint64_t*n,size_t*end){
    if(a>=z)return false;
    if(z-a>=4&&nrx_eq(t,a,"a")&&nrx_eq(t,a+1,"total")&&nrx_eq(t,a+2,"of")){
        if(!gn_contiguous(t,a,a+4))return false;
        a+=3;
    }
    if(z-a>=2&&nrx_eq(t,z-1,"dozen")){
        uint64_t multiplier=0;size_t stop=0;
        if(a+2==z&&nrx_eq(t,a,"a"))multiplier=1;
        else if(!gn_number(t,a,z-1,&multiplier,&stop)||stop!=z-1)return false;
        if(!gn_contiguous(t,a,z)||multiplier>GN_LIMIT/12u)return false;
        *n=multiplier*12u;*end=z;return true;
    }
    return gn_number(t,a,z,n,end);
}
static void gr_observe(const Knowledge*k,const NrxTokens*t,const NrxTokens*q,const GrQuery*r,ExText proof,GrValue*values){
    if(t->overflow||t->n<4||!gn_endpoint(proof.a,proof.z,t))return;
    for(size_t which=0;which<2;which++){
        for(size_t v=1;v+2<t->n;v++){
            if(!gn_words(t,(NrxSpan){0,v},q,r->actor[which]))continue;
            size_t num_at=v+1;
            bool clear=nrx_match(k,t,v,r->forms,r->lemma);
            /* Affirmative do-support carries tense in the auxiliary. The
             * action and count still require their original exact binding. */
            if(!clear&&v+3<t->n&&nrx_do(t->w[v].k)&&
               (r->forms==LX_PAST?nrx_eq(t,v,"did"):(r->forms==LX_THIRD?nrx_eq(t,v,"does"):nrx_eq(t,v,"do")))&&
               nrx_match(k,t,v+1,LX_BASE,r->lemma)&&gn_space(t->w[v].z,t->w[v+1].a)){
                clear=true;num_at=v+2;
            }
            /* Negative events are never operands; a directly denied role
             * independently contradicts a matching positive count. */
            if(!clear&&nrx_do(t->w[v].k)&&v+3<t->n&&nrx_eq(t,v+1,"not")&&nrx_match(k,t,v+2,LX_BASE,r->lemma)&&
               (r->forms==LX_PAST?nrx_eq(t,v,"did"):(r->forms==LX_THIRD?nrx_eq(t,v,"does"):nrx_eq(t,v,"do"))))num_at=v+3;
            else if(!clear)continue;
            size_t end_type=t->n;
            if(end_type>=2&&nrx_eq(t,end_type-2,"in")&&nrx_eq(t,end_type-1,"total")&&
               gn_contiguous(t,end_type-2,end_type)&&gn_space(t->w[end_type-3].z,t->w[end_type-2].a))end_type-=2;
            else if(end_type>=2&&nrx_eq(t,end_type-1,"altogether")&&
                    gn_space(t->w[end_type-2].z,t->w[end_type-1].a))end_type--;
            const size_t type_len=r->type.z-r->type.a;
            if(end_type<=num_at+type_len-1)continue;
            const size_t type_at=end_type-type_len;
            if(type_at<=num_at||!gn_count_type(t,(NrxSpan){type_at,end_type},q,r->type))continue;
            if(!gn_space(t->w[v-1].z,t->w[v].a)||!gn_space(t->w[num_at-1].z,t->w[num_at].a)||
               !gn_space(t->w[type_at-1].z,t->w[type_at].a))continue;
            uint64_t n=0;size_t end=0;GrValue*x=values+which;
            if(!clear||nrx_risky(t)||!gr_number(t,num_at,type_at,&n,&end)||end!=type_at){x->conflict=true;continue;}
            if(x->found&&x->count!=n){x->conflict=true;continue;}
            x->found=true;x->count=n;x->proof=proof;
        }
    }
}
/* Coordinate two complete source clauses without borrowing a subject,
 * action, or quantity across the conjunction. Number-internal "and"
 * cannot pass the independent complete-clause checks. */
static bool gr_pair_gap(const NrxTokens*t,size_t j){
    const char*p=t->w[j-1].z,*z=t->w[j].a;
    if(p>=z)return false;
    while(p<z&&isspace((unsigned char)*p))p++;
    if(p<z&&*p==','){
        p++;
        if(p>=z||!gn_space(p,z))return false;
    }else if(p!=z)return false;
    return gn_space(t->w[j].z,t->w[j+1].a);
}
static bool gr_observe_pair(const Knowledge*k,const NrxTokens*t,const NrxTokens*q,const GrQuery*r,ExText proof,GrValue*values){
    if(t->overflow||t->n<9||!gn_endpoint(proof.a,proof.z,t))return false;
    GrValue bound[2]={0};bool found=false;
    for(size_t j=4;j+4<t->n;j++){
        if(!NRX_IS(t->w[j].k,"and","while","whereas")||!gr_pair_gap(t,j))continue;
        ExText a={proof.a,t->w[j-1].z},b={t->w[j+1].a,proof.z};
        NrxTokens left=nrx_tokenize(a.a,a.z),right=nrx_tokenize(b.a,b.z);
        GrValue l[2]={0},v[2]={0};
        gr_observe(k,&left,q,r,a,l);
        gr_observe(k,&right,q,r,b,v);
        bool forward=(l[0].found||l[0].conflict)&&(v[1].found||v[1].conflict);
        bool reverse=(l[1].found||l[1].conflict)&&(v[0].found||v[0].conflict);
        if(!forward&&!reverse)continue;
        if(found|| (forward&&reverse)){
            values[0].conflict=true;values[1].conflict=true;return true;
        }
        bound[0]=forward?l[0]:v[0];bound[1]=forward?v[1]:l[1];found=true;
    }
    if(!found)return false;
    for(size_t i=0;i<2;i++){
        if(bound[i].conflict||(values[i].found&&bound[i].found&&values[i].count!=bound[i].count))
            values[i].conflict=true;
        else if(bound[i].found)values[i]=bound[i];
    }
    return true;
}
bool reading_growth_ratio_scope(const Knowledge*k,const char*q){
    if(!k||!q||strlen(q)>CHAT_TEXT_MAX)return false;
    NrxTokens t=nrx_tokenize(q,q+strlen(q));GrQuery request={0};
    return gr_parse(k,&t,&request)&&request.op!=GR_MULTIPLE;
}
bool reading_growth_ratio(const Knowledge*k,const char*b,const ReadIndex*i,const char*q,Evidence*out,bool*polar){
    (void)i;if(!k||!b||!q||!out||!polar||out->n)return true;
    *polar=false;NrxTokens ask=nrx_tokenize(q,q+strlen(q));GrQuery request={0};
    if(!gr_parse(k,&ask,&request))return true;
    GrValue val[2]={0};const char*cursor=b,*a,*z;
    while(!val[0].conflict&&!val[1].conflict&&nrx_sentence(&cursor,&a,&z)){
        while(z>a&&isspace((unsigned char)z[-1]))z--;
        NrxTokens t=nrx_tokenize(a,z);
        ExText proof={a,z};
        if(!gr_observe_pair(k,&t,&ask,&request,proof,val))gr_observe(k,&t,&ask,&request,proof,val);
    }
    if(!val[0].found||!val[1].found||val[0].conflict||val[1].conflict)return true;
    if(!val[1].count&&request.op!=GR_COUNT_MORE&&request.op!=GR_COUNT_FEWER)return true;
    uint64_t n=val[0].count,d=val[1].count;
    if(request.op==GR_MORE){if(n<d)return true;n=(n-d)*100u;}
    else if(request.op==GR_FEWER){if(n>d)return true;n=(d-n)*100u;}
    char result[96];
    if(request.op==GR_COUNT_MORE||request.op==GR_COUNT_FEWER){
        if((request.op==GR_COUNT_MORE&&n<d)||(request.op==GR_COUNT_FEWER&&n>d))return true;
        snprintf(result,sizeof result,"%llu",(unsigned long long)(n>=d?n-d:d-n));
    }else if(!gn_fraction(n,d,request.op==GR_MULTIPLE?"":"%",result))return true;
    /* Both original source coordinates are preserved as one evidence bundle. */
    ChatBuf proof={0};
    bool ok=cb_addn(&proof,val[0].proof.a,(size_t)(val[0].proof.z-val[0].proof.a))&&cb_add(&proof,"\n")&&
            cb_addn(&proof,val[1].proof.a,(size_t)(val[1].proof.z-val[1].proof.a));
    if(ok)ok=evidence_add(out,result,
        request.op==GR_COUNT_MORE||request.op==GR_COUNT_FEWER?"基準量との差（同一作用・対象型）":"基準量に対する比率（同一作用・対象型）",
        proof.s,"reading-growth-ratio-v1");
    free(proof.s);return ok;
}
