/* SPDX-License-Identifier: Apache-2.0 */
#include "../src/chat_internal.h"
#include <assert.h>
bool reading_source_continuity(const Knowledge*,const char*,const ReadIndex*,const char*,Evidence*,bool*);
static int tests,errors;
static void check(const Knowledge*k,const char*b,const char*q,const char*v,bool polar){
    Evidence e={0};bool p=false;bool ok=reading_source_continuity(k,b,NULL,q,&e,&p);tests++;
    bool pass=ok&&p==polar&&((v&&e.n==1&&chat_equal(v,e.e[0].value)&&e.e[0].document&&strstr(b,e.e[0].document))||(!v&&!e.n));
    if(!pass){fprintf(stderr,"FAIL %s => <%s> [%d], want <%s> [%d]\n",q,e.n?e.e[0].value:"none",p,v?v:"none",polar);errors++;}
    evidence_free(&e);
}
int main(void){
    Knowledge k={0};assert(kb_open(&k,"data/knowledge.tsv","data/vocabulary.tsv",NULL));
    const char*trip="Mira moved to York. Then she worked there. Later she returned to Leeds.";
    check(&k,trip,"Where did Mira work?","York",false);
    check(&k,trip,"Who worked in York?","Mira",false);
    check(&k,trip,"Did Mira work in York?","一致",true);
    check(&k,trip,"Where did Mira return after Mira moved to York?","Leeds",false);
    check(&k,trip,"Where was Mira after Mira moved to York?","York",false);
    check(&k,trip,"Where was Mira after Mira returned to Leeds?","Leeds",false);
    check(&k,trip,"Where was Mira before Mira returned to Leeds?","York",false);
    check(&k,trip,"Where was Mira after Mira worked?","York",false);
    check(&k,trip,"Where was Mira at the end?","Leeds",false);
    check(&k,trip,"Where is Mira now?",NULL,false);
    const char*b="Mira bought a bicycle. Then Mira gave it to Noah. Then Noah put it in the shed. Now Noah owns the bicycle.";
    check(&k,b,"Who had the bicycle after Mira gave it to Noah?","Noah",false);
    check(&k,b,"Who owned the bicycle after Mira bought the bicycle?","Mira",false);
    check(&k,b,"Where was the bicycle after Noah put it in the shed?","the shed",false);
    check(&k,b,"What did Noah put in the shed?","a bicycle",false);
    check(&k,b,"Who put the bicycle in the shed?","Noah",false);
    check(&k,b,"Who did Mira give the bicycle to?","Noah",false);
    check(&k,b,"Did Noah put the bicycle in the shed?","一致",true);
    check(&k,b,"Who owns the bicycle now?","Noah",false);
    check(&k,b,"Who had the bicycle at the end?","Noah",false);
    check(&k,b,"Who gave the bicycle to Noah?","Mira",false);
    check(&k,b,"Who owned the bicycle after Mira gave it to Noah?",NULL,false); /* giving need not imply title transfer or retention */
    const char*sale="Mira owned a violin. Then Mira sold it to Noah. Noah owns the violin now.";
    check(&k,sale,"Who owned the violin after Mira sold it to Noah?","Noah",false);
    check(&k,sale,"Who owned the violin before Mira sold it to Noah?","Mira",false);
    check(&k,sale,"Who owns the violin now?","Noah",false);
    const char*typed="Mira lived in Arbon. Arbon is in Luma. Luma is a country.";
    check(&k,typed,"Which country did Mira live in?","Luma",false);
    check(&k,"Mira lived in Arbon. Arbon is in Luma.","Which country did Mira live in?",NULL,false);
    check(&k,"Mira lived in Arbon. Arbon is in Luma. Arbon is in Zala. Luma is a country. Zala is a country.","Which country did Mira live in?",NULL,false);
    check(&k,"Mira met Noah. Then she worked in York.","Who worked in York?",NULL,false);
    check(&k,"Mira bought a bicycle. Then she repaired it.","What did Mira repair?","a bicycle",false);
    check(&k,"Mira bought a bicycle. Then it was red.","Did Mira repair the bicycle?",NULL,false);
    check(&k,"Mira bought a bicycle. Then she might sell it to Noah.","Who had the bicycle after Mira sold it to Noah?",NULL,false);
    check(&k,"Mira bought a bicycle. Then she did not sell it to Noah.","Who had the bicycle after Mira sold it to Noah?",NULL,false);
    check(&k,"Mira bought a bicycle. Then Mira offered it to Noah.","Who had the bicycle after Mira offered it to Noah?","Mira",false);
    check(&k,"Mira moved to York. Mira moved to Leeds. Then Mira worked there.","Where was Mira at the end?",NULL,false);
    check(&k,"Mira moved to York. Then she visited Leeds.","Where was Mira at the end?","Leeds",false);
    check(&k,"Mira moved to York. Then she moved from York.","Where was Mira after Mira moved from York?",NULL,false);
    check(&k,"Mira met Noah. Then he bought a book.","What did Noah buy?",NULL,false);
    check(&k,"Mira bought a bicycle. Then she painted it.","What did Mira paint?","a bicycle",false);
    check(&k,"Mira bought a bicycle. It was red.","What color was the bicycle?","red",false);
    check(&k,"Mira bought a bicycle. It was red.","What was the bicycle's color?","red",false);
    check(&k,"Mira bought a bicycle. It was red.","What color was Mira?",NULL,false);
    check(&k,"Mira traveled to York. She was a nurse.","What was Mira's occupation?","a nurse",false);
    check(&k,"Mira traveled to York. She was a nurse.","Who was a nurse?","Mira",false);
    check(&k,"Mira bought a horse. It was called Pinto.","What was the horse's name?","Pinto",false);
    check(&k,"Mira bought a horse. It was called Pinto.","What color was the horse?",NULL,false);
    kb_close(&k);printf("%d source continuity fixtures, %d failures\n",tests,errors);return errors?1:0;
}
