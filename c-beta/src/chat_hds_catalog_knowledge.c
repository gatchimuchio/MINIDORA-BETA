/* SPDX-License-Identifier: Apache-2.0 */
#include "chat_hds_catalog.h"
/* Relation forms are capability data, not assertions about actual entities. */
static const HmCatalogRule rules[]={
    {
        "研究・過去",
        "$A studied $B|$B was studied by $A|$B were studied by $A",
        "$A did not study $B|$B was not studied by $A|$B were not studied by $A",
        "who studied $B|who was $B studied by|by who was $B studied|who were $B studied by|by who were $B studied",
        "what did $A study|what was studied by $A|what were studied by $A",
        "did $A study $B|was $B studied by $A|were $B studied by $A"
    },
    {
        "研究・現在",
        "$A studies $B|$A study $B|$B is studied by $A|$B are studied by $A",
        "$A does not study $B|$B is not studied by $A|$B are not studied by $A",
        "who studies $B|who study $B|who is $B studied by|by who is $B studied|who are $B studied by|by who are $B studied",
        "what does $A study|what do $A study|what is studied by $A|what are studied by $A",
        "does $A study $B|do $A study $B|is $B studied by $A|are $B studied by $A"
    },
    {
        "学習・過去",
        "$A learned $B|$B was learned by $A|$B were learned by $A",
        "$A did not learn $B|$B was not learned by $A|$B were not learned by $A",
        "who learned $B|who was $B learned by|by who was $B learned|who were $B learned by|by who were $B learned",
        "what did $A learn|what was learned by $A|what were learned by $A",
        "did $A learn $B|was $B learned by $A|were $B learned by $A"
    },
    {
        "学習・現在",
        "$A learns $B|$A learn $B|$B is learned by $A|$B are learned by $A",
        "$A does not learn $B|$B is not learned by $A|$B are not learned by $A",
        "who learns $B|who learn $B|who is $B learned by|by who is $B learned|who are $B learned by|by who are $B learned",
        "what does $A learn|what do $A learn|what is learned by $A|what are learned by $A",
        "does $A learn $B|do $A learn $B|is $B learned by $A|are $B learned by $A"
    },
    {
        "観念想起・過去",
        "$A remembered $B|$B was remembered by $A|$B were remembered by $A",
        "$A did not remember $B|$B was not remembered by $A|$B were not remembered by $A",
        "who remembered $B|who was $B remembered by|by who was $B remembered|who were $B remembered by|by who were $B remembered",
        "what did $A remember|what was remembered by $A|what were remembered by $A",
        "did $A remember $B|was $B remembered by $A|were $B remembered by $A"
    },
    {
        "観念想起・現在",
        "$A remembers $B|$A remember $B|$B is remembered by $A|$B are remembered by $A",
        "$A does not remember $B|$B is not remembered by $A|$B are not remembered by $A",
        "who remembers $B|who remember $B|who is $B remembered by|by who is $B remembered|who are $B remembered by|by who are $B remembered",
        "what does $A remember|what do $A remember|what is remembered by $A|what are remembered by $A",
        "does $A remember $B|do $A remember $B|is $B remembered by $A|are $B remembered by $A"
    },
    {
        "忘却・過去",
        "$A forgot $B|$B was forgotten by $A|$B were forgotten by $A",
        "$A did not forget $B|$B was not forgotten by $A|$B were not forgotten by $A",
        "who forgot $B|who was $B forgotten by|by who was $B forgotten|who were $B forgotten by|by who were $B forgotten",
        "what did $A forget|what was forgotten by $A|what were forgotten by $A",
        "did $A forget $B|was $B forgotten by $A|were $B forgotten by $A"
    },
    {
        "忘却・現在",
        "$A forgets $B|$A forget $B|$B is forgotten by $A|$B are forgotten by $A",
        "$A does not forget $B|$B is not forgotten by $A|$B are not forgotten by $A",
        "who forgets $B|who forget $B|who is $B forgotten by|by who is $B forgotten|who are $B forgotten by|by who are $B forgotten",
        "what does $A forget|what do $A forget|what is forgotten by $A|what are forgotten by $A",
        "does $A forget $B|do $A forget $B|is $B forgotten by $A|are $B forgotten by $A"
    },
    {
        "理解・過去",
        "$A understood $B|$B was understood by $A|$B were understood by $A",
        "$A did not understand $B|$B was not understood by $A|$B were not understood by $A",
        "who understood $B|who was $B understood by|by who was $B understood|who were $B understood by|by who were $B understood",
        "what did $A understand|what was understood by $A|what were understood by $A",
        "did $A understand $B|was $B understood by $A|were $B understood by $A"
    },
    {
        "理解・現在",
        "$A understands $B|$A understand $B|$B is understood by $A|$B are understood by $A",
        "$A does not understand $B|$B is not understood by $A|$B are not understood by $A",
        "who understands $B|who understand $B|who is $B understood by|by who is $B understood|who are $B understood by|by who are $B understood",
        "what does $A understand|what do $A understand|what is understood by $A|what are understood by $A",
        "does $A understand $B|do $A understand $B|is $B understood by $A|are $B understood by $A"
    },
    {
        "認識・過去",
        "$A recognized $B|$B was recognized by $A|$B were recognized by $A",
        "$A did not recognize $B|$B was not recognized by $A|$B were not recognized by $A",
        "who recognized $B|who was $B recognized by|by who was $B recognized|who were $B recognized by|by who were $B recognized",
        "what did $A recognize|what was recognized by $A|what were recognized by $A",
        "did $A recognize $B|was $B recognized by $A|were $B recognized by $A"
    },
    {
        "認識・現在",
        "$A recognizes $B|$A recognize $B|$B is recognized by $A|$B are recognized by $A",
        "$A does not recognize $B|$B is not recognized by $A|$B are not recognized by $A",
        "who recognizes $B|who recognize $B|who is $B recognized by|by who is $B recognized|who are $B recognized by|by who are $B recognized",
        "what does $A recognize|what do $A recognize|what is recognized by $A|what are recognized by $A",
        "does $A recognize $B|do $A recognize $B|is $B recognized by $A|are $B recognized by $A"
    },
    {
        "記録・過去",
        "$A recorded $B|$B was recorded by $A|$B were recorded by $A",
        "$A did not record $B|$B was not recorded by $A|$B were not recorded by $A",
        "who recorded $B|who was $B recorded by|by who was $B recorded|who were $B recorded by|by who were $B recorded",
        "what did $A record|what was recorded by $A|what were recorded by $A",
        "did $A record $B|was $B recorded by $A|were $B recorded by $A"
    },
    {
        "記録・現在",
        "$A records $B|$A record $B|$B is recorded by $A|$B are recorded by $A",
        "$A does not record $B|$B is not recorded by $A|$B are not recorded by $A",
        "who records $B|who record $B|who is $B recorded by|by who is $B recorded|who are $B recorded by|by who are $B recorded",
        "what does $A record|what do $A record|what is recorded by $A|what are recorded by $A",
        "does $A record $B|do $A record $B|is $B recorded by $A|are $B recorded by $A"
    },
    {
        "分類・過去",
        "$A classified $B|$B was classified by $A|$B were classified by $A",
        "$A did not classify $B|$B was not classified by $A|$B were not classified by $A",
        "who classified $B|who was $B classified by|by who was $B classified|who were $B classified by|by who were $B classified",
        "what did $A classify|what was classified by $A|what were classified by $A",
        "did $A classify $B|was $B classified by $A|were $B classified by $A"
    },
    {
        "分類・現在",
        "$A classifies $B|$A classify $B|$B is classified by $A|$B are classified by $A",
        "$A does not classify $B|$B is not classified by $A|$B are not classified by $A",
        "who classifies $B|who classify $B|who is $B classified by|by who is $B classified|who are $B classified by|by who are $B classified",
        "what does $A classify|what do $A classify|what is classified by $A|what are classified by $A",
        "does $A classify $B|do $A classify $B|is $B classified by $A|are $B classified by $A"
    },
    {
        "実証・過去",
        "$A demonstrated $B|$B was demonstrated by $A|$B were demonstrated by $A",
        "$A did not demonstrate $B|$B was not demonstrated by $A|$B were not demonstrated by $A",
        "who demonstrated $B|who was $B demonstrated by|by who was $B demonstrated|who were $B demonstrated by|by who were $B demonstrated",
        "what did $A demonstrate|what was demonstrated by $A|what were demonstrated by $A",
        "did $A demonstrate $B|was $B demonstrated by $A|were $B demonstrated by $A"
    },
    {
        "実証・現在",
        "$A demonstrates $B|$A demonstrate $B|$B is demonstrated by $A|$B are demonstrated by $A",
        "$A does not demonstrate $B|$B is not demonstrated by $A|$B are not demonstrated by $A",
        "who demonstrates $B|who demonstrate $B|who is $B demonstrated by|by who is $B demonstrated|who are $B demonstrated by|by who are $B demonstrated",
        "what does $A demonstrate|what do $A demonstrate|what is demonstrated by $A|what are demonstrated by $A",
        "does $A demonstrate $B|do $A demonstrate $B|is $B demonstrated by $A|are $B demonstrated by $A"
    },
    {
        "解明・過去",
        "$A solved $B|$B was solved by $A|$B were solved by $A",
        "$A did not solve $B|$B was not solved by $A|$B were not solved by $A",
        "who solved $B|who was $B solved by|by who was $B solved|who were $B solved by|by who were $B solved",
        "what did $A solve|what was solved by $A|what were solved by $A",
        "did $A solve $B|was $B solved by $A|were $B solved by $A"
    },
    {
        "解明・現在",
        "$A solves $B|$A solve $B|$B is solved by $A|$B are solved by $A",
        "$A does not solve $B|$B is not solved by $A|$B are not solved by $A",
        "who solves $B|who solve $B|who is $B solved by|by who is $B solved|who are $B solved by|by who are $B solved",
        "what does $A solve|what do $A solve|what is solved by $A|what are solved by $A",
        "does $A solve $B|do $A solve $B|is $B solved by $A|are $B solved by $A"
    },
    {
        "予測・過去",
        "$A predicted $B|$B was predicted by $A|$B were predicted by $A",
        "$A did not predict $B|$B was not predicted by $A|$B were not predicted by $A",
        "who predicted $B|who was $B predicted by|by who was $B predicted|who were $B predicted by|by who were $B predicted",
        "what did $A predict|what was predicted by $A|what were predicted by $A",
        "did $A predict $B|was $B predicted by $A|were $B predicted by $A"
    },
    {
        "予測・現在",
        "$A predicts $B|$A predict $B|$B is predicted by $A|$B are predicted by $A",
        "$A does not predict $B|$B is not predicted by $A|$B are not predicted by $A",
        "who predicts $B|who predict $B|who is $B predicted by|by who is $B predicted|who are $B predicted by|by who are $B predicted",
        "what does $A predict|what do $A predict|what is predicted by $A|what are predicted by $A",
        "does $A predict $B|do $A predict $B|is $B predicted by $A|are $B predicted by $A"
    },
    {
        "分析・過去",
        "$A analyzed $B|$B was analyzed by $A|$B were analyzed by $A",
        "$A did not analyze $B|$B was not analyzed by $A|$B were not analyzed by $A",
        "who analyzed $B|who was $B analyzed by|by who was $B analyzed|who were $B analyzed by|by who were $B analyzed",
        "what did $A analyze|what was analyzed by $A|what were analyzed by $A",
        "did $A analyze $B|was $B analyzed by $A|were $B analyzed by $A"
    },
    {
        "分析・現在",
        "$A analyzes $B|$A analyze $B|$B is analyzed by $A|$B are analyzed by $A",
        "$A does not analyze $B|$B is not analyzed by $A|$B are not analyzed by $A",
        "who analyzes $B|who analyze $B|who is $B analyzed by|by who is $B analyzed|who are $B analyzed by|by who are $B analyzed",
        "what does $A analyze|what do $A analyze|what is analyzed by $A|what are analyzed by $A",
        "does $A analyze $B|do $A analyze $B|is $B analyzed by $A|are $B analyzed by $A"
    },
    {
        "検証・過去",
        "$A verified $B|$B was verified by $A|$B were verified by $A",
        "$A did not verify $B|$B was not verified by $A|$B were not verified by $A",
        "who verified $B|who was $B verified by|by who was $B verified|who were $B verified by|by who were $B verified",
        "what did $A verify|what was verified by $A|what were verified by $A",
        "did $A verify $B|was $B verified by $A|were $B verified by $A"
    },
    {
        "検証・現在",
        "$A verifies $B|$A verify $B|$B is verified by $A|$B are verified by $A",
        "$A does not verify $B|$B is not verified by $A|$B are not verified by $A",
        "who verifies $B|who verify $B|who is $B verified by|by who is $B verified|who are $B verified by|by who are $B verified",
        "what does $A verify|what do $A verify|what is verified by $A|what are verified by $A",
        "does $A verify $B|do $A verify $B|is $B verified by $A|are $B verified by $A"
    },
    {
        "観測記録・過去",
        "$A documented $B|$B was documented by $A|$B were documented by $A",
        "$A did not document $B|$B was not documented by $A|$B were not documented by $A",
        "who documented $B|who was $B documented by|by who was $B documented|who were $B documented by|by who were $B documented",
        "what did $A document|what was documented by $A|what were documented by $A",
        "did $A document $B|was $B documented by $A|were $B documented by $A"
    },
    {
        "観測記録・現在",
        "$A documents $B|$A document $B|$B is documented by $A|$B are documented by $A",
        "$A does not document $B|$B is not documented by $A|$B are not documented by $A",
        "who documents $B|who document $B|who is $B documented by|by who is $B documented|who are $B documented by|by who are $B documented",
        "what does $A document|what do $A document|what is documented by $A|what are documented by $A",
        "does $A document $B|do $A document $B|is $B documented by $A|are $B documented by $A"
    },
    {
        "研究主題",
        "$A focuses on $B|$A concentrates on $B",
        "",
        "what focuses on $B|who focuses on $B",
        "what does $A focus on|what does $A concentrate on",
        ""
    },
    {
        "学位",
        "$A earned a degree in $B|$A received a degree in $B",
        "",
        "who earned a degree in $B|who received a degree in $B",
        "what did $A earn a degree in|what did $A receive a degree in",
        ""
    },
};
HC_TABLE(knowledge)
