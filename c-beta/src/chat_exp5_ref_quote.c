/* SPDX-License-Identifier: Apache-2.0 */
#include "chat_exp5_ref_private.h"

/* A direct quoted first person is relative to its explicit speaker.
 * This module answers questions ABOUT the reported utterance only; it
 * never transforms a speaker's claim into an unqualified world fact. */
typedef struct{NDSpan actor,receiver,tail;char report[80],lemma[80];const char*wh;unsigned ref;bool copula,modal,negative;}R5Q;
static bool r5q_report(const char*s){
    return ND_IS(s,"say","tell","report","claim","state","announce","remark","explain","reply","respond","answer","whisper","shout","declare","mention","write");
}
static const char*r5q_modal(const char*s){
    if(ND_IS(s,"can","could"))return "can";
    if(ND_IS(s,"will","would"))return "will";
    if(ND_IS(s,"may","might"))return "may";
    if(ND_IS(s,"must","should"))return s;
    return NULL;
}
static bool r5q_parse(const Knowledge*k,const char*q,R5Q*r){
    memset(r,0,sizeof*r);
    NDWord w[R5_WORDS];size_t n=nd_words(nd_question(nd_text(q)),w,R5_WORDS),a=0;
    if(n<5)return false;
    if(ec_wh(w[0].key)){if(!ND_IS(w[0].key,"what","where","when","why","how","who","whom"))return false;a++;}
    /* wh is copied by caller into fixed data before stack ends below. */
    if(a>=n||!ec_do(w[a].key))return false;
    size_t v=a+2;
    for(;v<n&&v-a<13;v++){
        LexVerb report={0};if(ec_np(k,w,a+1,v)&&ec_verb(k,w+v,LX_BASE,&report)&&r5q_report(report.lemma)){snprintf(r->report,sizeof r->report,"%s",report.lemma);break;}
    }
    if(v>=n||!r->report[0]||v+2>=n)return false;
    r->actor=r5_span(w,a+1,v);
    size_t sub=v+1;
    if(!strcmp(w[sub].key,"that"))sub++;
    if(sub+2<n&&!(ec_ref(w[sub].key)>=1&&ec_ref(w[sub].key)<=2)&&!ec_literal(r->actor,w[sub].s)){
        if(strcmp(r->report,"tell"))return false;
        size_t start=sub;
        while(sub<n&&!ND_IS(w[sub].key,"he","she","that"))sub++;
        size_t z=sub;if(sub<n&&!strcmp(w[sub].key,"that"))sub++;
        if(z<=start||!ec_np(k,w,start,z))return false;
        r->receiver=r5_span(w,start,z);
    }
    if(sub+1>=n)return false;
    unsigned ref=ec_ref(w[sub].key);
    if(ref>=1&&ref<=2){if(!ND_IS(w[sub].key,"he","she"))return false;r->ref=ref;sub++;}
    else{
        size_t z=sub+1;while(z<n&&z-sub<=12&&!ec_exact(r5_span(w,sub,z),r->actor))z++;
        if(z>=n||!ec_exact(r5_span(w,sub,z),r->actor))return false;
        sub=z;
    }
    size_t verb=sub;
    if(verb>=n)return false;
    const char*mod=r5q_modal(w[verb].key);
    if(ec_be(w[verb].key)){
        r->copula=true;snprintf(r->lemma,sizeof r->lemma,"be");
    }else if(mod){
        r->modal=true;snprintf(r->lemma,sizeof r->lemma,"%s",mod);
    }else{
        LexVerb x={0};
        if(!ec_verb(k,w+verb,LX_BASE|LX_PAST|LX_THIRD|LX_PART,&x))return false;
        snprintf(r->lemma,sizeof r->lemma,"%s",x.lemma);
    }
    size_t tail=verb+1;
    if(tail<n&&!strcmp(w[tail].key,"not")){r->negative=true;tail++;}
    for(size_t j=tail;j<n;j++)if(ec_ref(w[j].key)||ND_IS(w[j].key,"if","unless","whether","or","but","that"))return false;
    r->tail=r5_span(w,tail,n);
    /* Use static literals, not a pointer into local token storage. */
    if(a){
        if(!strcmp(w[0].key,"what"))r->wh="What";
        else if(!strcmp(w[0].key,"where"))r->wh="Where";
        else if(!strcmp(w[0].key,"when"))r->wh="When";
        else if(!strcmp(w[0].key,"why"))r->wh="Why";
        else if(!strcmp(w[0].key,"how"))r->wh="How";
        else if(!strcmp(w[0].key,"who"))r->wh="Who";
        else r->wh="Whom";
    }else r->wh=NULL;
    return true;
}
static bool r5q_tag(const Knowledge*k,NDSpan tag,const R5Q*q,bool inverse){
    NDWord w[R5_WORDS];size_t n=nd_words(tag,w,R5_WORDS);if(n<2||n>16)return false;
    size_t v=n;LexVerb speech={0};
    for(size_t j=0;j<n;j++){
        LexVerb x={0};if(ec_verb(k,w+j,LX_PAST|LX_THIRD,&x)&&r5q_report(x.lemma)){
            if(v!=n)return false;
            v=j;speech=x;
        }
    }
    if(v==n)return false;
    if(!chat_equal(q->report,speech.lemma)&&strcmp(q->report,"say"))return false;
    if(!strcmp(q->report,"say")&&!ND_IS(speech.lemma,"say","tell","remark","whisper","shout","reply","respond","answer","declare","state"))return false;
    size_t a=0,z=v;
    while(a<z&&ec_adverb(w[a].key))a++;
    while(z>a&&ec_adverb(w[z-1].key))z--;
    if(v&&a<z&&ec_exact(r5_span(w,a,z),q->actor)){
        size_t r=v+1;while(r<n&&ec_adverb(w[r].key))r++;
        if(r<n&&!strcmp(w[r].key,"to"))r++;
        if(q->receiver.a)return r<n&&ec_np(k,w,r,n)&&ec_exact(r5_span(w,r,n),q->receiver);
        return r==n||(!strcmp(speech.lemma,"tell")&&ec_np(k,w,r,n));
    }
    if(inverse&&v==0&&!q->receiver.a&&ec_np(k,w,1,n)&&ec_exact(r5_span(w,1,n),q->actor))return true;
    return false;
}
static bool r5q_has_tag(const Knowledge*k,NDSpan tag){
    NDWord w[R5_WORDS];size_t n=nd_words(tag,w,R5_WORDS);
    if(n<2||n>16)return false;
    for(size_t j=0;j<n;j++){
        LexVerb x={0};
        if(ec_verb(k,w+j,LX_PAST|LX_THIRD,&x)&&r5q_report(x.lemma))return true;
    }
    return false;
}
static const char*r5q_agree(const char*s){
    if(!strcmp(s,"am"))return "is";
    if(!strcmp(s,"have"))return "has";
    if(!strcmp(s,"do"))return "does";
    return s;
}
static bool r5q_sentence(const Knowledge*k,const R5Q*q,NDSpan quote,ChatBuf*source,ChatBuf*ask){
    NDWord w[R5_WORDS];size_t n=nd_words(quote,w,R5_WORDS);
    if(n<2||strcmp(w[0].key,"i"))return true;
    const char*aux=NULL,*base=NULL;char lemma[80]="";char*realized=NULL;
    bool copula=ec_be(w[1].key),neg=false,modal=r5q_modal(w[1].key)!=NULL;
    size_t tail=2;
    if(tail<n&&!strcmp(w[tail].key,"not")){neg=true;tail++;}
    if(copula){
        if(!q->copula||tail>=n)return true;
        aux=r5q_agree(w[1].key);base=aux;
    }else if(modal){
        if(!q->modal||strcmp(q->lemma,r5q_modal(w[1].key))||tail>=n)return true;
        aux=w[1].key;base=aux;
    }else{
        if(q->copula||q->modal)return true;
        LexVerb x={0};
        if(ec_do(w[1].key)&&tail<n){
            if(!ec_verb(k,w+tail,LX_BASE,&x))return true;
            aux=!strcmp(w[1].key,"did")?"did":"does";base=x.lemma;tail++;
            snprintf(lemma,sizeof lemma,"%s",base);base=lemma;
            if(!chat_equal(q->lemma,base))return true;
            if(!neg)return true; /* explicit emphatic do is not rewritten */
        }else{
            if(!ec_verb(k,w+1,LX_BASE|LX_PAST|LX_THIRD,&x)||!chat_equal(q->lemma,x.lemma))return true;
            snprintf(lemma,sizeof lemma,"%s",x.lemma);base=lemma;
            unsigned tense=(x.forms&LX_PAST)?LX_PAST:LX_THIRD;
            aux=tense==LX_PAST?"did":"does";
            if(!lexical_realize(k,x.lemma,tense,&realized)||!realized){free(realized);return true;}
        }
    }
    for(size_t j=tail;j<n;j++)if(ec_ref(w[j].key)||ND_IS(w[j].key,"if","unless","whether","or","but","said","thought","believed")){free(realized);return true;}
    bool ok=ec_add_name(source,q->actor)&&cb_add(source," ");
    if(copula||modal)ok=ok&&cb_add(source,base);
    else if(neg)ok=ok&&cb_add(source,aux)&&cb_add(source," not ")&&cb_add(source,base);
    else ok=ok&&cb_add(source,realized);
    if(ok&&(copula||modal)&&neg)ok=cb_add(source," not");
    if(ok&&tail<n)ok=cb_add(source," ")&&cb_addn(source,w[tail].s.a,(size_t)(w[n-1].s.z-w[tail].s.a));
    if(ok)ok=cb_add(source,".");
    if(ok&&q->wh)ok=cb_add(ask,q->wh)&&cb_add(ask," ");
    if(ok)ok=cb_add(ask,aux)&&cb_add(ask," ")&&ec_add_name(ask,q->actor);
    if(ok&&q->negative)ok=cb_add(ask," not");
    if(ok&&!copula&&!modal)ok=cb_add(ask," ")&&cb_add(ask,base);
    if(ok&&q->tail.a)ok=cb_add(ask," ")&&cb_addn(ask,q->tail.a,(size_t)(q->tail.z-q->tail.a));
    if(ok)ok=cb_add(ask,"?");
    free(realized);return ok;
}
bool reading_exp5_ref_quote(const Knowledge*k,const char*b,const ReadIndex*i,const char*q,Evidence*out,bool*p){
    if(!k||!b||!q||!out||!p||out->n||(i&&i->hard_limited)||strlen(b)>65536||strlen(q)>1024)return true;
    *p=false;
    if(!strchr(b,'"')&&!strstr(b,"“"))return true;
    R5Q parsed={0};if(!r5q_parse(k,q,&parsed))return true;
    R5Entity actor=r5_entity(k,parsed.actor,nd_text(b));
    if(parsed.ref&&(!actor.valid||!r5_compat(actor,parsed.ref)))return true;
    ErPick pick={0};bool ok=true;
    const char*cur=b,*end=b+strlen(b),*previous=b;
    while(cur<end&&ok&&!pick.conflict){
        size_t width=0;const char*close=NULL;
        if(*cur=='"'){width=1;close="\"";}
        else if(end-cur>=3&&!strncmp(cur,"“",3)){width=3;close="”";}
        if(!width){cur++;continue;}
        const char*z=strstr(cur+width,close);if(!z)break;
        NDSpan content=nd_trim((NDSpan){cur+width,z});
        const char*left=cur;while(left>previous&&cur-left<512&&!strchr(".!?;\n",left[-1]))left--;
        const char*right=z+width;while(right<end&&right-z<512&&!strchr(".!?;\n\"",*right)&&!(end-right>=3&&!strncmp(right,"“",3)))right++;
        NDSpan prefix=nd_trim((NDSpan){left,cur}),suffix=nd_trim((NDSpan){z+width,right});
        bool before=r5q_tag(k,prefix,&parsed,false);
        bool after=r5q_tag(k,suffix,&parsed,true);
        bool contradict=(before&&!after&&r5q_has_tag(k,suffix))||(after&&!before&&r5q_has_tag(k,prefix));
        if((before||after)&&!contradict){
            ChatBuf source={0},ask={0};ok=r5q_sentence(k,&parsed,content,&source,&ask);
            if(ok&&source.s&&ask.s)ok=r5_project(k,b,ask.s,source.s,(NDSpan){before?left:cur,after?right:z+width},&pick,"exp5-source-speech-first-person-v1");
            free(source.s);free(ask.s);
        }
        previous=z+width;cur=previous;
    }
    return er_finish(&pick,out,p,ok);
}
