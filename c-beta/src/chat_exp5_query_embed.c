/* SPDX-License-Identifier: Apache-2.0 */
#include "chat_exp2_context_private.h"
#include "chat_exp_repair.h"

/* Convert a question embedded in a polite request or explicit source
 * inquiry into the same interrogative frame. No nominal, tense, negation,
 * temporal modifier, or argument is dropped from the embedded clause. */
static bool x5e_aux(const char*s){
    return ND_IS(s,"is","are","was","were","am","has","have","had","do","does","did","can","could","will","would","must","should","may","might",
        "isn't","aren't","wasn't","weren't","hasn't","haven't","hadn't","don't","doesn't","didn't","can't","couldn't","won't","wouldn't","shouldn't","mustn't");
}
static bool x5e_wh(const char*s){
    return ND_IS(s,"where","when","why","how","what","who","whom");
}
static bool x5e_block(const char*s){
    return ND_IS(s,"if","unless","whether","or","either","because","although","which","that","said","reported");
}
static char*x5e_phrase(const NDWord*w,size_t n,size_t h,size_t v,const char*aux,const char*lemma){
    ChatBuf b={0};bool ok=true;
    if(h)ok=ec2_append_span(&b,w,0,h)&&cb_add(&b," ");
    if(ok)ok=cb_add(&b,aux)&&cb_add(&b," ")&&ec2_append_span(&b,w,h,v);
    if(ok&&lemma)ok=cb_add(&b," ")&&cb_add(&b,lemma);
    if(ok&&v+1<n)ok=cb_add(&b," ")&&ec2_append_span(&b,w,v+1,n);
    if(ok)ok=cb_add(&b,"?");
    if(!ok){free(b.s);return NULL;}
    return cb_take(&b);
}
static void x5e_add(char**out,size_t*n,size_t cap,char*s,const char*q){
    if(!s)return;
    if(*n==cap||chat_equal(s,q)||!er_explicit(s)){free(s);return;}
    for(size_t j=0;j<*n;j++)if(chat_equal(out[j],s)){free(s);return;}
    out[(*n)++]=s;
}
size_t reading_exp5_query_embed(const Knowledge*k,const char*q,char**out,size_t cap){
    if(!k||!q||!out||!cap||strlen(q)>1024)return 0;
    static const char*const wraps[]={"could you tell me ","can you tell me ","would you tell me ","please tell me ","tell me ","do you know ",
        "can you explain ","could you explain ","please explain ","what does the passage say about ","what does the text say about ",
        "what does the story say about ","what does the article say about ",NULL};
    const char*s=er_skip(q);bool wrapped=false;
    for(size_t j=0;wraps[j];j++)if(er_prefix(s,wraps[j])){s=er_skip(s+strlen(wraps[j]));wrapped=true;break;}
    if(!wrapped)return 0;
    size_t z=strlen(s);while(z&&(isspace((unsigned char)s[z-1])||s[z-1]=='?'||s[z-1]=='.'))z--;
    if(!z)return 0;
    for(size_t j=0;j<z;j++)if(strchr(",;:!?()[]{}",s[j]))return 0;
    NDWord w[80];size_t n=nd_words((NDSpan){s,s+z},w,80);
    if(n<3||n==80)return 0;
    size_t h=1,count=0;
    bool polar=ND_IS(w[0].key,"if","whether");
    if(polar){h=1;}
    else if(!x5e_wh(w[0].key))return 0;
    else if(ND_IS(w[0].key,"how")&&ND_IS(w[1].key,"old","long","far","high","tall","wide","deep","heavy","often"))h=2;
    if(h>=n-1)return 0;
    for(size_t j=h;j<n;j++)if(x5e_block(w[j].key))return 0;
    if(!polar&&x5e_aux(w[h].key)){
        ChatBuf b={0};if(ec2_append_span(&b,w,0,n)&&cb_add(&b,"?"))x5e_add(out,&count,cap,cb_take(&b),q);else free(b.s);
        return count;
    }
    /* A subject WH has no inversion to perform; retain it only if the
       first finite verb is indeed immediately after the WH word. */
    if(!polar&&h==1&&ND_IS(w[0].key,"who","what")&&
        lexical_verb_known(k,w[1].key,LX_PAST|LX_THIRD)){
        ChatBuf b={0};if(ec2_append_span(&b,w,0,n)&&cb_add(&b,"?"))x5e_add(out,&count,cap,cb_take(&b),q);else free(b.s);
    }
    for(size_t v=h+1;v<n&&v-h<=10;v++){
        if(!ec_np(k,w,h,v))continue;
        if(!isupper((unsigned char)*w[h].s.a)&&!ec_det(w[h].key))continue;
        const char*aux=NULL,*lemma=NULL;LexVerb verb={0};LexVerbs verbs={0};
        if(x5e_aux(w[v].key)){aux=w[v].key;}
        else{
            if(!lexical_verbs(k,w[v].key,&verbs)||!lexical_select(&verbs,LX_PAST|LX_THIRD|LX_BASE,NULL,&verb))continue;
            if((verb.forms&LX_PAST)&&(verb.forms&(LX_THIRD|LX_BASE)))continue;
            aux=(verb.forms&LX_PAST)?"did":(verb.forms&LX_THIRD)?"does":"do";lemma=verb.lemma;
        }
        if(polar){
            /* omit whether/if, not the subject. */
            x5e_add(out,&count,cap,x5e_phrase(w+1,n-1,0,v-1,aux,lemma),q);
        }else x5e_add(out,&count,cap,x5e_phrase(w,n,h,v,aux,lemma),q);
        if(x5e_aux(w[v].key))break;
    }
    return count;
}
