/* SPDX-License-Identifier: Apache-2.0 */
#include "chat_exp4_wh_private.h"

/* Open type questions use the requested nominal class as a constraint,
 * not as a finite list of animal, occupation or object answer types.
 * Source-defined class edges supplement the lexical class relation. */
typedef struct{NrxSpan type,anchor;bool cop,past;size_t rest;} C5Field;
static bool c5f_parse(const Knowledge*k,const NrxTokens*t,C5Field*r){
    if(t->overflow||t->n<5||!NRX_IS(t->w[0].k,"what","which")||!NRX_IS(t->w[1].k,"kind","type","sort","category")||!nrx_eq(t,2,"of"))return false;
    size_t j=4;while(j<t->n&&!nrx_aux(t->w[j].k)&&!lexical_verb_known(k,t->w[j].k,LX_PAST|LX_THIRD))j++;
    if(j>=t->n||!w4_nominal(k,t,(NrxSpan){3,j}))return false;
    r->type=(NrxSpan){3,j};r->rest=j;
    if(nrx_cop(t->w[j].k)&&w4_nominal(k,t,(NrxSpan){j+1,t->n})){
        r->anchor=(NrxSpan){j+1,t->n};r->cop=true;r->past=NRX_IS(t->w[j].k,"was","were");
    }
    return true;
}
static bool c5f_nominal_class(const Knowledge*k,const NrxTokens*t,NrxSpan x,const NrxTokens*q,NrxSpan cls){
    if(!ex_span(x)||!w4_nominal(k,t,x))return false;
    const char*h=t->w[x.z-1].k,*c=q->w[cls.z-1].k;
    if(w4_equiv(k,t->w+x.z-1,q->w+cls.z-1))return x.z-x.a>1&&!nrx_det(t->w[x.z-2].k);
    if(cls.z-cls.a!=1||t->w[x.z-1].name||!k->lexicon)return false;
    LexClassResult r=LEX_UNOBSERVED;
    return lexicon_classify(k->lexicon,h,c,&r,NULL)&&r==LEX_CONFIRMED;
}
static bool c5f_defined(const Knowledge*k,const char*b,const NrxTokens*t,NrxSpan x,const NrxTokens*q,NrxSpan cls,ExText*p){
    if(c5f_nominal_class(k,t,x,q,cls))return true;
    if(!ex_span(x)||x.z-x.a>10)return false;
    ExScan scan={b,b+strlen(b),false,false};ExText s;
    while(ex_next(&scan,&s)){
        NrxTokens z=nrx_tokenize(s.a,s.z);if(!w4_asserted(&z)||z.n<3)continue;
        for(size_t j=1;j+1<z.n;j++)if(nrx_cop(z.w[j].k)&&w4_anchor(k,&z,(NrxSpan){0,j},t,x)){
            size_t a=j+1;if(nrx_det(z.w[a].k))a++;
            if(a+2<z.n&&NRX_IS(z.w[a].k,"kind","type","sort","category")&&nrx_eq(&z,a+1,"of"))a+=2;
            if(w4_anchor(k,&z,(NrxSpan){a,z.n},q,cls)){
                if(s.a<p->a)p->a=s.a;
                if(s.z>p->z)p->z=s.z;
                return nrx_span_valid(p->a,p->z);
            }
        }
    }
    return false;
}
static void c5f_offer(const Knowledge*k,const char*b,const NrxTokens*t,NrxSpan x,const NrxTokens*q,const C5Field*r,ExText s,NrxPick*p){
    if(ex_span(x)&&c5f_defined(k,b,t,x,q,r->type,&s))ex_add_span(p,t,x,s,false);
}
bool reading_exp5_wh_classfield(const Knowledge*k,const char*b,const ReadIndex*i,const char*q,Evidence*out,bool*polar){
    (void)i;if(!k||!b||!q||!out||!polar||out->n)return true;
    *polar=false;NrxTokens ask=nrx_tokenize(q,q+strlen(q));C5Field r={0};if(!c5f_parse(k,&ask,&r))return true;
    ChatBuf simplified={0};if(!cb_add(&simplified,"What ")||!cb_add(&simplified,ask.w[r.rest].a)){free(simplified.s);return false;}
    ExQuery plans[EX_MAX_QUERY];size_t n=ex_queries(k,simplified.s,plans,EX_MAX_QUERY);ExScan scan={b,b+strlen(b),false,false};ExText s;NrxPick p={0};
    while(!p.conflict&&!p.failed&&ex_next(&scan,&s)){
        NrxTokens t=nrx_tokenize(s.a,s.z);if(!w4_asserted(&t))continue;
        if(r.cop){
            for(size_t j=1;j+1<t.n;j++)if(nrx_cop(t.w[j].k)&&NRX_IS(t.w[j].k,"was","were")==r.past&&w4_anchor(k,&t,(NrxSpan){0,j},&ask,r.anchor)){
                NrxSpan val=ex_object(&t,j+1,t.n);
                if(ex_span(val))c5f_offer(k,b,&t,val,&ask,&r,s,&p);
            }
            continue;
        }
        for(size_t z=0;z<n&&!p.conflict;z++)for(size_t j=1;j<t.n&&!p.conflict;j++){
            ExQuery mapped=plans[z];mapped.agent=(NrxSpan){0};mapped.object=(NrxSpan){0};mapped.tail=(NrxSpan){0};ExMatch m={0};
            const ExQuery*x=plans+z;
            if(ex_span(x->tail)||!ex_match(k,&mapped,&t,j,&m)||!w4_anchor(k,&t,m.actor,&x->t,x->agent)||!w4_anchor(k,&t,m.obj,&x->t,x->object))continue;
            NrxSpan val=x->gap==EX_AGENT?m.actor:x->gap==EX_OBJECT?m.obj:(NrxSpan){0};
            if(x->gap==EX_AGENT&&x->passive&&ex_span(x->agent)){
                val=(NrxSpan){0};for(size_t a=j+1;a<m.right;a++)if(nrx_eq(&t,a,"by"))val=ex_preposition(&t,a,m.right);
            }
            c5f_offer(k,b,&t,val,&ask,&r,s,&p);
        }
    }
    free(simplified.s);return nrx_finish(&p,out,"reading-expanded-wh-classfield-v5");
}
