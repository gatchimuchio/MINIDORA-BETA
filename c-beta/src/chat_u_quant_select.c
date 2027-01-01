/* SPDX-License-Identifier: Apache-2.0 */
#include "chat_u_quant.h"

/* Keep arbitrary noun payloads intact; compare only the final noun
   morphology under an identical modifier coordinate. */
static bool item_equal(const char*a,const char*b){
 if(chat_equal(a,b))return true;
 const char*ha=strrchr(a,' '),*hb=strrchr(b,' ');
 if((ha==NULL)!=(hb==NULL))return false;
 if(!ha)return lexical_noun_equal(a,b);
 size_t n=(size_t)(ha-a),m=(size_t)(hb-b);
 return n==m&&!memcmp(a,b,n)&&lexical_noun_equal(ha+1,hb+1);
}
static bool comparable(const UqFact*a,const UqFact*b){
 if(a->relation!=b->relation||!item_equal(a->item,b->item))return false;
 if(!a->unit||!b->unit)return a->unit==b->unit;
 if(strcmp(a->unit->dimension,b->unit->dimension))return false;
 /* Exchange rates are not a universal unit conversion. Temperature has
    no additive interpretation; only the explicitly registered scale. */
 if(NRX_IS(a->unit->dimension,"通貨","温度"))return a->unit==b->unit;
 return true;
}
static long double base(const UqFact*f){return f->value*(f->unit?f->unit->scale:1);}
static bool equal_value(const UqFact*a,const UqFact*b){
 return comparable(a,b)&&fabsl(base(a)-base(b))<=1e-11L*fmaxl(1,fmaxl(fabsl(base(a)),fabsl(base(b))));
}
static void append(UqSelection*s,const UqFact*f){
 for(size_t i=0;i<s->n;i++){
    if(!comparable(s->rows[i],f)){s->conflict=true;return;}
    if(chat_equal(s->rows[i]->actor,f->actor)){
       if(!equal_value(s->rows[i],f))s->conflict=true;
       return; /* repeated fact is not a newly counted occurrence */
    }
 }
 if(s->n<UQ_MAX)s->rows[s->n++]=f;else s->conflict=true;
}
static bool matches(const UqFact*f,const UqQuery*q){
 if(f->relation!=q->relation||!item_equal(f->item,q->item))return false;
 if(q->tense&&strcmp(q->tense,"未特定")&&strcmp(f->tense,"未特定")&&strcmp(q->tense,f->tense))return false;
 if(q->unit&&(!f->unit||strcmp(q->unit->dimension,f->unit->dimension)))return false;
 if(q->person_request&&!isupper((unsigned char)f->actor[0]))return false;
 if(q->class_name[0]){
    const char*last=strrchr(f->actor,' ');last=last?last+1:f->actor;
    bool class_match=chat_equal(last,q->class_name);
    size_t n=strlen(q->class_name);
    if(!class_match&&strlen(f->actor)>n+1&&f->actor[n]==' '){
       char prefix[UQ_NAME];memcpy(prefix,f->actor,n);prefix[n]=0;
       class_match=chat_equal(prefix,q->class_name)&&(isupper((unsigned char)f->actor[n+1])||isdigit((unsigned char)f->actor[n+1]));
    }
    if(!class_match)return false;
 }
 if(q->unit&&f->unit&&!strcmp(f->unit->dimension,"通貨")&&f->unit!=q->unit)return false;
 return true;
}
bool uq_select(const UqTable*t,const UqQuery*q,UqSelection*s){
 memset(s,0,sizeof *s);
 if(t->limited)return true;
 if(q->n){
    for(size_t a=0;a<q->n;a++){
       size_t old=s->n;
       for(size_t i=0;i<t->n;i++)if(matches(t->rows+i,q)&&chat_equal(t->rows[i].actor,q->actor[a]))append(s,t->rows+i);
       if(s->n==old){s->n=0;return true;}
    }
 }else for(size_t i=0;i<t->n;i++)if(matches(t->rows+i,q))append(s,t->rows+i);
 return true;
}
bool uq_render_number(const UqQuery*q,const UqFact*f,long double value,char out[512]){
 if(!isfinite(value)||fabsl(value)>1e15L)return false;
 const UqUnit*u=q->unit?q->unit:f->unit;
 long double x=u?value/u->scale:value;
 if(fabsl(x)<1e-12L)x=0;
 /* 12 significant digits are a rendering limit, not a claim that
    a source measurement has extra precision. */
 bool show=u&&!q->unit&&!NRX_IS(f->relation->key,"年齢","得点","人口");
 int n=show?snprintf(out,512,q->japanese?"%.12Lg%s":"%.12Lg %s",x,q->japanese?u->key:u->en):snprintf(out,512,"%.12Lg",x);
 return n>0&&n<512;
}
