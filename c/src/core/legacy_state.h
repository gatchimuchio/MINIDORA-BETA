#ifndef MD_LEGACY_STATE_H
#define MD_LEGACY_STATE_H

#include "../../include/minidora.h"

typedef struct MdLegacyState MdLegacyState;

MdLegacyState *md_legacy_state_open(const char *source,const char *actor,
                                    const char *conversation,char **journal_path);
size_t md_legacy_state_count(const MdLegacyState *state);
bool md_legacy_state_history(const MdLegacyState *state,size_t page,const char *result_id,
                             MdHistoryVisitor visit,void *context);
MdStatus md_legacy_state_lookup_input(const MdLegacyState *state,const char *input_id,
                                      unsigned version,MdResult *result);
bool md_legacy_state_input_matches(const MdLegacyState *state,const char *input_id,
                                   unsigned version,const char *input,size_t bytes,
                                   bool structured,bool *found);
void md_legacy_state_close(MdLegacyState *state);

#endif
