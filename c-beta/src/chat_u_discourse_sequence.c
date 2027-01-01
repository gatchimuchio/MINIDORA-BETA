/* SPDX-License-Identifier: Apache-2.0 */
#include "chat_u_discourse_private.h"
/* Explicit start/terminal markers delimit a sequence, rather than silently
 * taking text order as historical event order. Both endpoints are needed. */
bool ud_sequence(const UdDoc*d,const UdQuery*q,UdResult*r){
 if(q->relation!=UD_FIRST&&q->relation!=UD_LAST)return true;
 for(size_t a=0;a<d->n&&!r->conflict;a++){
  if(d->v[a].marker!=UD_FIRST||!d->v[a].safe)continue;
  for(size_t b=a+1;b<d->n&&d->v[b].paragraph==d->v[a].paragraph;b++){
   if(!d->v[b].safe||d->v[b].marker==UD_FIRST)break;
   if(d->v[b].marker!=UD_LAST)continue;
   bool ok=ud_emit_units(r,d,a,b,d->v[q->relation==UD_FIRST?a:b].content,q->relation);
   if(!ok)return false;
   break;
  }
 }
 return true;
}
