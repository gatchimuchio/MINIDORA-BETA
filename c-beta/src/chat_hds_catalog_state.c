/* SPDX-License-Identifier: Apache-2.0 */
#include "chat_hds_catalog.h"
/* Relation forms are capability data, not assertions about actual entities. */
static const HmCatalogRule rules[]={
    {
        "依存・過去",
        "$A depended on $B",
        "$A did not depend on $B",
        "who depended on $B",
        "what did $A depend on",
        "did $A depend on $B"
    },
    {
        "依存・現在",
        "$A depends on $B|$A depend on $B",
        "$A does not depend on $B",
        "who depends on $B|who depend on $B",
        "what does $A depend on|what do $A depend on",
        "does $A depend on $B|do $A depend on $B"
    },
    {
        "関心・過去",
        "$A cared about $B",
        "$A did not care about $B",
        "who cared about $B",
        "what did $A care about",
        "did $A care about $B"
    },
    {
        "関心・現在",
        "$A cares about $B|$A care about $B",
        "$A does not care about $B",
        "who cares about $B|who care about $B",
        "what does $A care about|what do $A care about",
        "does $A care about $B|do $A care about $B"
    },
    {
        "希望・過去",
        "$A hoped for $B",
        "$A did not hope for $B",
        "who hoped for $B",
        "what did $A hope for",
        "did $A hope for $B"
    },
    {
        "希望・現在",
        "$A hopes for $B|$A hope for $B",
        "$A does not hope for $B",
        "who hopes for $B|who hope for $B",
        "what does $A hope for|what do $A hope for",
        "does $A hope for $B|do $A hope for $B"
    },
    {
        "信頼・過去",
        "$A trusted $B",
        "$A did not trust $B",
        "who trusted $B",
        "what did $A trust",
        "did $A trust $B"
    },
    {
        "信頼・現在",
        "$A trusts $B|$A trust $B",
        "$A does not trust $B",
        "who trusts $B|who trust $B",
        "what does $A trust|what do $A trust",
        "does $A trust $B|do $A trust $B"
    },
    {
        "恐れ・過去",
        "$A feared $B",
        "$A did not fear $B",
        "who feared $B",
        "what did $A fear",
        "did $A fear $B"
    },
    {
        "恐れ・現在",
        "$A fears $B|$A fear $B",
        "$A does not fear $B",
        "who fears $B|who fear $B",
        "what does $A fear|what do $A fear",
        "does $A fear $B|do $A fear $B"
    },
    {
        "好み・過去",
        "$A preferred $B",
        "$A did not prefer $B",
        "who preferred $B",
        "what did $A prefer",
        "did $A prefer $B"
    },
    {
        "好み・現在",
        "$A prefers $B|$A prefer $B",
        "$A does not prefer $B",
        "who prefers $B|who prefer $B",
        "what does $A prefer|what do $A prefer",
        "does $A prefer $B|do $A prefer $B"
    },
    {
        "感嘆・過去",
        "$A admired $B",
        "$A did not admire $B",
        "who admired $B",
        "what did $A admire",
        "did $A admire $B"
    },
    {
        "感嘆・現在",
        "$A admires $B|$A admire $B",
        "$A does not admire $B",
        "who admires $B|who admire $B",
        "what does $A admire|what do $A admire",
        "does $A admire $B|do $A admire $B"
    },
    {
        "嫌悪・過去",
        "$A disliked $B",
        "$A did not dislike $B",
        "who disliked $B",
        "what did $A dislike",
        "did $A dislike $B"
    },
    {
        "嫌悪・現在",
        "$A dislikes $B|$A dislike $B",
        "$A does not dislike $B",
        "who dislikes $B|who dislike $B",
        "what does $A dislike|what do $A dislike",
        "does $A dislike $B|do $A dislike $B"
    },
    {
        "享受・過去",
        "$A enjoyed $B",
        "$A did not enjoy $B",
        "who enjoyed $B",
        "what did $A enjoy",
        "did $A enjoy $B"
    },
    {
        "享受・現在",
        "$A enjoys $B|$A enjoy $B",
        "$A does not enjoy $B",
        "who enjoys $B|who enjoy $B",
        "what does $A enjoy|what do $A enjoy",
        "does $A enjoy $B|do $A enjoy $B"
    },
    {
        "必要性・過去",
        "$A needed $B",
        "$A did not need $B",
        "who needed $B",
        "what did $A need",
        "did $A need $B"
    },
    {
        "必要性・現在",
        "$A needs $B|$A need $B",
        "$A does not need $B",
        "who needs $B|who need $B",
        "what does $A need|what do $A need",
        "does $A need $B|do $A need $B"
    },
    {
        "欲求・過去",
        "$A wanted $B",
        "$A did not want $B",
        "who wanted $B",
        "what did $A want",
        "did $A want $B"
    },
    {
        "欲求・現在",
        "$A wants $B|$A want $B",
        "$A does not want $B",
        "who wants $B|who want $B",
        "what does $A want|what do $A want",
        "does $A want $B|do $A want $B"
    },
    {
        "原因",
        "$A happened because of $B|$A occurred because of $B|$A was caused by $B",
        "",
        "what happened because of $B|what was caused by $B",
        "why did $A happen|why did $A occur|what caused $A",
        ""
    },
    {
        "影響原因",
        "$A is due to $B|$A results from $B",
        "",
        "what is due to $B|what results from $B",
        "what is $A due to|what does $A result from",
        ""
    },
    {
        "能力熟練",
        "$A specializes in $B|$A is skilled in $B|$A is proficient in $B",
        "",
        "who specializes in $B|who is skilled in $B",
        "what does $A specialize in|what is $A skilled in|what is $A proficient in",
        ""
    },
    {
        "関心対象",
        "$A is interested in $B",
        "$A is not interested in $B",
        "who is interested in $B",
        "what is $A interested in",
        "is $A interested in $B"
    },
    {
        "恐怖対象",
        "$A is afraid of $B|$A is scared of $B",
        "$A is not afraid of $B",
        "who is afraid of $B|who is scared of $B",
        "what is $A afraid of|what is $A scared of",
        "is $A afraid of $B"
    },
};
HC_TABLE(state)
