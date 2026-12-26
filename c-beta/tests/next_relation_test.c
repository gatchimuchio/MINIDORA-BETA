/* SPDX-License-Identifier: Apache-2.0 */
#include "../src/chat_internal.h"
#include <assert.h>
typedef bool (*Provider)(const Knowledge*,const char*,const ReadIndex*,const char*,Evidence*,bool*);
bool reading_next_relation_roles(const Knowledge*,const char*,const ReadIndex*,const char*,Evidence*,bool*);
bool reading_next_relation_nominal(const Knowledge*,const char*,const ReadIndex*,const char*,Evidence*,bool*);
bool reading_next_relation_relative(const Knowledge*,const char*,const ReadIndex*,const char*,Evidence*,bool*);
typedef struct{int type;const char*body,*question,*value;} Case;
int main(void){
    Knowledge k={0};assert(kb_open(&k,"data/knowledge.tsv","data/vocabulary.tsv",NULL));
    Provider p[]={reading_next_relation_roles,reading_next_relation_nominal,reading_next_relation_relative};
    static const Case cases[]={
        {0,"Kara was given a small lantern by Noah.","Who was the lantern given to?","Kara"},
        {0,"Kara was given a small lantern by Noah.","Who was Kara given to?",NULL},
        {0,"Kara was given a small lantern by Noah. Jules was given a large lantern by Noah.","Who was the lantern given to?",NULL},
        {0,"Leona gave Taro a wooden model.","To whom did Leona give a wooden model?","Taro"},
        {0,"Otto mailed the librarian a letter.","Who did Otto mail a letter to?","librarian"},
        {0,"Mara delivered a parcel to Kenji.","Who did Mara deliver a parcel to?","Kenji"},
        {0,"Sana was given a radio by Lennon.","Who gave a radio to Sana?","Lennon"},
        {0,"The radio was sent to Sana by Lennon.","Who was the radio sent to?","Sana"},
        {0,"The invoice was mailed to Keiko by Ravi.","Who was the invoice mailed by?","Ravi"},
        {0,"Nils traveled from Oslo to Vienna.","Where did Nils travel from?","Oslo"},
        {0,"Nils traveled from Oslo to Vienna.","Where did Nils travel to?","Vienna"},
        {0,"Aya traveled through France. Rene traveled to Milan.","Where did Rene travel to?","Milan"},
        {0,"Rika cut the paper with scissors.","With what did Rika cut the paper?","scissors"},
        {0,"Miriam opened the cabinet with a metal key.","What did Miriam open the cabinet with?","metal key"},
        {0,"The ceremony happened on Thursday.","When did the ceremony happen?","Thursday"},
        {0,"Aiden met the painter at the museum.","Where did Aiden meet the painter?","museum"},
        {0,"The courier carried a parcel to the station.","Where did the courier carry a parcel to?","station"},
        {0,"The parcel was carried by Kira to the station.","Where was the parcel carried to?","station"},
        {0,"Mira sent a gift to Ren.","What did Mira send to Ren?","gift"},
        {0,"Mira gave Ren a scarf.","What did Mira give Ren?","scarf"},
        {0,"The radio was mailed to Tomas.","Who was the radio mailed to?","Tomas"},
        {0,"The radio was mailed by Tomas.","Who was the radio mailed to?",NULL},
        {0,"Miro gave a model to Rina. Sana gave the model to Lena.","Who did Miro give a model to?","Rina"},
        {0,"Miro gave a model to Rina. Miro gave a model to Lena.","Who did Miro give a model to?",NULL},
        {0,"Miro did not give a model to Rina.","Who did Miro give a model to?",NULL},
        {0,"Miro planned to give a model to Rina.","Who did Miro give a model to?",NULL},
        {0,"Nils traveled from Oslo to Vienna.","Where did Clara travel to?",NULL},
        {0,"Nils traveled from Oslo to Vienna.","Where does Nils travel to?",NULL},
        {0,"Nils traveled with Ada.","What did Nils travel with?",NULL},
        {0,"Rika cut the paper with scissors.","With what did Rika cut the fabric?",NULL},
        {0,"The painter opened a door with a key.","With what did the librarian open a door?",NULL},
        {0,"Clara received a letter from Marcus.","From whom did Clara receive a letter?","Marcus"},
        {0,"Aiden met the painter on Tuesday at the museum.","When did Aiden meet the painter?","Tuesday"},
        {1,"MAP stands for Mineral Analysis Project.","What does MAP stand for?","Mineral Analysis Project"},
        {1,"MAP means nothing here. QSI is short for Quality Systems Institute.","What is QSI short for?","Quality Systems Institute"},
        {1,"The Regional Energy Council (REC) met yesterday.","What does REC stand for?","Regional Energy Council"},
        {1,"REC (Regional Energy Council) met yesterday.","What is the full form of REC?","Regional Energy Council"},
        {1,"The Regional Energy Council (REC) met yesterday.","What is the acronym for Regional Energy Council?","REC"},
        {1,"The old bridge is made of limestone.","What is the old bridge made of?","limestone"},
        {1,"The cable consists of copper wires.","What does the cable consist of?","copper wires"},
        {1,"The casing is manufactured from aluminum.","What is the casing built from?","aluminum"},
        {1,"The expedition was named after Vera.","Who was the expedition named after?","Vera"},
        {1,"Rina is also known as Ruby.","What is Rina known as?","Ruby"},
        {1,"The train is nicknamed the Silver Arrow.","What is the nickname of the train?","Silver Arrow"},
        {1,"Mika portrayed Captain Vale.","Who portrayed Captain Vale?","Mika"},
        {1,"Captain Vale was played by Mika.","Who played Captain Vale?","Mika"},
        {1,"Mika starred as Captain Vale.","What did Mika portray?","Captain Vale"},
        {1,"The triangle symbolizes balance.","What does the triangle represent?","balance"},
        {1,"The troupe is a member of the regional union.","What is the troupe part of?","regional union"},
        {1,"The cable consists of copper wires.","What does the cable stand for?",NULL},
        {1,"The dog was called home.","What was the dog called?",NULL},
        {1,"The expedition was not named after Vera.","Who was the expedition named after?",NULL},
        {1,"The cable was formerly made of copper.","What is the cable made of?",NULL},
        {1,"The old bridge is made of limestone.","What is the gate made of?",NULL},
        {1,"Mika played tennis.","Who played tennis?",NULL},
        {1,"The Regional Energy Council (ABC) met yesterday.","What does ABC stand for?",NULL},
        {1,"MAP stands for Mineral Analysis Project. MAP stands for Marine Assessment Program.","What does MAP stand for?",NULL},
        {2,"The necklace that Noor designed won an award.","Who designed the necklace?","Noor"},
        {2,"The necklace that Noor designed won an award.","What did Noor design?","necklace"},
        {2,"The necklace that Noor designed won an award.","What won an award?","necklace"},
        {2,"The gallery in which Taro worked reopened.","Where did Taro work?","gallery"},
        {2,"The engineer who repaired the pump arrived home.","Who repaired the pump?","engineer"},
        {2,"Nora, an engineer, repaired the pump.","What did Nora repair?","pump"},
        {2,"Nora, an engineer, repaired the pump.","What did the engineer repair?","pump"},
        {2,"I saw the architect who designed the theater.","Who designed the theater?","architect"},
        {2,"The painting which Sara bought hangs in the hall.","What did Sara buy?","painting"},
        {2,"The technician who fixed the panel opened the gate.","What did the technician open?","gate"},
        {2,"The gallery in which Taro worked reopened.","Where did Taro sleep?",NULL},
        {2,"The necklace that Noor designed won an award.","Who designed the ring?",NULL},
        {2,"The necklace that Noor designed did not win an award.","What won an award?",NULL},
        {2,"The necklace that Noor might design is beautiful.","What did Noor design?",NULL},
        {2,"Nora, an engineer, repaired the pump.","What did the painter repair?",NULL},
        {2,"Nora, an engineer, repaired the pump.","What did Nora buy?",NULL},
        {2,"The necklace that Noor designed won an award. The necklace that Hiro designed won an award.","Who designed the necklace?",NULL}
    };
    size_t pass=0;
    for(size_t j=0;j<sizeof cases/sizeof cases[0];j++){
        const Case*c=&cases[j];Evidence e={0};bool polar=false;ReadIndex idx={0};
        bool ok=p[c->type](&k,c->body,&idx,c->question,&e,&polar);
        const char*got=e.n?e.e[0].value:"";
        bool proof=!e.n||(e.e[0].document&&strstr(c->body,e.e[0].document));
        bool passed=ok&&!polar&&proof&&(c->value?e.n&&chat_equal(got,c->value):!e.n);
        printf("%s %zu %s => [%s] expected [%s]\n",passed?"OK":"FAIL",j+1,c->question,got,c->value?c->value:"");
        if(passed)pass++;
        evidence_free(&e);
    }
    printf("%zu/%zu\n",pass,sizeof cases/sizeof cases[0]);kb_close(&k);
    return pass==sizeof cases/sizeof cases[0]?0:1;
}
