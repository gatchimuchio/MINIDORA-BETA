/* SPDX-License-Identifier: Apache-2.0 */
#include "../src/chat_internal.h"
#include <assert.h>
typedef bool (*Provider)(const Knowledge*,const char*,const ReadIndex*,const char*,Evidence*,bool*);
bool reading_growth_ratio(const Knowledge*,const char*,const ReadIndex*,const char*,Evidence*,bool*);
bool reading_growth_partwhole(const Knowledge*,const char*,const ReadIndex*,const char*,Evidence*,bool*);
bool reading_raw_proof_valid(const char*,const Evidence*);
typedef struct {unsigned provider;const char*body,*question,*expected;} Case;
static const Case cases[]={
 {0,"Reva collected 30 shells. Nalin collected 12 shells.","How many times as many shells did Reva collect as Nalin?","2.5"},
 {0,"Reva collected 30 shells. Nalin collected 12 shells.","What percentage more shells did Reva collect than Nalin?","150%"},
 {0,"Reva collected 30 shells. Nalin collected 12 shells.","What percentage fewer shells did Nalin collect than Reva?","60%"},
 {0,"Reva collected 30 shells. Nalin collected 12 shells.","What percent more shells did Reva collect than Nalin did?","150%"},
 {0,"Reva collected three shells. Nalin collected two shells.","How many times as many shells did Reva collect as Nalin?","1.5"},
 {0,"Reva collected one shell. Nalin collected three shells.","How many times as many shells did Reva collect as Nalin?","1/3"},
 {0,"Reva collected 1 shell. Nalin collected 3 shells.","How many times as many shells did Reva collect as Nalin?","1/3"},
 {0,"Reva collected 1,200 shells. Nalin collected 800 shells.","What percentage more shells did Reva collect than Nalin?","50%"},
 {0,"Reva collected one hundred and twenty shells. Nalin collected eighty shells.","What percentage more shells did Reva collect than Nalin?","50%"},
 {0,"Reva collects forty shells. Nalin collects twenty shells.","How many times as many shells does Reva collect as Nalin?","2"},
 {0,"The divers collect 40 shells. The hikers collect 20 shells.","How many times as many shells do the divers collect as the hikers?","2"},
 {0,"Reva collected 12 blue shells. Nalin collected 6 blue shells.","How many times as many blue shells did Reva collect as Nalin?","2"},
 {0,"Reva collected 12 shells. Nalin collected 12 shells.","What percentage fewer shells did Reva collect than Nalin?","0%"},
 {0,"Reva collected 0 shells. Nalin collected 12 shells.","What percentage fewer shells did Reva collect than Nalin?","100%"},
 {0,"Reva collected 12 shells. Nalin collected 0 shells.","How many times as many shells did Reva collect as Nalin?",NULL},
 {0,"Reva collected 12 shells. Nalin collected 6 shells.","What percent fewer shells did Reva collect than Nalin?",NULL},
 {0,"Reva collected 12 blue shells. Nalin collected 6 red shells.","How many times as many blue shells did Reva collect as Nalin?",NULL},
 {0,"Reva collected 12 shells. Nalin collected 6 stones.","How many times as many shells did Reva collect as Nalin?",NULL},
 {0,"Reva collected 12 shells. Nalin lost 6 shells.","How many times as many shells did Reva collect as Nalin?",NULL},
 {0,"Reva collected 12 shells. Nalin collects 6 shells.","How many times as many shells did Reva collect as Nalin?",NULL},
 {0,"Reva collected 12 shells. Nalin collected about 6 shells.","How many times as many shells did Reva collect as Nalin?",NULL},
 {0,"Reva collected 12 shells. Nalin collected 6 shells. Nalin collected 8 shells.","How many times as many shells did Reva collect as Nalin?",NULL},
 {0,"Reva collected 12 shells. Nalin collected 6 shells. Nalin did not collect 6 shells.","How many times as many shells did Reva collect as Nalin?",NULL},
 {0,"Reva collected 12 shells. Nalin might collect 6 shells.","How many times as many shells did Reva collect as Nalin?",NULL},
 {0,"Reva collected 12 shells. \"Nalin collected 6 shells.\"","How many times as many shells did Reva collect as Nalin?",NULL},
 {0,"Reva collected 12 shells. If Nalin collected 6 shells, they would leave.","How many times as many shells did Reva collect as Nalin?",NULL},
 {0,"Reva collected 12 shells. Nalin collected 6.5 shells.","How many times as many shells did Reva collect as Nalin?",NULL},
 {0,"Reva collected 12 shells. Nalin collected -6 shells.","How many times as many shells did Reva collect as Nalin?",NULL},
 {0,"Reva collected 1000000000001 shells. Nalin collected 6 shells.","How many times as many shells did Reva collect as Nalin?",NULL},
 {0,"Reva collected 12 shells. Nalin collected 6 shells.","How many times as many shells did Reva collect as Reva?",NULL},
 {1,"12 of the 30 visitors were adults.","What percentage of the visitors were adults?","40%"},
 {1,"12 out of 30 visitors were adults.","What percent of the visitors were adults?","40%"},
 {1,"Of the 30 visitors, 12 were adults.","What percentage of the visitors were adults?","40%"},
 {1,"Of thirty visitors, twelve were adults.","What fraction of the visitors were adults?","2/5"},
 {1,"Twelve of thirty visitors were adults.","What proportion of the visitors were adults?","0.4"},
 {1,"12 of the 30 visitors were adults.","What fraction of visitors were adults?","2/5"},
 {1,"3 out of 8 boxes are empty.","What percentage of the boxes are empty?","37.5%"},
 {1,"Of 3 boxes, 1 is empty.","What percentage of boxes are empty?","100/3%"},
 {1,"Of 3 boxes, 1 was empty.","What percentage of boxes were empty?","100/3%"},
 {1,"1 of 3 boxes was empty.","What percentage of boxes were empty?","100/3%"},
 {1,"0 of 20 packages were damaged.","What percent of packages were damaged?","0%"},
 {1,"20 of 20 packages were damaged.","What percent of packages were damaged?","100%"},
 {1,"25 of 20 packages were damaged.","What percent of packages were damaged?",NULL},
 {1,"0 of 0 packages were damaged.","What percent of packages were damaged?",NULL},
 {1,"Of the 2,000 baskets, 500 were full.","What percentage of the baskets were full?","25%"},
 {1,"1 of 5 packages was damaged. 2 of 5 packages were damaged.","What percent of packages were damaged?",NULL},
 {1,"1 of 5 packages was damaged. 1 of 5 parcels was damaged.","What percent of packages were damaged?","20%"},
 {1,"Approximately 10 of 20 packages were damaged.","What percent of packages were damaged?",NULL},
 {1,"10 of 20 packages were not damaged.","What percent of packages were damaged?",NULL},
 {1,"10 of 20 packages might be damaged.","What percent of packages are damaged?",NULL},
 {1,"Sam claimed that 10 of 20 packages were damaged.","What percent of packages were damaged?",NULL},
 {1,"10 of 20 packages were damaged.","What percent of packages are damaged?",NULL},
 {1,"10 of 20 packages were damaged.","What percent of crates were damaged?",NULL},
 {1,"10 of 20 packages were damaged.","What percent of packages were missing?",NULL},
 {1,"10 of 20 packages were damaged and three were lost.","What percent of packages were damaged?",NULL},
 {1,"10 of 20 packages were damaged.","How many packages were damaged?",NULL},

 {0,"Reva collected a total of 30 shells. Nalin collected 12 shells in total.","What percentage more shells did Reva collect than Nalin?","150%"},
 {0,"Reva collected 30 shells altogether. Nalin collected a dozen shells.","How many times as many shells did Reva collect as Nalin?","2.5"},
 {0,"Reva collected two dozen shells. Nalin collected a dozen shells.","What percentage more shells did Reva collect than Nalin?","100%"},
 {0,"Reva collected a total of two dozen shells. Nalin collected 6 shells in total.","What percentage fewer shells did Nalin collect than Reva?","75%"},
 {0,"Reva collected dozens of shells. Nalin collected a dozen shells.","How many times as many shells did Reva collect as Nalin?",NULL},
 {0,"Reva collected a total of 30 shells. Nalin collected a total of 12 stones.","What percentage more shells did Reva collect than Nalin?",NULL},
 {0,"Reva collected two dozen shells. Nalin collected about a dozen shells.","What percentage more shells did Reva collect than Nalin?",NULL},
 {0,"Reva collected a dozen shells. Reva collected 15 shells. Nalin collected 6 shells.","What percentage more shells did Reva collect than Nalin?",NULL},
 {0,"Reva collected a total, of 30 shells. Nalin collected 12 shells.","What percentage more shells did Reva collect than Nalin?",NULL},
 {1,"Out of the 30 visitors, 12 were adults.","What percentage of the visitors were adults?","40%"},
 {1,"Among 20 packages, 5 were damaged.","What fraction of packages were damaged?","1/4"},
 {1,"Out of 8 boxes, 3 are empty.","What percentage of all boxes are empty?","37.5%"},
 {1,"12 of the 30 visitors arrived.","What percentage of the visitors arrived?","40%"},
 {1,"Among 20 visitors, 5 departed.","What fraction of the visitors departed?","1/4"},
 {1,"Out of 8 runners, 6 finished.","What proportion of all runners finished?","0.75"},
 {1,"Among 20 visitors, 5 departed. 6 of 20 visitors departed.","What percentage of visitors departed?",NULL},
 {1,"12 of 30 visitors arrived.","What percentage of the visitors departed?",NULL},
 {1,"12 of 30 visitors arrived.","What percentage of the visitors arrive?",NULL},
 {1,"Among 20 visitors 5 departed.","What fraction of the visitors departed?",NULL},
 {1,"If 12 of 30 visitors arrived, the event would begin.","What percentage of the visitors arrived?",NULL},
 {1,"Out of 8 runners, 9 finished.","What proportion of all runners finished?",NULL},

 {0,"Mira collected 36 shells. Dev collected 24 shells.","By what percentage did Mira collect more shells than Dev?","50%"},
 {0,"Mira collected 36 shells. Dev collected 24 shells.","By what percent did Dev collect fewer shells than Mira did?","100/3%"},
 {0,"Mira collected 36 shells. Dev collected 24 shells.","What percentage more shells did Mira collect compared with Dev?","50%"},
 {0,"Mira collects 36 shells. Dev collects 24 shells.","What percentage fewer shells does Dev collect compared to Mira?","100/3%"},
 {0,"Mira collected 36 shells. Dev collected 24 stones.","By what percent did Mira collect more shells than Dev?",NULL},
 {0,"Mira collected 36 shells. Dev collected 24 shells.","By what percent did Dev collect more shells than Mira?",NULL},
 {0,"Mira collected 36 shells. Dev collects 24 shells.","By what percentage did Mira collect more shells than Dev?",NULL},
 {0,"Mira collected 36 shells. Dev collected 24 shells. Dev collected 30 shells.","What percentage more shells did Mira collect compared with Dev?",NULL},
 {0,"Mira collected 36 shells. Dev collected 24 shells.","What percentage more shells did Mira collect compared Dev?",NULL},
 {1,"12 out of a total of 48 visitors were adults.","What percentage of the visitors were adults?","25%"},
 {1,"Of a total of 48 visitors, 12 were adults.","What portion of visitors were adults?","1/4"},
 {1,"Of 20 staff, 5 were absent.","What percent of the staff was absent?","25%"},
 {1,"Of 20 staff, 5 are absent.","What percent of the staff is absent?","25%"},
 {1,"Among a total of 20 runners, 5 finished.","What portion of the runners finished?","1/4"},
 {1,"Of a total, of 48 visitors, 12 were adults.","What percentage of the visitors were adults?",NULL},
 {1,"12 out of a total of 48 visitors were adults. 15 out of 48 visitors were adults.","What percentage of the visitors were adults?",NULL},
 {1,"Of 20 staff, 5 were absent.","What percent of the staff is absent?",NULL},
 {1,"Of a total of 48 visitors, 50 were adults.","What portion of visitors were adults?",NULL},
 {0,"Neri collected 24 shells. Mira collected 9 shells.","How many more shells did Neri collect than Mira?","15"},
 {0,"Neri collected 24 shells. Mira collected 9 shells.","How many fewer shells did Mira collect than Neri did?","15"},
 {0,"Neri collects 24 shells. Mira collects 0 shells.","How many more shells does Neri collect than Mira?","24"},
 {0,"Neri collected 8 shells. Mira collected 8 shells.","How many fewer shells did Mira collect than Neri?","0"},
 {0,"Neri collected 24 shells. Mira collected 9 shells.","How many fewer shells did Neri collect than Mira?",NULL},
 {0,"Neri collected 24 shells. Mira collected 9 stones.","How many more shells did Neri collect than Mira?",NULL},
 {0,"Neri collected 24 shells. Mira collected 9 shells. Mira collected 10 shells.","How many more shells did Neri collect than Mira?",NULL},
 {0,"Neri collected 24 shells. Mira collects 9 shells.","How many more shells did Neri collect than Mira?",NULL},
 {1,"6 of 24 visitors collected shells.","What percentage of the visitors collected shells?","25%"},
 {1,"Among 24 visitors, 6 collected shells.","What fraction of visitors collected shells?","1/4"},
 {1,"Out of 20 visitors, 5 collected blue shells.","What proportion of all visitors collected blue shells?","0.25"},
 {1,"6 of 24 visitors collected shells.","What percentage of visitors collected stones?",NULL},
 {1,"6 of 24 visitors collected shells.","What percentage of visitors collect shells?",NULL},
 {1,"6 of 24 visitors collected shells. 8 of 24 visitors collected shells.","What percentage of visitors collected shells?",NULL},
 {1,"6 of 24 visitors collected shells.","What percentage of visitors collected blue shells?",NULL},
 {1,"If 6 of 24 visitors collected shells, the event would begin.","What percentage of visitors collected shells?",NULL},
 {1,"6 of 24 visitors collected shells and stones.","What percentage of visitors collected shells?",NULL},
 {1,"6 of 24 visitors collected shells.","What percentage of visitors collected shells yesterday?",NULL},
 {0,"Neri collected 24 shells. Mira collected 9 shells.","How many more shells did Neri collect than did Mira?","15"},
 {0,"Neri collected 24 shells. Mira collected 12 shells.","How many times as many shells did Neri collect as did Mira?","2"},
 {0,"Neri collected 24 shells. Mira collected 12 shells.","By what percentage did Neri collect more shells than did Mira?","100%"},
 {0,"Neri collects 24 shells. Mira collects 12 shells.","What percentage fewer shells does Mira collect than does Neri?","50%"},
 {0,"Neri did collect 24 shells. Mira collected 12 shells.","How many more shells did Neri collect than Mira?","12"},
 {0,"Neri collected 24 shells. Mira did collect 12 shells.","How many times as many shells did Neri collect as Mira?","2"},
 {0,"Neri collects 24 shells. Mira does collect 12 shells.","How many more shells does Neri collect than Mira?","12"},
 {0,"Neri collected 24 shells. Mira collected 12 shells.","How many more shells did Neri collect than does Mira?",NULL},
 {0,"Neri collected 24 shells. Mira collected 12 shells.","How many more shells did Neri collect than did Mira did?",NULL},
 {0,"Neri did collect 24 shells. Mira did not collect 12 shells.","How many more shells did Neri collect than Mira?",NULL},
 {0,"Neri collected 24 shells. Mira does collect 12 shells.","How many more shells did Neri collect than Mira?",NULL},
 {0,"Neri did collect 24 shells. Neri collected 25 shells. Mira collected 12 shells.","How many more shells did Neri collect than Mira?",NULL},
 {1,"6 of 24 visitors collect shells.","What percentage of the visitors collect shells?","25%"},
 {1,"Among 24 visitors, 6 collect shells.","What fraction of visitors collect shells?","1/4"},
 {1,"Out of 20 visitors, 5 collect blue shells.","What proportion of all visitors collect blue shells?","0.25"},
 {1,"12 of 30 visitors arrive.","What percentage of the visitors arrive?","40%"},
 {1,"6 of 24 visitors collect shells.","What percentage of visitors collected shells?",NULL},
 {1,"6 of 24 visitors collect shells.","What percentage of visitors collect stones?",NULL},
 {1,"6 of 24 visitors collect shells. 8 of 24 visitors collect shells.","What percentage of visitors collect shells?",NULL},
 {1,"If 6 of 24 visitors collect shells, the event begins.","What percentage of visitors collect shells?",NULL},
 {1,"6 of 24 visitors collect shells and stones.","What percentage of visitors collect shells?",NULL},
 {1,"6 of 24 visitors collect shells.","What percentage of visitors collect blue shells?",NULL},

 {0,"Ari collected 17 stones. Bo collected 8 stones.","By how many did Ari collect more stones than Bo?","9"},
 {0,"Ari collected 17 stones. Bo collected 8 stones.","By how many did Bo collect fewer stones than did Ari?","9"},
 {0,"Ari collects 17 stones. Bo collects 8 stones.","By how many does Ari collect more stones compared with Bo?","9"},
 {0,"Ari collected 17 stones. Bo collected 0 stones.","By how many did Ari collect more stones than Bo?","17"},
 {0,"Ari collected 17 stones. Bo collected 8 stones.","By what percent did Ari collect more stones compared to Bo?","112.5%"},
 {0,"Ari collected 17 stones. Bo collected 8 shells.","By how many did Ari collect more stones than Bo?",NULL},
 {0,"Ari collected 17 stones. Bo collected 8 stones.","By how many did Bo collect more stones than Ari?",NULL},
 {0,"Ari collected 17 stones. Bo collected 8 stones.","By how many did Ari collect more stones than does Bo?",NULL},
 {0,"Ari collected 17 stones. Bo collected 8 stones. Bo collected 9 stones.","By how many did Ari collect more stones than Bo?",NULL},
 {1,"6 of 24 workers collected red stones.","What fraction of workers collected red stones?","1/4"},
 {1,"Of 40 students, 10 collect green shells.","What percentage of students collect green shells?","25%"},
 {1,"Out of 40 students, 10 collect green shells.","What proportion of all students collect green shells?","0.25"},
 {1,"Of 40 students, 10 collected green shells.","What percentage of students collected green shells?","25%"},
 {1,"10 of 40 students collect green shells. 12 of 40 students collect green shells.","What percentage of students collect green shells?",NULL},
 {1,"10 of 40 students collect green shells.","What percentage of students collect red shells?",NULL},
 {1,"10 of 40 students collected green shells.","What percentage of students collect green shells?",NULL},
 {1,"10 of 40 students collect shells.","What percentage of students collect green shells?",NULL},
 {1,"10 of 40 students collect green shells and stones.","What percentage of students collect green shells?",NULL},
 {1,"Of 40 students, 0 collect green shells.","What percentage of students collect green shells?","0%"},

 {0,"Ari collected 17 stones. Bo collected 8 stones.","How many stones more did Ari collect than Bo?","9"},
 {0,"Ari collected 17 stones. Bo collected 8 stones.","How many stones fewer did Bo collect than Ari?","9"},
 {0,"Ari collected 17 stones. Bo collected 8 stones.","What percentage stones more did Ari collect than Bo?","112.5%"},
 {0,"Ari collected 17 stones. Bo collected 8 stones.","How many more stones did Ari collect than Bo did collect?","9"},
 {0,"Ari collected 17 stones. Bo collected 8 stones.","By how many did Ari collect more stones than Bo did collect?","9"},
 {0,"Ari collected 17 stones. Bo collected 8 stones.","How many more stones did Ari collect than Bo did sell?",NULL},
 {0,"Ari collected 17 stones. Bo collected 8 stones.","How many more stones did Ari collect than Bo does collect?",NULL},
 {0,"Ari collected 17 stones. Bo collected 8 shells.","How many stones more did Ari collect than Bo?",NULL},
 {0,"Ari collected 17 stones. Bo collected 8 stones.","How many stones less did Bo collect than Ari?",NULL},
 {1,"There were 24 visitors, of whom 6 collected shells.","What percentage of visitors collected shells?","25%"},
 {1,"There were 24 visitors, 6 of whom collected shells.","What fraction of visitors collected shells?","1/4"},
 {1,"40 students in total, of whom 10 collect green shells.","What percentage of students collect green shells?","25%"},
 {1,"There were 20 packages, of which 5 were damaged.","What percentage of packages were damaged?","25%"},
 {1,"20 packages, 5 of which were damaged.","What portion of packages were damaged?","1/4"},
 {1,"There were 24 visitors of whom 6 collected shells.","What percentage of visitors collected shells?",NULL},
 {1,"There were 24 visitors, of whom 6 collected shells.","What percentage of visitors collected stones?",NULL},
 {1,"There were 24 visitors, of whom 6 collected shells. 8 of 24 visitors collected shells.","What percentage of visitors collected shells?",NULL},
 {1,"There were 24 visitors, of whom 26 collected shells.","What percentage of visitors collected shells?",NULL},
 {1,"There were 24 visitors, of whom 6 collected shells.","What percentage of students collected shells?",NULL},
};
typedef struct {const char*input,*expected,*proof_a,*proof_b;} RuntimeCase;
static const RuntimeCase ordinary[]={
 {"Passage: Reva collected 30 shells. Nalin collected 12 shells.\nQuestion: How many times as many shells did Reva collect as Nalin?","2.5","Reva collected 30 shells","Nalin collected 12 shells"},
 {"Passage: Reva collected 30 shells. Nalin collected 12 shells.\nQuestion: What percentage more shells did Reva collect than Nalin?","150%","Reva collected 30 shells","Nalin collected 12 shells"},
 {"Passage: Reva collected 30 shells. Nalin collected 12 shells.\nQuestion: What percentage fewer shells did Nalin collect than Reva?","60%","Reva collected 30 shells","Nalin collected 12 shells"},
 {"Passage: 12 of the 30 visitors were adults.\nQuestion: What percentage of the visitors were adults?","40%","12 of the 30 visitors were adults",NULL},
 {"Passage: Of the 30 visitors, 12 were adults.\nQuestion: What fraction of the visitors were adults?","2/5","Of the 30 visitors, 12 were adults",NULL},
 {"Passage: Reva collected 12 shells. Nalin collected 0 shells.\nQuestion: How many times as many shells did Reva collect as Nalin?",NULL,NULL,NULL},
 {"Passage: 1 of 5 packages was damaged. 2 of 5 packages were damaged.\nQuestion: What percent of packages were damaged?",NULL,NULL,NULL},
 {"Passage: Reva collected 12 shells. Nalin collected about 6 shells.\nQuestion: What percentage more shells did Reva collect than Nalin?",NULL,NULL,NULL},
 {"Passage: 25 of 20 packages were damaged.\nQuestion: What percent of packages were damaged?",NULL,NULL,NULL},
 {"Passage: Reva collected 12 shells. Nalin collected 6 stones.\nQuestion: What percentage more shells did Reva collect than Nalin?",NULL,NULL,NULL}
,
 {"Passage: Reva collected a total of 30 shells. Nalin collected 12 shells in total.\nQuestion: What percentage more shells did Reva collect than Nalin?","150%","Reva collected a total of 30 shells","Nalin collected 12 shells in total"},
 {"Passage: Reva collected two dozen shells. Nalin collected a dozen shells.\nQuestion: What percentage more shells did Reva collect than Nalin?","100%","Reva collected two dozen shells","Nalin collected a dozen shells"},
 {"Passage: Out of the 30 visitors, 12 were adults.\nQuestion: What percentage of the visitors were adults?","40%","Out of the 30 visitors, 12 were adults",NULL},
 {"Passage: Among 20 packages, 5 were damaged.\nQuestion: What fraction of packages were damaged?","1/4","Among 20 packages, 5 were damaged",NULL},
 {"Passage: 12 of the 30 visitors arrived.\nQuestion: What percentage of the visitors arrived?","40%","12 of the 30 visitors arrived",NULL},
 {"Passage: Among 20 visitors, 5 departed. 6 of 20 visitors departed.\nQuestion: What percentage of visitors departed?",NULL,NULL,NULL}
,
 {"Passage: Mira collected 36 shells. Dev collected 24 shells.\nQuestion: By what percentage did Mira collect more shells than Dev?","50%","Mira collected 36 shells","Dev collected 24 shells"},
 {"Passage: Mira collected 36 shells. Dev collected 24 shells.\nQuestion: What percentage more shells did Mira collect compared with Dev?","50%","Mira collected 36 shells","Dev collected 24 shells"},
 {"Passage: Mira collected 36 shells. Dev collected 24 stones.\nQuestion: By what percent did Mira collect more shells than Dev?",NULL,NULL,NULL},
 {"Passage: 12 out of a total of 48 visitors were adults.\nQuestion: What percentage of the visitors were adults?","25%","12 out of a total of 48 visitors were adults",NULL},
 {"Passage: Of a total of 48 visitors, 12 were adults.\nQuestion: What portion of visitors were adults?","1/4","Of a total of 48 visitors, 12 were adults",NULL},
 {"Passage: Of 20 staff, 5 were absent.\nQuestion: What percent of the staff was absent?","25%","Of 20 staff, 5 were absent",NULL},
 {"Passage: 12 out of a total of 48 visitors were adults. 15 out of 48 visitors were adults.\nQuestion: What percentage of the visitors were adults?",NULL,NULL,NULL},
 {"Passage: Neri collected 24 shells. Mira collected 9 shells.\nQuestion: How many more shells did Neri collect than Mira?","15","Neri collected 24 shells","Mira collected 9 shells"},
 {"Passage: Neri collected 24 shells. Mira collected 9 shells.\nQuestion: How many fewer shells did Mira collect than Neri did?","15","Mira collected 9 shells","Neri collected 24 shells"},
 {"Passage: Neri collects 24 shells. Mira collects 0 shells.\nQuestion: How many more shells does Neri collect than Mira?","24","Neri collects 24 shells","Mira collects 0 shells"},
 {"Passage: Neri collected 24 shells. Mira collected 9 stones.\nQuestion: How many more shells did Neri collect than Mira?",NULL,NULL,NULL},
 {"Passage: 6 of 24 visitors collected shells.\nQuestion: What percentage of the visitors collected shells?","25%","6 of 24 visitors collected shells",NULL},
 {"Passage: Among 24 visitors, 6 collected shells.\nQuestion: What fraction of visitors collected shells?","1/4","Among 24 visitors, 6 collected shells",NULL},
 {"Passage: 6 of 24 visitors collected shells.\nQuestion: What percentage of visitors collected stones?",NULL,NULL,NULL},
 {"Passage: 6 of 24 visitors collected shells. 8 of 24 visitors collected shells.\nQuestion: What percentage of visitors collected shells?",NULL,NULL,NULL},
 {"Passage: Neri collected 24 shells. Mira collected 9 shells.\nQuestion: How many more shells did Neri collect than did Mira?","15","Neri collected 24 shells","Mira collected 9 shells"},
 {"Passage: Neri collected 24 shells. Mira collected 12 shells.\nQuestion: By what percentage did Neri collect more shells than did Mira?","100%","Neri collected 24 shells","Mira collected 12 shells"},
 {"Passage: Neri did collect 24 shells. Mira collected 12 shells.\nQuestion: How many more shells did Neri collect than Mira?","12","Neri did collect 24 shells","Mira collected 12 shells"},
 {"Passage: Neri collected 24 shells. Mira collected 12 shells.\nQuestion: How many more shells did Neri collect than does Mira?",NULL,NULL,NULL},
 {"Passage: 6 of 24 visitors collect shells.\nQuestion: What percentage of the visitors collect shells?","25%","6 of 24 visitors collect shells",NULL},
 {"Passage: Among 24 visitors, 6 collect shells.\nQuestion: What fraction of visitors collect shells?","1/4","Among 24 visitors, 6 collect shells",NULL},
 {"Passage: 12 of 30 visitors arrive.\nQuestion: What percentage of the visitors arrive?","40%","12 of 30 visitors arrive",NULL},
 {"Passage: 6 of 24 visitors collect shells.\nQuestion: What percentage of visitors collect stones?",NULL,NULL,NULL},
 {"Passage: 6 of 24 visitors collect shells. 8 of 24 visitors collect shells.\nQuestion: What percentage of visitors collect shells?",NULL,NULL,NULL},

 {"Passage: Ari collected 17 stones. Bo collected 8 stones.\nQuestion: By how many did Ari collect more stones than Bo?","9","Ari collected 17 stones","Bo collected 8 stones"},
 {"Passage: Ari collected 17 stones. Bo collected 8 stones.\nQuestion: By how many did Bo collect fewer stones than did Ari?","9","Bo collected 8 stones","Ari collected 17 stones"},
 {"Passage: Ari collects 17 stones. Bo collects 8 stones.\nQuestion: By how many does Ari collect more stones compared with Bo?","9","Ari collects 17 stones","Bo collects 8 stones"},
 {"Passage: Ari collected 17 stones. Bo collected 8 shells.\nQuestion: By how many did Ari collect more stones than Bo?",NULL,NULL,NULL},
 {"Passage: Out of 20 visitors, 5 collected blue shells.\nQuestion: What proportion of all visitors collected blue shells?","0.25","Out of 20 visitors, 5 collected blue shells",NULL},
 {"Passage: Out of 20 visitors, 5 collect blue shells.\nQuestion: What proportion of all visitors collect blue shells?","0.25","Out of 20 visitors, 5 collect blue shells",NULL},
 {"Passage: Of 40 students, 10 collect green shells.\nQuestion: What percentage of students collect green shells?","25%","Of 40 students, 10 collect green shells",NULL},
 {"Passage: 10 of 40 students collect green shells. 12 of 40 students collect green shells.\nQuestion: What percentage of students collect green shells?",NULL,NULL,NULL},

 {"Passage: Ari collected 17 stones. Bo collected 8 stones.\nQuestion: How many stones more did Ari collect than Bo?","9","Ari collected 17 stones","Bo collected 8 stones"},
 {"Passage: Ari collected 17 stones. Bo collected 8 stones.\nQuestion: How many more stones did Ari collect than Bo did collect?","9","Ari collected 17 stones","Bo collected 8 stones"},
 {"Passage: There were 24 visitors, of whom 6 collected shells.\nQuestion: What percentage of visitors collected shells?","25%","There were 24 visitors, of whom 6 collected shells",NULL},
 {"Passage: There were 20 packages, of which 5 were damaged.\nQuestion: What portion of packages were damaged?","1/4","There were 20 packages, of which 5 were damaged",NULL},
 {"Passage: There were 24 visitors, 6 of whom collected shells.\nQuestion: What fraction of visitors collected shells?","1/4","There were 24 visitors, 6 of whom collected shells",NULL},
 {"Passage: There were 24 visitors, of whom 6 collected shells. 8 of 24 visitors collected shells.\nQuestion: What percentage of visitors collected shells?",NULL,NULL,NULL},
};
int main(void){
    MdChatConfig config={"data/knowledge.tsv","data/vocabulary.tsv",NULL,false,NULL,MD_WEB_AUTO};
    MdChat*c=md_chat_open(&config);assert(c);
    static const Provider providers[]={reading_growth_ratio,reading_growth_partwhole};
    size_t passed=0;ReadIndex index={0};
    for(size_t j=0;j<sizeof cases/sizeof *cases;j++){
        const Case*t=cases+j;Evidence e={0};bool polar=false;
        bool ok=providers[t->provider](&c->knowledge,t->body,&index,t->question,&e,&polar);
        bool good=ok&&!polar&&(t->expected?e.n==1&&chat_equal(e.e[0].value,t->expected)&&reading_raw_proof_valid(t->body,&e):!e.n);
        if(!good)fprintf(stderr,"FAIL numeric %zu: %s -> [%s], expected [%s]\n",j+1,t->question,e.n?e.e[0].value:"none",t->expected?t->expected:"none");
        passed+=good;evidence_free(&e);
    }
    size_t n=sizeof cases/sizeof *cases;
    printf("Growth numeric providers: %zu/%zu\n",passed,n);
    size_t ordinary_passed=0;size_t count=sizeof ordinary/sizeof *ordinary;
    for(size_t j=0;j<count;j++){
        const RuntimeCase*t=ordinary+j;MdChatReply r={0};
        bool ok=md_chat_turn(c,t->input,&r),proof=false;
        if(t->expected){
            const ResultSet*source=&c->reading_index.accepted;
            for(size_t z=0;z<source->n;z++){
                const ResultItem*x=source->items+z;
                if(x->kind==RESULT_SOURCE_ANSWER&&x->supplied&&x->value&&x->document&&
                   chat_equal(x->value,t->expected)&&strstr(x->document,t->proof_a)&&
                   (!t->proof_b||strstr(x->document,t->proof_b)))proof=true;
            }
        }
        bool good=ok&&r.decision_actions&&!r.web_searches&&
            (t->expected?r.resolved&&r.text&&chat_equal(r.text,t->expected)&&proof:!r.resolved);
        if(!good)fprintf(stderr,"FAIL ordinary numeric %zu: %s => %s (proof=%d)\n",j+1,t->input,r.text?r.text:"none",proof);
        ordinary_passed+=good;md_chat_reply_free(&r);
    }
    printf("Growth numeric ordinary entry: %zu/%zu\n",ordinary_passed,count);
    md_chat_close(c);return passed==n&&ordinary_passed==count?0:1;
}
