/* SPDX-License-Identifier: Apache-2.0 */
#include "chat_exp4_source_private.h"
static bool subordinating(const char*s){return NRX_IS(s,"when","after","before","while","although","though","because","since","once");}
bool sx4_subord(const Knowledge*k,const NrxTokens*t,SX4Views*v){
    if(t->n<5)return true;
    if(subordinating(t->w[0].k)){
        for(size_t j=3;j+1<t->n;j++)if(nrx_gap(t,j,",")&&sx4_subject_end(k,t,1,j)&&sx4_subject_end(k,t,j,t->n)){
            if(!sx4_slice(v,t,j,t->n))return false;
            if(!NRX_IS(t->w[0].k,"before","once","since")&&!sx4_slice(v,t,1,j))return false;
            break;
        }
    }else if(sx4_subject_end(k,t,0,t->n)){
        for(size_t j=3;j+2<t->n;j++)if(subordinating(t->w[j].k)&&sx4_subject_end(k,t,j+1,t->n)){
            if(!sx4_slice(v,t,0,j))return false;
            if(!NRX_IS(t->w[j].k,"before","once","since")&&!sx4_slice(v,t,j+1,t->n))return false;
            break;
        }
    }
    return true;
}
bool reading_exp4_source_subordinate(const Knowledge*k,const char*b,const ReadIndex*i,const char*q,Evidence*e,bool*p){
    if(er_scope(q)||er_prefix(q,"why ")||er_prefix(q,"when ")||er_prefix(q,"how long "))return true;
    return reading_exp4_source_project(k,b,i,q,e,p,sx4_subord,"reading-subordinate-projection-v1");
}
