/* SPDX-License-Identifier: Apache-2.0 */
#include "chat_u_event.h"
bool ue_assign(const UETokens*t,UEFrame*f,UERole role,UESpan s){if(!ue_span(s)||s.z>t->n||(unsigned)role>=UE_ROLES)return false;if(ue_span(f->slot[role])){if(ue_term(t,f->slot[role],t,s))return true;f->limited=true;return false;}f->slot[role]=s;return true;}
/* Semantic preposition selection is a relation between verb, phrase and
 * voice; e.g. by + person (agent) is not by + transport (means), and in +
 * year cannot be a location. */
int ue_prep_role(const UETokens*t,size_t j,size_t z,const UEFrame*f){const char*w=t->w[j].k;UESpan s={j+1,z};unsigned x=f->lex?f->lex->traits:0;
 if(ue_one(w,"because|due"))return UE_CAUSE;
 if(ue_one(w,"from|desde|aus"))return x&UE_MATERIAL?UE_INSTRUMENT:UE_ORIGIN;
 if(ue_one(w,"to|into|onto|hacia|vers|nach")){if(x&UE_TRANSFER||x&UE_SPEECH)return UE_RECIPIENT;if(x&UE_MOVE)return UE_DESTINATION;UEVerb v={0};if(j+1<z&&ue_verb(t,j+1,&v)&&v.form==UE_BASE)return UE_PURPOSE;return -1;}
 if(ue_one(w,"by|using|via|por|mit")){if(ue_temporal(t,s))return UE_TIME;if(f->passive&&ue_one(w,"by|por"))return UE_SUBJECT;return UE_INSTRUMENT;}
 if(ue_one(w,"with|con")){if(x&UE_SPEECH)return UE_RECIPIENT;return UE_INSTRUMENT;}
 if(ue_one(w,"about|regarding"))return UE_TOPIC;
 if(ue_one(w,"after|before|during|since|until"))return UE_TIME;
 if(ue_one(w,"for|para")){if(ue_temporal(t,s))return UE_TIME;if(ue_amount(t,s)&&(x&(UE_TRANSFER|UE_RECEPTION)))return UE_AMOUNT;return UE_PURPOSE;}
 if(ue_one(w,"as"))return UE_COMPLEMENT;
 if(ue_one(w,"at|in|on|en|chez|dans|sur|within"))return ue_temporal(t,s)?UE_TIME:UE_PLACE;
 if(ue_one(w,"through|across|near|inside|outside|under|over|around|between|beside|behind|against"))return UE_PLACE;
 return -1;}
static bool dative(const UETokens*t,UEFrame*f,size_t a,size_t z){if(!(f->lex->traits&UE_DATIVE)||z-a<2)return false;/* Distinct recipient and transferred item require a determiner or
 * possessive at the split; otherwise the whole phrase remains one NP. */for(size_t i=a+1;i<z;i++){if(ue_at(t,i,"the|a|an|my|your|his|her|its|our|their|some|one|two|three|four|five")&&ue_np(t,(UESpan){a,i})&&ue_person_role(t,(UESpan){a,i})&&ue_np(t,(UESpan){i,z})){return ue_assign(t,f,UE_RECIPIENT,(UESpan){a,i})&&ue_assign(t,f,UE_OBJECT,(UESpan){i,z});}}return false;}
static bool amount_comma(const UETokens*t,size_t p){
 if(!p||p>=t->n||t->w[p].a-t->w[p-1].z!=1||*t->w[p-1].z!=',')return false;
 const char*a=t->w[p-1].k,*b=t->w[p].k;
 if(!*a||strlen(b)!=3)return false;
 for(;*a;a++)if(!isdigit((unsigned char)*a))return false;
 for(;*b;b++)if(!isdigit((unsigned char)*b))return false;
 return true;
}
bool ue_arguments(const UETokens*t,UEFrame*f,size_t a,size_t z,bool query,int*omitted){if(a>z||z>t->n)return false;size_t p=a;while(p<z&&ue_adverb(t->w[p].k)&&!ue_at(t,p,"today|yesterday|tomorrow|now|then|here|there|never|not")){if(!ue_assign(t,f,UE_MANNER,(UESpan){p,p+1}))return false;p++;}size_t b=p;
 while(p<z&&!ue_preposition(t,p)){if(p>b&&ue_gap(t,p,",;")&&!amount_comma(t,p))break;if(ue_at(t,p,"but|whereas|although|while|if|unless"))break;if(p>b&&ue_temporal(t,(UESpan){p,z})&&ue_at(t,p,"today|yesterday|tomorrow|tonight"))break;p++;}
 if(b<p){size_t o=p;while(o>b&&ue_adverb(t->w[o-1].k)&&!ue_at(t,o-1,"there|here|now|then"))o--;if(o<p&&!ue_assign(t,f,UE_MANNER,(UESpan){o,p}))return false;
 if(o>b){if(ue_temporal(t,(UESpan){b,o})&&(f->lex->traits&UE_INTRANS))ue_assign(t,f,UE_TIME,(UESpan){b,o});else if(!dative(t,f,b,o)){if(!ue_np(t,(UESpan){b,o}))return false;if(!ue_assign(t,f,UE_OBJECT,(UESpan){b,o}))return false;}}}
 while(p<z){if(ue_at(t,p,"today|yesterday|tomorrow|tonight")&&p+1==z){return ue_assign(t,f,UE_TIME,(UESpan){p,z});}if(!ue_preposition(t,p))return false;size_t pp=p++,start=p;
 if(ue_at(t,pp,"because")&&ue_at(t,p,"of"))start=++p;
 if(ue_at(t,pp,"due")&&ue_at(t,p,"to"))start=++p;
 if(ue_at(t,pp,"because|due")){if(p<z){if(!ue_assign(t,f,UE_CAUSE,(UESpan){start,z}))return false;return true;}}
 if(ue_at(t,pp,"to")&&p<z){UEVerb verb={0};if(!(f->lex->traits&(UE_TRANSFER|UE_MOVE|UE_SPEECH))&&ue_verb(t,p,&verb)&&verb.form==UE_BASE){return ue_assign(t,f,UE_PURPOSE,(UESpan){start,z});}}
 while(p<z&&!ue_preposition(t,p)&&(!ue_gap(t,p,",;")||amount_comma(t,p)))p++;
 int r=ue_prep_role(t,pp,p,f);if(query&&start==p&&p==z){if(omitted&&r>=0&&*omitted<0){*omitted=r;return true;}return false;}if(r<0||start>=p)return false;
 UESpan s={start,p};if(!ue_np(t,s)&&r!=UE_CAUSE&&r!=UE_TIME&&r!=UE_PURPOSE)return false;
 if(!ue_assign(t,f,(UERole)r,s))return false;
 }return !f->limited;}
