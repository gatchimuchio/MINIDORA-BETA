/* SPDX-License-Identifier: Apache-2.0 */
#include "chat_hds_catalog.h"
/* Relation forms are capability data, not assertions about actual entities. */
static const HmCatalogRule rules[]={
    {
        "世話・過去",
        "$A looked after $B",
        "$A did not look after $B",
        "who looked after $B",
        "who did $A look after|whom did $A look after",
        "did $A look after $B"
    },
    {
        "世話・現在",
        "$A looks after $B|$A look after $B",
        "$A does not look after $B",
        "who looks after $B|who look after $B",
        "who does $A look after|who do $A look after|whom does $A look after",
        "does $A look after $B|do $A look after $B"
    },
    {
        "探求・過去",
        "$A looked for $B",
        "$A did not look for $B",
        "who looked for $B",
        "what did $A look for",
        "did $A look for $B"
    },
    {
        "探求・現在",
        "$A looks for $B|$A look for $B",
        "$A does not look for $B",
        "who looks for $B|who look for $B",
        "what does $A look for|what do $A look for",
        "does $A look for $B|do $A look for $B"
    },
    {
        "尊敬・過去",
        "$A looked up to $B",
        "$A did not look up to $B",
        "who looked up to $B",
        "who did $A look up to|whom did $A look up to",
        "did $A look up to $B"
    },
    {
        "尊敬・現在",
        "$A looks up to $B|$A look up to $B",
        "$A does not look up to $B",
        "who looks up to $B|who look up to $B",
        "who does $A look up to|who do $A look up to|whom does $A look up to",
        "does $A look up to $B|do $A look up to $B"
    },
    {
        "楽しみ・過去",
        "$A looked forward to $B",
        "$A did not look forward to $B",
        "who looked forward to $B",
        "what did $A look forward to",
        "did $A look forward to $B"
    },
    {
        "楽しみ・現在",
        "$A looks forward to $B|$A look forward to $B",
        "$A does not look forward to $B",
        "who looks forward to $B|who look forward to $B",
        "what does $A look forward to|what do $A look forward to",
        "does $A look forward to $B|do $A look forward to $B"
    },
    {
        "調査・過去",
        "$A looked into $B",
        "$A did not look into $B",
        "who looked into $B",
        "what did $A look into",
        "did $A look into $B"
    },
    {
        "調査・現在",
        "$A looks into $B|$A look into $B",
        "$A does not look into $B",
        "who looks into $B|who look into $B",
        "what does $A look into|what do $A look into",
        "does $A look into $B|do $A look into $B"
    },
    {
        "遭遇・過去",
        "$A came across $B",
        "$A did not come across $B",
        "who came across $B",
        "what did $A come across",
        "did $A come across $B"
    },
    {
        "遭遇・現在",
        "$A comes across $B|$A come across $B",
        "$A does not come across $B",
        "who comes across $B|who come across $B",
        "what does $A come across|what do $A come across",
        "does $A come across $B|do $A come across $B"
    },
    {
        "考案・過去",
        "$A came up with $B",
        "$A did not come up with $B",
        "who came up with $B",
        "what did $A come up with",
        "did $A come up with $B"
    },
    {
        "考案・現在",
        "$A comes up with $B|$A come up with $B",
        "$A does not come up with $B",
        "who comes up with $B|who come up with $B",
        "what does $A come up with|what do $A come up with",
        "does $A come up with $B|do $A come up with $B"
    },
    {
        "拾得・過去",
        "$A picked up $B",
        "$A did not pick up $B",
        "who picked up $B",
        "what did $A pick up",
        "did $A pick up $B"
    },
    {
        "拾得・現在",
        "$A picks up $B|$A pick up $B",
        "$A does not pick up $B",
        "who picks up $B|who pick up $B",
        "what does $A pick up|what do $A pick up",
        "does $A pick up $B|do $A pick up $B"
    },
    {
        "搬出・過去",
        "$A took out $B",
        "$A did not take out $B",
        "who took out $B",
        "what did $A take out",
        "did $A take out $B"
    },
    {
        "搬出・現在",
        "$A takes out $B|$A take out $B",
        "$A does not take out $B",
        "who takes out $B|who take out $B",
        "what does $A take out|what do $A take out",
        "does $A take out $B|do $A take out $B"
    },
    {
        "着用・過去",
        "$A put on $B",
        "$A did not put on $B",
        "who put on $B",
        "what did $A put on",
        "did $A put on $B"
    },
    {
        "着用・現在",
        "$A puts on $B|$A put on $B",
        "$A does not put on $B",
        "who puts on $B|who put on $B",
        "what does $A put on|what do $A put on",
        "does $A put on $B|do $A put on $B"
    },
    {
        "脱衣・過去",
        "$A took off $B",
        "$A did not take off $B",
        "who took off $B",
        "what did $A take off",
        "did $A take off $B"
    },
    {
        "脱衣・現在",
        "$A takes off $B|$A take off $B",
        "$A does not take off $B",
        "who takes off $B|who take off $B",
        "what does $A take off|what do $A take off",
        "does $A take off $B|do $A take off $B"
    },
    {
        "延期・過去",
        "$A put off $B",
        "$A did not put off $B",
        "who put off $B",
        "what did $A put off",
        "did $A put off $B"
    },
    {
        "延期・現在",
        "$A puts off $B|$A put off $B",
        "$A does not put off $B",
        "who puts off $B|who put off $B",
        "what does $A put off|what do $A put off",
        "does $A put off $B|do $A put off $B"
    },
    {
        "取消・過去",
        "$A called off $B",
        "$A did not call off $B",
        "who called off $B",
        "what did $A call off",
        "did $A call off $B"
    },
    {
        "取消・現在",
        "$A calls off $B|$A call off $B",
        "$A does not call off $B",
        "who calls off $B|who call off $B",
        "what does $A call off|what do $A call off",
        "does $A call off $B|do $A call off $B"
    },
    {
        "実施・過去",
        "$A carried out $B",
        "$A did not carry out $B",
        "who carried out $B",
        "what did $A carry out",
        "did $A carry out $B"
    },
    {
        "実施・現在",
        "$A carries out $B|$A carry out $B",
        "$A does not carry out $B",
        "who carries out $B|who carry out $B",
        "what does $A carry out|what do $A carry out",
        "does $A carry out $B|do $A carry out $B"
    },
    {
        "廃止・過去",
        "$A did away with $B",
        "$A did not do away with $B",
        "who did away with $B",
        "what did $A do away with",
        "did $A do away with $B"
    },
    {
        "廃止・現在",
        "$A does away with $B|$A do away with $B",
        "$A does not do away with $B",
        "who does away with $B|who do away with $B",
        "what does $A do away with|what do $A do away with",
        "does $A do away with $B|do $A do away with $B"
    },
    {
        "維持・過去",
        "$A kept up with $B",
        "$A did not keep up with $B",
        "who kept up with $B",
        "what did $A keep up with",
        "did $A keep up with $B"
    },
    {
        "維持・現在",
        "$A keeps up with $B|$A keep up with $B",
        "$A does not keep up with $B",
        "who keeps up with $B|who keep up with $B",
        "what does $A keep up with|what do $A keep up with",
        "does $A keep up with $B|do $A keep up with $B"
    },
    {
        "忍耐・過去",
        "$A put up with $B",
        "$A did not put up with $B",
        "who put up with $B",
        "what did $A put up with",
        "did $A put up with $B"
    },
    {
        "忍耐・現在",
        "$A puts up with $B|$A put up with $B",
        "$A does not put up with $B",
        "who puts up with $B|who put up with $B",
        "what does $A put up with|what do $A put up with",
        "does $A put up with $B|do $A put up with $B"
    },
    {
        "不足・過去",
        "$A ran out of $B",
        "$A did not run out of $B",
        "who ran out of $B",
        "what did $A run out of",
        "did $A run out of $B"
    },
    {
        "不足・現在",
        "$A runs out of $B|$A run out of $B",
        "$A does not run out of $B",
        "who runs out of $B|who run out of $B",
        "what does $A run out of|what do $A run out of",
        "does $A run out of $B|do $A run out of $B"
    },
    {
        "参加・過去",
        "$A took part in $B",
        "$A did not take part in $B",
        "who took part in $B",
        "what did $A take part in",
        "did $A take part in $B"
    },
    {
        "参加・現在",
        "$A takes part in $B|$A take part in $B",
        "$A does not take part in $B",
        "who takes part in $B|who take part in $B",
        "what does $A take part in|what do $A take part in",
        "does $A take part in $B|do $A take part in $B"
    },
    {
        "介護・過去",
        "$A took care of $B",
        "$A did not take care of $B",
        "who took care of $B",
        "who did $A take care of|whom did $A take care of",
        "did $A take care of $B"
    },
    {
        "介護・現在",
        "$A takes care of $B|$A take care of $B",
        "$A does not take care of $B",
        "who takes care of $B|who take care of $B",
        "who does $A take care of|who do $A take care of|whom does $A take care of",
        "does $A take care of $B|do $A take care of $B"
    },
    {
        "引継・過去",
        "$A took over $B",
        "$A did not take over $B",
        "who took over $B",
        "what did $A take over",
        "did $A take over $B"
    },
    {
        "引継・現在",
        "$A takes over $B|$A take over $B",
        "$A does not take over $B",
        "who takes over $B|who take over $B",
        "what does $A take over|what do $A take over",
        "does $A take over $B|do $A take over $B"
    },
    {
        "返却・過去",
        "$A gave back $B",
        "$A did not give back $B",
        "who gave back $B",
        "what did $A give back",
        "did $A give back $B"
    },
    {
        "返却・現在",
        "$A gives back $B|$A give back $B",
        "$A does not give back $B",
        "who gives back $B|who give back $B",
        "what does $A give back|what do $A give back",
        "does $A give back $B|do $A give back $B"
    },
    {
        "放棄・過去",
        "$A gave up $B",
        "$A did not give up $B",
        "who gave up $B",
        "what did $A give up",
        "did $A give up $B"
    },
    {
        "放棄・現在",
        "$A gives up $B|$A give up $B",
        "$A does not give up $B",
        "who gives up $B|who give up $B",
        "what does $A give up|what do $A give up",
        "does $A give up $B|do $A give up $B"
    },
    {
        "断り・過去",
        "$A turned down $B",
        "$A did not turn down $B",
        "who turned down $B",
        "what did $A turn down",
        "did $A turn down $B"
    },
    {
        "断り・現在",
        "$A turns down $B|$A turn down $B",
        "$A does not turn down $B",
        "who turns down $B|who turn down $B",
        "what does $A turn down|what do $A turn down",
        "does $A turn down $B|do $A turn down $B"
    },
    {
        "遭遇人・過去",
        "$A ran into $B",
        "$A did not run into $B",
        "who ran into $B",
        "who did $A run into|whom did $A run into",
        "did $A run into $B"
    },
    {
        "遭遇人・現在",
        "$A runs into $B|$A run into $B",
        "$A does not run into $B",
        "who runs into $B|who run into $B",
        "who does $A run into|who do $A run into|whom does $A run into",
        "does $A run into $B|do $A run into $B"
    },
    {
        "仲良し・過去",
        "$A got along with $B",
        "$A did not get along with $B",
        "who got along with $B",
        "who did $A get along with|whom did $A get along with",
        "did $A get along with $B"
    },
    {
        "仲良し・現在",
        "$A gets along with $B|$A get along with $B",
        "$A does not get along with $B",
        "who gets along with $B|who get along with $B",
        "who does $A get along with|who do $A get along with|whom does $A get along with",
        "does $A get along with $B|do $A get along with $B"
    },
    {
        "所見・過去",
        "$A found out about $B",
        "$A did not find out about $B",
        "who found out about $B",
        "what did $A find out about",
        "did $A find out about $B"
    },
    {
        "所見・現在",
        "$A finds out about $B|$A find out about $B",
        "$A does not find out about $B",
        "who finds out about $B|who find out about $B",
        "what does $A find out about|what do $A find out about",
        "does $A find out about $B|do $A find out about $B"
    },
    {
        "処分・過去",
        "$A got rid of $B",
        "$A did not get rid of $B",
        "who got rid of $B",
        "what did $A get rid of",
        "did $A get rid of $B"
    },
    {
        "処分・現在",
        "$A gets rid of $B|$A get rid of $B",
        "$A does not get rid of $B",
        "who gets rid of $B|who get rid of $B",
        "what does $A get rid of|what do $A get rid of",
        "does $A get rid of $B|do $A get rid of $B"
    },
    {
        "処理・過去",
        "$A dealt with $B",
        "$A did not deal with $B",
        "who dealt with $B",
        "what did $A deal with",
        "did $A deal with $B"
    },
    {
        "処理・現在",
        "$A deals with $B|$A deal with $B",
        "$A does not deal with $B",
        "who deals with $B|who deal with $B",
        "what does $A deal with|what do $A deal with",
        "does $A deal with $B|do $A deal with $B"
    },
    {
        "指示対象・過去",
        "$A pointed to $B",
        "$A did not point to $B",
        "who pointed to $B",
        "what did $A point to",
        "did $A point to $B"
    },
    {
        "指示対象・現在",
        "$A points to $B|$A point to $B",
        "$A does not point to $B",
        "who points to $B|who point to $B",
        "what does $A point to|what do $A point to",
        "does $A point to $B|do $A point to $B"
    },
    {
        "要請・過去",
        "$A asked for $B",
        "$A did not ask for $B",
        "who asked for $B",
        "what did $A ask for",
        "did $A ask for $B"
    },
    {
        "要請・現在",
        "$A asks for $B|$A ask for $B",
        "$A does not ask for $B",
        "who asks for $B|who ask for $B",
        "what does $A ask for|what do $A ask for",
        "does $A ask for $B|do $A ask for $B"
    },
    {
        "待機・過去",
        "$A waited for $B",
        "$A did not wait for $B",
        "who waited for $B",
        "what did $A wait for",
        "did $A wait for $B"
    },
    {
        "待機・現在",
        "$A waits for $B|$A wait for $B",
        "$A does not wait for $B",
        "who waits for $B|who wait for $B",
        "what does $A wait for|what do $A wait for",
        "does $A wait for $B|do $A wait for $B"
    },
    {
        "応答・過去",
        "$A replied to $B",
        "$A did not reply to $B",
        "who replied to $B",
        "who did $A reply to|whom did $A reply to",
        "did $A reply to $B"
    },
    {
        "応答・現在",
        "$A replies to $B|$A reply to $B",
        "$A does not reply to $B",
        "who replies to $B|who reply to $B",
        "who does $A reply to|who do $A reply to|whom does $A reply to",
        "does $A reply to $B|do $A reply to $B"
    },
    {
        "同意・過去",
        "$A agreed with $B",
        "$A did not agree with $B",
        "who agreed with $B",
        "who did $A agree with|whom did $A agree with",
        "did $A agree with $B"
    },
    {
        "同意・現在",
        "$A agrees with $B|$A agree with $B",
        "$A does not agree with $B",
        "who agrees with $B|who agree with $B",
        "who does $A agree with|who do $A agree with|whom does $A agree with",
        "does $A agree with $B|do $A agree with $B"
    },
    {
        "支払・過去",
        "$A paid for $B",
        "$A did not pay for $B",
        "who paid for $B",
        "what did $A pay for",
        "did $A pay for $B"
    },
    {
        "支払・現在",
        "$A pays for $B|$A pay for $B",
        "$A does not pay for $B",
        "who pays for $B|who pay for $B",
        "what does $A pay for|what do $A pay for",
        "does $A pay for $B|do $A pay for $B"
    },
    {
        "衝突・過去",
        "$A bumped into $B",
        "$A did not bump into $B",
        "who bumped into $B",
        "who did $A bump into|whom did $A bump into",
        "did $A bump into $B"
    },
    {
        "衝突・現在",
        "$A bumps into $B|$A bump into $B",
        "$A does not bump into $B",
        "who bumps into $B|who bump into $B",
        "who does $A bump into|who do $A bump into|whom does $A bump into",
        "does $A bump into $B|do $A bump into $B"
    },
    {
        "備え・過去",
        "$A prepared for $B",
        "$A did not prepare for $B",
        "who prepared for $B",
        "what did $A prepare for",
        "did $A prepare for $B"
    },
    {
        "備え・現在",
        "$A prepares for $B|$A prepare for $B",
        "$A does not prepare for $B",
        "who prepares for $B|who prepare for $B",
        "what does $A prepare for|what do $A prepare for",
        "does $A prepare for $B|do $A prepare for $B"
    },
    {
        "逃避・過去",
        "$A escaped from $B",
        "$A did not escape from $B",
        "who escaped from $B",
        "what did $A escape from",
        "did $A escape from $B"
    },
    {
        "逃避・現在",
        "$A escapes from $B|$A escape from $B",
        "$A does not escape from $B",
        "who escapes from $B|who escape from $B",
        "what does $A escape from|what do $A escape from",
        "does $A escape from $B|do $A escape from $B"
    },
    {
        "復元・過去",
        "$A brought back $B",
        "$A did not bring back $B",
        "who brought back $B",
        "what did $A bring back",
        "did $A bring back $B"
    },
    {
        "復元・現在",
        "$A brings back $B|$A bring back $B",
        "$A does not bring back $B",
        "who brings back $B|who bring back $B",
        "what does $A bring back|what do $A bring back",
        "does $A bring back $B|do $A bring back $B"
    },
    {
        "供給停止・過去",
        "$A cut off $B",
        "$A did not cut off $B",
        "who cut off $B",
        "what did $A cut off",
        "did $A cut off $B"
    },
    {
        "供給停止・現在",
        "$A cuts off $B|$A cut off $B",
        "$A does not cut off $B",
        "who cuts off $B|who cut off $B",
        "what does $A cut off|what do $A cut off",
        "does $A cut off $B|do $A cut off $B"
    },
    {
        "検討・過去",
        "$A went over $B",
        "$A did not go over $B",
        "who went over $B",
        "what did $A go over",
        "did $A go over $B"
    },
    {
        "検討・現在",
        "$A goes over $B|$A go over $B",
        "$A does not go over $B",
        "who goes over $B|who go over $B",
        "what does $A go over|what do $A go over",
        "does $A go over $B|do $A go over $B"
    },
    {
        "着手・過去",
        "$A set about $B",
        "$A did not set about $B",
        "who set about $B",
        "what did $A set about",
        "did $A set about $B"
    },
    {
        "着手・現在",
        "$A sets about $B|$A set about $B",
        "$A does not set about $B",
        "who sets about $B|who set about $B",
        "what does $A set about|what do $A set about",
        "does $A set about $B|do $A set about $B"
    },
    {
        "設置・過去",
        "$A set up $B",
        "$A did not set up $B",
        "who set up $B",
        "what did $A set up",
        "did $A set up $B"
    },
    {
        "設置・現在",
        "$A sets up $B|$A set up $B",
        "$A does not set up $B",
        "who sets up $B|who set up $B",
        "what does $A set up|what do $A set up",
        "does $A set up $B|do $A set up $B"
    },
    {
        "手放す・過去",
        "$A gave away $B",
        "$A did not give away $B",
        "who gave away $B",
        "what did $A give away",
        "did $A give away $B"
    },
    {
        "手放す・現在",
        "$A gives away $B|$A give away $B",
        "$A does not give away $B",
        "who gives away $B|who give away $B",
        "what does $A give away|what do $A give away",
        "does $A give away $B|do $A give away $B"
    },
    {
        "追跡・過去",
        "$A followed up on $B",
        "$A did not follow up on $B",
        "who followed up on $B",
        "what did $A follow up on",
        "did $A follow up on $B"
    },
    {
        "追跡・現在",
        "$A follows up on $B|$A follow up on $B",
        "$A does not follow up on $B",
        "who follows up on $B|who follow up on $B",
        "what does $A follow up on|what do $A follow up on",
        "does $A follow up on $B|do $A follow up on $B"
    },
};
HC_TABLE(phrasal)
