/* SPDX-License-Identifier: Apache-2.0 */
#include "chat_exp4_source_private.h"
bool sx4_appos(const Knowledge*k,const NrxTokens*t,SX4Views*v){
    if(t->n<6)return true;
    for(size_t a=1;a+3<t->n&&a<10;a++){
        if(!nrx_gap(t,a,",")||!sx4_nominal(k,t,0,a))continue;
        for(size_t z=a+2;z+1<t->n&&z-a<10;z++){
            if(!nrx_gap(t,z,",")||!nrx_finite(k,t,z)||!sx4_nominal(k,t,a,z))continue;
            if(!sx4_join(v,t,0,a," ",z,t->n))return false;
            if(t->w[0].name&&!nrx_det(t->w[0].k)&&nrx_det(t->w[a].k)){
                bool past=NRX_IS(t->w[z].k,"was","were","had","did")||
                    (!nrx_aux(t->w[z].k)&&lexical_verb_known(k,t->w[z].k,LX_PAST)&&!lexical_verb_known(k,t->w[z].k,LX_THIRD));
                if(!sx4_join(v,t,0,a,past?" was ":" is ",a,z))return false;
            }
            return true;
        }
    }
    return true;
}
bool reading_exp4_source_apposition(const Knowledge*k,const char*b,const ReadIndex*i,const char*q,Evidence*e,bool*p){
    return reading_exp4_source_project(k,b,i,q,e,p,sx4_appos,"reading-apposition-projection-v1");
}
