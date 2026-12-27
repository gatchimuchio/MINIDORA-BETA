/* SPDX-License-Identifier: Apache-2.0 */
#include "chat_hds_valency_forms.h"

/* B is the protected entity. C is the explicitly named hazard. */
static const HmValencyRule rules[] = {
    HV3("保護・危険原因","protect","protected","protects","protected","from","what","what"),
    HV3("保護・危険原因","shield","shielded","shields","shielded","from","what","what"),
    HV3("保護・危険原因","shelter","sheltered","shelters","sheltered","from","what","what"),
    HV3("保護・危険原因","insulate","insulated","insulates","insulated","from","what","what"),
    HV3("保護・危険原因","safeguard","safeguarded","safeguards","safeguarded","from","what","what"),
};

HV_TABLE(protection)
