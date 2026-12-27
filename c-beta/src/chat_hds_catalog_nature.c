/* SPDX-License-Identifier: Apache-2.0 */
#include "chat_hds_catalog.h"
/* Relation forms are capability data, not assertions about actual entities. */
static const HmCatalogRule rules[]={
    {
        "生成・過去",
        "$A produced $B|$B was produced by $A|$B were produced by $A",
        "$A did not produce $B|$B was not produced by $A|$B were not produced by $A",
        "what produced $B|what was $B produced by|by what was $B produced|what were $B produced by|by what were $B produced",
        "what did $A produce|what was produced by $A|what were produced by $A",
        "did $A produce $B|was $B produced by $A|were $B produced by $A"
    },
    {
        "生成・現在",
        "$A produces $B|$A produce $B|$B is produced by $A|$B are produced by $A",
        "$A does not produce $B|$B is not produced by $A|$B are not produced by $A",
        "what produces $B|what produce $B|what is $B produced by|by what is $B produced|what are $B produced by|by what are $B produced",
        "what does $A produce|what do $A produce|what is produced by $A|what are produced by $A",
        "does $A produce $B|do $A produce $B|is $B produced by $A|are $B produced by $A"
    },
    {
        "吸収・過去",
        "$A absorbed $B|$B was absorbed by $A|$B were absorbed by $A",
        "$A did not absorb $B|$B was not absorbed by $A|$B were not absorbed by $A",
        "what absorbed $B|what was $B absorbed by|by what was $B absorbed|what were $B absorbed by|by what were $B absorbed",
        "what did $A absorb|what was absorbed by $A|what were absorbed by $A",
        "did $A absorb $B|was $B absorbed by $A|were $B absorbed by $A"
    },
    {
        "吸収・現在",
        "$A absorbs $B|$A absorb $B|$B is absorbed by $A|$B are absorbed by $A",
        "$A does not absorb $B|$B is not absorbed by $A|$B are not absorbed by $A",
        "what absorbs $B|what absorb $B|what is $B absorbed by|by what is $B absorbed|what are $B absorbed by|by what are $B absorbed",
        "what does $A absorb|what do $A absorb|what is absorbed by $A|what are absorbed by $A",
        "does $A absorb $B|do $A absorb $B|is $B absorbed by $A|are $B absorbed by $A"
    },
    {
        "放出・過去",
        "$A released $B|$B was released by $A|$B were released by $A",
        "$A did not release $B|$B was not released by $A|$B were not released by $A",
        "what released $B|what was $B released by|by what was $B released|what were $B released by|by what were $B released",
        "what did $A release|what was released by $A|what were released by $A",
        "did $A release $B|was $B released by $A|were $B released by $A"
    },
    {
        "放出・現在",
        "$A releases $B|$A release $B|$B is released by $A|$B are released by $A",
        "$A does not release $B|$B is not released by $A|$B are not released by $A",
        "what releases $B|what release $B|what is $B released by|by what is $B released|what are $B released by|by what are $B released",
        "what does $A release|what do $A release|what is released by $A|what are released by $A",
        "does $A release $B|do $A release $B|is $B released by $A|are $B released by $A"
    },
    {
        "伝達・過去",
        "$A transmitted $B|$B was transmitted by $A|$B were transmitted by $A",
        "$A did not transmit $B|$B was not transmitted by $A|$B were not transmitted by $A",
        "what transmitted $B|what was $B transmitted by|by what was $B transmitted|what were $B transmitted by|by what were $B transmitted",
        "what did $A transmit|what was transmitted by $A|what were transmitted by $A",
        "did $A transmit $B|was $B transmitted by $A|were $B transmitted by $A"
    },
    {
        "伝達・現在",
        "$A transmits $B|$A transmit $B|$B is transmitted by $A|$B are transmitted by $A",
        "$A does not transmit $B|$B is not transmitted by $A|$B are not transmitted by $A",
        "what transmits $B|what transmit $B|what is $B transmitted by|by what is $B transmitted|what are $B transmitted by|by what are $B transmitted",
        "what does $A transmit|what do $A transmit|what is transmitted by $A|what are transmitted by $A",
        "does $A transmit $B|do $A transmit $B|is $B transmitted by $A|are $B transmitted by $A"
    },
    {
        "反射・過去",
        "$A reflected $B|$B was reflected by $A|$B were reflected by $A",
        "$A did not reflect $B|$B was not reflected by $A|$B were not reflected by $A",
        "what reflected $B|what was $B reflected by|by what was $B reflected|what were $B reflected by|by what were $B reflected",
        "what did $A reflect|what was reflected by $A|what were reflected by $A",
        "did $A reflect $B|was $B reflected by $A|were $B reflected by $A"
    },
    {
        "反射・現在",
        "$A reflects $B|$A reflect $B|$B is reflected by $A|$B are reflected by $A",
        "$A does not reflect $B|$B is not reflected by $A|$B are not reflected by $A",
        "what reflects $B|what reflect $B|what is $B reflected by|by what is $B reflected|what are $B reflected by|by what are $B reflected",
        "what does $A reflect|what do $A reflect|what is reflected by $A|what are reflected by $A",
        "does $A reflect $B|do $A reflect $B|is $B reflected by $A|are $B reflected by $A"
    },
    {
        "反応誘発・過去",
        "$A triggered $B|$B was triggered by $A|$B were triggered by $A",
        "$A did not trigger $B|$B was not triggered by $A|$B were not triggered by $A",
        "what triggered $B|what was $B triggered by|by what was $B triggered|what were $B triggered by|by what were $B triggered",
        "what did $A trigger|what was triggered by $A|what were triggered by $A",
        "did $A trigger $B|was $B triggered by $A|were $B triggered by $A"
    },
    {
        "反応誘発・現在",
        "$A triggers $B|$A trigger $B|$B is triggered by $A|$B are triggered by $A",
        "$A does not trigger $B|$B is not triggered by $A|$B are not triggered by $A",
        "what triggers $B|what trigger $B|what is $B triggered by|by what is $B triggered|what are $B triggered by|by what are $B triggered",
        "what does $A trigger|what do $A trigger|what is triggered by $A|what are triggered by $A",
        "does $A trigger $B|do $A trigger $B|is $B triggered by $A|are $B triggered by $A"
    },
    {
        "形成・過去",
        "$A formed $B|$B was formed by $A|$B were formed by $A",
        "$A did not form $B|$B was not formed by $A|$B were not formed by $A",
        "what formed $B|what was $B formed by|by what was $B formed|what were $B formed by|by what were $B formed",
        "what did $A form|what was formed by $A|what were formed by $A",
        "did $A form $B|was $B formed by $A|were $B formed by $A"
    },
    {
        "形成・現在",
        "$A forms $B|$A form $B|$B is formed by $A|$B are formed by $A",
        "$A does not form $B|$B is not formed by $A|$B are not formed by $A",
        "what forms $B|what form $B|what is $B formed by|by what is $B formed|what are $B formed by|by what are $B formed",
        "what does $A form|what do $A form|what is formed by $A|what are formed by $A",
        "does $A form $B|do $A form $B|is $B formed by $A|are $B formed by $A"
    },
    {
        "溶解・過去",
        "$A dissolved $B|$B was dissolved by $A|$B were dissolved by $A",
        "$A did not dissolve $B|$B was not dissolved by $A|$B were not dissolved by $A",
        "what dissolved $B|what was $B dissolved by|by what was $B dissolved|what were $B dissolved by|by what were $B dissolved",
        "what did $A dissolve|what was dissolved by $A|what were dissolved by $A",
        "did $A dissolve $B|was $B dissolved by $A|were $B dissolved by $A"
    },
    {
        "溶解・現在",
        "$A dissolves $B|$A dissolve $B|$B is dissolved by $A|$B are dissolved by $A",
        "$A does not dissolve $B|$B is not dissolved by $A|$B are not dissolved by $A",
        "what dissolves $B|what dissolve $B|what is $B dissolved by|by what is $B dissolved|what are $B dissolved by|by what are $B dissolved",
        "what does $A dissolve|what do $A dissolve|what is dissolved by $A|what are dissolved by $A",
        "does $A dissolve $B|do $A dissolve $B|is $B dissolved by $A|are $B dissolved by $A"
    },
    {
        "分解・過去",
        "$A decomposed $B|$B was decomposed by $A|$B were decomposed by $A",
        "$A did not decompose $B|$B was not decomposed by $A|$B were not decomposed by $A",
        "what decomposed $B|what was $B decomposed by|by what was $B decomposed|what were $B decomposed by|by what were $B decomposed",
        "what did $A decompose|what was decomposed by $A|what were decomposed by $A",
        "did $A decompose $B|was $B decomposed by $A|were $B decomposed by $A"
    },
    {
        "分解・現在",
        "$A decomposes $B|$A decompose $B|$B is decomposed by $A|$B are decomposed by $A",
        "$A does not decompose $B|$B is not decomposed by $A|$B are not decomposed by $A",
        "what decomposes $B|what decompose $B|what is $B decomposed by|by what is $B decomposed|what are $B decomposed by|by what are $B decomposed",
        "what does $A decompose|what do $A decompose|what is decomposed by $A|what are decomposed by $A",
        "does $A decompose $B|do $A decompose $B|is $B decomposed by $A|are $B decomposed by $A"
    },
    {
        "冷却・過去",
        "$A cooled $B|$B was cooled by $A|$B were cooled by $A",
        "$A did not cool $B|$B was not cooled by $A|$B were not cooled by $A",
        "what cooled $B|what was $B cooled by|by what was $B cooled|what were $B cooled by|by what were $B cooled",
        "what did $A cool|what was cooled by $A|what were cooled by $A",
        "did $A cool $B|was $B cooled by $A|were $B cooled by $A"
    },
    {
        "冷却・現在",
        "$A cools $B|$A cool $B|$B is cooled by $A|$B are cooled by $A",
        "$A does not cool $B|$B is not cooled by $A|$B are not cooled by $A",
        "what cools $B|what cool $B|what is $B cooled by|by what is $B cooled|what are $B cooled by|by what are $B cooled",
        "what does $A cool|what do $A cool|what is cooled by $A|what are cooled by $A",
        "does $A cool $B|do $A cool $B|is $B cooled by $A|are $B cooled by $A"
    },
    {
        "加熱・過去",
        "$A heated $B|$B was heated by $A|$B were heated by $A",
        "$A did not heat $B|$B was not heated by $A|$B were not heated by $A",
        "what heated $B|what was $B heated by|by what was $B heated|what were $B heated by|by what were $B heated",
        "what did $A heat|what was heated by $A|what were heated by $A",
        "did $A heat $B|was $B heated by $A|were $B heated by $A"
    },
    {
        "加熱・現在",
        "$A heats $B|$A heat $B|$B is heated by $A|$B are heated by $A",
        "$A does not heat $B|$B is not heated by $A|$B are not heated by $A",
        "what heats $B|what heat $B|what is $B heated by|by what is $B heated|what are $B heated by|by what are $B heated",
        "what does $A heat|what do $A heat|what is heated by $A|what are heated by $A",
        "does $A heat $B|do $A heat $B|is $B heated by $A|are $B heated by $A"
    },
    {
        "遮断・過去",
        "$A blocked $B|$B was blocked by $A|$B were blocked by $A",
        "$A did not block $B|$B was not blocked by $A|$B were not blocked by $A",
        "what blocked $B|what was $B blocked by|by what was $B blocked|what were $B blocked by|by what were $B blocked",
        "what did $A block|what was blocked by $A|what were blocked by $A",
        "did $A block $B|was $B blocked by $A|were $B blocked by $A"
    },
    {
        "遮断・現在",
        "$A blocks $B|$A block $B|$B is blocked by $A|$B are blocked by $A",
        "$A does not block $B|$B is not blocked by $A|$B are not blocked by $A",
        "what blocks $B|what block $B|what is $B blocked by|by what is $B blocked|what are $B blocked by|by what are $B blocked",
        "what does $A block|what do $A block|what is blocked by $A|what are blocked by $A",
        "does $A block $B|do $A block $B|is $B blocked by $A|are $B blocked by $A"
    },
    {
        "誘引・過去",
        "$A attracted $B|$B was attracted by $A|$B were attracted by $A",
        "$A did not attract $B|$B was not attracted by $A|$B were not attracted by $A",
        "what attracted $B|what was $B attracted by|by what was $B attracted|what were $B attracted by|by what were $B attracted",
        "what did $A attract|what was attracted by $A|what were attracted by $A",
        "did $A attract $B|was $B attracted by $A|were $B attracted by $A"
    },
    {
        "誘引・現在",
        "$A attracts $B|$A attract $B|$B is attracted by $A|$B are attracted by $A",
        "$A does not attract $B|$B is not attracted by $A|$B are not attracted by $A",
        "what attracts $B|what attract $B|what is $B attracted by|by what is $B attracted|what are $B attracted by|by what are $B attracted",
        "what does $A attract|what do $A attract|what is attracted by $A|what are attracted by $A",
        "does $A attract $B|do $A attract $B|is $B attracted by $A|are $B attracted by $A"
    },
    {
        "排除・過去",
        "$A repelled $B|$B was repelled by $A|$B were repelled by $A",
        "$A did not repel $B|$B was not repelled by $A|$B were not repelled by $A",
        "what repelled $B|what was $B repelled by|by what was $B repelled|what were $B repelled by|by what were $B repelled",
        "what did $A repel|what was repelled by $A|what were repelled by $A",
        "did $A repel $B|was $B repelled by $A|were $B repelled by $A"
    },
    {
        "排除・現在",
        "$A repels $B|$A repel $B|$B is repelled by $A|$B are repelled by $A",
        "$A does not repel $B|$B is not repelled by $A|$B are not repelled by $A",
        "what repels $B|what repel $B|what is $B repelled by|by what is $B repelled|what are $B repelled by|by what are $B repelled",
        "what does $A repel|what do $A repel|what is repelled by $A|what are repelled by $A",
        "does $A repel $B|do $A repel $B|is $B repelled by $A|are $B repelled by $A"
    },
    {
        "変換・過去",
        "$A converted $B|$B was converted by $A|$B were converted by $A",
        "$A did not convert $B|$B was not converted by $A|$B were not converted by $A",
        "what converted $B|what was $B converted by|by what was $B converted|what were $B converted by|by what were $B converted",
        "what did $A convert|what was converted by $A|what were converted by $A",
        "did $A convert $B|was $B converted by $A|were $B converted by $A"
    },
    {
        "変換・現在",
        "$A converts $B|$A convert $B|$B is converted by $A|$B are converted by $A",
        "$A does not convert $B|$B is not converted by $A|$B are not converted by $A",
        "what converts $B|what convert $B|what is $B converted by|by what is $B converted|what are $B converted by|by what are $B converted",
        "what does $A convert|what do $A convert|what is converted by $A|what are converted by $A",
        "does $A convert $B|do $A convert $B|is $B converted by $A|are $B converted by $A"
    },
    {
        "検出・過去",
        "$A detected $B|$B was detected by $A|$B were detected by $A",
        "$A did not detect $B|$B was not detected by $A|$B were not detected by $A",
        "what detected $B|what was $B detected by|by what was $B detected|what were $B detected by|by what were $B detected",
        "what did $A detect|what was detected by $A|what were detected by $A",
        "did $A detect $B|was $B detected by $A|were $B detected by $A"
    },
    {
        "検出・現在",
        "$A detects $B|$A detect $B|$B is detected by $A|$B are detected by $A",
        "$A does not detect $B|$B is not detected by $A|$B are not detected by $A",
        "what detects $B|what detect $B|what is $B detected by|by what is $B detected|what are $B detected by|by what are $B detected",
        "what does $A detect|what do $A detect|what is detected by $A|what are detected by $A",
        "does $A detect $B|do $A detect $B|is $B detected by $A|are $B detected by $A"
    },
    {
        "生息地",
        "$A lives in $B|$A inhabits $B|$A is found in $B",
        "",
        "what lives in $B|what inhabits $B|what is found in $B",
        "where does $A live|where does $A occur|where is $A found",
        ""
    },
    {
        "食性",
        "$A feeds on $B|$A eats $B",
        "",
        "what feeds on $B|what eats $B",
        "what does $A feed on|what does $A eat",
        ""
    },
    {
        "軌道",
        "$A orbits $B|$A revolves around $B",
        "",
        "what orbits $B|what revolves around $B",
        "what does $A orbit|what does $A revolve around",
        ""
    },
    {
        "エネルギー源",
        "$A is powered by $B|$A runs on $B",
        "",
        "what is powered by $B|what runs on $B",
        "what powers $A|what does $A run on|what is $A powered by",
        ""
    },
    {
        "変化先",
        "$A turns into $B|$A transforms into $B|$A changes into $B",
        "",
        "what turns into $B|what transforms into $B",
        "what does $A turn into|what does $A transform into|what does $A change into",
        ""
    },
    {
        "発生源",
        "$A originates from $B|$A originates in $B",
        "",
        "what originates from $B|what originates in $B",
        "where does $A originate|where does $A originate from|what does $A originate from",
        ""
    },
};
HC_TABLE(nature)
