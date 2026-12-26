/* SPDX-License-Identifier: Apache-2.0 */
#include "chat_exp5_polar_private.h"

/* Phase-sensitive reading. Previous, still, no-longer, commencement,
 * continuation, cessation and resumption are distinct from tense alone.
 * The source may establish past activity without establishing its
 * current continuation (ordinary "used to" is not closed-world negation). */
enum {M5_NORMAL,M5_PRIOR,M5_STILL,M5_NOLONGER,M5_ANYMORE,M5_STOP,M5_CONTINUE,M5_RESUME,M5_START};
typedef struct{EpRange actor,tail;char verb[80];int mode,time;bool cop;} M5Fact;
typedef struct{ChatBuf base;int mode,time;bool valid;} M5Query;
static int m5_phase(const Knowledge*k,const char*s,unsigned forms){
    const char*const stop[]={"stop","cease","quit","discontinue"};
    const char*const cont[]={"continue","keep","remain"};
    const char*const resume[]={"resume","restart"};
    const char*const start[]={"start","begin","become"};
    const struct{const char*const*v;size_t n;int mode;} table[]={
        {stop,sizeof stop/sizeof*stop,M5_STOP},{cont,sizeof cont/sizeof*cont,M5_CONTINUE},
        {resume,sizeof resume/sizeof*resume,M5_RESUME},{start,sizeof start/sizeof*start,M5_START}
    };
    for(size_t a=0;a<sizeof table/sizeof*table;a++)for(size_t j=0;j<table[a].n;j++)
        if(ep_lemma(k,s,forms,table[a].v[j],NULL))return table[a].mode;
    return M5_NORMAL;
}
static bool m5_safe(const EpTokens*t){
    if(t->bad)return false;
    for(size_t j=0;j<t->n;j++){
        const char*s=t->w[j].k;
        if((p4_block(s)&&!EP_IS(s,"formerly"))||ep_report(s)||t->w[j].comma||EP_IS(s,"if","unless","whether","or","nor","who","which","that","would","could","may","might","must","should","will"))return false;
    }
    return true;
}
static int m5_time(const Knowledge*k,const char*s){
    bool past=ep_lemma(k,s,LX_PAST,NULL,NULL),present=ep_lemma(k,s,LX_BASE|LX_THIRD,NULL,NULL);
    return past==present?0:past?1:2;
}
static bool m5_tail(const EpTokens*t,EpRange r){
    if(r.a>r.z||r.z>t->n)return false;
    for(size_t j=r.a;j<r.z;j++)if(ep_aux(t->w[j].k)||ep_neg(t->w[j].k)||ep_report(t->w[j].k)||ep_conj(t->w[j].k)||EP_IS(t->w[j].k,"still","anymore","longer","formerly","previously","again"))return false;
    return true;
}
static bool m5_complement(const Knowledge*k,const EpTokens*t,size_t p,size_t z,unsigned forms,M5Fact*f){
    if(p>=z)return false;
    if(EP_IS(t->w[p].k,"be","being")){
        f->cop=true;strcpy(f->verb,"be");p++;
    }else if(!ep_lemma(k,t->w[p].k,forms,NULL,f->verb)||!p4_action_safe(f->verb))return false;
    else p++;
    if(f->cop&&p>=z)return false;
    f->tail=(EpRange){p,z};return m5_tail(t,f->tail);
}
static bool m5_phase_comp(const Knowledge*k,const EpTokens*t,size_t p,size_t z,const char*head,unsigned forms,M5Fact*f){
    if(ep_lemma(k,head,forms,"become",NULL)||ep_lemma(k,head,forms,"remain",NULL)){
        f->cop=true;strcpy(f->verb,"be");f->tail=(EpRange){p,z};
        return p<z&&m5_tail(t,f->tail);
    }
    unsigned vf=LX_ING;
    if(p<z&&ep_eq(t,p,"to")){p++;vf=LX_BASE;}
    return m5_complement(k,t,p,z,vf,f);
}
static int m5_marker(const EpTokens*t,size_t p,size_t*z){
    *z=p+1;
    if(ep_eq(t,p,"still"))return M5_STILL;
    if(EP_IS(t->w[p].k,"previously","formerly","once"))return M5_PRIOR;
    if(ep_eq(t,p,"no")&&ep_eq(t,p+1,"longer")){*z=p+2;return M5_NOLONGER;}
    return M5_NORMAL;
}
static bool m5_actor(const EpTokens*t,EpRange r){char key[P5_KEY];return p5_key(t,r,key,true);}
static bool m5_source(const Knowledge*k,const EpTokens*t,M5Fact*f){
    if(t->n<3||!m5_safe(t))return false;
    for(size_t j=1;j<t->n&&j<=10;j++){
        if(!m5_actor(t,(EpRange){0,j}))continue;
        M5Fact x={0};x.actor=(EpRange){0,j};size_t p=j,z=t->n;int mode=0;bool cop=false;
        int tm=0;unsigned forms=0;
        if(ep_be(t->w[p].k)){cop=true;tm=p4_aux(t->w[p].k).tense;p++;}
        else if(EP_IS(t->w[p].k,"has","have","had")&&p+1<z&&m5_phase(k,t->w[p+1].k,LX_PART)){
            tm=1;forms=LX_PART;p++;
        }
        if(p>=z)continue;
        size_t after=p;
        mode=m5_marker(t,p,&after);
        if(mode){p=after;if(p>=z)continue;}
        if(!mode&&z>p+1&&EP_IS(t->w[z-1].k,"formerly","previously")){
            mode=M5_PRIOR;z--;
        }else if(!mode&&z>p+1&&ep_eq(t,z-1,"still")){
            mode=M5_STILL;z--;
        }
        if(cop&&mode){x.mode=mode;x.time=tm;x.cop=true;strcpy(x.verb,"be");x.tail=(EpRange){p,z};if(m5_tail(t,x.tail)){*f=x;return true;}continue;}
        if(cop)continue;
        if(!mode&&ep_eq(t,p,"used")&&ep_eq(t,p+1,"to")){
            x.mode=M5_PRIOR;x.time=1;
            if(m5_complement(k,t,p+2,z,LX_BASE,&x)){*f=x;return true;}continue;
        }
        if(!tm)tm=m5_time(k,t->w[p].k);
        if(!tm)continue;
        if(!forms)forms=tm==1?LX_PAST:LX_BASE|LX_THIRD;
        if(!mode){
            mode=m5_phase(k,t->w[p].k,forms);
            if(mode){
                x.mode=mode;x.time=tm;
                size_t end=z;
                if(mode==M5_START&&ep_eq(t,z-1,"again")){x.mode=M5_RESUME;end--;}
                if(m5_phase_comp(k,t,p+1,end,t->w[p].k,forms,&x)){*f=x;return true;}
            }
            continue;
        }
        x.mode=mode;x.time=tm;
        if(m5_complement(k,t,p,z,forms,&x)){*f=x;return true;}
    }
    return false;
}
static bool m5_token_add(ChatBuf*b,const EpTokens*t,size_t a,size_t z){
    if(a==z)return true;
    if(b->n&&!cb_add(b," "))return false;
    return ep_range_add(b,t,(EpRange){a,z});
}
static bool m5_query_phase(const Knowledge*k,const EpTokens*t,size_t a,size_t j,P4Time tm,bool neg,M5Query*r){
    int mode=m5_phase(k,t->w[j].k,LX_BASE);
    if(!mode||tm.aspect!=P4_SIMPLE)return false;
    M5Fact x={0};size_t z=t->n;
    if(mode==M5_START&&ep_eq(t,z-1,"again")){mode=M5_RESUME;z--;}
    if(!m5_phase_comp(k,t,j+1,z,t->w[j].k,LX_BASE,&x))return false;
    bool plural=lexical_nominal_plural(t->w[j-1].k)&&!t->w[j-1].name;
    const char*aux=x.cop?(tm.tense==1?(plural?"Were":"Was"):(plural?"Are":"Is")):tm.tense==1?"Did":plural?"Do":"Does";
    if(!cb_add(&r->base,aux)||(neg&&!cb_add(&r->base," not"))||!m5_token_add(&r->base,t,a,j))return false;
    if(!x.cop&&(!cb_add(&r->base," ")||!cb_add(&r->base,x.verb)))return false;
    if(!m5_token_add(&r->base,t,x.tail.a,x.tail.z)||!cb_add(&r->base,"?"))return false;
    r->mode=mode;r->time=tm.tense;r->valid=true;return true;
}
static M5Query m5_query(const Knowledge*k,const char*q){
    M5Query r={0};EpTokens t=ep_tokens((EpSpan){q,q+strlen(q)});
    if(t.n<3||!m5_safe(&t))return r;
    P4Time tm=p4_aux(t.w[0].k);
    if(!tm.tense||(tm.aspect!=P4_SIMPLE&&tm.aspect!=P4_COPULA))return r;
    size_t a=1;bool neg=ep_eq(&t,a,"not");if(neg)a++;
    for(size_t j=a+1;j<t.n&&j<=a+10;j++){
        if(!m5_actor(&t,(EpRange){a,j}))continue;
        size_t p=j,z=t.n;int mode=0;
        if(tm.aspect==P4_SIMPLE&&m5_query_phase(k,&t,a,j,tm,neg,&r))return r;
        if(r.base.s){free(r.base.s);r=(M5Query){0};}
        if(ep_eq(&t,p,"use")&&ep_eq(&t,p+1,"to")&&tm.tense==1){mode=M5_PRIOR;p+=2;}
        else if(ep_eq(&t,p,"used")&&ep_eq(&t,p+1,"to")&&tm.tense==1){mode=M5_PRIOR;p+=2;}
        else if(!ep_eq(&t,p,"once")){
            size_t after=p;mode=m5_marker(&t,p,&after);if(mode)p=after;
        }
        if(!mode)continue;
        if(mode==M5_NOLONGER&&neg)continue;
        if(mode==M5_STILL&&ep_eq(&t,p,"not")){free(r.base.s);return(M5Query){0};}
        if(p>=z)continue;
        if(mode==M5_PRIOR&&tm.tense!=1)continue;
        if(!m5_token_add(&r.base,&t,0,j)||(mode==M5_NOLONGER&&!cb_add(&r.base," not"))||
           !m5_token_add(&r.base,&t,p,z)||!cb_add(&r.base,"?")){free(r.base.s);r=(M5Query){0};continue;}
        r.mode=mode;r.time=tm.tense;r.valid=true;return r;
    }
    if(EP_IS(t.w[t.n-1].k,"anymore","formerly","previously","still")){
        r.mode=ep_eq(&t,t.n-1,"anymore")?M5_ANYMORE:ep_eq(&t,t.n-1,"still")?M5_STILL:M5_PRIOR;
        if((r.mode!=M5_PRIOR||tm.tense==1)&&m5_token_add(&r.base,&t,0,t.n-1)&&cb_add(&r.base,"?")){
            r.valid=true;r.time=tm.tense;return r;
        }
        free(r.base.s);return(M5Query){0};
    }
    r.valid=cb_add(&r.base,q);r.time=tm.tense;return r;
}
static bool m5_prior(int phase){return phase==M5_PRIOR||phase==M5_STILL||phase==M5_NOLONGER||phase==M5_STOP||phase==M5_CONTINUE||phase==M5_RESUME;}
static bool m5_active(int phase){return phase==M5_STILL||phase==M5_CONTINUE||phase==M5_START||phase==M5_RESUME;}
static bool m5_process(const M5Fact*f){
    /* A begun or ongoing telic action need not have reached its object
       result. Only atelic processes/states support the ordinary simple
       action; an explicit phase question may match any lexical action. */
    return f->cop||EP_IS(f->verb,"work","live","reside","stay","walk","run","swim","sleep","study","wait","rest","sit","stand","listen","talk","speak","exercise","practice","practise","exist","belong","own","wear","hold","have","use","operate","attend");
}
static bool m5_vote_mode(const M5Query*q,const M5Fact*f,bool*neg){
    *neg=false;
    if((q->mode==M5_NORMAL||q->mode==M5_PRIOR)&&!m5_process(f))return false;
    switch(q->mode){
        case M5_PRIOR:return m5_prior(f->mode)&&q->time==1;
        case M5_STILL:case M5_NOLONGER:case M5_ANYMORE:
            if(q->time!=f->time)return false;
            if(f->mode==M5_NOLONGER){*neg=true;return true;}
            return f->mode==M5_STILL||f->mode==M5_CONTINUE;
        case M5_STOP:return (f->mode==M5_STOP&&q->time==f->time)||(q->time==1&&f->mode==M5_NOLONGER);
        case M5_CONTINUE:return q->time==f->time&&(f->mode==M5_CONTINUE||f->mode==M5_STILL);
        case M5_RESUME:return q->time==f->time&&f->mode==M5_RESUME;
        case M5_START:return q->time==f->time&&(f->mode==M5_START||f->mode==M5_RESUME);
        default:
            if(q->time==1&&m5_prior(f->mode))return true;
            if(q->time==f->time&&f->mode==M5_NOLONGER){*neg=true;return true;}
            return q->time==f->time&&m5_active(f->mode);
    }
}
static bool m5_statement(const Knowledge*k,const EpTokens*t,const M5Fact*f,int time,bool negative,ChatBuf*b){
    bool plural=lexical_nominal_plural(t->w[f->actor.z-1].k)&&!t->w[f->actor.z-1].name;
    if(!ep_range_add(b,t,f->actor)||!cb_add(b," "))return false;
    if(f->cop){
        if(!cb_add(b,time==1?(plural?"were":"was"):(plural?"are":"is"))||(negative&&!cb_add(b," not")))return false;
    }else if(negative){
        if(!cb_add(b,time==1?"did not ":(plural?"do not ":"does not "))||!cb_add(b,f->verb))return false;
    }else{
        char*word=NULL;unsigned form=time==1?LX_PAST:plural?LX_BASE:LX_THIRD;
        if(!lexical_realize(k,f->verb,form,&word)||!word){free(word);return false;}
        bool ok=cb_add(b,word);free(word);if(!ok)return false;
    }
    return m5_token_add(b,t,f->tail.a,f->tail.z)&&cb_add(b,".");
}
bool reading_exp5_polar_continuity(const Knowledge*k,const char*body,const ReadIndex*i,const char*q,Evidence*out,bool*polar){
    (void)i;if(!p4_input(k,body,q,out,polar))return true;*polar=false;
    M5Query request=m5_query(k,q);if(!request.valid){free(request.base.s);return true;}
    P5Result r={0};const char*p=body;EpSpan s;size_t count=0;
    while(ep_sentence(&p,&s)&&++count<=1024){
        if(!ep_clean(s))continue;
        EpTokens t=ep_tokens(s);M5Fact f={0};bool neg=false;
        if(!m5_source(k,&t,&f)||!m5_vote_mode(&request,&f,&neg))continue;
        ChatBuf b={0};
        if(m5_statement(k,&t,&f,request.time,neg,&b))p5_atom(&r,p5_vote(k,b.s,request.base.s,&r),s);
        free(b.s);
    }
    /* Direct finite assertions can contradict an inferred current state;
       they do not by themselves establish continuation or prior phase. */
    if((r.yes.n||r.no.n)&&!r.failed&&!r.conflict){
        const char*check=(request.mode==M5_NORMAL||request.mode==M5_STILL||request.mode==M5_ANYMORE||request.mode==M5_NOLONGER)?request.base.s:q;
        P5Result d={0};p5_direct(k,body,check,&d);
        if(d.failed)r.failed=true;
        if(d.conflict||(d.yes.n&&d.no.n)||(r.yes.n&&d.no.n)||(r.no.n&&d.yes.n))r.conflict=true;
    }
    free(request.base.s);
    return p5_finish(&r,false,out,polar,"提示資料（以前・継続・停止・再開の位相座標）","reading-exp5-polar-continuity-v1");
}
