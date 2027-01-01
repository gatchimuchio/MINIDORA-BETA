/* SPDX-License-Identifier: Apache-2.0 */
#include "chat_u_event.h"
/* Nominalization is independent of finite verb grammar. Accept only explicit
 * binding of both event arguments (agent noun with identifying copula,
 * possessive nominal-of, or event nominal-of with a by-agent), and preserve
 * original noun phrase spans. */
static bool cop(const UETokens*t,size_t i){return ue_at(t,i,"is|was|are|were");}
static bool uncertain(const UETokens*t,size_t j){for(size_t i=0;i<j;i++)if(ue_at(t,i,"rumor|rumour|idea|story|plan|proposal|dream|allegation|possibility|potential|planned|proposed|alleged|future|expected|attempt|attempted|intention|hope|fake|imaginary"))return true;return false;}
static size_t end_np(const UETokens*t,size_t a,size_t z){size_t j=a;for(;j<z;j++){if(j>a&&(ue_gap(t,j,",;:")||ue_preposition(t,j)||cop(t,j)))break;}return j;}
size_t ue_observe_nominal(const UETokens*t,UESpan s,UEFrame*out,size_t cap){if(t->bad||t->quotation||!cap||!ue_span(s)||ue_unasserted(t,s))return 0;size_t n=0;for(size_t j=s.a+1;j+2<s.z&&n<cap;j++){
 if(uncertain(t,j)||!ue_at(t,j+1,"of"))continue;
 const UELex*agent=ue_nominal(t->w[j].k,true),*event=ue_nominal(t->w[j].k,false);UEFrame f={.lex=agent,.proof=s,.tense=UE_PAST};size_t theme=j+2,z=end_np(t,theme,s.z);
 if(theme==z||!ue_np(t,(UESpan){theme,z}))continue;
 if(agent){size_t v=j;while(v>s.a&&ue_at(t,v-1,"a|an|the"))v--;if(v>s.a&&cop(t,v-1)&&v-1>s.a){f.tense=UE_PAST;if(ue_at(t,v-1,"is|are"))f.tense=UE_ANY;/* Identity-based agent nouns describe actual participation, not a plan. */
 if(ue_assign(t,&f,UE_SUBJECT,(UESpan){s.a,v-1})&&ue_assign(t,&f,UE_OBJECT,(UESpan){theme,z})&&(z==s.z||ue_arguments(t,&f,z,s.z,false,NULL))&&ue_np(t,f.slot[UE_SUBJECT])&&!f.limited){out[n++]=f;continue;}}}
 if(!event)continue;
 f=(UEFrame){.lex=event,.proof=s,.tense=UE_PAST};
 if(j>s.a&&ue_at(t,j-1,"'s")&&j-1>s.a&&ue_np(t,(UESpan){s.a,j-1})){f.slot[UE_SUBJECT]=(UESpan){s.a,j-1};f.slot[UE_OBJECT]=(UESpan){theme,z};if(z<s.z&&!ue_arguments(t,&f,z,s.z,false,NULL))continue;if(!f.limited)out[n++]=f;continue;}
 /* Require explicit by-agent, not a locational by phrase. */
 if(ue_at(t,s.a,"the")&&z+1<s.z&&ue_at(t,z,"by")){size_t a=z+1,k=end_np(t,a,s.z);if(a==k||!ue_person_role(t,(UESpan){a,k})||!ue_np(t,(UESpan){a,k}))continue;f.slot[UE_SUBJECT]=(UESpan){a,k};f.slot[UE_OBJECT]=(UESpan){theme,z};if(k<s.z&&!ue_arguments(t,&f,k,s.z,false,NULL))continue;if(!f.limited)out[n++]=f;}
 }
 return n;}
