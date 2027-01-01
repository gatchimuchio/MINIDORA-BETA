/* SPDX-License-Identifier: Apache-2.0 */
#include "chat_u_event.h"
/* Split particle constructions are observed only for an explicitly
 * separable verb class and an intervening literal NP. A directional
 * preposition is not a particle. */
bool ue_separable(const UETokens*t,size_t a,UEVerb*out){if(a+2>=t->n)return false;
 if(!ue_one(t->w[a].k,"set|sets|setting|put|puts|putting|take|takes|took|taking|taken|pick|picks|picked|picking|drop|drops|dropped|dropping|turn|turns|turned|turning|hand|hands|handed|handing|write|writes|wrote|written|writing|note|noted|notes|noting|switch|switched|switches|switching|shut|shuts|shutting|look|looked|looks|looking|call|called|calls|calling|carry|carried|carries|carrying|fill|filled|fills|filling|give|gives|gave|given|giving|cut|cuts|cutting|let|lets|letting|use|uses|using|used"))return false;
 for(size_t j=a+2;j<t->n&&j-a<=24;j++){if(!ue_at(t,j,"up|down|off|on|in|out|away|apart|together|over|back"))continue;UESpan np={a+1,j};if(!ue_np(t,np))return false;for(size_t h=np.a;h<np.z;h++)if(ue_preposition(t,h))return false;UETokens pair={.n=2};pair.w[0]=t->w[a];pair.w[1]=t->w[j];UEVerb v={0};if(ue_verb(&pair,0,&v)&&v.end==2&&strchr(v.lex->base,' ')){v.end=a+1;v.particle=j;*out=v;return true;}}
 return false;}
/* 空間型は直接目的語の格から推測せず、原文の明示場所名詞で束縛。
 * 人物への訪問・接触、抽象対象への到達を場所に変換しない。 */
static bool location_word(const char*w){return ue_one(w,"place|location|site|spot|area|region|territory|country|nation|state|province|county|district|city|town|village|borough|suburb|capital|station|stop|terminal|airport|airfield|harbor|harbour|port|dock|pier|depot|garage|warehouse|workshop|office|shop|store|market|mall|school|college|university|library|museum|gallery|theater|theatre|cinema|hospital|clinic|restaurant|cafe|hotel|inn|hostel|home|house|apartment|flat|building|hall|room|bedroom|kitchen|bathroom|classroom|laboratory|lab|cellar|basement|attic|barn|shed|factory|mill|farm|ranch|field|garden|park|playground|stadium|arena|court|gym|church|temple|mosque|shrine|castle|palace|fort|prison|jail|island|peninsula|continent|coast|shore|beach|bay|cove|ocean|sea|lake|river|stream|canal|mountain|hill|valley|plain|forest|woods|woodland|desert|cave|tunnel|bridge|road|street|avenue|lane|path|trail|highway|motorway|route|crossroad|intersection|platform|track|yard|courtyard|camp|campground|village|square|plaza|center|centre|north|south|east|west|corner|inside|outside|ground|floor|ceiling|wall|table|shelf|drawer|box|bag|pocket|cabinet|chest|container|cupboard|barrel|basket|bed|pillow|bench|chair|desk|car|bus|train|airplane|aircraft|ship|boat|vehicle|truck");}
bool ue_location_phrase(const UETokens*t,UESpan a){a=ue_trim(t,a);if(!ue_span(a)||a.z>t->n)return false;size_t head=a.z-1;for(size_t j=a.a;j<a.z;j++){if(ue_at(t,j,"toy|fake|model|replica|mock|virtual|fictional|imaginary|portrait|statue|picture|photograph|map|alleged"))return false;if(j>a.a&&ue_at(t,j,"of|named|called")){head=j-1;break;}}return location_word(t->w[head].k);}
/* A spatial preposition attached to an event is additional location evidence
 * for a proper toponym, not proof from capitalization in an object slot. */
bool ue_location_explicit(const UETokens*t,UESpan a){a=ue_trim(t,a);if(!ue_span(a)||a.z>t->n||ue_temporal(t,a))return false;if(ue_location_phrase(t,a))return true;for(size_t j=a.a;j<a.z;j++)if(!t->w[j].name&&!ue_at(t,j,"of|de|del|la|van|von"))return false;return !ue_at(t,a.a,"he|she|it|they|him|her|them|i|you|we|us|this|that|the|a|an");}
/* Place/destination/origin are not interchangeable. A goal relation may
 * have a spatial direct object, but unknown object type cannot fill the gap. */
UESpan ue_effective_role(const UETokens*t,const UEFrame*f,UERole role){UESpan empty={0,0};
 if(role==UE_PLACE&&ue_span(f->slot[UE_PLACE])&&ue_span(f->slot[UE_DESTINATION])&&!ue_term(t,f->slot[UE_PLACE],t,f->slot[UE_DESTINATION]))return empty;
 if(ue_span(f->slot[role]))return f->slot[role];
 if(!f->lex)return empty;
 if(role==UE_PLACE&&ue_span(f->slot[UE_DESTINATION]))return f->slot[UE_DESTINATION];
 bool goal=ue_one(f->lex->key,"到着|訪問|入場|渡航"),origin=ue_one(f->lex->key,"退出|脱出");
 if(goal||origin){if(role==UE_OBJECT){/* An arrival/entry endpoint or exit/escape origin is a direct complement view. */if(goal&&ue_span(f->slot[UE_DESTINATION]))return f->slot[UE_DESTINATION];if(origin&&ue_span(f->slot[UE_ORIGIN]))return f->slot[UE_ORIGIN];if(ue_one(f->lex->key,"到着|入場")&&ue_span(f->slot[UE_PLACE]))return f->slot[UE_PLACE];}
 if(ue_location_phrase(t,f->slot[UE_OBJECT])){if(role==UE_PLACE||(role==UE_DESTINATION&&goal)||(role==UE_ORIGIN&&origin))return f->slot[UE_OBJECT];}
 if(role==UE_DESTINATION&&ue_one(f->lex->key,"到着|入場")&&ue_span(f->slot[UE_PLACE]))return f->slot[UE_PLACE];}
 return empty;}

bool ue_resolve_verb(const UETokens*t,size_t a,UEVerb*out){UEVerb v={0};bool ok=ue_verb(t,a,&v);/* Contiguous lexical unit takes priority. */if(ok&&v.end>a+1){*out=v;return true;}UEVerb split={0};if(ue_separable(t,a,&split)){*out=split;return true;}if(ok)*out=v;return ok;}
