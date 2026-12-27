/* SPDX-License-Identifier: Apache-2.0 */
#include "chat_exp2_extract_private.h"

/* Bind a role from one assertion to its explicit appositive classification
 * in another. A name or occupational title alone is not lexical evidence
 * of class membership. Keep the exact entity and class-phrase coordinates. */
static bool x3c_class(const Knowledge*k,const NrxTokens*t,NrxSpan cls,const ExQuery*q){
    if(!ex_span(cls)||!ex_noun(k,t,cls))return false;
    return xp_equal(t,cls,&q->t,q->type);
}
static bool x3c_entity(const Knowledge*k,const NrxTokens*t,NrxSpan e,const NrxTokens*s,NrxSpan val){
    return ex_span(e)&&ex_noun(k,t,e)&&!ex_pronoun(t->w[e.a].k)&&ex_np_equal(t,e,s,val);
}
static bool x3c_find(const Knowledge*k,const char*body,const NrxTokens*s,NrxSpan value,const ExQuery*q,ExText*proof){
    ExScan scan={body,body+strlen(body),false,false};ExText x;
    while(ex_next(&scan,&x)){
        NrxTokens t=nrx_tokenize(x.a,x.z);if(t.overflow||t.n<3||!ex_safe_coord(&t,0,t.n))continue;
        bool safe=true;for(size_t j=0;j<t.n;j++)if(ex_unasserted(t.w[j].k)||ex_modal(t.w[j].k)){safe=false;break;}
        if(!safe)continue;
        bool found=false;
        for(size_t j=1;j<t.n&&!found;j++){
            if(nrx_gap(&t,j,",")&&nrx_det(t.w[j].k)){
                size_t z=j+1;while(z<t.n&&!nrx_gap(&t,z,",")&&!nrx_aux(t.w[z].k)&&!ex_join(t.w[z].k))z++;
                if((z==t.n||nrx_gap(&t,z,","))&&x3c_entity(k,&t,(NrxSpan){0,j},s,value)&&x3c_class(k,&t,(NrxSpan){j,z},q))found=true;
            }
            if(NRX_IS(t.w[j].k,"named","called")&&j+1<t.n){
                size_t z=j+1;while(z<t.n&&t.w[z].name&&!nrx_gap(&t,z,",;"))z++;
                if(z>j+1&&x3c_class(k,&t,(NrxSpan){0,j},q)&&x3c_entity(k,&t,(NrxSpan){j+1,z},s,value))found=true;
            }
            if(NRX_IS(t.w[j].k,"worked","works","served","serves")&&j+2<t.n&&nrx_eq(&t,j+1,"as")&&x3c_entity(k,&t,(NrxSpan){0,j},s,value)){
                NrxSpan cls=ex_object(&t,j+2,t.n);
                if(x3c_class(k,&t,cls,q))found=true;
            }
        }
        if(found){if(x.a<proof->a)proof->a=x.a;if(x.z>proof->z)proof->z=x.z;return nrx_span_valid(proof->a,proof->z);}
    }
    return false;
}
bool reading_exp3_extract_classification(const Knowledge*k,const char*body,const ReadIndex*i,const char*q,Evidence*out,bool*polar){
    (void)i;if(!k||!body||!q||out->n)return true;*polar=false;
    ExQuery plans[EX_MAX_QUERY];size_t n=ex_queries(k,q,plans,EX_MAX_QUERY);if(!n)return true;
    ExScan scan={body,body+strlen(body),false,false};ExText x;NrxPick p={0};bool augmented=false;
    while(!p.conflict&&!p.failed&&ex_next(&scan,&x)){
        NrxTokens t=nrx_tokenize(x.a,x.z);if(t.overflow||t.n<2)continue;
        for(size_t j=0;j<n&&!p.conflict;j++){
            const ExQuery*r=plans+j;if(!ex_span(r->type)||!NRX_IS(r->t.w[0].k,"which","what")||(r->gap!=EX_OBJECT&&r->gap!=EX_AGENT))continue;
            for(size_t v=1;v<t.n&&!p.conflict;v++){
                ExMatch m={0};if(!ex_match(k,r,&t,v,&m))continue;
                NrxSpan val=r->gap==EX_AGENT?m.actor:m.obj;if(!ex_span(val)||!ex_noun(k,&t,val)||ex_pronoun(t.w[val.a].k))continue;
                if(r->gap==EX_AGENT&&r->passive&&ex_span(r->agent)){val=(NrxSpan){0};for(size_t z=v+1;z<m.right;z++)if(nrx_eq(&t,z,"by"))val=ex_preposition(&t,z,m.right);if(!ex_span(val))continue;}
                ExText proof=x;
                if(ex_type_match(k,&t,val,r,body,&proof))ex_add_span(&p,&t,val,proof,false);
                else if(x3c_find(k,body,&t,val,r,&proof)){augmented=true;ex_add_span(&p,&t,val,proof,false);}
            }
        }
    }
    if(!augmented)p.conflict=true;
    return nrx_finish(&p,out,"reading-expanded-classification-v3");
}
