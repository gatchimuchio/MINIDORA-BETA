/* SPDX-License-Identifier: Apache-2.0 */
#include "chat_exp4_wh_private.h"

/* Postnominal participial clauses represent the same actor/patient roles
 * as full relatives. The modifying nominal must attach grammatically to
 * the participle; an unrelated preceding name cannot become its subject. */
typedef struct{NrxSpan anchor,agent,patient,adj;size_t from,to;bool passive,past;} W5Reduced;
static bool w5r_clear_finite(const Knowledge*k,const NrxTokens*t,size_t j){
    if(nrx_aux(t->w[j].k))return true;
    return !t->w[j].name&&lexical_verb_known(k,t->w[j].k,LX_PAST|LX_THIRD)&&
        !(j>0&&NRX_IS(t->w[j-1].k,"the","a","an","of"));
}
static bool w5r_head(const Knowledge*k,const NrxTokens*t,size_t v,NrxSpan*anchor,size_t*matrix){
    *matrix=t->n;
    if(!v)return false;
    NrxSpan s={0};
    /* A subject modifier may follow a comma-separated name or a noun
       phrase, but may not absorb a preceding finite matrix predicate. */
    bool finite=false;
    for(size_t j=1;j<v;j++)if(w5r_clear_finite(k,t,j)){finite=true;break;}
    if(!finite&&w4_start(k,t,0,v,&s)){*anchor=s;return true;}
    /* Object modifier: require an actual finite matrix verb followed by
       a complete nominal immediately before the modifying participle. */
    for(size_t j=1;j+1<v;j++){
        NrxSpan actor={0};
        if(!w5r_clear_finite(k,t,j)||!w4_start(k,t,0,j,&actor)||!w4_nominal(k,t,(NrxSpan){j+1,v}))continue;
        if(nrx_aux(t->w[j].k)||ex_unasserted(t->w[j].k))continue;
        bool inner=false;
        for(size_t z=j+2;z<v;z++)if(w5r_clear_finite(k,t,z))inner=true;
        if(inner)continue;
        if(ex_span(*anchor))return false;
        *anchor=(NrxSpan){j+1,v};*matrix=j;
    }
    return ex_span(*anchor);
}
static size_t w5r_end(const Knowledge*k,const NrxTokens*t,size_t v,size_t matrix,size_t*endmatrix){
    *endmatrix=t->n;
    for(size_t j=v+1;j<t->n;j++){
        if(nrx_gap(t,j,",;:")) {
            if(matrix<t->n)return j;
            if(w5r_clear_finite(k,t,j)){*endmatrix=j;return j;}
            return t->n;
        }
        if(matrix==t->n&&j>v+1&&w5r_clear_finite(k,t,j)&&!nrx_prep(t->w[j-1].k)){
            *endmatrix=j;return j;
        }
        if(NRX_IS(t->w[j].k,"because","although","but","yet","however","whereas"))return matrix<t->n?j:t->n;
    }
    return t->n;
}
/* British/American and less frequent attested irregular participles
 * supply the same morphological relation, not a special-case answer. */
static bool w5r_part(const Knowledge*k,const NrxTokens*t,size_t j,const char*verb){
    static const char*const irregular[][2]={{"sew","sewn"},{"sow","sown"},{"mow","mown"},{"hew","hewn"},{"show","shown"},{"swell","swollen"},{"shrink","shrunk"},{"weave","woven"},{"shear","shorn"},{"tread","trodden"},{"stride","stridden"},{"shave","shaven"},{"saw","sawn"},{"strew","strewn"},{"prove","proven"},{"strike","struck"},{"bear","borne"},{"bear","born"}};
    if(nrx_match(k,t,j,LX_PART,verb))return true;
    for(size_t u=0;u<sizeof irregular/sizeof*irregular;u++)if(ex_eq(verb,irregular[u][0])&&nrx_eq(t,j,irregular[u][1]))return true;
    return false;
}
static bool w5r_form(const Knowledge*k,const NrxTokens*t,const ExQuery*r,size_t v,W5Reduced*f){
    if(v==0||v>=t->n||t->w[v].name||nrx_aux(t->w[v-1].k)||ex_have(t->w[v-1].k))return false;
    bool active=nrx_match(k,t,v,LX_ING,r->verb),pass=w5r_part(k,t,v,r->verb)&&!active;
    if(!active&&!pass)return false;
    size_t matrix=0;
    if(!w5r_head(k,t,v,&f->anchor,&matrix))return false;
    size_t endmatrix=0,z=w5r_end(k,t,v,matrix,&endmatrix);
    if(matrix==t->n&&endmatrix==t->n)return false;
    size_t m=matrix<t->n?matrix:endmatrix;
    f->past=NRX_IS(t->w[m].k,"was","were","had")||lexical_verb_known(k,t->w[m].k,LX_PAST); 
    bool askpast=false;
    for(size_t j=1;j<r->t.n;j++)if(NRX_IS(r->t.w[j].k,"did","was","were","had")||
      (j==1&&nrx_match(k,&r->t,j,LX_PAST,r->verb)))askpast=true;
    if(askpast!=f->past)return false;
    size_t a=v+1;
    if(*r->particle){if(a>=z||!nrx_eq(t,a,r->particle))return false;a++;}
    if(pass){
        f->patient=f->anchor;
        for(size_t j=a;j+1<z;j++)if(nrx_eq(t,j,"by")){
            NrxSpan x=w4_adjunct(k,t,j+1,z);if(ex_time(t,x)||!w4_nominal(k,t,x)||ex_span(f->agent))return false;
            f->agent=x;
        }
        if(!ex_span(f->agent)&&r->gap!=EX_PLACE&&r->gap!=EX_TIME&&!(r->passive&&!ex_span(r->agent)))return false;
    }else{
        f->agent=f->anchor;f->patient=ex_object(t,a,z);
        if(ex_span(f->patient)&&!w4_nominal(k,t,f->patient))return false;
    }
    f->passive=pass;f->from=a;f->to=z;return true;
}
static NrxSpan w5r_adjunct(const Knowledge*k,const NrxTokens*t,const ExQuery*r,const W5Reduced*f){
    NrxSpan found={0};
    for(size_t j=f->from;j+1<f->to;j++){
        const char*s=t->w[j].k;
        if(r->gap==EX_PREP?!ex_eq(s,r->prep):r->gap==EX_PLACE?!w4_prep_place(s):r->gap==EX_TIME?!w4_prep_time(s):true)continue;
        NrxSpan x=w4_adjunct(k,t,j+1,f->to);if(!ex_span(x))continue;
        if(r->gap==EX_PLACE&&ex_time(t,x))continue;
        if(r->gap==EX_TIME&&!ex_time(t,x))continue;
        if(ex_span(found))return (NrxSpan){0};
        found=x;
    }
    return found;
}
bool reading_exp5_wh_reduced(const Knowledge*k,const char*b,const ReadIndex*i,const char*q,Evidence*out,bool*polar){
    (void)i;if(!k||!b||!q||!out||!polar||out->n)return true;
    *polar=false;ExQuery plans[EX_MAX_QUERY];size_t n=ex_queries(k,q,plans,EX_MAX_QUERY);if(!n)return true;
    ExScan scan={b,b+strlen(b),false,false};ExText s;NrxPick p={0};
    while(!p.conflict&&!p.failed&&ex_next(&scan,&s)){
        NrxTokens t=nrx_tokenize(s.a,s.z);if(!w4_asserted(&t)||t.n<4)continue;
        for(size_t j=0;j<n&&!p.conflict;j++){
            const ExQuery*r=plans+j;if(r->perfect||*r->modal||r->gap==EX_MANNER)continue;
            for(size_t v=1;v<t.n&&!p.conflict;v++){
                W5Reduced f={0};if(!w5r_form(k,&t,r,v,&f))continue;
                NrxSpan actor=r->passive?f.patient:f.agent,object=r->passive?f.agent:f.patient;
                if(!w4_anchor(k,&t,actor,&r->t,r->agent)||!w4_anchor(k,&t,object,&r->t,r->object))continue;
                if(ex_span(r->tail)){
                    bool matched=false;for(size_t z=f.from;z+1<f.to;z++)if(nrx_eq(&t,z,r->t.w[r->tail.a].k)&&
                      w4_anchor(k,&t,w4_adjunct(k,&t,z+1,f.to),&r->t,(NrxSpan){r->tail.a+1,r->tail.z}))matched=true;
                    if(!matched)continue;
                }
                NrxSpan value=r->gap==EX_AGENT?(r->passive?(ex_span(r->agent)?f.agent:f.patient):f.agent):
                    r->gap==EX_OBJECT?object:w5r_adjunct(k,&t,r,&f);
                if(ex_span(value))w4_offer(k,b,&t,value,r,s,&p);
            }
        }
    }
    return nrx_finish(&p,out,"reading-expanded-wh-reduced-v5");
}
