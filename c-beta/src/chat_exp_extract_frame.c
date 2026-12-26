/* SPDX-License-Identifier: Apache-2.0 */
#include "chat_exp_extract_private.h"

/* General typed WH role gaps, with auxiliaries, aspect, voice, and a
 * predicate-local argument boundary. This operates on explicit source
 * spans, not the partial graph or token-nearest entity. */
bool reading_exp_extract_frame(const Knowledge*k,const char*body,const ReadIndex*i,const char*q,Evidence*out,bool*polar){
    (void)i;if(!k||!body||!q||out->n)return true;*polar=false;
    ExQuery plans[EX_MAX_QUERY];size_t n=ex_queries(k,q,plans,EX_MAX_QUERY);if(!n)return true;
    if(!NRX_IS(plans[0].t.w[0].k,"who","whom","what","which"))return true;
    ExScan scan={body,body+strlen(body),false,false};ExText x;NrxPick pick={0};
    while(!pick.conflict&&!pick.failed&&ex_next(&scan,&x)){
        NrxTokens t=nrx_tokenize(x.a,x.z);if(t.overflow||t.n<2)continue;
        for(size_t j=0;j<n&&!pick.conflict;j++){
            ExQuery*r=plans+j;if(r->gap==EX_PLACE||r->gap==EX_TIME||r->gap==EX_MANNER)continue;
            for(size_t v=1;v<t.n&&!pick.conflict;v++){
                ExMatch m={0};if(!ex_match(k,r,&t,v,&m))continue;
                NrxSpan val={0};
                if(r->gap==EX_AGENT){
                    if(r->passive&&ex_span(r->agent)){
                        for(size_t z=v+1;z<m.right;z++)if(ex_eq(t.w[z].k,"by")){
                            NrxSpan b=ex_preposition(&t,z,m.right);if(ex_span(val)){val=(NrxSpan){0};break;}val=b;
                        }
                    }else val=m.actor;
                }else if(r->gap==EX_OBJECT)val=m.obj;
                else if(r->gap==EX_PREP){
                    for(size_t z=v+1;z<m.right;z++)if(ex_eq(t.w[z].k,r->prep)){
                        NrxSpan b=ex_preposition(&t,z,m.right);if(ex_span(val)){val=(NrxSpan){0};break;}val=b;
                    }
                }
                ExText proof=x;
                if(!ex_span(val)||!ex_type_match(k,&t,val,r,body,&proof))continue;
                ex_add_span(&pick,&t,val,proof,false);
            }
        }
    }
    return nrx_finish(&pick,out,"reading-extended-frame-v1");
}
