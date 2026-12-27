/* SPDX-License-Identifier: Apache-2.0 */
#include "chat_next_discourse.h"
#include "chat_hds_meaning.h"

/* 主体を含む明示述語・心理／知覚内容・状態変化の座標。
 * 事象の実行、欲求、意図、認識、発話、反応を同一視しない。
 * 選択した原文の文法と時制・限定条件を保持して根拠を供給する。 */
typedef enum {NDACT_NONE,NDACT_ACTION,NDACT_PROGRESS,NDACT_AFFECTED,NDACT_FEEL,NDACT_CONTENT,NDACT_REACT,NDACT_DIRECT_REACTION} NdActMode;
typedef enum {NDACT_PAST,NDACT_PRESENT} NdActTense;
typedef struct {
    NdActMode mode;NdActTense tense;NDSpan who,qualifier;
    const char*base;
    bool plural,infinitive,progressive_content;
} NdActQuery;
typedef struct {NDSpan value,proof;bool found;} NdActResult;
static bool nda_act_det(const char*s){return ND_IS(s,"the","a","an");}
static bool nda_act_aux(const char*s){return ND_IS(s,"is","are","am","was","were","be","been","being","did","do","does","has","have","had","can","could","would","will","may","might","must","should");}
static bool nda_act_prep(const char*s){return ND_IS(s,"at","on","in","to","for","from","with","about","of","into","over","under","behind","through","while","before","after","when","during","as","by","without","until","since","because");}
static bool nda_act_modal(const char*s){return ND_IS(s,"might","could","would","may","if","unless","whether","perhaps","possibly","probably","allegedly","should","will","must","supposed","reportedly");}
static bool nda_act_neg(const char*s){return ND_IS(s,"not","never","no","neither","nor")||strstr(s,"n't")!=NULL;}
static bool nda_act_report(const char*s){return ND_IS(s,"say","tell","claim","believe","think","assume","suppose","imagine","pretend","expect","hope","intend","plan","want","decide","wish","try","attempt");}
static bool nda_act_verb_any(const Knowledge*k,const char*s){
    return lexical_verb_known(k,s,LX_PAST)||lexical_verb_known(k,s,LX_THIRD)||lexical_verb_known(k,s,LX_BASE)||
        lexical_verb_known(k,s,LX_PART)||lexical_verb_known(k,s,LX_ING);
}
static bool nda_act_whole_nominal(const Knowledge*k,const NDWord*w,size_t a,size_t z){
    if(a>=z||z-a>12||nda_act_det(w[z-1].key))return false;
    for(size_t j=a;j<z;j++){
        const char*s=w[j].key;
        if(nda_act_aux(s)||nda_act_modal(s)||nda_act_neg(s)||ND_IS(s,"and","or","who","which","what","where","when","why","then","he","she","it","they","him","her","them","this","that","there"))return false;
        if(nda_act_prep(s)&&strcmp(s,"of"))return false;
        if(j>a&&!isupper((unsigned char)*w[j].s.a)&&(lexical_verb_known(k,s,LX_PAST)||lexical_verb_known(k,s,LX_THIRD)||lexical_verb_known(k,s,LX_ING))){
            /* Nominal forms such as "the workers" may also have a
               verbal lemma. Require an observed nominal sense. */
            LexSenses x={0};
            bool nominal=k->lexicon&&lexicon_nominal_senses(k->lexicon,s,LEX_EN,&x)&&x.n&&!x.limited;
            if(!nominal&&j+1<z&&lexical_verb_known(k,s,LX_ING)&&k->lexicon){
                x=(LexSenses){0};nominal=lexicon_nominal_senses(k->lexicon,w[j+1].key,LEX_EN,&x)&&x.n&&!x.limited;
            }
            if(!nominal)return false;
        }
    }
    return true;
}
static bool nda_act_eq(NDSpan a,NDSpan b){
    NDWord x[ND_WORD_LIMIT],y[ND_WORD_LIMIT];size_t n=nd_words(a,x,ND_WORD_LIMIT),m=nd_words(b,y,ND_WORD_LIMIT),i=0,j=0;
    while(i<n&&nda_act_det(x[i].key))i++;
    while(j<m&&nda_act_det(y[j].key))j++;
    return nd_words_equal(x+i,n-i,y+j,m-j);
}
static NDSpan nda_act_span(const NDWord*w,size_t a,size_t z){return a<z?(NDSpan){w[a].s.a,w[z-1].s.z}:(NDSpan){0};}
static bool nda_act_qual(const NDWord*w,size_t p,size_t n,NDSpan*qual){
    if(p==n){*qual=(NDSpan){0};return true;}
    if(n-p<2||!ND_IS(w[p].key,"on","in","at","during","after","before","when","while"))return false;
    if(n-p>20)return false;
    for(size_t j=p+1;j<n;j++)if(ND_IS(w[j].key,"or","what","why","which","who","whom","whose")||nda_act_modal(w[j].key))return false;
    *qual=nda_act_span(w,p,n);return true;
}
static bool nda_act_parse(const Knowledge*k,const char*q,NdActQuery*out){
    memset(out,0,sizeof *out);
    NDWord w[ND_WORD_LIMIT];size_t n=nd_words(nd_question(nd_text(q)),w,ND_WORD_LIMIT);
    if(n<4||n>36)return false;
    if(ND_IS(w[0].key,"what")&&ND_IS(w[1].key,"happened","happens")&&!strcmp(w[2].key,"to")){
        size_t z=3;while(z<n&&!(z>3&&ND_IS(w[z].key,"in","on","at","during","before","after","when","while")))z++;
        if(!nda_act_whole_nominal(k,w,3,z)||!nda_act_qual(w,z,n,&out->qualifier))return false;
        out->mode=NDACT_AFFECTED;out->tense=!strcmp(w[1].key,"happened")?NDACT_PAST:NDACT_PRESENT;out->who=nda_act_span(w,3,z);return true;
    }
    bool what=!strcmp(w[0].key,"what"),how=!strcmp(w[0].key,"how");
    if(!what&&!how)return false;
    bool be=ND_IS(w[1].key,"was","were","is","are","am");
    if(!be&&!ND_IS(w[1].key,"did","does","do"))return false;
    out->tense=ND_IS(w[1].key,"did","was","were")?NDACT_PAST:NDACT_PRESENT;
    static const char*const content[]={"want","plan","intend","decide","choose","think","believe","notice","realize","discover","learn","find","remember","hope","wish","expect","prefer","wonder","fear","suspect","understand","forget","imagine","promise","agree","refuse","suggest","recommend","try","attempt",NULL};
    bool found=false;
    for(size_t p=3;p<n;p++){
        NdActMode mode=NDACT_NONE;const char*base=NULL;
        bool progressive_content=false,infinitive=false;
        if(what&&be&&!strcmp(w[p].key,"doing"))mode=NDACT_PROGRESS;
        else if(what&&be){
            static const struct {const char*ing,*base;} progressive[]={
                {"trying","try"},{"attempting","attempt"},{"planning","plan"},{"intending","intend"},{"hoping","hope"},
                {"deciding","decide"},{"preparing","prepare"},{"wanting","want"}
            };
            for(size_t j=0;j<sizeof progressive/sizeof*progressive;j++)if(!strcmp(w[p].key,progressive[j].ing)){
                mode=NDACT_CONTENT;base=progressive[j].base;progressive_content=true;break;
            }
        }
        else if(!be&&what&&!strcmp(w[p].key,"do"))mode=NDACT_ACTION;
        else if(!be&&what&&nd_in(w[p].key,content)){mode=NDACT_CONTENT;base=content[0];for(size_t i=0;content[i];i++)if(!strcmp(content[i],w[p].key)){base=content[i];break;}}
        else if(!be&&how&&!strcmp(w[p].key,"feel")){mode=NDACT_FEEL;base="feel";}
        else if(!be&&how&&ND_IS(w[p].key,"react","respond")){mode=NDACT_REACT;base=!strcmp(w[p].key,"react")?"react":"respond";}
        if(mode==NDACT_NONE||!nda_act_whole_nominal(k,w,2,p))continue;
        NDSpan qual={0};
        size_t tail=p+1;
        if(mode==NDACT_CONTENT&&p+2<n&&!strcmp(w[p+1].key,"to")&&!strcmp(w[p+2].key,"do")){
            if(!ND_IS(base,"want","plan","intend","decide","choose","try","attempt","hope","wish","expect","prefer","promise","agree","refuse","prepare"))continue;
            infinitive=true;tail=p+3;
        }
        if(progressive_content&&!infinitive)continue;
        if(mode==NDACT_ACTION&&p+3==n&&!strcmp(w[p+1].key,"in")&&!strcmp(w[p+2].key,"response"))mode=NDACT_DIRECT_REACTION;
        else if(!nda_act_qual(w,tail,n,&qual))continue;
        if(found)return false;
        found=true;out->mode=mode;out->who=nda_act_span(w,2,p);out->base=base;out->qualifier=qual;
        out->infinitive=infinitive;out->progressive_content=progressive_content;
        out->plural=lexical_nominal_plural(w[p-1].key)&&!isupper((unsigned char)*w[p-1].s.a);
    }
    return found;
}
static bool nda_act_index(const Knowledge*k,const NDWord*w,size_t a,size_t z,NDSpan subject,size_t*end){
    /* Exact grammatical subject, not a token contained inside a longer
       possessive/noun phrase or an embedded subordinate reference. */
    if(a>=z)return false;
    for(size_t j=a+1;j<z&&j-a<=12;j++)if(nda_act_eq(nda_act_span(w,a,j),subject)){
        if(j==z||nda_act_aux(w[j].key)||
           (!isupper((unsigned char)*w[j].s.a)&&nda_act_verb_any(k,w[j].key))||
           ND_IS(w[j].key,"then","later","finally","immediately","suddenly","quickly","slowly","just","also","still","already")){
            *end=j;return true;
        }
        return false;
    }
    return false;
}
static bool nda_act_form(const Knowledge*k,const NDWord*w,unsigned forms,const char*base,char lemma[80]){
    if(isupper((unsigned char)*w->s.a)||nda_act_prep(w->key)||nda_act_aux(w->key))return false;
    LexVerbs vs={0};LexVerb v={0};if(!lexical_verbs(k,w->key,&vs)||vs.limited||!lexical_select(&vs,forms,base,&v)||!v.known)return false;
    if(lemma)snprintf(lemma,80,"%s",v.lemma);
    return true;
}
static bool nda_act_infinitive(const Knowledge*k,const NDWord*w,size_t a,size_t z){
    if(a+1>=z||strcmp(w[a].key,"to"))return false;
    a++;while(a<z&&ND_IS(w[a].key,"just","really","finally","immediately","quickly","slowly","also"))a++;
    if(a>=z)return false;
    if(ND_IS(w[a].key,"be","do","have"))return true;
    return nda_act_form(k,w+a,LX_BASE,NULL,NULL);
}
static bool nda_act_humanlike_feel(const Knowledge*k,const NDWord*w,size_t a,size_t z){
    if(a>=z)return false;
    while(a<z&&ND_IS(w[a].key,"very","really","quite","rather","extremely","slightly","somewhat","deeply","so","more","less","still","much"))a++;
    if(a>=z)return false;
    static const char*const emotion[]={"sad","happy","glad","joyful","joyous","excited","delighted","pleased","unhappy","upset","angry","furious","annoyed","irritated","frustrated","worried","afraid","scared","frightened","terrified","nervous","anxious","ashamed","embarrassed","guilty","proud","lonely","homesick","comfortable","uncomfortable","relieved","calm","disappointed","confused","surprised","shocked","astonished","amazed","bored","tired","sleepy","painful","sick","ill","hungry","thirsty","dizzy","weak","hurt","miserable","depressed","cheerful","grateful","hopeful","helpless","restless","content","satisfied","unsatisfied","jealous","envious",NULL};
    /* Feeling predicates may introduce a whole phrase ('felt a wave
       of fear'), but copular inference requires a known emotion or
       physical feeling, not arbitrary adjective states. */
    if(nd_in(w[a].key,emotion))return true;
    LexSenses x={0};
    return k->lexicon&&lexicon_narrow(k->lexicon,w[a].key,"feeling",&x)&&x.n&&!x.limited;
}
static bool nda_act_feeling_phrase(const Knowledge*k,const NDWord*w,size_t a,size_t z){
    if(nda_act_humanlike_feel(k,w,a,z))return true;
    if(a>=z||!ND_IS(w[a].key,"a","an","the"))return false;
    for(size_t j=a+1;j<z;j++){
        if(ND_IS(w[j].key,"fear","joy","relief","pain","sorrow","sadness","anger","happiness","anxiety","panic","excitement","dread","gratitude","shame","guilt","surprise","shock","discomfort","fatigue","hunger","thirst","confusion","pride"))return true;
        if(!ND_IS(w[j].key,"wave","sense","feeling","rush","surge","pang","jolt","sting","bit","great","new","deep","intense","strong","of"))return false;
    }
    return false;
}
static bool nda_act_change(const char*lemma){
    static const char*const v[]={"fall","slip","trip","break","shatter","crack","tear","collapse","faint","die","drown","sink","burn","melt","freeze","explode","bust","fail","crash","spill","bleed","injure","hurt","cut","hit","strike","crush","drop","lose","disappear","vanish","escape","recover","heal","burst","damage","destroy","ruin","spoil","flood","knock","stumble","tumble","roll","rot","wither","deform","buckle","erode","jam","decay","corrode","snap","stain","tear","rip","leak","split","sprain","scratch","bruise","trap","catch","arrest","rescue","save","kill","steal","kidnap","abduct","capture","release","remove","take","throw","push","pull","attack","bite","eat","poison","wash","clean","repair","fix","replace","remove","demolish","sweep","close","open","move","carry","transport","deliver","send","return","paint","cover","uncover","bury","dismantle",NULL};
    return nd_in(lemma,v);
}
static size_t nda_act_qual_at(const NDWord*w,size_t a,size_t z,NDSpan q){
    if(!q.a)return z;
    NDWord p[ND_WORD_LIMIT];size_t n=nd_words(q,p,ND_WORD_LIMIT);
    if(!n||n>z-a)return SIZE_MAX;
    /* A trailing condition must be the exact final adjunct, not a
       phrase merely found somewhere in the source. */
    size_t at=z-n;if(at<a||!nd_words_equal(w+at,n,p,n))return SIZE_MAX;
    return at;
}
static bool nda_act_source(const Knowledge*k,NDSpan s,const NdActQuery*q,NdActResult*r){
    NDWord w[ND_WORD_LIMIT];size_t n=nd_words(s,w,ND_WORD_LIMIT);
    if(n<2||n>90||nd_suffix(s,"?"))return false;
    for(const char*p=s.a;p<s.z;p++)if(*p=='"'||*p=='?'||*p==';')return false;
    size_t a=0,z=n;
    bool qual_prefix=false;
    if(q->qualifier.a){
        NDWord u[ND_WORD_LIMIT];size_t m=nd_words(q->qualifier,u,ND_WORD_LIMIT);
        if(m<n&&nd_words_equal(w,m,u,m)){
            const char*p=w[m-1].s.z;
            while(p<w[m].s.a&&*p!=',')p++;
            if(p<w[m].s.a){qual_prefix=true;a=m;}
        }
    }
    if(!qual_prefix&&q->qualifier.a){
        z=nda_act_qual_at(w,a,n,q->qualifier);
        if(z==SIZE_MAX||z<=a)return false;
    }
    bool response=false;
    if(a+2<z&&!strcmp(w[a].key,"in")&&!strcmp(w[a+1].key,"response")){
        response=true;a+=2;
    }
    while(a<z&&ND_IS(w[a].key,"then","later","finally","next","afterwards","subsequently","however"))a++;
    if(a>=z)return false;
    size_t pred=SIZE_MAX;
    if(!nda_act_index(k,w,a,z,q->who,&pred)){
        /* "What happened to X" can designate an affected direct object.
           Only a single, explicit change predicate followed immediately
           by the requested object is licensed. */
        if(q->mode!=NDACT_AFFECTED)return false;
        unsigned form=q->tense==NDACT_PAST?LX_PAST:LX_THIRD|LX_BASE;
        for(size_t j=a+1;j+1<z;j++){
            char lemma[80];if(!nda_act_whole_nominal(k,w,a,j)||!nda_act_form(k,w+j,form,NULL,lemma)||!nda_act_change(lemma))continue;
            if(!nda_act_eq(nda_act_span(w,j+1,z),q->who))continue;
            for(size_t h=a;h<z;h++)if(nda_act_modal(w[h].key)||nda_act_neg(w[h].key))return false;
            *r=(NdActResult){nda_act_span(w,a,z),s,true};return true;
        }
        return false;
    }
    for(size_t j=a;j<pred;j++)if(nda_act_modal(w[j].key)||nda_act_neg(w[j].key))return false;
    if(pred>=z)return false;
    size_t v=pred;while(v<z&&ND_IS(w[v].key,"then","later","finally","immediately","suddenly","quickly","slowly","just","also","still","already"))v++;
    if(v>=z||nda_act_modal(w[v].key)||nda_act_neg(w[v].key))return false;
    bool cop=ND_IS(w[v].key,"was","were","is","are","am");
    unsigned forms=q->tense==NDACT_PAST?LX_PAST:LX_THIRD|LX_BASE;
    if(cop){
        bool past=ND_IS(w[v].key,"was","were");if(past!=(q->tense==NDACT_PAST)||v+1>=z)return false;
        if(q->mode==NDACT_CONTENT&&q->progressive_content){
            size_t present_participle=v+1;
            while(present_participle<z&&ND_IS(w[present_participle].key,"still","also","just","already","really"))present_participle++;
            if(present_participle>=z||!nda_act_form(k,w+present_participle,LX_ING,q->base,NULL))return false;
            size_t start=present_participle+1;
            if(!nda_act_infinitive(k,w,start,z))return false;
            for(size_t j=start;j<z;j++)if(ND_IS(w[j].key,"but","however"))return false;
            *r=(NdActResult){nda_act_span(w,start,z),s,true};return true;
        }
        if(q->mode==NDACT_PROGRESS){
            size_t start=v+1;
            while(start<z&&ND_IS(w[start].key,"still","also","just","already"))start++;
            if(start>=z||!nda_act_form(k,w+start,LX_ING,NULL,NULL))return false;
            for(size_t j=start;j<z;j++)if(nda_act_modal(w[j].key)||nda_act_neg(w[j].key)||ND_IS(w[j].key,"or","if","unless","that","because"))return false;
            *r=(NdActResult){nda_act_span(w,v+1,z),s,true};return true;
        }
        if(q->mode==NDACT_FEEL&&nda_act_humanlike_feel(k,w,v+1,z)){
            for(size_t j=v+1;j<z;j++)if(nda_act_modal(w[j].key)||nda_act_neg(w[j].key)||ND_IS(w[j].key,"or","but","because","if","unless","that"))return false;
            *r=(NdActResult){nda_act_span(w,v+1,z),s,true};return true;
        }
        if(q->mode==NDACT_AFFECTED){
            char lemma[80];size_t j=v+1;
            while(j<z&&ND_IS(w[j].key,"badly","severely","suddenly","completely","partially","accidentally"))j++;
            if(j==z||!nda_act_form(k,w+j,LX_PART,NULL,lemma)||!nda_act_change(lemma))return false;
            for(size_t h=v+1;h<z;h++)if(nda_act_modal(w[h].key)||nda_act_neg(w[h].key)||ND_IS(w[h].key,"or","if","unless","that"))return false;
            *r=(NdActResult){nda_act_span(w,pred,z),s,true};return true;
        }
        return false;
    }
    if(q->mode==NDACT_PROGRESS||q->progressive_content)return false;
    char lemma[80];
    if(q->mode==NDACT_REACT){
        if(!nda_act_form(k,w+v,forms,q->base,lemma)&&
           !nda_act_form(k,w+v,forms,!strcmp(q->base,"react")?"respond":"react",lemma))return false;
    }else if(!nda_act_form(k,w+v,forms,q->base,lemma))return false;
    if(q->mode==NDACT_CONTENT){
        if(v+1>=z)return false;
        size_t start=v+1;
        if(!strcmp(w[start].key,"that"))start++;
        if(start>=z||(q->infinitive&&!nda_act_infinitive(k,w,start,z)))return false;
        /* Complement remains embedded under the queried predicate.
           Preserve all negation, uncertainty, condition and modality
           within this content, rather than projecting an actual event. */
        for(size_t j=start;j<z;j++)if(ND_IS(w[j].key,"but","however"))return false;
        *r=(NdActResult){nda_act_span(w,start,z),s,true};return true;
    }
    if(q->mode==NDACT_FEEL){
        if(v+1>=z||!nda_act_feeling_phrase(k,w,v+1,z))return false;
        for(size_t j=v+1;j<z;j++)if(nda_act_modal(w[j].key)||nda_act_neg(w[j].key)||ND_IS(w[j].key,"or","but","if","unless"))return false;
        *r=(NdActResult){nda_act_span(w,v+1,z),s,true};return true;
    }
    if(q->mode==NDACT_REACT){
        if(v+1>=z||!ND_IS(w[v+1].key,"by","with","in","calmly","quietly","angrily","politely","quickly","slowly","immediately","silently","nervously","enthusiastically","positively","negatively","sadly","happily"))return false;
        for(size_t j=v+1;j<z;j++)if(nda_act_modal(w[j].key)||nda_act_neg(w[j].key))return false;
        size_t start=v+1;if(!strcmp(w[start].key,"by"))start++;
        if(start>=z)return false;
        *r=(NdActResult){nda_act_span(w,start,z),s,true};return true;
    }
    if(q->mode==NDACT_AFFECTED&&!nda_act_change(lemma))return false;
    if(q->mode==NDACT_DIRECT_REACTION&&!response){
        if(!ND_IS(lemma,"react","respond")||v+2>=z||strcmp(w[v+1].key,"by"))return false;
        pred=v+2;
    }
    if(nda_act_report(lemma))return false;
    /* Reject a second overt actor in a coordinated proposition. Do not
       attach its action to the requested actor merely because the first
       clause had the same actor. */
    for(size_t j=v+1;j<z;j++)if(!strcmp(w[j].key,"and")&&j+2<z&&
       (isupper((unsigned char)*w[j+1].s.a)||ND_IS(w[j+1].key,"he","she","it","they","the","a","an"))&&
       nda_act_verb_any(k,w[j+2].key))return false;
    for(size_t j=v+1;j<z;j++)if(nda_act_modal(w[j].key)||nda_act_neg(w[j].key)||
        ND_IS(w[j].key,"or","but","because","that","if","unless","although","however"))return false;
    *r=(NdActResult){nda_act_span(w,pred,z),s,true};return true;
}
bool reading_next_discourse_activity(const Knowledge*k,const char*body,const ReadIndex*idx,const char*q,Evidence*out,bool*polar){
    (void)idx;
    if(!k||!body||!q||!out||!polar||out->n)return true;
    *polar=false;
    if(strlen(body)>CHAT_DOCUMENT_MAX||strlen(q)>CHAT_QUERY_MAX)return true;
    NdActQuery query;
    if(!nda_act_parse(k,q,&query))return true;
    const char*p=body,*end=body+strlen(body);NDSpan s;
    NdActResult selected={0};size_t count=0;
    while(nd_next_sentence(&p,end,&s)){
        if(++count>ND_UNIT_LIMIT)return true;
        NdActResult r={0};if(!nda_act_source(k,s,&query,&r)||!r.found)continue;
        if(selected.found&&!nda_act_eq(selected.value,r.value))return true;
        if(!selected.found)selected=r;
    }
    if(!selected.found)return true;
    char*v=nd_slice(selected.value),*d=nd_slice(selected.proof);
    bool ok=v&&d&&evidence_add(out,v,"提示資料の主体・作用・内容・条件の述語座標",d,"reading-next-discourse-activity-v1");
    free(v);free(d);return ok;
}


/* Matrix action and content projection from the shared meaning graph.
 * The old question grammar preserves actor, tense, action sort and
 * adjunct. An occurrence is not a competing truth claim merely because
 * another action by the same actor occurred as well. */
bool hm_explicit_action_request(const Knowledge*,const char*,char**,HmTime*,unsigned*,bool*,size_t*);
#define HA_CAP 64u
typedef struct {const HmFrame*f;const char*value;size_t offset;char*owned;} HaItem;
static bool ha_same_event(const HmFrame*a,const HmFrame*b){
    if(!hm_same(a->predicate,b->predicate)||a->tense!=b->tense||
       a->scope!=b->scope||a->aspect!=b->aspect)return false;
    for(size_t r=0;r<HM_ROLES;r++)
        if(a->role[r]&&b->role[r]&&!hm_same(a->role[r],b->role[r]))return false;
    return true;
}
static bool ha_plain(const HmGraph*g,const HmFrame*f){
    return f->predicate&&f->relation==HM_PREDICATE&&f->scope==HM_ASSERT&&
      (!f->speech||(chat_equal(f->predicate,"write")&&!f->role[HM_COMPLEMENT]&&f->role[HM_OBJECT]))&&
      !f->modal&&!f->qualifier&&!f->japanese&&f->source&&
      hm_source_valid(g->body,f->source)&&(!f->derived||f->projection);
}
static bool ha_opposed(const HmGraph*g,const HmFrame*f){
    for(size_t j=0;j<g->n;j++){
        const HmFrame*x=g->v+j;
        if(x->negative&&ha_plain(g,x)&&hm_same(x->role[HM_SUBJECT],f->role[HM_SUBJECT])&&
           ha_same_event(f,x))return true;
    }
    return false;
}
static bool ha_qualifier(const HmFrame*f,const char*q){
    if(!q)return true;
    static const HmRole slots[]={HM_TIME,HM_PLACE,HM_CAUSE,HM_MANNER};
    for(size_t i=0;i<sizeof slots/sizeof *slots;i++)
        if(f->role[slots[i]]&&hm_same(f->role[slots[i]],q))return true;
    return false;
}
static bool ha_position(const HmGraph*g,const HmFrame*f,const char*v,size_t*out){
    /* For derived observations the exact operation may occur in a later
       proof segment. Do not order it by the earlier antecedent's mention. */
    const char*p=strstr(f->source,v);if(!p)return false;
    if(f->source_positioned){*out=f->source_offset+(size_t)(p-f->source);return true;}
    const char*one=strstr(g->body,f->source);
    if(one&&!strstr(one+1,f->source)){*out=(size_t)(one-g->body)+(size_t)(p-f->source);return true;}
    one=strstr(g->body,v);
    if(one&&!strstr(one+1,v)){*out=(size_t)(one-g->body);return true;}
    return false;
}
static bool ha_emit(const HmGraph*g,HaItem*a,size_t n,Evidence*out,const char*version){
    for(size_t j=1;j<n;j++){
        HaItem x=a[j];size_t i=j;
        while(i&&a[i-1].offset>x.offset){a[i]=a[i-1];i--;}
        a[i]=x;
    }
    ChatBuf value={0},proof={0};bool ok=true;
    for(size_t j=0;j<n&&ok;j++){
        if(j)ok=cb_add(&value,"; ");
        if(ok)ok=cb_add(&value,a[j].value);
        bool seen=false;for(size_t h=0;h<j;h++)if(!strcmp(a[h].f->source,a[j].f->source))seen=true;
        if(ok&&!seen){
            if(proof.n)ok=cb_add(&proof,"\n");
            if(ok)ok=cb_add(&proof,a[j].f->source);
        }
    }
    if(ok&&value.s&&proof.s&&hm_source_valid(g->body,proof.s))
        ok=evidence_add(out,value.s,"提示資料（同一主体の独立作用・原文発生座標）",proof.s,version);
    free(value.s);free(proof.s);return ok;
}
bool hm_activity_project(const Knowledge*k,const HmGraph*g,const char*q,Evidence*out,bool*polar){
    if(!k||!g||!g->body||!q||!out||out->n||!polar)return false;
    *polar=false;if(g->limited)return true;
    char*actor=NULL,*qual=NULL;HmTime time=HM_TENSE_ANY;unsigned aspect=0;bool affected=false;size_t count=0;
    bool ok=hm_explicit_action_request(k,q,&actor,&time,&aspect,&affected,&count);
    if(!ok)return false;
    if(!count){
        NdActQuery ask={0};if(!nda_act_parse(k,q,&ask))return true;
        if(ask.mode!=NDACT_ACTION&&ask.mode!=NDACT_PROGRESS&&ask.mode!=NDACT_AFFECTED)return true;
        actor=nd_slice(ask.who);qual=ask.qualifier.a?nd_slice(ask.qualifier):NULL;
        if(!actor||(ask.qualifier.a&&!qual)){free(actor);free(qual);return false;}
        time=ask.tense==NDACT_PAST?HM_PAST:HM_PRESENT;
        aspect=ask.mode==NDACT_PROGRESS?HM_PROGRESS:0u;affected=ask.mode==NDACT_AFFECTED;
        /* A singular unspecified affected-event question may be
           ambiguous between independent occurrences. A counted
           affected-event request above explicitly asks for a set. */
        if(affected){free(actor);free(qual);return true;}
    }
    HaItem a[HA_CAP];size_t n=0;bool incomplete=false;
    for(size_t j=0;j<g->n;j++){
        const HmFrame*f=g->v+j;
        if(!ha_plain(g,f)||f->negative||f->tense!=time||!ha_qualifier(f,qual))continue;
        if(nda_act_report(f->predicate)||ND_IS(f->predicate,"be","have","own","belong","seem","appear"))continue;
        bool subject=f->role[HM_SUBJECT]&&hm_same(actor,f->role[HM_SUBJECT]);
        bool object=affected&&f->role[HM_OBJECT]&&hm_same(actor,f->role[HM_OBJECT]);
        if(affected){
            if(!nda_act_change(f->predicate)||(!subject&&!object)||
               (subject&&!object&&!(f->aspect&HM_PASSIVE)&&f->role[HM_OBJECT]))continue;
        }else if(!subject||f->aspect!=aspect)continue;
        if(ha_opposed(g,f)){incomplete=true;break;}
        /* In the affected-object operation retain the actual acting
           subject in the reported surface; never imply the patient acted. */
        const char*v=f->action;
        if(!v||!*v||strchr(v,'\n')){incomplete=true;break;}
        size_t offset=0;if(!ha_position(g,f,v,&offset)){incomplete=true;break;}
        char*owned=NULL;
        if(affected){
            if(!f->role[HM_SUBJECT]){incomplete=true;break;}
            ChatBuf b={0};ok=cb_fmt(&b,"%s %s",f->role[HM_SUBJECT],v);
            if(!ok){free(b.s);break;}
            owned=cb_take(&b);if(!owned){ok=false;break;}v=owned;
        }
        bool duplicate=false;
        for(size_t h=0;h<n;h++)if(chat_equal(a[h].value,v)&&a[h].offset==offset)duplicate=true;
        if(duplicate){free(owned);continue;}
        if(n==HA_CAP){free(owned);incomplete=true;break;}
        a[n++]=(HaItem){f,v,offset,owned};
    }
    /* Unknown/unobserved actions are not counted as a complete set. A
       single action already has a direct meaning projection; this
       operator provides the distinct collection, with source order. */
    if(ok&&!incomplete&&n>=2&&(!count||count==n))ok=ha_emit(g,a,n,out,"hds-activity-collection-v1");
    for(size_t j=0;j<n;j++)free(a[j].owned);
    free(actor);free(qual);return ok;
}
