/* SPDX-License-Identifier: Apache-2.0 */
#include "chat_u_quant.h"
#include "chat_ja_quant.h"

static bool aux(const char*s,const char**tense){
 if(NRX_IS(s,"did","was","were")){*tense="過去";return true;}
 if(NRX_IS(s,"do","does","is","are","am")){*tense="現在";return true;}
 return false;
}
static bool actors(const NrxTokens*t,size_t a,size_t z,UqQuery*q){
 if(a>=z)return false;
 while(a<z){
    size_t i=a+1;
    while(i<z&&!nrx_eq(t,i,"and")&&!nrx_gap(t,i,","))i++;
    if(q->n==8||!uq_name(t,a,i,q->actor[q->n]))return false;
    for(size_t j=0;j<q->n;j++)if(chat_equal(q->actor[j],q->actor[q->n]))return false;
    q->n++;a=i<z&&nrx_eq(t,i,"and")?i+1:i;
 }
 return true;
}
static bool count_question(const NrxTokens*t,UqQuery*q){
 if(t->n<5||!nrx_eq(t,0,"how")||!nrx_eq(t,1,"many"))return false;
 size_t a=2;bool sum=false;
 if(nrx_eq(t,a,"total")){sum=true;a++;}
 size_t v=a+1;
 while(v<t->n&&!nrx_do(t->w[v].k))v++;
 if(v>=t->n||!aux(t->w[v].k,&q->tense)||!uq_item(t,a,v,q->item))return false;
 size_t z=t->n;
 if(z>v+3&&NRX_IS(t->w[z-1].k,"altogether","combined","together")){sum=true;z--;}
 if(z>v+4&&nrx_eq(t,z-2,"in")&&nrx_eq(t,z-1,"total")){sum=true;z-=2;}
 if(z<=v+2)return false;
 q->relation=uq_verb(t->w[z-1].k,NULL);
 if(!q->relation||!actors(t,v+1,z-1,q))return false;
 if(!q->relation->count){
    q->unit=uq_unit(q->item);
    if(!q->unit||strcmp(q->unit->dimension,q->relation->dimension))return false;
    q->item[0]=0;
 }
 if(q->n>1&&!sum)return false;
 q->op=sum?UQ_SUM:UQ_VALUE;return true;
}
static bool count_rank(const NrxTokens*t,UqQuery*q){
 if(t->n<3)return false;
 size_t verb=1;
 if(nrx_eq(t,0,"which")){
    while(verb<t->n&&!uq_verb(t->w[verb].k,NULL))verb++;
    if(verb<=1||verb>=t->n||!uq_item(t,1,verb,q->class_name))return false;
 }else if(nrx_eq(t,0,"who"))q->person_request=true;
 else return false;
 const char*tense=NULL;
 q->relation=uq_verb(t->w[verb].k,&tense);
 if(!q->relation)return false;
 q->tense=!strcmp(tense,"基本")?"現在":tense;
 size_t a=verb+1;if(nrx_eq(t,a,"the"))a++;
 if(a>=t->n)return false;
 if(NRX_IS(t->w[a].k,"most","fewest","least")){
    q->op=nrx_eq(t,a,"most")?UQ_MAX_ACTOR:UQ_MIN_ACTOR;
    if(!q->relation->count&&a+1==t->n)return true;
    if(!uq_item(t,a+1,t->n,q->item))return false;
    if(!q->relation->count){
       q->unit=uq_unit(q->item);
       if(!q->unit||strcmp(q->unit->dimension,q->relation->dimension))return false;
       q->item[0]=0;
    }
    return true;
 }
 if(!q->relation->count)return false;
 if(NRX_IS(t->w[a].k,"more","fewer")&&nrx_eq(t,a+1,"than")){
    q->op=nrx_eq(t,a,"more")?UQ_ABOVE:UQ_BELOW;a+=2;
 }else if(nrx_eq(t,a,"at")&&a+2<t->n&&NRX_IS(t->w[a+1].k,"least","most")){
    q->op=nrx_eq(t,a+1,"least")?UQ_ATLEAST:UQ_ATMOST;a+=2;
 }else if(nrx_eq(t,a,"exactly")){q->op=UQ_EQUAL;a++;}
 else return false;
 size_t end=0;
 return uq_number(t,a,t->n,&q->threshold,&end)&&uq_item(t,end,t->n,q->item);
}
static bool scalar(const NrxTokens*t,UqQuery*q){
 if(t->n<3)return false;
 size_t a=0;
 if(nrx_eq(t,0,"how")){
    if(nrx_eq(t,1,"much")&&t->n>=7){
       UqOp cmp=UQ_NONE;
       if(!uq_alias_property(t->w[2].k,&q->relation,&cmp)||(cmp!=UQ_GREATER&&cmp!=UQ_LESS)||!aux(t->w[3].k,&q->tense))return false;
       size_t i=5;while(i<t->n&&!nrx_eq(t,i,"than"))i++;
       if(i+1>=t->n||!uq_name(t,4,i,q->actor[0])||!uq_name(t,i+1,t->n,q->actor[1]))return false;
       q->op=UQ_DIFFERENCE;q->direction=cmp==UQ_GREATER?1:-1;q->n=2;return true;
    }
    q->relation=uq_attribute(t->w[1].k);
    if(!q->relation)return false;
    if(aux(t->w[2].k,&q->tense)){
       size_t z=t->n;
       if(nrx_do(t->w[2].k)){
          if(z<=4)return false;
          const UqRelation*r=uq_verb(t->w[z-1].k,NULL);
          if(r!=q->relation)return false;
          z--;
       }
       if(!actors(t,3,z,q)||q->n!=1)return false;
       q->op=UQ_VALUE;return true;
    }
    return false;
 }
 if(nrx_eq(t,0,"which")&&nrx_eq(t,1,"of")){
    size_t i=3;
    while(i<t->n&&!aux(t->w[i].k,&q->tense))i++;
    if(i>=t->n||!actors(t,2,i,q)||q->n<2)return false;
    size_t rank=i+1;if(nrx_eq(t,rank,"the"))rank++;
    if(rank+1!=t->n||!uq_alias_property(t->w[rank].k,&q->relation,&q->op))return false;
    if(q->op==UQ_GREATER)q->op=UQ_MAX_ACTOR;
    if(q->op==UQ_LESS)q->op=UQ_MIN_ACTOR;
    return q->op==UQ_MAX_ACTOR||q->op==UQ_MIN_ACTOR;
 }
 if(nrx_eq(t,0,"who")||nrx_eq(t,0,"which")){
    q->person_request=nrx_eq(t,0,"who");a=1;
    if(a+1>=t->n||!aux(t->w[a].k,&q->tense))return false;
    a++;if(nrx_eq(t,a,"the"))a++;
    if(a+1==t->n&&uq_alias_property(t->w[a].k,&q->relation,&q->op))return q->op==UQ_MAX_ACTOR||q->op==UQ_MIN_ACTOR;
    if(a+2==t->n&&nrx_eq(t,a,"most")&&nrx_eq(t,a+1,"expensive")){
       q->relation=uq_relation("価格");q->op=UQ_MAX_ACTOR;return true;
    }
    return false;
 }
 if(aux(t->w[0].k,&q->tense)){
    for(size_t i=2;i+2<t->n;i++){
       UqOp op;const UqRelation*r=NULL;
       if(nrx_eq(t,i+1,"than")&&uq_alias_property(t->w[i].k,&r,&op)&&
          (op==UQ_GREATER||op==UQ_LESS)&&uq_name(t,1,i,q->actor[0])&&uq_name(t,i+2,t->n,q->actor[1])){
           q->relation=r;q->op=op;q->n=2;q->polar=true;return true;
       }
    }
    return false;
 }
 return false;
}
static bool threshold_count(const NrxTokens*t,UqQuery*q){
 if(t->n<10||!nrx_eq(t,0,"how")||!nrx_eq(t,1,"many")||!nrx_eq(t,2,"of"))return false;
 size_t v=4;const char*tense=NULL;
 while(v<t->n&&!(q->relation=uq_verb(t->w[v].k,&tense)))v++;
 if(v>=t->n||!q->relation->count||!actors(t,3,v,q)||q->n<2)return false;
 q->tense=!strcmp(tense,"基本")?"現在":tense;
 size_t a=v+1;
 if(nrx_eq(t,a,"more")&&nrx_eq(t,a+1,"than")){q->op=UQ_COUNT_ABOVE;a+=2;}
 else if(nrx_eq(t,a,"fewer")&&nrx_eq(t,a+1,"than")){q->op=UQ_COUNT_BELOW;a+=2;}
 else if(nrx_eq(t,a,"exactly")){q->op=UQ_COUNT_EQUAL;a++;}
 else if(nrx_eq(t,a,"at")&&nrx_eq(t,a+1,"least")){q->op=UQ_COUNT_ATLEAST;a+=2;}
 else if(nrx_eq(t,a,"at")&&nrx_eq(t,a+1,"most")){q->op=UQ_COUNT_ATMOST;a+=2;}
 else return false;
 size_t end=0;return uq_number(t,a,t->n,&q->threshold,&end)&&uq_item(t,end,t->n,q->item);
}
/* Only a grammar-bound counted theme may neutralize a reporting homograph.
   Preserve risk operators in the governing clause and actor coordinates. */
static bool query_item_safe(const NrxTokens*t,size_t a,size_t z){
 NrxTokens copy=*t;
 for(size_t i=a;i<z;i++)if(NRX_IS(copy.w[i].k,"reports","claims","plans","hopes"))
    strcpy(copy.w[i].k,"nominal");
 return !uq_risky(&copy);
}
/* Explicit event aggregates retain the item, action, tense and cohort. */
static bool counted_aggregate(const NrxTokens*t,UqQuery*q){
 if(t->n<8||!nrx_eq(t,0,"what")||!aux(t->w[1].k,&q->tense))return false;
 size_t a=2;if(nrx_eq(t,a,"the"))a++;
 if(a>=t->n)return false;
 static const struct{const char*word;UqOp op;} ops[]={
  {"average",UQ_AVERAGE},{"mean",UQ_AVERAGE},{"total",UQ_SUM},{"combined",UQ_SUM},
  {"median",UQ_MEDIAN},{"maximum",UQ_MAX_VALUE},{"minimum",UQ_MIN_VALUE},
  {"range",UQ_RANGE},{"difference",UQ_DIFFERENCE},{"ratio",UQ_RATIO},{"midrange",UQ_MIDRANGE},
  {"highest",UQ_MAX_VALUE},{"lowest",UQ_MIN_VALUE}
 };
 if(nrx_eq(t,a,"mean")&&nrx_eq(t,a+1,"absolute")&&nrx_eq(t,a+2,"deviation")){q->op=UQ_MAD;a+=3;}
 else if(nrx_eq(t,a,"population")&&nrx_eq(t,a+1,"standard")&&nrx_eq(t,a+2,"deviation")){q->op=UQ_POP_SD;a+=3;}
 else if(nrx_eq(t,a,"sample")&&nrx_eq(t,a+1,"standard")&&nrx_eq(t,a+2,"deviation")){q->op=UQ_SAMPLE_SD;a+=3;}
 else for(size_t i=0;i<sizeof ops/sizeof *ops;i++)if(nrx_eq(t,a,ops[i].word)){q->op=ops[i].op;a++;break;}
 if(nrx_eq(t,a,"of"))a++;
 if(nrx_eq(t,a,"the"))a++;
 if(q->op==UQ_NONE||!nrx_eq(t,a,"number")||!nrx_eq(t,a+1,"of"))return false;
 a+=2;size_t sep=a+1;
 while(sep<t->n&&!NRX_IS(t->w[sep].k,"that","which"))sep++;
 if(sep>=t->n||sep+3>=t->n||!uq_item(t,a,sep,q->item)||!query_item_safe(t,a,sep))return false;
 const char*verb_tense=NULL;q->relation=uq_verb(t->w[t->n-1].k,&verb_tense);
 if(!q->relation||!q->relation->count||!actors(t,sep+1,t->n-1,q)||q->n<2)return false;
 if(strcmp(verb_tense,"未特定")&&strcmp(verb_tense,"基本")&&strcmp(q->tense,verb_tense))return false;
 return (q->op!=UQ_DIFFERENCE&&q->op!=UQ_RATIO)||q->n==2;
}
static bool counted_comparison(const NrxTokens*t,UqQuery*q){
 if(t->n<7||!aux(t->w[0].k,&q->tense)||!NRX_IS(t->w[0].k,"did","do","does"))return false;
 for(size_t v=2;v+4<t->n;v++){
   const char*verb_tense=NULL;const UqRelation*r=uq_verb(t->w[v].k,&verb_tense);
   if(!r||!r->count||!NRX_IS(verb_tense,"基本","未特定")||!NRX_IS(t->w[v+1].k,"more","fewer"))continue;
   size_t a=v+2,z=a+1;while(z<t->n&&!nrx_eq(t,z,"than"))z++;
   if(z+1>=t->n||!uq_item(t,a,z,q->item)||!query_item_safe(t,a,z)||!uq_name(t,1,v,q->actor[0])||!uq_name(t,z+1,t->n,q->actor[1])||chat_equal(q->actor[0],q->actor[1]))return false;
   q->relation=r;q->n=2;q->polar=true;q->op=nrx_eq(t,v+1,"more")?UQ_GREATER:UQ_LESS;return true;
 }
 return false;
}
/* Directional difference: actor order is part of the requested operation. */
static bool counted_difference(const NrxTokens*t,UqQuery*q){
 if(t->n<9||!nrx_eq(t,0,"how")||!nrx_eq(t,1,"many")||!NRX_IS(t->w[2].k,"more","fewer"))return false;
 size_t v=4;while(v<t->n&&!NRX_IS(t->w[v].k,"did","do","does"))v++;
 if(v+4>=t->n||!aux(t->w[v].k,&q->tense)||!uq_item(t,3,v,q->item)||!query_item_safe(t,3,v))return false;
 for(size_t i=v+2;i+2<t->n;i++){
    const char*tense=NULL;const UqRelation*r=uq_verb(t->w[i].k,&tense);
    if(!r||!r->count||!NRX_IS(tense,"基本","未特定")||!nrx_eq(t,i+1,"than"))continue;
    if(!uq_name(t,v+1,i,q->actor[0])||!uq_name(t,i+2,t->n,q->actor[1])||chat_equal(q->actor[0],q->actor[1]))return false;
    q->relation=r;q->op=UQ_DIFFERENCE;q->direction=nrx_eq(t,2,"more")?1:-1;q->n=2;return true;
 }
 return false;
}
/* A cohort is explicit; an unrelated source actor must not enter the
 * requested ranking. Preserve governing action, count theme and tense. */
static bool counted_cohort(const NrxTokens*t,UqQuery*q){
 if(t->n<8)return false;
 if(!(nrx_eq(t,0,"which")&&nrx_eq(t,1,"of"))&&
    !(nrx_eq(t,0,"who")&&nrx_eq(t,1,"among")))return false;
 for(size_t v=3;v+3<t->n;v++){
    const char*tense=NULL;const UqRelation*r=uq_verb(t->w[v].k,&tense);
    if(!r||!r->count||!tense)continue;
    size_t a=v+1;if(nrx_eq(t,a,"the"))a++;
    if(!NRX_IS(t->w[a].k,"most","fewest","least")||a+1>=t->n)continue;
    UqQuery trial={0};
    if(!actors(t,2,v,&trial)||trial.n<2||!uq_item(t,a+1,t->n,trial.item)||
       !query_item_safe(t,a+1,t->n))continue;
    trial.relation=r;trial.tense=!strcmp(tense,"基本")?"現在":tense;
    trial.op=nrx_eq(t,a,"most")?UQ_MAX_ACTOR:UQ_MIN_ACTOR;
    *q=trial;return true;
 }
 return false;
}
/* Quantitative comparison of two explicit actors, without confusing
 * equality with equality against a numeric threshold. */
static bool counted_same(const NrxTokens*t,UqQuery*q){
 if(t->n<10||!NRX_IS(t->w[0].k,"did","do","does")||!aux(t->w[0].k,&q->tense))return false;
 for(size_t v=2;v+7<t->n;v++){
    const char*tense=NULL;const UqRelation*r=uq_verb(t->w[v].k,&tense);
    if(!r||!r->count||!NRX_IS(tense,"基本","未特定"))continue;
    size_t a=v+1;
    if(nrx_eq(t,a,"the"))a++;
    if(!nrx_eq(t,a,"same")||!nrx_eq(t,a+1,"number")||!nrx_eq(t,a+2,"of"))continue;
    a+=3;size_t z=a+1;
    while(z<t->n&&!nrx_eq(t,z,"as"))z++;
    if(z+1>=t->n||!uq_item(t,a,z,q->item)||!query_item_safe(t,a,z)||
       !uq_name(t,1,v,q->actor[0])||!uq_name(t,z+1,t->n,q->actor[1])||
       chat_equal(q->actor[0],q->actor[1]))return false;
    q->relation=r;q->n=2;q->op=UQ_EQUAL_ACTORS;q->polar=true;return true;
 }
 return false;
}
/* Exact ratio A/B, not an absolute difference or percentage.
 * "times more" is not accepted because its conventional readings differ. */
static bool counted_ratio(const NrxTokens*t,UqQuery*q){
 if(t->n<11||!nrx_eq(t,0,"how")||!nrx_eq(t,1,"many")||!nrx_eq(t,2,"times")||
    !nrx_eq(t,3,"as")||!nrx_eq(t,4,"many"))return false;
 size_t d=6;while(d<t->n&&!NRX_IS(t->w[d].k,"did","do","does"))d++;
 if(d+4>=t->n||!aux(t->w[d].k,&q->tense)||!uq_item(t,5,d,q->item)||
    !query_item_safe(t,5,d))return false;
 for(size_t v=d+2;v+2<t->n;v++){
    const char*tense=NULL;const UqRelation*r=uq_verb(t->w[v].k,&tense);
    if(!r||!r->count||!NRX_IS(tense,"基本","未特定")||!nrx_eq(t,v+1,"as"))continue;
    if(!uq_name(t,d+1,v,q->actor[0])||!uq_name(t,v+2,t->n,q->actor[1])||
       chat_equal(q->actor[0],q->actor[1]))return false;
    q->relation=r;q->n=2;q->op=UQ_RATIO;return true;
 }
 return false;
}
/* An explicit quantified event is a typed operand, not just an actor
 * adjacent to a number. Both operands must name the same count relation,
 * item and compatible tense before a relational calculation is offered. */
typedef struct {size_t item_a,item_z;char item[UQ_NAME],actor[UQ_NAME];const UqRelation*relation;const char*tense;} CountOperand;
static bool count_operand(const NrxTokens*t,size_t a,size_t z,CountOperand*out){
 if(nrx_eq(t,a,"the"))a++;
 if(z<=a+5||!nrx_eq(t,a,"number")||!nrx_eq(t,a+1,"of"))return false;
 a+=2;size_t sep=a+1;
 while(sep<z&&!NRX_IS(t->w[sep].k,"that","which"))sep++;
 if(sep+2>=z||!uq_item(t,a,sep,out->item)||!uq_name(t,sep+1,z-1,out->actor))return false;
 out->relation=uq_verb(t->w[z-1].k,&out->tense);
 if(!out->relation||!out->relation->count)return false;
 out->item_a=a;out->item_z=sep;return true;
}
static bool counted_operands(const NrxTokens*t,UqQuery*q){
 if(t->n<17||!nrx_eq(t,0,"what")||!aux(t->w[1].k,&q->tense))return false;
 size_t a=2;if(nrx_eq(t,a,"the"))a++;
 const char *join=NULL;
 if(nrx_eq(t,a,"percentage")&&nrx_eq(t,a+1,"change")&&nrx_eq(t,a+2,"from")){
   q->op=UQ_PERCENT_CHANGE;join="to";a+=3;
 }else if(nrx_eq(t,a,"ratio")&&nrx_eq(t,a+1,"of")){
   q->op=UQ_RATIO;join="to";a+=2;
 }else if(nrx_eq(t,a,"difference")&&nrx_eq(t,a+1,"between")){
   q->op=UQ_DIFFERENCE;join="and";a+=2;
 }else return false;
 for(size_t j=a+5;j+5<t->n;j++){
   if(!nrx_eq(t,j,join))continue;
   CountOperand x={0},y={0};
   if(!count_operand(t,a,j,&x)||!count_operand(t,j+1,t->n,&y))continue;
   if(x.relation!=y.relation||!chat_equal(x.item,y.item)||chat_equal(x.actor,y.actor))return false;
   if((!NRX_IS(x.tense,"基本","未特定")&&strcmp(q->tense,x.tense))||
      (!NRX_IS(y.tense,"基本","未特定")&&strcmp(q->tense,y.tense)))return false;
   NrxTokens copy=*t;
   for(size_t k=0;k<copy.n;k++)
     if(((k>=x.item_a&&k<x.item_z)||(k>=y.item_a&&k<y.item_z))&&
        NRX_IS(copy.w[k].k,"reports","claims","plans","hopes"))strcpy(copy.w[k].k,"nominal");
   if(uq_risky(&copy))return false;
   strcpy(q->item,x.item);strcpy(q->actor[0],x.actor);strcpy(q->actor[1],y.actor);
   q->relation=x.relation;q->n=2;return true;
 }
 return false;
}
static bool percent_change(const NrxTokens*t,UqQuery*q){
 if(t->n<9||!nrx_eq(t,0,"what")||!aux(t->w[1].k,&q->tense))return false;
 size_t a=2;if(nrx_eq(t,a,"the"))a++;
 if(!nrx_eq(t,a,"percentage")||!nrx_eq(t,a+1,"change")||!nrx_eq(t,a+2,"in"))return false;
 a+=3;if(a+4>=t->n||!(q->relation=uq_attribute(t->w[a].k))||!nrx_eq(t,a+1,"from"))return false;
 size_t z=a+2;while(z<t->n&&!nrx_eq(t,z,"to"))z++;
 if(z>=t->n||!uq_name(t,a+2,z,q->actor[0])||!uq_name(t,z+1,t->n,q->actor[1])||chat_equal(q->actor[0],q->actor[1]))return false;
 q->op=UQ_PERCENT_CHANGE;q->n=2;return true;
}
static bool statistic(const NrxTokens*t,UqQuery*q){
 if(t->n<5||!nrx_eq(t,0,"what")||!aux(t->w[1].k,&q->tense))return false;
 size_t a=2;if(nrx_eq(t,a,"the"))a++;
 if(a>=t->n)return false;
 static const struct{const char*word;UqOp op;} ops[]={
 {"average",UQ_AVERAGE},{"mean",UQ_AVERAGE},{"total",UQ_SUM},{"combined",UQ_SUM},
 {"maximum",UQ_MAX_VALUE},{"minimum",UQ_MIN_VALUE},{"highest",UQ_MAX_VALUE},{"lowest",UQ_MIN_VALUE},
 {"range",UQ_RANGE},{"difference",UQ_DIFFERENCE},{"ratio",UQ_RATIO},{"median",UQ_MEDIAN},{"midrange",UQ_MIDRANGE}
 };
 q->op=UQ_VALUE;
 if(nrx_eq(t,a,"mean")&&nrx_eq(t,a+1,"absolute")&&nrx_eq(t,a+2,"deviation")){q->op=UQ_MAD;a+=3;}
 else if(nrx_eq(t,a,"population")&&nrx_eq(t,a+1,"standard")&&nrx_eq(t,a+2,"deviation")){q->op=UQ_POP_SD;a+=3;}
 else if(nrx_eq(t,a,"sample")&&nrx_eq(t,a+1,"standard")&&nrx_eq(t,a+2,"deviation")){q->op=UQ_SAMPLE_SD;a+=3;}
 else for(size_t i=0;i<sizeof ops/sizeof *ops;i++)if(nrx_eq(t,a,ops[i].word)){q->op=ops[i].op;a++;break;}
 if(q->op>=UQ_MEDIAN&&q->op<=UQ_SAMPLE_SD&&nrx_eq(t,a,"of"))a++;
 if(a>=t->n)return false;
 if(nrx_eq(t,a,"in")&&q->op==UQ_DIFFERENCE)a++;
 if(a>=t->n)return false;
 q->relation=uq_attribute(t->w[a].k);if(!q->relation)return false;
 a++;
 if(a==t->n)return q->op!=UQ_VALUE&&q->op!=UQ_DIFFERENCE&&q->op!=UQ_RATIO;
 if(nrx_eq(t,a,"of")||nrx_eq(t,a,"between")){
    if(!actors(t,a+1,t->n,q))return false;
    if(q->op==UQ_VALUE)return q->n==1;
    if(q->op==UQ_DIFFERENCE||q->op==UQ_RATIO)return q->n==2;
    return q->n>=2;
 }
 return false;
}
bool uq_query_en(const char*s,UqQuery*out){
 NrxTokens t=nrx_tokenize(s,s+strlen(s));
 if(t.overflow||t.n<3)return false;
 typedef bool(*Parse)(const NrxTokens*,UqQuery*);
 const Parse parsers[]={count_question,count_rank,scalar,percent_change,statistic,threshold_count};
 if(!uq_risky(&t))for(size_t i=0;i<sizeof parsers/sizeof *parsers;i++){
    UqQuery q={0};if(parsers[i](&t,&q)){*out=q;return true;}
 }
 const Parse bound[]={counted_aggregate,counted_comparison,counted_difference,counted_cohort,counted_same,counted_ratio,counted_operands};
 for(size_t i=0;i<sizeof bound/sizeof *bound;i++){
    UqQuery q={0};if(bound[i](&t,&q)){*out=q;return true;}
 }
 return false;
}
bool uq_query_ja(const char*s,UqQuery*out){
 JqSpan q=jq_question(s),actor={0},rest={0},attr={0};
 UqQuery r={0};r.japanese=true;r.tense="未特定";
 if(jq_risky(q))return false;
 if(jq_cut_suffix(&q,"ですか")||jq_cut_suffix(&q,"でしょうか")){}
 else (void)jq_cut_suffix(&q,"か");
 if(jq_split(q,"の",&actor,&rest)&&jq_split(rest,"は",&attr,&rest)){
    char key[UQ_NAME];
    if(!jq_coord(actor)||!jq_copy(actor,r.actor[0],UQ_NAME)||!jq_copy(attr,key,sizeof key))return false;
    r.relation=uq_attribute(key);
    if(r.relation&&(jq_is(rest,"いくつ")||jq_is(rest,"何歳")||jq_is(rest,"何点")||jq_is(rest,"何人")||jq_is(rest,"いくら")||jq_is(rest,"どれくらい"))){
       r.n=1;r.op=UQ_VALUE;*out=r;return true;
    }
 }
 /* 明示対象の集合を一つの属性に射影。 */
 static const struct{const char*s;UqOp op;} calc[]={
   {"平均",UQ_AVERAGE},{"合計",UQ_SUM},{"最大値",UQ_MAX_VALUE},{"最小値",UQ_MIN_VALUE},{"差",UQ_DIFFERENCE},{"範囲",UQ_RANGE},{"中央値",UQ_MEDIAN},{"中間範囲",UQ_MIDRANGE},{"平均絶対偏差",UQ_MAD},{"母標準偏差",UQ_POP_SD},{"標本標準偏差",UQ_SAMPLE_SD}
 };
 JqSpan first={0},second={0};
 const char*boundary=jq_find(q,"の");
 if(boundary){
   actor=jq_trim((JqSpan){q.a,boundary});rest=jq_trim((JqSpan){boundary+strlen("の"),q.z});
 }
 if(boundary&&jq_split(actor,"と",&first,&second)&&jq_split(rest,"の",&attr,&rest)){
    char key[UQ_NAME];if(!jq_copy(attr,key,sizeof key))return false;
    r.relation=uq_attribute(key);
    if(!r.relation||!jq_coord(first)||!jq_coord(second)||!jq_copy(first,r.actor[0],UQ_NAME)||
       !jq_copy(second,r.actor[1],UQ_NAME)||chat_equal(r.actor[0],r.actor[1]))return false;
    for(size_t i=0;i<sizeof calc/sizeof *calc;i++)if(jq_is(rest,calc[i].s)){
       r.n=2;r.op=calc[i].op;*out=r;return true;
    }
 }
 return false;
}
bool uq_parse(const char*q,UqQuery*out){
 memset(out,0,sizeof *out);if(!q||strlen(q)>CHAT_QUERY_MAX)return false;
 return uq_query_en(q,out)||uq_query_ja(q,out);
}
