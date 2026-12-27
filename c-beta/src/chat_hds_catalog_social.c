/* SPDX-License-Identifier: Apache-2.0 */
#include "chat_hds_catalog.h"
/* Relation forms are capability data, not assertions about actual entities. */
static const HmCatalogRule rules[]={
    {
        "支援・過去",
        "$A supported $B|$B was supported by $A|$B were supported by $A",
        "$A did not support $B|$B was not supported by $A|$B were not supported by $A",
        "who supported $B|who was $B supported by|by who was $B supported|who were $B supported by|by who were $B supported",
        "who did $A support|whom did $A support|who was supported by $A|who were supported by $A",
        "did $A support $B|was $B supported by $A|were $B supported by $A"
    },
    {
        "支援・現在",
        "$A supports $B|$A support $B|$B is supported by $A|$B are supported by $A",
        "$A does not support $B|$B is not supported by $A|$B are not supported by $A",
        "who supports $B|who support $B|who is $B supported by|by who is $B supported|who are $B supported by|by who are $B supported",
        "who does $A support|who do $A support|whom does $A support|who is supported by $A|who are supported by $A",
        "does $A support $B|do $A support $B|is $B supported by $A|are $B supported by $A"
    },
    {
        "雇用・過去",
        "$A employed $B|$B was employed by $A|$B were employed by $A",
        "$A did not employ $B|$B was not employed by $A|$B were not employed by $A",
        "who employed $B|who was $B employed by|by who was $B employed|who were $B employed by|by who were $B employed",
        "who did $A employ|whom did $A employ|who was employed by $A|who were employed by $A",
        "did $A employ $B|was $B employed by $A|were $B employed by $A"
    },
    {
        "雇用・現在",
        "$A employs $B|$A employ $B|$B is employed by $A|$B are employed by $A",
        "$A does not employ $B|$B is not employed by $A|$B are not employed by $A",
        "who employs $B|who employ $B|who is $B employed by|by who is $B employed|who are $B employed by|by who are $B employed",
        "who does $A employ|who do $A employ|whom does $A employ|who is employed by $A|who are employed by $A",
        "does $A employ $B|do $A employ $B|is $B employed by $A|are $B employed by $A"
    },
    {
        "指導・過去",
        "$A mentored $B|$B was mentored by $A|$B were mentored by $A",
        "$A did not mentor $B|$B was not mentored by $A|$B were not mentored by $A",
        "who mentored $B|who was $B mentored by|by who was $B mentored|who were $B mentored by|by who were $B mentored",
        "who did $A mentor|whom did $A mentor|who was mentored by $A|who were mentored by $A",
        "did $A mentor $B|was $B mentored by $A|were $B mentored by $A"
    },
    {
        "指導・現在",
        "$A mentors $B|$A mentor $B|$B is mentored by $A|$B are mentored by $A",
        "$A does not mentor $B|$B is not mentored by $A|$B are not mentored by $A",
        "who mentors $B|who mentor $B|who is $B mentored by|by who is $B mentored|who are $B mentored by|by who are $B mentored",
        "who does $A mentor|who do $A mentor|whom does $A mentor|who is mentored by $A|who are mentored by $A",
        "does $A mentor $B|do $A mentor $B|is $B mentored by $A|are $B mentored by $A"
    },
    {
        "教育・過去",
        "$A taught $B|$B was taught by $A|$B were taught by $A",
        "$A did not teach $B|$B was not taught by $A|$B were not taught by $A",
        "who taught $B|who was $B taught by|by who was $B taught|who were $B taught by|by who were $B taught",
        "who did $A teach|whom did $A teach|who was taught by $A|who were taught by $A",
        "did $A teach $B|was $B taught by $A|were $B taught by $A"
    },
    {
        "教育・現在",
        "$A teaches $B|$A teach $B|$B is taught by $A|$B are taught by $A",
        "$A does not teach $B|$B is not taught by $A|$B are not taught by $A",
        "who teaches $B|who teach $B|who is $B taught by|by who is $B taught|who are $B taught by|by who are $B taught",
        "who does $A teach|who do $A teach|whom does $A teach|who is taught by $A|who are taught by $A",
        "does $A teach $B|do $A teach $B|is $B taught by $A|are $B taught by $A"
    },
    {
        "監督・過去",
        "$A supervised $B|$B was supervised by $A|$B were supervised by $A",
        "$A did not supervise $B|$B was not supervised by $A|$B were not supervised by $A",
        "who supervised $B|who was $B supervised by|by who was $B supervised|who were $B supervised by|by who were $B supervised",
        "who did $A supervise|whom did $A supervise|who was supervised by $A|who were supervised by $A",
        "did $A supervise $B|was $B supervised by $A|were $B supervised by $A"
    },
    {
        "監督・現在",
        "$A supervises $B|$A supervise $B|$B is supervised by $A|$B are supervised by $A",
        "$A does not supervise $B|$B is not supervised by $A|$B are not supervised by $A",
        "who supervises $B|who supervise $B|who is $B supervised by|by who is $B supervised|who are $B supervised by|by who are $B supervised",
        "who does $A supervise|who do $A supervise|whom does $A supervise|who is supervised by $A|who are supervised by $A",
        "does $A supervise $B|do $A supervise $B|is $B supervised by $A|are $B supervised by $A"
    },
    {
        "代表・過去",
        "$A represented $B|$B was represented by $A|$B were represented by $A",
        "$A did not represent $B|$B was not represented by $A|$B were not represented by $A",
        "who represented $B|who was $B represented by|by who was $B represented|who were $B represented by|by who were $B represented",
        "who did $A represent|whom did $A represent|who was represented by $A|who were represented by $A",
        "did $A represent $B|was $B represented by $A|were $B represented by $A"
    },
    {
        "代表・現在",
        "$A represents $B|$A represent $B|$B is represented by $A|$B are represented by $A",
        "$A does not represent $B|$B is not represented by $A|$B are not represented by $A",
        "who represents $B|who represent $B|who is $B represented by|by who is $B represented|who are $B represented by|by who are $B represented",
        "who does $A represent|who do $A represent|whom does $A represent|who is represented by $A|who are represented by $A",
        "does $A represent $B|do $A represent $B|is $B represented by $A|are $B represented by $A"
    },
    {
        "護衛・過去",
        "$A protected $B|$B was protected by $A|$B were protected by $A",
        "$A did not protect $B|$B was not protected by $A|$B were not protected by $A",
        "who protected $B|who was $B protected by|by who was $B protected|who were $B protected by|by who were $B protected",
        "who did $A protect|whom did $A protect|who was protected by $A|who were protected by $A",
        "did $A protect $B|was $B protected by $A|were $B protected by $A"
    },
    {
        "護衛・現在",
        "$A protects $B|$A protect $B|$B is protected by $A|$B are protected by $A",
        "$A does not protect $B|$B is not protected by $A|$B are not protected by $A",
        "who protects $B|who protect $B|who is $B protected by|by who is $B protected|who are $B protected by|by who are $B protected",
        "who does $A protect|who do $A protect|whom does $A protect|who is protected by $A|who are protected by $A",
        "does $A protect $B|do $A protect $B|is $B protected by $A|are $B protected by $A"
    },
    {
        "非難・過去",
        "$A criticized $B|$B was criticized by $A|$B were criticized by $A",
        "$A did not criticize $B|$B was not criticized by $A|$B were not criticized by $A",
        "who criticized $B|who was $B criticized by|by who was $B criticized|who were $B criticized by|by who were $B criticized",
        "who did $A criticize|whom did $A criticize|who was criticized by $A|who were criticized by $A",
        "did $A criticize $B|was $B criticized by $A|were $B criticized by $A"
    },
    {
        "非難・現在",
        "$A criticizes $B|$A criticize $B|$B is criticized by $A|$B are criticized by $A",
        "$A does not criticize $B|$B is not criticized by $A|$B are not criticized by $A",
        "who criticizes $B|who criticize $B|who is $B criticized by|by who is $B criticized|who are $B criticized by|by who are $B criticized",
        "who does $A criticize|who do $A criticize|whom does $A criticize|who is criticized by $A|who are criticized by $A",
        "does $A criticize $B|do $A criticize $B|is $B criticized by $A|are $B criticized by $A"
    },
    {
        "称賛・過去",
        "$A praised $B|$B was praised by $A|$B were praised by $A",
        "$A did not praise $B|$B was not praised by $A|$B were not praised by $A",
        "who praised $B|who was $B praised by|by who was $B praised|who were $B praised by|by who were $B praised",
        "who did $A praise|whom did $A praise|who was praised by $A|who were praised by $A",
        "did $A praise $B|was $B praised by $A|were $B praised by $A"
    },
    {
        "称賛・現在",
        "$A praises $B|$A praise $B|$B is praised by $A|$B are praised by $A",
        "$A does not praise $B|$B is not praised by $A|$B are not praised by $A",
        "who praises $B|who praise $B|who is $B praised by|by who is $B praised|who are $B praised by|by who are $B praised",
        "who does $A praise|who do $A praise|whom does $A praise|who is praised by $A|who are praised by $A",
        "does $A praise $B|do $A praise $B|is $B praised by $A|are $B praised by $A"
    },
    {
        "招待・過去",
        "$A invited $B|$B was invited by $A|$B were invited by $A",
        "$A did not invite $B|$B was not invited by $A|$B were not invited by $A",
        "who invited $B|who was $B invited by|by who was $B invited|who were $B invited by|by who were $B invited",
        "who did $A invite|whom did $A invite|who was invited by $A|who were invited by $A",
        "did $A invite $B|was $B invited by $A|were $B invited by $A"
    },
    {
        "招待・現在",
        "$A invites $B|$A invite $B|$B is invited by $A|$B are invited by $A",
        "$A does not invite $B|$B is not invited by $A|$B are not invited by $A",
        "who invites $B|who invite $B|who is $B invited by|by who is $B invited|who are $B invited by|by who are $B invited",
        "who does $A invite|who do $A invite|whom does $A invite|who is invited by $A|who are invited by $A",
        "does $A invite $B|do $A invite $B|is $B invited by $A|are $B invited by $A"
    },
    {
        "同行・過去",
        "$A accompanied $B|$B was accompanied by $A|$B were accompanied by $A",
        "$A did not accompany $B|$B was not accompanied by $A|$B were not accompanied by $A",
        "who accompanied $B|who was $B accompanied by|by who was $B accompanied|who were $B accompanied by|by who were $B accompanied",
        "who did $A accompany|whom did $A accompany|who was accompanied by $A|who were accompanied by $A",
        "did $A accompany $B|was $B accompanied by $A|were $B accompanied by $A"
    },
    {
        "同行・現在",
        "$A accompanies $B|$A accompany $B|$B is accompanied by $A|$B are accompanied by $A",
        "$A does not accompany $B|$B is not accompanied by $A|$B are not accompanied by $A",
        "who accompanies $B|who accompany $B|who is $B accompanied by|by who is $B accompanied|who are $B accompanied by|by who are $B accompanied",
        "who does $A accompany|who do $A accompany|whom does $A accompany|who is accompanied by $A|who are accompanied by $A",
        "does $A accompany $B|do $A accompany $B|is $B accompanied by $A|are $B accompanied by $A"
    },
    {
        "選出・過去",
        "$A elected $B|$B was elected by $A|$B were elected by $A",
        "$A did not elect $B|$B was not elected by $A|$B were not elected by $A",
        "who elected $B|who was $B elected by|by who was $B elected|who were $B elected by|by who were $B elected",
        "who did $A elect|whom did $A elect|who was elected by $A|who were elected by $A",
        "did $A elect $B|was $B elected by $A|were $B elected by $A"
    },
    {
        "選出・現在",
        "$A elects $B|$A elect $B|$B is elected by $A|$B are elected by $A",
        "$A does not elect $B|$B is not elected by $A|$B are not elected by $A",
        "who elects $B|who elect $B|who is $B elected by|by who is $B elected|who are $B elected by|by who are $B elected",
        "who does $A elect|who do $A elect|whom does $A elect|who is elected by $A|who are elected by $A",
        "does $A elect $B|do $A elect $B|is $B elected by $A|are $B elected by $A"
    },
    {
        "訪問・過去",
        "$A visited $B|$B was visited by $A|$B were visited by $A",
        "$A did not visit $B|$B was not visited by $A|$B were not visited by $A",
        "who visited $B|who was $B visited by|by who was $B visited|who were $B visited by|by who were $B visited",
        "who did $A visit|whom did $A visit|who was visited by $A|who were visited by $A",
        "did $A visit $B|was $B visited by $A|were $B visited by $A"
    },
    {
        "訪問・現在",
        "$A visits $B|$A visit $B|$B is visited by $A|$B are visited by $A",
        "$A does not visit $B|$B is not visited by $A|$B are not visited by $A",
        "who visits $B|who visit $B|who is $B visited by|by who is $B visited|who are $B visited by|by who are $B visited",
        "who does $A visit|who do $A visit|whom does $A visit|who is visited by $A|who are visited by $A",
        "does $A visit $B|do $A visit $B|is $B visited by $A|are $B visited by $A"
    },
    {
        "治療・過去",
        "$A treated $B|$B was treated by $A|$B were treated by $A",
        "$A did not treat $B|$B was not treated by $A|$B were not treated by $A",
        "who treated $B|who was $B treated by|by who was $B treated|who were $B treated by|by who were $B treated",
        "who did $A treat|whom did $A treat|who was treated by $A|who were treated by $A",
        "did $A treat $B|was $B treated by $A|were $B treated by $A"
    },
    {
        "治療・現在",
        "$A treats $B|$A treat $B|$B is treated by $A|$B are treated by $A",
        "$A does not treat $B|$B is not treated by $A|$B are not treated by $A",
        "who treats $B|who treat $B|who is $B treated by|by who is $B treated|who are $B treated by|by who are $B treated",
        "who does $A treat|who do $A treat|whom does $A treat|who is treated by $A|who are treated by $A",
        "does $A treat $B|do $A treat $B|is $B treated by $A|are $B treated by $A"
    },
    {
        "救出・過去",
        "$A rescued $B|$B was rescued by $A|$B were rescued by $A",
        "$A did not rescue $B|$B was not rescued by $A|$B were not rescued by $A",
        "who rescued $B|who was $B rescued by|by who was $B rescued|who were $B rescued by|by who were $B rescued",
        "who did $A rescue|whom did $A rescue|who was rescued by $A|who were rescued by $A",
        "did $A rescue $B|was $B rescued by $A|were $B rescued by $A"
    },
    {
        "救出・現在",
        "$A rescues $B|$A rescue $B|$B is rescued by $A|$B are rescued by $A",
        "$A does not rescue $B|$B is not rescued by $A|$B are not rescued by $A",
        "who rescues $B|who rescue $B|who is $B rescued by|by who is $B rescued|who are $B rescued by|by who are $B rescued",
        "who does $A rescue|who do $A rescue|whom does $A rescue|who is rescued by $A|who are rescued by $A",
        "does $A rescue $B|do $A rescue $B|is $B rescued by $A|are $B rescued by $A"
    },
    {
        "養育・過去",
        "$A raised $B|$B was raised by $A|$B were raised by $A",
        "$A did not raise $B|$B was not raised by $A|$B were not raised by $A",
        "who raised $B|who was $B raised by|by who was $B raised|who were $B raised by|by who were $B raised",
        "who did $A raise|whom did $A raise|who was raised by $A|who were raised by $A",
        "did $A raise $B|was $B raised by $A|were $B raised by $A"
    },
    {
        "養育・現在",
        "$A raises $B|$A raise $B|$B is raised by $A|$B are raised by $A",
        "$A does not raise $B|$B is not raised by $A|$B are not raised by $A",
        "who raises $B|who raise $B|who is $B raised by|by who is $B raised|who are $B raised by|by who are $B raised",
        "who does $A raise|who do $A raise|whom does $A raise|who is raised by $A|who are raised by $A",
        "does $A raise $B|do $A raise $B|is $B raised by $A|are $B raised by $A"
    },
    {
        "養子縁組・過去",
        "$A adopted $B|$B was adopted by $A|$B were adopted by $A",
        "$A did not adopt $B|$B was not adopted by $A|$B were not adopted by $A",
        "who adopted $B|who was $B adopted by|by who was $B adopted|who were $B adopted by|by who were $B adopted",
        "who did $A adopt|whom did $A adopt|who was adopted by $A|who were adopted by $A",
        "did $A adopt $B|was $B adopted by $A|were $B adopted by $A"
    },
    {
        "養子縁組・現在",
        "$A adopts $B|$A adopt $B|$B is adopted by $A|$B are adopted by $A",
        "$A does not adopt $B|$B is not adopted by $A|$B are not adopted by $A",
        "who adopts $B|who adopt $B|who is $B adopted by|by who is $B adopted|who are $B adopted by|by who are $B adopted",
        "who does $A adopt|who do $A adopt|whom does $A adopt|who is adopted by $A|who are adopted by $A",
        "does $A adopt $B|do $A adopt $B|is $B adopted by $A|are $B adopted by $A"
    },
    {
        "紹介・過去",
        "$A introduced $B|$B was introduced by $A|$B were introduced by $A",
        "$A did not introduce $B|$B was not introduced by $A|$B were not introduced by $A",
        "who introduced $B|who was $B introduced by|by who was $B introduced|who were $B introduced by|by who were $B introduced",
        "who did $A introduce|whom did $A introduce|who was introduced by $A|who were introduced by $A",
        "did $A introduce $B|was $B introduced by $A|were $B introduced by $A"
    },
    {
        "紹介・現在",
        "$A introduces $B|$A introduce $B|$B is introduced by $A|$B are introduced by $A",
        "$A does not introduce $B|$B is not introduced by $A|$B are not introduced by $A",
        "who introduces $B|who introduce $B|who is $B introduced by|by who is $B introduced|who are $B introduced by|by who are $B introduced",
        "who does $A introduce|who do $A introduce|whom does $A introduce|who is introduced by $A|who are introduced by $A",
        "does $A introduce $B|do $A introduce $B|is $B introduced by $A|are $B introduced by $A"
    },
    {
        "婚姻",
        "$A is married to $B|$B is married to $A",
        "$A is not married to $B|$B is not married to $A",
        "who is married to $B",
        "who is $A married to|who is the spouse of $A",
        "is $A married to $B"
    },
    {
        "親友",
        "$A is a close friend of $B|$B is a close friend of $A",
        "",
        "who is a close friend of $B",
        "who is a close friend of $A|who is $A a close friend of",
        ""
    },
    {
        "師弟",
        "$A is a student of $B|$A studies under $B",
        "",
        "who is a student of $B|who studies under $B",
        "who is $A a student of|who does $A study under",
        ""
    },
    {
        "親族関係",
        "$A is a cousin of $B|$B is a cousin of $A",
        "",
        "who is a cousin of $B",
        "who is a cousin of $A|who is $A related to as a cousin",
        ""
    },
};
HC_TABLE(social)
