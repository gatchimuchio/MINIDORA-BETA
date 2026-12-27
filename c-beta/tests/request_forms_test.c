/* SPDX-License-Identifier: Apache-2.0 */
#include "../src/chat_internal.h"
#include <assert.h>
bool reading_request_form(const char*);
size_t reading_request_projections(const Knowledge*,const char*,char**,size_t);
static int fails;
static void check(const Knowledge*k,const char*q,const char*want,bool recognized){
    char*a[12]={0};size_t n=reading_request_projections(k,q,a,12);bool found=false;
    for(size_t j=0;j<n;j++){if(want&&chat_equal(a[j],want))found=true;free(a[j]);}
    if((want?!found:n!=0)||reading_request_form(q)!=recognized){fprintf(stderr,"request form: %s wanted %s\n",q,want?want:"none");fails++;}
}
int main(void){Knowledge k={0};assert(kb_open(&k,"data/knowledge.tsv","data/vocabulary.tsv",NULL));
    check(&k,"True or false: Mira was tired","was Mira tired?",true);
    check(&k,"Yes or no: the bridge is closed","is the bridge closed?",true);
    check(&k,"Is it true that Mara can swim?","can Mara swim?",true);
    check(&k,"Mina was tired, right?","was Mina tired?",false);
    check(&k,"True or false: Ada repaired the lock","Did Ada repair the lock?",true);
    check(&k,"Name the captain","What is the captain?",true);
    check(&k,"Identify the speaker","What is the speaker?",true);
    check(&k,"Give the name of the village","What is the name of the village?",true);
    check(&k,"Tell me the age of Mira","What is the age of Mira?",true);
    check(&k,"Please tell me the location of the clinic","What is the location of the clinic?",true);
    check(&k,"And then","What happened next?",true);
    check(&k,"Write a poem",NULL,false);
    check(&k,"What did Ada repair?",NULL,false);
    check(&k,"True or false: if he left",NULL,true);
    kb_close(&k);if(fails)return 1;puts("request forms 14 fixtures passed");return 0;}
