/* SPDX-License-Identifier: Apache-2.0 */
#include "chat_hds_valency_forms.h"
/* Independently declared participant/adjunct frames. */
static const HmValencyRule rules[]={
    HV3("任命・役職","appoint","appointed","appoints","appointed","as","what","who"),
    HV3("選出・役職","elect","elected","elects","elected","as","what","who"),
    HV3("採用・役職","hire","hired","hires","hired","as","what","who"),
    HV3("雇用・役職","employ","employed","employs","employed","as","what","who"),
    HV3("昇進・役職","promote","promoted","promotes","promoted","as","what","who"),
    HV3("指名・役職","nominate","nominated","nominates","nominated","as","what","who"),
    HV3("指定・役職","designate","designated","designates","designated","as","what","who"),
    HV3("選択・役職","choose","chose","chooses","chosen","as","what","who"),
    HV3("選定・役職","select","selected","selects","selected","as","what","who"),
    HV3("認定・資格","certify","certified","certifies","certified","as","what","who"),
    HV3("報告・宛先","submit","submitted","submits","submitted","to","who","what"),
    HV3("委任・相手","delegate","delegated","delegates","delegated","to","who","what"),
    HV3("割当・相手","assign","assigned","assigns","assigned","to","who","what"),
    HV3("登録・宛先","refer","referred","refers","referred","to","who","what"),
    HV3("開示・相手","disclose","disclosed","discloses","disclosed","to","who","what"),
    HV3("上程・宛先","present","presented","presents","presented","to","who","what"),
    HV3("報告・相手","report","reported","reports","reported","to","who","what"),
    HV3("提案・相手","recommend","recommended","recommends","recommended","to","who","what"),
    HV3("設立・場所","found","founded","founds","founded","in","where","what"),
    HV3("設立・場所","establish","established","establishes","established","in","where","what"),
    HV3("開設・場所","open","opened","opens","opened","in","where","what"),
    HV3("開催・場所","hold","held","holds","held","in","where","what"),
    HV3("招集・場所","organize","organized","organizes","organized","in","where","what"),
    HV3("集会・場所","convene","convened","convenes","convened","in","where","what"),
    HV3("建設・場所","build","built","builds","built","in","where","what"),
    HV3("設置・場所","create","created","creates","created","in","where","what"),
};
HV_TABLE(institution)
