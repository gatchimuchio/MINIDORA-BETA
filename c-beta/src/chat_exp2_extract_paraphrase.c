/* SPDX-License-Identifier: Apache-2.0 */
#include "chat_exp2_extract_private.h"

/* Predicate paraphrase is a directional lexical operation over the same
 * grammatical frame. The role coordinate is not selected from token
 * overlap. Explicit common multiword predicates and finite dictionary
 * entailments are admitted; an ambiguous partial lexical sense is not. */
typedef struct{const char*base,*particle,*equiv;} XpPhrase;
static const XpPhrase phrases[]={
    {"set","up","establish"},{"carry","out","perform"},{"put","off","postpone"},{"give","up","abandon"},{"find","out","discover"},{"go","back","return"},{"come","back","return"},{"break","down","fail"},{"turn","down","reject"},{"hand","over","transfer"},{"take","apart","disassemble"},{"put","together","assemble"},{"write","down","record"},{"look","up","consult"},{"shut","down","close"},{"call","off","cancel"},{"bring","back","return"},{"take","away","remove"},{"put","back","replace"}
};
static const char*const groups[]={
    "buy purchase","repair mend","build construct erect","select choose","begin commence start","finish complete","reside live","depart leave","assist aid help","inspect examine","use utilize","cancel annul","hire employ","dismiss discharge","remove eliminate","conceal hide","explain clarify","notify inform","collect gather","retain keep","continue persist","deliver convey","respond reply","discover uncover","enlarge expand","reduce decrease","permit allow","prohibit forbid","protect safeguard","lower decrease","raise increase","demonstrate show","supply provide","name designate"
};
static bool xp_wordgroup(const char*g,const char*s){size_t n=strlen(s);while(*g){const char*z=strchr(g,' ');if(!z)z=g+strlen(g);if((size_t)(z-g)==n&&!strncmp(g,s,n))return true;g=*z?z+1:z;}return false;}
static const char*xp_phrase(const char*v,const char*p){if(!*p)return v;for(size_t j=0;j<sizeof phrases/sizeof*phrases;j++)if(ex_eq(v,phrases[j].base)&&ex_eq(p,phrases[j].particle))return phrases[j].equiv;return NULL;}
static bool xp_lexical(const Knowledge*k,const char*actual,const char*requested){
    if(ex_eq(actual,requested))return true;
    for(size_t j=0;j<sizeof groups/sizeof*groups;j++)if(xp_wordgroup(groups[j],actual)&&xp_wordgroup(groups[j],requested))return true;
    return k->lexicon&&(lexicon_equivalent(k->lexicon,actual,requested,LEX_EN,LEX_VERB)||lexicon_verb_entails(k->lexicon,actual,requested));
}
static bool xp_locprep(const char*s){return NRX_IS(s,"in","on","at","near","inside","outside","under","behind","from","to","into","onto","through","across");}
static bool xp_timeprep(const char*s){return NRX_IS(s,"in","on","at","before","after","during","since","until","by");}
bool reading_exp2_extract_paraphrase(const Knowledge*k,const char*body,const ReadIndex*i,const char*q,Evidence*out,bool*polar){
    (void)i;if(!k||!body||!q||out->n)return true;*polar=false;
    ExQuery plans[EX_MAX_QUERY];size_t n=ex_queries(k,q,plans,EX_MAX_QUERY);if(!n||!NRX_IS(plans[0].t.w[0].k,"what","who","whom","which","where","when"))return true;
    ExScan scan={body,body+strlen(body),false,false};ExText x;NrxPick p={0};bool paraphrased=false;
    while(!p.conflict&&!p.failed&&ex_next(&scan,&x)){
        NrxTokens t=nrx_tokenize(x.a,x.z);if(t.overflow||t.n<2)continue;
        for(size_t j=0;j<n&&!p.conflict;j++){
            ExQuery*r=plans+j;
            for(size_t v=1;v<t.n&&!p.conflict;v++){
                char actual[80]={0};
                const char*particle=v+1<t.n&&ex_particle(t.w[v+1].k)?t.w[v+1].k:"";
                if(!nrx_lemma(k,&t,v,r->forms,actual)){
                    /* A particle resolves otherwise ambiguous morphology only
                       when one attested base/particle pair survives. */
                    const char*base=NULL;bool conflict=false;
                    for(size_t z=0;*particle&&z<sizeof phrases/sizeof*phrases;z++)
                        if(ex_eq(particle,phrases[z].particle)&&nrx_match(k,&t,v,r->forms,phrases[z].base)){
                            if(base&&!ex_eq(base,phrases[z].base)){conflict=true;break;}base=phrases[z].base;
                        }
                    if(!base||conflict)continue;
                    strcpy(actual,base);
                }
                const char*a=xp_phrase(actual,particle),*b=xp_phrase(r->verb,r->particle);
                if(!a||!b)continue;
                bool same=ex_eq(actual,r->verb)&&ex_eq(particle,r->particle);
                if(!same&&!xp_lexical(k,a,b))continue;
                ExQuery mapped=*r;strcpy(mapped.verb,actual);strcpy(mapped.particle,particle);
                ExMatch m={0};if(!ex_match(k,&mapped,&t,v,&m))continue;
                NrxSpan value={0};
                if(r->gap==EX_AGENT){
                    if(r->passive&&ex_span(r->agent)){for(size_t z=v+1;z<m.right;z++)if(nrx_eq(&t,z,"by"))value=ex_preposition(&t,z,m.right);}
                    else value=m.actor;
                }else if(r->gap==EX_OBJECT)value=m.obj;
                else if(r->gap==EX_PREP){for(size_t z=v+1;z<m.right;z++)if(ex_eq(t.w[z].k,r->prep))value=ex_preposition(&t,z,m.right);}
                else if(r->gap==EX_PLACE||r->gap==EX_TIME){
                    for(size_t z=v+1;z<m.right;z++)if(r->gap==EX_PLACE?xp_locprep(t.w[z].k):xp_timeprep(t.w[z].k)){
                        NrxSpan s=ex_preposition(&t,z,m.right);
                        if(ex_span(s)&&ex_time(&t,s)==(r->gap==EX_TIME)){
                            if(ex_span(value)){value=(NrxSpan){0};break;}value=s;
                        }
                    }
                }
                ExText proof=x;
                if(ex_span(value)&&ex_type_match(k,&t,value,r,body,&proof)){ex_add_span(&p,&t,value,proof,false);if(!same)paraphrased=true;}
            }
        }
    }
    if(!paraphrased)p.conflict=true;
    return nrx_finish(&p,out,"reading-expanded-paraphrase-v2");
}
