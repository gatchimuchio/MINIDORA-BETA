/* SPDX-License-Identifier: Apache-2.0 */
#include "../src/chat_internal.h"
#include <assert.h>
bool reading_document_semantics(const Knowledge*,const char*,const char*,Evidence*);
typedef struct{const char*body,*question,*answer;} Case;
int main(void){
    Knowledge k={0};assert(kb_open(&k,"data/knowledge.tsv","data/vocabulary.tsv",NULL));
    const Case tests[]={
        {"Title: The Quiet Harbor\nMany boats came to the harbor.","What is the title of the story?","The Quiet Harbor"},
        {"# A Garden in Winter\nThe gardener raked the fallen leaves.","What is the title of this article?","A Garden in Winter"},
        {"The fox ran into the woods.","What is the title of the story?",NULL},
        {"A town built a new bridge. The bridge serves buses. The bridge connects homes to the market.","What is the passage about?","town built a new bridge"},
        {"Mina collected seashells. Mina polished each shell. The shells became ornaments.","What is the main idea of the story?","Mina collected seashells"},
        {"The first area contains pine trees.\n\nThe second area contains coastal birds.","What is the second paragraph about?","second area contains coastal birds"},
        {"A train left the station.\n\nA bus pulled up at the terminal.","What does the first paragraph describe?","train left the station"},
        {"Ivo opened a crate. The crate contained a silver lamp. He turned on the lamp.","What happened at the beginning of the story?","Ivo opened a crate"},
        {"Ivo opened a crate. The crate contained a silver lamp. He turned on the lamp.","What happened at the end of the story?","He turned on the lamp"},
        {"Ivo opened a crate.","What happened in the second paragraph?",NULL},
        {"Maya walked to a shop. Owen waited outside. Maya selected a bag. Maya carried it home.","Who is the main character in the story?","Maya"},
        {"Nico sat in the garden. Alia went to the market. Nico read a newspaper. Alia returned.","Who is the main character in the story?",NULL},
        {"A narwhal is a marine mammal.","What is a narwhal?","marine mammal"},
        {"A marine mammal is a narwhal.","What is a marine mammal?","narwhal"},
        {"Fara was a village doctor.","Who was Fara?","village doctor"},
        {"Fara was the village doctor.","Who was the village doctor?","Fara"},
        {"Soren, an experienced pilot, landed the aircraft.","Who was Soren?","experienced pilot"},
        {"Soren, an experienced pilot, landed the aircraft.","Who was an experienced pilot?","Soren"},
        {"The zeppelin, a large rigid airship, departed for the coast.","What is the zeppelin?","large rigid airship"},
        {"The parakeet is a small tropical bird.","What kind of bird is the parakeet?","small tropical bird"},
        {"A capybara is a large South American rodent.","What kind of animal is a capybara?",NULL},
        {"The orchid is also called the moon flower.","What is the orchid called?","moon flower"},
        {"The comet, also known as Halley, passes the sun.","What is the comet called?","Halley"},
        {"The puppy was called indoors.","What was the puppy called?",NULL},
        {"The bowl's color is blue.","What is the bowl's color?","blue"},
        {"The mass of the stone is 18 kg.","What is the mass of the stone?","18 kg"},
        {"The box's mass is 9 kg.","What is the box's temperature?",NULL},
        {"The box's color was yellow.","What color is the box?",NULL},
        {"The scarf is green and white.","What color is the scarf?","green and white"},
        {"The scarf is green?","What color is the scarf?",NULL},
        {"The curtain might be red.","What color is the curtain?",NULL},
        {"Nila's nickname is Star.","What is Nila's nickname?","Star"},
        {"# North Tower\nHeight: 50 meters\n\n# South Tower\nHeight: 25 meters","What is the height of North Tower?","50 meters"},
        {"# North Tower\nHeight is 50 meters.\n\n# South Tower\nHeight is 25 meters.","What is the height of South Tower?","25 meters"},
        {"# Lantern\nIt is a small portable light.","What is Lantern?","small portable light"},
        {"# Lantern\nIt is a small portable light.\n\n# Table\nIt is a flat surface.","What is Table?","flat surface"},
        {"# North Tower\nHeight: 50 meters\n\n# South Tower\nHeight: 25 meters","What is the mass of South Tower?",NULL},
        {"The wheel is a round component. The wheel is a square object.","What is the wheel?",NULL},
        {"The keeper claimed that a frog was a fish.","What was a frog?",NULL},
        {"East Hall is the former capital of the district.","What is the capital of the district?",NULL},
        {"The toolbox is a wooden container.","Describe the toolbox.","wooden container"},
        {"Sumi is a skilled carpenter.","Tell me about Sumi.","skilled carpenter"},
        {"A hutch is a small shelter. Its color is green.","What is the hutch's color?","green"},
        {"Mira is a skilled doctor. Her nickname is Fox.","What is Mira's nickname?","Fox"},
        {"A hutch is a small shelter in Boston. Its color is green.","What is the hutch's color?",NULL},
        {"A hutch is a small shelter. The windows were closed. Its color is green.","What is the hutch's color?",NULL},
        {"A raft has a mass of 45 kg.","What is the raft's mass?","45 kg"},
        {"A raft has a mass of 45 kg.","What is the raft's temperature?",NULL},
        {"The hotel had a height of 30 meters.","What was the height of the hotel?","30 meters"},
        {"The ferry (a passenger boat) crossed the bay.","What is the ferry?","passenger boat"},
        {"The greenhouse is a glass structure. The garden is a public space.","What does the article say about the greenhouse?","glass structure"},
        {"Rina studied a chart. Owen cleaned a mirror. Rina fixed a clock. Owen carried the equipment.","Who is the story about?",NULL},
        {"Jia greeted a woman. She looked outside. She smiled.","Who is this story about?",NULL},
        {"Hana walked to a shop. Hana selected a bag. Hana paid for the bag.","Who is this story about?","Hana"},
        {"Eli greeted Taro. Eli made a cake. Taro baked bread. Taro thanked Eli.","Who is the main character of the story?",NULL},
        {"Tess opened the shop. Jude entered the shop. Tess stacked the books. Tess sold a book.","Who is the story mainly about?","Tess"}
    };
    size_t pass=0;
    for(size_t i=0;i<sizeof tests/sizeof *tests;i++){
        Evidence e={0};bool ok=reading_document_semantics(&k,tests[i].body,tests[i].question,&e);
        const char*got=e.n?e.e[0].value:"";bool good=ok&&(tests[i].answer?(e.n&&strstr(got,tests[i].answer)&&strstr(tests[i].body,got)):!e.n);
        printf("%s %zu %s => [%s] expected [%s]\n",good?"OK":"FAIL",i+1,tests[i].question,got,tests[i].answer?tests[i].answer:"");
        if(good)pass++;
        evidence_free(&e);
    }
    printf("%zu/%zu\n",pass,sizeof tests/sizeof *tests);kb_close(&k);return pass==sizeof tests/sizeof *tests?0:1;
}
