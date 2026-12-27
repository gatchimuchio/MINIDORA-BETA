/* SPDX-License-Identifier: Apache-2.0 */
#include "exp4_ctx_fixture.h"
bool reading_exp4_ctx_action(const Knowledge*,const char*,const ReadIndex*,const char*,Evidence*,bool*);
static const CxCase cases[]={
 CASE("Mara bought a lamp on Monday.","What did Mara do?","bought a lamp","Mara bought a lamp on Monday.",NULL,"When?","Monday"),
 CASE("Mara bought a lamp on Monday.","What did Mara do?","bought a lamp on Monday","Mara bought a lamp on Monday.",NULL,"When?","Monday"),
 CASE("Mara bought a lamp in Paris.","What did Mara do?","bought a lamp","Mara bought a lamp in Paris.",NULL,"Where?","Paris"),
 CASE("Mara bought a lamp in Paris.","What did Mara do?","bought a lamp in Paris","Mara bought a lamp in Paris.",NULL,"Where?","Paris"),
 CASE("Mara bought a lamp because the room was dark.","What did Mara do?","bought a lamp","Mara bought a lamp because the room was dark.",NULL,"Why?","the room was dark"),
 CASE("Mara bought a lamp on Monday. Mara bought a vase on Tuesday.","What did Mara do?","bought a lamp","Mara bought a lamp on Monday.",NULL,"When did that happen?","Monday"),
 LABEL("Mara bought a lamp on Monday.","What did Mara do?","bought a lamp","Mara bought a lamp on Monday.","What did Mara do? (buy; actor: Mara)",NULL,"When?","Monday"),
 CASE("Mara bought a lamp on Monday.","What did Mara do?",NULL,NULL,NULL,"When?",NULL),
 CASE("Mara bought a lamp on Monday.","What did Mara do?","bought a lamp","invented",NULL,"When?",NULL),
 CASE("Mara bought a lamp on Monday.","What did Mara do?","a lamp","Mara bought a lamp on Monday.",NULL,"When?",NULL),
 CASE("Mara bought a lamp on Monday.","What did Mara buy?","a lamp","Mara bought a lamp on Monday.",NULL,"When?",NULL),
 CASE("Mara did not leave, because the road flooded.","Did Mara leave?","no","Mara did not leave, because the road flooded.",NULL,"Why not?","the road flooded"),
 CASE("Mara did not leave because the road flooded.","Did Mara leave?","no","Mara did not leave because the road flooded.",NULL,"Why not?",NULL),
 CASE("Mara did not buy a lamp, because it was broken.","Did Mara buy a lamp?","no","Mara did not buy a lamp, because it was broken.",NULL,"Why not?","it was broken"),
 CASE("Mara did not buy a lamp, because it was broken.","Did Mara buy a vase?","no","Mara did not buy a lamp, because it was broken.",NULL,"Why not?",NULL),
 CASE("Mara bought a lamp on Monday.","Did Mara buy a lamp?","yes","Mara bought a lamp on Monday.",NULL,"Why not?",NULL),
 CASE("Mara bought a lamp and a vase on Monday.","What did Mara do?","bought a lamp and a vase","Mara bought a lamp and a vase on Monday.",NULL,"When?",NULL),
};
int main(void){return cx_test("context action",cases,sizeof cases/sizeof*cases,reading_exp4_ctx_action);}
