/* SPDX-License-Identifier: Apache-2.0 */
#include "chat_hds_catalog.h"
/* Relation forms are capability data, not assertions about actual entities. */
static const HmCatalogRule rules[]={
    {
        "設立・過去",
        "$A founded $B|$B was founded by $A|$B were founded by $A",
        "$A did not found $B|$B was not founded by $A|$B were not founded by $A",
        "who founded $B|who was $B founded by|by who was $B founded|who were $B founded by|by who were $B founded",
        "what did $A found|what was founded by $A|what were founded by $A",
        "did $A found $B|was $B founded by $A|were $B founded by $A"
    },
    {
        "設立・現在",
        "$A founds $B|$A found $B|$B is founded by $A|$B are founded by $A",
        "$A does not found $B|$B is not founded by $A|$B are not founded by $A",
        "who founds $B|who found $B|who is $B founded by|by who is $B founded|who are $B founded by|by who are $B founded",
        "what does $A found|what do $A found|what is founded by $A|what are founded by $A",
        "does $A found $B|do $A found $B|is $B founded by $A|are $B founded by $A"
    },
    {
        "統治・過去",
        "$A governed $B|$B was governed by $A|$B were governed by $A",
        "$A did not govern $B|$B was not governed by $A|$B were not governed by $A",
        "who governed $B|who was $B governed by|by who was $B governed|who were $B governed by|by who were $B governed",
        "what did $A govern|what was governed by $A|what were governed by $A",
        "did $A govern $B|was $B governed by $A|were $B governed by $A"
    },
    {
        "統治・現在",
        "$A governs $B|$A govern $B|$B is governed by $A|$B are governed by $A",
        "$A does not govern $B|$B is not governed by $A|$B are not governed by $A",
        "who governs $B|who govern $B|who is $B governed by|by who is $B governed|who are $B governed by|by who are $B governed",
        "what does $A govern|what do $A govern|what is governed by $A|what are governed by $A",
        "does $A govern $B|do $A govern $B|is $B governed by $A|are $B governed by $A"
    },
    {
        "指揮・過去",
        "$A commanded $B|$B was commanded by $A|$B were commanded by $A",
        "$A did not command $B|$B was not commanded by $A|$B were not commanded by $A",
        "who commanded $B|who was $B commanded by|by who was $B commanded|who were $B commanded by|by who were $B commanded",
        "what did $A command|what was commanded by $A|what were commanded by $A",
        "did $A command $B|was $B commanded by $A|were $B commanded by $A"
    },
    {
        "指揮・現在",
        "$A commands $B|$A command $B|$B is commanded by $A|$B are commanded by $A",
        "$A does not command $B|$B is not commanded by $A|$B are not commanded by $A",
        "who commands $B|who command $B|who is $B commanded by|by who is $B commanded|who are $B commanded by|by who are $B commanded",
        "what does $A command|what do $A command|what is commanded by $A|what are commanded by $A",
        "does $A command $B|do $A command $B|is $B commanded by $A|are $B commanded by $A"
    },
    {
        "管理・過去",
        "$A managed $B|$B was managed by $A|$B were managed by $A",
        "$A did not manage $B|$B was not managed by $A|$B were not managed by $A",
        "who managed $B|who was $B managed by|by who was $B managed|who were $B managed by|by who were $B managed",
        "what did $A manage|what was managed by $A|what were managed by $A",
        "did $A manage $B|was $B managed by $A|were $B managed by $A"
    },
    {
        "管理・現在",
        "$A manages $B|$A manage $B|$B is managed by $A|$B are managed by $A",
        "$A does not manage $B|$B is not managed by $A|$B are not managed by $A",
        "who manages $B|who manage $B|who is $B managed by|by who is $B managed|who are $B managed by|by who are $B managed",
        "what does $A manage|what do $A manage|what is managed by $A|what are managed by $A",
        "does $A manage $B|do $A manage $B|is $B managed by $A|are $B managed by $A"
    },
    {
        "指導・過去",
        "$A led $B|$B was led by $A|$B were led by $A",
        "$A did not lead $B|$B was not led by $A|$B were not led by $A",
        "who led $B|who was $B led by|by who was $B led|who were $B led by|by who were $B led",
        "what did $A lead|what was led by $A|what were led by $A",
        "did $A lead $B|was $B led by $A|were $B led by $A"
    },
    {
        "指導・現在",
        "$A leads $B|$A lead $B|$B is led by $A|$B are led by $A",
        "$A does not lead $B|$B is not led by $A|$B are not led by $A",
        "who leads $B|who lead $B|who is $B led by|by who is $B led|who are $B led by|by who are $B led",
        "what does $A lead|what do $A lead|what is led by $A|what are led by $A",
        "does $A lead $B|do $A lead $B|is $B led by $A|are $B led by $A"
    },
    {
        "資金供給・過去",
        "$A funded $B|$B was funded by $A|$B were funded by $A",
        "$A did not fund $B|$B was not funded by $A|$B were not funded by $A",
        "who funded $B|who was $B funded by|by who was $B funded|who were $B funded by|by who were $B funded",
        "what did $A fund|what was funded by $A|what were funded by $A",
        "did $A fund $B|was $B funded by $A|were $B funded by $A"
    },
    {
        "資金供給・現在",
        "$A funds $B|$A fund $B|$B is funded by $A|$B are funded by $A",
        "$A does not fund $B|$B is not funded by $A|$B are not funded by $A",
        "who funds $B|who fund $B|who is $B funded by|by who is $B funded|who are $B funded by|by who are $B funded",
        "what does $A fund|what do $A fund|what is funded by $A|what are funded by $A",
        "does $A fund $B|do $A fund $B|is $B funded by $A|are $B funded by $A"
    },
    {
        "後援・過去",
        "$A sponsored $B|$B was sponsored by $A|$B were sponsored by $A",
        "$A did not sponsor $B|$B was not sponsored by $A|$B were not sponsored by $A",
        "who sponsored $B|who was $B sponsored by|by who was $B sponsored|who were $B sponsored by|by who were $B sponsored",
        "what did $A sponsor|what was sponsored by $A|what were sponsored by $A",
        "did $A sponsor $B|was $B sponsored by $A|were $B sponsored by $A"
    },
    {
        "後援・現在",
        "$A sponsors $B|$A sponsor $B|$B is sponsored by $A|$B are sponsored by $A",
        "$A does not sponsor $B|$B is not sponsored by $A|$B are not sponsored by $A",
        "who sponsors $B|who sponsor $B|who is $B sponsored by|by who is $B sponsored|who are $B sponsored by|by who are $B sponsored",
        "what does $A sponsor|what do $A sponsor|what is sponsored by $A|what are sponsored by $A",
        "does $A sponsor $B|do $A sponsor $B|is $B sponsored by $A|are $B sponsored by $A"
    },
    {
        "運営・過去",
        "$A operated $B|$B was operated by $A|$B were operated by $A",
        "$A did not operate $B|$B was not operated by $A|$B were not operated by $A",
        "who operated $B|who was $B operated by|by who was $B operated|who were $B operated by|by who were $B operated",
        "what did $A operate|what was operated by $A|what were operated by $A",
        "did $A operate $B|was $B operated by $A|were $B operated by $A"
    },
    {
        "運営・現在",
        "$A operates $B|$A operate $B|$B is operated by $A|$B are operated by $A",
        "$A does not operate $B|$B is not operated by $A|$B are not operated by $A",
        "who operates $B|who operate $B|who is $B operated by|by who is $B operated|who are $B operated by|by who are $B operated",
        "what does $A operate|what do $A operate|what is operated by $A|what are operated by $A",
        "does $A operate $B|do $A operate $B|is $B operated by $A|are $B operated by $A"
    },
    {
        "参加団体・過去",
        "$A joined $B|$B was joined by $A|$B were joined by $A",
        "$A did not join $B|$B was not joined by $A|$B were not joined by $A",
        "who joined $B|who was $B joined by|by who was $B joined|who were $B joined by|by who were $B joined",
        "what did $A join|what was joined by $A|what were joined by $A",
        "did $A join $B|was $B joined by $A|were $B joined by $A"
    },
    {
        "参加団体・現在",
        "$A joins $B|$A join $B|$B is joined by $A|$B are joined by $A",
        "$A does not join $B|$B is not joined by $A|$B are not joined by $A",
        "who joins $B|who join $B|who is $B joined by|by who is $B joined|who are $B joined by|by who are $B joined",
        "what does $A join|what do $A join|what is joined by $A|what are joined by $A",
        "does $A join $B|do $A join $B|is $B joined by $A|are $B joined by $A"
    },
    {
        "組織離脱・過去",
        "$A left $B|$B was left by $A|$B were left by $A",
        "$A did not leave $B|$B was not left by $A|$B were not left by $A",
        "who left $B|who was $B left by|by who was $B left|who were $B left by|by who were $B left",
        "what did $A leave|what was left by $A|what were left by $A",
        "did $A leave $B|was $B left by $A|were $B left by $A"
    },
    {
        "組織離脱・現在",
        "$A leaves $B|$A leave $B|$B is left by $A|$B are left by $A",
        "$A does not leave $B|$B is not left by $A|$B are not left by $A",
        "who leaves $B|who leave $B|who is $B left by|by who is $B left|who are $B left by|by who are $B left",
        "what does $A leave|what do $A leave|what is left by $A|what are left by $A",
        "does $A leave $B|do $A leave $B|is $B left by $A|are $B left by $A"
    },
    {
        "任命・過去",
        "$A appointed $B|$B was appointed by $A|$B were appointed by $A",
        "$A did not appoint $B|$B was not appointed by $A|$B were not appointed by $A",
        "who appointed $B|who was $B appointed by|by who was $B appointed|who were $B appointed by|by who were $B appointed",
        "what did $A appoint|what was appointed by $A|what were appointed by $A",
        "did $A appoint $B|was $B appointed by $A|were $B appointed by $A"
    },
    {
        "任命・現在",
        "$A appoints $B|$A appoint $B|$B is appointed by $A|$B are appointed by $A",
        "$A does not appoint $B|$B is not appointed by $A|$B are not appointed by $A",
        "who appoints $B|who appoint $B|who is $B appointed by|by who is $B appointed|who are $B appointed by|by who are $B appointed",
        "what does $A appoint|what do $A appoint|what is appointed by $A|what are appointed by $A",
        "does $A appoint $B|do $A appoint $B|is $B appointed by $A|are $B appointed by $A"
    },
    {
        "認可・過去",
        "$A authorized $B|$B was authorized by $A|$B were authorized by $A",
        "$A did not authorize $B|$B was not authorized by $A|$B were not authorized by $A",
        "who authorized $B|who was $B authorized by|by who was $B authorized|who were $B authorized by|by who were $B authorized",
        "what did $A authorize|what was authorized by $A|what were authorized by $A",
        "did $A authorize $B|was $B authorized by $A|were $B authorized by $A"
    },
    {
        "認可・現在",
        "$A authorizes $B|$A authorize $B|$B is authorized by $A|$B are authorized by $A",
        "$A does not authorize $B|$B is not authorized by $A|$B are not authorized by $A",
        "who authorizes $B|who authorize $B|who is $B authorized by|by who is $B authorized|who are $B authorized by|by who are $B authorized",
        "what does $A authorize|what do $A authorize|what is authorized by $A|what are authorized by $A",
        "does $A authorize $B|do $A authorize $B|is $B authorized by $A|are $B authorized by $A"
    },
    {
        "制定・過去",
        "$A enacted $B|$B was enacted by $A|$B were enacted by $A",
        "$A did not enact $B|$B was not enacted by $A|$B were not enacted by $A",
        "who enacted $B|who was $B enacted by|by who was $B enacted|who were $B enacted by|by who were $B enacted",
        "what did $A enact|what was enacted by $A|what were enacted by $A",
        "did $A enact $B|was $B enacted by $A|were $B enacted by $A"
    },
    {
        "制定・現在",
        "$A enacts $B|$A enact $B|$B is enacted by $A|$B are enacted by $A",
        "$A does not enact $B|$B is not enacted by $A|$B are not enacted by $A",
        "who enacts $B|who enact $B|who is $B enacted by|by who is $B enacted|who are $B enacted by|by who are $B enacted",
        "what does $A enact|what do $A enact|what is enacted by $A|what are enacted by $A",
        "does $A enact $B|do $A enact $B|is $B enacted by $A|are $B enacted by $A"
    },
    {
        "撤廃・過去",
        "$A abolished $B|$B was abolished by $A|$B were abolished by $A",
        "$A did not abolish $B|$B was not abolished by $A|$B were not abolished by $A",
        "who abolished $B|who was $B abolished by|by who was $B abolished|who were $B abolished by|by who were $B abolished",
        "what did $A abolish|what was abolished by $A|what were abolished by $A",
        "did $A abolish $B|was $B abolished by $A|were $B abolished by $A"
    },
    {
        "撤廃・現在",
        "$A abolishes $B|$A abolish $B|$B is abolished by $A|$B are abolished by $A",
        "$A does not abolish $B|$B is not abolished by $A|$B are not abolished by $A",
        "who abolishes $B|who abolish $B|who is $B abolished by|by who is $B abolished|who are $B abolished by|by who are $B abolished",
        "what does $A abolish|what do $A abolish|what is abolished by $A|what are abolished by $A",
        "does $A abolish $B|do $A abolish $B|is $B abolished by $A|are $B abolished by $A"
    },
    {
        "承認・過去",
        "$A approved $B|$B was approved by $A|$B were approved by $A",
        "$A did not approve $B|$B was not approved by $A|$B were not approved by $A",
        "who approved $B|who was $B approved by|by who was $B approved|who were $B approved by|by who were $B approved",
        "what did $A approve|what was approved by $A|what were approved by $A",
        "did $A approve $B|was $B approved by $A|were $B approved by $A"
    },
    {
        "承認・現在",
        "$A approves $B|$A approve $B|$B is approved by $A|$B are approved by $A",
        "$A does not approve $B|$B is not approved by $A|$B are not approved by $A",
        "who approves $B|who approve $B|who is $B approved by|by who is $B approved|who are $B approved by|by who are $B approved",
        "what does $A approve|what do $A approve|what is approved by $A|what are approved by $A",
        "does $A approve $B|do $A approve $B|is $B approved by $A|are $B approved by $A"
    },
    {
        "統合・過去",
        "$A merged $B|$B was merged by $A|$B were merged by $A",
        "$A did not merge $B|$B was not merged by $A|$B were not merged by $A",
        "who merged $B|who was $B merged by|by who was $B merged|who were $B merged by|by who were $B merged",
        "what did $A merge|what was merged by $A|what were merged by $A",
        "did $A merge $B|was $B merged by $A|were $B merged by $A"
    },
    {
        "統合・現在",
        "$A merges $B|$A merge $B|$B is merged by $A|$B are merged by $A",
        "$A does not merge $B|$B is not merged by $A|$B are not merged by $A",
        "who merges $B|who merge $B|who is $B merged by|by who is $B merged|who are $B merged by|by who are $B merged",
        "what does $A merge|what do $A merge|what is merged by $A|what are merged by $A",
        "does $A merge $B|do $A merge $B|is $B merged by $A|are $B merged by $A"
    },
    {
        "所属",
        "$A is a member of $B|$A belongs to the organization $B|$A is affiliated with $B",
        "",
        "who is a member of $B|who is affiliated with $B",
        "what organization is $A a member of|what organization is $A affiliated with|what is $A a member of",
        ""
    },
    {
        "代表職",
        "$A is the president of $B|$A is president of $B",
        "",
        "who is the president of $B|who is president of $B",
        "what is $A the president of|what is $A president of",
        ""
    },
    {
        "卒業",
        "$A graduated from $B",
        "",
        "who graduated from $B",
        "where did $A graduate from|what school did $A graduate from|what university did $A graduate from",
        ""
    },
    {
        "所属職場",
        "$A works for $B|$A is employed by $B",
        "",
        "who works for $B|who is employed by $B",
        "who does $A work for|what company does $A work for|who is $A employed by",
        ""
    },
};
HC_TABLE(institution)
