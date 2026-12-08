#ifndef MINIDORA_ACTOR_MEMORY_H
#define MINIDORA_ACTOR_MEMORY_H

#include <stdbool.h>
#include <stddef.h>
#include "minidora.h"

enum { MD_ACTOR_TERM=65, MD_ACTOR_VIEW=2300 };
typedef enum {
    MD_ACTOR_NONE, MD_ACTOR_INSPECT, MD_ACTOR_ENABLE, MD_ACTOR_DISABLE,
    MD_ACTOR_ASSERT, MD_ACTOR_QUERY, MD_ACTOR_CORRECT, MD_ACTOR_WITHDRAW
} MdActorOperation;
typedef struct {
    MdActorOperation operation;
    char scope[MD_ACTOR_TERM],subject[MD_ACTOR_TERM],object[MD_ACTOR_TERM],before[MD_ACTOR_TERM];
    unsigned input_revision;
    bool negative,pronoun;
} MdActorInput;
typedef struct MdActorMemory MdActorMemory;
typedef struct MdActorLease MdActorLease;

bool md_surface_actor_input(const char *raw,size_t bytes,MdActorInput *out);
bool md_surface_actor_input_versioned(const char *raw,size_t bytes,unsigned input_revision,MdActorInput *out);
MdActorMemory *md_actor_memory_open(const char *root,const char *actor,const char *conversation);
void md_actor_memory_close(MdActorMemory *m);
const char *md_actor_state_path(const MdActorMemory *m);
/* A live lease serializes the actor decision and its local journal commitment.
 * A replay looks up its original transaction, never today's policy. */
MdActorLease *md_actor_lease(MdActorMemory *m);
void md_actor_release(MdActorLease *lease);
bool md_actor_exchange(MdActorLease *lease,size_t turn,const char *raw,size_t n,const MdActorInput *input,
                       bool replay,char view[MD_ACTOR_VIEW]);
bool md_actor_prepare(MdActorLease *lease,const char *origin,const char *request,const char *decision,const char *delta);
bool md_actor_publish(MdActorLease *lease);
bool md_actor_withdraw(MdActorLease *lease,size_t turn,const char *case_record,bool replay,bool *changed);
bool md_actor_guard(const MdActorLease *lease,const char *view);
bool md_actor_turn_available(const MdActorLease *lease,size_t turn);

#endif
