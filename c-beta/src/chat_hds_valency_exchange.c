/* SPDX-License-Identifier: Apache-2.0 */
#include "chat_hds_valency_forms.h"
/* Independently declared participant/adjunct frames. */
static const HmValencyRule rules[]={
    HV3("購入・対価","buy","bought","buys","bought","for","what","what"),
    HV3("購入・対価","purchase","purchased","purchases","purchased","for","what","what"),
    HV3("販売・対価","sell","sold","sells","sold","for","what","what"),
    HV3("交換・対価","exchange","exchanged","exchanges","exchanged","for","what","what"),
    HV3("取引・対価","trade","traded","trades","traded","for","what","what"),
    HV3("賃借・対価","rent","rented","rents","rented","for","what","what"),
    HV3("貸出・対価","lease","leased","leases","leased","for","what","what"),
    HV3("支払・対象","pay","paid","pays","paid","for","what","what"),
    HV3("競売・対価","auction","auctioned","auctions","auctioned","for","what","what"),
    HV3("償還・対価","redeem","redeemed","redeems","redeemed","for","what","what"),
    HV3("代用・対象","substitute","substituted","substitutes","substituted","for","what","what"),
    HV3("交換・対象","swap","swapped","swaps","swapped","for","what","what"),
    HV3("引換・対価","barter","bartered","barters","bartered","for","what","what"),
    HV3("節約・用途","save","saved","saves","saved","for","what","what"),
    HV3("予約・用途","reserve","reserved","reserves","reserved","for","what","what"),
    HV3("支出・対象","spend","spent","spends","spent","on","what","what"),
    HV3("投資・対象","invest","invested","invests","invested","on","what","what"),
    HV3("計上・対象","allocate","allocated","allocates","allocated","on","what","what"),
    HV3("交換・相手","exchange","exchanged","exchanges","exchanged","with","who","what"),
    HV3("取引・相手","trade","traded","trades","traded","with","who","what"),
    HV3("共有・相手","share","shared","shares","shared","with","who","what"),
    HV3("交渉・相手","negotiate","negotiated","negotiates","negotiated","with","who","what"),
    HV3("分担・相手","split","split","splits","split","with","who","what"),
};
HV_TABLE(exchange)
