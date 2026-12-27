/* SPDX-License-Identifier: Apache-2.0 */
#ifndef MD_CHAT_HDS_CONTEXT_PRIVATE_H
#define MD_CHAT_HDS_CONTEXT_PRIVATE_H
#include "chat_hds_meaning.h"
#include "chat_next_discourse.h"

/* Dialogue coordinates may constrain a subsequent question. They are not
 * observations of the world, and cannot enter the document graph as facts. */
typedef struct {
    const char *answer, *proof;
    bool accepted, ambiguous;
} HmcAccepted;
typedef struct {
    const char *value, *proof, *type_proof;
    unsigned roles, types;
} HmcBinding;
#define HMC_BINDING_CAP (HM_ROLES * HM_REQUEST_CAP)
typedef struct {
    HmcBinding v[HMC_BINDING_CAP];
    size_t n;
    bool limited;
    /* Explicitly adopted entity of the earlier question, not a guessed
       recent subject. Borrowed values remain owned by the source graph. */
    const char *focus,*focus_proof,*focus_type_proof;
    unsigned focus_types;
} HmcBindings;
enum { HMC_HUMAN=1, HMC_MALE=2, HMC_FEMALE=4, HMC_NONHUMAN=8,
       HMC_GROUP=16, HMC_PLACE=32, HMC_TIME=64 };
/* Restrict coordinates to explicit, independently source-observed entities. */
bool hmc_bindings(const Knowledge *k, const HmGraph *g, const HmRequests *prior,
                  const HmcAccepted *adopted, HmcBindings *out);
HmcAccepted hmc_accepted(const ReadIndex *i,const HmGraph *g);
bool hmc_same(const char *a,const char *b);
bool hmc_explicit(const char *s);
bool hmc_reference(const char *s);
const HmFrame *hmc_event(const Knowledge *k,const HmGraph *g,
                        const HmRequest *prior,const HmcAccepted *a);
const HmFrame *hmc_prior_anchor(const Knowledge *k,const HmGraph *g,const HmRequest *prior);
const char *hmc_role_proof(const HmGraph *g,const char *value,HmRole role);
bool hmc_append_proof(const HmGraph *g,ChatBuf *b,const char *proof);
bool hmc_clone_request(HmRequest *dest,const HmRequest *src);
void hmc_free_request(HmRequest *q);
bool hmc_descriptive_reference(const Knowledge*,const HmGraph*,const HmcBindings*,const char*,HmcBinding*);
bool hmc_bind_request(const Knowledge *k,const HmGraph *g,const HmcBindings *refs,
                      HmRequest *request,bool *bound,bool *unresolved);
/* Structural core shared by the parser adapter and direct coordinate tests. */
bool hmc_context_apply(const Knowledge *k,const HmGraph *g,
                       const HmRequests *prior,const HmcAccepted *adopted,
                       const char *question,HmRequests *requests);
#endif
