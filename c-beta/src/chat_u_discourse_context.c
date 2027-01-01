/* SPDX-License-Identifier: Apache-2.0 */
#include "chat_u_discourse_private.h"
typedef struct {const char*surface;UdRelation rel;} UdContextMarker;
static const UdContextMarker endings[]={
 {"immediately afterward",UD_AFTER},{"immediately afterwards",UD_AFTER},{"after that",UD_AFTER},
 {"subsequently",UD_AFTER},{"afterwards",UD_AFTER},{"afterward",UD_AFTER},{"next",UD_AFTER},{"later",UD_AFTER},
 {"before that",UD_BEFORE},{"previously",UD_BEFORE},{"earlier",UD_BEFORE},
 {"instead",UD_REPLACE},{"as a result",UD_EFFECT},{"in consequence",UD_EFFECT},{"consequently",UD_EFFECT},
 {"nevertheless",UD_CONCESSION},{"despite that",UD_CONCESSION},{"in contrast",UD_CONTRAST},{"on the other hand",UD_CONTRAST},{"in addition",UD_ADDITION},{"to that end",UD_PURPOSE},
 {"después de eso",UD_AFTER},{"después",UD_AFTER},{"antes",UD_BEFORE},{"en su lugar",UD_REPLACE},
 {"ensuite",UD_AFTER},{"auparavant",UD_BEFORE},{"à la place",UD_REPLACE},{"danach",UD_AFTER},{"vorher",UD_BEFORE},
 {"stattdessen",UD_REPLACE}
};
/* Re-use the ordinary source role parser, with only the explicit temporal
 * operator removed. The accepted prior event and the target event remain
 * separate source coordinates. */
bool ud_context(const UdDoc*d,const char*question,UdResult*r){
 size_t anchor=ud_history_anchor(d);if(anchor==UD_NO)return true;
 NDSpan rest={0},s=ud_str(question);UdRelation rel=UD_NONE;
 for(size_t j=0;j<sizeof endings/sizeof *endings;j++){
  if(ud_trail(s,endings[j].surface,&rest)&&ud_span(rest)){rel=endings[j].rel;break;}
 }
 if(rel==UD_NONE)return true;
 char*q=nd_slice(rest);if(!q)return false;
 NDWord w[ND_WORD_LIMIT];size_t n=nd_words(rest,w,ND_WORD_LIMIT);
 /* Fragment-only and ambiguous referent questions are not silently
  * interpreted by a generic source lookup. */
 if(n<3||(!nd_wh(q)&&!nd_polar(q))||nd_reference(q)||
   (n==3&&ND_IS(w[1].key,"happened","occurred","took"))){free(q);return true;}
 size_t a=UD_NO;
 if(rel==UD_BEFORE){
  if(anchor+1<d->n&&d->v[anchor+1].marker==UD_BEFORE)a=anchor+1;
  else if(anchor&&d->v[anchor].marker==UD_AFTER)a=anchor-1;
 }else if(rel==UD_AFTER){
  if(anchor+1<d->n&&d->v[anchor+1].marker==UD_AFTER)a=anchor+1;
  else if(anchor&&d->v[anchor].marker==UD_BEFORE)a=anchor-1;
 }else if(anchor+1<d->n&&d->v[anchor+1].marker==rel)a=anchor+1;
 bool ok=true;
 if(a!=UD_NO&&d->v[a].paragraph==d->v[anchor].paragraph)ok=ud_project_units(r,d,anchor,a,q,rel);
 free(q);return ok;
}
