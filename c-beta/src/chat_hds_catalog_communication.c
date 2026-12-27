/* SPDX-License-Identifier: Apache-2.0 */
#include "chat_hds_catalog.h"
/* Relation forms are capability data, not assertions about actual entities. */
static const HmCatalogRule rules[]={
    {
        "連絡・過去",
        "$A contacted $B|$B was contacted by $A|$B were contacted by $A",
        "$A did not contact $B|$B was not contacted by $A|$B were not contacted by $A",
        "who contacted $B|who was $B contacted by|by who was $B contacted|who were $B contacted by|by who were $B contacted",
        "who did $A contact|whom did $A contact|who was contacted by $A|who were contacted by $A",
        "did $A contact $B|was $B contacted by $A|were $B contacted by $A"
    },
    {
        "連絡・現在",
        "$A contacts $B|$A contact $B|$B is contacted by $A|$B are contacted by $A",
        "$A does not contact $B|$B is not contacted by $A|$B are not contacted by $A",
        "who contacts $B|who contact $B|who is $B contacted by|by who is $B contacted|who are $B contacted by|by who are $B contacted",
        "who does $A contact|who do $A contact|whom does $A contact|who is contacted by $A|who are contacted by $A",
        "does $A contact $B|do $A contact $B|is $B contacted by $A|are $B contacted by $A"
    },
    {
        "通知・過去",
        "$A notified $B|$B was notified by $A|$B were notified by $A",
        "$A did not notify $B|$B was not notified by $A|$B were not notified by $A",
        "who notified $B|who was $B notified by|by who was $B notified|who were $B notified by|by who were $B notified",
        "who did $A notify|whom did $A notify|who was notified by $A|who were notified by $A",
        "did $A notify $B|was $B notified by $A|were $B notified by $A"
    },
    {
        "通知・現在",
        "$A notifies $B|$A notify $B|$B is notified by $A|$B are notified by $A",
        "$A does not notify $B|$B is not notified by $A|$B are not notified by $A",
        "who notifies $B|who notify $B|who is $B notified by|by who is $B notified|who are $B notified by|by who are $B notified",
        "who does $A notify|who do $A notify|whom does $A notify|who is notified by $A|who are notified by $A",
        "does $A notify $B|do $A notify $B|is $B notified by $A|are $B notified by $A"
    },
    {
        "説得・過去",
        "$A persuaded $B|$B was persuaded by $A|$B were persuaded by $A",
        "$A did not persuade $B|$B was not persuaded by $A|$B were not persuaded by $A",
        "who persuaded $B|who was $B persuaded by|by who was $B persuaded|who were $B persuaded by|by who were $B persuaded",
        "who did $A persuade|whom did $A persuade|who was persuaded by $A|who were persuaded by $A",
        "did $A persuade $B|was $B persuaded by $A|were $B persuaded by $A"
    },
    {
        "説得・現在",
        "$A persuades $B|$A persuade $B|$B is persuaded by $A|$B are persuaded by $A",
        "$A does not persuade $B|$B is not persuaded by $A|$B are not persuaded by $A",
        "who persuades $B|who persuade $B|who is $B persuaded by|by who is $B persuaded|who are $B persuaded by|by who are $B persuaded",
        "who does $A persuade|who do $A persuade|whom does $A persuade|who is persuaded by $A|who are persuaded by $A",
        "does $A persuade $B|do $A persuade $B|is $B persuaded by $A|are $B persuaded by $A"
    },
    {
        "警告・過去",
        "$A warned $B|$B was warned by $A|$B were warned by $A",
        "$A did not warn $B|$B was not warned by $A|$B were not warned by $A",
        "who warned $B|who was $B warned by|by who was $B warned|who were $B warned by|by who were $B warned",
        "who did $A warn|whom did $A warn|who was warned by $A|who were warned by $A",
        "did $A warn $B|was $B warned by $A|were $B warned by $A"
    },
    {
        "警告・現在",
        "$A warns $B|$A warn $B|$B is warned by $A|$B are warned by $A",
        "$A does not warn $B|$B is not warned by $A|$B are not warned by $A",
        "who warns $B|who warn $B|who is $B warned by|by who is $B warned|who are $B warned by|by who are $B warned",
        "who does $A warn|who do $A warn|whom does $A warn|who is warned by $A|who are warned by $A",
        "does $A warn $B|do $A warn $B|is $B warned by $A|are $B warned by $A"
    },
    {
        "質問対象・過去",
        "$A questioned $B|$B was questioned by $A|$B were questioned by $A",
        "$A did not question $B|$B was not questioned by $A|$B were not questioned by $A",
        "who questioned $B|who was $B questioned by|by who was $B questioned|who were $B questioned by|by who were $B questioned",
        "who did $A question|whom did $A question|who was questioned by $A|who were questioned by $A",
        "did $A question $B|was $B questioned by $A|were $B questioned by $A"
    },
    {
        "質問対象・現在",
        "$A questions $B|$A question $B|$B is questioned by $A|$B are questioned by $A",
        "$A does not question $B|$B is not questioned by $A|$B are not questioned by $A",
        "who questions $B|who question $B|who is $B questioned by|by who is $B questioned|who are $B questioned by|by who are $B questioned",
        "who does $A question|who do $A question|whom does $A question|who is questioned by $A|who are questioned by $A",
        "does $A question $B|do $A question $B|is $B questioned by $A|are $B questioned by $A"
    },
    {
        "応対・過去",
        "$A greeted $B|$B was greeted by $A|$B were greeted by $A",
        "$A did not greet $B|$B was not greeted by $A|$B were not greeted by $A",
        "who greeted $B|who was $B greeted by|by who was $B greeted|who were $B greeted by|by who were $B greeted",
        "who did $A greet|whom did $A greet|who was greeted by $A|who were greeted by $A",
        "did $A greet $B|was $B greeted by $A|were $B greeted by $A"
    },
    {
        "応対・現在",
        "$A greets $B|$A greet $B|$B is greeted by $A|$B are greeted by $A",
        "$A does not greet $B|$B is not greeted by $A|$B are not greeted by $A",
        "who greets $B|who greet $B|who is $B greeted by|by who is $B greeted|who are $B greeted by|by who are $B greeted",
        "who does $A greet|who do $A greet|whom does $A greet|who is greeted by $A|who are greeted by $A",
        "does $A greet $B|do $A greet $B|is $B greeted by $A|are $B greeted by $A"
    },
    {
        "感謝・過去",
        "$A thanked $B|$B was thanked by $A|$B were thanked by $A",
        "$A did not thank $B|$B was not thanked by $A|$B were not thanked by $A",
        "who thanked $B|who was $B thanked by|by who was $B thanked|who were $B thanked by|by who were $B thanked",
        "who did $A thank|whom did $A thank|who was thanked by $A|who were thanked by $A",
        "did $A thank $B|was $B thanked by $A|were $B thanked by $A"
    },
    {
        "感謝・現在",
        "$A thanks $B|$A thank $B|$B is thanked by $A|$B are thanked by $A",
        "$A does not thank $B|$B is not thanked by $A|$B are not thanked by $A",
        "who thanks $B|who thank $B|who is $B thanked by|by who is $B thanked|who are $B thanked by|by who are $B thanked",
        "who does $A thank|who do $A thank|whom does $A thank|who is thanked by $A|who are thanked by $A",
        "does $A thank $B|do $A thank $B|is $B thanked by $A|are $B thanked by $A"
    },
    {
        "インタビュー・過去",
        "$A interviewed $B|$B was interviewed by $A|$B were interviewed by $A",
        "$A did not interview $B|$B was not interviewed by $A|$B were not interviewed by $A",
        "who interviewed $B|who was $B interviewed by|by who was $B interviewed|who were $B interviewed by|by who were $B interviewed",
        "who did $A interview|whom did $A interview|who was interviewed by $A|who were interviewed by $A",
        "did $A interview $B|was $B interviewed by $A|were $B interviewed by $A"
    },
    {
        "インタビュー・現在",
        "$A interviews $B|$A interview $B|$B is interviewed by $A|$B are interviewed by $A",
        "$A does not interview $B|$B is not interviewed by $A|$B are not interviewed by $A",
        "who interviews $B|who interview $B|who is $B interviewed by|by who is $B interviewed|who are $B interviewed by|by who are $B interviewed",
        "who does $A interview|who do $A interview|whom does $A interview|who is interviewed by $A|who are interviewed by $A",
        "does $A interview $B|do $A interview $B|is $B interviewed by $A|are $B interviewed by $A"
    },
    {
        "相談・過去",
        "$A consulted $B|$B was consulted by $A|$B were consulted by $A",
        "$A did not consult $B|$B was not consulted by $A|$B were not consulted by $A",
        "who consulted $B|who was $B consulted by|by who was $B consulted|who were $B consulted by|by who were $B consulted",
        "who did $A consult|whom did $A consult|who was consulted by $A|who were consulted by $A",
        "did $A consult $B|was $B consulted by $A|were $B consulted by $A"
    },
    {
        "相談・現在",
        "$A consults $B|$A consult $B|$B is consulted by $A|$B are consulted by $A",
        "$A does not consult $B|$B is not consulted by $A|$B are not consulted by $A",
        "who consults $B|who consult $B|who is $B consulted by|by who is $B consulted|who are $B consulted by|by who are $B consulted",
        "who does $A consult|who do $A consult|whom does $A consult|who is consulted by $A|who are consulted by $A",
        "does $A consult $B|do $A consult $B|is $B consulted by $A|are $B consulted by $A"
    },
    {
        "説明・過去",
        "$A explained $B|$B was explained by $A|$B were explained by $A",
        "$A did not explain $B|$B was not explained by $A|$B were not explained by $A",
        "who explained $B|who was $B explained by|by who was $B explained|who were $B explained by|by who were $B explained",
        "what did $A explain|what was explained by $A|what were explained by $A",
        "did $A explain $B|was $B explained by $A|were $B explained by $A"
    },
    {
        "説明・現在",
        "$A explains $B|$A explain $B|$B is explained by $A|$B are explained by $A",
        "$A does not explain $B|$B is not explained by $A|$B are not explained by $A",
        "who explains $B|who explain $B|who is $B explained by|by who is $B explained|who are $B explained by|by who are $B explained",
        "what does $A explain|what do $A explain|what is explained by $A|what are explained by $A",
        "does $A explain $B|do $A explain $B|is $B explained by $A|are $B explained by $A"
    },
    {
        "言及・過去",
        "$A mentioned $B|$B was mentioned by $A|$B were mentioned by $A",
        "$A did not mention $B|$B was not mentioned by $A|$B were not mentioned by $A",
        "who mentioned $B|who was $B mentioned by|by who was $B mentioned|who were $B mentioned by|by who were $B mentioned",
        "what did $A mention|what was mentioned by $A|what were mentioned by $A",
        "did $A mention $B|was $B mentioned by $A|were $B mentioned by $A"
    },
    {
        "言及・現在",
        "$A mentions $B|$A mention $B|$B is mentioned by $A|$B are mentioned by $A",
        "$A does not mention $B|$B is not mentioned by $A|$B are not mentioned by $A",
        "who mentions $B|who mention $B|who is $B mentioned by|by who is $B mentioned|who are $B mentioned by|by who are $B mentioned",
        "what does $A mention|what do $A mention|what is mentioned by $A|what are mentioned by $A",
        "does $A mention $B|do $A mention $B|is $B mentioned by $A|are $B mentioned by $A"
    },
    {
        "発表・過去",
        "$A announced $B|$B was announced by $A|$B were announced by $A",
        "$A did not announce $B|$B was not announced by $A|$B were not announced by $A",
        "who announced $B|who was $B announced by|by who was $B announced|who were $B announced by|by who were $B announced",
        "what did $A announce|what was announced by $A|what were announced by $A",
        "did $A announce $B|was $B announced by $A|were $B announced by $A"
    },
    {
        "発表・現在",
        "$A announces $B|$A announce $B|$B is announced by $A|$B are announced by $A",
        "$A does not announce $B|$B is not announced by $A|$B are not announced by $A",
        "who announces $B|who announce $B|who is $B announced by|by who is $B announced|who are $B announced by|by who are $B announced",
        "what does $A announce|what do $A announce|what is announced by $A|what are announced by $A",
        "does $A announce $B|do $A announce $B|is $B announced by $A|are $B announced by $A"
    },
    {
        "報告・過去",
        "$A reported $B|$B was reported by $A|$B were reported by $A",
        "$A did not report $B|$B was not reported by $A|$B were not reported by $A",
        "who reported $B|who was $B reported by|by who was $B reported|who were $B reported by|by who were $B reported",
        "what did $A report|what was reported by $A|what were reported by $A",
        "did $A report $B|was $B reported by $A|were $B reported by $A"
    },
    {
        "報告・現在",
        "$A reports $B|$A report $B|$B is reported by $A|$B are reported by $A",
        "$A does not report $B|$B is not reported by $A|$B are not reported by $A",
        "who reports $B|who report $B|who is $B reported by|by who is $B reported|who are $B reported by|by who are $B reported",
        "what does $A report|what do $A report|what is reported by $A|what are reported by $A",
        "does $A report $B|do $A report $B|is $B reported by $A|are $B reported by $A"
    },
    {
        "記述・過去",
        "$A described $B|$B was described by $A|$B were described by $A",
        "$A did not describe $B|$B was not described by $A|$B were not described by $A",
        "who described $B|who was $B described by|by who was $B described|who were $B described by|by who were $B described",
        "what did $A describe|what was described by $A|what were described by $A",
        "did $A describe $B|was $B described by $A|were $B described by $A"
    },
    {
        "記述・現在",
        "$A describes $B|$A describe $B|$B is described by $A|$B are described by $A",
        "$A does not describe $B|$B is not described by $A|$B are not described by $A",
        "who describes $B|who describe $B|who is $B described by|by who is $B described|who are $B described by|by who are $B described",
        "what does $A describe|what do $A describe|what is described by $A|what are described by $A",
        "does $A describe $B|do $A describe $B|is $B described by $A|are $B described by $A"
    },
    {
        "議論・過去",
        "$A discussed $B|$B was discussed by $A|$B were discussed by $A",
        "$A did not discuss $B|$B was not discussed by $A|$B were not discussed by $A",
        "who discussed $B|who was $B discussed by|by who was $B discussed|who were $B discussed by|by who were $B discussed",
        "what did $A discuss|what was discussed by $A|what were discussed by $A",
        "did $A discuss $B|was $B discussed by $A|were $B discussed by $A"
    },
    {
        "議論・現在",
        "$A discusses $B|$A discuss $B|$B is discussed by $A|$B are discussed by $A",
        "$A does not discuss $B|$B is not discussed by $A|$B are not discussed by $A",
        "who discusses $B|who discuss $B|who is $B discussed by|by who is $B discussed|who are $B discussed by|by who are $B discussed",
        "what does $A discuss|what do $A discuss|what is discussed by $A|what are discussed by $A",
        "does $A discuss $B|do $A discuss $B|is $B discussed by $A|are $B discussed by $A"
    },
    {
        "推薦・過去",
        "$A recommended $B|$B was recommended by $A|$B were recommended by $A",
        "$A did not recommend $B|$B was not recommended by $A|$B were not recommended by $A",
        "who recommended $B|who was $B recommended by|by who was $B recommended|who were $B recommended by|by who were $B recommended",
        "what did $A recommend|what was recommended by $A|what were recommended by $A",
        "did $A recommend $B|was $B recommended by $A|were $B recommended by $A"
    },
    {
        "推薦・現在",
        "$A recommends $B|$A recommend $B|$B is recommended by $A|$B are recommended by $A",
        "$A does not recommend $B|$B is not recommended by $A|$B are not recommended by $A",
        "who recommends $B|who recommend $B|who is $B recommended by|by who is $B recommended|who are $B recommended by|by who are $B recommended",
        "what does $A recommend|what do $A recommend|what is recommended by $A|what are recommended by $A",
        "does $A recommend $B|do $A recommend $B|is $B recommended by $A|are $B recommended by $A"
    },
    {
        "提案・過去",
        "$A suggested $B|$B was suggested by $A|$B were suggested by $A",
        "$A did not suggest $B|$B was not suggested by $A|$B were not suggested by $A",
        "who suggested $B|who was $B suggested by|by who was $B suggested|who were $B suggested by|by who were $B suggested",
        "what did $A suggest|what was suggested by $A|what were suggested by $A",
        "did $A suggest $B|was $B suggested by $A|were $B suggested by $A"
    },
    {
        "提案・現在",
        "$A suggests $B|$A suggest $B|$B is suggested by $A|$B are suggested by $A",
        "$A does not suggest $B|$B is not suggested by $A|$B are not suggested by $A",
        "who suggests $B|who suggest $B|who is $B suggested by|by who is $B suggested|who are $B suggested by|by who are $B suggested",
        "what does $A suggest|what do $A suggest|what is suggested by $A|what are suggested by $A",
        "does $A suggest $B|do $A suggest $B|is $B suggested by $A|are $B suggested by $A"
    },
    {
        "確認・過去",
        "$A confirmed $B|$B was confirmed by $A|$B were confirmed by $A",
        "$A did not confirm $B|$B was not confirmed by $A|$B were not confirmed by $A",
        "who confirmed $B|who was $B confirmed by|by who was $B confirmed|who were $B confirmed by|by who were $B confirmed",
        "what did $A confirm|what was confirmed by $A|what were confirmed by $A",
        "did $A confirm $B|was $B confirmed by $A|were $B confirmed by $A"
    },
    {
        "確認・現在",
        "$A confirms $B|$A confirm $B|$B is confirmed by $A|$B are confirmed by $A",
        "$A does not confirm $B|$B is not confirmed by $A|$B are not confirmed by $A",
        "who confirms $B|who confirm $B|who is $B confirmed by|by who is $B confirmed|who are $B confirmed by|by who are $B confirmed",
        "what does $A confirm|what do $A confirm|what is confirmed by $A|what are confirmed by $A",
        "does $A confirm $B|do $A confirm $B|is $B confirmed by $A|are $B confirmed by $A"
    },
};
HC_TABLE(communication)
