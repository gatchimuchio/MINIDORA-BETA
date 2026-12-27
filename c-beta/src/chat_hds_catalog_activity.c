/* SPDX-License-Identifier: Apache-2.0 */
#include "chat_hds_catalog.h"
/* Relation forms are capability data, not assertions about actual entities. */
static const HmCatalogRule rules[]={
    {
        "選択・過去",
        "$A chose $B|$B was chosen by $A|$B were chosen by $A",
        "$A did not choose $B|$B was not chosen by $A|$B were not chosen by $A",
        "who chose $B|who was $B chosen by|by who was $B chosen|who were $B chosen by|by who were $B chosen",
        "what did $A choose|what was chosen by $A|what were chosen by $A",
        "did $A choose $B|was $B chosen by $A|were $B chosen by $A"
    },
    {
        "選択・現在",
        "$A chooses $B|$A choose $B|$B is chosen by $A|$B are chosen by $A",
        "$A does not choose $B|$B is not chosen by $A|$B are not chosen by $A",
        "who chooses $B|who choose $B|who is $B chosen by|by who is $B chosen|who are $B chosen by|by who are $B chosen",
        "what does $A choose|what do $A choose|what is chosen by $A|what are chosen by $A",
        "does $A choose $B|do $A choose $B|is $B chosen by $A|are $B chosen by $A"
    },
    {
        "発見物・過去",
        "$A found $B|$B was found by $A|$B were found by $A",
        "$A did not find $B|$B was not found by $A|$B were not found by $A",
        "who found $B|who was $B found by|by who was $B found|who were $B found by|by who were $B found",
        "what did $A find|what was found by $A|what were found by $A",
        "did $A find $B|was $B found by $A|were $B found by $A"
    },
    {
        "発見物・現在",
        "$A finds $B|$A find $B|$B is found by $A|$B are found by $A",
        "$A does not find $B|$B is not found by $A|$B are not found by $A",
        "who finds $B|who find $B|who is $B found by|by who is $B found|who are $B found by|by who are $B found",
        "what does $A find|what do $A find|what is found by $A|what are found by $A",
        "does $A find $B|do $A find $B|is $B found by $A|are $B found by $A"
    },
    {
        "使用・過去",
        "$A used $B|$B was used by $A|$B were used by $A",
        "$A did not use $B|$B was not used by $A|$B were not used by $A",
        "who used $B|who was $B used by|by who was $B used|who were $B used by|by who were $B used",
        "what did $A use|what was used by $A|what were used by $A",
        "did $A use $B|was $B used by $A|were $B used by $A"
    },
    {
        "使用・現在",
        "$A uses $B|$A use $B|$B is used by $A|$B are used by $A",
        "$A does not use $B|$B is not used by $A|$B are not used by $A",
        "who uses $B|who use $B|who is $B used by|by who is $B used|who are $B used by|by who are $B used",
        "what does $A use|what do $A use|what is used by $A|what are used by $A",
        "does $A use $B|do $A use $B|is $B used by $A|are $B used by $A"
    },
    {
        "消費・過去",
        "$A consumed $B|$B was consumed by $A|$B were consumed by $A",
        "$A did not consume $B|$B was not consumed by $A|$B were not consumed by $A",
        "who consumed $B|who was $B consumed by|by who was $B consumed|who were $B consumed by|by who were $B consumed",
        "what did $A consume|what was consumed by $A|what were consumed by $A",
        "did $A consume $B|was $B consumed by $A|were $B consumed by $A"
    },
    {
        "消費・現在",
        "$A consumes $B|$A consume $B|$B is consumed by $A|$B are consumed by $A",
        "$A does not consume $B|$B is not consumed by $A|$B are not consumed by $A",
        "who consumes $B|who consume $B|who is $B consumed by|by who is $B consumed|who are $B consumed by|by who are $B consumed",
        "what does $A consume|what do $A consume|what is consumed by $A|what are consumed by $A",
        "does $A consume $B|do $A consume $B|is $B consumed by $A|are $B consumed by $A"
    },
    {
        "摂食・過去",
        "$A ate $B|$B was eaten by $A|$B were eaten by $A",
        "$A did not eat $B|$B was not eaten by $A|$B were not eaten by $A",
        "who ate $B|who was $B eaten by|by who was $B eaten|who were $B eaten by|by who were $B eaten",
        "what did $A eat|what was eaten by $A|what were eaten by $A",
        "did $A eat $B|was $B eaten by $A|were $B eaten by $A"
    },
    {
        "摂食・現在",
        "$A eats $B|$A eat $B|$B is eaten by $A|$B are eaten by $A",
        "$A does not eat $B|$B is not eaten by $A|$B are not eaten by $A",
        "who eats $B|who eat $B|who is $B eaten by|by who is $B eaten|who are $B eaten by|by who are $B eaten",
        "what does $A eat|what do $A eat|what is eaten by $A|what are eaten by $A",
        "does $A eat $B|do $A eat $B|is $B eaten by $A|are $B eaten by $A"
    },
    {
        "読書・過去",
        "$A read $B|$B was read by $A|$B were read by $A",
        "$A did not read $B|$B was not read by $A|$B were not read by $A",
        "who read $B|who was $B read by|by who was $B read|who were $B read by|by who were $B read",
        "what did $A read|what was read by $A|what were read by $A",
        "did $A read $B|was $B read by $A|were $B read by $A"
    },
    {
        "読書・現在",
        "$A reads $B|$A read $B|$B is read by $A|$B are read by $A",
        "$A does not read $B|$B is not read by $A|$B are not read by $A",
        "who reads $B|who read $B|who is $B read by|by who is $B read|who are $B read by|by who are $B read",
        "what does $A read|what do $A read|what is read by $A|what are read by $A",
        "does $A read $B|do $A read $B|is $B read by $A|are $B read by $A"
    },
    {
        "観察・過去",
        "$A observed $B|$B was observed by $A|$B were observed by $A",
        "$A did not observe $B|$B was not observed by $A|$B were not observed by $A",
        "who observed $B|who was $B observed by|by who was $B observed|who were $B observed by|by who were $B observed",
        "what did $A observe|what was observed by $A|what were observed by $A",
        "did $A observe $B|was $B observed by $A|were $B observed by $A"
    },
    {
        "観察・現在",
        "$A observes $B|$A observe $B|$B is observed by $A|$B are observed by $A",
        "$A does not observe $B|$B is not observed by $A|$B are not observed by $A",
        "who observes $B|who observe $B|who is $B observed by|by who is $B observed|who are $B observed by|by who are $B observed",
        "what does $A observe|what do $A observe|what is observed by $A|what are observed by $A",
        "does $A observe $B|do $A observe $B|is $B observed by $A|are $B observed by $A"
    },
    {
        "視認・過去",
        "$A saw $B|$B was seen by $A|$B were seen by $A",
        "$A did not see $B|$B was not seen by $A|$B were not seen by $A",
        "who saw $B|who was $B seen by|by who was $B seen|who were $B seen by|by who were $B seen",
        "what did $A see|what was seen by $A|what were seen by $A",
        "did $A see $B|was $B seen by $A|were $B seen by $A"
    },
    {
        "視認・現在",
        "$A sees $B|$A see $B|$B is seen by $A|$B are seen by $A",
        "$A does not see $B|$B is not seen by $A|$B are not seen by $A",
        "who sees $B|who see $B|who is $B seen by|by who is $B seen|who are $B seen by|by who are $B seen",
        "what does $A see|what do $A see|what is seen by $A|what are seen by $A",
        "does $A see $B|do $A see $B|is $B seen by $A|are $B seen by $A"
    },
    {
        "聴取・過去",
        "$A heard $B|$B was heard by $A|$B were heard by $A",
        "$A did not hear $B|$B was not heard by $A|$B were not heard by $A",
        "who heard $B|who was $B heard by|by who was $B heard|who were $B heard by|by who were $B heard",
        "what did $A hear|what was heard by $A|what were heard by $A",
        "did $A hear $B|was $B heard by $A|were $B heard by $A"
    },
    {
        "聴取・現在",
        "$A hears $B|$A hear $B|$B is heard by $A|$B are heard by $A",
        "$A does not hear $B|$B is not heard by $A|$B are not heard by $A",
        "who hears $B|who hear $B|who is $B heard by|by who is $B heard|who are $B heard by|by who are $B heard",
        "what does $A hear|what do $A hear|what is heard by $A|what are heard by $A",
        "does $A hear $B|do $A hear $B|is $B heard by $A|are $B heard by $A"
    },
    {
        "収穫・過去",
        "$A harvested $B|$B was harvested by $A|$B were harvested by $A",
        "$A did not harvest $B|$B was not harvested by $A|$B were not harvested by $A",
        "who harvested $B|who was $B harvested by|by who was $B harvested|who were $B harvested by|by who were $B harvested",
        "what did $A harvest|what was harvested by $A|what were harvested by $A",
        "did $A harvest $B|was $B harvested by $A|were $B harvested by $A"
    },
    {
        "収穫・現在",
        "$A harvests $B|$A harvest $B|$B is harvested by $A|$B are harvested by $A",
        "$A does not harvest $B|$B is not harvested by $A|$B are not harvested by $A",
        "who harvests $B|who harvest $B|who is $B harvested by|by who is $B harvested|who are $B harvested by|by who are $B harvested",
        "what does $A harvest|what do $A harvest|what is harvested by $A|what are harvested by $A",
        "does $A harvest $B|do $A harvest $B|is $B harvested by $A|are $B harvested by $A"
    },
    {
        "開始・過去",
        "$A started $B|$B was started by $A|$B were started by $A",
        "$A did not start $B|$B was not started by $A|$B were not started by $A",
        "who started $B|who was $B started by|by who was $B started|who were $B started by|by who were $B started",
        "what did $A start|what was started by $A|what were started by $A",
        "did $A start $B|was $B started by $A|were $B started by $A"
    },
    {
        "開始・現在",
        "$A starts $B|$A start $B|$B is started by $A|$B are started by $A",
        "$A does not start $B|$B is not started by $A|$B are not started by $A",
        "who starts $B|who start $B|who is $B started by|by who is $B started|who are $B started by|by who are $B started",
        "what does $A start|what do $A start|what is started by $A|what are started by $A",
        "does $A start $B|do $A start $B|is $B started by $A|are $B started by $A"
    },
    {
        "終了・過去",
        "$A finished $B|$B was finished by $A|$B were finished by $A",
        "$A did not finish $B|$B was not finished by $A|$B were not finished by $A",
        "who finished $B|who was $B finished by|by who was $B finished|who were $B finished by|by who were $B finished",
        "what did $A finish|what was finished by $A|what were finished by $A",
        "did $A finish $B|was $B finished by $A|were $B finished by $A"
    },
    {
        "終了・現在",
        "$A finishes $B|$A finish $B|$B is finished by $A|$B are finished by $A",
        "$A does not finish $B|$B is not finished by $A|$B are not finished by $A",
        "who finishes $B|who finish $B|who is $B finished by|by who is $B finished|who are $B finished by|by who are $B finished",
        "what does $A finish|what do $A finish|what is finished by $A|what are finished by $A",
        "does $A finish $B|do $A finish $B|is $B finished by $A|are $B finished by $A"
    },
    {
        "試行・過去",
        "$A attempted $B|$B was attempted by $A|$B were attempted by $A",
        "$A did not attempt $B|$B was not attempted by $A|$B were not attempted by $A",
        "who attempted $B|who was $B attempted by|by who was $B attempted|who were $B attempted by|by who were $B attempted",
        "what did $A attempt|what was attempted by $A|what were attempted by $A",
        "did $A attempt $B|was $B attempted by $A|were $B attempted by $A"
    },
    {
        "試行・現在",
        "$A attempts $B|$A attempt $B|$B is attempted by $A|$B are attempted by $A",
        "$A does not attempt $B|$B is not attempted by $A|$B are not attempted by $A",
        "who attempts $B|who attempt $B|who is $B attempted by|by who is $B attempted|who are $B attempted by|by who are $B attempted",
        "what does $A attempt|what do $A attempt|what is attempted by $A|what are attempted by $A",
        "does $A attempt $B|do $A attempt $B|is $B attempted by $A|are $B attempted by $A"
    },
    {
        "回避・過去",
        "$A avoided $B|$B was avoided by $A|$B were avoided by $A",
        "$A did not avoid $B|$B was not avoided by $A|$B were not avoided by $A",
        "who avoided $B|who was $B avoided by|by who was $B avoided|who were $B avoided by|by who were $B avoided",
        "what did $A avoid|what was avoided by $A|what were avoided by $A",
        "did $A avoid $B|was $B avoided by $A|were $B avoided by $A"
    },
    {
        "回避・現在",
        "$A avoids $B|$A avoid $B|$B is avoided by $A|$B are avoided by $A",
        "$A does not avoid $B|$B is not avoided by $A|$B are not avoided by $A",
        "who avoids $B|who avoid $B|who is $B avoided by|by who is $B avoided|who are $B avoided by|by who are $B avoided",
        "what does $A avoid|what do $A avoid|what is avoided by $A|what are avoided by $A",
        "does $A avoid $B|do $A avoid $B|is $B avoided by $A|are $B avoided by $A"
    },
    {
        "受容・過去",
        "$A accepted $B|$B was accepted by $A|$B were accepted by $A",
        "$A did not accept $B|$B was not accepted by $A|$B were not accepted by $A",
        "who accepted $B|who was $B accepted by|by who was $B accepted|who were $B accepted by|by who were $B accepted",
        "what did $A accept|what was accepted by $A|what were accepted by $A",
        "did $A accept $B|was $B accepted by $A|were $B accepted by $A"
    },
    {
        "受容・現在",
        "$A accepts $B|$A accept $B|$B is accepted by $A|$B are accepted by $A",
        "$A does not accept $B|$B is not accepted by $A|$B are not accepted by $A",
        "who accepts $B|who accept $B|who is $B accepted by|by who is $B accepted|who are $B accepted by|by who are $B accepted",
        "what does $A accept|what do $A accept|what is accepted by $A|what are accepted by $A",
        "does $A accept $B|do $A accept $B|is $B accepted by $A|are $B accepted by $A"
    },
    {
        "拒否・過去",
        "$A rejected $B|$B was rejected by $A|$B were rejected by $A",
        "$A did not reject $B|$B was not rejected by $A|$B were not rejected by $A",
        "who rejected $B|who was $B rejected by|by who was $B rejected|who were $B rejected by|by who were $B rejected",
        "what did $A reject|what was rejected by $A|what were rejected by $A",
        "did $A reject $B|was $B rejected by $A|were $B rejected by $A"
    },
    {
        "拒否・現在",
        "$A rejects $B|$A reject $B|$B is rejected by $A|$B are rejected by $A",
        "$A does not reject $B|$B is not rejected by $A|$B are not rejected by $A",
        "who rejects $B|who reject $B|who is $B rejected by|by who is $B rejected|who are $B rejected by|by who are $B rejected",
        "what does $A reject|what do $A reject|what is rejected by $A|what are rejected by $A",
        "does $A reject $B|do $A reject $B|is $B rejected by $A|are $B rejected by $A"
    },
    {
        "探索・過去",
        "$A explored $B|$B was explored by $A|$B were explored by $A",
        "$A did not explore $B|$B was not explored by $A|$B were not explored by $A",
        "who explored $B|who was $B explored by|by who was $B explored|who were $B explored by|by who were $B explored",
        "what did $A explore|what was explored by $A|what were explored by $A",
        "did $A explore $B|was $B explored by $A|were $B explored by $A"
    },
    {
        "探索・現在",
        "$A explores $B|$A explore $B|$B is explored by $A|$B are explored by $A",
        "$A does not explore $B|$B is not explored by $A|$B are not explored by $A",
        "who explores $B|who explore $B|who is $B explored by|by who is $B explored|who are $B explored by|by who are $B explored",
        "what does $A explore|what do $A explore|what is explored by $A|what are explored by $A",
        "does $A explore $B|do $A explore $B|is $B explored by $A|are $B explored by $A"
    },
    {
        "計測・過去",
        "$A measured $B|$B was measured by $A|$B were measured by $A",
        "$A did not measure $B|$B was not measured by $A|$B were not measured by $A",
        "who measured $B|who was $B measured by|by who was $B measured|who were $B measured by|by who were $B measured",
        "what did $A measure|what was measured by $A|what were measured by $A",
        "did $A measure $B|was $B measured by $A|were $B measured by $A"
    },
    {
        "計測・現在",
        "$A measures $B|$A measure $B|$B is measured by $A|$B are measured by $A",
        "$A does not measure $B|$B is not measured by $A|$B are not measured by $A",
        "who measures $B|who measure $B|who is $B measured by|by who is $B measured|who are $B measured by|by who are $B measured",
        "what does $A measure|what do $A measure|what is measured by $A|what are measured by $A",
        "does $A measure $B|do $A measure $B|is $B measured by $A|are $B measured by $A"
    },
    {
        "検査・過去",
        "$A inspected $B|$B was inspected by $A|$B were inspected by $A",
        "$A did not inspect $B|$B was not inspected by $A|$B were not inspected by $A",
        "who inspected $B|who was $B inspected by|by who was $B inspected|who were $B inspected by|by who were $B inspected",
        "what did $A inspect|what was inspected by $A|what were inspected by $A",
        "did $A inspect $B|was $B inspected by $A|were $B inspected by $A"
    },
    {
        "検査・現在",
        "$A inspects $B|$A inspect $B|$B is inspected by $A|$B are inspected by $A",
        "$A does not inspect $B|$B is not inspected by $A|$B are not inspected by $A",
        "who inspects $B|who inspect $B|who is $B inspected by|by who is $B inspected|who are $B inspected by|by who are $B inspected",
        "what does $A inspect|what do $A inspect|what is inspected by $A|what are inspected by $A",
        "does $A inspect $B|do $A inspect $B|is $B inspected by $A|are $B inspected by $A"
    },
    {
        "比較・過去",
        "$A compared $B|$B was compared by $A|$B were compared by $A",
        "$A did not compare $B|$B was not compared by $A|$B were not compared by $A",
        "who compared $B|who was $B compared by|by who was $B compared|who were $B compared by|by who were $B compared",
        "what did $A compare|what was compared by $A|what were compared by $A",
        "did $A compare $B|was $B compared by $A|were $B compared by $A"
    },
    {
        "比較・現在",
        "$A compares $B|$A compare $B|$B is compared by $A|$B are compared by $A",
        "$A does not compare $B|$B is not compared by $A|$B are not compared by $A",
        "who compares $B|who compare $B|who is $B compared by|by who is $B compared|who are $B compared by|by who are $B compared",
        "what does $A compare|what do $A compare|what is compared by $A|what are compared by $A",
        "does $A compare $B|do $A compare $B|is $B compared by $A|are $B compared by $A"
    },
    {
        "切断・過去",
        "$A cut $B|$B was cut by $A|$B were cut by $A",
        "$A did not cut $B|$B was not cut by $A|$B were not cut by $A",
        "who cut $B|who was $B cut by|by who was $B cut|who were $B cut by|by who were $B cut",
        "what did $A cut|what was cut by $A|what were cut by $A",
        "did $A cut $B|was $B cut by $A|were $B cut by $A"
    },
    {
        "切断・現在",
        "$A cuts $B|$A cut $B|$B is cut by $A|$B are cut by $A",
        "$A does not cut $B|$B is not cut by $A|$B are not cut by $A",
        "who cuts $B|who cut $B|who is $B cut by|by who is $B cut|who are $B cut by|by who are $B cut",
        "what does $A cut|what do $A cut|what is cut by $A|what are cut by $A",
        "does $A cut $B|do $A cut $B|is $B cut by $A|are $B cut by $A"
    },
    {
        "開封・過去",
        "$A opened $B|$B was opened by $A|$B were opened by $A",
        "$A did not open $B|$B was not opened by $A|$B were not opened by $A",
        "who opened $B|who was $B opened by|by who was $B opened|who were $B opened by|by who were $B opened",
        "what did $A open|what was opened by $A|what were opened by $A",
        "did $A open $B|was $B opened by $A|were $B opened by $A"
    },
    {
        "開封・現在",
        "$A opens $B|$A open $B|$B is opened by $A|$B are opened by $A",
        "$A does not open $B|$B is not opened by $A|$B are not opened by $A",
        "who opens $B|who open $B|who is $B opened by|by who is $B opened|who are $B opened by|by who are $B opened",
        "what does $A open|what do $A open|what is opened by $A|what are opened by $A",
        "does $A open $B|do $A open $B|is $B opened by $A|are $B opened by $A"
    },
    {
        "閉鎖・過去",
        "$A closed $B|$B was closed by $A|$B were closed by $A",
        "$A did not close $B|$B was not closed by $A|$B were not closed by $A",
        "who closed $B|who was $B closed by|by who was $B closed|who were $B closed by|by who were $B closed",
        "what did $A close|what was closed by $A|what were closed by $A",
        "did $A close $B|was $B closed by $A|were $B closed by $A"
    },
    {
        "閉鎖・現在",
        "$A closes $B|$A close $B|$B is closed by $A|$B are closed by $A",
        "$A does not close $B|$B is not closed by $A|$B are not closed by $A",
        "who closes $B|who close $B|who is $B closed by|by who is $B closed|who are $B closed by|by who are $B closed",
        "what does $A close|what do $A close|what is closed by $A|what are closed by $A",
        "does $A close $B|do $A close $B|is $B closed by $A|are $B closed by $A"
    },
    {
        "発見調査・過去",
        "$A investigated $B|$B was investigated by $A|$B were investigated by $A",
        "$A did not investigate $B|$B was not investigated by $A|$B were not investigated by $A",
        "who investigated $B|who was $B investigated by|by who was $B investigated|who were $B investigated by|by who were $B investigated",
        "what did $A investigate|what was investigated by $A|what were investigated by $A",
        "did $A investigate $B|was $B investigated by $A|were $B investigated by $A"
    },
    {
        "発見調査・現在",
        "$A investigates $B|$A investigate $B|$B is investigated by $A|$B are investigated by $A",
        "$A does not investigate $B|$B is not investigated by $A|$B are not investigated by $A",
        "who investigates $B|who investigate $B|who is $B investigated by|by who is $B investigated|who are $B investigated by|by who are $B investigated",
        "what does $A investigate|what do $A investigate|what is investigated by $A|what are investigated by $A",
        "does $A investigate $B|do $A investigate $B|is $B investigated by $A|are $B investigated by $A"
    },
};
HC_TABLE(activity)
