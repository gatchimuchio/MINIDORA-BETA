/* SPDX-License-Identifier: Apache-2.0 */
#include "chat_u_discourse_private.h"
/* Renaming a state as current is permitted only with an observed same
 * discourse contrast. A past observation without an explicit update
 * cannot answer a present-state question. */
static bool same_actor(NDSpan x,NDSpan y){
 NDWord a[ND_WORD_LIMIT],b[ND_WORD_LIMIT];size_t n=nd_words(x,a,ND_WORD_LIMIT),m=nd_words(y,b,ND_WORD_LIMIT);
 if(!n||!m)return false;
 size_t h=0;
 while(h<n&&h<m&&!strcmp(a[h].key,b[h].key)&&h<8)h++;
 if(!h||h==n||h==m)return false;
 /* At least one full explicit actor token, not just 'the/a'. */
 if(h==1&&ND_IS(a[0].key,"the","a","an","this","that","it","he","she","they","his","her","their","we","i","you"))return false;
 return true;
}
bool ud_temporal(const UdDoc*d,const UdQuery*q,UdResult*r){
 if(q->relation!=UD_FORMER&&q->relation!=UD_CURRENT)return true;
 size_t anchor=q->history?ud_history_anchor(d):ud_unique(d,q->anchor);
 /* A request with an explicit/accepted anchor binds the update to that
  * event; a bare state request requires an unambiguous pair. */
 for(size_t j=1;j<d->n&&!r->conflict;j++){
  const UdUnit*a=d->v+j-1,*b=d->v+j;
  if(a->marker!=UD_FORMER||b->marker!=UD_CURRENT||!a->safe||!b->safe||a->paragraph!=b->paragraph||
    !same_actor(a->content,b->content))continue;
  if(anchor!=UD_NO&&anchor!=j&&anchor!=j-1)continue;
  if(anchor==UD_NO&&!q->history&&ud_span(q->anchor))continue;
  size_t pick=q->relation==UD_FORMER?j-1:j;
  if(!ud_emit_units(r,d,j-1,j,d->v[pick].content,q->relation))return false;
 }
 return true;
}
