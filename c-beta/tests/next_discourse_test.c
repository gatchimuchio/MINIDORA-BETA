/* SPDX-License-Identifier: Apache-2.0 */
#include "../src/chat_internal.h"
#include <assert.h>
bool reading_next_discourse_followup(const Knowledge*,const char*,const ReadIndex*,const char*,Evidence*,bool*);
bool reading_next_discourse_anchor(const Knowledge*,const char*,const ReadIndex*,const char*,Evidence*,bool*);
bool reading_next_discourse_projection(const Knowledge*,const char*,const ReadIndex*,const char*,Evidence*,bool*);
typedef bool (*Provider)(const Knowledge*,const char*,const ReadIndex*,const char*,Evidence*,bool*);
static size_t count,errors;
static bool proof_source(const char*b,const char*d){
    if(!d||!*d)return false;
    if(strstr(b,d))return true;
    const char*p=d;
    while(*p){
        const char*z=strchr(p,'\n');if(!z)z=p+strlen(p);
        char*t=chat_slice(p,(size_t)(z-p));if(!t)return false;
        bool found=*t&&strstr(b,t);free(t);if(!found)return false;
        p=*z?z+1:z;
    }
    return true;
}
static void run(const Knowledge*k,Provider f,const char*b,const ReadIndex*idx,const char*q,const char*v,bool polar){
    Evidence e={0};bool p=false;bool ok=f(k,b,idx,q,&e,&p);
    bool pass=ok&&p==polar&&(!v?!e.n:e.n==1&&chat_equal(v,e.e[0].value)&&proof_source(b,e.e[0].document));
    count++;
    printf("%s %zu <%s> => <%s>, expected <%s> (%d/%d)\n",pass?"OK":"FAIL",count,q,e.n?e.e[0].value:"",v?v:"",p,polar);
    if(!pass)errors++;
    evidence_free(&e);
}
typedef struct {const char*b,*q,*v;bool p;} Case;
int main(void){
    Knowledge k={0};assert(kb_open(&k,"data/knowledge.tsv","data/vocabulary.tsv",NULL));
    const char*body="Marin bought a silver kettle. Neri purchased a copper lamp.\n\nMarin bought a red scarf. Neri purchased a green coat.\n\nMarin bought a black umbrella. Neri purchased a white hat.";
    const Case anchored[]={
        {body,"In the first paragraph, what did Marin buy?","silver kettle",false},
        {body,"In the second paragraph, what did Marin buy?","red scarf",false},
        {body,"In paragraph 3, what did Marin buy?","black umbrella",false},
        {body,"In the last paragraph, what did Neri buy?","white hat",false},
        {body,"What did Neri buy in the second paragraph?","green coat",false},
        {body,"According to the penultimate paragraph, what did Neri purchase?","green coat",false},
        {body,"In the first sentence, what did Marin buy?","silver kettle",false},
        {body,"In sentence 4, what did Neri purchase?","green coat",false},
        {body,"In the last sentence, what did Neri purchase?","white hat",false},
        {body,"Within paragraph 1, what did Neri purchase?","copper lamp",false},
        {body,"In the 3rd paragraph, what did Marin buy?","black umbrella",false},
        {body,"From the second sentence of the passage, what did Neri buy?","copper lamp",false},
        {body,"What did Marin buy in the last sentence?",NULL,false},
        {body,"What did Nora buy in the second paragraph?",NULL,false},
        {body,"In the fourth paragraph, what did Marin buy?",NULL,false},
        {body,"In paragraph 0, what did Marin buy?",NULL,false},
        {body,"In the second paragraph, what did she buy?",NULL,false},
        {body,"In the second paragraph, what did Marin buy in 1999?",NULL,false},
        {"Marin bought a silver kettle.\n\nMarin bought a red scarf.","In the first paragraph, did Marin buy a silver kettle?","一致",true},
        {"Marin bought a silver kettle.\n\nMarin bought a red scarf.","In the second paragraph, did Marin buy a silver kettle?",NULL,false},
        {"# Tools\nMarin bought a chisel.\n# Fabrics\nMarin bought a scarf.","In the section titled Tools, what did Marin buy?","chisel",false},
        {"# Tools\nMarin bought a chisel.\n# Fabrics\nMarin bought a scarf.","In the section headed Fabrics, what did Marin buy?","scarf",false},
        {"# Tools\nMarin bought a chisel.\n## Material\nNeri bought a wrench.\n# Fabrics\nMarin bought a scarf.","In the section titled Tools, what did Neri buy?","wrench",false},
        {"# Tools\nMarin bought a chisel.\n# Tools\nMarin bought a scarf.","In the section titled Tools, what did Marin buy?",NULL,false},
        {"Section 1: Tools\nMarin bought a chisel.\nSection 2: Fabrics\nMarin bought a scarf.","In the section titled Fabrics, what did Marin buy?","scarf",false},
        {"Materials:\nNeri bought a hammer.\nClothes:\nNeri bought a scarf.","In the section called Materials, what did Neri buy?","hammer",false},
        {"Marin bought a hammer.\nNeri bought a scarf.","In line 2, what did Neri buy?","scarf",false},
        {"Dr. Marin bought a hammer. Neri bought a scarf.","In the second sentence, what did Neri buy?","scarf",false},
        {"Marin bought a hammer. Neri bought a scarf.","In the second sentence, what did Marin buy?",NULL,false},
        {"Marin bought a hammer.\n\nNeri bought a scarf.","In the second section, what did Neri buy?",NULL,false}
    };
    for(size_t j=0;j<sizeof anchored/sizeof *anchored;j++)run(&k,reading_next_discourse_anchor,anchored[j].b,NULL,anchored[j].q,anchored[j].v,anchored[j].p);
    const Case projected[]={
        {"A dolmen means a stone burial chamber.","What does a dolmen mean?","a stone burial chamber",false},
        {"The word \"tarn\" means a small mountain lake.","What does the word 'tarn' mean?","a small mountain lake",false},
        {"A vial is defined as a small container.","What is the meaning of a vial?","a small container",false},
        {"The term amber refers to fossilized resin.","What does amber refer to?","fossilized resin",false},
        {"The expression blue hour denotes the twilight period.","What does the expression blue hour denote?","the twilight period",false},
        {"LRT stands for light rail transit.","What does LRT stand for?","light rail transit",false},
        {"The abbreviation PCT is short for project completion time.","What does the abbreviation PCT stand for?","project completion time",false},
        {"By spindle, we mean a rotating shaft.","What is meant by spindle?","a rotating shaft",false},
        {"The word spindle means rotating shaft. The word loom means weaving machine.","What does loom mean?","weaving machine",false},
        {"The term ring means a circle. The term ring means a sound.","What does ring mean?",NULL,false},
        {"The term ring might mean a circle.","What does ring mean?",NULL,false},
        {"The term ring does not mean a circle.","What does ring mean?",NULL,false},
        {"The term ring means a circle.","What does sling mean?",NULL,false},
        {"Marin and Neri repaired the bridge. The former was a carpenter.","Who does the former refer to?","Marin",false},
        {"Marin and Neri repaired the bridge. The latter was a mason.","Who does the latter refer to?","Neri",false},
        {"The colors were crimson and ivory. The former was preferred.","What does the former refer to?","crimson",false},
        {"The colors were crimson and ivory. The latter was preferred.","What does the latter refer to?","ivory",false},
        {"The options were a kettle and a teapot. The latter was chosen.","What is referred to by the latter?","a teapot",false},
        {"Mara and Jules competed. The latter won.","Who does the latter refer to?","Jules",false},
        {"Mara and Jules competed. The former won.","Who does the former refer to in the sentence 'The former won'?","Mara",false},
        {"Mara and Jules competed. The latter won. Kai and Tesa competed. The latter won.","Who does the latter refer to?",NULL,false},
        {"Mara and Jules competed. The latter won. Kai and Tesa competed. The latter was injured.","Who does the latter refer to in the sentence 'The latter won'?","Jules",false},
        {"Mara, Jules and Kai competed. The latter won.","Who does the latter refer to?",NULL,false},
        {"Mara and Jules competed. The former president spoke.","Who does the former refer to?",NULL,false},
        {"Mara and Jules competed. He smiled. The latter won.","Who does the latter refer to?",NULL,false},
        {"Either Mara or Jules competed. The latter won.","Who does the latter refer to?",NULL,false},
        {"The term mallet means a hammer.","What does mallet mean in the sentence 'The term spindle means a shaft'?",NULL,false},
        {"The term mallet means a hammer.","What does mallet mean in the passage?","a hammer",false},
        {"The term spindle means a rotating shaft.","What does spindle mean in the sentence 'The term spindle means a rotating shaft'?","a rotating shaft",false},
        {"The former was a carpenter.","Who does the former refer to?",NULL,false}
    };
    for(size_t j=0;j<sizeof projected/sizeof *projected;j++)run(&k,reading_next_discourse_projection,projected[j].b,NULL,projected[j].q,projected[j].v,projected[j].p);
    const char*other="Marin bought a copper kettle. Marin purchased a silver lamp. Neri bought a red scarf.";
    ReadIndex idx={0};idx.accepted.complete=true;
    idx.recent_question=chat_dup("What did Marin buy?");
    idx.recent_answer=chat_dup("copper kettle");
    assert(result_add_source_answer(&idx.accepted,idx.recent_question,idx.recent_answer,"fixture","Marin bought a copper kettle."));
    run(&k,reading_next_discourse_followup,other,&idx,"What else?","silver lamp",false);
    run(&k,reading_next_discourse_followup,other,&idx,"And what else?","silver lamp",false);
    run(&k,reading_next_discourse_followup,other,&idx,"Anything else?","silver lamp",false);
    run(&k,reading_next_discourse_followup,other,&idx,"What else did Marin buy?","silver lamp",false);
    run(&k,reading_next_discourse_followup,other,&idx,"Who else?",NULL,false);
    run(&k,reading_next_discourse_followup,other,&idx,"What else did Neri buy?",NULL,false);
    run(&k,reading_next_discourse_followup,"Marin bought a copper kettle.",&idx,"What else?",NULL,false);
    run(&k,reading_next_discourse_followup,"Marin bought a copper kettle. Marin planned to purchase a silver lamp.",&idx,"What else?",NULL,false);
    run(&k,reading_next_discourse_followup,"Marin bought a copper kettle. Marin purchased a silver lamp. Marin bought a red scarf.",&idx,"What else?",NULL,false);
    run(&k,reading_next_discourse_followup,"Marin bought a copper kettle. Marin purchased a copper kettle.",&idx,"What else?",NULL,false);
    run(&k,reading_next_discourse_followup,"Neri bought a silver lamp.",&idx,"What else?",NULL,false);
    run(&k,reading_next_discourse_followup,other,NULL,"What else?",NULL,false);
    idx.accepted.complete=false;
    run(&k,reading_next_discourse_followup,other,&idx,"What else?",NULL,false);
    idx.accepted.complete=true;
    reading_index_free(&idx);
    idx.accepted.complete=true;
    idx.recent_question=chat_dup("Who was the winner?");
    idx.recent_answer=chat_dup("Mara");
    assert(result_add_source_answer(&idx.accepted,idx.recent_question,idx.recent_answer,"fixture","Mara was the winner."));
    run(&k,reading_next_discourse_followup,"Mara was the winner.",&idx,"Was it Mara?","一致",true);
    run(&k,reading_next_discourse_followup,"Mara was the winner.",&idx,"Was it Jules?",NULL,false);
    run(&k,reading_next_discourse_followup,"Mara was the winner.",&idx,"Is it Mara?",NULL,false);
    reading_index_free(&idx);
    kb_close(&k);printf("%zu/%zu next discourse fixtures passed\n",count-errors,count);
    return errors?1:0;
}
