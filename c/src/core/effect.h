#ifndef MD_EFFECT_H
#define MD_EFFECT_H

#include <stdbool.h>
#include <stddef.h>
#include "../common/artifact.h"

typedef struct MdEffectPort MdEffectPort;
typedef enum {
    MD_EFFECT_SUCCESS,
    MD_EFFECT_FAILED,
    MD_EFFECT_CANCELLED,
    MD_EFFECT_UNKNOWN
} MdEffectStatus;

/* The caller grants this capability by explicitly opening an existing
 * local directory. The boundary identifies the opened object, not its path. */
MdEffectPort *md_effect_open(const char *utf8_existing_local_directory);
/* Grant one exact local file path. Its parent must already exist. */
MdEffectPort *md_effect_open_file(const char *utf8_exact_local_file);
const char *md_effect_boundary(const MdEffectPort *port);
void md_effect_close(MdEffectPort *port);

/* Generate once for a new intent. Recovery always uses the journaled ID. */
bool md_effect_id(char out[65]);

/* The caller must first durably log intent with this ID, boundary and exact
 * payload. Dispatch creates one new file, never replaces an existing target.
 * Cancellation is a core state transition before dispatch, not a file action. */
MdEffectStatus md_effect_dispatch(MdEffectPort *port, const char *effect_id,
                                  MdArtifactFormat format, const char *payload, size_t length);

/* Inspect only. A missing, unreadable or different target is unknown;
 * reconciliation never creates, changes or redispatches anything. */
MdEffectStatus md_effect_reconcile(MdEffectPort *port, const char *effect_id,
                                   MdArtifactFormat format, const char *payload, size_t length);

#endif
