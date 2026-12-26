/* SPDX-License-Identifier: Apache-2.0 */
#include "chat_exp4_source_private.h"
/* Independent conjuncts retain their actors. Shared-subject coordination
 * is projected only with two finite verbs, never with infinitives. */
bool sx4_coord(const Knowledge*k,const NrxTokens*t,SX4Views*v){
    size_t subject=sx4_subject_end(k,t,0,t->n);if(!subject)return true;
    for(size_t j=subject+2;j+1<t->n;j++){
        bool is_and=nrx_eq(t,j,"and"),is_but=nrx_eq(t,j,"but");
        if(!is_and&&!is_but&&!nrx_gap(t,j,";"))continue;
        size_t next=is_and||is_but?j+1:j;
        size_t second=sx4_subject_end(k,t,next,t->n);
        if(second){
            if(!sx4_slice(v,t,0,j)||!sx4_slice(v,t,next,t->n))return false;
            break;
        }
        if(is_and&&nrx_finite(k,t,next)&&!nrx_aux(t->w[next].k)&&next+1<t->n){
            if(nrx_aux(t->w[subject].k))continue;
            if(!sx4_slice(v,t,0,j)||!sx4_join(v,t,0,subject," ",next,t->n))return false;
            break;
        }
    }
    return true;
}
bool reading_exp4_source_coordination(const Knowledge*k,const char*b,const ReadIndex*i,const char*q,Evidence*e,bool*p){
    return reading_exp4_source_project(k,b,i,q,e,p,sx4_coord,"reading-conjunct-projection-v1");
}
