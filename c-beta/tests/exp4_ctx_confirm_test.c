/* SPDX-License-Identifier: Apache-2.0 */
#include "exp4_ctx_fixture.h"
bool reading_exp4_ctx_confirm(const Knowledge*,const char*,const ReadIndex*,const char*,Evidence*,bool*);
static const CxCase cases[]={
 POLAR("Mara bought a lamp.","What did Mara buy?","a lamp","Mara bought a lamp.",NULL,"Was it a lamp?","一致"),
 POLAR("Mara bought a lamp.","What did Mara buy?","a lamp","Mara bought a lamp.",NULL,"Was that a lamp?","一致"),
 POLAR("Mara bought a lamp.","Who bought a lamp?","Mara","Mara bought a lamp.",NULL,"Was it Mara?","一致"),
 POLAR("Mara lived in Paris.","Where did Mara live?","Paris","Mara lived in Paris.",NULL,"Was it in Paris?","一致"),
 POLAR("Mara bought a lamp on Monday.","When did Mara buy a lamp?","Monday","Mara bought a lamp on Monday.",NULL,"Was it on Monday?","一致"),
 POLAR("Mara bought a lamp in Paris.","What did Mara buy?","a lamp","Mara bought a lamp in Paris.",NULL,"Was that in Paris?","一致"),
 POLAR("Mara bought a lamp in Paris.","What did Mara buy?","a lamp","Mara bought a lamp in Paris.",NULL,"Did that happen in Paris?","一致"),
 POLAR("Mara bought a lamp in Paris.","What did Mara do?","bought a lamp","Mara bought a lamp in Paris.",NULL,"Did she do that in Paris?","一致"),
 POLAR("Mara bought a lamp in Paris.","What did Mara do?","bought a lamp","Mara bought a lamp in Paris.",NULL,"Did Mara do that in Paris?","一致"),
 POLAR("Mara bought a lamp in Paris.","Did Mara buy a lamp?","yes","Mara bought a lamp in Paris.",NULL,"Was that in Paris?","一致"),
 CASE("Mara bought a lamp in Paris.","What did Mara buy?","a lamp","Mara bought a lamp in Paris.",NULL,"Was that in Rome?",NULL),
 CASE("Mara bought a lamp in Paris.","What did Mara buy?","a lamp","Mara bought a lamp in Paris.",NULL,"Was it a vase?",NULL),
 CASE("Mara bought a lamp in Paris.","What did Mara buy?","a lamp","invented",NULL,"Was it a lamp?",NULL),
 CASE("Mara bought a lamp in Paris.","What did Mara buy?","a lamp","Mara bought a lamp in Paris.",NULL,"Did Colin do that in Paris?",NULL),
 CASE("Mara bought a lamp in Paris.","Did Mara buy a vase?","no","Mara bought a lamp in Paris.",NULL,"Was that in Paris?",NULL),
 CASE("Mara bought a lamp in Paris.","What did Mara buy?",NULL,NULL,NULL,"Was it a lamp?",NULL),
 CASE("Mara bought a lamp in Paris.","What did Mara do?","bought a lamp","Mara bought a lamp in Paris.",NULL,"Was it bought a lamp?",NULL),
 CASE("Mara bought a lamp in Paris.","Why did Mara buy a lamp?","Paris","Mara bought a lamp in Paris.",NULL,"Was it Paris?",NULL),
 CASE("The girl bought a lamp in Paris.","What did the girl buy?","a lamp","The girl bought a lamp in Paris.",NULL,"Did he do that in Paris?",NULL),
};
int main(void){return cx_test("context confirmation",cases,sizeof cases/sizeof*cases,reading_exp4_ctx_confirm);}
