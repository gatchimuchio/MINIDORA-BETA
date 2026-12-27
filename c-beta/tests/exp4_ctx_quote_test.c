/* SPDX-License-Identifier: Apache-2.0 */
#include "exp4_ctx_fixture.h"
bool reading_exp4_ctx_quote(const Knowledge*,const char*,const ReadIndex*,const char*,Evidence*,bool*);
static const CxCase cases[]={
 CASE("Mara said, \"Close the gate.\"","What did Mara say?","Close the gate.","Mara said, \"Close the gate.\"",NULL,"Who said that?","Mara"),
 CASE("\"Close the gate,\" said Mara.","What did Mara say?","Close the gate","\"Close the gate,\" said Mara.",NULL,"Who said that?", "Mara"),
 CASE("Mara said, “Close the gate.”","What did Mara say?","Close the gate.","Mara said, “Close the gate.”",NULL,"Who said it?", "Mara"),
 CASE("Mara asked, \"Where is the gate?\"","What did Mara ask?","Where is the gate?","Mara asked, \"Where is the gate?\"",NULL,"Who asked that?","Mara"),
 CASE("Mara said to Colin, \"Close the gate.\"","What did Mara say?","Close the gate.","Mara said to Colin, \"Close the gate.\"",NULL,"Who did she say that to?","Colin"),
 CASE("Mara said to Colin, \"Close the gate.\"","What did Mara say?","Close the gate.","Mara said to Colin, \"Close the gate.\"",NULL,"Who did Mara say that to?","Colin"),
 CASE("Mara told Colin, \"Close the gate.\"","What did Mara tell Colin?","Close the gate.","Mara told Colin, \"Close the gate.\"",NULL,"Who told that?","Mara"),
 CASE("Mara said, \"Close the gate.\" Colin said, \"Open the door.\"","What did Mara say?","Close the gate.","Mara said, \"Close the gate.\"",NULL,"Who said that?","Mara"),
 CASE("Mara said, \"Close the gate.\"","What did Mara say?","Close the gate.","invented",NULL,"Who said that?",NULL),
 CASE("Mara closed the gate.","What did Mara do?","closed the gate","Mara closed the gate.",NULL,"Who said that?",NULL),
 CASE("Mara said, \"Close the gate.\"","What did Mara say?","Close the gate.","Mara said, \"Close the gate.\"",NULL,"Who did Colin say that to?",NULL),
 CASE("Mara said, \"Close the gate.\"","What did Mara say?","Close the gate.","Mara said, \"Close the gate.\"",NULL,"Who did she say that to?",NULL),
 CASE("Mara said, \"Close the gate.\" Colin said, \"Close the gate.\"","What did Mara say?","Close the gate.","Mara said, \"Close the gate.\" Colin said, \"Close the gate.\"",NULL,"Who said that?",NULL),
 CASE("Mara said, \"Close the gate.\"","What did Mara say?","Close the gate.","Mara said, \"Close the gate.\"",NULL,"Who bought that?",NULL),
 CASE("The girl said to Colin, \"Close the gate.\"","What did the girl say?","Close the gate.","The girl said to Colin, \"Close the gate.\"",NULL,"Who did he say that to?",NULL),
};
int main(void){return cx_test("context quote",cases,sizeof cases/sizeof*cases,reading_exp4_ctx_quote);}
