/* SPDX-License-Identifier: Apache-2.0 */
#include "../src/chat_internal.h"
#include <assert.h>
size_t reading_discourse_reformulations(const Knowledge*,const char*,const ReadIndex*,const char*,char**,size_t);
static int tests,failures;
static void check(const Knowledge*k,const char*body,const char*old,const char*ans,const char*q,const char*want){
    ReadIndex idx={0};idx.recent_question=(char*)old;idx.recent_answer=(char*)ans;
    char*out[16];size_t n=reading_discourse_reformulations(k,body,&idx,q,out,16);bool found=false;
    tests++;
    for(size_t i=0;i<n;i++)if(want&&chat_equal(out[i],want))found=true;
    if((want&&!found)||(!want&&n)){
        fprintf(stderr,"FAIL %s / %s -> %s, got",old?old:"-",q,want?want:"none");
        for(size_t i=0;i<n;i++)fprintf(stderr," <%s>",out[i]);
        fputc('\n',stderr);failures++;
    }
    for(size_t i=0;i<n;i++)free(out[i]);
}
static void no_candidate(const Knowledge*k,const char*body,const char*old,const char*ans,const char*q,const char*forbidden){
    ReadIndex idx={0};idx.recent_question=(char*)old;idx.recent_answer=(char*)ans;
    char*out[16];size_t n=reading_discourse_reformulations(k,body,&idx,q,out,16);
    tests++;
    for(size_t i=0;i<n;i++){
        if(chat_equal(out[i],forbidden)){fprintf(stderr,"FAIL incompatible referent: %s -> %s\n",q,out[i]);failures++;}
        free(out[i]);
    }
}
int main(void){
    Knowledge k={0};assert(kb_open(&k,"data/knowledge.tsv","data/vocabulary.tsv",NULL));
    const char *b="Nora bought a basket. Mira bought a book. The basket was red. The basket was heavier than the box. Mira was hungry. Nora was hungry. Nora visited Leeds.";
    check(&k,b,"What did Nora buy?","a basket","Mira?","What did Mira buy?");
    check(&k,b,"What did Nora buy?","a basket","What about Mira?","What did Mira buy?");
    check(&k,b,"What did Nora buy?","a basket","And Mira?","What did Mira buy?");
    check(&k,b,"What did Nora buy?","a basket","What color?","What was a basket's color?");
    check(&k,b,"What did Nora buy?","a basket","How big?","How big was a basket?");
    check(&k,b,"What did Nora buy?","a basket","Height?","How tall was a basket?");
    check(&k,b,"What did Nora buy?","a basket","Did Mira?","did Mira buy a basket?");
    check(&k,b,"What did Nora buy?","a basket","Mira did?","did Mira buy a basket?");
    check(&k,b,"Was Nora hungry?","Yes","Was Mira?","was Mira hungry?");
    check(&k,b,"Was Nora hungry?","Yes","Mira was?","was Mira hungry?");
    check(&k,b,"Did Nora visit Leeds?","Yes","And Mira?","did Mira visit Leeds?");
    check(&k,b,"What did Nora buy?","a basket","Was it red?","Was a basket red?");
    check(&k,b,"What did Nora buy?","a basket","Heavier than the box?","Was a basket heavier than the box?");
    check(&k,b,"What did Nora buy?","a basket","Was it heavier than the box?","Was a basket heavier than the box?");
    check(&k,b,"Where did Nora go?",NULL,"Did she purchase an item?","Did Nora purchase an item?");
    check(&k,b,"What did Nora buy?","a basket","And then?","What happened after Nora bought a basket?");
    check(&k,b,"Did Nora visit Leeds?","Yes","Before that?","What happened before Nora visited Leeds?");
    check(&k,b,"Did Nora visit Leeds?","No","After that?",NULL);
    check(&k,b,"Did Nora visit Leeds?",NULL,"After that?",NULL);
    check(&k,b,"What did Nora buy?",NULL,"Did Mira?",NULL);
    check(&k,b,"What did Nora buy?","a basket","Did Zeus?",NULL);
    check(&k,b,"What did Nora not buy?","a basket","Did Mira?",NULL);
    check(&k,b,"What did Nora buy?","a basket","Where is the box?",NULL);
    check(&k,b,"What did Nora discuss with Owen?",NULL,"Where did she work?",NULL);
    check(&k,b,"What did Nora tell the nurse?",NULL,"Where did she work?",NULL);
    check(&k,b,"What did Nora buy for Mira?","a basket","Did Mira?",NULL);
    check(&k,b,"What did Nora buy for Mira?","a basket","After that?",NULL);
    check(&k,b,"What did Nora buy?","a basket","Is heavier than the box?","is a basket heavier than the box?");
    check(&k,b,"What did Nora buy?","a basket","More expensive than the box?","Was a basket more expensive than the box?");
    check(&k,b,"What did Nora buy?","a basket","As tall as the box?","Was a basket as tall as the box?");
    check(&k,b,"What did Nora buy?","a basket","Isn't heavier than the box?","isn't a basket heavier than the box?");
    check(&k,b,NULL,NULL,"What color?",NULL);
    const char*animals="Ada found a terrier. The terrier was brown. Ada had a job. Ada was the leader.";
    check(&k,animals,"What did Ada find?","a terrier","What kind of animal?","What kind of animal was a terrier?");
    check(&k,animals,"Who was the leader?","Ada","Her occupation?","What was Ada's occupation?");
    check(&k,animals,"What did Ada find?","a terrier","Its type?","What was a terrier's type?");
    const char*typed="Mira bought a bicycle. The bicycle was red. Mira hired a nurse. The nurse was tall. Mira rescued a dog. The dog was white.";
    check(&k,typed,"What did Mira buy?","bicycle","What color was she?","What color was Mira?");
    no_candidate(&k,typed,"What did Mira buy?","bicycle","What color was she?","What color was bicycle?");
    no_candidate(&k,typed,"What did Mira buy?","bicycle","Her color?","What was bicycle's color?");
    no_candidate(&k,typed,"What did Mira buy?","bicycle","Did she?","did bicycle buy bicycle?");
    no_candidate(&k,typed,"What did Mira buy?","bicycle","Was she taller than the bicycle?","was bicycle taller than the bicycle?");
    check(&k,typed,"What did Mira buy?","bicycle","Was it red?","Was bicycle red?");
    check(&k,typed,"Who did Mira hire?","a nurse","Was she tall?","Was a nurse tall?");
    check(&k,typed,"Who did Mira hire?","a nurse","Was it tall?",NULL);
    ReadIndex idx={0};idx.recent_question="What did Nora buy?";idx.accepted.complete=true;
    assert(result_add_source_answer(&idx.accepted,idx.recent_question,"a basket","fixture","Nora bought a basket."));
    char*out[2];size_t n=reading_discourse_reformulations(&k,b,&idx,"Did Mira?",out,2);
    tests++;assert(n>0);for(size_t i=0;i<n;i++)free(out[i]);
    assert(result_add_source_answer(&idx.accepted,idx.recent_question,"a book","fixture","Mira bought a book."));
    n=reading_discourse_reformulations(&k,b,&idx,"Did Mira?",out,2);
    tests++;assert(n==0);result_free(&idx.accepted);
    kb_close(&k);
    printf("%d discourse reformulation fixtures, %d failed\n",tests,failures);
    return failures?1:0;
}
