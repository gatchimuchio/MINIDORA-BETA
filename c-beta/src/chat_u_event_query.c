/* SPDX-License-Identifier: Apache-2.0 */
#include "chat_u_event.h"
static bool aux(const char*w){return ue_one(w,"do|does|did|is|are|am|was|were|has|have|had|will");}
static bool cop(const char*w){return ue_one(w,"is|are|am|was|were");}
static UETense aux_time(const char*w){return ue_one(w,"did|was|were|had")?UE_PAST:ue_one(w,"will")?UE_FUTURE:UE_PRESENT;}
static bool wh(const char*w){return ue_one(w,"who|whom|what|which|where|when|why|how|quién|qué|dónde|cuándo|qui|quoi|où|quand|wer|was|wo|wann");}
static int role_of(const char*w){if(ue_one(w,"where|dónde|où|wo"))return UE_PLACE;if(ue_one(w,"when|cuándo|quand|wann"))return UE_TIME;if(ue_one(w,"why"))return UE_CAUSE;if(ue_one(w,"how"))return UE_MANNER;return -1;}
static bool person(const char*w){return ue_one(w,"who|whom|quién|qui|wer");}
static int preposed(const UETokens*t,size_t i){if(ue_at(t,i,"from|desde|aus"))return UE_ORIGIN;if(ue_at(t,i,"to|hacia|vers|nach"))return UE_RECIPIENT;if(ue_at(t,i,"by"))return UE_SUBJECT;if(ue_at(t,i,"with|using|via"))return UE_INSTRUMENT;if(ue_at(t,i,"at|in|on|en|dans"))return UE_PLACE;if(ue_at(t,i,"for"))return UE_PURPOSE;if(ue_at(t,i,"about|regarding"))return UE_TOPIC;return -1;}
static int kind(const char*w){if(ue_one(w,"year|month|day|date|time|hour|season"))return UE_TIME;if(ue_one(w,"city|town|place|country|location|venue|region|state|district|room|building"))return UE_PLACE;if(ue_one(w,"person|man|woman|boy|girl|people|individual|author|writer|founder|actor|teacher"))return UE_SUBJECT;if(ue_one(w,"reason|cause"))return UE_CAUSE;if(ue_one(w,"means|method|way"))return UE_MANNER;return -1;}
static bool query_tail(const UETokens*t,UEQuery*q,size_t a,size_t z,int*om){if(ue_at(t,a,"not|never")){q->f.negative=true;a++;}if(a==z)return true;
 if(!ue_arguments(t,&q->f,a,z,true,om))return false;
 return !q->f.limited;}
bool ue_query(const UETokens*t,UEQuery*out){if(t->bad||t->quotation||t->n<2||ue_unasserted(t,(UESpan){0,t->n}))return false;UEQuery q={.ask=-1,.typed_role=-1};size_t p=0;int forced=-1;bool front=false;if(ue_at(t,p,"and|then"))p++;
 if(p+1<t->n&&ue_preposition(t,p)&&wh(t->w[p+1].k)){forced=preposed(t,p++);front=true;}
 if(p>=t->n)return false;
 if(wh(t->w[p].k)&&!aux(t->w[p].k)){q.requires_person=person(t->w[p].k);q.ask=role_of(t->w[p].k);q.spatial=q.ask==UE_PLACE;bool typed=ue_at(t,p,"which|what");front=true;p++;
 if(ue_at(t,p,"long")){q.ask=UE_TIME;p++;}
 else if(ue_at(t,p,"many|much")){
 q.count=true;q.ask=UE_AMOUNT;p++;
 if(p<t->n&&!aux(t->w[p].k)){
  size_t start=p,z=p;
  /* A multiword counted class is a bounded argument, not an arbitrary
   * keyword. Only a complete explicit auxiliary boundary licenses it. */
  while(z<t->n&&!aux(t->w[z].k)&&z-start<8)z++;
  if(z<t->n&&aux(t->w[z].k)&&ue_np(t,(UESpan){start,z})){
   q.type=(UESpan){start,z};q.qualifier=t->w[z-1].k;p=z;
  }else{q.qualifier=t->w[p].k;p++;}
 }
}
 else if(typed&&p<t->n&&!aux(t->w[p].k)){bool which=ue_at(t,p-1,"which");UEVerb first={0};bool finite=ue_verb(t,p,&first);if(which||!finite){size_t z=p+1;for(;z<t->n;z++){UEVerb v={0};if(aux(t->w[z].k)||ue_verb(t,z,&v))break;}if(z==t->n||!ue_np(t,(UESpan){p,z}))return false;q.type=(UESpan){p,z};q.qualifier=t->w[z-1].k;q.typed_role=kind(q.qualifier);if(q.typed_role==UE_PLACE)q.spatial=true;if(q.typed_role==UE_SUBJECT)q.requires_person=true;p=z;}}
 if(forced>=0)q.ask=(q.typed_role==UE_TIME&&forced==UE_PLACE)?UE_TIME:forced;
 }else q.polar=true;
 if(p>=t->n)return false;
 bool inv=aux(t->w[p].k),be=false,perfect=false;UETense tense=UE_ANY;if(inv){be=cop(t->w[p].k);perfect=ue_at(t,p,"has|have|had");tense=aux_time(t->w[p].k);p++;if(ue_at(t,p,"not|never")){q.f.negative=true;p++;}}else if(!front)return false;
 int gap=-1;
 /* Subject WH or passive patient WH: the finite predicate is immediate. */
 for(size_t v=p;v<t->n;v++){UEVerb verb={0};if(!ue_resolve_verb(t,v,&verb))continue;UEQuery x=q;size_t a=v;while(a>p&&ue_at(t,a-1,"not|never")){x.f.negative=true;a--;}
 if(v==p&&inv&&!front)continue;
 if(v==p&&!inv&&!front)continue;
 if(v>p&&!ue_np(t,(UESpan){p,a}))continue;
 if(be){if(verb.form==UE_PROGRESS)x.f.progress=true;else if(verb.form==UE_PRETERITE||verb.form==UE_PARTICIPLE)x.f.passive=true;else continue;}
 else if(perfect){if(verb.form!=UE_PRETERITE&&verb.form!=UE_PARTICIPLE)continue;x.f.perfect=true;}
 else if(inv&&verb.form!=UE_BASE&&verb.form!=UE_THIRD)continue;
 else if(!inv&&verb.form!=UE_PRETERITE&&verb.form!=UE_THIRD&&verb.form!=UE_BASE)continue;
 x.f.lex=verb.lex;x.f.tense=tense!=UE_ANY?tense:verb.form==UE_PRETERITE?UE_PAST:UE_PRESENT;
 if(v>p&&!ue_assign(t,&x.f,x.f.passive?UE_OBJECT:UE_SUBJECT,(UESpan){p,a}))continue;
 gap=-1;if(verb.particle){if(!query_tail(t,&x,verb.end,verb.particle,&gap)||!query_tail(t,&x,verb.particle+1,t->n,&gap))continue;}else if(!query_tail(t,&x,verb.end,t->n,&gap))continue;
 if(x.polar){if(gap>=0||(!ue_span(x.f.slot[UE_SUBJECT])&&!ue_span(x.f.slot[UE_OBJECT])))continue;}
 else{if(v>p&&x.ask<0&&x.typed_role>=0&&x.typed_role!=UE_SUBJECT)x.ask=x.typed_role;
 if(gap>=0){if(x.typed_role==UE_TIME&&gap==UE_PLACE)gap=UE_TIME;if(x.ask==UE_AMOUNT&&gap==UE_PURPOSE)gap=UE_AMOUNT;if(x.ask>=0&&x.ask!=UE_PLACE&&x.ask!=UE_MANNER&&x.ask!=gap)continue;x.ask=gap;}
 if(x.ask<0){if(v==p)x.ask=x.f.passive?UE_OBJECT:UE_SUBJECT;else x.ask=x.f.passive?UE_SUBJECT:UE_OBJECT;}
 if(x.ask==UE_PLACE&&forced==UE_RECIPIENT&&x.f.lex->traits&UE_MOVE)x.ask=UE_DESTINATION;
 if(x.ask==UE_RECIPIENT&&x.f.lex->traits&UE_MOVE&&!(x.f.lex->traits&UE_TRANSFER))x.ask=UE_DESTINATION;
 if(ue_span(x.f.slot[x.ask]))continue;}
 if(!x.polar&&!ue_span(x.f.slot[UE_SUBJECT])&&!ue_span(x.f.slot[UE_OBJECT])&&x.ask!=UE_SUBJECT&&x.ask!=UE_OBJECT)continue;
 *out=x;return true;
 }
 /* Explicit open-event request: do not assign an arbitrary noun gap. */
 if(front&&inv&&q.ask<0&&!q.requires_person&&!ue_span(q.type)&&p+1<t->n&&ue_at(t,t->n-1,"do|doing")&&ue_np(t,(UESpan){p,t->n-1})){q.open=true;q.ask=UE_OBJECT;q.f.tense=tense;q.f.progress=be&&ue_at(t,t->n-1,"doing");q.f.slot[UE_SUBJECT]=(UESpan){p,t->n-1};*out=q;return true;}
 return false;}
