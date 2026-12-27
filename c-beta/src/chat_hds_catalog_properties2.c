/* SPDX-License-Identifier: Apache-2.0 */
#include "chat_hds_catalog.h"
/* Relation forms are capability data, not assertions about actual entities. */
static const HmCatalogRule rules[]={
    {
        "指揮官・現在",
        "the commander of $A is $B|$B is the commander of $A|$A's commander is $B|$B is $A's commander",
        "the commander of $A is not $B|$B is not the commander of $A|$A's commander is not $B",
        "what is $B the commander of|what is the thing whose commander is $B",
        "who is the commander of $A|who is $A's commander|who is $A in terms of commander",
        "is the commander of $A $B|is $B the commander of $A|is $A's commander $B"
    },
    {
        "指揮官・過去",
        "the commander of $A was $B|$B was the commander of $A|$A's commander was $B|$B was $A's commander",
        "the commander of $A was not $B|$B was not the commander of $A|$A's commander was not $B",
        "what was $B the commander of|what was the thing whose commander was $B",
        "who was the commander of $A|who was $A's commander|who was $A in terms of commander",
        "was the commander of $A $B|was $B the commander of $A|was $A's commander $B"
    },
    {
        "監督者・現在",
        "the supervisor of $A is $B|$B is the supervisor of $A|$A's supervisor is $B|$B is $A's supervisor",
        "the supervisor of $A is not $B|$B is not the supervisor of $A|$A's supervisor is not $B",
        "what is $B the supervisor of|what is the thing whose supervisor is $B",
        "who is the supervisor of $A|who is $A's supervisor|who is $A in terms of supervisor",
        "is the supervisor of $A $B|is $B the supervisor of $A|is $A's supervisor $B"
    },
    {
        "監督者・過去",
        "the supervisor of $A was $B|$B was the supervisor of $A|$A's supervisor was $B|$B was $A's supervisor",
        "the supervisor of $A was not $B|$B was not the supervisor of $A|$A's supervisor was not $B",
        "what was $B the supervisor of|what was the thing whose supervisor was $B",
        "who was the supervisor of $A|who was $A's supervisor|who was $A in terms of supervisor",
        "was the supervisor of $A $B|was $B the supervisor of $A|was $A's supervisor $B"
    },
    {
        "所有者・現在",
        "the owner of $A is $B|$B is the owner of $A|$A's owner is $B|$B is $A's owner",
        "the owner of $A is not $B|$B is not the owner of $A|$A's owner is not $B",
        "what is $B the owner of|what is the thing whose owner is $B",
        "who is the owner of $A|who is $A's owner|who is $A in terms of owner",
        "is the owner of $A $B|is $B the owner of $A|is $A's owner $B"
    },
    {
        "所有者・過去",
        "the owner of $A was $B|$B was the owner of $A|$A's owner was $B|$B was $A's owner",
        "the owner of $A was not $B|$B was not the owner of $A|$A's owner was not $B",
        "what was $B the owner of|what was the thing whose owner was $B",
        "who was the owner of $A|who was $A's owner|who was $A in terms of owner",
        "was the owner of $A $B|was $B the owner of $A|was $A's owner $B"
    },
    {
        "創設者・現在",
        "the founder of $A is $B|$B is the founder of $A|$A's founder is $B|$B is $A's founder",
        "the founder of $A is not $B|$B is not the founder of $A|$A's founder is not $B",
        "what is $B the founder of|what is the thing whose founder is $B",
        "who is the founder of $A|who is $A's founder|who is $A in terms of founder",
        "is the founder of $A $B|is $B the founder of $A|is $A's founder $B"
    },
    {
        "創設者・過去",
        "the founder of $A was $B|$B was the founder of $A|$A's founder was $B|$B was $A's founder",
        "the founder of $A was not $B|$B was not the founder of $A|$A's founder was not $B",
        "what was $B the founder of|what was the thing whose founder was $B",
        "who was the founder of $A|who was $A's founder|who was $A in terms of founder",
        "was the founder of $A $B|was $B the founder of $A|was $A's founder $B"
    },
    {
        "設計者・現在",
        "the designer of $A is $B|$B is the designer of $A|$A's designer is $B|$B is $A's designer",
        "the designer of $A is not $B|$B is not the designer of $A|$A's designer is not $B",
        "what is $B the designer of|what is the thing whose designer is $B",
        "who is the designer of $A|who is $A's designer|who is $A in terms of designer",
        "is the designer of $A $B|is $B the designer of $A|is $A's designer $B"
    },
    {
        "設計者・過去",
        "the designer of $A was $B|$B was the designer of $A|$A's designer was $B|$B was $A's designer",
        "the designer of $A was not $B|$B was not the designer of $A|$A's designer was not $B",
        "what was $B the designer of|what was the thing whose designer was $B",
        "who was the designer of $A|who was $A's designer|who was $A in terms of designer",
        "was the designer of $A $B|was $B the designer of $A|was $A's designer $B"
    },
    {
        "製造者・現在",
        "the manufacturer of $A is $B|$B is the manufacturer of $A|$A's manufacturer is $B|$B is $A's manufacturer",
        "the manufacturer of $A is not $B|$B is not the manufacturer of $A|$A's manufacturer is not $B",
        "what is $B the manufacturer of|what is the thing whose manufacturer is $B",
        "who is the manufacturer of $A|who is $A's manufacturer|who is $A in terms of manufacturer",
        "is the manufacturer of $A $B|is $B the manufacturer of $A|is $A's manufacturer $B"
    },
    {
        "製造者・過去",
        "the manufacturer of $A was $B|$B was the manufacturer of $A|$A's manufacturer was $B|$B was $A's manufacturer",
        "the manufacturer of $A was not $B|$B was not the manufacturer of $A|$A's manufacturer was not $B",
        "what was $B the manufacturer of|what was the thing whose manufacturer was $B",
        "who was the manufacturer of $A|who was $A's manufacturer|who was $A in terms of manufacturer",
        "was the manufacturer of $A $B|was $B the manufacturer of $A|was $A's manufacturer $B"
    },
    {
        "発明者・現在",
        "the inventor of $A is $B|$B is the inventor of $A|$A's inventor is $B|$B is $A's inventor",
        "the inventor of $A is not $B|$B is not the inventor of $A|$A's inventor is not $B",
        "what is $B the inventor of|what is the thing whose inventor is $B",
        "who is the inventor of $A|who is $A's inventor|who is $A in terms of inventor",
        "is the inventor of $A $B|is $B the inventor of $A|is $A's inventor $B"
    },
    {
        "発明者・過去",
        "the inventor of $A was $B|$B was the inventor of $A|$A's inventor was $B|$B was $A's inventor",
        "the inventor of $A was not $B|$B was not the inventor of $A|$A's inventor was not $B",
        "what was $B the inventor of|what was the thing whose inventor was $B",
        "who was the inventor of $A|who was $A's inventor|who was $A in terms of inventor",
        "was the inventor of $A $B|was $B the inventor of $A|was $A's inventor $B"
    },
    {
        "発見者・現在",
        "the discoverer of $A is $B|$B is the discoverer of $A|$A's discoverer is $B|$B is $A's discoverer",
        "the discoverer of $A is not $B|$B is not the discoverer of $A|$A's discoverer is not $B",
        "what is $B the discoverer of|what is the thing whose discoverer is $B",
        "who is the discoverer of $A|who is $A's discoverer|who is $A in terms of discoverer",
        "is the discoverer of $A $B|is $B the discoverer of $A|is $A's discoverer $B"
    },
    {
        "発見者・過去",
        "the discoverer of $A was $B|$B was the discoverer of $A|$A's discoverer was $B|$B was $A's discoverer",
        "the discoverer of $A was not $B|$B was not the discoverer of $A|$A's discoverer was not $B",
        "what was $B the discoverer of|what was the thing whose discoverer was $B",
        "who was the discoverer of $A|who was $A's discoverer|who was $A in terms of discoverer",
        "was the discoverer of $A $B|was $B the discoverer of $A|was $A's discoverer $B"
    },
    {
        "著者・現在",
        "the author of $A is $B|$B is the author of $A|$A's author is $B|$B is $A's author",
        "the author of $A is not $B|$B is not the author of $A|$A's author is not $B",
        "what is $B the author of|what is the thing whose author is $B",
        "who is the author of $A|who is $A's author|who is $A in terms of author",
        "is the author of $A $B|is $B the author of $A|is $A's author $B"
    },
    {
        "著者・過去",
        "the author of $A was $B|$B was the author of $A|$A's author was $B|$B was $A's author",
        "the author of $A was not $B|$B was not the author of $A|$A's author was not $B",
        "what was $B the author of|what was the thing whose author was $B",
        "who was the author of $A|who was $A's author|who was $A in terms of author",
        "was the author of $A $B|was $B the author of $A|was $A's author $B"
    },
    {
        "作曲者・現在",
        "the composer of $A is $B|$B is the composer of $A|$A's composer is $B|$B is $A's composer",
        "the composer of $A is not $B|$B is not the composer of $A|$A's composer is not $B",
        "what is $B the composer of|what is the thing whose composer is $B",
        "who is the composer of $A|who is $A's composer|who is $A in terms of composer",
        "is the composer of $A $B|is $B the composer of $A|is $A's composer $B"
    },
    {
        "作曲者・過去",
        "the composer of $A was $B|$B was the composer of $A|$A's composer was $B|$B was $A's composer",
        "the composer of $A was not $B|$B was not the composer of $A|$A's composer was not $B",
        "what was $B the composer of|what was the thing whose composer was $B",
        "who was the composer of $A|who was $A's composer|who was $A in terms of composer",
        "was the composer of $A $B|was $B the composer of $A|was $A's composer $B"
    },
    {
        "監督・現在",
        "the director of $A is $B|$B is the director of $A|$A's director is $B|$B is $A's director",
        "the director of $A is not $B|$B is not the director of $A|$A's director is not $B",
        "what is $B the director of|what is the thing whose director is $B",
        "who is the director of $A|who is $A's director|who is $A in terms of director",
        "is the director of $A $B|is $B the director of $A|is $A's director $B"
    },
    {
        "監督・過去",
        "the director of $A was $B|$B was the director of $A|$A's director was $B|$B was $A's director",
        "the director of $A was not $B|$B was not the director of $A|$A's director was not $B",
        "what was $B the director of|what was the thing whose director was $B",
        "who was the director of $A|who was $A's director|who was $A in terms of director",
        "was the director of $A $B|was $B the director of $A|was $A's director $B"
    },
    {
        "編集者・現在",
        "the editor of $A is $B|$B is the editor of $A|$A's editor is $B|$B is $A's editor",
        "the editor of $A is not $B|$B is not the editor of $A|$A's editor is not $B",
        "what is $B the editor of|what is the thing whose editor is $B",
        "who is the editor of $A|who is $A's editor|who is $A in terms of editor",
        "is the editor of $A $B|is $B the editor of $A|is $A's editor $B"
    },
    {
        "編集者・過去",
        "the editor of $A was $B|$B was the editor of $A|$A's editor was $B|$B was $A's editor",
        "the editor of $A was not $B|$B was not the editor of $A|$A's editor was not $B",
        "what was $B the editor of|what was the thing whose editor was $B",
        "who was the editor of $A|who was $A's editor|who was $A in terms of editor",
        "was the editor of $A $B|was $B the editor of $A|was $A's editor $B"
    },
    {
        "出版者・現在",
        "the publisher of $A is $B|$B is the publisher of $A|$A's publisher is $B|$B is $A's publisher",
        "the publisher of $A is not $B|$B is not the publisher of $A|$A's publisher is not $B",
        "what is $B the publisher of|what is the thing whose publisher is $B",
        "who is the publisher of $A|who is $A's publisher|who is $A in terms of publisher",
        "is the publisher of $A $B|is $B the publisher of $A|is $A's publisher $B"
    },
    {
        "出版者・過去",
        "the publisher of $A was $B|$B was the publisher of $A|$A's publisher was $B|$B was $A's publisher",
        "the publisher of $A was not $B|$B was not the publisher of $A|$A's publisher was not $B",
        "what was $B the publisher of|what was the thing whose publisher was $B",
        "who was the publisher of $A|who was $A's publisher|who was $A in terms of publisher",
        "was the publisher of $A $B|was $B the publisher of $A|was $A's publisher $B"
    },
    {
        "翻訳者・現在",
        "the translator of $A is $B|$B is the translator of $A|$A's translator is $B|$B is $A's translator",
        "the translator of $A is not $B|$B is not the translator of $A|$A's translator is not $B",
        "what is $B the translator of|what is the thing whose translator is $B",
        "who is the translator of $A|who is $A's translator|who is $A in terms of translator",
        "is the translator of $A $B|is $B the translator of $A|is $A's translator $B"
    },
    {
        "翻訳者・過去",
        "the translator of $A was $B|$B was the translator of $A|$A's translator was $B|$B was $A's translator",
        "the translator of $A was not $B|$B was not the translator of $A|$A's translator was not $B",
        "what was $B the translator of|what was the thing whose translator was $B",
        "who was the translator of $A|who was $A's translator|who was $A in terms of translator",
        "was the translator of $A $B|was $B the translator of $A|was $A's translator $B"
    },
    {
        "語り手・現在",
        "the narrator of $A is $B|$B is the narrator of $A|$A's narrator is $B|$B is $A's narrator",
        "the narrator of $A is not $B|$B is not the narrator of $A|$A's narrator is not $B",
        "what is $B the narrator of|what is the thing whose narrator is $B",
        "who is the narrator of $A|who is $A's narrator|who is $A in terms of narrator",
        "is the narrator of $A $B|is $B the narrator of $A|is $A's narrator $B"
    },
    {
        "語り手・過去",
        "the narrator of $A was $B|$B was the narrator of $A|$A's narrator was $B|$B was $A's narrator",
        "the narrator of $A was not $B|$B was not the narrator of $A|$A's narrator was not $B",
        "what was $B the narrator of|what was the thing whose narrator was $B",
        "who was the narrator of $A|who was $A's narrator|who was $A in terms of narrator",
        "was the narrator of $A $B|was $B the narrator of $A|was $A's narrator $B"
    },
    {
        "主登場人物・現在",
        "the main character of $A is $B|$B is the main character of $A|$A's main character is $B|$B is $A's main character",
        "the main character of $A is not $B|$B is not the main character of $A|$A's main character is not $B",
        "what is $B the main character of|what is the thing whose main character is $B",
        "who is the main character of $A|who is $A's main character|who is $A in terms of main character",
        "is the main character of $A $B|is $B the main character of $A|is $A's main character $B"
    },
    {
        "主登場人物・過去",
        "the main character of $A was $B|$B was the main character of $A|$A's main character was $B|$B was $A's main character",
        "the main character of $A was not $B|$B was not the main character of $A|$A's main character was not $B",
        "what was $B the main character of|what was the thing whose main character was $B",
        "who was the main character of $A|who was $A's main character|who was $A in terms of main character",
        "was the main character of $A $B|was $B the main character of $A|was $A's main character $B"
    },
    {
        "題名・現在",
        "the title of $A is $B|$B is the title of $A|$A's title is $B|$B is $A's title",
        "the title of $A is not $B|$B is not the title of $A|$A's title is not $B",
        "what is $B the title of|what is the thing whose title is $B",
        "what is the title of $A|what is $A's title|what is $A in terms of title",
        "is the title of $A $B|is $B the title of $A|is $A's title $B"
    },
    {
        "題名・過去",
        "the title of $A was $B|$B was the title of $A|$A's title was $B|$B was $A's title",
        "the title of $A was not $B|$B was not the title of $A|$A's title was not $B",
        "what was $B the title of|what was the thing whose title was $B",
        "what was the title of $A|what was $A's title|what was $A in terms of title",
        "was the title of $A $B|was $B the title of $A|was $A's title $B"
    },
    {
        "主題・現在",
        "the theme of $A is $B|$B is the theme of $A|$A's theme is $B|$B is $A's theme",
        "the theme of $A is not $B|$B is not the theme of $A|$A's theme is not $B",
        "what is $B the theme of|what is the thing whose theme is $B",
        "what is the theme of $A|what is $A's theme|what is $A in terms of theme",
        "is the theme of $A $B|is $B the theme of $A|is $A's theme $B"
    },
    {
        "主題・過去",
        "the theme of $A was $B|$B was the theme of $A|$A's theme was $B|$B was $A's theme",
        "the theme of $A was not $B|$B was not the theme of $A|$A's theme was not $B",
        "what was $B the theme of|what was the thing whose theme was $B",
        "what was the theme of $A|what was $A's theme|what was $A in terms of theme",
        "was the theme of $A $B|was $B the theme of $A|was $A's theme $B"
    },
    {
        "題材・現在",
        "the subject of $A is $B|$B is the subject of $A|$A's subject is $B|$B is $A's subject",
        "the subject of $A is not $B|$B is not the subject of $A|$A's subject is not $B",
        "what is $B the subject of|what is the thing whose subject is $B",
        "what is the subject of $A|what is $A's subject|what is $A in terms of subject",
        "is the subject of $A $B|is $B the subject of $A|is $A's subject $B"
    },
    {
        "題材・過去",
        "the subject of $A was $B|$B was the subject of $A|$A's subject was $B|$B was $A's subject",
        "the subject of $A was not $B|$B was not the subject of $A|$A's subject was not $B",
        "what was $B the subject of|what was the thing whose subject was $B",
        "what was the subject of $A|what was $A's subject|what was $A in terms of subject",
        "was the subject of $A $B|was $B the subject of $A|was $A's subject $B"
    },
    {
        "目的・現在",
        "the purpose of $A is $B|$B is the purpose of $A|$A's purpose is $B|$B is $A's purpose",
        "the purpose of $A is not $B|$B is not the purpose of $A|$A's purpose is not $B",
        "what is $B the purpose of|what is the thing whose purpose is $B",
        "what is the purpose of $A|what is $A's purpose|what is $A in terms of purpose",
        "is the purpose of $A $B|is $B the purpose of $A|is $A's purpose $B"
    },
    {
        "目的・過去",
        "the purpose of $A was $B|$B was the purpose of $A|$A's purpose was $B|$B was $A's purpose",
        "the purpose of $A was not $B|$B was not the purpose of $A|$A's purpose was not $B",
        "what was $B the purpose of|what was the thing whose purpose was $B",
        "what was the purpose of $A|what was $A's purpose|what was $A in terms of purpose",
        "was the purpose of $A $B|was $B the purpose of $A|was $A's purpose $B"
    },
    {
        "目標・現在",
        "the goal of $A is $B|$B is the goal of $A|$A's goal is $B|$B is $A's goal",
        "the goal of $A is not $B|$B is not the goal of $A|$A's goal is not $B",
        "what is $B the goal of|what is the thing whose goal is $B",
        "what is the goal of $A|what is $A's goal|what is $A in terms of goal",
        "is the goal of $A $B|is $B the goal of $A|is $A's goal $B"
    },
    {
        "目標・過去",
        "the goal of $A was $B|$B was the goal of $A|$A's goal was $B|$B was $A's goal",
        "the goal of $A was not $B|$B was not the goal of $A|$A's goal was not $B",
        "what was $B the goal of|what was the thing whose goal was $B",
        "what was the goal of $A|what was $A's goal|what was $A in terms of goal",
        "was the goal of $A $B|was $B the goal of $A|was $A's goal $B"
    },
    {
        "動機・現在",
        "the motivation of $A is $B|$B is the motivation of $A|$A's motivation is $B|$B is $A's motivation",
        "the motivation of $A is not $B|$B is not the motivation of $A|$A's motivation is not $B",
        "what is $B the motivation of|what is the thing whose motivation is $B",
        "what is the motivation of $A|what is $A's motivation|what is $A in terms of motivation",
        "is the motivation of $A $B|is $B the motivation of $A|is $A's motivation $B"
    },
    {
        "動機・過去",
        "the motivation of $A was $B|$B was the motivation of $A|$A's motivation was $B|$B was $A's motivation",
        "the motivation of $A was not $B|$B was not the motivation of $A|$A's motivation was not $B",
        "what was $B the motivation of|what was the thing whose motivation was $B",
        "what was the motivation of $A|what was $A's motivation|what was $A in terms of motivation",
        "was the motivation of $A $B|was $B the motivation of $A|was $A's motivation $B"
    },
    {
        "原因・現在",
        "the cause of $A is $B|$B is the cause of $A|$A's cause is $B|$B is $A's cause",
        "the cause of $A is not $B|$B is not the cause of $A|$A's cause is not $B",
        "what is $B the cause of|what is the thing whose cause is $B",
        "what is the cause of $A|what is $A's cause|what is $A in terms of cause",
        "is the cause of $A $B|is $B the cause of $A|is $A's cause $B"
    },
    {
        "原因・過去",
        "the cause of $A was $B|$B was the cause of $A|$A's cause was $B|$B was $A's cause",
        "the cause of $A was not $B|$B was not the cause of $A|$A's cause was not $B",
        "what was $B the cause of|what was the thing whose cause was $B",
        "what was the cause of $A|what was $A's cause|what was $A in terms of cause",
        "was the cause of $A $B|was $B the cause of $A|was $A's cause $B"
    },
    {
        "結果・現在",
        "the result of $A is $B|$B is the result of $A|$A's result is $B|$B is $A's result",
        "the result of $A is not $B|$B is not the result of $A|$A's result is not $B",
        "what is $B the result of|what is the thing whose result is $B",
        "what is the result of $A|what is $A's result|what is $A in terms of result",
        "is the result of $A $B|is $B the result of $A|is $A's result $B"
    },
    {
        "結果・過去",
        "the result of $A was $B|$B was the result of $A|$A's result was $B|$B was $A's result",
        "the result of $A was not $B|$B was not the result of $A|$A's result was not $B",
        "what was $B the result of|what was the thing whose result was $B",
        "what was the result of $A|what was $A's result|what was $A in terms of result",
        "was the result of $A $B|was $B the result of $A|was $A's result $B"
    },
    {
        "効果・現在",
        "the effect of $A is $B|$B is the effect of $A|$A's effect is $B|$B is $A's effect",
        "the effect of $A is not $B|$B is not the effect of $A|$A's effect is not $B",
        "what is $B the effect of|what is the thing whose effect is $B",
        "what is the effect of $A|what is $A's effect|what is $A in terms of effect",
        "is the effect of $A $B|is $B the effect of $A|is $A's effect $B"
    },
    {
        "効果・過去",
        "the effect of $A was $B|$B was the effect of $A|$A's effect was $B|$B was $A's effect",
        "the effect of $A was not $B|$B was not the effect of $A|$A's effect was not $B",
        "what was $B the effect of|what was the thing whose effect was $B",
        "what was the effect of $A|what was $A's effect|what was $A in terms of effect",
        "was the effect of $A $B|was $B the effect of $A|was $A's effect $B"
    },
    {
        "問題・現在",
        "the problem of $A is $B|$B is the problem of $A|$A's problem is $B|$B is $A's problem",
        "the problem of $A is not $B|$B is not the problem of $A|$A's problem is not $B",
        "what is $B the problem of|what is the thing whose problem is $B",
        "what is the problem of $A|what is $A's problem|what is $A in terms of problem",
        "is the problem of $A $B|is $B the problem of $A|is $A's problem $B"
    },
    {
        "問題・過去",
        "the problem of $A was $B|$B was the problem of $A|$A's problem was $B|$B was $A's problem",
        "the problem of $A was not $B|$B was not the problem of $A|$A's problem was not $B",
        "what was $B the problem of|what was the thing whose problem was $B",
        "what was the problem of $A|what was $A's problem|what was $A in terms of problem",
        "was the problem of $A $B|was $B the problem of $A|was $A's problem $B"
    },
};
HC_TABLE(properties2)
