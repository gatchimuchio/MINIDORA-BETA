/* SPDX-License-Identifier: Apache-2.0 */
#include "chat_u_event.h"
/* Ordinary reading entry. The provider returns observations only, delegates
 * adoption/conflict to existing HDS; it never mutates an accepted answer. */
static bool quote_scope(const char*a,const char*z,bool*inside){bool seen=*inside;for(const char*p=a;p<z;p++){if(*p=='"'){*inside=!*inside;seen=true;}else if(z-p>=3&&(unsigned char)p[0]==0xe2&&(unsigned char)p[1]==0x80){if((unsigned char)p[2]==0x9c){*inside=true;seen=true;p+=2;}else if((unsigned char)p[2]==0x9d){*inside=false;seen=true;p+=2;}}}return seen;}
static bool bound_fragment(const ReadIndex*i,const UETokens*ask, UETokens *bound,UEQuery*q){if(!i||!i->recent_question||!i->recent_answer||!ask->n||ask->n>3)return false;size_t p=ue_at(ask,0,"and|then")?1:0;if(p>=ask->n)return false;int role=-1;if(ue_at(ask,p,"where"))role=UE_PLACE;else if(ue_at(ask,p,"when"))role=UE_TIME;else if(ue_at(ask,p,"why"))role=UE_CAUSE;else if(ue_at(ask,p,"how"))role=UE_MANNER;else if(ue_at(ask,p,"from")&&ue_at(ask,p+1,"where")){role=UE_ORIGIN;p++;}else if(ue_at(ask,p,"to")&&ue_at(ask,p+1,"whom")){role=UE_RECIPIENT;p++;}
 if(role<0||p+1!=ask->n)return false;
 *bound=ue_tokenize(i->recent_question,i->recent_question+strlen(i->recent_question));if(!ue_query(bound,q)||q->polar||q->open||q->ask==role||q->ask<0||q->ask>=UE_ROLES||ue_span(q->f.slot[role]))return false;
 UETokens prior=ue_tokenize(i->recent_answer,i->recent_answer+strlen(i->recent_answer));if(prior.bad||prior.quotation||!prior.n||prior.n+bound->n>UE_MAX_TOKENS||!ue_np(&prior,(UESpan){0,prior.n}))return false;
 size_t a=bound->n;for(size_t j=0;j<prior.n;j++)bound->w[bound->n++]=prior.w[j];q->f.slot[q->ask]=(UESpan){a,bound->n};q->ask=role;q->spatial=role==UE_PLACE||role==UE_ORIGIN||role==UE_DESTINATION;q->requires_person=false;q->count=false;q->qualifier=NULL;q->type=(UESpan){0,0};q->typed_role=-1;q->fragment=true;return true;}
/* 正準表現だけでは優先根拠にならない。合成元の射影結果が別途必要。 */
static bool exact_count_surface(const char*s){if(!s||!*s)return false;for(;*s;s++)if(!isdigit((unsigned char)*s))return false;return true;}
static bool event_status(const Knowledge*k,const char*body,const ReadIndex*i,const char*question,Evidence*out,bool*polar,bool*recognized,bool*conflict,bool complete_only){(void)k;if(!body||!question||!out||!polar||!recognized||!conflict||out->n)return false;*polar=*recognized=*conflict=false;
 if(strlen(body)>CHAT_DOCUMENT_MAX||strlen(question)>CHAT_QUERY_MAX)return true;
 UETokens ask=ue_tokenize(question,question+strlen(question));UEQuery q={0};bool eventq=ue_query(&ask,&q);if(!eventq){UETokens bound={0};if(bound_fragment(i,&ask,&bound,&q)){ask=bound;eventq=true;}}
 if(complete_only&&(!eventq||q.fragment||q.open||q.polar||q.ask<0||q.ask>=UE_ROLES))return true;
 Evidence e={0};const char*cursor=body,*end=body+strlen(body);size_t ns=0;bool ok=true,inside=false,complete=false;
 while(cursor<end&&ns++<CHAT_DOCUMENT_SEGMENTS&&ok){UETokens t={0};const char*start=cursor;if(!ue_sentence(&cursor,end,&t))break;if(quote_scope(start,cursor,&inside)||t.bad||t.quotation||t.question)continue;UEFrame events[UE_MAX_FRAMES];size_t n=eventq?ue_observe(&t,events,UE_MAX_FRAMES):0;
 for(size_t j=0;j<=n&&ok;j++){char*answer=NULL;bool composed_count=false;if(j<n)ok=ue_project_detail(&t,events+j,&ask,&q,&answer,&composed_count);else if(!complete_only&&(!eventq||!q.polar))ok=ue_attr_project(&t,&ask,&answer);if(!ok){free(answer);break;}if(!answer)continue;
 /* 一件の完全証拠があっても、同じ要求に対する別の観測を捨てない。 */
 bool chain=j<n&&events[j].complete_chain;
 if(chain||(j<n&&q.count&&q.qualifier&&composed_count&&exact_count_surface(answer)))complete=true;
 bool duplicate=false;for(size_t h=0;h<e.n;h++){if(!strcmp(e.e[h].value,answer)){duplicate=true;break;}UETokens old=ue_tokenize(e.e[h].value,e.e[h].value+strlen(e.e[h].value)),fresh=ue_tokenize(answer,answer+strlen(answer));if(!old.bad&&!fresh.bad&&ue_term(&old,(UESpan){0,old.n},&fresh,(UESpan){0,fresh.n})){duplicate=true;break;}}
 if(!duplicate){if(e.n==CHAT_EVIDENCE_MAX){*conflict=true;free(answer);break;}char*proof=ue_copy(&t,j<n&&!(complete_only&&chain)?events[j].proof:(UESpan){0,t.n});if(proof&&strstr(body,proof))ok=evidence_add(&e,answer,"提示資料（事象・意味格座標）",proof,"u-event-semantic-coordinates-v1");free(proof);}free(answer);
 }
 }
 if(!ok){evidence_free(&e);return false;}if(cursor<end){evidence_free(&e);return true;}
 if(complete_only&&!complete){evidence_free(&e);*conflict=false;return true;}
 if(e.n){*recognized=true;*polar=q.polar;*conflict=*conflict||e.n>1;*out=e;}else evidence_free(&e);return true;}
bool reading_u_event_status(const Knowledge*k,const char*b,const ReadIndex*i,const char*q,Evidence*e,bool*p,bool*r,bool*c){return event_status(k,b,i,q,e,p,r,c,false);}
bool reading_u_event_complete_status(const Knowledge*k,const char*b,const ReadIndex*i,const char*q,Evidence*e,bool*p,bool*r,bool*c){return event_status(k,b,i,q,e,p,r,c,true);}
