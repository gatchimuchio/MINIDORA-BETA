/* SPDX-License-Identifier: Apache-2.0 */
#include "exp4_ctx_fixture.h"
bool reading_exp4_ctx_parallel(const Knowledge*,const char*,const ReadIndex*,const char*,Evidence*,bool*);
static const CxCase cases[]={
 CASE("Mara bought a lamp on Monday. Mara bought a vase on Tuesday.","What did Mara buy on Monday?","a lamp","Mara bought a lamp on Monday.",NULL,"And on Tuesday?","a vase"),
 CASE("Mara bought a lamp on Monday. Mara bought a vase on Tuesday.","What did Mara buy on Monday?",NULL,NULL,NULL,"And on Tuesday?","a vase"),
 CASE("Mara bought a lamp on Monday. Mara bought a vase on Tuesday.","What did Mara buy on Monday?","a lamp","Mara bought a lamp on Monday.",NULL,"What about on Tuesday?","a vase"),
 CASE("Mara bought a lamp on Monday. Mara bought a vase on Tuesday.","What did Mara buy on Monday?","a lamp","Mara bought a lamp on Monday.",NULL,"How about on Tuesday?","a vase"),
 CASE("Mara bought a lamp in Paris. Mara bought a vase in Rome.","What did Mara buy in Paris?","a lamp","Mara bought a lamp in Paris.",NULL,"And in Rome?","a vase"),
 CASE("Mara bought a lamp in Paris. Mara bought a vase in Rome.","What did Mara buy in Paris?",NULL,NULL,NULL,"And in Rome?","a vase"),
 CASE("Mara bought a lamp on Monday. Mara bought a vase on Tuesday.","What did Mara buy on Monday?","a lamp","Mara bought a lamp on Monday.",NULL,"And on Wednesday?",NULL),
 CASE("Mara bought a lamp on Monday. Mara bought a vase on Tuesday.","What did Mara buy on Monday?","a lamp","Mara bought a lamp on Monday.",NULL,"And on Monday?",NULL),
 CASE("Mara bought a lamp on Monday. Mara bought a vase on Tuesday.","When did Mara buy a lamp?","Monday","Mara bought a lamp on Monday.",NULL,"And on Tuesday?",NULL),
 CASE("Mara bought a lamp in Paris. Mara bought a vase in Rome.","Where did Mara buy a lamp?","Paris","Mara bought a lamp in Paris.",NULL,"And in Rome?",NULL),
 CASE("Mara bought a lamp on Monday. Mara bought a vase on Tuesday.","What did she buy on Monday?","a lamp","Mara bought a lamp on Monday.",NULL,"And on Tuesday?",NULL),
 CASE("Mara bought a lamp on Monday. Colin bought a vase on Tuesday.","What did Mara buy on Monday?","a lamp","Mara bought a lamp on Monday.",NULL,"And on Tuesday?",NULL),
 CASE("Mara bought a lamp on Monday. Mara bought a vase on Tuesday. Mara bought a cup on Tuesday.","What did Mara buy on Monday?","a lamp","Mara bought a lamp on Monday.",NULL,"And on Tuesday?",NULL),
 CASE("Mara bought a lamp in Paris. Mara bought a vase in Rome.","What did Mara buy in Paris?","a lamp","invented",NULL,"And in Rome?",NULL),
};
int main(void){return cx_test("context parallel",cases,sizeof cases/sizeof*cases,reading_exp4_ctx_parallel);}
