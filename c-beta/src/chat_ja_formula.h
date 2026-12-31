/* SPDX-License-Identifier: Apache-2.0 */
#ifndef MD_CHAT_JA_FORMULA_H
#define MD_CHAT_JA_FORMULA_H
#include "chat_ja_quant.h"
typedef enum {
    JF_LENGTH,JF_AREA,JF_VOLUME,JF_MASS,JF_TIME,JF_SPEED,JF_ACCEL,JF_FORCE,JF_PRESSURE,
    JF_ENERGY,JF_POWER,JF_DENSITY,JF_VOLTAGE,JF_CURRENT,JF_RESISTANCE,JF_RESISTIVITY,
    JF_CHARGE,JF_CAPACITANCE,JF_FREQ,JF_TORQUE,JF_IMPULSE,JF_HEATCAP,JF_TEMPDIFF,
    JF_TEMPERATURE,JF_MOLES,JF_EXPANSION,JF_FLOW,JF_CONCENTRATION,JF_COUNT
} JfDim;
typedef struct{const char*label;JfDim dim;int exp;bool positive;} JfVar;
#define JF_MAX_VAR 5
typedef struct {const char*name,*alias,*notation,*condition;size_t n;long double factor;JfVar v[JF_MAX_VAR];} JfFormula;
typedef struct {const JfFormula*f;size_t target;long double x[JF_MAX_VAR];bool present[JF_MAX_VAR];JqSpan input[JF_MAX_VAR];bool recognized,valid;} JfPlan;
typedef struct {char*text,*proof,*value;bool recognized,complete;} JfAnswer;
const JfFormula*jf_find(JqSpan name);
size_t jf_catalog_count(void);
const JfFormula*jf_catalog(size_t);
const JfFormula*jf_physics(size_t);
size_t jf_physics_count(void);
const JfFormula*jf_engineering(size_t);
size_t jf_engineering_count(void);
bool jf_measure(JqSpan,JfDim,long double*);
const char*jf_unit(JfDim);
bool jf_parse(const char*,JfPlan*);
bool jf_solve(const JfPlan*,long double*);
bool ja_formula_construct(const char*,JfAnswer*);
void ja_formula_free(JfAnswer*);
#endif
