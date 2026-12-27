/* SPDX-License-Identifier: Apache-2.0 */
#include "exp4_ctx_fixture.h"
bool reading_exp4_ctx_referent(const Knowledge*,const char*,const ReadIndex*,const char*,Evidence*,bool*);
static const CxCase cases[]={
 CASE("Mara lived in Paris. Mara bought a lamp.","Where did she live?","Paris","Mara lived in Paris.","Mara","What did she buy?","a lamp"),
 CASE("Mara lived in Paris. Mara bought a lamp.","Where did she live?",NULL,NULL,"Mara","What did she buy?","a lamp"),
 CASE("Mara lived in Paris. Mara bought a lamp.","When?",NULL,NULL,"Mara","What did she buy?","a lamp"),
 CASE("Mara lived in Paris. Mara bought a lamp.","Where did she live?","Paris","Mara lived in Paris.","Mara","Where did she live?","Paris"),
 CASE("Mara lived in Paris. Mara bought a lamp.","Where did she live?","Paris","Mara lived in Paris.","Mara","And what did she buy?","a lamp"),
 CASE("The boy lived in Paris. The boy bought a lamp.","Where did he live?","Paris","The boy lived in Paris.","the boy","What did he buy?","a lamp"),
 CASE("The boy lived in Paris. The boy bought a lamp.","Where did he live?","Paris","The boy lived in Paris.","the boy","What did she buy?",NULL),
 CASE("Mara lived in Paris. Mara bought a lamp.","Where did Mara live?","Paris","Mara lived in Paris.","Mara","What did she buy?",NULL),
 CASE("Mara met Colin. Mara bought a lamp.","Who did she meet?","Colin","Mara met Colin.","Mara","What did she buy?",NULL),
 CASE("Mara met Colin. Mara bought a lamp.","Who did she meet?",NULL,NULL,"Mara","What did she buy?",NULL),
 CASE("Mara lived in Paris. Mara bought a lamp.","Where did she live?","Paris","invented","Mara","What did she buy?",NULL),
 CASE("Mara lived in Paris. Mara bought a lamp.","Where did she live?","Paris","Mara lived in Paris.","Unknown","What did she buy?",NULL),
 CASE("Mara lived in Paris. Mara bought a lamp. Mara bought a vase.","Where did she live?","Paris","Mara lived in Paris.","Mara","What did she buy?",NULL),
 CASE("Mara lived in Paris. Mara bought a lamp.","Where did she live?","Paris","Mara lived in Paris.","Mara","What did she buy for him?",NULL),
 LABEL("Mara lived in Paris. Mara bought a lamp.","Where did she live?","Paris","Mara lived in Paris.","Where did she live? (live; actor: Mara)","Mara","What did she buy?","a lamp"),
 POLAR("Mara lived in Paris. Mara bought a lamp.","Where did she live?","Paris","Mara lived in Paris.","Mara","Did she buy a lamp?","一致"),
};
int main(void){return cx_test("context referent",cases,sizeof cases/sizeof*cases,reading_exp4_ctx_referent);}
