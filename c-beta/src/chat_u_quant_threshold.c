/* SPDX-License-Identifier: Apache-2.0 */
#include "chat_u_quant.h"
static bool pass(UqOp op,long double x,long double t){
 switch(op){
 case UQ_ABOVE:case UQ_COUNT_ABOVE:return x>t;
 case UQ_BELOW:case UQ_COUNT_BELOW:return x<t;
 case UQ_COUNT_ATLEAST:case UQ_ATLEAST:return x>=t;
 case UQ_COUNT_ATMOST:case UQ_ATMOST:return x<=t;
 case UQ_EQUAL:case UQ_COUNT_EQUAL:return x==t;
 default:return false;
 }
}
bool uq_threshold(const UqQuery*q,const UqSelection*s,char value[512]){
 if(!s->n||!q->relation->count)return false;
 if(q->op!=UQ_COUNT_ATLEAST&&q->op!=UQ_COUNT_ATMOST&&(q->op<UQ_ABOVE||q->op>UQ_COUNT_EQUAL||q->op==UQ_GREATER||q->op==UQ_LESS||q->op==UQ_RATIO))return false;
 ChatBuf b={0};size_t n=0;
 for(size_t i=0;i<s->n;i++)if(pass(q->op,s->rows[i]->value,q->threshold)){
    if(n&&!cb_add(&b,q->japanese?"、":", ")){free(b.s);return false;}
    if(!cb_add(&b,s->rows[i]->actor)){free(b.s);return false;}
    n++;
 }
 if(q->op==UQ_COUNT_ABOVE||q->op==UQ_COUNT_BELOW||q->op==UQ_COUNT_EQUAL||q->op==UQ_COUNT_ATLEAST||q->op==UQ_COUNT_ATMOST){
    free(b.s);snprintf(value,512,"%zu",n);return true;
 }
 if(!n||b.failed||b.n>=512){free(b.s);return false;}
 strcpy(value,b.s);free(b.s);return true;
}
