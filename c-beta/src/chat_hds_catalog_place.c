/* SPDX-License-Identifier: Apache-2.0 */
#include "chat_hds_catalog.h"
/* Relation forms are capability data, not assertions about actual entities. */
static const HmCatalogRule rules[]={
    {
        "出身・過去",
        "$A came from $B",
        "$A did not come from $B",
        "who came from $B",
        "where did $A come from|where did $A come",
        "did $A come from $B"
    },
    {
        "出身・現在",
        "$A comes from $B|$A come from $B",
        "$A does not come from $B",
        "who comes from $B|who come from $B",
        "where does $A come from|where do $A come from|where does $A come|where do $A come",
        "does $A come from $B|do $A come from $B"
    },
    {
        "居住・過去",
        "$A lived in $B",
        "$A did not live in $B",
        "who lived in $B",
        "where did $A live in|where did $A live",
        "did $A live in $B"
    },
    {
        "居住・現在",
        "$A lives in $B|$A live in $B",
        "$A does not live in $B",
        "who lives in $B|who live in $B",
        "where does $A live in|where do $A live in|where does $A live|where do $A live",
        "does $A live in $B|do $A live in $B"
    },
    {
        "勤務場所・過去",
        "$A worked in $B",
        "$A did not work in $B",
        "who worked in $B",
        "where did $A work in|where did $A work",
        "did $A work in $B"
    },
    {
        "勤務場所・現在",
        "$A works in $B|$A work in $B",
        "$A does not work in $B",
        "who works in $B|who work in $B",
        "where does $A work in|where do $A work in|where does $A work|where do $A work",
        "does $A work in $B|do $A work in $B"
    },
    {
        "宿泊・過去",
        "$A stayed at $B",
        "$A did not stay at $B",
        "who stayed at $B",
        "where did $A stay at|where did $A stay",
        "did $A stay at $B"
    },
    {
        "宿泊・現在",
        "$A stays at $B|$A stay at $B",
        "$A does not stay at $B",
        "who stays at $B|who stay at $B",
        "where does $A stay at|where do $A stay at|where does $A stay|where do $A stay",
        "does $A stay at $B|do $A stay at $B"
    },
    {
        "移住先・過去",
        "$A moved to $B",
        "$A did not move to $B",
        "who moved to $B",
        "where did $A move to|where did $A move",
        "did $A move to $B"
    },
    {
        "移住先・現在",
        "$A moves to $B|$A move to $B",
        "$A does not move to $B",
        "who moves to $B|who move to $B",
        "where does $A move to|where do $A move to|where does $A move|where do $A move",
        "does $A move to $B|do $A move to $B"
    },
    {
        "旅行先・過去",
        "$A traveled to $B",
        "$A did not travel to $B",
        "who traveled to $B",
        "where did $A travel to|where did $A travel",
        "did $A travel to $B"
    },
    {
        "旅行先・現在",
        "$A travels to $B|$A travel to $B",
        "$A does not travel to $B",
        "who travels to $B|who travel to $B",
        "where does $A travel to|where do $A travel to|where does $A travel|where do $A travel",
        "does $A travel to $B|do $A travel to $B"
    },
    {
        "帰還先・過去",
        "$A returned to $B",
        "$A did not return to $B",
        "who returned to $B",
        "where did $A return to|where did $A return",
        "did $A return to $B"
    },
    {
        "帰還先・現在",
        "$A returns to $B|$A return to $B",
        "$A does not return to $B",
        "who returns to $B|who return to $B",
        "where does $A return to|where do $A return to|where does $A return|where do $A return",
        "does $A return to $B|do $A return to $B"
    },
    {
        "避難先・過去",
        "$A fled to $B",
        "$A did not flee to $B",
        "who fled to $B",
        "where did $A flee to|where did $A flee",
        "did $A flee to $B"
    },
    {
        "避難先・現在",
        "$A flees to $B|$A flee to $B",
        "$A does not flee to $B",
        "who flees to $B|who flee to $B",
        "where does $A flee to|where do $A flee to|where does $A flee|where do $A flee",
        "does $A flee to $B|do $A flee to $B"
    },
    {
        "上陸先・過去",
        "$A landed in $B",
        "$A did not land in $B",
        "who landed in $B",
        "where did $A land in|where did $A land",
        "did $A land in $B"
    },
    {
        "上陸先・現在",
        "$A lands in $B|$A land in $B",
        "$A does not land in $B",
        "who lands in $B|who land in $B",
        "where does $A land in|where do $A land in|where does $A land|where do $A land",
        "does $A land in $B|do $A land in $B"
    },
    {
        "到達・過去",
        "$A arrived in $B",
        "$A did not arrive in $B",
        "who arrived in $B",
        "where did $A arrive in|where did $A arrive",
        "did $A arrive in $B"
    },
    {
        "到達・現在",
        "$A arrives in $B|$A arrive in $B",
        "$A does not arrive in $B",
        "who arrives in $B|who arrive in $B",
        "where does $A arrive in|where do $A arrive in|where does $A arrive|where do $A arrive",
        "does $A arrive in $B|do $A arrive in $B"
    },
    {
        "出発地・過去",
        "$A departed from $B",
        "$A did not depart from $B",
        "who departed from $B",
        "where did $A depart from|where did $A depart",
        "did $A depart from $B"
    },
    {
        "出発地・現在",
        "$A departs from $B|$A depart from $B",
        "$A does not depart from $B",
        "who departs from $B|who depart from $B",
        "where does $A depart from|where do $A depart from|where does $A depart|where do $A depart",
        "does $A depart from $B|do $A depart from $B"
    },
    {
        "入場・過去",
        "$A entered $B",
        "$A did not enter $B",
        "who entered $B",
        "where did $A enter",
        "did $A enter $B"
    },
    {
        "入場・現在",
        "$A enters $B|$A enter $B",
        "$A does not enter $B",
        "who enters $B|who enter $B",
        "where does $A enter|where do $A enter",
        "does $A enter $B|do $A enter $B"
    },
    {
        "滞在・過去",
        "$A remained in $B",
        "$A did not remain in $B",
        "who remained in $B",
        "where did $A remain in|where did $A remain",
        "did $A remain in $B"
    },
    {
        "滞在・現在",
        "$A remains in $B|$A remain in $B",
        "$A does not remain in $B",
        "who remains in $B|who remain in $B",
        "where does $A remain in|where do $A remain in|where does $A remain|where do $A remain",
        "does $A remain in $B|do $A remain in $B"
    },
    {
        "探索先・過去",
        "$A searched in $B",
        "$A did not search in $B",
        "who searched in $B",
        "where did $A search in|where did $A search",
        "did $A search in $B"
    },
    {
        "探索先・現在",
        "$A searches in $B|$A search in $B",
        "$A does not search in $B",
        "who searches in $B|who search in $B",
        "where does $A search in|where do $A search in|where does $A search|where do $A search",
        "does $A search in $B|do $A search in $B"
    },
    {
        "所在地",
        "$A is located in $B|$A is situated in $B|$A is based in $B|$A lies in $B",
        "$A is not located in $B",
        "what is located in $B|what is situated in $B|what is based in $B",
        "where is $A located|where is $A situated|where is $A based|where does $A lie",
        "is $A located in $B"
    },
    {
        "出生地",
        "$A was born in $B|$A was born at $B",
        "",
        "who was born in $B|who was born at $B",
        "where was $A born",
        "was $A born in $B"
    },
    {
        "本拠地",
        "$A has its headquarters in $B|$A is headquartered in $B",
        "",
        "what is headquartered in $B|which organization has its headquarters in $B",
        "where is $A headquartered|where are the headquarters of $A|where does $A have its headquarters",
        ""
    },
    {
        "埋葬地",
        "$A was buried in $B|$A was buried at $B",
        "",
        "who was buried in $B|who was buried at $B",
        "where was $A buried",
        ""
    },
    {
        "設置地",
        "$A was installed in $B|$A was installed at $B",
        "",
        "what was installed in $B|what was installed at $B",
        "where was $A installed",
        ""
    },
    {
        "接続地",
        "$A is connected to $B|$B is connected to $A",
        "",
        "what is connected to $B",
        "what is $A connected to",
        "is $A connected to $B"
    },
};
HC_TABLE(place)
