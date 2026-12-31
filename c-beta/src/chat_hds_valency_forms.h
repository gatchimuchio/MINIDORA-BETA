/* SPDX-License-Identifier: Apache-2.0 */
#ifndef MD_CHAT_HDS_VALENCY_FORMS_H
#define MD_CHAT_HDS_VALENCY_FORMS_H
#include "chat_hds_valency.h"
/* The definitions below are constructors of complete source and request
 * grammars. A declared lexical frame instantiates the same semantic
 * operation for unrestricted source entities. P, Q are literal role
 * markers. WC, WD are interrogative types. Distinct tense forms remain
 * distinct. The source grammar is never generated from benchmark data. */
#define HV_AWHO "who "
#define HV_AWHAT "what "
#define HV_WH "what "
/* Triple with active/passive voice, recipient/theme role inversion and
 * projections with optional unrequested roles. */
#define HV3_PAST(ID,V,PA,PP,P,WC,WB) \
{ID "・過去", \
"$A " PA " $B " P " $C|$B was " PP " " P " $C by $A|$B were " PP " " P " $C by $A|$B was " PP " by $A " P " $C|$B were " PP " by $A " P " $C", \
"$A did not " V " $B " P " $C|$B was not " PP " " P " $C by $A|$B were not " PP " " P " $C by $A|$B was not " PP " by $A " P " $C|$B were not " PP " by $A " P " $C", \
{"who " PA " $B " P " $C|what " PA " $B " P " $C|who " PA " $B|what " PA " $B|who was $B " PP " " P " $C by|who was $B " PP " by|by whom was $B " PP " " P " $C|who were $B " PP " " P " $C by|who were $B " PP " by|by whom were $B " PP " " P " $C|by whom was $B " PP "|by whom were $B " PP, \
WB " did $A " V " " P " $C|" WB " did $A " V "|" WB " was " PP " " P " $C by $A|" WB " was " PP " by $A|" WB " were " PP " " P " $C by $A|" WB " were " PP " by $A", \
WC " did $A " V " $B " P "|" WC " did $A " V " $B|" P " " WC " did $A " V " $B|whom did $A " V " $B " P "|" WC " was $B " PP " " P " by $A|" WC " were $B " PP " " P " by $A|" WC " was $B " PP " by $A " P "|" WC " were $B " PP " by $A " P, NULL}, \
"did $A " V " $B " P " $C|was $B " PP " " P " $C by $A|were $B " PP " " P " $C by $A|was $B " PP " by $A " P " $C|were $B " PP " by $A " P " $C",7u,{NULL,NULL,WC,NULL},{NULL,NULL,P,NULL}}
#define HV3_PRESENT(ID,V,TH,PP,P,WC,WB) \
{ID "・現在", \
"$A " TH " $B " P " $C|$A " V " $B " P " $C|$B is " PP " " P " $C by $A|$B are " PP " " P " $C by $A|$B is " PP " by $A " P " $C|$B are " PP " by $A " P " $C", \
"$A does not " V " $B " P " $C|$A do not " V " $B " P " $C|$B is not " PP " " P " $C by $A|$B are not " PP " " P " $C by $A|$B is not " PP " by $A " P " $C|$B are not " PP " by $A " P " $C", \
{"who " TH " $B " P " $C|what " TH " $B " P " $C|who " TH " $B|what " TH " $B|who is $B " PP " " P " $C by|who are $B " PP " " P " $C by|who is $B " PP " by|who are $B " PP " by|by whom is $B " PP " " P " $C|by whom are $B " PP " " P " $C|by whom is $B " PP "|by whom are $B " PP, \
WB " does $A " V " " P " $C|" WB " do $A " V " " P " $C|" WB " does $A " V "|" WB " do $A " V "|" WB " is " PP " " P " $C by $A|" WB " are " PP " " P " $C by $A|" WB " is " PP " by $A|" WB " are " PP " by $A", \
WC " does $A " V " $B " P "|" WC " does $A " V " $B|" WC " do $A " V " $B " P "|" WC " do $A " V " $B|" P " " WC " does $A " V " $B|" WC " is $B " PP " " P " by $A|" WC " are $B " PP " " P " by $A|" WC " is $B " PP " by $A " P "|" WC " are $B " PP " by $A " P, NULL}, \
"does $A " V " $B " P " $C|do $A " V " $B " P " $C|is $B " PP " " P " $C by $A|are $B " PP " " P " $C by $A|is $B " PP " by $A " P " $C|are $B " PP " by $A " P " $C",7u,{NULL,NULL,WC,NULL},{NULL,NULL,P,NULL}}
#define HV3(ID,V,PA,TH,PP,P,WC,WB) HV3_PAST(ID,V,PA,PP,P,WC,WB),HV3_PRESENT(ID,V,TH,PP,P,WC,WB)
/* Double-object lexical frames: only verbs that actually permit the
 * alternation are declared with this constructor. C must be the recipient. */
#define HVD_PAST(ID,V,PA,PP,WB) \
{ID "・二重目的語・過去", "$A " PA " $C $B|$C was " PP " $B by $A|$C were " PP " $B by $A", \
"$A did not " V " $C $B", \
{"who " PA " $C $B|what " PA " $C $B|who " PA " $C|who was $C " PP " $B by", \
WB " did $A " V " $C|" WB " did $A " V " to $C|" WB " did $A " V "|" WB " was $C " PP " by $A", \
"who did $A " V " $B to|whom did $A " V " $B to|who did $A " V " $B|to whom did $A " V " $B|who was " PP " $B by $A",NULL}, \
"did $A " V " $C $B|did $A " V " $B to $C",7u,{NULL,NULL,"who",NULL},{NULL,NULL,"to",NULL}}
#define HVD_PRESENT(ID,V,TH,PP,WB) \
{ID "・二重目的語・現在", "$A " TH " $C $B|$A " V " $C $B|$C is " PP " $B by $A|$C are " PP " $B by $A", \
"$A does not " V " $C $B|$A do not " V " $C $B", \
{"who " TH " $C $B|who " TH " $C|who is $C " PP " $B by", \
WB " does $A " V " $C|" WB " do $A " V " $C|" WB " does $A " V " to $C|" WB " does $A " V, \
"who does $A " V " $B to|who do $A " V " $B to|who does $A " V " $B|to whom does $A " V " $B",NULL}, \
"does $A " V " $C $B|do $A " V " $C $B|does $A " V " $B to $C",7u,{NULL,NULL,"who",NULL},{NULL,NULL,"to",NULL}}
#define HVD(ID,V,PA,TH,PP,WB) HVD_PAST(ID,V,PA,PP,WB),HVD_PRESENT(ID,V,TH,PP,WB)
/* Intransitive event with two prepositional coordinates. B and C are
 * distinct relations (for instance origin and destination). */
#define HVI_PAST(ID,V,PA,P,Q,WB,WC) \
{ID "・過去", "$A " PA " " P " $B " Q " $C|$A " PA " " Q " $C " P " $B", \
"$A did not " V " " P " $B " Q " $C|$A did not " V " " Q " $C " P " $B", \
{"who " PA " " P " $B " Q " $C|what " PA " " P " $B " Q " $C|who " PA " " Q " $C|who " PA " " P " $B", \
WB " did $A " V " " P " " Q " $C|" WB " did $A " V " " Q " $C " P "|" P " " WB " did $A " V " " Q " $C|" WB " did $A " V " " P, \
WC " did $A " V " " P " $B " Q "|" WC " did $A " V " " P " $B|" Q " " WC " did $A " V " " P " $B|" WC " did $A " V " " Q,NULL}, \
"did $A " V " " P " $B " Q " $C|did $A " V " " Q " $C " P " $B",7u,{NULL,WB,WC,NULL},{NULL,P,Q,NULL}}
#define HVI_PRESENT(ID,V,TH,P,Q,WB,WC) \
{ID "・現在", "$A " TH " " P " $B " Q " $C|$A " V " " P " $B " Q " $C|$A " TH " " Q " $C " P " $B|$A " V " " Q " $C " P " $B", \
"$A does not " V " " P " $B " Q " $C|$A do not " V " " P " $B " Q " $C|$A does not " V " " Q " $C " P " $B|$A do not " V " " Q " $C " P " $B", \
{"who " TH " " P " $B " Q " $C|what " TH " " P " $B " Q " $C|who " TH " " Q " $C|who " TH " " P " $B", \
WB " does $A " V " " P " " Q " $C|" WB " does $A " V " " Q " $C " P "|" P " " WB " does $A " V " " Q " $C|" WB " does $A " V " " P "|" WB " do $A " V " " P " " Q " $C|" WB " do $A " V " " Q " $C " P "|" P " " WB " do $A " V " " Q " $C|" WB " do $A " V " " P, \
WC " does $A " V " " P " $B " Q "|" WC " does $A " V " " P " $B|" Q " " WC " does $A " V " " P " $B|" WC " does $A " V " " Q "|" WC " do $A " V " " P " $B " Q "|" WC " do $A " V " " P " $B|" Q " " WC " do $A " V " " P " $B|" WC " do $A " V " " Q,NULL}, \
"does $A " V " " P " $B " Q " $C|do $A " V " " P " $B " Q " $C|does $A " V " " Q " $C " P " $B|do $A " V " " Q " $C " P " $B",7u,{NULL,WB,WC,NULL},{NULL,P,Q,NULL}}
#define HVI(ID,V,PA,TH,P,Q,WB,WC) HVI_PAST(ID,V,PA,P,Q,WB,WC),HVI_PRESENT(ID,V,TH,P,Q,WB,WC)
/* Quadruple role relation: both prepositional constraints remain
 * independently queryable; omission is allowed only for unrequested roles. */
#define HV4_PAST(ID,V,PA,PP,P,Q,WC,WD,WB) \
{ID "・過去", "$A " PA " $B " P " $C " Q " $D|$A " PA " $B " Q " $D " P " $C|$B was " PP " " P " $C " Q " $D by $A|$B was " PP " by $A " P " $C " Q " $D|$B were " PP " " P " $C " Q " $D by $A|$B were " PP " by $A " P " $C " Q " $D", \
"$A did not " V " $B " P " $C " Q " $D|$A did not " V " $B " Q " $D " P " $C|$B was not " PP " " P " $C " Q " $D by $A|$B was not " PP " by $A " P " $C " Q " $D|$B were not " PP " " P " $C " Q " $D by $A|$B were not " PP " by $A " P " $C " Q " $D", \
{"who " PA " $B " P " $C " Q " $D|what " PA " $B " P " $C " Q " $D|who " PA " $B " P " $C|who " PA " $B " Q " $D|who " PA " $B|who was $B " PP " " P " $C " Q " $D by|who were $B " PP " " P " $C " Q " $D by|by whom was $B " PP " " P " $C " Q " $D|by whom were $B " PP " " P " $C " Q " $D", \
WB " did $A " V " " P " $C " Q " $D|" WB " did $A " V " " P " $C|" WB " did $A " V " " Q " $D|" WB " did $A " V, \
WC " did $A " V " $B " Q " $D " P "|" WC " did $A " V " $B " P " " Q " $D|" P " " WC " did $A " V " $B " Q " $D|" WC " did $A " V " $B " P, \
WD " did $A " V " $B " P " $C " Q "|" WD " did $A " V " $B " P " $C|" Q " " WD " did $A " V " $B " P " $C|" WD " did $A " V " $B " Q}, \
"did $A " V " $B " P " $C " Q " $D|did $A " V " $B " Q " $D " P " $C|was $B " PP " " P " $C " Q " $D by $A|were $B " PP " " P " $C " Q " $D by $A|was $B " PP " by $A " P " $C " Q " $D|were $B " PP " by $A " P " $C " Q " $D",15u,{NULL,NULL,WC,WD},{NULL,NULL,P,Q}}
#define HV4_PRESENT(ID,V,TH,PP,P,Q,WC,WD,WB) \
{ID "・現在", "$A " TH " $B " P " $C " Q " $D|$A " V " $B " P " $C " Q " $D|$A " TH " $B " Q " $D " P " $C|$A " V " $B " Q " $D " P " $C|$B is " PP " " P " $C " Q " $D by $A|$B are " PP " " P " $C " Q " $D by $A|$B is " PP " by $A " P " $C " Q " $D|$B are " PP " by $A " P " $C " Q " $D", \
"$A does not " V " $B " P " $C " Q " $D|$A do not " V " $B " P " $C " Q " $D|$A does not " V " $B " Q " $D " P " $C|$A do not " V " $B " Q " $D " P " $C|$B is not " PP " " P " $C " Q " $D by $A|$B are not " PP " " P " $C " Q " $D by $A|$B is not " PP " by $A " P " $C " Q " $D|$B are not " PP " by $A " P " $C " Q " $D", \
{"who " TH " $B " P " $C " Q " $D|who " TH " $B " P " $C|who " TH " $B " Q " $D|who " TH " $B|who is $B " PP " " P " $C " Q " $D by|who are $B " PP " " P " $C " Q " $D by|by whom is $B " PP " " P " $C " Q " $D|by whom are $B " PP " " P " $C " Q " $D", \
WB " does $A " V " " P " $C " Q " $D|" WB " does $A " V " " P " $C|" WB " does $A " V " " Q " $D|" WB " does $A " V, \
WC " does $A " V " $B " Q " $D " P "|" WC " does $A " V " $B " P " " Q " $D|" P " " WC " does $A " V " $B " Q " $D|" WC " does $A " V " $B " P, \
WD " does $A " V " $B " P " $C " Q "|" WD " does $A " V " $B " P " $C|" Q " " WD " does $A " V " $B " P " $C|" WD " does $A " V " $B " Q}, \
"does $A " V " $B " P " $C " Q " $D|do $A " V " $B " P " $C " Q " $D|does $A " V " $B " Q " $D " P " $C|do $A " V " $B " Q " $D " P " $C|is $B " PP " " P " $C " Q " $D by $A|are $B " PP " " P " $C " Q " $D by $A|is $B " PP " by $A " P " $C " Q " $D|are $B " PP " by $A " P " $C " Q " $D",15u,{NULL,NULL,WC,WD},{NULL,NULL,P,Q}}
#define HV4(ID,V,PA,TH,PP,P,Q,WC,WD,WB) HV4_PAST(ID,V,PA,PP,P,Q,WC,WD,WB),HV4_PRESENT(ID,V,TH,PP,P,Q,WC,WD,WB)
/* Purposive nonfinite phrase. A purpose is not an assertion of its result. */
#define HVP_PAST(ID,V,PA) \
{ID "・目的・過去", "$A " PA " $B to $C~|$A " PA " $B in order to $C~", "", \
{"who " PA " $B to $C~|who " PA " $B in order to $C~","what did $A " V " to $C~|what did $A " V " in order to $C~","why did $A " V " $B|for what purpose did $A " V " $B",NULL}, "",7u,{NULL,NULL,"why",NULL},{NULL,NULL,"to",NULL}}
#define HVP_PRESENT(ID,V,TH) \
{ID "・目的・現在", "$A " TH " $B to $C~|$A " V " $B to $C~|$A " TH " $B in order to $C~", "", \
{"who " TH " $B to $C~","what does $A " V " to $C~","why does $A " V " $B|why do $A " V " $B|for what purpose does $A " V " $B",NULL}, "",7u,{NULL,NULL,"why",NULL},{NULL,NULL,"to",NULL}}
#define HVP(ID,V,PA,TH) HVP_PAST(ID,V,PA),HVP_PRESENT(ID,V,TH)

/* Prospective assertions preserve their modal time coordinate. These
 * opt-in constructors never match a past or present interrogative. A
 * future statement is evidence of the stated prospect, not its completion. */
#define HV3_FUTURE(ID,V,PP,P,WC,WB) \
{ID "・未来", \
"$A will " V " $B " P " $C|$B will be " PP " " P " $C by $A|$B will be " PP " by $A " P " $C", \
"$A will not " V " $B " P " $C|$B will not be " PP " " P " $C by $A|$B will not be " PP " by $A " P " $C", \
{"who will " V " $B " P " $C|what will " V " $B " P " $C|who will " V " $B|who will $B be " PP " " P " $C by|by whom will $B be " PP " " P " $C|who will $B be " PP " by", \
WB " will $A " V " " P " $C|" WB " will $A " V "|" WB " will be " PP " " P " $C by $A", \
WC " will $A " V " $B " P "|" P " " WC " will $A " V " $B|whom will $A " V " $B " P "|" WC " will $B be " PP " " P " by $A|" WC " will $B be " PP " by $A " P "|" P " " WC " will $B be " PP " by $A",NULL}, \
"will $A " V " $B " P " $C|will $B be " PP " " P " $C by $A|will $B be " PP " by $A " P " $C",7u,{NULL,NULL,WC,NULL},{NULL,NULL,P,NULL}}
#define HVI_FUTURE(ID,V,P,Q,WB,WC) \
{ID "・未来", "$A will " V " " P " $B " Q " $C|$A will " V " " Q " $C " P " $B", \
"$A will not " V " " P " $B " Q " $C|$A will not " V " " Q " $C " P " $B", \
{"who will " V " " P " $B " Q " $C|what will " V " " P " $B " Q " $C|who will " V " " Q " $C|who will " V " " P " $B", \
WB " will $A " V " " P " " Q " $C|" WB " will $A " V " " Q " $C " P "|" P " " WB " will $A " V " " Q " $C|" WB " will $A " V " " P, \
WC " will $A " V " " P " $B " Q "|" Q " " WC " will $A " V " " P " $B|" WC " will $A " V " " Q "|" WC " will $A " V " " Q " " P " $B",NULL}, \
"will $A " V " " P " $B " Q " $C|will $A " V " " Q " $C " P " $B",7u,{NULL,WB,WC,NULL},{NULL,P,Q,NULL}}
#endif
