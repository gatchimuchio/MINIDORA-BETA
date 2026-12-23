/* SPDX-License-Identifier: Apache-2.0 */
#ifndef MD_CHAT_WRITEPLAN_H
#define MD_CHAT_WRITEPLAN_H
#define WRITE_AXES 8
typedef enum {WP_NONE,WP_EXPOSITION,WP_POEM,WP_DIALOGUE,WP_PLAN} WriteKind;
typedef struct {
    WriteKind kind;
    char *topic,*audience;
    char *axes[WRITE_AXES];
    size_t count;
    bool handled,valid,english,document;
} WritePlan;
bool writeplan_parse(const char *input,WritePlan *p);
void writeplan_free(WritePlan *p);
/* The relation name is normalized, but the original requested axis survives. */
const char *writeplan_relation(const Knowledge *k,const char *axis);
/* Immutable adopted meaning coordinates. The caller owns values and
 * provenance and has already selected them through HDS. A surface
 * construction must cover every coordinate, even in compact layouts. */
typedef struct {const char *axis,*relation,*value,*origin;} WriteFact;
bool writeplan_fact_surface(const WritePlan *p,const WriteFact *facts,size_t n,const OutContract *format,bool visible_origin,char **base,bool *fulfilled,ChatBuf *proof);
bool writeplan_generate(const Knowledge *k,const WritePlan *p,const OutContract *format,ChatBuf *out,ChatBuf *proof,bool *complete);
#endif
