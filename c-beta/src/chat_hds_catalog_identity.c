/* SPDX-License-Identifier: Apache-2.0 */
#include "chat_hds_catalog.h"
/* Relation forms are capability data, not assertions about actual entities. */
static const HmCatalogRule rules[]={
    {
        "別名",
        "$A is called $B|$A is also called $B|$A is known as $B|$A is also known as $B|$A goes by the name $B",
        "$A is not called $B",
        "who is called $B|what is called $B|who is known as $B|what is known as $B",
        "what is $A called|what is $A known as|what is another name for $A|what is the name of $A",
        "is $A called $B|is $A known as $B"
    },
    {
        "過去の名称",
        "$A was called $B|$A was known as $B|$A was named $B",
        "$A was not called $B",
        "who was called $B|what was called $B|what was named $B",
        "what was $A called|what was $A known as|what was $A named",
        "was $A called $B|was $A named $B"
    },
    {
        "略称",
        "$A stands for $B|$A is short for $B",
        "",
        "what stands for $B|what is short for $B",
        "what does $A stand for|what is $A short for",
        "does $A stand for $B"
    },
    {
        "命名由来",
        "$A was named after $B|$A is named after $B",
        "",
        "what was named after $B|what is named after $B",
        "who was $A named after|what was $A named after|who is $A named after|what is $A named after",
        ""
    },
    {
        "意味",
        "$A means $B|$A refers to $B|$A denotes $B",
        "",
        "what means $B|what refers to $B",
        "what does $A mean|what does $A refer to|what does $A denote",
        ""
    },
    {
        "専門名称",
        "$A is a type of $B|$A is a kind of $B|$A is a form of $B",
        "",
        "what is a kind of $B|what is a type of $B",
        "what type of thing is $A|what kind of thing is $A|what is $A a type of",
        ""
    },
    {
        "構成分類",
        "$A belongs to the category of $B|$A is classified as $B",
        "",
        "what is classified as $B",
        "how is $A classified|what is $A classified as",
        ""
    },
    {
        "肩書",
        "$A holds the title of $B|$A has the title of $B|$A serves as $B",
        "",
        "who holds the title of $B|who serves as $B",
        "what title does $A hold|what role does $A serve in|what does $A serve as",
        ""
    },
    {
        "旧肩書",
        "$A served as $B|$A held the title of $B|$A was appointed as $B",
        "",
        "who served as $B|who held the title of $B|who was appointed as $B",
        "what did $A serve as|what title did $A hold|what role was $A appointed to",
        ""
    },
    {
        "あだ名",
        "$A has the nickname $B|$A is nicknamed $B",
        "",
        "who is nicknamed $B|who has the nickname $B",
        "what is the nickname of $A|what is $A nicknamed",
        ""
    },
};
HC_TABLE(identity)
