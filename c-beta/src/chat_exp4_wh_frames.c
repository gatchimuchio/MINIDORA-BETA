/* SPDX-License-Identifier: Apache-2.0 */
#include "chat_exp4_wh_private.h"

/* Canonical actor/patient coordinates unify active and passive syntax.
 * A source frame can keep more modifiers than the question without
 * silently dropping any requested qualifier. Clause regions explicitly
 * account for introductory adjuncts and comma-delimited appositives. */
typedef struct{
    NrxSpan actor,patient,front;size_t v,stop,after;bool passive,syntax;
} W4Frame;
static bool w4_subject(const Knowledge*k,const NrxTokens*t,size_t end,W4Frame*f){
    if(w4_start(k,t,0,end,&f->actor))return true;
    size_t a=0,b=0;
    for(size_t j=1;j<end;j++)if(nrx_gap(t,j,",")){
        if(!a)a=j;else if(!b)b=j;else return false;
    }
    if(a&&nrx_prep(t->w[0].k)&&!b&&w4_start(k,t,a,end,&f->actor)){
        f->front=(NrxSpan){0,a};f->syntax=true;return true;
    }
    if(a&&nrx_prep(t->w[0].k)==false&&!b&&NRX_IS(t->w[0].k,"then","afterwards","subsequently","finally","eventually","later","meanwhile","however")&&
       a==1&&w4_start(k,t,a,end,&f->actor)){f->syntax=true;return true;}
    /* For 'Mira, a mechanic, repaired ...', the second comma is
       before the verb, hence at end (not strictly inside the loop). */
    if(end>2&&end<t->n&&nrx_gap(t,end-1,"(")&&nrx_gap(t,end,")")&&w4_start(k,t,0,end-1,&f->actor)){
        const NrxWord*abbr=t->w+end-1;size_t n=(size_t)(abbr->z-abbr->a),u=0;bool initials=n>=2;
        for(size_t j=f->actor.a;j<f->actor.z&&initials;j++){
            if(NRX_IS(t->w[j].k,"the","of","and","for","a","an"))continue;
            if(!t->w[j].name||u>=n||!isupper((unsigned char)abbr->a[u])||
                tolower((unsigned char)abbr->a[u])!=(unsigned char)t->w[j].k[0])initials=false;
            u++;
        }
        if(initials&&u==n){f->syntax=true;return true;}
        f->actor=(NrxSpan){0};
    }
    if(a&&!b&&end<t->n&&nrx_gap(t,end,",")&&w4_start(k,t,0,a,&f->actor)){
        NrxSpan app={a,end};
        if(w4_nominal(k,t,app)&&nrx_det(t->w[a].k)){f->syntax=true;return true;}
        if(NRX_IS(t->w[a].k,"who","which")&&a+2<end&&nrx_finite(k,t,a+1)){f->syntax=true;return true;}
        size_t j=a;if(nrx_eq(t,j,"also"))j++;
        if(j+2<end&&nrx_eq(t,j,"known")&&nrx_eq(t,j+1,"as")&&w4_nominal(k,t,(NrxSpan){j+2,end})&&ex_proper(t,(NrxSpan){j+2,end})){
            f->syntax=true;return true;
        }
    }
    return false;
}
static bool w4_form(const Knowledge*k,const NrxTokens*t,const ExQuery*r,size_t v,W4Frame*f){
    if(v==0||v>=t->n||t->w[v].name)return false;
    size_t a=v;while(a&&ex_adverb(t->w[a-1].k))a--;
    bool pass=false;unsigned form=r->forms;
    bool isbe=a&&nrx_cop(t->w[a-1].k),ishave=a&&ex_have(t->w[a-1].k);
    if(r->be&&!r->passive&&!r->progressive&&ex_eq(r->verb,"be"))return false;
    if(r->progressive){
        if(!isbe||!w4_tensed(k,t,v,LX_ING,r->verb))return false;
        a--;
    }else if(r->perfect){
        if(!ishave||!w4_tensed(k,t,v,LX_PART,r->verb))return false;
        a--;
    }else if(*r->modal){
        if(!a||!nrx_eq(t,a-1,r->modal)||!w4_tensed(k,t,v,LX_BASE,r->verb))return false;
        a--;
    }else if(isbe&&w4_tensed(k,t,v,LX_PART,r->verb)){
        unsigned actual=NRX_IS(t->w[a-1].k,"was","were")?LX_PAST:(LX_BASE|LX_THIRD);
        if(!(actual&form)&&!r->passive)return false;
        if(r->passive){
            bool requested_past=false;
            for(size_t j=1;j<r->t.n;j++)if(NRX_IS(r->t.w[j].k,"was","were"))requested_past=true;
            if(requested_past!=(actual==LX_PAST))return false;
        }
        pass=true;a--;
    }else{
        if(isbe||ishave)return false;
        if(r->passive){form=LX_BASE|LX_THIRD;
            for(size_t j=1;j<r->t.n;j++)if(NRX_IS(r->t.w[j].k,"was","were"))form=LX_PAST;}
        if(!w4_tensed(k,t,v,form,r->verb))return false;
    }
    NrxSpan subj={0};
    if(!w4_subject(k,t,a,f))return false;
    subj=f->actor;
    if(a>0&&nrx_gap(t,a,",")&&!f->syntax)return false;
    size_t z=v+1;
    while(z<t->n&&!NRX_IS(t->w[z].k,"because","although","while","when","whereas","but","yet","then","which","who","that")&&!nrx_gap(t,z,",;:()[]"))z++;
    size_t b=v+1;
    if(*r->particle){if(!nrx_eq(t,b,r->particle))return false;b++;}
    if(pass){
        f->patient=subj;f->actor=(NrxSpan){0};
        for(size_t j=b;j+1<z;j++)if(nrx_eq(t,j,"by")){
            NrxSpan agent=w4_adjunct(k,t,j+1,z);
            if(w4_nominal(k,t,agent)&&!ex_time(t,agent)){if(ex_span(f->actor))return false;f->actor=agent;}
        }
    }else{
        f->patient=ex_object(t,b,z);
        if(ex_span(f->patient)&&!w4_nominal(k,t,f->patient))return false;
    }
    f->v=v;f->after=b;f->stop=z;f->passive=pass;return true;
}
static NrxSpan w4_pick_adjunct(const Knowledge*k,const NrxTokens*t,const ExQuery*r,const W4Frame*f){
    NrxSpan val={0};
    for(size_t j=f->after;j+1<f->stop;j++){
        const char*s=t->w[j].k;bool valid=r->gap==EX_PREP?ex_eq(s,r->prep):r->gap==EX_PLACE?w4_prep_place(s):r->gap==EX_TIME?w4_prep_time(s):false;
        if(!valid)continue;
        NrxSpan x=w4_adjunct(k,t,j+1,f->stop);
        if(!ex_span(x))continue;
        if(r->gap==EX_TIME&&!ex_time(t,x))continue;
        if(r->gap==EX_PLACE&&ex_time(t,x))continue;
        if(ex_span(val))return (NrxSpan){0};
        val=x;
    }
    if(ex_span(f->front)&&r->gap!=EX_PREP){
        NrxSpan x={f->front.a+1,f->front.z};
        bool ok=(r->gap==EX_TIME&&w4_prep_time(t->w[f->front.a].k)&&ex_time(t,x))||
                (r->gap==EX_PLACE&&w4_prep_place(t->w[f->front.a].k)&&!ex_time(t,x));
        if(ok){if(ex_span(val))return (NrxSpan){0};val=x;}
    }
    /* Bare time is a complete separate marker, not a nominal that merely
       happens to contain a number. */
    if(!ex_span(val)&&r->gap==EX_TIME&&f->stop>f->after&&NRX_IS(t->w[f->stop-1].k,"today","yesterday","tomorrow","tonight","now")){
        val=(NrxSpan){f->stop-1,f->stop};
    }
    return val;
}
static bool w4_tail(const Knowledge*k,const NrxTokens*t,const ExQuery*r,const W4Frame*f){
    if(!ex_span(r->tail))return true;
    const char*prep=r->t.w[r->tail.a].k;
    for(size_t j=f->after;j+1<f->stop;j++)if(nrx_eq(t,j,prep)){
        NrxSpan p=w4_adjunct(k,t,j+1,f->stop);
        if(w4_anchor(k,t,p,&r->t,(NrxSpan){r->tail.a+1,r->tail.z}))return true;
    }
    if(ex_span(f->front)&&nrx_eq(t,f->front.a,prep)&&w4_anchor(k,t,(NrxSpan){f->front.a+1,f->front.z},&r->t,(NrxSpan){r->tail.a+1,r->tail.z}))return true;
    return false;
}
bool reading_exp4_wh_frames(const Knowledge*k,const char*body,const ReadIndex*i,const char*q,Evidence*out,bool*polar){
    (void)i;if(!k||!body||!q||!out||!polar||out->n)return true;*polar=false;
    ExQuery plans[EX_MAX_QUERY];size_t n=ex_queries(k,q,plans,EX_MAX_QUERY);if(!n)return true;
    ExScan scan={body,body+strlen(body),false,false};ExText s;NrxPick pick={0};bool expanded=false;
    while(!pick.conflict&&!pick.failed&&ex_next(&scan,&s)){
        NrxTokens t=nrx_tokenize(s.a,s.z);
        if(t.n<2||!w4_asserted(&t))continue;
        for(size_t j=0;j<n&&!pick.conflict;j++){
            const ExQuery*r=plans+j;
            if(r->gap==EX_MANNER)continue;
            for(size_t v=1;v<t.n&&!pick.conflict;v++){
                W4Frame f={0};if(!w4_form(k,&t,r,v,&f))continue;
                NrxSpan actor=r->passive?f.patient:f.actor,object=r->passive?f.actor:f.patient;
                if(!w4_anchor(k,&t,actor,&r->t,r->agent)||!w4_anchor(k,&t,object,&r->t,r->object)||!w4_tail(k,&t,r,&f))continue;
                NrxSpan value={0};
                if(r->gap==EX_AGENT)value=r->passive?(ex_span(r->agent)?f.actor:f.patient):f.actor;
                else if(r->gap==EX_OBJECT)value=object;
                else value=w4_pick_adjunct(k,&t,r,&f);
                if(!ex_span(value))continue;
                bool extended=f.syntax||f.passive!=r->passive||
                    (r->who&&value.z-nrx_strip(&t,value).a>1&&w4_adjective(k,t.w+nrx_strip(&t,value).a))||
                    (ex_span(r->agent)&&!ex_np_equal(&t,actor,&r->t,r->agent))||
                    (ex_span(r->object)&&!ex_np_equal(&t,object,&r->t,r->object))||
                    !nrx_match(k,&t,v,f.passive?LX_PART:r->progressive?LX_ING:r->perfect?LX_PART:r->forms,r->verb);
                bool before=pick.value!=NULL;
                if(!w4_offer(k,body,&t,value,r,s,&pick))break;
                if((pick.value||before)&&extended)expanded=true;
            }
        }
    }
    if(!expanded)pick.conflict=true;
    return nrx_finish(&pick,out,"reading-expanded-wh-frames-v4");
}
