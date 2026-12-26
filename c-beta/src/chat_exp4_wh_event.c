/* SPDX-License-Identifier: Apache-2.0 */
#include "chat_exp4_wh_private.h"

/* An open event gap is not a gap in the event's object. Extract the
 * entire attested action or affected-event clause, anchored by the
 * explicitly requested participant and (if present) its other role. */
typedef enum{W4E_ACTION,W4E_AFFECTED,W4E_REACTION,W4E_CHANGE} W4EventKind;
typedef struct{W4EventKind kind;NrxSpan actor,target;unsigned tense;char prep[16];bool progressive;} W4Event;
static bool w4e_parse(const Knowledge*k,const NrxTokens*t,W4Event*r){
    if(t->overflow||t->n<3||!w4_asserted(t))return false;
    bool what=nrx_eq(t,0,"what"),how=nrx_eq(t,0,"how");
    if(!what&&!how)return false;
    if(what&&NRX_IS(t->w[1].k,"happened","happens")&&nrx_eq(t,2,"to")){
        r->kind=W4E_AFFECTED;r->tense=nrx_eq(t,1,"happened")?LX_PAST:LX_THIRD|LX_BASE;
        r->actor=(NrxSpan){3,t->n};
    }else if(what&&NRX_IS(t->w[1].k,"became","becomes")&&nrx_eq(t,2,"of")){
        r->kind=W4E_CHANGE;r->tense=nrx_eq(t,1,"became")?LX_PAST:LX_THIRD|LX_BASE;
        r->actor=(NrxSpan){3,t->n};
    }else if(nrx_do(t->w[1].k)||nrx_cop(t->w[1].k)){
        bool progress=nrx_cop(t->w[1].k);
        r->progressive=progress;r->tense=NRX_IS(t->w[1].k,"did","was","were")?LX_PAST:LX_BASE|LX_THIRD;
        size_t v=3;
        for(;v<t->n;v++){
            if(what&&((!progress&&nrx_eq(t,v,"do"))||(progress&&nrx_eq(t,v,"doing"))))break;
            if(how&&!progress&&NRX_IS(t->w[v].k,"react","respond"))break;
        }
        if(v==t->n)return false;
        r->kind=what?W4E_ACTION:W4E_REACTION;r->actor=(NrxSpan){2,v};
        if(v+1<t->n){
            if(!NRX_IS(t->w[v+1].k,"to","with","about","for","in","at","after","before","during"))return false;
            strcpy(r->prep,t->w[v+1].k);r->target=(NrxSpan){v+2,t->n};
            if(!w4_nominal(k,t,r->target))return false;
        }
    }else return false;
    return w4_nominal(k,t,r->actor);
}
static bool w4e_reaction(const char*s){
    return NRX_IS(s,"react","respond","reply","answer","cry","laugh","smile","shout","scream","yell","weep","groan","shrug","nod","gasp","sigh","blush","tremble","shake","cheer","applaud","recoil","flinch","protest","object","apologize","apologise","thank","congratulate","complain","jump","grin");
}
static bool w4e_change(const char*s){
    return NRX_IS(s,"become","fall","collapse","crash","sink","break","crack","burn","explode","die","disappear","vanish","freeze","melt","recover","heal","arrive","leave","escape","return","rise","drop","shatter","fail","stop","burst","rot","decay","drown","flood","erupt","change","transform","grow","shrink","develop","worsen","improve","age","turn","split");
}
static bool w4e_impact(const char*s){
    return NRX_IS(s,"hit","strike","kill","injure","hurt","harm","damage","destroy","break","crush","cut","tear","burn","flood","knock","drop","lose","find","capture","rescue","save","free","release","arrest","collect","remove","take","carry","move","place","put","push","pull","throw","catch","bury","cover","build","repair","restore","replace","protect","attack","bite","eat","swallow","spill","wreck","sink","steal","wash","clean","paint","open","close","lock","unlock","seal","appoint","hire","dismiss","elect","promote","award","send","ban","expel","admit","invite","transport","deliver","recover","return","resuscitate","find","extract");
}
static size_t w4e_end(const NrxTokens*t,size_t start){
    for(size_t j=start+1;j<t->n;j++){
        if(NRX_IS(t->w[j].k,"if","unless","although","whereas","but","yet","who","which","that")||nrx_gap(t,j,";:"))return j;
        if(nrx_gap(t,j,",")&&!NRX_IS(t->w[j].k,"and","then"))return j;
    }
    return t->n;
}
static bool w4e_target(const Knowledge*k,const NrxTokens*t,size_t v,size_t z,const NrxTokens*q,const W4Event*r){
    if(!ex_span(r->target))return true;
    for(size_t j=v+1;j+1<z;j++)if(nrx_eq(t,j,r->prep)){
        NrxSpan x=w4_adjunct(k,t,j+1,z);
        if(w4_anchor(k,t,x,q,r->target))return true;
    }
    /* "What did Mira do to the window?" explicitly requests an action
       affecting that patient; accept only a lexical patient-acting verb. */
    if(ex_eq(r->prep,"to")){
        char lemma[80]={0};if(nrx_lemma(k,t,v,LX_PAST|LX_THIRD|LX_BASE|LX_ING,lemma)&&w4e_impact(lemma)&&
           w4_anchor(k,t,ex_object(t,v+1,z),q,r->target))return true;
    }
    return false;
}
static void w4e_scan(const Knowledge*k,const NrxTokens*q,const W4Event*r,const NrxTokens*t,ExText s,NrxPick*p){
    if(t->n<2||!w4_asserted(t))return;
    for(size_t v=1;v<t->n&&!p->conflict;v++){
        if(t->w[v].name||ex_modal(t->w[v].k)||ex_unasserted(t->w[v].k))continue;
        size_t a=v;while(a&&ex_adverb(t->w[a-1].k))a--;
        bool cop=a&&nrx_cop(t->w[a-1].k);
        bool pass=false,progress=false;unsigned f=r->tense;
        if(cop){
            bool past=NRX_IS(t->w[a-1].k,"was","were");
            if(past!=(r->tense==LX_PAST))continue;
            progress=lexical_verb_known(k,t->w[v].k,LX_ING);
            pass=!progress&&lexical_verb_known(k,t->w[v].k,LX_PART);
            if(!progress&&!pass)continue;
            f=progress?LX_ING:LX_PART;a--;
        }else if(r->progressive)continue;
        if(r->progressive&&!progress)continue;
        char base[80]={0};
        if(!nrx_lemma(k,t,v,f,base)||NRX_IS(base,"be","have","do","make"))continue;
        NrxSpan subj={0},object={0};if(!w4_start(k,t,0,a,&subj))continue;
        size_t z=w4e_end(t,v);
        if(v+1<z)object=ex_object(t,v+1,z);
        bool named=w4_anchor(k,t,subj,q,r->actor);
        if(r->kind==W4E_ACTION){
            if(pass||!named||!w4e_target(k,t,v,z,q,r))continue;
            ex_add_span(p,t,(NrxSpan){v,z},s,true);
        }else if(r->kind==W4E_REACTION){
            if(pass||!named||!w4e_reaction(base)||!w4e_target(k,t,v,z,q,r))continue;
            ex_add_span(p,t,(NrxSpan){v,z},s,true);
        }else if(r->kind==W4E_AFFECTED){
            if(named&&((pass&&(w4e_impact(base)||w4e_change(base)))||(!progress&&w4e_change(base))))ex_add_span(p,t,(NrxSpan){pass?v-1:v,z},s,true);
            else if(!pass&&!progress&&w4e_impact(base)&&w4_anchor(k,t,object,q,r->actor))ex_add_span(p,t,(NrxSpan){0,z},s,true);
        }else if(r->kind==W4E_CHANGE){
            if(named&&!pass&&w4e_change(base))ex_add_span(p,t,(NrxSpan){v,z},s,true);
        }
    }
}
bool reading_exp4_wh_event(const Knowledge*k,const char*b,const ReadIndex*i,const char*q,Evidence*out,bool*polar){
    (void)i;if(!k||!b||!q||!out||!polar||out->n)return true;*polar=false;
    NrxTokens ask=nrx_tokenize(q,q+strlen(q));W4Event r={0};if(!w4e_parse(k,&ask,&r))return true;
    ExScan scan={b,b+strlen(b),false,false};ExText s;NrxPick p={0};
    while(!p.conflict&&!p.failed&&ex_next(&scan,&s)){
        NrxTokens t=nrx_tokenize(s.a,s.z);w4e_scan(k,&ask,&r,&t,s,&p);
    }
    return nrx_finish(&p,out,"reading-expanded-wh-event-v4");
}
