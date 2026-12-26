/* SPDX-License-Identifier: Apache-2.0 */
#include "../src/chat_exp4_source_private.h"
#include "../src/chat_hds_meaning.h"
#include <assert.h>
/* Independent authored documents, not benchmark input. Check the
 * proposition's role, tense, scope and original source location. */
typedef struct{
    const char*b,*predicate,*subject,*object;HmTime tense;
    unsigned aspect;bool derived,exists;
} F;
static const F frames[]={
 {"Mira walked to the station, purchased a ticket, and boarded a train. She met Nora.","purchase","Mira","a ticket",HM_PAST,0,0,1},
 {"Mira walked to the station, purchased a ticket, and boarded a train. She met Nora.","board","Mira","a train",HM_PAST,0,0,1},
 {"Mira walked to the station, purchased a ticket, and boarded a train. She met Nora.","meet","Mira","Nora",HM_PAST,0,1,1},
 {"The mechanic inspected the valve, cleaned the filter, and replaced the belt. The machine ran smoothly.","clean","The mechanic","the filter",HM_PAST,0,0,1},
 {"The mechanic inspected the valve, cleaned the filter, and replaced the belt. The machine ran smoothly.","replace","The mechanic","the belt",HM_PAST,0,0,1},
 {"Mira has checked the seals and packed the tools.","check","Mira","the seals",HM_PRESENT,HM_PERFECT,0,1},
 {"Mira has checked the seals and packed the tools.","pack","Mira","the tools",HM_PRESENT,HM_PERFECT,0,1},
 {"Mira was washing the floor and cleaning the windows.","wash","Mira","the floor",HM_PAST,HM_PROGRESS,0,1},
 {"Mira was washing the floor and cleaning the windows.","clean","Mira","the windows",HM_PAST,HM_PROGRESS,0,1},
 {"Mira opened the gate and then left.","leave","Mira",NULL,HM_PAST,0,0,1},
 {"Mira filled the tank, and Lani closed the lid and opened the gate.","close","Lani","the lid",HM_PAST,0,0,1},
 {"Mira filled the tank, and Lani closed the lid and opened the gate.","open","Lani","the gate",HM_PAST,0,0,1},
 {"Mira found a copper key, and she opened the gate with it.","open","Mira","the gate",HM_PAST,0,1,1},
 {"Mira bought a copper key and polished it.","polish","Mira","a copper key",HM_PAST,0,1,1},
 {"Having repaired the lamp, Mira checked the switch.","repair","Mira","the lamp",HM_PAST,HM_PERFECT,0,1},
 {"After repairing the lamp, Mira checked the switch.","repair","Mira","the lamp",HM_PAST,0,0,1},
 {"While carrying the lamp, Mira opened the door.","carry","Mira","the lamp",HM_PAST,HM_PROGRESS,0,1},
 {"Mira walked into the room, carrying a bag.","carry","Mira","a bag",HM_PAST,HM_PROGRESS,0,1},
 {"Mira, carrying a bag, opened the gate.","carry","Mira","a bag",HM_PAST,HM_PROGRESS,0,1},
 {"The girl carrying the basket stood outside.","carry","The girl","the basket",HM_PAST,HM_PROGRESS,0,1},
 {"Mira filled the tank, and Lani closed the lid and opened the gate.","open","Mira","the gate",HM_PAST,0,0,0},
 {"Mira bought apples and pears.","pear","Mira",NULL,HM_PAST,0,0,0},
 {"Mira might buy a lamp and repair a radio.","repair","Mira","a radio",HM_PAST,0,0,0},
 {"Mira met Lani, carrying a bag.","carry","Mira","a bag",HM_PAST,HM_PROGRESS,0,0},
 {"Mira walked with Lani, carrying a bag.","carry","Lani","a bag",HM_PAST,HM_PROGRESS,0,0},
 {"Before leaving the house, Mira checked the switch.","leave","Mira","the house",HM_PAST,0,0,0},
 {"Mira met Lani and she opened the gate.","open","Mira","the gate",HM_PAST,0,1,0},
 {"Mira walked to the station, purchased a ticket, and boarded a train.\n\nShe met Nora.","meet","Mira","Nora",HM_PAST,0,1,0}
};
typedef struct{const char*b,*q,*value,*proof;} P;
static const P public_cases[]={
 {"A storm had passed earlier. Mira walked to the station, purchased a ticket, and boarded a train. The conductor waited in the corridor.","What did Mira purchase?","ticket","purchased a ticket"},
 {"The mechanic inspected the valve, cleaned the filter, and replaced the belt. The machine ran smoothly.","What did the mechanic replace?","belt","replaced the belt"},
 {"A crate was in the corner. Mira has checked the seals and packed the tools. The shipment is ready.","What has Mira packed?","the tools","packed the tools"},
 {"Mira was washing the floor and cleaning the windows. A bicycle stood beside the garage.","What was Mira cleaning?","the windows","cleaning the windows"},
 {"Mira opened the gate and then left. The street was quiet.","Who left?","Mira","Mira opened the gate and then left"},
 {"Mira filled the tank, and Lani closed the lid and opened the gate. A bird flew across the garden.","Who opened the gate?","Lani","Lani closed the lid and opened the gate"},
 {"Having repaired the lamp, Mira checked the switch. The room was dark.","What had Mira repaired?","the lamp","Having repaired the lamp"},
 {"After repairing the lamp, Mira checked the switch. The room was dark.","What did Mira repair?","the lamp","After repairing the lamp"},
 {"While carrying the lamp, Mira opened the door. The cat ran away.","What was Mira carrying?","the lamp","While carrying the lamp"},
 {"Mira walked into the room, carrying a bag. The corridor was bright.","What was Mira carrying?","a bag","carrying a bag"},
 {"Mira, carrying a bag, opened the gate. The garden was quiet.","What was Mira carrying?","bag","carrying a bag"},
 {"Mira, hired by Nora, worked at the office. The office closed early.","Who hired Mira?","Nora","hired by Nora"},
 {"The valve repaired by Jonah was leaking. The worker called the manager.","Who repaired the valve?","Jonah","repaired by Jonah"},
 {"The girl carrying the basket stood outside. A cloud covered the roof.","What was the girl carrying?","the basket","carrying the basket"},
 {"Mira walked to the market, purchased a loaf of bread, and met Lani at the gate. She lost a red scarf later that evening.","Where did Mira meet Lani?","at the gate","met Lani at the gate"},
 {"Mira found a copper key, and she opened the gate with it. A bird sang.","Who opened the gate?","Mira","Mira found a copper key"},
 {"Mira found a copper key, and she opened the gate with it. A bird sang.","What did Mira open the gate with?","with a copper key","Mira found a copper key"},
 {"Mira bought a copper key and polished it. A bird sang.","What did Mira polish?","a copper key","Mira bought a copper key"},
 {"Mira walked to the station, purchased a ticket, and boarded a train. She met Nora.","Who met Nora?","Mira","Mira walked to the station"},
 {"Mira arrived at the dock, purchased a ticket, and boarded a ferry. She met Nora in the cabin.","Who met Nora?","Mira","Mira arrived at the dock"},
 {"Mira bought apples and pears. A bird sang outside.","What did Mira buy?","apples and pears","Mira bought apples and pears"},
 {"Mira walked with Lani, carrying a bag. The room was bright.","What was Lani carrying?",NULL,NULL},
 {"Before leaving the house, Mira checked the switch. The room was bright.","What did Mira leave?",NULL,NULL}
};
static unsigned n,pass;
static bool same(const char*a,const char*b){return a&&b?hm_same(a,b):a==b;}
int main(void){
    Knowledge k={0};assert(kb_open(&k,"data/knowledge.tsv","data/vocabulary.tsv",NULL));
    for(size_t j=0;j<sizeof frames/sizeof *frames;j++){
        const F*x=frames+j;HmGraph g={.body=x->b};DocGraph*d=NULL;
        bool ok=doc_graph_build(&k,x->b,&d)&&hm_observe_docgraph(d,&g)&&hm_observe_source_views(&k,x->b,&g)&&
             hm_observe_relative_views(&k,x->b,&g)&&hm_expand_source_continuity(&k,&g);
        bool found=false,proof=true;
        for(size_t z=0;ok&&z<g.n;z++){
            const HmFrame*f=g.v+z;
            if(!f->projection||!f->source_positioned||f->derived!=x->derived||
               !chat_equal(f->predicate,x->predicate)||!same(f->role[HM_SUBJECT],x->subject)||!same(f->role[HM_OBJECT],x->object)||
               f->tense!=x->tense||f->aspect!=x->aspect||f->negative||f->scope!=HM_ASSERT||f->qualifier)continue;
            found=true;
            if(!f->source||f->source_offset>strlen(x->b)||strlen(f->source)>strlen(x->b)-f->source_offset||
               memcmp(x->b+f->source_offset,f->source,strlen(f->source))||(f->derived&&(f->parent[0]>=z||f->parent[1]>=z)))proof=false;
        }
        n+=3;pass+=ok;pass+=(found==x->exists);pass+=proof;
        if(!ok||found!=x->exists||!proof)fprintf(stderr,"frame %zu %s/%s found=%d expected=%d proof=%d\n",j+1,x->subject,x->predicate,found,x->exists,proof);
        hm_graph_free(&g);doc_graph_free(d);
    }
    kb_close(&k);
    MdChatConfig cfg={"data/knowledge.tsv","data/vocabulary.tsv",NULL,false,NULL,MD_WEB_AUTO};
    MdChat*c=md_chat_open(&cfg);assert(c);
    for(size_t j=0;j<sizeof public_cases/sizeof *public_cases;j++){
        const P*x=public_cases+j;ChatBuf in={0};MdChatReply r={0};
        bool ok=cb_fmt(&in,"Passage: %s\nQuestion: %s",x->b,x->q)&&md_chat_turn(c,in.s,&r);
        bool correct=ok&&!r.web_searches&&(x->value?r.resolved&&r.text&&hm_same(r.text,x->value)&&r.decision_actions:!r.resolved);
        bool proof=x->value==NULL;
        if(x->value)for(size_t z=0;z<c->reading_index.accepted.n;z++){
            const ResultItem*i=c->reading_index.accepted.items+z;
            if(i->kind!=RESULT_SOURCE_ANSWER||!i->document||!strstr(i->document,x->proof))continue;
            if(hm_source_valid(x->b,i->document))proof=true;
            else{
                const char*m=strstr(i->document,"\nAntecedent (same document): ");
                if(m){char*first=chat_slice(i->document,(size_t)(m-i->document));proof=first&&strstr(x->b,first)&&strstr(x->b,m+strlen("\nAntecedent (same document): "));free(first);}
            }
        }
        n+=2;pass+=correct;pass+=proof;
        if(!correct||!proof)fprintf(stderr,"entry %zu %s -> [%s] want [%s] proof=%d\n",j+1,x->q,r.text?r.text:"",x->value?x->value:"unresolved",proof);
        md_chat_reply_free(&r);free(in.s);
    }
    md_chat_close(c);printf("HDS narrative roles and source continuity %u/%u\n",pass,n);return pass==n?0:1;
}
