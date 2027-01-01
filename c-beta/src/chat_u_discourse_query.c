/* SPDX-License-Identifier: Apache-2.0 */
#include "chat_u_discourse_private.h"
typedef struct {const char*text;UdRelation relation;bool polar;} UdQuestionSurface;
/* Shared relation operators, not separate language-dependent decisions.
 * A full literal anchor can be a source sentence, a quoted sentence, or
 * the uniquely adopted source event designated by a discourse pronoun. */
static const UdQuestionSurface qprefix[]={
 {"what happened as a result of",UD_EFFECT,false},{"what happened because of",UD_EFFECT,false},
 {"what was the consequence of",UD_EFFECT,false},{"what was the result of",UD_EFFECT,false},
 {"what happened consequently",UD_EFFECT,false},{"what happened as a result",UD_EFFECT,false},
 {"what was the consequence",UD_EFFECT,false},{"what was the result",UD_EFFECT,false},
 {"what caused",UD_REASON,false},{"what was the reason for",UD_REASON,false},{"why",UD_REASON,true},
 {"what happened immediately after",UD_AFTER,false},{"what happened right after",UD_AFTER,false},
 {"what happened next after",UD_AFTER,false},{"what happened after",UD_AFTER,false},
 {"what happened immediately before",UD_BEFORE,false},{"what happened right before",UD_BEFORE,false},
 {"what happened before",UD_BEFORE,false},{"what happened next",UD_AFTER,false},{"what happened afterwards",UD_AFTER,false},
 {"what happened afterward",UD_AFTER,false},{"what happened subsequently",UD_AFTER,false},{"what happened previously",UD_BEFORE,false},
 {"what happened earlier",UD_BEFORE,false},{"what happened instead of",UD_REPLACE,false},{"what happened instead",UD_REPLACE,false},
 {"what actually happened",UD_CORRECT,false},{"what really happened",UD_CORRECT,false},{"what was the correction to",UD_CORRECT,false},
 {"what was the contrasting statement to",UD_CONTRAST,false},{"what happened in contrast",UD_CONTRAST,false},{"what happened in spite of",UD_CONCESSION,false},{"what happened despite",UD_CONCESSION,false},{"what happened nevertheless",UD_CONCESSION,false},{"what happened even so",UD_CONCESSION,false},
 {"what was the contrast",UD_CONTRAST,false},{"how was this rephrased",UD_RESTATE,false},
 {"what does that mean",UD_RESTATE,false},{"what did that mean",UD_RESTATE,false},{"what does this mean",UD_RESTATE,false},
 {"how was that restated",UD_RESTATE,false},{"how was this restated",UD_RESTATE,false},
 {"what example was given for",UD_EXAMPLE,false},{"what example was given",UD_EXAMPLE,false},{"what was the example",UD_EXAMPLE,false},
 {"what else was mentioned about",UD_ADDITION,false},{"what else was mentioned",UD_ADDITION,false},
 {"what was added",UD_ADDITION,false},{"what was done for that purpose",UD_PURPOSE,false},
 {"what was done to that end",UD_PURPOSE,false},{"what happened at first",UD_FIRST,false},
 {"what happened initially",UD_FIRST,false},{"what happened at the beginning",UD_FIRST,false},
 {"what happened in the end",UD_LAST,false},{"what happened finally",UD_LAST,false},
 {"what was the former state",UD_FORMER,false},{"what was the previous state",UD_FORMER,false},
 {"what is the current state",UD_CURRENT,false},{"what is the state now",UD_CURRENT,false},
 {"qué ocurrió como resultado de",UD_EFFECT,false},{"qué pasó como resultado de",UD_EFFECT,false},
 {"qué ocurrió como resultado",UD_EFFECT,false},{"cuál fue el resultado",UD_EFFECT,false},{"cuál fue la causa",UD_REASON,false},
 {"qué pasó después de",UD_AFTER,false},{"qué ocurrió después de",UD_AFTER,false},{"qué pasó después",UD_AFTER,false},
 {"qué pasó antes de",UD_BEFORE,false},{"qué pasó antes",UD_BEFORE,false},{"qué pasó en cambio",UD_CONTRAST,false},
 {"qué pasó en su lugar",UD_REPLACE,false},{"qué ocurrió realmente",UD_CORRECT,false},{"qué significa eso",UD_RESTATE,false},
 {"qué ejemplo se dio",UD_EXAMPLE,false},{"qué más se mencionó",UD_ADDITION,false},
 {"qué ocurrió al principio",UD_FIRST,false},{"qué ocurrió finalmente",UD_LAST,false},
 {"que s'est-il passé à la suite de",UD_EFFECT,false},{"quel a été le résultat",UD_EFFECT,false},
 {"quelle était la raison",UD_REASON,false},{"que s'est-il passé après",UD_AFTER,false},
 {"que s'est-il passé avant",UD_BEFORE,false},{"que s'est-il passé ensuite",UD_AFTER,false},
 {"que s'est-il réellement passé",UD_CORRECT,false},{"qu'est-ce que cela signifie",UD_RESTATE,false},
 {"quel exemple a été donné",UD_EXAMPLE,false},{"que s'est-il passé au début",UD_FIRST,false},
 {"que s'est-il passé finalement",UD_LAST,false},
 {"was geschah danach",UD_AFTER,false},{"was geschah vorher",UD_BEFORE,false},{"was war die folge",UD_EFFECT,false},
 {"was war der grund",UD_REASON,false},{"was geschah stattdessen",UD_REPLACE,false},
 {"was geschah tatsächlich",UD_CORRECT,false},{"was bedeutet das",UD_RESTATE,false},{"welches beispiel wurde genannt",UD_EXAMPLE,false},
 {"was geschah zuerst",UD_FIRST,false},{"was geschah schließlich",UD_LAST,false},
 {"その結果は何か",UD_EFFECT,false},{"結果は何",UD_EFFECT,false},{"理由は何",UD_REASON,false},{"なぜ",UD_REASON,false},
 {"その後何が起きた",UD_AFTER,false},{"次に何が起きた",UD_AFTER,false},{"その前に何が起きた",UD_BEFORE,false},
 {"代わりに何が起きた",UD_REPLACE,false},{"実際には何が起きた",UD_CORRECT,false},
 {"どういう意味",UD_RESTATE,false},{"どんな例",UD_EXAMPLE,false},{"最初に何が起きた",UD_FIRST,false},
 {"最後に何が起きた",UD_LAST,false}
};
static bool context_anchor(NDSpan s){
 if(!ud_span(s))return true;
 static const char*const p[]={"that","this","it","that event","this event","that incident","this incident","that statement","this statement",
 "that happened","did that happen","did this happen","was that","is that","exactly","eso","esto","ello","cela","ça","cet événement","das","dies","そのこと","それ","これ","なのか",NULL};
 for(size_t i=0;p[i];i++)if(ud_exact(s,ud_str(p[i])))return true;
 return false;
}
bool ud_query(NDSpan s,UdQuery*q){
 *q=(UdQuery){0};s=ud_strip(s);
 if(!ud_span(s))return false;
 /* Spanish opening question mark. */
 if(s.z-s.a>=2&&!memcmp(s.a,"¿",2))s.a+=2;
 for(size_t i=0;i<sizeof qprefix/sizeof *qprefix;i++){
  NDSpan rest={0};if(!ud_lead(s,qprefix[i].text,&rest))continue;
  if(ud_span(rest)&&*rest.a=='"'&&rest.z[-1]=='"'){rest.a++;rest.z--;}
  q->relation=qprefix[i].relation;q->anchor=rest;q->history=context_anchor(rest);
  q->polar_test=qprefix[i].polar&&!q->history;
  if(q->relation==UD_FIRST||q->relation==UD_LAST){
   if(ud_span(rest))return false;
   q->history=false;
  }
  return true;
 }
 return false;
}
