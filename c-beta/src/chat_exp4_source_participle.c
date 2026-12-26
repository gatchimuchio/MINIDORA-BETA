/* SPDX-License-Identifier: Apache-2.0 */
#include "chat_exp4_source_private.h"
/* Nonrestrictive participial supplement retains its nominal and matrix.
 * No claim about participial purpose, cause, or implied timing. */
bool sx4_supplement(const Knowledge*k,const NrxTokens*t,SX4Views*v){
    if(t->n<7||!t->w[0].name)return true;
    for(size_t a=1;a+4<t->n&&a<9;a++){
        if(!nrx_gap(t,a,",")||!sx4_nominal(k,t,0,a))continue;
        bool present=lexical_verb_known(k,t->w[a].k,LX_ING);
        bool past=lexical_verb_known(k,t->w[a].k,LX_PART);
        if(!present&&!past)continue;
        for(size_t z=a+2;z+1<t->n&&z-a<14;z++){
            if(!nrx_gap(t,z,",")||!nrx_finite(k,t,z))continue;
            if(!sx4_join(v,t,0,a," ",z,t->n))return false;
            if(past&&!present&&nrx_eq(t,a+1,"by")&&sx4_nominal(k,t,a+2,z)){
                bool was=NRX_IS(t->w[z].k,"was","were","had","did")||lexical_verb_known(k,t->w[z].k,LX_PAST);
                if(!sx4_join(v,t,0,a,was?" was ":" is ",a,z))return false;
            }
            return true;
        }
    }
    return true;
}
bool reading_exp4_source_participle(const Knowledge*k,const char*b,const ReadIndex*i,const char*q,Evidence*e,bool*p){
    return reading_exp4_source_project(k,b,i,q,e,p,sx4_supplement,"reading-participle-projection-v1");
}
