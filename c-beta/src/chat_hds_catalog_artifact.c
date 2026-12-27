/* SPDX-License-Identifier: Apache-2.0 */
#include "chat_hds_catalog.h"
/* Relation forms are capability data, not assertions about actual entities. */
static const HmCatalogRule rules[]={
    {
        "発明・過去",
        "$A invented $B|$B was invented by $A|$B were invented by $A",
        "$A did not invent $B|$B was not invented by $A|$B were not invented by $A",
        "who invented $B|who was $B invented by|by who was $B invented|who were $B invented by|by who were $B invented",
        "what did $A invent|what was invented by $A|what were invented by $A",
        "did $A invent $B|was $B invented by $A|were $B invented by $A"
    },
    {
        "発明・現在",
        "$A invents $B|$A invent $B|$B is invented by $A|$B are invented by $A",
        "$A does not invent $B|$B is not invented by $A|$B are not invented by $A",
        "who invents $B|who invent $B|who is $B invented by|by who is $B invented|who are $B invented by|by who are $B invented",
        "what does $A invent|what do $A invent|what is invented by $A|what are invented by $A",
        "does $A invent $B|do $A invent $B|is $B invented by $A|are $B invented by $A"
    },
    {
        "設計・過去",
        "$A designed $B|$B was designed by $A|$B were designed by $A",
        "$A did not design $B|$B was not designed by $A|$B were not designed by $A",
        "who designed $B|who was $B designed by|by who was $B designed|who were $B designed by|by who were $B designed",
        "what did $A design|what was designed by $A|what were designed by $A",
        "did $A design $B|was $B designed by $A|were $B designed by $A"
    },
    {
        "設計・現在",
        "$A designs $B|$A design $B|$B is designed by $A|$B are designed by $A",
        "$A does not design $B|$B is not designed by $A|$B are not designed by $A",
        "who designs $B|who design $B|who is $B designed by|by who is $B designed|who are $B designed by|by who are $B designed",
        "what does $A design|what do $A design|what is designed by $A|what are designed by $A",
        "does $A design $B|do $A design $B|is $B designed by $A|are $B designed by $A"
    },
    {
        "製作・過去",
        "$A made $B|$B was made by $A|$B were made by $A",
        "$A did not make $B|$B was not made by $A|$B were not made by $A",
        "who made $B|who was $B made by|by who was $B made|who were $B made by|by who were $B made",
        "what did $A make|what was made by $A|what were made by $A",
        "did $A make $B|was $B made by $A|were $B made by $A"
    },
    {
        "製作・現在",
        "$A makes $B|$A make $B|$B is made by $A|$B are made by $A",
        "$A does not make $B|$B is not made by $A|$B are not made by $A",
        "who makes $B|who make $B|who is $B made by|by who is $B made|who are $B made by|by who are $B made",
        "what does $A make|what do $A make|what is made by $A|what are made by $A",
        "does $A make $B|do $A make $B|is $B made by $A|are $B made by $A"
    },
    {
        "建設・過去",
        "$A built $B|$B was built by $A|$B were built by $A",
        "$A did not build $B|$B was not built by $A|$B were not built by $A",
        "who built $B|who was $B built by|by who was $B built|who were $B built by|by who were $B built",
        "what did $A build|what was built by $A|what were built by $A",
        "did $A build $B|was $B built by $A|were $B built by $A"
    },
    {
        "建設・現在",
        "$A builds $B|$A build $B|$B is built by $A|$B are built by $A",
        "$A does not build $B|$B is not built by $A|$B are not built by $A",
        "who builds $B|who build $B|who is $B built by|by who is $B built|who are $B built by|by who are $B built",
        "what does $A build|what do $A build|what is built by $A|what are built by $A",
        "does $A build $B|do $A build $B|is $B built by $A|are $B built by $A"
    },
    {
        "執筆・過去",
        "$A wrote $B|$B was written by $A|$B were written by $A",
        "$A did not write $B|$B was not written by $A|$B were not written by $A",
        "who wrote $B|who was $B written by|by who was $B written|who were $B written by|by who were $B written",
        "what did $A write|what was written by $A|what were written by $A",
        "did $A write $B|was $B written by $A|were $B written by $A"
    },
    {
        "執筆・現在",
        "$A writes $B|$A write $B|$B is written by $A|$B are written by $A",
        "$A does not write $B|$B is not written by $A|$B are not written by $A",
        "who writes $B|who write $B|who is $B written by|by who is $B written|who are $B written by|by who are $B written",
        "what does $A write|what do $A write|what is written by $A|what are written by $A",
        "does $A write $B|do $A write $B|is $B written by $A|are $B written by $A"
    },
    {
        "作曲・過去",
        "$A composed $B|$B was composed by $A|$B were composed by $A",
        "$A did not compose $B|$B was not composed by $A|$B were not composed by $A",
        "who composed $B|who was $B composed by|by who was $B composed|who were $B composed by|by who were $B composed",
        "what did $A compose|what was composed by $A|what were composed by $A",
        "did $A compose $B|was $B composed by $A|were $B composed by $A"
    },
    {
        "作曲・現在",
        "$A composes $B|$A compose $B|$B is composed by $A|$B are composed by $A",
        "$A does not compose $B|$B is not composed by $A|$B are not composed by $A",
        "who composes $B|who compose $B|who is $B composed by|by who is $B composed|who are $B composed by|by who are $B composed",
        "what does $A compose|what do $A compose|what is composed by $A|what are composed by $A",
        "does $A compose $B|do $A compose $B|is $B composed by $A|are $B composed by $A"
    },
    {
        "描画・過去",
        "$A painted $B|$B was painted by $A|$B were painted by $A",
        "$A did not paint $B|$B was not painted by $A|$B were not painted by $A",
        "who painted $B|who was $B painted by|by who was $B painted|who were $B painted by|by who were $B painted",
        "what did $A paint|what was painted by $A|what were painted by $A",
        "did $A paint $B|was $B painted by $A|were $B painted by $A"
    },
    {
        "描画・現在",
        "$A paints $B|$A paint $B|$B is painted by $A|$B are painted by $A",
        "$A does not paint $B|$B is not painted by $A|$B are not painted by $A",
        "who paints $B|who paint $B|who is $B painted by|by who is $B painted|who are $B painted by|by who are $B painted",
        "what does $A paint|what do $A paint|what is painted by $A|what are painted by $A",
        "does $A paint $B|do $A paint $B|is $B painted by $A|are $B painted by $A"
    },
    {
        "撮影・過去",
        "$A photographed $B|$B was photographed by $A|$B were photographed by $A",
        "$A did not photograph $B|$B was not photographed by $A|$B were not photographed by $A",
        "who photographed $B|who was $B photographed by|by who was $B photographed|who were $B photographed by|by who were $B photographed",
        "what did $A photograph|what was photographed by $A|what were photographed by $A",
        "did $A photograph $B|was $B photographed by $A|were $B photographed by $A"
    },
    {
        "撮影・現在",
        "$A photographs $B|$A photograph $B|$B is photographed by $A|$B are photographed by $A",
        "$A does not photograph $B|$B is not photographed by $A|$B are not photographed by $A",
        "who photographs $B|who photograph $B|who is $B photographed by|by who is $B photographed|who are $B photographed by|by who are $B photographed",
        "what does $A photograph|what do $A photograph|what is photographed by $A|what are photographed by $A",
        "does $A photograph $B|do $A photograph $B|is $B photographed by $A|are $B photographed by $A"
    },
    {
        "出版・過去",
        "$A published $B|$B was published by $A|$B were published by $A",
        "$A did not publish $B|$B was not published by $A|$B were not published by $A",
        "who published $B|who was $B published by|by who was $B published|who were $B published by|by who were $B published",
        "what did $A publish|what was published by $A|what were published by $A",
        "did $A publish $B|was $B published by $A|were $B published by $A"
    },
    {
        "出版・現在",
        "$A publishes $B|$A publish $B|$B is published by $A|$B are published by $A",
        "$A does not publish $B|$B is not published by $A|$B are not published by $A",
        "who publishes $B|who publish $B|who is $B published by|by who is $B published|who are $B published by|by who are $B published",
        "what does $A publish|what do $A publish|what is published by $A|what are published by $A",
        "does $A publish $B|do $A publish $B|is $B published by $A|are $B published by $A"
    },
    {
        "修理・過去",
        "$A repaired $B|$B was repaired by $A|$B were repaired by $A",
        "$A did not repair $B|$B was not repaired by $A|$B were not repaired by $A",
        "who repaired $B|who was $B repaired by|by who was $B repaired|who were $B repaired by|by who were $B repaired",
        "what did $A repair|what was repaired by $A|what were repaired by $A",
        "did $A repair $B|was $B repaired by $A|were $B repaired by $A"
    },
    {
        "修理・現在",
        "$A repairs $B|$A repair $B|$B is repaired by $A|$B are repaired by $A",
        "$A does not repair $B|$B is not repaired by $A|$B are not repaired by $A",
        "who repairs $B|who repair $B|who is $B repaired by|by who is $B repaired|who are $B repaired by|by who are $B repaired",
        "what does $A repair|what do $A repair|what is repaired by $A|what are repaired by $A",
        "does $A repair $B|do $A repair $B|is $B repaired by $A|are $B repaired by $A"
    },
    {
        "製造・過去",
        "$A manufactured $B|$B was manufactured by $A|$B were manufactured by $A",
        "$A did not manufacture $B|$B was not manufactured by $A|$B were not manufactured by $A",
        "who manufactured $B|who was $B manufactured by|by who was $B manufactured|who were $B manufactured by|by who were $B manufactured",
        "what did $A manufacture|what was manufactured by $A|what were manufactured by $A",
        "did $A manufacture $B|was $B manufactured by $A|were $B manufactured by $A"
    },
    {
        "製造・現在",
        "$A manufactures $B|$A manufacture $B|$B is manufactured by $A|$B are manufactured by $A",
        "$A does not manufacture $B|$B is not manufactured by $A|$B are not manufactured by $A",
        "who manufactures $B|who manufacture $B|who is $B manufactured by|by who is $B manufactured|who are $B manufactured by|by who are $B manufactured",
        "what does $A manufacture|what do $A manufacture|what is manufactured by $A|what are manufactured by $A",
        "does $A manufacture $B|do $A manufacture $B|is $B manufactured by $A|are $B manufactured by $A"
    },
    {
        "発見・過去",
        "$A discovered $B|$B was discovered by $A|$B were discovered by $A",
        "$A did not discover $B|$B was not discovered by $A|$B were not discovered by $A",
        "who discovered $B|who was $B discovered by|by who was $B discovered|who were $B discovered by|by who were $B discovered",
        "what did $A discover|what was discovered by $A|what were discovered by $A",
        "did $A discover $B|was $B discovered by $A|were $B discovered by $A"
    },
    {
        "発見・現在",
        "$A discovers $B|$A discover $B|$B is discovered by $A|$B are discovered by $A",
        "$A does not discover $B|$B is not discovered by $A|$B are not discovered by $A",
        "who discovers $B|who discover $B|who is $B discovered by|by who is $B discovered|who are $B discovered by|by who are $B discovered",
        "what does $A discover|what do $A discover|what is discovered by $A|what are discovered by $A",
        "does $A discover $B|do $A discover $B|is $B discovered by $A|are $B discovered by $A"
    },
    {
        "発掘・過去",
        "$A excavated $B|$B was excavated by $A|$B were excavated by $A",
        "$A did not excavate $B|$B was not excavated by $A|$B were not excavated by $A",
        "who excavated $B|who was $B excavated by|by who was $B excavated|who were $B excavated by|by who were $B excavated",
        "what did $A excavate|what was excavated by $A|what were excavated by $A",
        "did $A excavate $B|was $B excavated by $A|were $B excavated by $A"
    },
    {
        "発掘・現在",
        "$A excavates $B|$A excavate $B|$B is excavated by $A|$B are excavated by $A",
        "$A does not excavate $B|$B is not excavated by $A|$B are not excavated by $A",
        "who excavates $B|who excavate $B|who is $B excavated by|by who is $B excavated|who are $B excavated by|by who are $B excavated",
        "what does $A excavate|what do $A excavate|what is excavated by $A|what are excavated by $A",
        "does $A excavate $B|do $A excavate $B|is $B excavated by $A|are $B excavated by $A"
    },
    {
        "翻訳・過去",
        "$A translated $B|$B was translated by $A|$B were translated by $A",
        "$A did not translate $B|$B was not translated by $A|$B were not translated by $A",
        "who translated $B|who was $B translated by|by who was $B translated|who were $B translated by|by who were $B translated",
        "what did $A translate|what was translated by $A|what were translated by $A",
        "did $A translate $B|was $B translated by $A|were $B translated by $A"
    },
    {
        "翻訳・現在",
        "$A translates $B|$A translate $B|$B is translated by $A|$B are translated by $A",
        "$A does not translate $B|$B is not translated by $A|$B are not translated by $A",
        "who translates $B|who translate $B|who is $B translated by|by who is $B translated|who are $B translated by|by who are $B translated",
        "what does $A translate|what do $A translate|what is translated by $A|what are translated by $A",
        "does $A translate $B|do $A translate $B|is $B translated by $A|are $B translated by $A"
    },
    {
        "編集・過去",
        "$A edited $B|$B was edited by $A|$B were edited by $A",
        "$A did not edit $B|$B was not edited by $A|$B were not edited by $A",
        "who edited $B|who was $B edited by|by who was $B edited|who were $B edited by|by who were $B edited",
        "what did $A edit|what was edited by $A|what were edited by $A",
        "did $A edit $B|was $B edited by $A|were $B edited by $A"
    },
    {
        "編集・現在",
        "$A edits $B|$A edit $B|$B is edited by $A|$B are edited by $A",
        "$A does not edit $B|$B is not edited by $A|$B are not edited by $A",
        "who edits $B|who edit $B|who is $B edited by|by who is $B edited|who are $B edited by|by who are $B edited",
        "what does $A edit|what do $A edit|what is edited by $A|what are edited by $A",
        "does $A edit $B|do $A edit $B|is $B edited by $A|are $B edited by $A"
    },
    {
        "収集・過去",
        "$A collected $B|$B was collected by $A|$B were collected by $A",
        "$A did not collect $B|$B was not collected by $A|$B were not collected by $A",
        "who collected $B|who was $B collected by|by who was $B collected|who were $B collected by|by who were $B collected",
        "what did $A collect|what was collected by $A|what were collected by $A",
        "did $A collect $B|was $B collected by $A|were $B collected by $A"
    },
    {
        "収集・現在",
        "$A collects $B|$A collect $B|$B is collected by $A|$B are collected by $A",
        "$A does not collect $B|$B is not collected by $A|$B are not collected by $A",
        "who collects $B|who collect $B|who is $B collected by|by who is $B collected|who are $B collected by|by who are $B collected",
        "what does $A collect|what do $A collect|what is collected by $A|what are collected by $A",
        "does $A collect $B|do $A collect $B|is $B collected by $A|are $B collected by $A"
    },
    {
        "保存・過去",
        "$A preserved $B|$B was preserved by $A|$B were preserved by $A",
        "$A did not preserve $B|$B was not preserved by $A|$B were not preserved by $A",
        "who preserved $B|who was $B preserved by|by who was $B preserved|who were $B preserved by|by who were $B preserved",
        "what did $A preserve|what was preserved by $A|what were preserved by $A",
        "did $A preserve $B|was $B preserved by $A|were $B preserved by $A"
    },
    {
        "保存・現在",
        "$A preserves $B|$A preserve $B|$B is preserved by $A|$B are preserved by $A",
        "$A does not preserve $B|$B is not preserved by $A|$B are not preserved by $A",
        "who preserves $B|who preserve $B|who is $B preserved by|by who is $B preserved|who are $B preserved by|by who are $B preserved",
        "what does $A preserve|what do $A preserve|what is preserved by $A|what are preserved by $A",
        "does $A preserve $B|do $A preserve $B|is $B preserved by $A|are $B preserved by $A"
    },
    {
        "破壊・過去",
        "$A destroyed $B|$B was destroyed by $A|$B were destroyed by $A",
        "$A did not destroy $B|$B was not destroyed by $A|$B were not destroyed by $A",
        "who destroyed $B|who was $B destroyed by|by who was $B destroyed|who were $B destroyed by|by who were $B destroyed",
        "what did $A destroy|what was destroyed by $A|what were destroyed by $A",
        "did $A destroy $B|was $B destroyed by $A|were $B destroyed by $A"
    },
    {
        "破壊・現在",
        "$A destroys $B|$A destroy $B|$B is destroyed by $A|$B are destroyed by $A",
        "$A does not destroy $B|$B is not destroyed by $A|$B are not destroyed by $A",
        "who destroys $B|who destroy $B|who is $B destroyed by|by who is $B destroyed|who are $B destroyed by|by who are $B destroyed",
        "what does $A destroy|what do $A destroy|what is destroyed by $A|what are destroyed by $A",
        "does $A destroy $B|do $A destroy $B|is $B destroyed by $A|are $B destroyed by $A"
    },
    {
        "交換・過去",
        "$A replaced $B|$B was replaced by $A|$B were replaced by $A",
        "$A did not replace $B|$B was not replaced by $A|$B were not replaced by $A",
        "who replaced $B|who was $B replaced by|by who was $B replaced|who were $B replaced by|by who were $B replaced",
        "what did $A replace|what was replaced by $A|what were replaced by $A",
        "did $A replace $B|was $B replaced by $A|were $B replaced by $A"
    },
    {
        "交換・現在",
        "$A replaces $B|$A replace $B|$B is replaced by $A|$B are replaced by $A",
        "$A does not replace $B|$B is not replaced by $A|$B are not replaced by $A",
        "who replaces $B|who replace $B|who is $B replaced by|by who is $B replaced|who are $B replaced by|by who are $B replaced",
        "what does $A replace|what do $A replace|what is replaced by $A|what are replaced by $A",
        "does $A replace $B|do $A replace $B|is $B replaced by $A|are $B replaced by $A"
    },
    {
        "装飾・過去",
        "$A decorated $B|$B was decorated by $A|$B were decorated by $A",
        "$A did not decorate $B|$B was not decorated by $A|$B were not decorated by $A",
        "who decorated $B|who was $B decorated by|by who was $B decorated|who were $B decorated by|by who were $B decorated",
        "what did $A decorate|what was decorated by $A|what were decorated by $A",
        "did $A decorate $B|was $B decorated by $A|were $B decorated by $A"
    },
    {
        "装飾・現在",
        "$A decorates $B|$A decorate $B|$B is decorated by $A|$B are decorated by $A",
        "$A does not decorate $B|$B is not decorated by $A|$B are not decorated by $A",
        "who decorates $B|who decorate $B|who is $B decorated by|by who is $B decorated|who are $B decorated by|by who are $B decorated",
        "what does $A decorate|what do $A decorate|what is decorated by $A|what are decorated by $A",
        "does $A decorate $B|do $A decorate $B|is $B decorated by $A|are $B decorated by $A"
    },
    {
        "材料",
        "$A is made of $B|$A is made from $B|$A consists of $B",
        "$A is not made of $B|$A is not made from $B",
        "what is made of $B|what is made from $B",
        "what is $A made of|what is $A made from|what does $A consist of",
        "is $A made of $B"
    },
    {
        "過去の材料",
        "$A was made of $B|$A was made from $B",
        "",
        "what was made of $B|what was made from $B",
        "what was $A made of|what was $A made from",
        ""
    },
    {
        "用途",
        "$A is used for $B|$A is intended for $B|$A is designed for $B",
        "",
        "what is used for $B|what is intended for $B",
        "what is $A used for|what is $A intended for|what is $A designed for",
        ""
    },
    {
        "収容",
        "$A contains $B|$A holds $B",
        "$A does not contain $B",
        "what contains $B|what holds $B",
        "what does $A contain|what does $A hold",
        "does $A contain $B"
    },
    {
        "構造部分",
        "$A is part of $B|$A forms part of $B",
        "",
        "what is part of $B|what forms part of $B",
        "what is $A part of|what does $A form part of",
        ""
    },
};
HC_TABLE(artifact)
