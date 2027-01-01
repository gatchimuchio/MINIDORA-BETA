/* SPDX-License-Identifier: Apache-2.0 */
#include "chat_u_discourse_private.h"
/* Corrections do not retroactively revise all earlier observations. An
 * explicitly marked correction must follow an adopted source coordinate;
 * the current question still has to bind the corrected predicate/role. */
bool ud_correction(const UdDoc*d,const char*q,UdResult*r){
 size_t anchor=ud_history_anchor(d);if(anchor==UD_NO||anchor+1>=d->n)return true;
 const UdUnit*u=d->v+anchor+1;
 if(u->marker!=UD_CORRECT||u->paragraph!=d->v[anchor].paragraph)return true;
 NDSpan s=ud_strip(ud_str(q)),rest={0};
 static const char*const tail[]={"actually","really","in fact","in reality","en realidad","en fait","tatsächlich",NULL};
 static const char*const start[]={"actually","in fact","really",NULL};
 bool own=false;
 for(size_t j=0;tail[j];j++)if(ud_trail(s,tail[j],&rest)&&ud_span(rest)){own=true;break;}
 if(!own)for(size_t j=0;start[j];j++)if(ud_lead(s,start[j],&rest)&&ud_span(rest)){own=true;break;}
 ChatBuf infix={0};
 if(!own){
  NDWord w[ND_WORD_LIMIT];size_t n=nd_words(s,w,ND_WORD_LIMIT),at=n;
  for(size_t j=1;j+1<n;j++)if(ND_IS(w[j].key,"actually","really")){
   if(at!=n)return true;
   at=j;
  }
  if(at==n)return true;
  if(!cb_addn(&infix,s.a,(size_t)(w[at].s.a-s.a))||!cb_addn(&infix,w[at+1].s.a,(size_t)(s.z-w[at+1].s.a))){free(infix.s);return false;}
  rest=ud_str(infix.s);own=true;
 }
 char*x=nd_slice(rest);free(infix.s);if(!x)return false;
 bool ok=true;
 if((nd_wh(x)||nd_polar(x))&&!nd_reference(x))ok=ud_project_units(r,d,anchor,anchor+1,x,UD_CORRECT);
 free(x);return ok;
}
