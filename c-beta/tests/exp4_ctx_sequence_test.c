/* SPDX-License-Identifier: Apache-2.0 */
#include "exp4_ctx_fixture.h"
bool reading_exp4_ctx_sequence(const Knowledge*,const char*,const ReadIndex*,const char*,Evidence*,bool*);
static const CxCase cases[]={
 CASE("Mara bought a lamp. Then Mara opened the door.","What did Mara buy?","a lamp","Mara bought a lamp.",NULL,"What happened next?","Mara opened the door"),
 CASE("Mara bought a lamp. After that, Mara opened the door.","What did Mara buy?","a lamp","Mara bought a lamp.",NULL,"What happened next?","Mara opened the door"),
 CASE("Mara bought a lamp. Afterwards Mara opened the door.","What did Mara buy?","a lamp","Mara bought a lamp.",NULL,"What happened next?","Mara opened the door"),
 CASE("Mara bought a lamp. Then Mara opened the door.","What did Mara buy?","a lamp","Mara bought a lamp.",NULL,"What did Mara do next?","opened the door"),
 CASE("Mara bought a lamp. Then Mara opened the door.","What did Mara buy?","a lamp","Mara bought a lamp.",NULL,"What did she do next?","opened the door"),
 CASE("Mara bought a lamp. Then Colin opened the door.","What did Mara buy?","a lamp","Mara bought a lamp.",NULL,"What happened next?","Colin opened the door"),
 CASE("Mara bought a lamp. Then Colin opened the door.","What did Mara buy?","a lamp","Mara bought a lamp.",NULL,"What did she do next?",NULL),
 CASE("Mara bought a lamp. Then Mara opened the door.","What did Mara buy?","a lamp","Mara bought a lamp.",NULL,"What happened after that?","Mara opened the door"),
 CASE("Mara bought a lamp. Then Mara opened the door.","What did Mara open?","the door","Then Mara opened the door.",NULL,"What happened before that?","Mara bought a lamp"),
 CASE("Mara bought a lamp. Mara opened the door.","What did Mara buy?","a lamp","Mara bought a lamp.",NULL,"What happened next?",NULL),
 CASE("Mara bought a lamp.\n\nThen Mara opened the door.","What did Mara buy?","a lamp","Mara bought a lamp.",NULL,"What happened next?",NULL),
 CASE("Mara bought a lamp. Then Mara opened the door.","What did Mara buy?","a lamp","invented",NULL,"What happened next?",NULL),
 CASE("Mara bought a lamp. Then Mara opened the door. Mara bought a lamp. Then Mara closed the door.","What did Mara buy?","a lamp","Mara bought a lamp.",NULL,"What happened next?",NULL),
 CASE("Mara bought a lamp. Then Mara might open the door.","What did Mara buy?","a lamp","Mara bought a lamp.",NULL,"What happened next?",NULL),
 CASE("Mara bought a lamp. Then Mara opened the door.","Did Mara buy a lamp?","yes","Mara bought a lamp.",NULL,"What happened next?","Mara opened the door"),
 CASE("Mara bought a lamp. Then Mara opened the door.","Did Mara buy a vase?","no","Mara bought a lamp.",NULL,"What happened next?",NULL),
 CASE("The girl bought a lamp. Then the girl opened the door.","What did the girl buy?","a lamp","The girl bought a lamp.",NULL,"What did he do next?",NULL),
};
int main(void){return cx_test("context sequence",cases,sizeof cases/sizeof*cases,reading_exp4_ctx_sequence);}
