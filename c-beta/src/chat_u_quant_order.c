/* SPDX-License-Identifier: Apache-2.0 */
#include "chat_u_quant.h"
static long double base(const UqFact*f){return f->value*(f->unit?f->unit->scale:1);}
bool uq_order(const UqQuery*q,const UqSelection*s,char value[512],bool*conflict){
 if(s->n<2)return false;
 if(q->polar&&(q->op==UQ_GREATER||q->op==UQ_LESS||q->op==UQ_EQUAL_ACTORS)){
    if(s->n!=2)return false;
    long double a=base(s->rows[0]),b=base(s->rows[1]);
    long double margin=1e-11L*fmaxl(1,fmaxl(fabsl(a),fabsl(b)));
    bool yes=q->op==UQ_GREATER?a>b+margin:q->op==UQ_LESS?a<b-margin:fabsl(a-b)<=margin;
    strcpy(value,yes?"一致":"反証");return true;
 }
 if(q->op!=UQ_MAX_ACTOR&&q->op!=UQ_MIN_ACTOR)return false;
 size_t winner=0;bool tied=false;
 for(size_t i=1;i<s->n;i++){
    long double a=base(s->rows[i]),b=base(s->rows[winner]);
    long double margin=1e-11L*fmaxl(1,fmaxl(fabsl(a),fabsl(b)));
    if(fabsl(a-b)<=margin){tied=true;continue;}
    if(q->op==UQ_MAX_ACTOR?a>b:a<b){winner=i;tied=false;}
 }
 if(tied){*conflict=true;return false;}
 strcpy(value,s->rows[winner]->actor);return true;
}
