/* SPDX-License-Identifier: Apache-2.0 */
#include "../src/chat_internal.h"
#include <assert.h>
bool reading_next_relation_structured(const Knowledge*,const char*,const ReadIndex*,const char*,Evidence*,bool*);
typedef struct{const char*body,*q,*value;} Case;
int main(void){
    Knowledge k={0};ReadIndex i={0};
    static const Case c[]={
        {"Name: Cedar Falls\nPopulation: 42,150\nCountry: Exampleland","What is the population of Cedar Falls?","42,150"},
        {"Name: Cedar Falls\nPopulation: 42,150\nCountry: Exampleland","What is Cedar Falls's country?","Exampleland"},
        {"Name: Cedar Falls\nPopulation: 42,150\nCountry: Exampleland","What is the number of residents of Cedar Falls?","42,150"},
        {"Name: Mira Levin\nBirth date: 4 April 1971\nBirthplace: Eastport\nOccupation: Surveyor","When was Mira Levin born?","4 April 1971"},
        {"Name: Mira Levin\nBirth date: 4 April 1971\nBirthplace: Eastport\nOccupation: Surveyor","Where was Mira Levin born?","Eastport"},
        {"Name: Mira Levin\nBirth date: 4 April 1971\nBirthplace: Eastport\nOccupation: Surveyor","What is Mira Levin's job?","Surveyor"},
        {"Name: Mika\nAge: 25\nOccupation: Pilot","How old is Mika?","25"},
        {"Name: Mina\nAge: 22\n\nName: Mika\nAge: 25","How old is Mika?","25"},
        {"Name: Mina\nAge: 22\nName: Mika\nAge: 25","How old is Mika?","25"},
        {"Name: Mina\nAge: 22\nName: Mika\nAge: 25","What is the age?",NULL},
        {"## Starling School\nPrincipal: Lin\nEnrollment: 120","Who is the principal of Starling School?","Lin"},
        {"[Old Mill]\nBuilt: 1906\nColor: brown","What is the colour of Old Mill?","brown"},
        {"## North Observatory\n- **Location:** Sage Valley\n- **Director:** Mara","Where is North Observatory located?","Sage Valley"},
        {"## North Observatory\n- Location: Sage Valley\n- Director: Mara","Who is the director of North Observatory?","Mara"},
        {"Location: Sage Valley\nName: North Observatory\nDirector: Mara","Who is the director of North Observatory?","Mara"},
        {"Name: North Observatory\nDirector: Mara\nCountry: Meridia","Who is the director of Meridia?",NULL},
        {"Name: North Observatory\nDirector: Mara\nCountry: Meridia","Who is the founder of North Observatory?",NULL},
        {"Name: North Observatory\nDirector: unknown\nCountry: Meridia","Who is the director of North Observatory?",NULL},
        {"Name: North Observatory\nDirector: —\nCountry: Meridia","Who is the director of North Observatory?",NULL},
        {"Name: North Observatory\nDirector: Mara\nDirector: Leon","Who is the director of North Observatory?",NULL},
        {"Name: North Observatory\nDirector: Mara\n\nName: North Observatory\nDirector: Leon","Who is the director of North Observatory?",NULL},
        {"Name: North Observatory\nDirector: Mara\n\nName: South Observatory\nDirector: Mara","Who is the director?",NULL},
        {"Name: North Observatory\nDirector: Mara","Who is the director?","Mara"},
        {"## North Observatory\nDirector: Mara","Who is the director of North Observatory?","Mara"},
        {"Mara: I’m not sure of the date.\nLeon: I was there.","Who is the director?",NULL},
        {"| City | Country | Population |\n| --- | --- | --- |\n| Alba | Northland | 2410 |\n| Bell | Eastland | 8060 |","What is the population of Bell?","8060"},
        {"| City | Country | Population |\n| --- | --- | --- |\n| Alba | Northland | 2410 |\n| Bell | Eastland | 8060 |","What is Alba's country?","Northland"},
        {"| City | Country | Population |\n| --- | --- | --- |\n| Alba | Northland | 2410 |\n| Bell | Eastland | 8060 |","What is the population of Eastland?",NULL},
        {"| City | Country | Population |\n| --- | --- | --- |\n| Alba | Northland | 2410 |\n| Bell | Eastland | 8060 |","What is the population?",NULL},
        {"| City | Country | Population |\n| --- | --- | --- |\n| Alba | Northland | 2410 |\n| Alba | Northland | 8060 |","What is the population of Alba?",NULL},
        {"| Name | Birth date | Occupation |\n| :--- | ---: | :---: |\n| Ren Ito | 7 March 1980 | Forester |","When was Ren Ito born?","7 March 1980"},
        {"Name\tOccupation\tBirthplace\nMila\tTeacher\tPine Hill\nTomas\tCaptain\tWhite Beach","What is Tomas's job?","Captain"},
        {"Name\tOccupation\tBirthplace\nMila\tTeacher\tPine Hill\nTomas\tCaptain\tWhite Beach","Where was Mila born?","Pine Hill"},
        {"Name\tOccupation\tBirthplace\nMila\tTeacher\tPine Hill\nTomas\tCaptain\tWhite Beach","What is Nina's job?",NULL},
        {"| Name | Birth date | Occupation |\n| Ren Ito | 7 March 1980 | Forester |","When was Ren Ito born?",NULL},
        {"| Name | Birth date | Occupation |\n| --- | --- | --- |\n| Ren Ito | unknown | Forester |","When was Ren Ito born?",NULL},
        {"Name: Brava Press\nFoundation date: 1972\nHead office: Copper Bay","When was Brava Press founded?","1972"},
        {"Name: Brava Press\nFoundation date: 1972\nHead office: Copper Bay","What is the headquarters of Brava Press?","Copper Bay"},
        {"Name: Brava Press\nFoundation date: 1972\nHead office: Copper Bay","Where is Brava Press located?",NULL},
        {"Name: Kestrel\nManufacturer: Marlin Works\nWeight: 820 g","Who is the maker of Kestrel?","Marlin Works"},
        {"Name: Kestrel\nManufacturer: Marlin Works\nWeight: 820 g","What is the mass of Kestrel?",NULL},
        {"## Sample\nHeight: 12 m\nLength: 4 m\nDuration: 11 s","What is the length of Sample?","4 m"},
        {"Name: Sol\nBirth place: Bay\nDeath place: Ridge\nDate of death: 2011","Where did Sol die?","Ridge"},
        {"Name: Sol\nBirth place: Bay\nDeath place: Ridge\nDate of death: 2011","When did Sol die?","2011"},
        {"Name: Quiver\nPublication date: 2010\nRelease date: 2018","When was Quiver released?","2018"},
        {"Name: Quiver\nPublication date: 2010\nRelease date: 2018","When was Quiver published?","2010"},
        {"Name: Jade\nCitizenship: Eastland\nNationality: Northland","What is Jade's nationality?","Northland"},
        {"Name: Jade\nCitizenship: Eastland","What is Jade's nationality?",NULL},
        {"Name: Harbor City\nPopulation: 28,000\nName: Fern City\nPopulation: 39,000","What is Harbor City's population?","28,000"}
    };
    size_t pass=0;
    for(size_t j=0;j<sizeof c/sizeof c[0];j++){
        Evidence e={0};bool p=false;
        bool ok=reading_next_relation_structured(&k,c[j].body,&i,c[j].q,&e,&p);
        const char*v=e.n?e.e[0].value:"";
        bool good=ok&&!p&&(!e.n||strstr(c[j].body,e.e[0].document))&&(c[j].value?e.n&&chat_equal(v,c[j].value):!e.n);
        printf("%s %zu %s => [%s] expected [%s]\n",good?"OK":"FAIL",j+1,c[j].q,v,c[j].value?c[j].value:"");
        pass+=good;evidence_free(&e);
    }
    printf("%zu/%zu\n",pass,sizeof c/sizeof c[0]);return pass==sizeof c/sizeof c[0]?0:1;
}
