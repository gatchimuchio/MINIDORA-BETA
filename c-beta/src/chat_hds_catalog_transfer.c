/* SPDX-License-Identifier: Apache-2.0 */
#include "chat_hds_catalog.h"
/* Relation forms are capability data, not assertions about actual entities. */
static const HmCatalogRule rules[]={
    {
        "購入・過去",
        "$A bought $B|$B was bought by $A|$B were bought by $A",
        "$A did not buy $B|$B was not bought by $A|$B were not bought by $A",
        "who bought $B|who was $B bought by|by who was $B bought|who were $B bought by|by who were $B bought",
        "what did $A buy|what was bought by $A|what were bought by $A",
        "did $A buy $B|was $B bought by $A|were $B bought by $A"
    },
    {
        "購入・現在",
        "$A buys $B|$A buy $B|$B is bought by $A|$B are bought by $A",
        "$A does not buy $B|$B is not bought by $A|$B are not bought by $A",
        "who buys $B|who buy $B|who is $B bought by|by who is $B bought|who are $B bought by|by who are $B bought",
        "what does $A buy|what do $A buy|what is bought by $A|what are bought by $A",
        "does $A buy $B|do $A buy $B|is $B bought by $A|are $B bought by $A"
    },
    {
        "販売・過去",
        "$A sold $B|$B was sold by $A|$B were sold by $A",
        "$A did not sell $B|$B was not sold by $A|$B were not sold by $A",
        "who sold $B|who was $B sold by|by who was $B sold|who were $B sold by|by who were $B sold",
        "what did $A sell|what was sold by $A|what were sold by $A",
        "did $A sell $B|was $B sold by $A|were $B sold by $A"
    },
    {
        "販売・現在",
        "$A sells $B|$A sell $B|$B is sold by $A|$B are sold by $A",
        "$A does not sell $B|$B is not sold by $A|$B are not sold by $A",
        "who sells $B|who sell $B|who is $B sold by|by who is $B sold|who are $B sold by|by who are $B sold",
        "what does $A sell|what do $A sell|what is sold by $A|what are sold by $A",
        "does $A sell $B|do $A sell $B|is $B sold by $A|are $B sold by $A"
    },
    {
        "受領・過去",
        "$A received $B|$B was received by $A|$B were received by $A",
        "$A did not receive $B|$B was not received by $A|$B were not received by $A",
        "who received $B|who was $B received by|by who was $B received|who were $B received by|by who were $B received",
        "what did $A receive|what was received by $A|what were received by $A",
        "did $A receive $B|was $B received by $A|were $B received by $A"
    },
    {
        "受領・現在",
        "$A receives $B|$A receive $B|$B is received by $A|$B are received by $A",
        "$A does not receive $B|$B is not received by $A|$B are not received by $A",
        "who receives $B|who receive $B|who is $B received by|by who is $B received|who are $B received by|by who are $B received",
        "what does $A receive|what do $A receive|what is received by $A|what are received by $A",
        "does $A receive $B|do $A receive $B|is $B received by $A|are $B received by $A"
    },
    {
        "配送・過去",
        "$A delivered $B|$B was delivered by $A|$B were delivered by $A",
        "$A did not deliver $B|$B was not delivered by $A|$B were not delivered by $A",
        "who delivered $B|who was $B delivered by|by who was $B delivered|who were $B delivered by|by who were $B delivered",
        "what did $A deliver|what was delivered by $A|what were delivered by $A",
        "did $A deliver $B|was $B delivered by $A|were $B delivered by $A"
    },
    {
        "配送・現在",
        "$A delivers $B|$A deliver $B|$B is delivered by $A|$B are delivered by $A",
        "$A does not deliver $B|$B is not delivered by $A|$B are not delivered by $A",
        "who delivers $B|who deliver $B|who is $B delivered by|by who is $B delivered|who are $B delivered by|by who are $B delivered",
        "what does $A deliver|what do $A deliver|what is delivered by $A|what are delivered by $A",
        "does $A deliver $B|do $A deliver $B|is $B delivered by $A|are $B delivered by $A"
    },
    {
        "運搬・過去",
        "$A carried $B|$B was carried by $A|$B were carried by $A",
        "$A did not carry $B|$B was not carried by $A|$B were not carried by $A",
        "who carried $B|who was $B carried by|by who was $B carried|who were $B carried by|by who were $B carried",
        "what did $A carry|what was carried by $A|what were carried by $A",
        "did $A carry $B|was $B carried by $A|were $B carried by $A"
    },
    {
        "運搬・現在",
        "$A carries $B|$A carry $B|$B is carried by $A|$B are carried by $A",
        "$A does not carry $B|$B is not carried by $A|$B are not carried by $A",
        "who carries $B|who carry $B|who is $B carried by|by who is $B carried|who are $B carried by|by who are $B carried",
        "what does $A carry|what do $A carry|what is carried by $A|what are carried by $A",
        "does $A carry $B|do $A carry $B|is $B carried by $A|are $B carried by $A"
    },
    {
        "回収・過去",
        "$A retrieved $B|$B was retrieved by $A|$B were retrieved by $A",
        "$A did not retrieve $B|$B was not retrieved by $A|$B were not retrieved by $A",
        "who retrieved $B|who was $B retrieved by|by who was $B retrieved|who were $B retrieved by|by who were $B retrieved",
        "what did $A retrieve|what was retrieved by $A|what were retrieved by $A",
        "did $A retrieve $B|was $B retrieved by $A|were $B retrieved by $A"
    },
    {
        "回収・現在",
        "$A retrieves $B|$A retrieve $B|$B is retrieved by $A|$B are retrieved by $A",
        "$A does not retrieve $B|$B is not retrieved by $A|$B are not retrieved by $A",
        "who retrieves $B|who retrieve $B|who is $B retrieved by|by who is $B retrieved|who are $B retrieved by|by who are $B retrieved",
        "what does $A retrieve|what do $A retrieve|what is retrieved by $A|what are retrieved by $A",
        "does $A retrieve $B|do $A retrieve $B|is $B retrieved by $A|are $B retrieved by $A"
    },
    {
        "寄付・過去",
        "$A donated $B|$B was donated by $A|$B were donated by $A",
        "$A did not donate $B|$B was not donated by $A|$B were not donated by $A",
        "who donated $B|who was $B donated by|by who was $B donated|who were $B donated by|by who were $B donated",
        "what did $A donate|what was donated by $A|what were donated by $A",
        "did $A donate $B|was $B donated by $A|were $B donated by $A"
    },
    {
        "寄付・現在",
        "$A donates $B|$A donate $B|$B is donated by $A|$B are donated by $A",
        "$A does not donate $B|$B is not donated by $A|$B are not donated by $A",
        "who donates $B|who donate $B|who is $B donated by|by who is $B donated|who are $B donated by|by who are $B donated",
        "what does $A donate|what do $A donate|what is donated by $A|what are donated by $A",
        "does $A donate $B|do $A donate $B|is $B donated by $A|are $B donated by $A"
    },
    {
        "獲得・過去",
        "$A acquired $B|$B was acquired by $A|$B were acquired by $A",
        "$A did not acquire $B|$B was not acquired by $A|$B were not acquired by $A",
        "who acquired $B|who was $B acquired by|by who was $B acquired|who were $B acquired by|by who were $B acquired",
        "what did $A acquire|what was acquired by $A|what were acquired by $A",
        "did $A acquire $B|was $B acquired by $A|were $B acquired by $A"
    },
    {
        "獲得・現在",
        "$A acquires $B|$A acquire $B|$B is acquired by $A|$B are acquired by $A",
        "$A does not acquire $B|$B is not acquired by $A|$B are not acquired by $A",
        "who acquires $B|who acquire $B|who is $B acquired by|by who is $B acquired|who are $B acquired by|by who are $B acquired",
        "what does $A acquire|what do $A acquire|what is acquired by $A|what are acquired by $A",
        "does $A acquire $B|do $A acquire $B|is $B acquired by $A|are $B acquired by $A"
    },
    {
        "借用・過去",
        "$A borrowed $B|$B was borrowed by $A|$B were borrowed by $A",
        "$A did not borrow $B|$B was not borrowed by $A|$B were not borrowed by $A",
        "who borrowed $B|who was $B borrowed by|by who was $B borrowed|who were $B borrowed by|by who were $B borrowed",
        "what did $A borrow|what was borrowed by $A|what were borrowed by $A",
        "did $A borrow $B|was $B borrowed by $A|were $B borrowed by $A"
    },
    {
        "借用・現在",
        "$A borrows $B|$A borrow $B|$B is borrowed by $A|$B are borrowed by $A",
        "$A does not borrow $B|$B is not borrowed by $A|$B are not borrowed by $A",
        "who borrows $B|who borrow $B|who is $B borrowed by|by who is $B borrowed|who are $B borrowed by|by who are $B borrowed",
        "what does $A borrow|what do $A borrow|what is borrowed by $A|what are borrowed by $A",
        "does $A borrow $B|do $A borrow $B|is $B borrowed by $A|are $B borrowed by $A"
    },
    {
        "貸与・過去",
        "$A lent $B|$B was lent by $A|$B were lent by $A",
        "$A did not lend $B|$B was not lent by $A|$B were not lent by $A",
        "who lent $B|who was $B lent by|by who was $B lent|who were $B lent by|by who were $B lent",
        "what did $A lend|what was lent by $A|what were lent by $A",
        "did $A lend $B|was $B lent by $A|were $B lent by $A"
    },
    {
        "貸与・現在",
        "$A lends $B|$A lend $B|$B is lent by $A|$B are lent by $A",
        "$A does not lend $B|$B is not lent by $A|$B are not lent by $A",
        "who lends $B|who lend $B|who is $B lent by|by who is $B lent|who are $B lent by|by who are $B lent",
        "what does $A lend|what do $A lend|what is lent by $A|what are lent by $A",
        "does $A lend $B|do $A lend $B|is $B lent by $A|are $B lent by $A"
    },
    {
        "所有・過去",
        "$A owned $B|$B was owned by $A|$B were owned by $A",
        "$A did not own $B|$B was not owned by $A|$B were not owned by $A",
        "who owned $B|who was $B owned by|by who was $B owned|who were $B owned by|by who were $B owned",
        "what did $A own|what was owned by $A|what were owned by $A",
        "did $A own $B|was $B owned by $A|were $B owned by $A"
    },
    {
        "所有・現在",
        "$A owns $B|$A own $B|$B is owned by $A|$B are owned by $A",
        "$A does not own $B|$B is not owned by $A|$B are not owned by $A",
        "who owns $B|who own $B|who is $B owned by|by who is $B owned|who are $B owned by|by who are $B owned",
        "what does $A own|what do $A own|what is owned by $A|what are owned by $A",
        "does $A own $B|do $A own $B|is $B owned by $A|are $B owned by $A"
    },
    {
        "遺贈受領・過去",
        "$A inherited $B|$B was inherited by $A|$B were inherited by $A",
        "$A did not inherit $B|$B was not inherited by $A|$B were not inherited by $A",
        "who inherited $B|who was $B inherited by|by who was $B inherited|who were $B inherited by|by who were $B inherited",
        "what did $A inherit|what was inherited by $A|what were inherited by $A",
        "did $A inherit $B|was $B inherited by $A|were $B inherited by $A"
    },
    {
        "遺贈受領・現在",
        "$A inherits $B|$A inherit $B|$B is inherited by $A|$B are inherited by $A",
        "$A does not inherit $B|$B is not inherited by $A|$B are not inherited by $A",
        "who inherits $B|who inherit $B|who is $B inherited by|by who is $B inherited|who are $B inherited by|by who are $B inherited",
        "what does $A inherit|what do $A inherit|what is inherited by $A|what are inherited by $A",
        "does $A inherit $B|do $A inherit $B|is $B inherited by $A|are $B inherited by $A"
    },
    {
        "輸入・過去",
        "$A imported $B|$B was imported by $A|$B were imported by $A",
        "$A did not import $B|$B was not imported by $A|$B were not imported by $A",
        "who imported $B|who was $B imported by|by who was $B imported|who were $B imported by|by who were $B imported",
        "what did $A import|what was imported by $A|what were imported by $A",
        "did $A import $B|was $B imported by $A|were $B imported by $A"
    },
    {
        "輸入・現在",
        "$A imports $B|$A import $B|$B is imported by $A|$B are imported by $A",
        "$A does not import $B|$B is not imported by $A|$B are not imported by $A",
        "who imports $B|who import $B|who is $B imported by|by who is $B imported|who are $B imported by|by who are $B imported",
        "what does $A import|what do $A import|what is imported by $A|what are imported by $A",
        "does $A import $B|do $A import $B|is $B imported by $A|are $B imported by $A"
    },
    {
        "輸出・過去",
        "$A exported $B|$B was exported by $A|$B were exported by $A",
        "$A did not export $B|$B was not exported by $A|$B were not exported by $A",
        "who exported $B|who was $B exported by|by who was $B exported|who were $B exported by|by who were $B exported",
        "what did $A export|what was exported by $A|what were exported by $A",
        "did $A export $B|was $B exported by $A|were $B exported by $A"
    },
    {
        "輸出・現在",
        "$A exports $B|$A export $B|$B is exported by $A|$B are exported by $A",
        "$A does not export $B|$B is not exported by $A|$B are not exported by $A",
        "who exports $B|who export $B|who is $B exported by|by who is $B exported|who are $B exported by|by who are $B exported",
        "what does $A export|what do $A export|what is exported by $A|what are exported by $A",
        "does $A export $B|do $A export $B|is $B exported by $A|are $B exported by $A"
    },
    {
        "提供・過去",
        "$A supplied $B|$B was supplied by $A|$B were supplied by $A",
        "$A did not supply $B|$B was not supplied by $A|$B were not supplied by $A",
        "who supplied $B|who was $B supplied by|by who was $B supplied|who were $B supplied by|by who were $B supplied",
        "what did $A supply|what was supplied by $A|what were supplied by $A",
        "did $A supply $B|was $B supplied by $A|were $B supplied by $A"
    },
    {
        "提供・現在",
        "$A supplies $B|$A supply $B|$B is supplied by $A|$B are supplied by $A",
        "$A does not supply $B|$B is not supplied by $A|$B are not supplied by $A",
        "who supplies $B|who supply $B|who is $B supplied by|by who is $B supplied|who are $B supplied by|by who are $B supplied",
        "what does $A supply|what do $A supply|what is supplied by $A|what are supplied by $A",
        "does $A supply $B|do $A supply $B|is $B supplied by $A|are $B supplied by $A"
    },
    {
        "返却・過去",
        "$A returned $B|$B was returned by $A|$B were returned by $A",
        "$A did not return $B|$B was not returned by $A|$B were not returned by $A",
        "who returned $B|who was $B returned by|by who was $B returned|who were $B returned by|by who were $B returned",
        "what did $A return|what was returned by $A|what were returned by $A",
        "did $A return $B|was $B returned by $A|were $B returned by $A"
    },
    {
        "返却・現在",
        "$A returns $B|$A return $B|$B is returned by $A|$B are returned by $A",
        "$A does not return $B|$B is not returned by $A|$B are not returned by $A",
        "who returns $B|who return $B|who is $B returned by|by who is $B returned|who are $B returned by|by who are $B returned",
        "what does $A return|what do $A return|what is returned by $A|what are returned by $A",
        "does $A return $B|do $A return $B|is $B returned by $A|are $B returned by $A"
    },
    {
        "盗取・過去",
        "$A stole $B|$B was stolen by $A|$B were stolen by $A",
        "$A did not steal $B|$B was not stolen by $A|$B were not stolen by $A",
        "who stole $B|who was $B stolen by|by who was $B stolen|who were $B stolen by|by who were $B stolen",
        "what did $A steal|what was stolen by $A|what were stolen by $A",
        "did $A steal $B|was $B stolen by $A|were $B stolen by $A"
    },
    {
        "盗取・現在",
        "$A steals $B|$A steal $B|$B is stolen by $A|$B are stolen by $A",
        "$A does not steal $B|$B is not stolen by $A|$B are not stolen by $A",
        "who steals $B|who steal $B|who is $B stolen by|by who is $B stolen|who are $B stolen by|by who are $B stolen",
        "what does $A steal|what do $A steal|what is stolen by $A|what are stolen by $A",
        "does $A steal $B|do $A steal $B|is $B stolen by $A|are $B stolen by $A"
    },
    {
        "保管・過去",
        "$A stored $B|$B was stored by $A|$B were stored by $A",
        "$A did not store $B|$B was not stored by $A|$B were not stored by $A",
        "who stored $B|who was $B stored by|by who was $B stored|who were $B stored by|by who were $B stored",
        "what did $A store|what was stored by $A|what were stored by $A",
        "did $A store $B|was $B stored by $A|were $B stored by $A"
    },
    {
        "保管・現在",
        "$A stores $B|$A store $B|$B is stored by $A|$B are stored by $A",
        "$A does not store $B|$B is not stored by $A|$B are not stored by $A",
        "who stores $B|who store $B|who is $B stored by|by who is $B stored|who are $B stored by|by who are $B stored",
        "what does $A store|what do $A store|what is stored by $A|what are stored by $A",
        "does $A store $B|do $A store $B|is $B stored by $A|are $B stored by $A"
    },
    {
        "梱包・過去",
        "$A packed $B|$B was packed by $A|$B were packed by $A",
        "$A did not pack $B|$B was not packed by $A|$B were not packed by $A",
        "who packed $B|who was $B packed by|by who was $B packed|who were $B packed by|by who were $B packed",
        "what did $A pack|what was packed by $A|what were packed by $A",
        "did $A pack $B|was $B packed by $A|were $B packed by $A"
    },
    {
        "梱包・現在",
        "$A packs $B|$A pack $B|$B is packed by $A|$B are packed by $A",
        "$A does not pack $B|$B is not packed by $A|$B are not packed by $A",
        "who packs $B|who pack $B|who is $B packed by|by who is $B packed|who are $B packed by|by who are $B packed",
        "what does $A pack|what do $A pack|what is packed by $A|what are packed by $A",
        "does $A pack $B|do $A pack $B|is $B packed by $A|are $B packed by $A"
    },
    {
        "配布・過去",
        "$A distributed $B|$B was distributed by $A|$B were distributed by $A",
        "$A did not distribute $B|$B was not distributed by $A|$B were not distributed by $A",
        "who distributed $B|who was $B distributed by|by who was $B distributed|who were $B distributed by|by who were $B distributed",
        "what did $A distribute|what was distributed by $A|what were distributed by $A",
        "did $A distribute $B|was $B distributed by $A|were $B distributed by $A"
    },
    {
        "配布・現在",
        "$A distributes $B|$A distribute $B|$B is distributed by $A|$B are distributed by $A",
        "$A does not distribute $B|$B is not distributed by $A|$B are not distributed by $A",
        "who distributes $B|who distribute $B|who is $B distributed by|by who is $B distributed|who are $B distributed by|by who are $B distributed",
        "what does $A distribute|what do $A distribute|what is distributed by $A|what are distributed by $A",
        "does $A distribute $B|do $A distribute $B|is $B distributed by $A|are $B distributed by $A"
    },
    {
        "所属所有",
        "$A belongs to $B",
        "$A does not belong to $B",
        "what belongs to $B",
        "who does $A belong to|who owns $A",
        "does $A belong to $B"
    },
};
HC_TABLE(transfer)
