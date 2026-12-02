#ifndef MD_CHOICE_MEMO_H
#define MD_CHOICE_MEMO_H

#include "special_science.h"

struct MdChoiceMemo {
    MdScienceEvidenceQuestion *question;
    MdChoiceGrammar grammar;
    char sha256[65];
};

#endif
