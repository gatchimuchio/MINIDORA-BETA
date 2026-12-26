/* SPDX-License-Identifier: Apache-2.0 */
#include "../src/chat_internal.h"
#include <assert.h>
bool reading_explanation_composition(const Knowledge*,const char*,const ReadIndex*,const char*,Evidence*,bool*);
static int tests,errors;
static void check(const Knowledge*k,const char*b,const char*q,const char*v){
    Evidence e={0};bool p=false;bool ok=reading_explanation_composition(k,b,NULL,q,&e,&p);tests++;
    bool pass=ok&&!p&&((v&&e.n==1&&chat_equal(v,e.e[0].value)&&e.e[0].document&&strstr(b,e.e[0].document))||(!v&&!e.n));
    if(!pass){fprintf(stderr,"FAIL %s -> <%s>, want <%s>\n",q,e.n?e.e[0].value:"none",v?v:"none");errors++;}
    evidence_free(&e);
}
int main(void){
    Knowledge k={0};assert(kb_open(&k,"data/knowledge.tsv","data/vocabulary.tsv",NULL));
    const char*r="Mira was ill. That was why she stayed home.";
    check(&k,r,"Why did Mira stay home?","Mira was ill");
    check(&k,"Mira was ill. That's why she stayed home.","Why did Mira stay home?","Mira was ill");
    check(&k,"Mira was ill. This explains why Mira stayed home.","Why did Mira stay home?","Mira was ill");
    check(&k,r,"How did Mira stay home?",NULL);
    check(&k,r,"Why did Mira go home?",NULL);
    check(&k,"Mira stayed home. The reason was that the roads were icy.","Why did Mira stay home?","the roads were icy");
    check(&k,"Mira stayed home. Her reason was the icy road.","Why did Mira stay home?","the icy road");
    check(&k,"Mira stayed home. Mira's reason for doing so was the icy road.","Why did Mira stay home?","the icy road");
    check(&k,"Mira stayed home. Noah's reason was the icy road.","Why did Mira stay home?",NULL);
    check(&k,"Mira opened the gate. The purpose was to let the dog out.","Why did Mira open the gate?","to let the dog out");
    check(&k,"Mira opened the gate. The purpose was to let the dog out.","How did Mira open the gate?",NULL);
    check(&k,"Mira opened the lock. She used a key to do so.","How did Mira open the lock?","using a key");
    check(&k,"Mira opened the lock. She did so by turning the knob.","How did Mira open the lock?","by turning the knob");
    check(&k,"Mira opened the lock. She did so with a key.","How did Mira open the lock?","with a key");
    check(&k,"Mira opened the lock. She did so with a key.","Why did Mira open the lock?",NULL);
    check(&k,"Mira opened the lock. Noah used a key to do so.","How did Mira open the lock?",NULL);
    check(&k,"Mira won the race. This made her happy.","How did Mira feel?","happy");
    check(&k,"Mira won the race. This made her happy.","What made Mira happy?","Mira won the race");
    check(&k,"Mira won the race. This made her feel pleased.","Why did Mira feel pleased?","Mira won the race");
    check(&k,"Mira won the race. This made her happy.","How did Mira feel when she won the race?","happy");
    check(&k,"Mira won the race. This made her happy.","How did Mira feel before she won the race?",NULL);
    check(&k,"Mira won the race. She felt proud.","How did Mira feel?","proud");
    check(&k,"Mira won the race. She felt proud.","How did Mira feel when she won the race?",NULL);
    check(&k,"Mira felt sad when the summer ended.","How did Mira feel when summer ended?","sad");
    check(&k,"Mira felt sad when the summer ended.","How did Mira feel before summer ended?",NULL);
    check(&k,"Mira felt angry about the delay.","How did Mira feel about the delay?","angry");
    check(&k,"Mira felt angry about the delay.","How did Mira feel about the concert?",NULL);
    check(&k,"Mira was so tired that she stayed home.","Why did Mira stay home?","Mira was so tired");
    check(&k,"Mira left because the room was hot.","Why did Mira leave?","the room was hot");
    check(&k,"Mira was tired. She left because she wanted to rest.","Why did Mira leave?","Mira wanted to rest");
    check(&k,"Mira left. She wanted to rest.","Why did Mira leave?",NULL);
    check(&k,"Mira was tired. She wanted to rest.","What did Mira want to do?","to rest");
    check(&k,"Mira hoped to win after the summer ended.","What did Mira hope to do after summer ended?","to win");
    check(&k,"Mira won the race. She might have felt happy.","How did Mira feel?",NULL);
    check(&k,"Mira met Noah. She felt happy.","How did Mira feel?",NULL);
    check(&k,"Mira was ill. If she stayed home, Noah waited.","Why did Mira stay home?",NULL);
    check(&k,"Mira left. The reason was the noise. Mira left. The reason was the heat.","Why did Mira leave?",NULL);
    check(&k,"Mira left. The reason was the noise. Noah left. The reason was the heat.","Why did Mira leave?","the noise");
    check(&k,"Mira was happy. Mira was sad.","How did Mira feel?",NULL);
    check(&k,"Mira was ill. That's why she stayed home.","What happened because Mira was ill?","Mira stayed home");
    check(&k,"Mira felt sad. That was why she stayed home.","What happened as a result of Mira felt sad?","Mira stayed home");
    check(&k,"Mira wanted to win. Her goal was to finish first.","What was Mira's goal?","to finish first");
    check(&k,"Mira's intention was to prepare dinner.","What was Mira's intention?","to prepare dinner");
    check(&k,"Mira won the race. Then she felt proud.","How did Mira feel after she won the race?","proud");
    check(&k,"Mira won the race. She felt proud afterward.","How did Mira feel after she won the race?","proud");
    check(&k,"Mira believed the bus was late. That's why she hurried.","Why did Mira hurry?","Mira believed the bus was late");
    check(&k,"Mira left because she believed the road was unsafe.","Why did Mira leave?","Mira believed the road was unsafe");
    check(&k,"Mira opened the door. She used a key for this.","How did Mira open the door?","using a key");
    check(&k,"Mira was angry because she lost the game.","Why was Mira very angry?",NULL);
    check(&k,"Mira was very angry because she lost the game.","Why was Mira very angry?","Mira lost the game");
    check(&k,"Mira felt happy.","What did Mira not feel?",NULL);
    kb_close(&k);printf("%d explanation composition fixtures; %d failures\n",tests,errors);return errors?1:0;
}
