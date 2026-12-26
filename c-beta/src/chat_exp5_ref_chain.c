/* SPDX-License-Identifier: Apache-2.0 */
#include "chat_exp5_ref_private.h"

/* Subject and object pronouns may refer to distinct previous source
 * entities. Build a short discourse mention lattice with typed slots.
 * Unsupported clauses are barriers, not sources of silent guesses. */
typedef struct {R5Mentions m;NDSpan sentence;} R5Group;
static bool r5c_possessive(const NDWord*w,size_t n,size_t j){
    if(ND_IS(w[j].key,"his","its","their","hers","theirs"))return true;
    if(strcmp(w[j].key,"her")||j+1>=n)return false;
    return !ec_prep(w[j+1].key)&&!ec_join(w[j+1].key)&&!ec_aux(w[j+1].key)&&!ec_det(w[j+1].key)&&!ec_ref(w[j+1].key)&&!ec_adverb(w[j+1].key);
}
static void r5c_push(R5Group*g,size_t*count,R5Group group){
    if(*count==R5_WINDOW){memmove(g,g+1,(R5_WINDOW-1)*sizeof*g);(*count)--;}
    g[(*count)++]=group;
}
static bool r5c_union(const R5Group*g,size_t count,R5Mentions*m){
    for(size_t j=0;j<count;j++){
        if(g[j].m.ambiguous)return false;
        for(size_t l=0;l<g[j].m.n;l++)if(!r5_add(m,g[j].m.e[l]))return false;
    }
    return !m->ambiguous;
}
bool reading_exp5_ref_chain(const Knowledge*k,const char*b,const ReadIndex*i,const char*q,Evidence*out,bool*p){
    if(!r5_valid(k,b,i,q,out,p))return true;
    *p=false;
    if(!chat_ascii_word_match(b,"he")&&!chat_ascii_word_match(b,"she")&&!chat_ascii_word_match(b,"it")&&!chat_ascii_word_match(b,"they")&&!chat_ascii_word_match(b,"him")&&!chat_ascii_word_match(b,"her")&&!chat_ascii_word_match(b,"them"))return true;
    R5Group window[R5_WINDOW]={0};size_t count=0;
    ErPick pick={0};const char*cur=b,*end=b+strlen(b);NDSpan s={0},prev={0};bool ok=true;
    while(ok&&!pick.conflict&&nd_next_sentence(&cur,end,&s)){
        if(prev.a&&!r5_same_paragraph(prev,s))count=0;
        prev=s;
        NDWord w[R5_WORDS];size_t n=nd_words(s,w,R5_WORDS);R5Frame f={0};
        if(!r5_frame(k,s,w,n,&f)){count=0;continue;}
        size_t subject=f.ref?f.a:n,arg=n;
        bool unsupported=false;
        for(size_t j=f.a;j<n;j++){
            unsigned ref=ec_ref(w[j].key);if(!ref)continue;
            if(ref>=5||r5c_possessive(w,n,j)||ND_IS(w[j].key,"himself","herself","itself","themselves")){unsupported=true;break;}
            if(j==subject)continue;
            if(arg!=n||j<=f.v){unsupported=true;break;}
            arg=j;
        }
        R5Group group={.sentence=s};
        if(unsupported){count=0;continue;}
        if(subject==n&&arg==n){
            if(!r5_scan(k,s,&group.m)){count=0;continue;}
            r5c_push(window,&count,group);continue;
        }
        R5Mentions mentions={0};
        if(!count||!r5c_union(window,count,&mentions)){count=0;continue;}
        R5Entity actor=f.ref?r5_unique(&mentions,f.ref,(NDSpan){0}):r5_entity(k,f.actor,s);
        if(!actor.valid){count=0;continue;}
        R5Entity object={0};
        if(arg<n){
            object=r5_unique(&mentions,ec_ref(w[arg].key),actor.name);
            if(!object.valid){count=0;continue;}
        }
        ChatBuf synthetic={0};const char*at=s.a,*proof=s.a;
        if(subject<n){
            if(actor.proof.a<proof)proof=actor.proof.a;
            ok=cb_addn(&synthetic,at,(size_t)(w[subject].s.a-at))&&ec_add_name(&synthetic,actor.name);
            at=w[subject].s.z;
        }
        if(ok&&arg<n){
            if(object.proof.a<proof)proof=object.proof.a;
            ok=cb_addn(&synthetic,at,(size_t)(w[arg].s.a-at))&&ec_add_name(&synthetic,object.name);
            at=w[arg].s.z;
        }
        if(ok)ok=cb_addn(&synthetic,at,(size_t)(s.z-at))&&r5_project(k,b,q,synthetic.s,(NDSpan){proof,s.z},&pick,"exp5-source-reference-chain-v1");
        free(synthetic.s);
        if(!r5_scan_bound(k,s,&group.m,f.ref?actor:(R5Entity){0},arg<n?w[arg].s:(NDSpan){0},object)){count=0;continue;}
        r5c_push(window,&count,group);
    }
    return er_finish(&pick,out,p,ok);
}
