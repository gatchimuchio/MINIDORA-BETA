/* SPDX-License-Identifier: Apache-2.0 */
#ifndef MD_CHAT_CONVERSE_H
#define MD_CHAT_CONVERSE_H
/* Open vocabulary discourse: surface spans are evidence, not world facts.
   Relations describe how a speaker connects propositions. The same plan
   works with previously unseen subject, predicate, and argument strings. */
typedef enum {
    CV_REPORT,CV_ATTITUDE,CV_REASON,CV_CONTRAST,CV_CONDITION,CV_PURPOSE,
    CV_PRIORITY,CV_DISTINCTION,CV_PREFERENCE,CV_INTENTION,CV_TOPIC,CV_FEELING,CV_CONDITION_APPLIED,CV_CONDITION_CHAIN,CV_REASON_CHAIN,CV_SCOPE,CV_RESTATE,CV_NORM,CV_SEQUENCE,CV_REFERENCE,CV_EQUIVALENCE
} ConvRelation;
typedef enum {
    CV_RESPOND,CV_EVALUATE,CV_UNDERSTAND,CV_CORRECT,CV_AGREE,CV_CONTINUE,
    CV_ASK_REASON,CV_LIMIT,CV_STOP,CV_INVITE,CV_SWITCH,CV_ASK_PRIORITY,CV_REACTION
} ConvAct;
typedef struct {
    char *subject,*left,*right,*document;
    ConvRelation relation;
    bool english,negative;
} ConvFrame;
#define CONV_MAX 8
typedef struct {
    ConvFrame frames[CONV_MAX];
    size_t count;
    ConvAct act;
    bool handled,english,contextual,ambiguous;
} ConvPlan;
typedef struct {
    ConvFrame focus;
    ConvFrame preceding[CONV_MAX-1];
    size_t preceding_count;
    bool valid,disputed;
} ConvContext;
void conv_free(ConvPlan *p);
void conv_context_free(ConvContext *c);
bool conv_context_set(ConvContext *c,const ConvPlan *p);
bool conv_parse(const Knowledge *k,const char *input,const ConvContext *prior,ConvPlan *p);
const char *conv_relation_name(ConvRelation r);
const char *conv_act_name(ConvAct a);
bool conv_render(ChatBuf *b,const ConvPlan *p,const MdDecisionResult *d);
#endif
