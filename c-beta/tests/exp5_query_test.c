/* SPDX-License-Identifier: Apache-2.0 */
#include "../src/chat_internal.h"
#include <assert.h>
size_t reading_exp5_query_embed(const Knowledge*,const char*,char**,size_t);
bool reading_exp5_route(const Knowledge*,const char*,const ReadIndex*,const char*,Evidence*,bool*,bool);
static size_t pass,count;
static void view(const Knowledge*k,const char*q,const char*want){
    char*v[12]={0};size_t n=reading_exp5_query_embed(k,q,v,12);
    bool good=want?false:n==0;
    for(size_t j=0;j<n;j++){if(want&&chat_equal(v[j],want))good=true;free(v[j]);}
    if(!good)fprintf(stderr,"FAIL embedded %s expected %s got %zu views\n",q,want?want:"none",n);
    count++;pass+=good;
}
static void route(const Knowledge*k,const char*b,const char*q,const char*want,bool polar){
    Evidence e={0};ReadIndex i={0};bool p=false;
    bool ok=reading_exp5_route(k,b,&i,q,&e,&p,false);
    bool good=ok&&(want?(e.n>0&&p==polar&&chat_equal(e.e[0].value,want)):!e.n);
    if(!good)fprintf(stderr,"FAIL embedded route %s -> %s want %s\n",q,e.n?e.e[0].value:"none",want?want:"none");
    count++;pass+=good;evidence_free(&e);
}
int main(void){
    MdChatConfig cfg={"data/knowledge.tsv","data/vocabulary.tsv",NULL,false,NULL,MD_WEB_AUTO};
    MdChat*c=md_chat_open(&cfg);assert(c);const Knowledge*k=&c->knowledge;
    view(k,"Could you tell me where Mira was born?","where was Mira born?");
    view(k,"Please tell me when Mira traveled to Paris?","when did Mira travel to Paris?");
    view(k,"Do you know whether Mira bought the lamp?","did Mira buy the lamp?");
    view(k,"Could you explain why the lamp was broken?","why was the lamp broken?");
    view(k,"What does the passage say about how old Taro was?","how old was Taro?");
    view(k,"Can you tell me who opened the gate?","who opened the gate?");
    view(k,"Tell me where did Mira travel?","where did Mira travel?");
    view(k,"Where Mira lived?",NULL);
    view(k,"Tell me whether she bought the lamp?",NULL);
    view(k,"Tell me where Mira was born, or Taro lived?",NULL);
    view(k,"Tell me where Mira might work if it rained?",NULL);
    route(k,"Mira was born in Paris.","Could you tell me where Mira was born?","Paris",false);
    route(k,"Mira bought the lamp.","Do you know whether Mira bought the lamp?","一致",true);
    route(k,"Mira bought the lamp.","Do you know whether Mira bought the vase?",NULL,false);
    route(k,"Mira bought the lamp. Taro bought the vase.","Can you tell me what Taro bought?","the vase",false);
    md_chat_close(c);printf("exp5 embedded requests %zu/%zu\n",pass,count);return pass==count?0:1;
}
