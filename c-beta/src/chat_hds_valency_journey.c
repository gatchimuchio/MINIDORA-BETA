/* SPDX-License-Identifier: Apache-2.0 */
#include "chat_hds_valency_forms.h"

/* Both place coordinates must be stated. B and C have different markers;
 * the source order may vary without exchanging the semantic coordinates.
 * "For" marks the explicit intended destination, not verified arrival. */
static const HmValencyRule rules[] = {
    HVI("山歩き経路","hike","hiked","hikes","from","to","where","where"),
    HVI("自転車移動経路","cycle","cycled","cycles","from","to","where","where"),
    HVI("旅程","journey","journeyed","journeys","from","to","where","where"),
    HVI("徒歩移動経路","trek","trekked","treks","from","to","where","where"),
    HVI("散歩経路","stroll","strolled","strolls","from","to","where","where"),
    HVI("短距離走経路","sprint","sprinted","sprints","from","to","where","where"),
    HVI("歩き回り経路","wander","wandered","wanders","from","to","where","where"),
    HVI("登坂経路","climb","climbed","climbs","from","to","where","where"),
    HVI("降下経路","descend","descended","descends","from","to","where","where"),
    HVI("浮遊経路","drift","drifted","drifts","from","to","where","where"),
    HVI("漕航経路","row","rowed","rows","from","to","where","where"),
    HVI("カヤック経路","kayak","kayaked","kayaks","from","to","where","where"),
    HVI("スキー経路","ski","skied","skis","from","to","where","where"),
    HVI("滑走経路","glide","glided","glides","from","to","where","where"),
    HVI("這行経路","crawl","crawled","crawls","from","to","where","where"),
    HVI("脱出経路","escape","escaped","escapes","from","to","where","where"),
    HVI("後退経路","retreat","retreated","retreats","from","to","where","where"),
    HVI("進行経路","advance","advanced","advances","from","to","where","where"),
    HVI("出現・起点行先","emerge","emerged","emerges","from","into","where","where"),
    HVI("流出・起点行先","spill","spilled","spills","from","into","where","where"),
    HVI("流出英・起点行先","spill","spilt","spills","from","into","where","where"),
    HVI("漏出・起点行先","leak","leaked","leaks","from","into","where","where"),
    HVI("到着・起点行先","arrive","arrived","arrives","from","at","where","where"),
    HVI("到着・起点行先","arrive","arrived","arrives","from","in","where","where"),
    HVI("出発・起点予定行先","depart","departed","departs","from","for","where","where"),
    HVI("出発・起点予定行先","leave","left","leaves","from","for","where","where"),
    HVI("出発・起点予定行先","set off","set off","sets off","from","for","where","where"),
    HVI("移動開始・起点予定行先","head","headed","heads","from","for","where","where"),
};
HV_TABLE(journey)
