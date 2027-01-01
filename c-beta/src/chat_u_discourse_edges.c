/* SPDX-License-Identifier: Apache-2.0 */
#include "chat_u_discourse_private.h"
/* A discourse relation is directed, under its own explicit marker. Its
 * inverse is an answer projection, not a new causal or contrast fact. */
static bool edge(UdRelation marker,UdRelation request,bool*reverse){
 *reverse=false;
 if(marker==request){
  *reverse=(marker==UD_REASON||marker==UD_BEFORE);
  return true;
 }
 if((marker==UD_EFFECT&&request==UD_REASON)||(marker==UD_REASON&&request==UD_EFFECT)||
    (marker==UD_AFTER&&request==UD_BEFORE)||(marker==UD_BEFORE&&request==UD_AFTER)){
  *reverse=(marker==UD_EFFECT||marker==UD_AFTER);return true;
 }
 return false;
}
static bool adjacency(const UdDoc*d,size_t prior,size_t current){
 if(current!=prior+1||!d->v[prior].safe||!d->v[current].safe)return false;
 /* A leading heading or unrelated fragment cannot be promoted to the
  * premise of a causal or temporal assertion. */
 if(d->v[prior].raw.z-d->v[prior].raw.a<4)return false;
 return d->v[current].paragraph==d->v[prior].paragraph;
}
bool ud_edges(const UdDoc*d,const UdQuery*q,UdResult*r){
 if(q->relation==UD_NONE||q->relation==UD_FIRST||q->relation==UD_LAST||q->relation==UD_FORMER||q->relation==UD_CURRENT)return true;
 size_t exact=q->history?ud_history_anchor(d):ud_unique(d,q->anchor);
 char*polar=q->polar_test&&ud_span(q->anchor)?nd_slice(q->anchor):NULL;
 if(q->polar_test&&!polar)return true;
 bool ok=true;
 for(size_t j=1;j<d->n&&ok&&!r->conflict;j++){
  bool reverse=false;
  if(!edge(d->v[j].marker,q->relation,&reverse)||!adjacency(d,j-1,j))continue;
  /* For backward markers the current unit *is* the premise/earlier fact,
     so direct "why?" and "before?" go from the prior unit to this one. */
  size_t anchor=reverse?j:j-1,answer=reverse?j-1:j;
  if(d->v[j].marker==UD_REASON||d->v[j].marker==UD_BEFORE){
   anchor=reverse?j-1:j;answer=reverse?j:j-1;
  }
  bool matched=exact==anchor;
  if(!matched&&polar)ok=ud_polar_anchor(d,anchor,polar,&matched);
  if(ok&&matched)ok=ud_emit_units(r,d,anchor,answer,d->v[answer].content,q->relation);
 }
 free(polar);return ok;
}
