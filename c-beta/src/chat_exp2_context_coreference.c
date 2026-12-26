/* SPDX-License-Identifier: Apache-2.0 */
#include "chat_exp2_context_private.h"

/* Project each source sentence through an unambiguous, contiguous
   subject chain. The temporary grammatical view never becomes an asserted
   source: each emitted answer retains the entire original chain. */
typedef struct {NDSpan actor;size_t a,v,n;unsigned ref;char lemma[80];} ECCFrame;
typedef struct {char*value,*proof;bool conflict,derived,polar;} ECCPick;
static bool ecc_time(const char*s){return ND_IS(s,"monday","tuesday","wednesday","thursday","friday","saturday","sunday","january","february","march","april","may","june","july","august","september","october","november","december","tomorrow","yesterday","today");}
static bool ecc_order(const char*s){return ND_IS(s,"then","later","next","afterwards","afterward","subsequently","finally","now","also","thereafter");}
static bool ecc_motion(const char*s){return ND_IS(s,"travel","move","walk","run","go","come","live","reside","stay","work","arrive","return","drive","fly","journey","sail","visit","head","remain");}
static bool ecc_frame(const Knowledge*k,NDSpan s,const NDWord*w,size_t n,ECCFrame*f){
    memset(f,0,sizeof*f);if(!n||n>60||nd_suffix(s,"?"))return false;
    for(const char*p=s.a;p<s.z;p++)if(*p=='"'||*p=='?'||*p=='('||*p==')'||*p==';'||*p==':')return false;
    for(size_t j=0;j<n;j++)if(ND_IS(w[j].key,"if","unless","whether","might","would","perhaps","allegedly","probably","claimed","reported","said","thought","believed","supposed","either","or","but","because"))return false;
    size_t a=0;while(a<n&&ecc_order(w[a].key))a++;
    if(a+1>=n)return false;
    unsigned ref=ec_ref(w[a].key);
    if(ref&&ref<=4){
        if(!ec2_gender_ref(w[a].key))return false;
        f->actor=w[a].s;size_t v=a+1;while(v<n&&ec_adverb(w[v].key))v++;
        if(v>=n)return false;
        LexVerb l={0};
        if(ec_aux(w[v].key))snprintf(f->lemma,sizeof f->lemma,"%s",w[v].key);
        else if(ec_verb(k,w+v,LX_PAST|LX_THIRD|LX_BASE,&l))snprintf(f->lemma,sizeof f->lemma,"%s",l.lemma);
        else return false;
        f->v=v;f->ref=ref;
    }else{
        bool found=false;
        for(size_t v=a+1;v<n&&v-a<13;v++){
            if(!ec_np(k,w,a,v))continue;
            LexVerb l={0};
            if(ec_aux(w[v].key))snprintf(f->lemma,sizeof f->lemma,"%s",w[v].key);
            else if(ec_verb(k,w+v,LX_PAST|LX_THIRD|LX_BASE,&l))snprintf(f->lemma,sizeof f->lemma,"%s",l.lemma);
            else continue;
            f->actor=ec_words_span(w,a,v);f->v=v;found=true;break;
        }
        if(!found)return false;
    }
    f->a=a;f->n=n;return true;
}
/* Different compatible participants stop a chain. Names after a motion
   predicate's location preposition are not automatically people. */
static unsigned ecc_competitors(const Knowledge*k,const NDWord*w,const ECCFrame*f){
    unsigned flags=0;
    for(size_t j=f->v+1;j<f->n;j++){
        const char*s=w[j].key;unsigned ref=ec_ref(s);
        if(ref){
            if(ref==1||ref==2)flags|=1;
            if(ref==3)flags|=2;
            if(ref==4)flags|=4;
            if(ref>=5&&!ND_IS(s,"there","then","here"))flags|=7;
            continue;
        }
        if(!strcmp(s,"and")){flags|=7;continue;}
        if(ec_det(s)||ec_aux(s)||ec_prep(s)||ec_adverb(s)||ec_join(s)||ecc_time(s)||isdigit((unsigned char)*s))continue;
        if(isupper((unsigned char)*w[j].s.a)){
            if(ecc_motion(f->lemma)&&ND_IS(w[j-1].key,"to","in","at","from","near","into")){flags|=2;continue;}
            flags|=1|2;continue;
        }
        if(lexical_nominal_plural(s))flags|=4;
        if(ND_IS(s,"man","woman","boy","girl","person","child","children","people","father","mother","sister","brother","teacher","doctor","friend","wife","husband","neighbor","neighbour","worker","soldier","student","nurse","farmer"))flags|=1;
        else if(k->lexicon&&(ec_det(w[j-1].key)||ec_prep(w[j-1].key))){
            LexClassResult c=LEX_UNOBSERVED;
            if(lexicon_classify(k->lexicon,s,"person",&c,NULL)&&c==LEX_CONFIRMED)flags|=1;
        }
        if(ec_det(w[j-1].key))flags|=2;
    }
    return flags;
}
static unsigned ecc_bit(unsigned ref){return ref==1||ref==2?1:ref==3?2:ref==4?4:7;}
static bool ecc_paragraph(NDSpan a,NDSpan b){
    bool nl=false;
    for(const char*p=a.z;p<b.a;p++)if(*p=='\n'){if(nl)return false;nl=true;}else if(!isspace((unsigned char)*p))nl=false;
    return true;
}
static void ecc_drop(ECCPick*p){free(p->value);free(p->proof);memset(p,0,sizeof*p);}
static bool ecc_take(const Knowledge*k,const char*b,const char*query,NDSpan chain,NDSpan sentence,NDSpan actor,bool derived,ECCPick*pick){
    ChatBuf source={0};bool ok=true;
    if(derived){
        NDWord w[EC_LIMIT];size_t n=nd_words(sentence,w,EC_LIMIT),a=0;
        while(a<n&&ecc_order(w[a].key))a++;
        if(a>=n)return true;
        ok=cb_addn(&source,sentence.a,(size_t)(w[a].s.a-sentence.a))&&ec_add_name(&source,actor)&&
           cb_addn(&source,w[a].s.z,(size_t)(sentence.z-w[a].s.z));
    }else ok=cb_addn(&source,sentence.a,(size_t)(sentence.z-sentence.a));
    Evidence e={0};bool polar=false;if(ok)ok=reading_registry_raw(k,source.s,query,&e,&polar);
    if(ok&&e.n&&reading_raw_proof_valid(source.s,&e)){
        char*proof=nd_slice(chain);
        if(!proof)ok=false;
        else if(strlen(proof)>EC_PROOF_LIMIT||!strstr(b,proof))free(proof);
        else{
            bool unique=true;
            for(size_t j=1;j<e.n;j++)if(!ec_same_value(e.e[0].value,e.e[j].value))unique=false;
            if(!unique||(pick->value&&(pick->polar!=polar||!ec_same_value(pick->value,e.e[0].value)))){pick->conflict=true;free(proof);}
            else if(!pick->value){pick->value=chat_dup(e.e[0].value);pick->proof=proof;pick->polar=polar;ok=pick->value!=NULL;}
            else free(proof);
            if(unique&&derived&&!pick->conflict){
                if(pick->value&&!pick->derived){char*d=nd_slice(chain);if(!d)ok=false;else{free(pick->proof);pick->proof=d;}}
                pick->derived=true;
            }
        }
    }
    evidence_free(&e);free(source.s);return ok;
}
static ECEntity ecc_query_actor(const Knowledge*k,const char*b,const ReadIndex*i,const char*q,ChatBuf*query,unsigned*ref,NDSpan*prior_proof){
    ECEntity e=ec_question_actor(k,b,q);
    if(e.valid){if(!cb_add(query,q))e.valid=false;return e;}
    if(!i||!i->recent_question)return (ECEntity){0};
    ECPrior p=ec_prior(i,b);if(p.ambiguous)return (ECEntity){0};
    NDWord w[EC_LIMIT];size_t n=nd_words(nd_question(nd_text(q)),w,EC_LIMIT),a=ec_qaux(w,n);
    if(a+1>=n||!ec2_gender_ref(w[a+1].key))return (ECEntity){0};
    *ref=ec_ref(w[a+1].key);e=ec2_topic(k,b,&p,*ref);if(!e.valid)return e;
    for(size_t j=0;j<n;j++)if(j!=a+1&&ec_ref(w[j].key))return (ECEntity){0};
    bool ok=cb_addn(query,q,(size_t)(w[a+1].s.a-q))&&ec_add_name(query,e.text)&&cb_add(query,w[a+1].s.z);
    if(!ok)e.valid=false;
    *prior_proof=e.proof;return e;
}
bool reading_exp2_context_coreference(const Knowledge*k,const char*b,const ReadIndex*i,const char*q,Evidence*out,bool*p){
    if(!k||!b||!q||!out||!p||out->n||(i&&i->hard_limited)||strlen(b)>65536||strlen(q)>1024)return true;
    if((!nd_wh(q)&&!nd_polar(q))||(!chat_ascii_word_match(b,"he")&&!chat_ascii_word_match(b,"she")&&!chat_ascii_word_match(b,"it")&&!chat_ascii_word_match(b,"they")))return true;
    *p=false;unsigned wanted=0;ChatBuf query={0};NDSpan binding={0};
    ECEntity actor=ecc_query_actor(k,b,i,q,&query,&wanted,&binding);
    if(!actor.valid||!query.s||nd_reference(query.s)){free(query.s);return true;}
    NDSpan s={0},previous={0},anchor={0};const char*cur=b,*end=b+strlen(b);
    unsigned family=0,competitors=0;size_t depth=0;ECCPick pick={0};bool ok=true;
    while(ok&&!pick.conflict&&nd_next_sentence(&cur,end,&s)){
        NDWord w[EC_LIMIT];size_t n=nd_words(s,w,EC_LIMIT);ECCFrame f={0};
        if(previous.a&&!ecc_paragraph(previous,s)){anchor=(NDSpan){0};family=0;depth=0;competitors=0;}
        previous=s;
        if(!ecc_frame(k,s,w,n,&f)){anchor=(NDSpan){0};family=0;depth=0;competitors=0;continue;}
        if(!f.ref){
            if(ec_exact(f.actor,actor.text)){
                anchor=s;family=0;depth=0;competitors=ecc_competitors(k,w,&f);
                ok=ecc_take(k,b,query.s,s,s,actor.text,false,&pick);
            }else{anchor=(NDSpan){0};family=0;depth=0;competitors=0;}
            continue;
        }
        if(!anchor.a||depth>=6||(family&&family!=f.ref)||(wanted&&wanted!=f.ref)||
           !ec2_compatible(actor.type,f.ref)||(competitors&ecc_bit(f.ref))){
            anchor=(NDSpan){0};family=0;depth=0;competitors=0;continue;
        }
        family=f.ref;depth++;
        ok=ecc_take(k,b,query.s,(NDSpan){anchor.a,s.z},s,actor.text,true,&pick);
        competitors|=ecc_competitors(k,w,&f);
    }
    if(ok&&!pick.conflict&&pick.derived&&pick.value&&pick.proof){
        ChatBuf proof={0};ok=cb_add(&proof,pick.proof);
        if(ok&&binding.a){char*t=nd_slice(binding);if(!t)ok=false;else{
            if(!strstr(proof.s,t))ok=ec_proof_append(&proof,binding);
            free(t);
        }}
        if(ok&&proof.n<=EC_PROOF_LIMIT&&nd_proof_in(b,proof.s)){ok=evidence_add(out,pick.value,"原文の主体連鎖を局所投影した事象座標",proof.s,"exp2-context-source-chain-v1");if(ok&&out->n)*p=pick.polar;}
        free(proof.s);
    }
    ecc_drop(&pick);free(query.s);return ok;
}
