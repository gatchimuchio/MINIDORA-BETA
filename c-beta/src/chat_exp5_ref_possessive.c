/* SPDX-License-Identifier: Apache-2.0 */
#include "chat_exp5_ref_private.h"

/* A possessive determiner binds the owner coordinate, not the subject or
 * the possessed object. In-source explicit gender/type constraints and
 * the previous clause's complete participant set determine the binding. */
static bool r5p_marker(const NDWord*w,size_t n,size_t j){
    if(ND_IS(w[j].key,"his","its","their"))return true;
    return j+1<n&&!strcmp(w[j].key,"her")&&!ec_prep(w[j+1].key)&&!ec_join(w[j+1].key)&&!ec_aux(w[j+1].key)&&!ec_det(w[j+1].key)&&!ec_ref(w[j+1].key)&&!ec_adverb(w[j+1].key);
}
static bool r5p_question_owner(const NDWord*w,size_t n){
    for(size_t j=0;j<n;j++){
        size_t l=strlen(w[j].key);
        if(l>2&&w[j].key[l-2]=='\''&&w[j].key[l-1]=='s')return true;
        if(l>1&&w[j].key[l-1]=='\'')return true;
        if(!strcmp(w[j].key,"whose"))return true;
    }
    return false;
}
bool reading_exp5_ref_possessive(const Knowledge*k,const char*b,const ReadIndex*i,const char*q,Evidence*out,bool*p){
    if(!r5_valid(k,b,i,q,out,p))return true;
    *p=false;
    NDWord qw[R5_WORDS];size_t nq=nd_words(nd_question(nd_text(q)),qw,R5_WORDS);
    /* Non-possessive questions are handled by the ordinary clause
       operators. Ownership questions need an explicit owner dimension. */
    if(!r5p_question_owner(qw,nq))return true;
    if(!chat_ascii_word_match(b,"his")&&!chat_ascii_word_match(b,"her")&&!chat_ascii_word_match(b,"its")&&!chat_ascii_word_match(b,"their"))return true;
    const char*cur=b,*end=b+strlen(b);NDSpan s={0},hist[R5_WINDOW]={0};size_t hn=0;ErPick pick={0};bool ok=true;
    while(ok&&!pick.conflict&&nd_next_sentence(&cur,end,&s)){
        if(hn&&!r5_same_paragraph(hist[hn-1],s))hn=0;
        NDWord w[R5_WORDS];size_t n=nd_words(s,w,R5_WORDS),mark=n;
        bool ambiguous=false;unsigned pronouns=0;
        for(size_t j=0;j<n;j++)if(ec_ref(w[j].key)){
            if(r5p_marker(w,n,j)){
                if(mark!=n){ambiguous=true;break;}mark=j;
            }else if(ec2_gender_ref(w[j].key)&&j==0)pronouns++;
            else{ambiguous=true;break;}
        }
        if(!ambiguous&&hn&&mark<n&&mark+1<n&&r5_assertive(s)&&!ec_ref(w[mark+1].key)){
            R5Mentions m={0};bool complete=true;
            for(size_t j=0;j<hn;j++)if(!r5_scan(k,hist[j],&m)){complete=false;break;}
            R5Entity e=complete?r5_unique(&m,ec_ref(w[mark].key),(NDSpan){0}):(R5Entity){0};
            if(e.valid){
                ChatBuf synthetic={0};const char*at=s.a;
                if(pronouns){
                    /* "He ... his ..." may refer to the same owner;
                       differing families require separately typed actors. */
                    R5Entity actor=r5_unique(&m,ec_ref(w[0].key),(NDSpan){0});
                    if(!actor.valid){r5_window_push(hist,&hn,s);continue;}
                    const char*begin=actor.proof.a<e.proof.a?actor.proof.a:e.proof.a;
                    ok=ec_add_name(&synthetic,actor.name);
                    at=w[0].s.z;
                    if(ok)ok=cb_addn(&synthetic,at,(size_t)(w[mark].s.a-at))&&ec_add_name(&synthetic,e.name)&&cb_add(&synthetic,"'s")&&cb_addn(&synthetic,w[mark].s.z,(size_t)(s.z-w[mark].s.z))&&r5_project(k,b,q,synthetic.s,(NDSpan){begin,s.z},&pick,"exp5-source-possessive-v1");
                }else{
                    ok=r5_substitute(&synthetic,s,w[mark].s,e.name,true)&&r5_project(k,b,q,synthetic.s,(NDSpan){e.proof.a,s.z},&pick,"exp5-source-possessive-v1");
                }
                free(synthetic.s);
            }
        }
        /* A sentence with opaque participants cannot lie in the next
           antecedent window. A new explicit clause may reset it. */
        R5Mentions test={0};
        if(!r5_scan(k,s,&test))hn=0;
        else r5_window_push(hist,&hn,s);
    }
    return er_finish(&pick,out,p,ok);
}
