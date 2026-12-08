#ifndef MINIDORA_INPUT_H
#define MINIDORA_INPUT_H

#include "../internal.h"
#include "../core/document.h"

#define MD_INPUT_VERSION "0.1.0-dev.C40.r1"
#define MD_INPUT_VERSION_R2 "0.1.0-dev.C40.r2"
#define MD_INPUT_VERSION_C50 "0.1.0-dev.C50.r1"
#define MD_INPUT_VERSION_C50_R2 "0.1.0-dev.C50.r2"
#define MD_INPUT_VERSION_C50_R3 "0.1.0-dev.C50.r3"
#define MD_INPUT_VERSION_C50_R4 "0.1.0-dev.C50.r4"
#define MD_INPUT_VERSION_C50_R5 "0.1.0-dev.C50.r5"
#define MD_INPUT_VERSION_C50_R6 "0.1.0-dev.C50.r6"
#define MD_INPUT_VERSION_C50_R7 "0.1.0-dev.C50.r7"
#define MD_INPUT_VERSION_C50_R8 "0.1.0-dev.C50.r8"
#define MD_INPUT_VERSION_C50_R9 "0.1.0-dev.C50.r9"
#define MD_INPUT_VERSION_C50_R10 "0.1.0-dev.C50.r10"
#define MD_INPUT_VERSION_C50_R11 "0.1.0-dev.C50.r11"
#define MD_INPUT_VERSION_C50_R12 "0.1.0-dev.C50.r12"
#define MD_INPUT_VERSION_C50_R13 "0.1.0-dev.C50.r13"
#define MD_INPUT_VERSION_C50_R14 "0.1.0-dev.C50.r14"
#define MD_INPUT_VERSION_C50_R15 "0.1.0-dev.C50.r15"
#define MD_INPUT_VERSION_C50_R16 "0.1.0-dev.C50.r16"
#define MD_INPUT_VERSION_C50_R17 "0.1.0-dev.C50.r17"
#define MD_INPUT_VERSION_C50_R18 "0.1.0-dev.C50.r18"
#define MD_INPUT_VERSION_C50_R19 "0.1.0-dev.C50.r19"
#define MD_INPUT_VERSION_C50_R20 "0.1.0-dev.C50.r20"
#define MD_INPUT_VERSION_C50_R21 "0.1.0-dev.C50.r21"
#define MD_INPUT_VERSION_C50_R22 "0.1.0-dev.C50.r22"
#define MD_INPUT_VERSION_C50_R23 "0.1.0-dev.C50.r23"
#define MD_INPUT_VERSION_C50_R24 "0.1.0-dev.C50.r24"
#define MD_INPUT_VERSION_C50_R25 "0.1.0-dev.C50.r25"
#define MD_INPUT_VERSION_C50_R26 "0.1.0-dev.C50.r26"
#define MD_INPUT_VERSION_C50_R27 "0.1.0-dev.C50.r27"
#define MD_INPUT_VERSION_C50_R28 "0.1.0-dev.C50.r28"
#define MD_INPUT_VERSION_C50_R29 "0.1.0-dev.C50.r29"
#define MD_INPUT_VERSION_C50_R30 "0.1.0-dev.C50.r30"
#define MD_INPUT_VERSION_C50_R31 "0.1.0-dev.C50.r31"
#define MD_INPUT_VERSION_C50_R32 "0.1.0-dev.C50.r32"
#define MD_INPUT_VERSION_C50_R33 "0.1.0-dev.C50.r33"
#define MD_INPUT_VERSION_C50_R34 "0.1.0-dev.C50.r34"
#define MD_INPUT_VERSION_C50_R35 "0.1.0-dev.C50.r35"
#define MD_INPUT_VERSION_C50_R36 "0.1.0-dev.C50.r36"
#define MD_INPUT_VERSION_C50_R37 "0.1.0-dev.C50.r37"
#define MD_INPUT_VERSION_C50_R38 "0.1.0-dev.C50.r38"
#define MD_INPUT_VERSION_C50_R39 "0.1.0-dev.C50.r39"
#define MD_INPUT_VERSION_C50_R40 "0.1.0-dev.C50.r40"
#define MD_INPUT_VERSION_C50_R41 "0.1.0-dev.C50.r41"
#define MD_INPUT_VERSION_C70_R1 "0.1.0-dev.C70.r1"
#define MD_INPUT_VERSION_C70_R2 "0.1.0-dev.C70.r2"
#define MD_INPUT_VERSION_C70_R3 "0.1.0-dev.C70.r3"
#define MD_INPUT_VERSION_C70_R7 "0.1.0-dev.C70.r7"
#define MD_INPUT_VERSION_C70_R8 "0.1.0-dev.C70.r8"
#define MD_INPUT_VERSION_C70_R9 "0.1.0-dev.C70.r9"
#define MD_INPUT_VERSION_C70_R10 "0.1.0-dev.C70.r10"
#define MD_INPUT_VERSION_C70_R11 "0.1.0-dev.C70.r11"
#define MD_INPUT_VERSION_C70_R12 "0.1.0-dev.C70.r12"
#define MD_INPUT_VERSION_C70_R13 "0.1.0-dev.C70.r13"
#define MD_INPUT_VERSION_C70_R14 "0.1.0-dev.C70.r14"
#define MD_INPUT_VERSION_C70_R15 "0.1.0-dev.C70.r15"
#define MD_INPUT_VERSION_C70_R16 "0.1.0-dev.C70.r16"
#define MD_INPUT_VERSION_C70_R17 "0.1.0-dev.C70.r17"
#define MD_INPUT_VERSION_C70_R18 "0.1.0-dev.C70.r18"
#define MD_INPUT_VERSION_C70_R19 "0.1.0-dev.C70.r19"
#define MD_INPUT_VERSION_C70_R20 "0.1.0-dev.C70.r20"
#define MD_INPUT_VERSION_C70_R21 "0.1.0-dev.C70.r21"
#define MD_INPUT_VERSION_C70_R22 "0.1.0-dev.C70.r22"
#define MD_INPUT_VERSION_C70_R23 "0.1.0-dev.C70.r23"
#define MD_INPUT_VERSION_C70_R24 "0.1.0-dev.C70.r24"
#define MD_INPUT_VERSION_C70_R25 "0.1.0-dev.C70.r25"
#define MD_INPUT_VERSION_C70_R26 "0.1.0-dev.C70.r26"
#define MD_INPUT_VERSION_C70_R27 "0.1.0-dev.C70.r27"
#define MD_INPUT_VERSION_C70_R28 "0.1.0-dev.C70.r28"
#define MD_INPUT_VERSION_C70_R29 "0.1.0-dev.C70.r29"
#define MD_INPUT_VERSION_C70_R30 "0.1.0-dev.C70.r30"
#define MD_INPUT_VERSION_C70_R31 "0.1.0-dev.C70.r31"
#define MD_INPUT_VERSION_C70_R32 "0.1.0-dev.C70.r32"
#define MD_INPUT_VERSION_C70_R33 "0.1.0-dev.C70.r33"
#define MD_INPUT_VERSION_C70_R34 "0.1.0-dev.C70.r34"
#define MD_INPUT_VERSION_C70_R35 "0.1.0-dev.C70.r35"
#define MD_INPUT_VERSION_C70_R36 "0.1.0-dev.C70.r36"
#define MD_INPUT_VERSION_C70_R37 "0.1.0-dev.C70.r37"
#define MD_INPUT_VERSION_C70_R39 "0.1.0-dev.C70.r39"
#define MD_INPUT_VERSION_C70_R40 "0.1.0-dev.C70.r40"
#define MD_INPUT_VERSION_C70_R41 "0.1.0-dev.C70.r41"
#define MD_INPUT_VERSION_C70_R42 "0.1.0-dev.C70.r42"
#define MD_INPUT_VERSION_C70_R43 "0.1.0-dev.C70.r43"
#define MD_INPUT_VERSION_C70_R44 "0.1.0-dev.C70.r44"
#define MD_INPUT_VERSION_C70_R45 "0.1.0-dev.C70.r45"
#define MD_INPUT_VERSION_C70_R46 "0.1.0-dev.C70.r46"
#define MD_INPUT_VERSION_C70_R47 "0.1.0-dev.C70.r47"
#define MD_INPUT_VERSION_C70_R48 "0.1.0-dev.C70.r48"
#define MD_INPUT_VERSION_C70_R49 "0.1.0-dev.C70.r49"
#define MD_INPUT_VERSION_C70_R50 "0.1.0-dev.C70.r50"
#define MD_INPUT_VERSION_C70_R51 "0.1.0-dev.C70.r51"
#define MD_INPUT_VERSION_C70_R52 "0.1.0-dev.C70.r52"
#define MD_INPUT_VERSION_C70_R54 "0.1.0-dev.C70.r54"
#define MD_INPUT_VERSION_C70_R55 "0.1.0-dev.C70.r55"
#define MD_INPUT_VERSION_C70_R57 "0.1.0-dev.C70.r57"
#define MD_INPUT_VERSION_C70_R59 "0.1.0-dev.C70.r59"
#define MD_INPUT_VERSION_C70_R60 "0.1.0-dev.C70.r60"
#define MD_INPUT_VERSION_C70_R61 "0.1.0-dev.C70.r61"
#define MD_INPUT_VERSION_C70_R62 "0.1.0-dev.C70.r62"
#define MD_INPUT_VERSION_C70_R63 "0.1.0-dev.C70.r63"
#define MD_INPUT_VERSION_C70_R64 "0.1.0-dev.C70.r64"
#define MD_INPUT_VERSION_C70_R65 "0.1.0-dev.C70.r65"
#define MD_INPUT_VERSION_C70_R66 "0.1.0-dev.C70.r66"
#define MD_INPUT_VERSION_C70_R67 "0.1.0-dev.C70.r67"
#define MD_INPUT_VERSION_C70_R68 "0.1.0-dev.C70.r68"
#define MD_INPUT_VERSION_C70_R69 "0.1.0-dev.C70.r69"
#define MD_INPUT_VERSION_C70_R70 "0.1.0-dev.C70.r70"
#define MD_INPUT_VERSION_C70_R71 "0.1.0-dev.C70.r71"
#define MD_INPUT_VERSION_C70_R72 "0.1.0-dev.C70.r72"
#define MD_INPUT_VERSION_C70_R73 "0.1.0-dev.C70.r73"
#define MD_INPUT_VERSION_C70_R74 "0.1.0-dev.C70.r74"
#define MD_INPUT_VERSION_C70_R75 "0.1.0-dev.C70.r75"
#define MD_INPUT_VERSION_C70_R76 "0.1.0-dev.C70.r76"
#define MD_INPUT_VERSION_C70_R77 "0.1.0-dev.C70.r77"
#define MD_INPUT_VERSION_C70_R78 "0.1.0-dev.C70.r78"
#define MD_INPUT_VERSION_C70_R79 "0.1.0-dev.C70.r79"
#define MD_INPUT_VERSION_C70_R80 "0.1.0-dev.C70.r80"
#define MD_INPUT_VERSION_C70_R81 "0.1.0-dev.C70.r81"
#define MD_INPUT_VERSION_C70_R82 "0.1.0-dev.C70.r82"
#define MD_INPUT_VERSION_C70_R83 "0.1.0-dev.C70.r83"
#define MD_INPUT_VERSION_C70_R84 "0.1.0-dev.C70.r84"
#define MD_INPUT_VERSION_C70_R85 "0.1.0-dev.C70.r85"
#define MD_INPUT_VERSION_C70_R86 "0.1.0-dev.C70.r86"
#define MD_INPUT_VERSION_C70_R87 "0.1.0-dev.C70.r87"
#define MD_INPUT_VERSION_C70_R88 "0.1.0-dev.C70.r88"
#define MD_INPUT_VERSION_C70_R89 "0.1.0-dev.C70.r89"
#define MD_INPUT_VERSION_C70_R90 "0.1.0-dev.C70.r90"
#define MD_INPUT_VERSION_C70_R91 "0.1.0-dev.C70.r91"
#define MD_INPUT_VERSION_C70_R92 "0.1.0-dev.C70.r92"
#define MD_INPUT_VERSION_C70_R93 "0.1.0-dev.C70.r93"
#define MD_INPUT_VERSION_C70_R94 "0.1.0-dev.C70.r94"
#define MD_INPUT_VERSION_C70_R95 "0.1.0-dev.C70.r95"
#define MD_INPUT_VERSION_C70_R96 "0.1.0-dev.C70.r96"
#define MD_INPUT_VERSION_C70_R97 "0.1.0-dev.C70.r97"
#define MD_INPUT_VERSION_C70_R98 "0.1.0-dev.C70.r98"
#define MD_INPUT_VERSION_C70_R99 "0.1.0-dev.C70.r99"
#define MD_INPUT_VERSION_C70_R100 "0.1.0-dev.C70.r100"
#define MD_INPUT_VERSION_C70_R6 "0.1.0-dev.C70.r6"
#define MD_INPUT_VERSION_C70_R5 "0.1.0-dev.C70.r5"
#define MD_INPUT_VERSION_C70_R4 "0.1.0-dev.C70.r4"

typedef enum {
    MD_INPUT_LEGACY, MD_INPUT_C40_R1, MD_INPUT_C40_R2,
    MD_INPUT_C50_R1, MD_INPUT_C50_R2, MD_INPUT_C50_R3, MD_INPUT_C50_R4, MD_INPUT_C50_R5,
    MD_INPUT_C50_R6, MD_INPUT_C50_R7, MD_INPUT_C50_R8, MD_INPUT_C50_R9, MD_INPUT_C50_R10, MD_INPUT_C50_R11, MD_INPUT_C50_R12, MD_INPUT_C50_R13, MD_INPUT_C50_R14,
    MD_INPUT_C50_R15, MD_INPUT_C50_R16, MD_INPUT_C50_R17, MD_INPUT_C50_R18, MD_INPUT_C50_R19,
    MD_INPUT_C50_R20, MD_INPUT_C50_R21, MD_INPUT_C50_R22, MD_INPUT_C50_R23, MD_INPUT_C50_R24, MD_INPUT_C50_R25, MD_INPUT_C50_R26, MD_INPUT_C50_R27, MD_INPUT_C50_R28, MD_INPUT_C50_R29, MD_INPUT_C50_R30, MD_INPUT_C50_R31, MD_INPUT_C50_R32, MD_INPUT_C50_R33, MD_INPUT_C50_R34, MD_INPUT_C50_R35, MD_INPUT_C50_R36, MD_INPUT_C50_R37, MD_INPUT_C50_R38, MD_INPUT_C50_R39, MD_INPUT_C50_R40, MD_INPUT_C50_R41, MD_INPUT_C70_R1, MD_INPUT_C70_R2, MD_INPUT_C70_R3, MD_INPUT_C70_R4, MD_INPUT_C70_R5, MD_INPUT_C70_R6, MD_INPUT_C70_R7, MD_INPUT_C70_R8, MD_INPUT_C70_R9, MD_INPUT_C70_R10, MD_INPUT_C70_R11, MD_INPUT_C70_R12, MD_INPUT_C70_R13, MD_INPUT_C70_R14, MD_INPUT_C70_R15, MD_INPUT_C70_R16, MD_INPUT_C70_R17, MD_INPUT_C70_R18, MD_INPUT_C70_R19, MD_INPUT_C70_R20,
    MD_INPUT_C70_R21,
    MD_INPUT_C70_R22,
    MD_INPUT_C70_R23,
    MD_INPUT_C70_R24,
    MD_INPUT_C70_R25,
    MD_INPUT_C70_R26,
    MD_INPUT_C70_R27,
    MD_INPUT_C70_R28, MD_INPUT_C70_R29, MD_INPUT_C70_R30, MD_INPUT_C70_R31, MD_INPUT_C70_R32, MD_INPUT_C70_R33, MD_INPUT_C70_R34, MD_INPUT_C70_R35, MD_INPUT_C70_R36, MD_INPUT_C70_R37, MD_INPUT_C70_R39, MD_INPUT_C70_R40, MD_INPUT_C70_R41, MD_INPUT_C70_R42,
    MD_INPUT_C70_R43, MD_INPUT_C70_R44, MD_INPUT_C70_R45, MD_INPUT_C70_R46, MD_INPUT_C70_R47, MD_INPUT_C70_R48,
    MD_INPUT_C70_R49, MD_INPUT_C70_R50, MD_INPUT_C70_R51, MD_INPUT_C70_R52, MD_INPUT_C70_R54, MD_INPUT_C70_R55, MD_INPUT_C70_R57, MD_INPUT_C70_R59, MD_INPUT_C70_R60, MD_INPUT_C70_R61, MD_INPUT_C70_R62, MD_INPUT_C70_R63, MD_INPUT_C70_R64, MD_INPUT_C70_R65, MD_INPUT_C70_R66, MD_INPUT_C70_R67, MD_INPUT_C70_R68, MD_INPUT_C70_R69, MD_INPUT_C70_R70, MD_INPUT_C70_R71, MD_INPUT_C70_R72, MD_INPUT_C70_R73, MD_INPUT_C70_R74, MD_INPUT_C70_R75, MD_INPUT_C70_R76, MD_INPUT_C70_R77, MD_INPUT_C70_R78, MD_INPUT_C70_R79, MD_INPUT_C70_R80, MD_INPUT_C70_R81, MD_INPUT_C70_R82, MD_INPUT_C70_R83, MD_INPUT_C70_R84, MD_INPUT_C70_R85, MD_INPUT_C70_R86, MD_INPUT_C70_R87, MD_INPUT_C70_R88, MD_INPUT_C70_R89, MD_INPUT_C70_R90, MD_INPUT_C70_R91, MD_INPUT_C70_R92, MD_INPUT_C70_R93, MD_INPUT_C70_R94, MD_INPUT_C70_R95, MD_INPUT_C70_R96, MD_INPUT_C70_R97, MD_INPUT_C70_R98, MD_INPUT_C70_R99, MD_INPUT_C70_R100
} MdInputGrammar;

MdInputGrammar md_input_grammar_from_version(const char *version);

MdStatus md_input_prepare_version(const MdScope *scope, size_t turn, const char *source, size_t n,
                                  bool structured, MdInputGrammar grammar, const char *presentation_locale, MdInput *input);
MdStatus md_input_prepare_version_with_context(const MdScope *scope, size_t turn, const char *source, size_t n,
                                               bool structured, MdInputGrammar grammar,
                                               const char *presentation_locale,
                                               const char *previous_judgment, MdInput *input);
MdStatus md_input_prepare_document(const MdScope *scope, size_t turn, const char *label, const char *citation,
                                   const char *source, size_t n, const MdDocumentProjection *projection,
                                   MdInputGrammar grammar, MdInput *input);
MdStatus md_input_prepare_document_with_confidence(const MdScope *scope, size_t turn, const char *label,
                                                   const char *citation, const char *source, size_t n,
                                                   const MdDocumentProjection *projection,
                                                   const unsigned *confidence, MdInputGrammar grammar,
                                                   MdInput *input);

#endif
