/* SPDX-License-Identifier: Apache-2.0 */
#include "chat_internal.h"
#include "chat_ja_artifact.h"
static const char *const labels[JA_D_FIELDS]={
    "目的","適用範囲","責任主体","対象","前提条件","手段・方法","境界・除外","要求事項","入力","成果物","工程・期限",
    "実施場所","関係者","現状","原因","影響","対応","確認証拠","受入条件","停止条件","リスク","決定事項","次の作業",
    "費用","期待効果","背景","変更事項","版・改訂","日時","権限・アクセス","備考"
};
const char *ja_doc_field_label(JaDocField f){return f<JA_D_FIELDS?labels[f]:"";}
#define S(name,aliases,...) {name,aliases,{__VA_ARGS__},sizeof((JaDocField[]){__VA_ARGS__})/sizeof(JaDocField)}
static const JaDocSchema schemas[]={
 S("要求仕様書","要求仕様書|要求定義書",JA_D_PURPOSE,JA_D_OBJECT,JA_D_SCOPE,JA_D_REQUIREMENT,JA_D_CONDITION,JA_D_BOUNDARY,JA_D_ACCEPT,JA_D_OWNER),
 S("設計仕様書","設計仕様書|基本設計書|詳細設計書",JA_D_PURPOSE,JA_D_REQUIREMENT,JA_D_INPUT,JA_D_OUTPUT,JA_D_METHOD,JA_D_BOUNDARY,JA_D_RISK,JA_D_ACCEPT,JA_D_VERSION),
 S("品質仕様書","品質仕様書|品質要求書",JA_D_OBJECT,JA_D_SCOPE,JA_D_REQUIREMENT,JA_D_METHOD,JA_D_ACCEPT,JA_D_EVIDENCE,JA_D_STOP,JA_D_OWNER),
 S("施工指示書","施工指示書|作業指示書|実装指示書",JA_D_PURPOSE,JA_D_OBJECT,JA_D_OWNER,JA_D_CONDITION,JA_D_METHOD,JA_D_BOUNDARY,JA_D_OUTPUT,JA_D_STOP,JA_D_ACCEPT),
 S("作業要領書","作業要領書|施工要領書|作業手順書|操作手順書",JA_D_SCOPE,JA_D_OBJECT,JA_D_OWNER,JA_D_CONDITION,JA_D_INPUT,JA_D_METHOD,JA_D_RISK,JA_D_STOP,JA_D_EVIDENCE),
 S("工程計画書","工程計画書|施工工程表|工程表|実装工程表",JA_D_PURPOSE,JA_D_SCOPE,JA_D_OWNER,JA_D_CONDITION,JA_D_SCHEDULE,JA_D_OUTPUT,JA_D_ACCEPT,JA_D_NEXT),
 S("受入試験計画書","受入試験計画書|試験計画書|検証計画書",JA_D_OBJECT,JA_D_REQUIREMENT,JA_D_CONDITION,JA_D_INPUT,JA_D_METHOD,JA_D_EVIDENCE,JA_D_ACCEPT,JA_D_STOP,JA_D_OWNER),
 S("試験記録","試験記録|試験報告書|検証記録|検査記録",JA_D_DATE,JA_D_OBJECT,JA_D_REQUIREMENT,JA_D_CONDITION,JA_D_METHOD,JA_D_STATUS,JA_D_EVIDENCE,JA_D_DECISION,JA_D_REMARK),
 S("点検記録","点検記録|点検表|保守点検票|点検報告書",JA_D_DATE,JA_D_OBJECT,JA_D_LOCATION,JA_D_OWNER,JA_D_STATUS,JA_D_METHOD,JA_D_EVIDENCE,JA_D_ACTION,JA_D_NEXT),
 S("障害報告書","障害報告書|不具合報告書|異常報告書",JA_D_DATE,JA_D_OBJECT,JA_D_STATUS,JA_D_EFFECT,JA_D_CAUSE,JA_D_ACTION,JA_D_EVIDENCE,JA_D_NEXT,JA_D_OWNER),
 S("原因分析書","原因分析書|原因調査書|なぜなぜ分析表",JA_D_OBJECT,JA_D_STATUS,JA_D_EVIDENCE,JA_D_CAUSE,JA_D_CONDITION,JA_D_EFFECT,JA_D_ACTION,JA_D_NEXT),
 S("是正処置書","是正処置書|是正計画書|再発防止計画書",JA_D_STATUS,JA_D_CAUSE,JA_D_EFFECT,JA_D_ACTION,JA_D_OWNER,JA_D_SCHEDULE,JA_D_ACCEPT,JA_D_EVIDENCE),
 S("引継書","引継書|引き継ぎ書|引き継ぎ資料|引継ぎ書",JA_D_OBJECT,JA_D_OWNER,JA_D_STATUS,JA_D_SCOPE,JA_D_NEXT,JA_D_SCHEDULE,JA_D_RISK,JA_D_ACCESS,JA_D_REMARK),
 S("議事録","議事録|会議記録",JA_D_DATE,JA_D_LOCATION,JA_D_PEOPLE,JA_D_PURPOSE,JA_D_STATUS,JA_D_DECISION,JA_D_NEXT,JA_D_OWNER,JA_D_SCHEDULE),
 S("議題表","議題表|会議アジェンダ|アジェンダ",JA_D_DATE,JA_D_PEOPLE,JA_D_PURPOSE,JA_D_BACKGROUND,JA_D_OBJECT,JA_D_DECISION,JA_D_SCHEDULE,JA_D_NEXT),
 S("改善提案書","改善提案書|改善案|提案書",JA_D_BACKGROUND,JA_D_STATUS,JA_D_PURPOSE,JA_D_METHOD,JA_D_COST,JA_D_BENEFIT,JA_D_RISK,JA_D_ACCEPT,JA_D_OWNER),
 S("変更管理票","変更管理票|変更申請書|改訂申請書",JA_D_OBJECT,JA_D_VERSION,JA_D_BACKGROUND,JA_D_CHANGE,JA_D_EFFECT,JA_D_RISK,JA_D_ACCEPT,JA_D_DECISION,JA_D_OWNER),
 S("リスク評価書","リスク評価書|リスク評価表|危険予知記録",JA_D_OBJECT,JA_D_SCOPE,JA_D_CONDITION,JA_D_RISK,JA_D_EFFECT,JA_D_ACTION,JA_D_STOP,JA_D_OWNER),
 S("調査計画書","調査計画書|調査要領書|観測計画書",JA_D_PURPOSE,JA_D_OBJECT,JA_D_SCOPE,JA_D_CONDITION,JA_D_METHOD,JA_D_EVIDENCE,JA_D_OUTPUT,JA_D_SCHEDULE),
 S("実験計画書","実験計画書|実験要領書",JA_D_PURPOSE,JA_D_OBJECT,JA_D_CONDITION,JA_D_INPUT,JA_D_METHOD,JA_D_EVIDENCE,JA_D_ACCEPT,JA_D_STOP),
 S("活動報告書","活動報告書|進捗報告書|業務報告書",JA_D_DATE,JA_D_PURPOSE,JA_D_STATUS,JA_D_OUTPUT,JA_D_EVIDENCE,JA_D_RISK,JA_D_NEXT),
 S("研修計画書","研修計画書|教育計画書|学習指導計画書",JA_D_PURPOSE,JA_D_PEOPLE,JA_D_CONDITION,JA_D_REQUIREMENT,JA_D_METHOD,JA_D_SCHEDULE,JA_D_ACCEPT,JA_D_REMARK),
 S("調達要求書","調達要求書|購入要求書|調達仕様書",JA_D_PURPOSE,JA_D_OBJECT,JA_D_REQUIREMENT,JA_D_CONDITION,JA_D_COST,JA_D_SCHEDULE,JA_D_ACCEPT,JA_D_OWNER),
 S("運用計画書","運用計画書|保守計画書|運営計画書",JA_D_PURPOSE,JA_D_SCOPE,JA_D_OWNER,JA_D_CONDITION,JA_D_METHOD,JA_D_SCHEDULE,JA_D_STOP,JA_D_RISK,JA_D_NEXT),
 S("連絡票","連絡票|伝達票|通知書",JA_D_DATE,JA_D_OWNER,JA_D_PEOPLE,JA_D_PURPOSE,JA_D_OBJECT,JA_D_ACTION,JA_D_SCHEDULE,JA_D_REMARK),
 S("評価記録","評価記録|評価報告書",JA_D_OBJECT,JA_D_REQUIREMENT,JA_D_METHOD,JA_D_EVIDENCE,JA_D_STATUS,JA_D_DECISION,JA_D_NEXT)
};
size_t ja_doc_schemas(void){return sizeof schemas/sizeof *schemas;}
const JaDocSchema *ja_doc_schema(size_t i){return i<ja_doc_schemas()?schemas+i:NULL;}
