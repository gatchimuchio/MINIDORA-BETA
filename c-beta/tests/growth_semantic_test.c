/* SPDX-License-Identifier: Apache-2.0 */
#include "../src/chat_internal.h"
#include <assert.h>
typedef bool (*Provider)(const Knowledge*,const char*,const ReadIndex*,const char*,Evidence*,bool*);
bool reading_growth_respective(const Knowledge*,const char*,const ReadIndex*,const char*,Evidence*,bool*);
bool reading_growth_exception(const Knowledge*,const char*,const ReadIndex*,const char*,Evidence*,bool*);
bool reading_growth_ordinal(const Knowledge*,const char*,const ReadIndex*,const char*,Evidence*,bool*);
bool reading_raw_proof_valid(const char*,const Evidence*);
typedef bool (*Scope)(const Knowledge*,const char*,const char*);
bool reading_growth_respective_scope(const Knowledge*,const char*,const char*);
bool reading_growth_exception_scope(const Knowledge*,const char*,const char*);
bool reading_growth_ordinal_scope(const Knowledge*,const char*,const char*);
typedef struct {unsigned kind;const char*body,*question,*answer;bool polar;const char*proof;} Case;
#define R(b,q,a) {0,b,q,a,false,b}
#define P(b,q,a) {0,b,q,a,true,b}
#define X(b,q,a) {1,b,q,a,false,b}
#define XP(b,q,a) {1,b,q,a,true,b}
#define O(b,q,a) {2,b,q,a,false,b}
#define N(n,b,q) {n,b,q,NULL,false,NULL}
/* All fixtures are independently constructed descriptions, never imported
 * benchmark instances. Negative controls retain grammar while varying
 * subject, relation, explicit scope, polarity or evidence cardinality. */
static const Case cases[]={
 O("The sequence of operations was inspection, calibration, and assembly.","What was second from last in the sequence of operations?","calibration"),
 O("The sequence of operations was inspection, calibration, and assembly.","What was the 3rd from the end in the sequence of operations?","inspection"),
 O("The sequence of operations was inspection, calibration, and assembly.","What came first from last in the sequence of operations?","assembly"),
 O("The sequence of operations was inspection, calibration, and assembly.","What was the penultimate in the sequence of operations?","calibration"),
 O("The ranking of competitors was Neris, Galen, Sova, and Meva.","Who came second to last in the ranking of competitors?","Sova"),
 O("The ranking of competitors was Neris, Galen, Sova, and Meva.","Who was third from the end in the ranking of competitors?","Galen"),
 N(2,"The sequence of operations was inspection, calibration, and assembly.","What was fourth from last in the sequence of operations?"),
 N(2,"The sequence of operations was inspection, calibration, and assembly.","What is second from last in the sequence of operations?"),
 N(2,"The sequence of operations was inspection, calibration, and assembly. The sequence of operations was inspection and calibration.","What was second from last in the sequence of operations?"),
 N(2,"The sequence of operations was inspection, calibration, and assembly. The sequence of operations was inspection and calibration.","What was third from last in the sequence of operations?"),
 N(2,"The sequence of operations was inspection, calibration, and assembly. The sequence of operations was not inspection, calibration, and assembly.","What was second from last in the sequence of operations?"),
 R("Ivaren and Nolis did not travel to Madrid and Lisbon, respectively.","To what did Nolis not travel?","Lisbon"),
 R("Ivaren and Nolis did not travel to Madrid and Lisbon, respectively.","To where did Ivaren not travel?","Madrid"),
 R("The panels and the frames were not made of pine and steel, respectively.","Of what were the frames not made?","steel"),
 R("Liora and Vemi were not born in 1974 and 1982, respectively.","In which year was Vemi not born?","1982"),
 N(0,"Ivaren and Nolis did not travel to Madrid and Lisbon, respectively.","From where did Nolis not travel?"),
 N(0,"Ivaren and Nolis did not travel to Madrid and Lisbon, respectively.","To where does Ivaren not travel?"),
 N(0,"Ivaren and Nolis did not travel to Madrid and Lisbon, respectively. Nolis traveled to Lisbon.","To what did Nolis not travel?"),
 N(0,"Ivaren and Nolis traveled to Madrid and Lisbon, respectively.","To what did Nolis not travel?"),
 N(0,"The panels and the frames were not made of pine and steel, respectively. The frames were made of steel.","Of what were the frames not made?"),
 {2,"The ranking of competitors was Neris, Galen, Sova, and Meva.","Was Galen not before Sova in the ranking of competitors?","反証",true,"The ranking of competitors was Neris, Galen, Sova, and Meva."},
 {2,"The ranking of competitors was Neris, Galen, Sova, and Meva.","Was Galen not immediately before Meva in the ranking of competitors?","一致",true,"The ranking of competitors was Neris, Galen, Sova, and Meva."},
 {2,"The ranking of competitors was Neris, Galen, Sova, and Meva.","Did Galen not come after Neris in the ranking of competitors?","反証",true,"The ranking of competitors was Neris, Galen, Sova, and Meva."},
 {2,"The ranking of competitors was Neris, Galen, Sova, and Meva.","Did Sova not come immediately after Neris in the ranking of competitors?","一致",true,"The ranking of competitors was Neris, Galen, Sova, and Meva."},
 {2,"The ranking of competitors was Neris, Galen, Sova, and Meva. The ranking of competitors was Neris, Sova, Galen, and Meva.","Was Galen not before Sova in the ranking of competitors?",NULL,false,NULL},
 {2,"The ranking of competitors was Neris, Galen, Sova, and Meva.","Is Galen not before Sova in the ranking of competitors?",NULL,false,NULL},
 {0,"Rolen and Cira did not buy a map and a lamp, respectively.","Who did not buy a lamp?","Cira",false,"Rolen and Cira did not buy a map and a lamp, respectively."},
 {0,"Rolen and Cira did not buy a map and a lamp, respectively.","Who did not buy a map?","Rolen",false,"Rolen and Cira did not buy a map and a lamp, respectively."},
 {0,"Nora and Serin were not in the workshop and the garden, respectively.","Who was not in the garden?","Serin",false,"Nora and Serin were not in the workshop and the garden, respectively."},
 {0,"Rolen and Cira bought a map and a lamp, respectively.","Who did not buy a map?",NULL,false,NULL},
 {0,"Rolen and Cira did not buy a map and a lamp, respectively. Rolen bought a map.","Who did not buy a map?",NULL,false,NULL},
 {0,"Rolen and Cira did not buy a map and a lamp, respectively. Rolen bought a lamp.","Who did not buy a map?","Rolen",false,"Rolen and Cira did not buy a map and a lamp, respectively."},
 {0,"Rolen and Cira bought a map and a lamp, respectively. Rolen and Cira did not buy a map and a lamp, respectively.","Who did not buy a lamp?",NULL,false,NULL},
 {0,"Rolen and Cira did not buy a map and a lamp, respectively.","Who does not buy a lamp?",NULL,false,NULL},
 {0,"Rolen and Cira did not buy a map and a lamp, respectively.","Who did not buy a cup?",NULL,false,NULL},
 {0,"Nora and Serin were not in the workshop and the garden, respectively. Serin was in the garden.","Who was not in the garden?",NULL,false,NULL},
 {2,"The ranking of competitors was Neris, Galen, Sova, and Meva.","Was Galen second in the ranking of competitors?","一致",true,"The ranking of competitors was Neris, Galen, Sova, and Meva."},
 {2,"The ranking of competitors was Neris, Galen, Sova, and Meva.","Was Galen first in the ranking of competitors?","反証",true,"The ranking of competitors was Neris, Galen, Sova, and Meva."},
 {2,"The ranking of competitors was Neris, Galen, Sova, and Meva.","Was Galen not 2nd in the ranking of competitors?","反証",true,"The ranking of competitors was Neris, Galen, Sova, and Meva."},
 {2,"The ranking of competitors was Neris, Galen, Sova, and Meva.","Was Meva the last in the ranking of competitors?","一致",true,"The ranking of competitors was Neris, Galen, Sova, and Meva."},
 {2,"The ranking of competitors was Neris, Galen, Sova, and Meva.","Was Sova not last in the ranking of competitors?","一致",true,"The ranking of competitors was Neris, Galen, Sova, and Meva."},
 {2,"The ranking of competitors was Neris, Galen, Sova, and Meva.","Is Galen second in the ranking of competitors?",NULL,false,NULL},
 {2,"The ranking of competitors was Neris, Galen, Sova, and Meva. The ranking of competitors was Galen, Neris, Sova, and Meva.","Was Galen second in the ranking of competitors?",NULL,false,NULL},
 {2,"The ranking of competitors was Neris, Galen, Sova, and Meva.","Was Nela second in the ranking of competitors?",NULL,false,NULL},
 {0,"Rolen and Cira did not buy a map and a lamp, respectively.","What did Rolen not buy?","a map",false,"Rolen and Cira did not buy a map and a lamp, respectively."},
 {0,"Rolen and Cira did not buy a map and a lamp, respectively.","What did Cira not buy?","a lamp",false,"Rolen and Cira did not buy a map and a lamp, respectively."},
 {0,"Nora and Serin were not in the workshop and the garden, respectively.","Where was Serin not?","the garden",false,"Nora and Serin were not in the workshop and the garden, respectively."},
 {0,"Rolen and Cira bought a map and a lamp, respectively.","What did Rolen not buy?",NULL,false,NULL},
 {0,"Rolen and Cira did not buy a map and a lamp, respectively. Rolen and Cira bought a map and a lamp, respectively.","What did Rolen not buy?",NULL,false,NULL},
 {0,"Rolen and Cira bought a map and a lamp, respectively. Rolen and Cira did not buy a map and a lamp, respectively.","What did Rolen not buy?",NULL,false,NULL},
 {0,"Rolen and Cira did not buy a map and a lamp, respectively. Rolen bought a map.","What did Rolen not buy?",NULL,false,NULL},
 {0,"Rolen and Cira did not buy a map and a lamp, respectively. Rolen bought a cup.","What did Rolen not buy?","a map",false,"Rolen and Cira did not buy a map and a lamp, respectively. Rolen bought a cup."},
 {0,"Rolen and Cira did not buy a map and a lamp, respectively.","What does Rolen not buy?",NULL,false,NULL},
 {0,"Rolen and Cira did not buy a map and a lamp, respectively.","What did Sera not buy?",NULL,false,NULL},
 {2,"The sequence of operations was inspection, calibration, and assembly.","What was two positions after inspection in the sequence of operations?","assembly",false,"The sequence of operations was inspection, calibration, and assembly."},
 {2,"The sequence of operations was inspection, calibration, and assembly.","What came 2 entries before assembly in the sequence of operations?","inspection",false,"The sequence of operations was inspection, calibration, and assembly."},
 {2,"The sequence of operations was inspection, calibration, and assembly.","What was one place after calibration in the sequence of operations?","assembly",false,"The sequence of operations was inspection, calibration, and assembly."},
 {2,"The sequence of operations was inspection, calibration, and assembly.","What was three positions after inspection in the sequence of operations?",NULL,false,NULL},
 {2,"The sequence of operations was inspection, calibration, and assembly.","What is two positions after inspection in the sequence of operations?",NULL,false,NULL},
 {2,"The sequence of operations was inspection, calibration, and assembly. The sequence of operations was inspection and assembly.","What was two positions after inspection in the sequence of operations?",NULL,false,NULL},
 {0,"Rolen and Cira did not buy a map and a lamp, respectively.","Did Rolen buy a map?","反証",true,"Rolen and Cira did not buy a map and a lamp, respectively."},
 {0,"Rolen and Cira did not buy a map and a lamp, respectively.","Did Cira not buy a lamp?","一致",true,"Rolen and Cira did not buy a map and a lamp, respectively."},
 {0,"Rolen and Cira did not buy a map and a lamp, respectively.","Did Cira buy a map?",NULL,false,NULL},
 {0,"Rolen and Cira did not buy a map and a lamp, respectively.","What did Rolen buy?",NULL,false,NULL},
 {0,"Rolen and Cira bought a map and a lamp, respectively. Rolen and Cira did not buy a map and a lamp, respectively.","What did Rolen buy?",NULL,false,NULL},
 {0,"Rolen and Cira did not buy a map and a lamp, respectively. Rolen and Cira bought a map and a lamp, respectively.","Did Rolen buy a map?",NULL,false,NULL},
 {0,"Rolen and Cira did not buy a map and a lamp, respectively. Rolen bought a map.","Did Rolen buy a map?",NULL,false,NULL},
 {0,"Rolen and Cira were not in the workshop and the garden, respectively.","Was Cira in the garden?","反証",true,"Rolen and Cira were not in the workshop and the garden, respectively."},
 {2,"The sequence of operations was inspection, calibration, and assembly.","How many positions apart were inspection and assembly in the sequence of operations?","2",false,"The sequence of operations was inspection, calibration, and assembly."},
 {2,"The sequence of operations was inspection, calibration, and assembly.","How many places apart were assembly and inspection in the sequence of operations?","2",false,"The sequence of operations was inspection, calibration, and assembly."},
 {2,"The sequence of operations was inspection, calibration, and assembly.","How many entries were there from inspection through assembly in the sequence of operations?","3",false,"The sequence of operations was inspection, calibration, and assembly."},
 {2,"The sequence of operations was inspection, calibration, and assembly.","How many items were there from calibration through assembly in the sequence of operations?","2",false,"The sequence of operations was inspection, calibration, and assembly."},
 {2,"The sequence of operations was inspection, calibration, and assembly.","How many entries were there from assembly through inspection in the sequence of operations?",NULL,false,NULL},
 {2,"The sequence of operations was inspection, calibration, and assembly. The sequence of operations was inspection and assembly.","How many positions apart were inspection and assembly in the sequence of operations?",NULL,false,NULL},
 {2,"The sequence of operations was inspection, calibration, and assembly.","How many positions apart are inspection and assembly in the sequence of operations?",NULL,false,NULL},
 {1,"All the technicians except Varo and Evara repaired the instrument.","How many technicians did not repair the instrument?","2",false,"All the technicians except Varo and Evara repaired the instrument."},
 {1,"Everybody except Goria was present.","How many people were not present?","1",false,"Everybody except Goria was present."},
 {1,"All the technicians except Varo and Evara repaired the instrument.","How many technicians repaired the instrument?",NULL,false,NULL},
 {1,"All the technicians except Varo and Evara repaired the instrument. Evara repaired the instrument.","How many technicians did not repair the instrument?",NULL,false,NULL},
 {1,"Everybody except Goria was present.","How many people are not present?",NULL,false,NULL},
 {0,"Halene, Torin, and Meru visited Milan, Riga, and Oslo, respectively.","Which person visited Riga?","Torin",false,"Halene, Torin, and Meru visited Milan, Riga, and Oslo, respectively."},
 {0,"Nora and Serin were in the workshop and the garden, respectively.","Which person was in the garden?","Serin",false,"Nora and Serin were in the workshop and the garden, respectively."},
 {0,"Halene, Torin, and Meru visited Milan, Riga, and Oslo, respectively.","Which person visits Riga?",NULL,false,NULL},
 {0,"Halene, Torin, and Meru visited Milan, Riga, and Oslo, respectively. Meru visited Riga.","Which person visited Riga?",NULL,false,NULL},
 {2,"The sequence of operations was inspection, calibration, and assembly.","How many entries were before assembly in the sequence of operations?","2",false,"The sequence of operations was inspection, calibration, and assembly."},
 {2,"The sequence of operations was inspection, calibration, and assembly.","How many items were after inspection in the sequence of operations?","2",false,"The sequence of operations was inspection, calibration, and assembly."},
 {2,"The sequence of operations was inspection, calibration, and assembly.","How many entries were before inspection in the sequence of operations?","0",false,"The sequence of operations was inspection, calibration, and assembly."},
 {2,"The sequence of operations was inspection, calibration, and assembly.","How many items were after assembly in the sequence of operations?","0",false,"The sequence of operations was inspection, calibration, and assembly."},
 {2,"The sequence of operations was inspection, calibration, and assembly.","How many entries were after calibration in the sequence of operations?","1",false,"The sequence of operations was inspection, calibration, and assembly."},
 {2,"The sequence of operations was inspection, calibration, and assembly.","How many entries are before assembly in the sequence of operations?",NULL,false,NULL},
 {2,"The sequence of operations was inspection, calibration, and assembly.","How many items were after packaging in the sequence of operations?",NULL,false,NULL},
 {2,"The sequence of operations was inspection, calibration, and assembly. The sequence of operations was inspection and assembly.","How many entries were before assembly in the sequence of operations?",NULL,false,NULL},
 {0,"Liora and Vemi were born in 1974 and 1982, respectively.","In what year was Liora born?","1974",false,"Liora and Vemi were born in 1974 and 1982, respectively."},
 {0,"Liora and Vemi were born in 1974 and 1982, respectively.","Which year was Vemi born?","1982",false,"Liora and Vemi were born in 1974 and 1982, respectively."},
 {0,"Liora and Vemi were born in 1974 and 1982, respectively.","What year was Liora born?","1974",false,"Liora and Vemi were born in 1974 and 1982, respectively."},
 {0,"Liora and Vemi were born in 1974 and 1982, respectively.","In what year is Liora born?",NULL,false,NULL},
 {2,"The sequence of operations was inspection, calibration, and assembly.","How many entries were between inspection and assembly in the sequence of operations?","1",false,"The sequence of operations was inspection, calibration, and assembly."},
 {2,"The sequence of operations was inspection, calibration, and assembly.","How many items were between assembly and inspection in the sequence of operations?","1",false,"The sequence of operations was inspection, calibration, and assembly."},
 {2,"The sequence of operations was inspection, calibration, and assembly.","How many entries were between inspection and calibration in the sequence of operations?","0",false,"The sequence of operations was inspection, calibration, and assembly."},
 {2,"The sequence of operations was inspection, calibration, and assembly.","Did inspection come immediately before calibration in the sequence of operations?","一致",true,"The sequence of operations was inspection, calibration, and assembly."},
 {2,"The sequence of operations was inspection, calibration, and assembly.","Did inspection come immediately before assembly in the sequence of operations?","反証",true,"The sequence of operations was inspection, calibration, and assembly."},
 {2,"The sequence of operations was inspection, calibration, and assembly.","Was assembly immediately after calibration in the sequence of operations?","一致",true,"The sequence of operations was inspection, calibration, and assembly."},
 {2,"The sequence of operations was inspection, calibration, and assembly.","Was inspection immediately after calibration in the sequence of operations?","反証",true,"The sequence of operations was inspection, calibration, and assembly."},
 {2,"The sequence of operations was inspection, calibration, and assembly.","How many entries were between inspection and packaging in the sequence of operations?",NULL,false,NULL},
 {2,"The sequence of operations was inspection, calibration, and assembly. The sequence of operations was inspection and assembly.","How many entries were between inspection and assembly in the sequence of operations?",NULL,false,NULL},
 {2,"The sequence of operations was inspection, calibration, and assembly. The sequence of operations was inspection and assembly.","Did inspection come immediately before assembly in the sequence of operations?",NULL,false,NULL},

 R("Ivaren and Nolis traveled to Madrid and Lisbon, respectively.","To what did Nolis travel?","Lisbon"),
 R("Ivaren and Nolis traveled to Madrid and Lisbon, respectively.","To where did Ivaren travel?","Madrid"),
 R("The panels and the frames were made of pine and steel, respectively.","Of what were the frames made?","steel"),
 R("Liora and Vemi were born in 1974 and 1982, respectively.","In which year was Vemi born?","1982"),
 R("Nora and Serin were in the workshop and the garden, respectively.","In what was Nora?","the workshop"),
 N(0,"Ivaren and Nolis traveled to Madrid and Lisbon, respectively.","From what did Nolis travel?"),
 N(0,"Ivaren and Nolis traveled to Madrid and Lisbon, respectively. Nolis traveled to Oslo.","To what did Nolis travel?"),
 N(0,"Ivaren and Nolis traveled to Madrid and Lisbon, respectively. Nolis did not travel to Lisbon.","To what did Nolis travel?"),
 N(0,"Liora and Vemi were born in 1974 and 1982, respectively.","In which year is Vemi born?"),
 O("The sequence of operations was inspection, calibration, and assembly.","What was the position of assembly in the sequence of operations?","third"),
 O("The ranking of competitors was Neris, Galen, Sova, and Meva.","What was the rank of Galen in the ranking of competitors?","second"),
 O("The sequence of operations was inspection, calibration, and assembly.","How many entries were in the sequence of operations?","3"),
 O("The order of rooms is the hall, the workshop, and the office.","How many items are in the order of rooms?","3"),
 {2,"The sequence of operations was inspection, calibration, and assembly.","Did inspection come before assembly in the sequence of operations?","一致",true,"The sequence of operations was inspection, calibration, and assembly."},
 {2,"The sequence of operations was inspection, calibration, and assembly.","Did assembly come before inspection in the sequence of operations?","反証",true,"The sequence of operations was inspection, calibration, and assembly."},
 {2,"The order of rooms is the hall, the workshop, and the office.","Is the office after the hall in the order of rooms?","一致",true,"The order of rooms is the hall, the workshop, and the office."},
 N(2,"The order of rooms is the hall, the workshop, and the office.","Is the office after the kitchen in the order of rooms?"),
 N(2,"The sequence of operations was inspection, calibration, and assembly. The sequence of operations was assembly, calibration, and inspection.","Did inspection come before assembly in the sequence of operations?"),
 N(2,"The sequence of operations was inspection, calibration, and assembly. The sequence of operations was inspection and assembly.","How many entries were in the sequence of operations?"),
 N(2,"The order of rooms is the hall, the workshop, and the office.","How many entries were in the order of rooms?"),
 R("Neria and Loran received a copper plate and a wooden box, respectively.","What did Neria receive?","a copper plate"),
 R("Neria and Loran received a copper plate and a wooden box, respectively.","What did Loran receive?","a wooden box"),
 R("Halene, Torin, and Meru visited Milan, Riga, and Oslo, respectively.","What did Meru visit?","Oslo"),
 R("Halene, Torin, and Meru visited Milan, Riga, and Oslo, respectively.","Who visited Riga?","Torin"),
 R("Ivaren and Nolis traveled to Madrid and Lisbon, respectively.","Where did Nolis travel?","Lisbon"),
 R("Galen and Aster work in a library and a clinic, respectively.","Where does Aster work?","a clinic"),
 R("Nora and Serin were in the workshop and the garden, respectively.","Where was Serin?","the garden"),
 R("Nora and Serin were in the workshop and the garden, respectively.","What was Nora in?","the workshop"),
 R("Nora and Serin were in the workshop and the garden, respectively.","Who was in the garden?","Serin"),
 R("Liora and Vemi were born in 1974 and 1982, respectively.","When was Vemi born?","1982"),
 R("The panels and the frames were made of pine and steel, respectively.","What were the frames made of?","steel"),
 P("Rolen and Cira bought a map and a lamp, respectively.","Did Rolen buy a map?","一致"),
 P("Rolen and Cira bought a map and a lamp, respectively.","Did Cira not buy a lamp?","反証"),
 P("Rolen and Cira bought a map and a lamp, respectively. Rolen bought a lamp.","Did Rolen buy a lamp?","一致"),
 P("Rolen and Cira bought a map and a lamp, respectively. Rolen did not buy a lamp.","Did Rolen buy a lamp?","反証"),
 N(0,"Rolen and Cira bought a map and a lamp, respectively.","Did Rolen buy a lamp?"),
 N(0,"Rolen and Cira bought a map and a lamp, respectively.","What does Rolen buy?"),
 N(0,"Rolen and Cira might buy a map and a lamp, respectively.","What did Rolen buy?"),
 N(0,"Rolen and Cira bought a map and a lamp.","What did Rolen buy?"),
 N(0,"Rolen and Cira bought a map, a lamp, and a cup, respectively.","What did Rolen buy?"),
 N(0,"Rolen and Rolen bought a map and a lamp, respectively.","What did Rolen buy?"),
 N(0,"Rolen and Cira bought a map and a lamp, respectively. Rolen bought a cup.","What did Rolen buy?"),
 N(0,"Rolen and Cira bought a map and a lamp, respectively. Rolen did not buy a map.","What did Rolen buy?"),
 N(0,"Rolen and Cira bought a map and a lamp, respectively. Rolen did not buy a map.","Did Rolen buy a map?"),
 N(0,"Rolen and Cira bought a map and a lamp, respectively.","What did they buy?"),
 N(0,"If Rolen and Cira bought a map and a lamp, respectively.","What did Rolen buy?"),
 N(0,"Rolen and Cira bought a map and a lamp, respectively. Rolen and Cira bought a cup and a lamp, respectively.","What did Rolen buy?"),
 N(0,"Rolen and Cira bought a map and a lamp, respectively.","Who bought a cup?"),
 N(0,"Liora and Vemi were born in 1974 and 1982, respectively.","Where was Vemi born?"),
 N(0,"Rolen and Cira bought a map and a lamp, respectively?","What did Rolen buy?"),
 N(0,"\"Rolen and Cira bought a map and a lamp, respectively.\"","What did Rolen buy?"),
 X("Everyone except Evara attended the rehearsal.","Who did not attend the rehearsal?","Evara"),
 X("Except for Evara, everyone attended the rehearsal.","Who did not attend the rehearsal?","Evara"),
 XP("Except for Evara, everyone attended the rehearsal.","Did Evara attend the rehearsal?","反証"),
 X("Except Varo and Evara, all technicians repaired the instrument.","Who did not repair the instrument?","Varo and Evara"),
 N(1,"Everyone except Evara attended the rehearsal. Everyone except Varo attended the rehearsal.","Did Evara attend the rehearsal?"),
 N(1,"Everyone except Evara attended the rehearsal. Everyone except Evara did not attend the rehearsal.","Did Evara attend the rehearsal?"),
 XP("Everyone except Evara attended the rehearsal.","Did Evara attend the rehearsal?","反証"),
 XP("Everyone except Evara attended the rehearsal.","Did Evara not attend the rehearsal?","一致"),
 X("All the technicians except Varo and Evara repaired the instrument.","Who did not repair the instrument?","Varo and Evara"),
 XP("All the technicians except Varo and Evara repaired the instrument.","Did Evara repair the instrument?","反証"),
 X("Every visitor except Teren was in the gallery.","Who was not in the gallery?","Teren"),
 XP("Every visitor except Teren was in the gallery.","Was Teren in the gallery?","反証"),
 X("Everybody except Goria was present.","Who was not present?","Goria"),
 XP("Everybody except Goria was present.","Was Goria not present?","一致"),
 X("All guards except Zerin and Sola protect the warehouse.","Who does not protect the warehouse?","Zerin and Sola"),
 XP("All guards except Zerin and Sola protect the warehouse.","Does Sola protect the warehouse?","反証"),
 X("All guests except Varon did not visit the exhibition.","Who visited the exhibition?","Varon"),
 XP("All guests except Varon did not visit the exhibition.","Did Varon visit the exhibition?","一致"),
 X("All the technicians except for Evara repaired the instrument.","Which technicians did not repair the instrument?","Evara"),
 N(1,"Everyone except Evara attended the rehearsal.","Did Nela attend the rehearsal?"),
 N(1,"Everyone except Evara attended the rehearsal.","Did Evara attend the concert?"),
 N(1,"Everyone except Evara attended the rehearsal.","Does Evara attend the rehearsal?"),
 N(1,"Everyone attended the rehearsal.","Who did not attend the rehearsal?"),
 N(1,"Some guests except Evara attended the rehearsal.","Did Evara attend the rehearsal?"),
 N(1,"All guests except Evara might attend the rehearsal.","Did Evara attend the rehearsal?"),
 N(1,"Everyone except Evara attended the rehearsal. Evara attended the rehearsal.","Did Evara attend the rehearsal?"),
 N(1,"Everyone except Evara attended the rehearsal. Evara attended the rehearsal.","Who did not attend the rehearsal?"),
 N(1,"Everyone except Evara attended the rehearsal.","Who attended the rehearsal?"),
 N(1,"Every visitor except Teren was in the gallery.","Was Teren in the hall?"),
 N(1,"Everyone except Evara attended the rehearsal. Everyone except Varo attended the rehearsal.","Who did not attend the rehearsal?"),
 N(1,"\"Everyone except Evara attended the rehearsal.\"","Did Evara attend the rehearsal?"),
 O("The sequence of operations was inspection, calibration, and assembly.","What was first in the sequence of operations?","inspection"),
 O("The sequence of operations was: inspection, calibration, and assembly.","What was first in the sequence of operations?","inspection"),
 O("The order for repairs was inspection, calibration, and assembly.","What was last in the order for repairs?","assembly"),
 N(2,"The sequence of operations was inspection: calibration, and assembly.","What was first in the sequence of operations?"),
 O("The sequence of operations was inspection, calibration, and assembly.","What came second in the sequence of operations?","calibration"),
 O("The sequence of operations was inspection, calibration, and assembly.","What was last in the sequence of operations?","assembly"),
 O("The sequence of operations was inspection, calibration, and assembly.","What came immediately after inspection in the sequence of operations?","calibration"),
 O("The sequence of operations was inspection, calibration, and assembly.","What came immediately before assembly in the sequence of operations?","calibration"),
 O("The sequence of operations was inspection, calibration, and assembly.","What position was assembly in the sequence of operations?","third"),
 O("The ranking of competitors was Neris, Galen, Sova, and Meva.","Who was the 2nd in the ranking of competitors?","Galen"),
 O("The ranking of competitors was Neris, Galen, Sova, and Meva.","Who came immediately before Sova in the ranking of competitors?","Galen"),
 O("The order of rooms is the hall, the workshop, and the office.","What is second in the order of rooms?","the workshop"),
 O("The order of rooms is the hall, the workshop, and the office.","Which position is the workshop in the order of rooms?","second"),
 O("The order of rooms is the hall, the workshop, the office.","What is the last in the order of rooms?","the office"),
 O("The order is the workshop and the office.","What is second in the order?","the office"),
 N(2,"The rooms are the hall, the workshop, and the office.","What is second in the order of rooms?"),
 N(2,"The order of rooms is the hall, the workshop, and the office.","What was second in the order of rooms?"),
 N(2,"The order of rooms is the hall, the workshop, and the office.","What is second in the order of buildings?"),
 N(2,"The order of rooms is the hall, the workshop, and the office.","What is fourth in the order of rooms?"),
 N(2,"The order of rooms is the hall, the workshop, and the office.","What comes after the hall in the order of rooms?"),
 N(2,"The order of rooms is the hall, the workshop, and the office.","What comes immediately after the office in the order of rooms?"),
 N(2,"The order of rooms is the hall, the workshop, and the office. The order of rooms is the hall, the office, and the workshop.","What is second in the order of rooms?"),
 N(2,"The order of rooms is the hall, the workshop, and the office. The order of rooms is not the hall, the workshop, and the office.","What is second in the order of rooms?"),
 N(2,"The order of rooms is the hall, the office, and the hall.","What is second in the order of rooms?"),
 N(2,"The order of rooms might be the hall and the office.","What is second in the order of rooms?"),
 N(2,"The order of rooms is the hall or the office.","What is second in the order of rooms?")
};
typedef struct{unsigned kind;const char*body,*question;bool expected;} ScopeCase;
static const ScopeCase scopes[]={
 {2,"The sequence of operations was inspection, calibration, and assembly.","What was fourth from last in the sequence of operations?",true},
 {2,"The sequence of operations was inspection, calibration, and assembly.","What is second from last in the sequence of operations?",false},
 {0,"Ivaren and Nolis did not travel to Madrid and Lisbon, respectively.","From where did Nolis not travel?",false},
 {0,"Ivaren and Nolis traveled to Madrid and Lisbon, respectively.","To what did Nolis not travel?",true},
 {2,"The ranking of competitors was Neris, Galen, Sova, and Meva.","Was Galen not before Sova in the ranking of competitors?",true},
 {2,"The ranking of competitors was Neris, Galen, Sova, and Meva.","Is Galen not before Sova in the ranking of competitors?",false},
 {0,"Rolen and Cira bought a map and a lamp, respectively.","Who did not buy a map?",true},
 {0,"Rolen and Cira did not buy a map and a lamp, respectively.","Who does not buy a lamp?",false},
 {2,"The ranking of competitors was Neris, Galen, Sova, and Meva.","Was Galen not 2nd in the ranking of competitors?",true},
 {2,"The ranking of competitors was Neris, Galen, Sova, and Meva.","Is Galen second in the ranking of competitors?",false},
 {0,"Rolen and Cira bought a map and a lamp, respectively.","What did Rolen not buy?",true},
 {0,"Rolen and Cira did not buy a map and a lamp, respectively.","What does Rolen not buy?",false},
 {2,"The sequence of operations was inspection, calibration, and assembly.","What was three positions after inspection in the sequence of operations?",true},
 {2,"The sequence of operations was inspection, calibration, and assembly.","What is two positions after inspection in the sequence of operations?",false},
 {0,"Rolen and Cira did not buy a map and a lamp, respectively.","What did Rolen buy?",true},
 {0,"Rolen and Cira did not buy a map and a lamp, respectively.","Did Cira buy a map?",true},
 {0,"Rolen and Cira bought a map and a lamp, respectively.","Did Rolen buy a lamp?",true},
 {0,"Rolen and Cira bought a map and a lamp, respectively. Rolen did not buy a map.","Did Rolen buy a map?",true},
 {0,"Rolen and Cira bought a map and a lamp, respectively. Rolen bought a cup.","What did Rolen buy?",true},
 {0,"Rolen and Cira bought a map and a lamp, respectively.","Did Rolen buy a cup?",false},
 {0,"Rolen and Cira bought a map and a lamp, respectively.","What did Sera buy?",false},
 {0,"Rolen and Cira bought a map and a lamp, respectively.","What does Rolen buy?",false},
 {0,"Rolen and Cira bought a map, a lamp, and a cup, respectively.","What did Rolen buy?",false},
 {0,"Rolen and Cira bought a map and a lamp.","What did Rolen buy?",false},
 {1,"Everyone except Evara attended the rehearsal. Evara attended the rehearsal.","Did Evara attend the rehearsal?",true},
 {1,"Everyone except Evara attended the rehearsal.","Did Evara attend the concert?",false},
 {1,"Everyone except Evara attended the rehearsal.","Did Nela attend the rehearsal?",false},
 {1,"Some guests except Evara attended the rehearsal.","Did Evara attend the rehearsal?",false},
 {1,"Everyone except Evara attended the rehearsal.","Does Evara attend the rehearsal?",false},
 {2,"The order of rooms is the hall, the workshop, and the office.","What comes after the hall in the order of rooms?",true},
 {2,"The order of rooms is the hall, the workshop, and the office.","What is fourth in the order of rooms?",true},
 {2,"The order of rooms is the hall, the workshop, and the office.","What comes immediately after the office in the order of rooms?",true},
 {2,"The order of rooms is the hall, the workshop, and the office.","What was second in the order of rooms?",false},
 {2,"The order of rooms is the hall, the workshop, and the office.","What is second in the order of buildings?",false},
 {2,"The order of rooms is the hall, the workshop, and the office.","What is second in the order of rooms and which is largest?",false},
 {2,"The rooms are the hall, the workshop, and the office.","What is second in the order of rooms?",false}
};
typedef struct{const char*body,*question,*answer,*proof;} OrdinaryCase;
static const OrdinaryCase ordinary[]={
 {"The sequence of operations was inspection, calibration, and assembly.","What was second from last in the sequence of operations?","calibration","The sequence of operations was inspection, calibration, and assembly"},
 {"The sequence of operations was inspection, calibration, and assembly.","What was the 3rd from the end in the sequence of operations?","inspection","The sequence of operations was inspection, calibration, and assembly"},
 {"The sequence of operations was inspection, calibration, and assembly.","What was the penultimate in the sequence of operations?","calibration","The sequence of operations was inspection, calibration, and assembly"},
 {"The ranking of competitors was Neris, Galen, Sova, and Meva.","Who came second to last in the ranking of competitors?","Sova","The ranking of competitors was Neris, Galen, Sova, and Meva"},
 {"The sequence of operations was inspection, calibration, and assembly.","What was fourth from last in the sequence of operations?",NULL,NULL},
 {"The sequence of operations was inspection, calibration, and assembly. The sequence of operations was inspection and calibration.","What was second from last in the sequence of operations?",NULL,NULL},
 {"The sequence of operations was inspection, calibration, and assembly. The sequence of operations was inspection and calibration.","What was third from last in the sequence of operations?",NULL,NULL},
 {"Ivaren and Nolis did not travel to Madrid and Lisbon, respectively.","To what did Nolis not travel?","Lisbon","Ivaren and Nolis did not travel to Madrid and Lisbon, respectively"},
 {"Ivaren and Nolis did not travel to Madrid and Lisbon, respectively.","To where did Ivaren not travel?","Madrid","Ivaren and Nolis did not travel to Madrid and Lisbon, respectively"},
 {"The panels and the frames were not made of pine and steel, respectively.","Of what were the frames not made?","steel","The panels and the frames were not made of pine and steel, respectively"},
 {"Liora and Vemi were not born in 1974 and 1982, respectively.","In which year was Vemi not born?","1982","Liora and Vemi were not born in 1974 and 1982, respectively"},
 {"Ivaren and Nolis did not travel to Madrid and Lisbon, respectively. Nolis traveled to Lisbon.","To what did Nolis not travel?",NULL,NULL},
 {"Ivaren and Nolis traveled to Madrid and Lisbon, respectively.","To what did Nolis not travel?",NULL,NULL},
 {"The panels and the frames were not made of pine and steel, respectively. The frames were made of steel.","Of what were the frames not made?",NULL,NULL},
 {"The ranking of competitors was Neris, Galen, Sova, and Meva.","Was Galen not before Sova in the ranking of competitors?","No","The ranking of competitors was Neris, Galen, Sova, and Meva"},
 {"The ranking of competitors was Neris, Galen, Sova, and Meva.","Was Galen not immediately before Meva in the ranking of competitors?","Yes","The ranking of competitors was Neris, Galen, Sova, and Meva"},
 {"The ranking of competitors was Neris, Galen, Sova, and Meva.","Did Galen not come after Neris in the ranking of competitors?","No","The ranking of competitors was Neris, Galen, Sova, and Meva"},
 {"The ranking of competitors was Neris, Galen, Sova, and Meva.","Did Sova not come immediately after Neris in the ranking of competitors?","Yes","The ranking of competitors was Neris, Galen, Sova, and Meva"},
 {"The ranking of competitors was Neris, Galen, Sova, and Meva. The ranking of competitors was Neris, Sova, Galen, and Meva.","Was Galen not before Sova in the ranking of competitors?",NULL,NULL},
 {"Rolen and Cira did not buy a map and a lamp, respectively.","Who did not buy a lamp?","Cira","Rolen and Cira did not buy a map and a lamp, respectively"},
 {"Rolen and Cira did not buy a map and a lamp, respectively.","Who did not buy a map?","Rolen","Rolen and Cira did not buy a map and a lamp, respectively"},
 {"Nora and Serin were not in the workshop and the garden, respectively.","Who was not in the garden?","Serin","Nora and Serin were not in the workshop and the garden, respectively"},
 {"Rolen and Cira bought a map and a lamp, respectively.","Who did not buy a map?",NULL,NULL},
 {"Rolen and Cira did not buy a map and a lamp, respectively. Rolen bought a map.","Who did not buy a map?",NULL,NULL},
 {"Rolen and Cira did not buy a map and a lamp, respectively. Rolen bought a lamp.","Who did not buy a map?","Rolen","Rolen and Cira did not buy a map and a lamp, respectively"},
 {"Rolen and Cira bought a map and a lamp, respectively. Rolen and Cira did not buy a map and a lamp, respectively.","Who did not buy a lamp?",NULL,NULL},
 {"Nora and Serin were not in the workshop and the garden, respectively. Serin was in the garden.","Who was not in the garden?",NULL,NULL},
 {"The ranking of competitors was Neris, Galen, Sova, and Meva.","Was Galen second in the ranking of competitors?","Yes","The ranking of competitors was Neris, Galen, Sova, and Meva"},
 {"The ranking of competitors was Neris, Galen, Sova, and Meva.","Was Galen first in the ranking of competitors?","No","The ranking of competitors was Neris, Galen, Sova, and Meva"},
 {"The ranking of competitors was Neris, Galen, Sova, and Meva.","Was Galen not 2nd in the ranking of competitors?","No","The ranking of competitors was Neris, Galen, Sova, and Meva"},
 {"The ranking of competitors was Neris, Galen, Sova, and Meva.","Was Meva the last in the ranking of competitors?","Yes","The ranking of competitors was Neris, Galen, Sova, and Meva"},
 {"The ranking of competitors was Neris, Galen, Sova, and Meva. The ranking of competitors was Galen, Neris, Sova, and Meva.","Was Galen second in the ranking of competitors?",NULL,NULL},
 {"Rolen and Cira did not buy a map and a lamp, respectively.","What did Rolen not buy?","a map","Rolen and Cira did not buy a map and a lamp, respectively"},
 {"Rolen and Cira did not buy a map and a lamp, respectively.","What did Cira not buy?","a lamp","Rolen and Cira did not buy a map and a lamp, respectively"},
 {"Nora and Serin were not in the workshop and the garden, respectively.","Where was Serin not?","the garden","Nora and Serin were not in the workshop and the garden, respectively"},
 {"Rolen and Cira bought a map and a lamp, respectively.","What did Rolen not buy?",NULL,NULL},
 {"Rolen and Cira did not buy a map and a lamp, respectively. Rolen and Cira bought a map and a lamp, respectively.","What did Rolen not buy?",NULL,NULL},
 {"Rolen and Cira did not buy a map and a lamp, respectively. Rolen bought a map.","What did Rolen not buy?",NULL,NULL},
 {"Rolen and Cira did not buy a map and a lamp, respectively. Rolen bought a cup.","What did Rolen not buy?","a map","Rolen and Cira did not buy a map and a lamp, respectively"},
 {"The sequence of operations was inspection, calibration, and assembly.","What was two positions after inspection in the sequence of operations?","assembly","The sequence of operations was inspection, calibration, and assembly"},
 {"The sequence of operations was inspection, calibration, and assembly.","What came 2 entries before assembly in the sequence of operations?","inspection","The sequence of operations was inspection, calibration, and assembly"},
 {"The sequence of operations was inspection, calibration, and assembly.","What was one place after calibration in the sequence of operations?","assembly","The sequence of operations was inspection, calibration, and assembly"},
 {"The sequence of operations was inspection, calibration, and assembly.","What was three positions after inspection in the sequence of operations?",NULL,NULL},
 {"The sequence of operations was inspection, calibration, and assembly. The sequence of operations was inspection and assembly.","What was two positions after inspection in the sequence of operations?",NULL,NULL},
 {"Rolen and Cira did not buy a map and a lamp, respectively.","Did Rolen buy a map?","No","Rolen and Cira did not buy a map and a lamp, respectively"},
 {"Rolen and Cira did not buy a map and a lamp, respectively.","Did Cira not buy a lamp?","Yes","Rolen and Cira did not buy a map and a lamp, respectively"},
 {"Rolen and Cira did not buy a map and a lamp, respectively.","Did Cira buy a map?",NULL,NULL},
 {"Rolen and Cira did not buy a map and a lamp, respectively.","What did Rolen buy?",NULL,NULL},
 {"Rolen and Cira bought a map and a lamp, respectively. Rolen and Cira did not buy a map and a lamp, respectively.","What did Rolen buy?",NULL,NULL},
 {"Rolen and Cira did not buy a map and a lamp, respectively. Rolen and Cira bought a map and a lamp, respectively.","Did Rolen buy a map?",NULL,NULL},
 {"Rolen and Cira did not buy a map and a lamp, respectively. Rolen bought a map.","Did Rolen buy a map?",NULL,NULL},
 {"Rolen and Cira were not in the workshop and the garden, respectively.","Was Cira in the garden?","No","Rolen and Cira were not in the workshop and the garden, respectively"},
 {"The sequence of operations was inspection, calibration, and assembly.","How many positions apart were inspection and assembly in the sequence of operations?","2","The sequence of operations was inspection, calibration, and assembly"},
 {"The sequence of operations was inspection, calibration, and assembly.","How many places apart were assembly and inspection in the sequence of operations?","2","The sequence of operations was inspection, calibration, and assembly"},
 {"The sequence of operations was inspection, calibration, and assembly.","How many entries were there from inspection through assembly in the sequence of operations?","3","The sequence of operations was inspection, calibration, and assembly"},
 {"The sequence of operations was inspection, calibration, and assembly.","How many items were there from calibration through assembly in the sequence of operations?","2","The sequence of operations was inspection, calibration, and assembly"},
 {"The sequence of operations was inspection, calibration, and assembly.","How many entries were there from assembly through inspection in the sequence of operations?",NULL,NULL},
 {"The sequence of operations was inspection, calibration, and assembly. The sequence of operations was inspection and assembly.","How many positions apart were inspection and assembly in the sequence of operations?",NULL,NULL},
 {"All the technicians except Varo and Evara repaired the instrument.","How many technicians did not repair the instrument?","2","All the technicians except Varo and Evara repaired the instrument"},
 {"Everybody except Goria was present.","How many people were not present?","1","Everybody except Goria was present"},
 {"All the technicians except Varo and Evara repaired the instrument. Evara repaired the instrument.","How many technicians did not repair the instrument?",NULL,NULL},
 {"Halene, Torin, and Meru visited Milan, Riga, and Oslo, respectively.","Which person visited Riga?","Torin","Halene, Torin, and Meru visited Milan, Riga, and Oslo, respectively"},
 {"Nora and Serin were in the workshop and the garden, respectively.","Which person was in the garden?","Serin","Nora and Serin were in the workshop and the garden, respectively"},
 {"Halene, Torin, and Meru visited Milan, Riga, and Oslo, respectively. Meru visited Riga.","Which person visited Riga?",NULL,NULL},
 {"The sequence of operations was inspection, calibration, and assembly.","How many entries were before assembly in the sequence of operations?","2","The sequence of operations was inspection, calibration, and assembly"},
 {"The sequence of operations was inspection, calibration, and assembly.","How many items were after inspection in the sequence of operations?","2","The sequence of operations was inspection, calibration, and assembly"},
 {"The sequence of operations was inspection, calibration, and assembly.","How many entries were before inspection in the sequence of operations?","0","The sequence of operations was inspection, calibration, and assembly"},
 {"The sequence of operations was inspection, calibration, and assembly.","How many items were after assembly in the sequence of operations?","0","The sequence of operations was inspection, calibration, and assembly"},
 {"The sequence of operations was inspection, calibration, and assembly.","How many entries were after calibration in the sequence of operations?","1","The sequence of operations was inspection, calibration, and assembly"},
 {"The sequence of operations was inspection, calibration, and assembly. The sequence of operations was inspection and assembly.","How many entries were before assembly in the sequence of operations?",NULL,NULL},
 {"Liora and Vemi were born in 1974 and 1982, respectively.","In what year was Liora born?","1974","Liora and Vemi were born in 1974 and 1982, respectively"},
 {"Liora and Vemi were born in 1974 and 1982, respectively.","Which year was Vemi born?","1982","Liora and Vemi were born in 1974 and 1982, respectively"},
 {"Liora and Vemi were born in 1974 and 1982, respectively.","What year was Liora born?","1974","Liora and Vemi were born in 1974 and 1982, respectively"},
 {"The sequence of operations was inspection, calibration, and assembly.","How many entries were between inspection and assembly in the sequence of operations?","1","The sequence of operations was inspection, calibration, and assembly"},
 {"The sequence of operations was inspection, calibration, and assembly.","How many items were between assembly and inspection in the sequence of operations?","1","The sequence of operations was inspection, calibration, and assembly"},
 {"The sequence of operations was inspection, calibration, and assembly.","How many entries were between inspection and calibration in the sequence of operations?","0","The sequence of operations was inspection, calibration, and assembly"},
 {"The sequence of operations was inspection, calibration, and assembly.","Did inspection come immediately before calibration in the sequence of operations?","Yes","The sequence of operations was inspection, calibration, and assembly"},
 {"The sequence of operations was inspection, calibration, and assembly.","Did inspection come immediately before assembly in the sequence of operations?","No","The sequence of operations was inspection, calibration, and assembly"},
 {"The sequence of operations was inspection, calibration, and assembly.","Was assembly immediately after calibration in the sequence of operations?","Yes","The sequence of operations was inspection, calibration, and assembly"},
 {"The sequence of operations was inspection, calibration, and assembly.","Was inspection immediately after calibration in the sequence of operations?","No","The sequence of operations was inspection, calibration, and assembly"},
 {"The sequence of operations was inspection, calibration, and assembly. The sequence of operations was inspection and assembly.","How many entries were between inspection and assembly in the sequence of operations?",NULL,NULL},
 {"The sequence of operations was inspection, calibration, and assembly. The sequence of operations was inspection and assembly.","Did inspection come immediately before assembly in the sequence of operations?",NULL,NULL},

 {"Ivaren and Nolis traveled to Madrid and Lisbon, respectively.","To what did Nolis travel?","Lisbon","Ivaren and Nolis traveled to Madrid and Lisbon, respectively"},
 {"The panels and the frames were made of pine and steel, respectively.","Of what were the frames made?","steel","The panels and the frames were made of pine and steel, respectively"},
 {"Liora and Vemi were born in 1974 and 1982, respectively.","In which year was Vemi born?","1982","Liora and Vemi were born in 1974 and 1982, respectively"},
 {"The sequence of operations was inspection, calibration, and assembly.","What was the position of assembly in the sequence of operations?","third","The sequence of operations was inspection, calibration, and assembly"},
 {"The sequence of operations was inspection, calibration, and assembly.","How many entries were in the sequence of operations?","3","The sequence of operations was inspection, calibration, and assembly"},
 {"The sequence of operations was inspection, calibration, and assembly.","Did inspection come before assembly in the sequence of operations?","Yes","The sequence of operations was inspection, calibration, and assembly"},
 {"The sequence of operations was inspection, calibration, and assembly.","Did assembly come before inspection in the sequence of operations?","No","The sequence of operations was inspection, calibration, and assembly"},
 {"The sequence of operations was inspection, calibration, and assembly. The sequence of operations was assembly, calibration, and inspection.","Did inspection come before assembly in the sequence of operations?",NULL,NULL},
 {"Rolen and Cira bought a map and a lamp, respectively.","What did Rolen buy?","a map","Rolen and Cira bought a map and a lamp, respectively"},
 {"Neria and Loran received a copper plate and a wooden box, respectively.","What did Loran receive?","a wooden box","Neria and Loran received a copper plate and a wooden box, respectively"},
 {"Halene, Torin, and Meru visited Milan, Riga, and Oslo, respectively.","Who visited Riga?","Torin","Halene, Torin, and Meru visited Milan, Riga, and Oslo, respectively"},
 {"Ivaren and Nolis traveled to Madrid and Lisbon, respectively.","Where did Nolis travel?","Lisbon","Ivaren and Nolis traveled to Madrid and Lisbon, respectively"},
 {"Liora and Vemi were born in 1974 and 1982, respectively.","When was Vemi born?","1982","Liora and Vemi were born in 1974 and 1982, respectively"},
 {"Rolen and Cira bought a map and a lamp, respectively.","Did Rolen buy a map?","Yes","Rolen and Cira bought a map and a lamp, respectively"},
 {"Rolen and Cira bought a map and a lamp, respectively.","Did Rolen buy a lamp?",NULL,NULL},
 {"Rolen and Cira bought a map and a lamp, respectively. Rolen did not buy a map.","Did Rolen buy a map?",NULL,NULL},
 {"Everybody except Goria was present.","Who was not present?","Goria","Everybody except Goria was present"},
 {"Everyone except Evara attended the rehearsal.","Did Evara attend the rehearsal?","No","Everyone except Evara attended the rehearsal"},
 {"All the technicians except Varo and Evara repaired the instrument.","Who did not repair the instrument?","Varo and Evara","All the technicians except Varo and Evara repaired the instrument"},
 {"Except for Evara, everyone attended the rehearsal.","Who did not attend the rehearsal?","Evara","Except for Evara, everyone attended the rehearsal"},
 {"Everyone except Evara attended the rehearsal. Evara attended the rehearsal.","Did Evara attend the rehearsal?",NULL,NULL},
 {"Everyone except Evara attended the rehearsal.","Did Nela attend the rehearsal?",NULL,NULL},
 {"The sequence of operations was inspection, calibration, and assembly.","What came second in the sequence of operations?","calibration","The sequence of operations was inspection, calibration, and assembly"},
 {"The ranking of competitors was Neris, Galen, Sova, and Meva.","Who came immediately before Sova in the ranking of competitors?","Galen","The ranking of competitors was Neris, Galen, Sova, and Meva"},
 {"The sequence of operations was inspection, calibration, and assembly.","What position was assembly in the sequence of operations?","third","The sequence of operations was inspection, calibration, and assembly"},
 {"The order of rooms is the hall, the workshop, and the office.","What comes after the hall in the order of rooms?",NULL,NULL},
 {"The order of rooms is the hall, the workshop, and the office. The order of rooms is the hall, the office, and the workshop.","What is second in the order of rooms?",NULL,NULL}
};
static const char*ordinary_surface(const char*s){
    if(!s)return "";
    if(!strncmp(s,"the ",4))return s+4;
    if(!strncmp(s,"an ",3))return s+3;
    if(!strncmp(s,"a ",2))return s+2;
    return s;
}
static bool check_ordinary(MdChat*c,const OrdinaryCase*t){
    ChatBuf input={0};MdChatReply reply={0};size_t before=c->turn_count;
    bool ok=cb_fmt(&input,"Passage: %s\nQuestion: %s",t->body,t->question)&&md_chat_turn(c,input.s,&reply);
    bool proof=false;const ResultSet*accepted=&c->reading_index.accepted;
    if(t->answer)for(size_t j=0;j<accepted->n;j++){
        const ResultItem*x=accepted->items+j;
        if(x->kind!=RESULT_SOURCE_ANSWER||!x->supplied||!x->subject||!chat_equal(x->subject,t->question)||!x->value||!x->document)continue;
        bool same=chat_equal(ordinary_surface(x->value),ordinary_surface(t->answer))||
            (chat_equal(t->answer,"Yes")&&chat_equal(x->value,"一致"))||
            (chat_equal(t->answer,"No")&&chat_equal(x->value,"反証"));
        if(same&&strstr(x->document,t->proof)&&strstr(t->body,t->proof))proof=true;
    }
    /* The retained history is a bounded ring-like window, not a lifetime
       turn counter. Keep checking the exact appended input and answer
       even after the oldest entry has been evicted. */
    const size_t capacity=sizeof c->history/sizeof c->history[0];
    const size_t expected=before<capacity?before+1:capacity;
    bool appended=c->turn_count==expected&&expected>0&&
        c->history[expected-1].input&&c->history[expected-1].answer&&
        !strcmp(c->history[expected-1].input,input.s)&&
        reply.text&&!strcmp(c->history[expected-1].answer,reply.text);
    bool good=ok&&reply.decision_actions&&!reply.web_searches&&appended&&
        (t->answer?reply.resolved&&chat_equal(ordinary_surface(reply.text),ordinary_surface(t->answer))&&proof&&accepted->complete:!reply.resolved&&!accepted->n);
    if(!good)printf("FAIL ordinary | %s | %s -> %s (expected %s), proof=%d, resolved=%d, decision=%zu, document=%s\n",
                    t->body,t->question,reply.text?reply.text:"(none)",t->answer?t->answer:"(unresolved)",proof,reply.resolved,reply.decision_actions,
                    accepted->n&&accepted->items[0].document?accepted->items[0].document:"(none)");
    free(input.s);md_chat_reply_free(&reply);return good;
}
int main(void){
    static const Provider providers[]={reading_growth_respective,reading_growth_exception,reading_growth_ordinal};
    static const Scope scope[]={reading_growth_respective_scope,reading_growth_exception_scope,reading_growth_ordinal_scope};
    Knowledge k={0};assert(kb_open(&k,"data/knowledge.tsv","data/vocabulary.tsv",NULL));
    size_t pass=0,groups[3]={0},total[3]={0},applicable=0,scope_total=0;
    for(size_t j=0;j<sizeof cases/sizeof*cases;j++){
        const Case*c=cases+j;ReadIndex i={0};Evidence e={0};bool polar=false;
        bool ok=providers[c->kind](&k,c->body,&i,c->question,&e,&polar);
        bool good=ok&&(c->answer?(e.n==1&&polar==c->polar&&chat_equal(e.e[0].value,c->answer)&&
            reading_raw_proof_valid(c->body,&e)&&strstr(c->proof,e.e[0].document)!=NULL):!e.n&&!polar);
        if(!good)printf("FAIL %zu provider %u | %s | %s -> %s (expected %s) polar=%d proof=%s\n",
             j+1,c->kind,c->body,c->question,e.n?e.e[0].value:"(none)",c->answer?c->answer:"(none)",polar,e.n?e.e[0].document:"(none)");
        pass+=good;groups[c->kind]+=good;total[c->kind]++;evidence_free(&e);
        if(c->answer){
            bool scoped=scope[c->kind](&k,c->body,c->question);scope_total++;applicable+=scoped;
            if(!scoped)printf("FAIL applicability: %s | %s\n",c->body,c->question);
        }
    }
    printf("Growth respective %zu/%zu; exception %zu/%zu; ordinal %zu/%zu; total %zu/%zu\n",
           groups[0],total[0],groups[1],total[1],groups[2],total[2],pass,sizeof cases/sizeof*cases);
    for(size_t j=0;j<sizeof scopes/sizeof*scopes;j++){
        const ScopeCase*t=scopes+j;bool got=scope[t->kind](&k,t->body,t->question);
        bool good=got==t->expected;applicable+=good;scope_total++;
        if(!good)printf("FAIL scope: %s | %s -> %d, expected %d\n",t->body,t->question,got,t->expected);
    }
    printf("Growth semantic applicability: %zu/%zu\n",applicable,scope_total);
    kb_close(&k);
    MdChatConfig cfg={"data/knowledge.tsv","data/vocabulary.tsv",NULL,false,NULL,MD_WEB_AUTO};
    MdChat*c=md_chat_open(&cfg);if(!c)return 2;
    size_t opass=0;for(size_t j=0;j<sizeof ordinary/sizeof*ordinary;j++)opass+=check_ordinary(c,ordinary+j);
    printf("Growth semantic ordinary entry: %zu/%zu\n",opass,sizeof ordinary/sizeof*ordinary);
    md_chat_close(c);return pass==sizeof cases/sizeof*cases&&applicable==scope_total&&opass==sizeof ordinary/sizeof*ordinary?0:1;
}
