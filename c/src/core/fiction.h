#ifndef MD_FICTION_H
#define MD_FICTION_H

#include "../internal.h"

#define MD_FICTION_TEXT 4096
typedef struct {
    const char *genre, *tone, *audience, *voice;
    char hero[193], place[193], props[3][193];
    size_t sentences, prop_count;
} MdFictionBrief;

/* The selected events, their order and the plot are shared between renderings.
   Surface languages can join adjacent events to meet the same sentence count. */
typedef struct {
    MdFictionBrief brief;
    unsigned plot, events[8];
    size_t event_count;
} MdFictionPlan;

bool md_fiction_plan(const MdFictionBrief *brief,MdFictionPlan *plan);
const char *md_fiction_event(unsigned event);
const char *md_fiction_plot(unsigned plot);
bool md_fiction_render(const MdFictionPlan *plan,bool english,char out[MD_FICTION_TEXT]);
#endif
