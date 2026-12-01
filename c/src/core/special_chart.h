#ifndef MD_SPECIAL_CHART_H
#define MD_SPECIAL_CHART_H

#include "special_csv.h"
#include "special_graphics.h"
#include "knowledge.h"

/* Build a grouped exact-mean chart. One knowledge generation determines
   aliases and conversions; unitless values require no generation. */
MdGraphicsStatus md_chart_from_csv(const MdCsvTable *table,size_t key,size_t amount,
                                   const char *title,MdKnowledge *knowledge,MdGraphicsBytes *out);

#endif
