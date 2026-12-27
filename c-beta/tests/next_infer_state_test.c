/* SPDX-License-Identifier: Apache-2.0 */
#include "../src/chat_internal.h"
bool reading_next_infer_state(const Knowledge*,const char*,const ReadIndex*,const char*,Evidence*,bool*);
typedef struct {const char*body,*question,*expected;} Case;
int main(void){
    Knowledge k={0};if(!kb_open(&k,"data/knowledge.tsv","data/vocabulary.tsv",NULL))return 2;
    const Case cases[]={
        {"Nora put the key in the box.","Where was the key afterward?","in the box"},
        {"Nora placed the key on the table.","Where was the key afterward?","on the table"},
        {"Nora put the key inside the box.","Was the key in the box afterward?","一致"},
        {"Nora put the key in the box.","Was the key not in the box afterward?","反証"},
        {"Nora put the key in the box.","Was the key in the drawer afterward?",NULL},
        {"Nora put the key in the box.","Where was the key?",NULL},
        {"Nora put the key in the box.","Where was the key after Nora put the key in the box?","in the box"},
        {"Nora put the key in the box. Then Nora put the key in the drawer.","Where was the key afterward?","in the drawer"},
        {"Nora put the key in the box. Then Nora put the key in the drawer.","Was the key in the box afterward?",NULL},
        {"Nora put the key in the box. Then Nora put the key in the drawer.","Was the key in the drawer afterward?","一致"},
        {"Nora put the key in the box. Then Nora put the key in the drawer.","Where was the key after Nora put the key in the box?","in the box"},
        {"Nora put the key in the box. Nora put the key in the drawer.","Where was the key afterward?",NULL},
        {"Nora put the key in the box. Later Nora removed the key from the box.","Was the key in the box afterward?","反証"},
        {"Nora put the key in the box. Later Nora removed the key from the box.","Where was the key afterward?",NULL},
        {"Nora moved the key from the box into the drawer.","Where was the key afterward?","in the drawer"},
        {"Nora moved the key from the box into the drawer.","Was the key in the box afterward?","反証"},
        {"Nora moved the key from the box into the drawer.","Was the key in the drawer afterward?","一致"},
        {"Nora took the key out of the box.","Was the key in the box afterward?","反証"},
        {"Nora entered the room.","Where was Nora afterward?","in the room"},
        {"Nora entered the room.","Was Nora in the room afterward?","一致"},
        {"Nora left the room.","Was Nora in the room afterward?","反証"},
        {"Nora left the room.","Where was Nora afterward?",NULL},
        {"Nora entered the room. Then Nora left the room.","Was Nora in the room afterward?","反証"},
        {"Nora entered the room. Then Nora left the room.","Was Nora in the room after Nora entered the room?","一致"},
        {"Nora entered the room. Nora left the room.","Was Nora in the room afterward?",NULL},
        {"Nora gave the key to Ben.","Who had the key afterward?","Ben"},
        {"Nora gave the key to Ben.","Did Ben have the key afterward?","一致"},
        {"Nora gave the key to Ben.","Did Nora have the key afterward?","反証"},
        {"Nora gave the key to Ben.","Did Vic have the key afterward?",NULL},
        {"Ben received the key from Nora.","Who had the key afterward?","Ben"},
        {"Nora gave the key to Ben. Then Ben gave the key to Vic.","Who had the key afterward?","Vic"},
        {"Nora gave the key to Ben. Then Ben gave the key to Vic.","Did Ben have the key afterward?","反証"},
        {"Nora gave the key to Ben. Vic gave the key to Nora.","Who had the key afterward?",NULL},
        {"Nora gave information to Ben.","Did Nora have information afterward?",NULL},
        {"Nora opened the door.","Was the door open afterward?","一致"},
        {"Nora opened the door.","Was the door closed afterward?","反証"},
        {"Nora closed the door.","Was the door closed afterward?","一致"},
        {"Nora opened the door. Then Nora closed the door.","Was the door open afterward?","反証"},
        {"Nora opened the door and then closed the door.","Was the door closed afterward?","一致"},
        {"After Nora opened the door, Ben closed the door.","Was the door closed afterward?","一致"},
        {"Ben closed the door after Nora opened the door.","Was the door closed afterward?","一致"},
        {"Before Ben closed the door, Nora opened the door.","Was the door closed afterward?","一致"},
        {"Nora closed the door. Earlier Nora opened the door.","Was the door closed afterward?","一致"},
        {"Nora opened the door. Nora closed the door.","Was the door closed afterward?",NULL},
        {"The door was open. Then Nora closed the door.","Was the door closed afterward?","一致"},
        {"Nora opened the door. Ben closed the window.","Was the door open afterward?","一致"},
        {"Nora locked the safe.","Was the safe locked afterward?","一致"},
        {"Nora unlocked the safe.","Was the safe locked afterward?","反証"},
        {"Nora turned the light on.","Was the light on afterward?","一致"},
        {"Nora switched off the light.","Was the light on afterward?","反証"},
        {"Nora switched on the light. Then Ben switched off the light.","Was the light off afterward?","一致"},
        {"If Nora opened the door, Ben left.","Was the door open afterward?",NULL},
        {"Nora might open the door.","Was the door open afterward?",NULL},
        {"Nora wanted to open the door.","Was the door open afterward?",NULL},
        {"Nora said Ben opened the door.","Was the door open afterward?",NULL},
        {"Nora did not open the door.","Was the door open afterward?",NULL},
        {"Nora opened the door. Ben opened the window.","Was the door open after Ben opened the window?",NULL},
        {"Nora opened the door. Then Ben opened the window.","Was the door open after Ben opened the window?","一致"},
        {"Nora opened the door. Then Nora closed the door. Then Nora opened the door.","Was the door open after Nora opened the door?",NULL}
    };
    size_t failures=0;
    for(size_t j=0;j<sizeof cases/sizeof*cases;j++){
        Evidence e={0};bool polar=false,ok=reading_next_infer_state(&k,cases[j].body,NULL,cases[j].question,&e,&polar);
        const char*got=e.n?e.e[0].value:NULL;bool expect_p=cases[j].expected&&(!strcmp(cases[j].expected,"一致")||!strcmp(cases[j].expected,"反証"));
        bool pass=ok&&((!got&&!cases[j].expected&&!polar)||(got&&cases[j].expected&&!strcmp(got,cases[j].expected)&&polar==expect_p));
        if(pass&&got)for(size_t z=0;z<e.n;z++)if(!e.e[z].document||!strstr(cases[j].body,e.e[z].document))pass=false;
        if(!pass){fprintf(stderr,"state %zu %s // %s expected %s got %s\n",j,cases[j].body,cases[j].question,cases[j].expected?cases[j].expected:"NULL",got?got:"NULL");failures++;}
        evidence_free(&e);
    }
    kb_close(&k);printf("state transitions: %zu checks, %zu failures\n",sizeof cases/sizeof*cases,failures);return failures?1:0;
}
