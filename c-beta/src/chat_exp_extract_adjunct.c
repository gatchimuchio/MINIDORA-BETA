/* SPDX-License-Identifier: Apache-2.0 */
#include "chat_exp_extract_private.h"

/* Moving an adjunct between front and end of its own asserted clause
 * leaves the event's actor and predicate fixed. The answer is the original
 * prepositional/time/method phrase, excluding non-adjacent participant slots. */
static bool ea_placeprep(const char*s){return NRX_IS(s,"at","in","on","inside","outside","under","above","below","behind","beside","near","between","among","around","through","across","from","to","into","onto","within","beyond","over");}
static bool ea_timeprep(const char*s){return NRX_IS(s,"at","in","on","during","before","after","since","until","by","within","around","about");}
static bool ea_travel(const char*s){return NRX_IS(s,"travel","go","come","move","walk","run","ride","drive","fly","journey","sail","migrate","return","arrive","depart","leave","head","transport","cross","ship","transfer","send","deliver","take");}
static bool ea_locative(const char*s){return ea_travel(s)||NRX_IS(s,"be","live","reside","remain","stay","meet","occur","take","happen","assemble","build","work","study","teach","learn","sleep","sit","stand","wait","visit","buy","eat","drink","open","close","find","discover","perform","hold","celebrate","play","park","stop","plant","grow","gather","swim","shop","record","land","camp","perform","hide","search","look","place","put","store","keep","find","see");}
static bool ea_methodprep(const char*s){return NRX_IS(s,"by","with","via","through","using");}
static bool ea_way(const Knowledge*k,const char*s){
    if(NRX_IS(s,"together","well","badly","carefully","quickly","slowly","quietly","loudly","gently","politely","angrily","silently","briskly","happily","safely","easily","hard","fast","firmly","softly","patiently","confidently","nervously","smoothly","gracefully","calmly","reluctantly","eagerly","warmly","coldly","kindly","aloud","neatly","successfully"))return true;
    if(!ex_adverb(s)||NRX_IS(s,"already","still","then","just","ever","often","always","sometimes","never","recently","soon","now","again","not","even","finally","instead","probably","possibly","apparently","only","almost","merely","simply","currently","previously","temporarily","immediately","eventually","suddenly","mainly","largely","usually","normally"))return false;
    LexSenses a={0};return k->lexicon&&lexicon_senses(k->lexicon,s,LEX_EN,LEX_ADV,&a)&&a.n&&!a.limited;
}
static bool ea_offer(const Knowledge*k,const ExQuery*q,const NrxTokens*t,NrxSpan part,const char*prep,ExText x,NrxPick*r){
    if(!ex_span(part)||part.z>t->n)return true;
    ExGap g=q->gap;
    if(g==EX_TIME){
        if(!ex_time(t,part)||!ea_timeprep(prep))return true;
    }else if(g==EX_PLACE){
        if(!ea_placeprep(prep)||ex_time(t,part)||(!ea_locative(q->verb)&&NRX_IS(prep,"to","from","into","onto"))||(!ea_travel(q->verb)&&NRX_IS(prep,"to","from")))return true;
    }else if(g==EX_MANNER){
        if(!ea_methodprep(prep))return true;
        /* passive by-NP denotes agent; a by-gerund denotes method. */
        if(q->passive&&ex_eq(prep,"by")&&!lexical_verb_known(k,t->w[part.a].k,LX_ING))return true;
        if(ex_eq(prep,"by")&&!lexical_verb_known(k,t->w[part.a].k,LX_ING)&&!ea_travel(q->verb))return true;
        if(ex_time(t,part))return true;
    }else return true;
    if(ex_pronoun(t->w[part.a].k))return true;
    NrxSpan value=part;
    if(g==EX_MANNER&&part.a)value.a--; /* retain the method marker */
    return ex_add_span(r,t,value,x,g==EX_MANNER);
}
bool reading_exp_extract_adjunct(const Knowledge*k,const char*body,const ReadIndex*i,const char*q,Evidence*out,bool*polar){
    (void)i;if(!k||!body||!q||out->n)return true;*polar=false;
    ExQuery plans[EX_MAX_QUERY];size_t n=ex_queries(k,q,plans,EX_MAX_QUERY);if(!n||!NRX_IS(plans[0].t.w[0].k,"where","when","how"))return true;
    ExScan scan={body,body+strlen(body),false,false};ExText x;NrxPick pick={0};
    while(!pick.conflict&&!pick.failed&&ex_next(&scan,&x)){
        NrxTokens t=nrx_tokenize(x.a,x.z);if(t.overflow||t.n<2)continue;
        for(size_t j=0;j<n&&!pick.conflict;j++){
            ExQuery*r=plans+j;if(r->gap!=EX_PLACE&&r->gap!=EX_TIME&&r->gap!=EX_MANNER)continue;
            for(size_t v=1;v<t.n&&!pick.conflict;v++){
                ExMatch m={0};if(!ex_match(k,r,&t,v,&m))continue;
                /* Fronting is licensed only by a following punctuation
                   boundary, not mere earlier geographical mention. */
                if(m.left>1&&nrx_gap(&t,m.left,",")&&nrx_prep(t.w[0].k)){
                    NrxSpan p={1,m.left};ea_offer(k,r,&t,p,t.w[0].k,x,&pick);
                }
                if(r->gap==EX_TIME&&m.left==1&&nrx_gap(&t,m.left,",")&&ex_timeword(t.w[0].k))ex_add_span(&pick,&t,(NrxSpan){0,1},x,true);
                for(size_t z=v+1;z<m.right&&!pick.conflict;z++){
                    if(nrx_prep(t.w[z].k)||ex_eq(t.w[z].k,"using")){
                        NrxSpan p=ex_preposition(&t,z,m.right);if(!ex_span(p))continue;ea_offer(k,r,&t,p,t.w[z].k,x,&pick);
                        z=p.z-1;
                    }else if(r->gap==EX_TIME&&NRX_IS(t.w[z].k,"yesterday","today","tomorrow","tonight"))ex_add_span(&pick,&t,(NrxSpan){z,z+1},x,true);
                    else if(r->gap==EX_MANNER&&ea_way(k,t.w[z].k))ex_add_span(&pick,&t,(NrxSpan){z,z+1},x,true);
                }
                if(r->gap==EX_MANNER&&v>m.actor.z)for(size_t z=m.actor.z;z<v;z++)if(ea_way(k,t.w[z].k))ex_add_span(&pick,&t,(NrxSpan){z,z+1},x,true);
            }
        }
    }
    return nrx_finish(&pick,out,"reading-extended-adjunct-v1");
}
