#include "input.h"
#include "../core/special_math.h"
#include "web_catalog.h"
#include "surface.h"
#include "../core/document.h"
#include "../core/language.h"
#include "../core/lexicon.h"
#include "../core/senses.h"
#include "../core/web_query.h"

#include <stdio.h>
#include <string.h>

static unsigned grammar_revision(MdInputGrammar grammar);

static const char *const input_versions[] = {
    [MD_INPUT_C40_R1] = MD_INPUT_VERSION,
    [MD_INPUT_C40_R2] = MD_INPUT_VERSION_R2,
    [MD_INPUT_C50_R1] = MD_INPUT_VERSION_C50,
    [MD_INPUT_C50_R2] = MD_INPUT_VERSION_C50_R2,
    [MD_INPUT_C50_R3] = MD_INPUT_VERSION_C50_R3,
    [MD_INPUT_C50_R4] = MD_INPUT_VERSION_C50_R4,
    [MD_INPUT_C50_R5] = MD_INPUT_VERSION_C50_R5,
    [MD_INPUT_C50_R6] = MD_INPUT_VERSION_C50_R6,
    [MD_INPUT_C50_R7] = MD_INPUT_VERSION_C50_R7,
    [MD_INPUT_C50_R8] = MD_INPUT_VERSION_C50_R8,
    [MD_INPUT_C50_R9] = MD_INPUT_VERSION_C50_R9,
    [MD_INPUT_C50_R10] = MD_INPUT_VERSION_C50_R10,
    [MD_INPUT_C50_R11] = MD_INPUT_VERSION_C50_R11,
    [MD_INPUT_C50_R12] = MD_INPUT_VERSION_C50_R12,
    [MD_INPUT_C50_R13] = MD_INPUT_VERSION_C50_R13,
    [MD_INPUT_C50_R14] = MD_INPUT_VERSION_C50_R14,
    [MD_INPUT_C50_R15] = MD_INPUT_VERSION_C50_R15,
    [MD_INPUT_C50_R16] = MD_INPUT_VERSION_C50_R16,
    [MD_INPUT_C50_R17] = MD_INPUT_VERSION_C50_R17,
    [MD_INPUT_C50_R18] = MD_INPUT_VERSION_C50_R18,
    [MD_INPUT_C50_R19] = MD_INPUT_VERSION_C50_R19,
    [MD_INPUT_C50_R20] = MD_INPUT_VERSION_C50_R20,
    [MD_INPUT_C50_R21] = MD_INPUT_VERSION_C50_R21,
    [MD_INPUT_C50_R22] = MD_INPUT_VERSION_C50_R22,
    [MD_INPUT_C50_R23] = MD_INPUT_VERSION_C50_R23,
    [MD_INPUT_C50_R24] = MD_INPUT_VERSION_C50_R24,
    [MD_INPUT_C50_R25] = MD_INPUT_VERSION_C50_R25,
    [MD_INPUT_C50_R26] = MD_INPUT_VERSION_C50_R26,
    [MD_INPUT_C50_R27] = MD_INPUT_VERSION_C50_R27,
    [MD_INPUT_C50_R28] = MD_INPUT_VERSION_C50_R28,
    [MD_INPUT_C50_R29] = MD_INPUT_VERSION_C50_R29,
    [MD_INPUT_C50_R30] = MD_INPUT_VERSION_C50_R30,
    [MD_INPUT_C50_R31] = MD_INPUT_VERSION_C50_R31,
    [MD_INPUT_C50_R32] = MD_INPUT_VERSION_C50_R32,
    [MD_INPUT_C50_R33] = MD_INPUT_VERSION_C50_R33,
    [MD_INPUT_C50_R34] = MD_INPUT_VERSION_C50_R34,
    [MD_INPUT_C50_R35] = MD_INPUT_VERSION_C50_R35,
    [MD_INPUT_C50_R36] = MD_INPUT_VERSION_C50_R36,
    [MD_INPUT_C50_R37] = MD_INPUT_VERSION_C50_R37,
    [MD_INPUT_C50_R38] = MD_INPUT_VERSION_C50_R38,
    [MD_INPUT_C50_R39] = MD_INPUT_VERSION_C50_R39,
    [MD_INPUT_C50_R40] = MD_INPUT_VERSION_C50_R40,
    [MD_INPUT_C50_R41] = MD_INPUT_VERSION_C50_R41,
    [MD_INPUT_C50_R42] = MD_INPUT_VERSION_C50_R42,
    [MD_INPUT_C50_R43] = MD_INPUT_VERSION_C50_R43,
    [MD_INPUT_C50_R44] = MD_INPUT_VERSION_C50_R44,
    [MD_INPUT_C50_R45] = MD_INPUT_VERSION_C50_R45,
    [MD_INPUT_C50_R46] = MD_INPUT_VERSION_C50_R46,
    [MD_INPUT_C50_R47] = MD_INPUT_VERSION_C50_R47,
    [MD_INPUT_C50_R48] = MD_INPUT_VERSION_C50_R48,
    [MD_INPUT_C50_R49] = MD_INPUT_VERSION_C50_R49,
    [MD_INPUT_C50_R50] = MD_INPUT_VERSION_C50_R50,
    [MD_INPUT_C50_R51] = MD_INPUT_VERSION_C50_R51,
    [MD_INPUT_C50_R52] = MD_INPUT_VERSION_C50_R52,
    [MD_INPUT_C50_R53] = MD_INPUT_VERSION_C50_R53,
    [MD_INPUT_C50_R54] = MD_INPUT_VERSION_C50_R54,
    [MD_INPUT_C50_R55] = MD_INPUT_VERSION_C50_R55,
    [MD_INPUT_C50_R56] = MD_INPUT_VERSION_C50_R56,
    [MD_INPUT_C50_R57] = MD_INPUT_VERSION_C50_R57,
    [MD_INPUT_C50_R58] = MD_INPUT_VERSION_C50_R58,
    [MD_INPUT_C50_R59] = MD_INPUT_VERSION_C50_R59,
    [MD_INPUT_C50_R60] = MD_INPUT_VERSION_C50_R60,
    [MD_INPUT_C50_R61] = MD_INPUT_VERSION_C50_R61,
    [MD_INPUT_C50_R62] = MD_INPUT_VERSION_C50_R62,
    [MD_INPUT_C50_R63] = MD_INPUT_VERSION_C50_R63,
    [MD_INPUT_C50_R64] = MD_INPUT_VERSION_C50_R64,
    [MD_INPUT_C50_R65] = MD_INPUT_VERSION_C50_R65,
    [MD_INPUT_C50_R66] = MD_INPUT_VERSION_C50_R66,
    [MD_INPUT_C50_R67] = MD_INPUT_VERSION_C50_R67,
    [MD_INPUT_C50_R68] = MD_INPUT_VERSION_C50_R68,
    [MD_INPUT_C50_R69] = MD_INPUT_VERSION_C50_R69,
    [MD_INPUT_C50_R70] = MD_INPUT_VERSION_C50_R70,
    [MD_INPUT_C50_R71] = MD_INPUT_VERSION_C50_R71,
    [MD_INPUT_C50_R72] = MD_INPUT_VERSION_C50_R72,
    [MD_INPUT_C50_R73] = MD_INPUT_VERSION_C50_R73,
    [MD_INPUT_C50_R74] = MD_INPUT_VERSION_C50_R74,
    [MD_INPUT_C50_R75] = MD_INPUT_VERSION_C50_R75,
    [MD_INPUT_C50_R76] = MD_INPUT_VERSION_C50_R76,
    [MD_INPUT_C50_R77] = MD_INPUT_VERSION_C50_R77,
    [MD_INPUT_C50_R78] = MD_INPUT_VERSION_C50_R78,
    [MD_INPUT_C50_R79] = MD_INPUT_VERSION_C50_R79,
    [MD_INPUT_C50_R80] = MD_INPUT_VERSION_C50_R80,
    [MD_INPUT_C50_R81] = MD_INPUT_VERSION_C50_R81,
    [MD_INPUT_C50_R82] = MD_INPUT_VERSION_C50_R82,
    [MD_INPUT_C50_R83] = MD_INPUT_VERSION_C50_R83,
    [MD_INPUT_C50_R84] = MD_INPUT_VERSION_C50_R84,
    [MD_INPUT_C50_R85] = MD_INPUT_VERSION_C50_R85,
    [MD_INPUT_C50_R86] = MD_INPUT_VERSION_C50_R86,
    [MD_INPUT_C50_R87] = MD_INPUT_VERSION_C50_R87,
    [MD_INPUT_C50_R88] = MD_INPUT_VERSION_C50_R88,
    [MD_INPUT_C50_R89] = MD_INPUT_VERSION_C50_R89,
    [MD_INPUT_C50_R90] = MD_INPUT_VERSION_C50_R90,
    [MD_INPUT_C50_R91] = MD_INPUT_VERSION_C50_R91,
    [MD_INPUT_C50_R92] = MD_INPUT_VERSION_C50_R92,
    [MD_INPUT_C50_R93] = MD_INPUT_VERSION_C50_R93,
    [MD_INPUT_C50_R94] = MD_INPUT_VERSION_C50_R94,
    [MD_INPUT_C50_R95] = MD_INPUT_VERSION_C50_R95,
    [MD_INPUT_C50_R96] = MD_INPUT_VERSION_C50_R96,
    [MD_INPUT_C50_R97] = MD_INPUT_VERSION_C50_R97,
    [MD_INPUT_C50_R98] = MD_INPUT_VERSION_C50_R98,
    [MD_INPUT_C70_R1] = MD_INPUT_VERSION_C70_R1,
    [MD_INPUT_C70_R2] = MD_INPUT_VERSION_C70_R2,
    [MD_INPUT_C70_R3] = MD_INPUT_VERSION_C70_R3,
    [MD_INPUT_C70_R4] = MD_INPUT_VERSION_C70_R4,
    [MD_INPUT_C70_R5] = MD_INPUT_VERSION_C70_R5,
    [MD_INPUT_C70_R6] = MD_INPUT_VERSION_C70_R6,
    [MD_INPUT_C70_R7] = MD_INPUT_VERSION_C70_R7,
    [MD_INPUT_C70_R8] = MD_INPUT_VERSION_C70_R8,
    [MD_INPUT_C70_R9] = MD_INPUT_VERSION_C70_R9,
    [MD_INPUT_C70_R10] = MD_INPUT_VERSION_C70_R10,
    [MD_INPUT_C70_R11] = MD_INPUT_VERSION_C70_R11,
    [MD_INPUT_C70_R12] = MD_INPUT_VERSION_C70_R12,
    [MD_INPUT_C70_R13] = MD_INPUT_VERSION_C70_R13,
    [MD_INPUT_C70_R14] = MD_INPUT_VERSION_C70_R14,
    [MD_INPUT_C70_R15] = MD_INPUT_VERSION_C70_R15,
    [MD_INPUT_C70_R16] = MD_INPUT_VERSION_C70_R16,
    [MD_INPUT_C70_R17] = MD_INPUT_VERSION_C70_R17,
    [MD_INPUT_C70_R18] = MD_INPUT_VERSION_C70_R18,
    [MD_INPUT_C70_R19] = MD_INPUT_VERSION_C70_R19,
    [MD_INPUT_C70_R20] = MD_INPUT_VERSION_C70_R20,
    [MD_INPUT_C70_R21] = MD_INPUT_VERSION_C70_R21,
    [MD_INPUT_C70_R22] = MD_INPUT_VERSION_C70_R22,
    [MD_INPUT_C70_R23] = MD_INPUT_VERSION_C70_R23,
    [MD_INPUT_C70_R24] = MD_INPUT_VERSION_C70_R24,
    [MD_INPUT_C70_R25] = MD_INPUT_VERSION_C70_R25,
    [MD_INPUT_C70_R26] = MD_INPUT_VERSION_C70_R26,
    [MD_INPUT_C70_R27] = MD_INPUT_VERSION_C70_R27,
    [MD_INPUT_C70_R28] = MD_INPUT_VERSION_C70_R28,
    [MD_INPUT_C70_R29] = MD_INPUT_VERSION_C70_R29,
    [MD_INPUT_C70_R30] = MD_INPUT_VERSION_C70_R30,
    [MD_INPUT_C70_R31] = MD_INPUT_VERSION_C70_R31,
    [MD_INPUT_C70_R32] = MD_INPUT_VERSION_C70_R32,
    [MD_INPUT_C70_R33] = MD_INPUT_VERSION_C70_R33,
    [MD_INPUT_C70_R34] = MD_INPUT_VERSION_C70_R34,
    [MD_INPUT_C70_R35] = MD_INPUT_VERSION_C70_R35,
    [MD_INPUT_C70_R36] = MD_INPUT_VERSION_C70_R36,
    [MD_INPUT_C70_R37] = MD_INPUT_VERSION_C70_R37,
    [MD_INPUT_C70_R39] = MD_INPUT_VERSION_C70_R39,
    [MD_INPUT_C70_R40] = MD_INPUT_VERSION_C70_R40,
    [MD_INPUT_C70_R41] = MD_INPUT_VERSION_C70_R41,
    [MD_INPUT_C70_R42] = MD_INPUT_VERSION_C70_R42,
    [MD_INPUT_C70_R43] = MD_INPUT_VERSION_C70_R43,
    [MD_INPUT_C70_R44] = MD_INPUT_VERSION_C70_R44,
    [MD_INPUT_C70_R45] = MD_INPUT_VERSION_C70_R45,
    [MD_INPUT_C70_R46] = MD_INPUT_VERSION_C70_R46,
    [MD_INPUT_C70_R47] = MD_INPUT_VERSION_C70_R47,
    [MD_INPUT_C70_R48] = MD_INPUT_VERSION_C70_R48,
    [MD_INPUT_C70_R49] = MD_INPUT_VERSION_C70_R49,
    [MD_INPUT_C70_R50] = MD_INPUT_VERSION_C70_R50,
    [MD_INPUT_C70_R51] = MD_INPUT_VERSION_C70_R51,
    [MD_INPUT_C70_R52] = MD_INPUT_VERSION_C70_R52,
    [MD_INPUT_C70_R54] = MD_INPUT_VERSION_C70_R54,
    [MD_INPUT_C70_R55] = MD_INPUT_VERSION_C70_R55,
    [MD_INPUT_C70_R57] = MD_INPUT_VERSION_C70_R57,
    [MD_INPUT_C70_R59] = MD_INPUT_VERSION_C70_R59,
    [MD_INPUT_C70_R60] = MD_INPUT_VERSION_C70_R60,
    [MD_INPUT_C70_R61] = MD_INPUT_VERSION_C70_R61,
    [MD_INPUT_C70_R62] = MD_INPUT_VERSION_C70_R62,
    [MD_INPUT_C70_R63] = MD_INPUT_VERSION_C70_R63,
    [MD_INPUT_C70_R64] = MD_INPUT_VERSION_C70_R64,
    [MD_INPUT_C70_R65] = MD_INPUT_VERSION_C70_R65,
    [MD_INPUT_C70_R66] = MD_INPUT_VERSION_C70_R66,
    [MD_INPUT_C70_R67] = MD_INPUT_VERSION_C70_R67,
    [MD_INPUT_C70_R68] = MD_INPUT_VERSION_C70_R68,
    [MD_INPUT_C70_R69] = MD_INPUT_VERSION_C70_R69,
    [MD_INPUT_C70_R70] = MD_INPUT_VERSION_C70_R70,
    [MD_INPUT_C70_R71] = MD_INPUT_VERSION_C70_R71,
    [MD_INPUT_C70_R72] = MD_INPUT_VERSION_C70_R72,
    [MD_INPUT_C70_R73] = MD_INPUT_VERSION_C70_R73,
    [MD_INPUT_C70_R74] = MD_INPUT_VERSION_C70_R74,
    [MD_INPUT_C70_R75] = MD_INPUT_VERSION_C70_R75,
    [MD_INPUT_C70_R76] = MD_INPUT_VERSION_C70_R76,
    [MD_INPUT_C70_R77] = MD_INPUT_VERSION_C70_R77,
    [MD_INPUT_C70_R78] = MD_INPUT_VERSION_C70_R78,
    [MD_INPUT_C70_R79] = MD_INPUT_VERSION_C70_R79,
    [MD_INPUT_C70_R80] = MD_INPUT_VERSION_C70_R80,
    [MD_INPUT_C70_R81] = MD_INPUT_VERSION_C70_R81,
    [MD_INPUT_C70_R82] = MD_INPUT_VERSION_C70_R82,
    [MD_INPUT_C70_R83] = MD_INPUT_VERSION_C70_R83,
    [MD_INPUT_C70_R84] = MD_INPUT_VERSION_C70_R84,
    [MD_INPUT_C70_R85] = MD_INPUT_VERSION_C70_R85,
    [MD_INPUT_C70_R86] = MD_INPUT_VERSION_C70_R86,
    [MD_INPUT_C70_R87] = MD_INPUT_VERSION_C70_R87,
    [MD_INPUT_C70_R88] = MD_INPUT_VERSION_C70_R88,
    [MD_INPUT_C70_R89] = MD_INPUT_VERSION_C70_R89,
    [MD_INPUT_C70_R90] = MD_INPUT_VERSION_C70_R90,
    [MD_INPUT_C70_R91] = MD_INPUT_VERSION_C70_R91,
    [MD_INPUT_C70_R92] = MD_INPUT_VERSION_C70_R92,
    [MD_INPUT_C70_R93] = MD_INPUT_VERSION_C70_R93,
    [MD_INPUT_C70_R94] = MD_INPUT_VERSION_C70_R94,
    [MD_INPUT_C70_R95] = MD_INPUT_VERSION_C70_R95,
    [MD_INPUT_C70_R96] = MD_INPUT_VERSION_C70_R96,
    [MD_INPUT_C70_R97] = MD_INPUT_VERSION_C70_R97,
    [MD_INPUT_C70_R98] = MD_INPUT_VERSION_C70_R98,
    [MD_INPUT_C70_R99] = MD_INPUT_VERSION_C70_R99,
    [MD_INPUT_C70_R100] = MD_INPUT_VERSION_C70_R100,
    [MD_INPUT_C70_R101] = MD_INPUT_VERSION_C70_R101,
    [MD_INPUT_C70_R102] = MD_INPUT_VERSION_C70_R102,
    [MD_INPUT_C70_R103] = MD_INPUT_VERSION_C70_R103,
    [MD_INPUT_C70_R104] = MD_INPUT_VERSION_C70_R104,
    [MD_INPUT_C70_R105] = MD_INPUT_VERSION_C70_R105,
    [MD_INPUT_C70_R106] = MD_INPUT_VERSION_C70_R106,
    [MD_INPUT_C70_R107] = MD_INPUT_VERSION_C70_R107,
    [MD_INPUT_C70_R108] = MD_INPUT_VERSION_C70_R108,
    [MD_INPUT_C70_R109] = MD_INPUT_VERSION_C70_R109,
    [MD_INPUT_C70_R110] = MD_INPUT_VERSION_C70_R110,
    [MD_INPUT_C70_R111] = MD_INPUT_VERSION_C70_R111,
    [MD_INPUT_C70_R112] = MD_INPUT_VERSION_C70_R112,
    [MD_INPUT_C70_R113] = MD_INPUT_VERSION_C70_R113,
    [MD_INPUT_C70_R114] = MD_INPUT_VERSION_C70_R114,
    [MD_INPUT_C70_R115] = MD_INPUT_VERSION_C70_R115,
    [MD_INPUT_C70_R116] = MD_INPUT_VERSION_C70_R116,
    [MD_INPUT_C70_R117] = MD_INPUT_VERSION_C70_R117,
    [MD_INPUT_C70_R118] = MD_INPUT_VERSION_C70_R118,
    [MD_INPUT_C70_R119] = MD_INPUT_VERSION_C70_R119,
    [MD_INPUT_C70_R120] = MD_INPUT_VERSION_C70_R120,
    [MD_INPUT_C70_R121] = MD_INPUT_VERSION_C70_R121,
    [MD_INPUT_C70_R122] = MD_INPUT_VERSION_C70_R122,
    [MD_INPUT_C70_R123] = MD_INPUT_VERSION_C70_R123,
    [MD_INPUT_C70_R124] = MD_INPUT_VERSION_C70_R124,
    [MD_INPUT_C70_R125] = MD_INPUT_VERSION_C70_R125,
    [MD_INPUT_C70_R126] = MD_INPUT_VERSION_C70_R126,
    [MD_INPUT_C70_R127] = MD_INPUT_VERSION_C70_R127,
    [MD_INPUT_C70_R128] = MD_INPUT_VERSION_C70_R128,
    [MD_INPUT_C70_R129] = MD_INPUT_VERSION_C70_R129,
    [MD_INPUT_C70_R130] = MD_INPUT_VERSION_C70_R130,
    [MD_INPUT_C70_R131] = MD_INPUT_VERSION_C70_R131,
    [MD_INPUT_C70_R132] = MD_INPUT_VERSION_C70_R132,
    [MD_INPUT_C70_R133] = MD_INPUT_VERSION_C70_R133,
    [MD_INPUT_C70_R137] = MD_INPUT_VERSION_C70_R137,
    [MD_INPUT_C70_R138] = MD_INPUT_VERSION_C70_R138,
    [MD_INPUT_C70_R139] = MD_INPUT_VERSION_C70_R139,
    [MD_INPUT_C70_R140] = MD_INPUT_VERSION_C70_R140,
    [MD_INPUT_C70_R141] = MD_INPUT_VERSION_C70_R141,
    [MD_INPUT_C70_R142] = MD_INPUT_VERSION_C70_R142,
    [MD_INPUT_C70_R143] = MD_INPUT_VERSION_C70_R143,
    [MD_INPUT_C70_R144] = MD_INPUT_VERSION_C70_R144,
    [MD_INPUT_C70_R145] = MD_INPUT_VERSION_C70_R145,
    [MD_INPUT_C70_R146] = MD_INPUT_VERSION_C70_R146,
    [MD_INPUT_C70_R147] = MD_INPUT_VERSION_C70_R147,
    [MD_INPUT_C70_R148] = MD_INPUT_VERSION_C70_R148,
    [MD_INPUT_C70_R149] = MD_INPUT_VERSION_C70_R149,
    [MD_INPUT_C70_R150] = MD_INPUT_VERSION_C70_R150,
    [MD_INPUT_C70_R151] = MD_INPUT_VERSION_C70_R151,
    [MD_INPUT_C70_R152] = MD_INPUT_VERSION_C70_R152,
    [MD_INPUT_C70_R153] = MD_INPUT_VERSION_C70_R153,
    [MD_INPUT_C70_R154] = MD_INPUT_VERSION_C70_R154,
    [MD_INPUT_C70_R155] = MD_INPUT_VERSION_C70_R155,
    [MD_INPUT_C70_R156] = MD_INPUT_VERSION_C70_R156,
    [MD_INPUT_C70_R157] = MD_INPUT_VERSION_C70_R157,
    [MD_INPUT_C70_R158] = MD_INPUT_VERSION_C70_R158,
    [MD_INPUT_C70_R159] = MD_INPUT_VERSION_C70_R159,
    [MD_INPUT_C70_R160] = MD_INPUT_VERSION_C70_R160,
    [MD_INPUT_C70_R161] = MD_INPUT_VERSION_C70_R161,
    [MD_INPUT_C70_R162] = MD_INPUT_VERSION_C70_R162,
    [MD_INPUT_C70_R163] = MD_INPUT_VERSION_C70_R163,
    [MD_INPUT_C70_R164] = MD_INPUT_VERSION_C70_R164,
    [MD_INPUT_C70_R165] = MD_INPUT_VERSION_C70_R165,
    [MD_INPUT_C70_R166] = MD_INPUT_VERSION_C70_R166,
    [MD_INPUT_C70_R167] = MD_INPUT_VERSION_C70_R167,
    [MD_INPUT_C70_R168] = MD_INPUT_VERSION_C70_R168,
    [MD_INPUT_C70_R169] = MD_INPUT_VERSION_C70_R169,
    [MD_INPUT_C70_R170] = MD_INPUT_VERSION_C70_R170,
    [MD_INPUT_C70_R171] = MD_INPUT_VERSION_C70_R171,
    [MD_INPUT_C70_R172] = MD_INPUT_VERSION_C70_R172,
    [MD_INPUT_C70_R173] = MD_INPUT_VERSION_C70_R173,
    [MD_INPUT_C70_R174] = MD_INPUT_VERSION_C70_R174,
    [MD_INPUT_C70_R175] = MD_INPUT_VERSION_C70_R175,
    [MD_INPUT_C70_R176] = MD_INPUT_VERSION_C70_R176,
    [MD_INPUT_C70_R177] = MD_INPUT_VERSION_C70_R177,
    [MD_INPUT_C70_R178] = MD_INPUT_VERSION_C70_R178,
    [MD_INPUT_C70_R220] = MD_INPUT_VERSION_C70_R220,
    [MD_INPUT_C70_R221] = MD_INPUT_VERSION_C70_R221,
    [MD_INPUT_C70_R222] = MD_INPUT_VERSION_C70_R222,
    [MD_INPUT_C70_R223] = MD_INPUT_VERSION_C70_R223,
    [MD_INPUT_C70_R224] = MD_INPUT_VERSION_C70_R224,
    [MD_INPUT_C70_R225] = MD_INPUT_VERSION_C70_R225,
    [MD_INPUT_C70_R226] = MD_INPUT_VERSION_C70_R226,
    [MD_INPUT_C70_R227] = MD_INPUT_VERSION_C70_R227,
    [MD_INPUT_C70_R228] = MD_INPUT_VERSION_C70_R228,
    [MD_INPUT_C70_R229] = MD_INPUT_VERSION_C70_R229,
    [MD_INPUT_C70_R230] = MD_INPUT_VERSION_C70_R230,
};

MdInputGrammar md_input_grammar_from_version(const char *version) {
    if (version)
        for (size_t i = MD_INPUT_C40_R1; i < sizeof input_versions/sizeof *input_versions; ++i)
            if (input_versions[i] && !strcmp(version,input_versions[i])) return (MdInputGrammar)i;
    return MD_INPUT_LEGACY;
}

static bool is_space(char c) { return c == ' ' || c == '\t'; }
static bool digit(char c) { return c >= '0' && c <= '9'; }

static size_t decimal(const char *s, size_t n, size_t *p, char canonical[22]) {
    while (*p < n && is_space(s[*p])) ++*p;
    bool neg = false;
    if (*p < n && (s[*p] == '-' || s[*p] == '+')) neg = s[(*p)++] == '-';
    size_t first = *p;
    while (*p < n && digit(s[*p])) ++*p;
    if (first == *p) return 0;
    while (first < *p - 1 && s[first] == '0') ++first;
    size_t len = *p - first;
    if (len > 19) return 0;
    if (len == 1 && s[first] == '0') neg = false;
    size_t off = neg ? 1u : 0u;
    if (neg) canonical[0] = '-';
    memcpy(canonical + off, s + first, len);
    canonical[off + len] = '\0';
    return off + len;
}

/* Expression grammar for C10: two signed decimal integers and one operator.
 * Its surface syntax has no role in choosing or adopting the result. */
static const char *parse_expression(const char *s, size_t n, char left[22], char right[22]) {
    size_t p = 0;
    if (!decimal(s, n, &p, left)) return NULL;
    while (p < n && is_space(s[p])) ++p;
    if (p == n) return NULL;
    const char *op;
    switch (s[p++]) {
        case '+': op = "加算"; break;
        case '-': op = "減算"; break;
        case '*': op = "乗算"; break;
        default: return NULL;
    }
    if (!decimal(s, n, &p, right)) return NULL;
    while (p < n && is_space(s[p])) ++p;
    return p == n ? op : NULL;
}

static void write_span(MdWriter *w, const char *source, MdSurfaceSpan span) {
    md_quote_n(w, source+span.begin, span.end-span.begin);
}

static void write_surface_uint(MdWriter *w, unsigned value) {
    char number[16];
    int n=snprintf(number,sizeof number,"%u",value);
    if (n<1 || (size_t)n>=sizeof number) { w->ok=false; return; }
    md_write(w,number);
}

static void write_operand(MdWriter *w, const char *source, const MdSurfaceOperand *operand) {
    if (operand->reference.end) {
        md_write(w, "{\"種別\":\"判断参照\",\"識別\":");
        write_span(w, source, operand->reference);
    } else {
        md_write(w, "{\"種別\":\"整数\",\"値\":");
        md_quote_n(w, operand->integer, strlen(operand->integer));
    }
    md_write(w, "}");
}

static void write_relation(MdWriter *w, const char *source, const MdSurface *surface) {
    const char *relation=surface->relation_id ? surface->relation_id : "is-a";
    md_write(w, ",\"命題\":{\"関係\":");
    md_quote_n(w,relation,strlen(relation));
    md_write(w, ",\"役割\":{\"subject\":{\"種別\":\"対象\",\"識別\":");
    write_span(w, source, surface->subject);
    md_write(w, "},\"object\":{\"種別\":\"概念\",\"識別\":");
    write_span(w, source, surface->object);
    md_write(w, surface->negative_relation ? "}},\"極性\":\"否定\"}" : "}},\"極性\":\"肯定\"}");
}

static void write_constraints(MdWriter *w, const char *source, const MdSurface *surface) {
    md_write(w, "{");
    bool first = true;
    if (surface->negative_request) {
        md_write(w, "\"操作否定\":true");
        first = false;
    }
    if (surface->unresolved_condition.end) {
        if (!first) md_write(w, ",");
        md_write(w, "\"未解決条件\":");
        write_span(w, source, surface->unresolved_condition);
        first = false;
    }
    if (surface->left.unit.end || surface->right.unit.end) {
        if (!first) md_write(w, ",");
        md_write(w, "\"数量単位\":[");
        if (surface->left.unit.end) write_span(w, source, surface->left.unit);
        else md_write(w, "null");
        md_write(w, ",");
        if (surface->right.unit.end) write_span(w, source, surface->right.unit);
        else md_write(w, "null");
        md_write(w, "]");
    }
    md_write(w, "}");
}

static MdStatus prepare(const MdScope *scope, size_t turn, const char *source, size_t n,
                        bool structured, MdInputGrammar grammar, const char *recorded_version,
                        bool force_unresolved, MdInput *input) {
    MdInputProfile profile=md_input_profile(grammar);
    if (!source || n == 0 || n > (structured ? MD_RECORD_LIMIT : MD_TEXT_LIMIT) ||
        !md_utf8_valid(source, n) || memchr(source, '\0', n) ||
        (n >= 3 && memcmp(source, "\xef\xbb\xbf", 3) == 0)) return MD_REJECTED;
    input->rechecking = false;
    input->effect_access = NULL;
    input->knowledge = NULL;
    input->web_access = NULL;
    input->source = source;
    input->source_len = n;
    char oid[MD_ID_LIMIT + 1], qid[MD_ID_LIMIT + 1], pid[MD_ID_LIMIT + 1];
    if (!md_make_id(oid,"origin",turn) || !md_make_id(qid,"request",turn) ||
        !md_make_id(pid,"process",turn)) return MD_ERROR;

    MdSurface surface = {0};
    bool extended = false;
    if (!structured && force_unresolved) extended=true;
    else if (!structured) {
        surface.operation = parse_expression(source,n,surface.left.integer,surface.right.integer);
        if (surface.operation) surface.kind = MD_SURFACE_ARITHMETIC;
        else if (grammar != MD_INPUT_LEGACY && !profile.surface.chat && !profile.surface.dialogue)
            extended = md_surface_parse(source,n,&surface);
    }
    MdWriter origin = {input->origin, 0, sizeof(input->origin), true};
    md_record_start(&origin, "原文", oid, scope);
    md_write(&origin, "\"本体\":{\"主体\":");
    md_quote_n(&origin, scope->actor, strlen(scope->actor));
    md_write(&origin, structured ? ",\"入力種別\":\"構造入力\",\"原文\":" :
                                   ",\"入力種別\":\"自然文\",\"原文\":");
    md_quote_n(&origin, source, n);
    if (extended) {
        const char *version=recorded_version ? recorded_version : MD_INPUT_VERSION;
        md_write(&origin,",\"入力版\":");
        md_quote_n(&origin,version,strlen(version));
    }
    if (structured && profile.surface.c70_revision>=4u) {
        MdJson request;
        if (!md_json_parse(&request,source,n)) return MD_REJECTED;
        int body = md_json_get(&request,0,"本体");
        int purpose = md_json_get(&request,body,"目的");
        int operation = md_json_get(&request,body,"操作");
        int name = md_json_get(&request,operation,"演算");
        bool versioned_web = profile.surface.c70_revision>=6u && name >= 0 &&
                             request.nodes[name].kind == MD_JSON_STRING && md_web_operation(request.nodes[name].text);
        bool versioned_hypotheses=profile.surface.c70_revision>=11u && name>=0 &&
                                  request.nodes[name].kind==MD_JSON_STRING &&
                                  !strcmp(request.nodes[name].text,"仮説候補");
        bool versioned_compound=profile.surface.c70_revision>=59u && purpose>=0 &&
                                request.nodes[purpose].kind==MD_JSON_STRING &&
                                !strcmp(request.nodes[purpose].text,"複合依頼");
        if (operation >= 0 && request.nodes[operation].kind == MD_JSON_OBJECT &&
            (versioned_web || versioned_hypotheses || versioned_compound ||
             (purpose >= 0 && request.nodes[purpose].kind == MD_JSON_STRING &&
                               !strcmp(request.nodes[purpose].text,"専門処理")))) {
            md_write(&origin,",\"入力版\":");
            md_quote_n(&origin,input_versions[grammar],strlen(input_versions[grammar]));
        }
    }
    md_write(&origin, "}}");
    if (!origin.ok) return MD_REJECTED;

    if (structured) {
        memcpy(input->request, source, n);
        input->request[n] = '\0';
        return MD_OK;
    }
    char end[32];
    int length = snprintf(end, sizeof(end), "%zu", n);
    if (length < 1 || (size_t)length >= sizeof(end)) return MD_ERROR;
    MdWriter request = {input->request, 0, sizeof(input->request), true};
    md_record_start(&request, "要求", qid, scope);
    md_write(&request, "\"依存\":[{\"役割\":\"原文\",\"対象ID\":");
    md_quote_n(&request, oid, strlen(oid));
    md_write(&request, "}");
    MdSurfaceSpan reference = surface.left.reference.end ? surface.left.reference : surface.right.reference;
    if (reference.end) {
        md_write(&request, ",{\"役割\":\"判断\",\"対象ID\":");
        write_span(&request, source, reference);
        md_write(&request, "}");
    }
    md_write(&request, "],\"本体\":{\"処理ID\":");
    md_quote_n(&request, pid, strlen(pid));
    md_write(&request, ",\"原文参照\":");
    md_quote_n(&request, oid, strlen(oid));
    md_write(&request, ",\"主語\":");
    md_quote_n(&request, scope->actor, strlen(scope->actor));
    const char *kind;
    if (surface.kind == MD_SURFACE_ARITHMETIC) {
        md_write(&request, ",\"目的\":\"算術結果\",\"対象\":\"整数\",\"操作\":{\"演算\":");
        kind = surface.operation;
    } else if (surface.kind == MD_SURFACE_RELATION) {
        md_write(&request, ",\"目的\":\"関係の判断\",\"対象\":\"命題\",\"操作\":{\"演算\":");
        kind = "関係照会";
    } else {
        md_write(&request, ",\"目的\":\"意味の確定\",\"対象\":\"未確定\",\"操作\":{\"演算\":");
        kind = "未解決";
    }
    md_quote_n(&request, kind, strlen(kind));
    if (surface.kind == MD_SURFACE_ARITHMETIC) {
        md_write(&request, ",\"被演算子\":[");
        write_operand(&request, source, &surface.left);
        md_write(&request, ",");
        write_operand(&request, source, &surface.right);
        md_write(&request, "]");
    } else if (surface.kind == MD_SURFACE_RELATION) write_relation(&request, source, &surface);
    md_write(&request, "},\"条件参照\":[");
    if (surface.condition.end) write_span(&request, source, surface.condition);
    md_write(&request, "],\"制約\":");
    write_constraints(&request, source, &surface);
    md_write(&request, ",\"原文位置\":{\"開始\":0,\"終了\":");
    md_write(&request, end);
    md_write(&request, "}}}");
    return request.ok ? MD_OK : MD_ERROR;
}

typedef struct {
    const char *inline_id[2];
    char previous[MD_ID_LIMIT+1];
    char condition[MD_ID_LIMIT+1];
    bool chat_result, chat_evidence, missing_result, typed_quantity;
} SurfaceDependencies;

static void span_json(MdWriter *w, MdSurfaceSpan span) {
    char position[72];
    int written = snprintf(position,sizeof(position),"{\"開始\":%zu,\"終了\":%zu}",span.begin,span.end);
    if (written < 1 || (size_t)written >= sizeof(position)) w->ok = false;
    else md_write(w,position);
}

static bool part_name(char id[24], size_t part) {
    int n = snprintf(id,24,"part-%zu",part+1);
    return n > 0 && n < 24;
}

static bool result_part_id(SurfaceDependencies *deps, size_t turn, size_t part) {
    char name[24];
    if (!part_name(name,part)) return false;
    int n = snprintf(deps->previous,sizeof(deps->previous),"judgment-%zu.%s",turn,name);
    return n > 0 && (size_t)n < sizeof(deps->previous);
}

static bool detailed_explanation(const MdSurface *clause) {
    return clause->operation && clause->style && !strcmp(clause->operation,"説明") && !strcmp(clause->style,"詳細");
}

static bool chat_consumes_result(const MdSurface *clause) {
    const char *op = clause->operation;
    return clause->kind == MD_SURFACE_CHAT && op &&
           (!strcmp(op,"翻訳") || !strcmp(op,"推敲") || !strcmp(op,"書換え") ||
            !strcmp(op,"再表示") || !strcmp(op,"形式変換") || detailed_explanation(clause));
}

static bool bind_context_result(SurfaceDependencies *deps,const char *id,MdInputContextKind kind) {
    if (!deps || !id || (kind!=MD_INPUT_CONTEXT_JUDGMENT && kind!=MD_INPUT_CONTEXT_EVIDENCE))
        return false;
    size_t n=strlen(id);
    if (!n || n>MD_ID_LIMIT || !md_identifier(id,n)) return false;
    memcpy(deps->previous,id,n+1u);
    deps->chat_result=true;
    deps->chat_evidence=kind==MD_INPUT_CONTEXT_EVIDENCE;
    return true;
}

static bool surface_dependencies(const MdSurface *clauses, size_t clause_count,
                                  const char *source, size_t turn, size_t part,
                                  const MdInputProfile *profile,
                                  const MdInputContext *previous_context,
                                  SurfaceDependencies *deps) {
    *deps = (SurfaceDependencies){0};
    if (!clauses || !clause_count || part >= clause_count) return false;
    bool chat_results = profile->chat_result_references;
    bool typed_quantities = profile->typed_quantities;
    const MdSurface *clause = &clauses[part];
    if (clause->part_reference) {
        if (clause->part_reference > part) {
            deps->missing_result = true;
            return true;
        }
        deps->chat_result = true;
        return result_part_id(deps,turn,clause->part_reference-1u);
    }
    if (part && clause->kind == MD_SURFACE_SPECIALIZED &&
        !strcmp(clause->operation,"JSON値選択") &&
        clause->object_kind == MD_SURFACE_TARGET_LATEST_DOCUMENT && clause->after_previous &&
        clauses[part-1u].kind == MD_SURFACE_WEB_SOURCE && profile->surface.c70_revision >= 49u) {
        deps->chat_result = true;
        return result_part_id(deps,turn,part-1u);
    }
    if (chat_results && clause->referenced_operation && !strcmp(clause->referenced_operation,"数量合計")) {
        deps->typed_quantity = typed_quantities;
        size_t unresolved = part;
        for (size_t i = part; i; --i) {
            const MdSurface *prior = &clauses[i-1];
            if (prior->unresolved_quantity_goal != MD_SURFACE_QUANTITY_GOAL_NONE) {
                deps->chat_result = true;
                return result_part_id(deps,turn,i-1u);
            }
            bool quantity = prior->quantity_selector.end ||
                            (prior->kind == MD_SURFACE_ARITHMETIC && prior->left.quantity_span.end &&
                             prior->right.quantity_span.end);
            if (!quantity) continue;
            if (typed_quantities && prior->kind == MD_SURFACE_ARITHMETIC &&
                !strcmp(prior->operation,"減算")) {
                if (unresolved == part) unresolved = i-1u;
                continue;
            }
            deps->chat_result = true;
            return result_part_id(deps,turn,i-1);
        }
        if (unresolved != part) {
            deps->chat_result = true;
            return result_part_id(deps,turn,unresolved);
        }
    }
    bool details = detailed_explanation(clause);
    if (chat_results && details && part > 1 && !clause->after_previous && !clause->referenced_operation) {
        deps->missing_result = true;
        return true;
    }
    bool typed_context_source=profile->typed_context_source;
    bool legacy_context_source=profile->legacy_context_source;
    unsigned c70_revision=profile->surface.c70_revision;
    bool contextual_answer=clause->kind==MD_SURFACE_CHAT && clause->operation &&
                           !strcmp(clause->operation,"文脈回答");
    if ((typed_context_source || legacy_context_source) && clause->kind==MD_SURFACE_CHAT &&
        !contextual_answer && !clause->referenced_operation &&
        md_surface_chat_source_operation(clause->operation,&profile->surface) &&
        clause->object_kind==MD_SURFACE_TARGET_LATEST_JUDGMENT) {
        bool explicit_result=clause->object.end>clause->object.begin;
        if (part && (explicit_result || clause->after_previous))
            return result_part_id(deps,turn,part-1u);
        if (previous_context) {
            MdInputContextKind kind=typed_context_source ? previous_context->kind :
                                   MD_INPUT_CONTEXT_JUDGMENT;
            if (previous_context->id)
                return bind_context_result(deps,previous_context->id,kind);
            deps->missing_result=true;
            return true;
        }
        deps->missing_result=true;
        return true;
    }
    if (clause->condition_reference && previous_context && previous_context->condition_id) {
        size_t n=strlen(previous_context->condition_id);
        if (n && n<=MD_ID_LIMIT && md_identifier(previous_context->condition_id,n))
            memcpy(deps->condition,previous_context->condition_id,n+1u);
    }
    bool consumes_chat_result = c70_revision >= 68u ?
                                clause->kind == MD_SURFACE_CHAT : chat_consumes_result(clause);
    bool names_chat_result = clause->object.end || details || clause->result_part ||
                             (c70_revision >= 68u && clause->after_previous);
    if (chat_results && part && consumes_chat_result &&
        clause->object_kind == MD_SURFACE_TARGET_LATEST_JUDGMENT && names_chat_result &&
        (clause->after_previous || clause->referenced_operation || details)) {
        int selected = (int)part-1;
        if (clause->referenced_operation) {
            selected = -1;
            for (size_t i = 0; i < part; ++i) {
                const MdSurface *prior = &clauses[i];
                if (prior->kind != MD_SURFACE_CHAT || !prior->operation ||
                    strcmp(prior->operation,clause->referenced_operation)) continue;
                if (selected >= 0) { selected = -1; break; }
                selected = (int)i;
            }
        }
        if (selected < 0) {
            deps->missing_result = clause->referenced_operation != NULL;
            return true;
        }
        deps->chat_result = true;
        return result_part_id(deps,turn,(size_t)selected);
    }
    if (clause->kind == MD_SURFACE_EXACT_CALCULATION ||
        (c70_revision>=119u && clause->kind==MD_SURFACE_SPECIALIZED &&
         (clause->result_pointer.end || clause->table_result_reference))) {
        if (clause->object_kind == MD_SURFACE_TARGET_JUDGMENT_ID) {
            size_t n = clause->object.end-clause->object.begin;
            if (n>MD_ID_LIMIT || !md_identifier(source+clause->object.begin,n)) return false;
            memcpy(deps->previous,source+clause->object.begin,n);
            deps->chat_result = true;
        } else if (part && clause->object_kind == MD_SURFACE_TARGET_LATEST_JUDGMENT) {
            deps->chat_result = true;
            return result_part_id(deps,turn,part-1u);
        }
        return true;
    }
    if (clause->kind != MD_SURFACE_ARITHMETIC) return true;
    if (part && !result_part_id(deps,turn,part-1)) return false;
    const MdSurfaceOperand *args[] = {&clause->left,&clause->right};
    for (size_t i = 0; i < 2; ++i) {
        const MdSurfaceOperand *arg = args[i];
        if (arg->reference_kind == MD_SURFACE_REFERENCE_ID) {
            if (!md_identifier(source+arg->reference.begin,arg->reference.end-arg->reference.begin))
                return false;
            deps->inline_id[i] = source+arg->reference.begin;
        } else if (part && arg->reference_kind == MD_SURFACE_REFERENCE_LATEST) {
            deps->inline_id[i] = deps->previous;
        }
    }
    return true;
}

static size_t reference_length(const MdSurfaceOperand *arg, const char *id) {
    return arg->reference_kind == MD_SURFACE_REFERENCE_ID ?
           arg->reference.end-arg->reference.begin : strlen(id);
}

static void write_dependencies(MdWriter *w, const MdSurface *clause,
                               const SurfaceDependencies *deps, const char *origin) {
    md_write(w,"[");
    bool first = true;
    if (origin) {
        md_write(w,"{\"役割\":\"原文\",\"対象ID\":");
        md_quote_n(w,origin,strlen(origin));
        md_write(w,"}");
        first = false;
    }
    if (deps->chat_result) {
        if (!first) md_write(w,",");
        first = false;
        md_write(w,deps->chat_evidence ? "{\"役割\":\"根拠\",\"対象ID\":" : "{\"役割\":\"判断\",\"対象ID\":");
        md_quote_n(w,deps->previous,strlen(deps->previous));
        md_write(w,"}");
    }
    size_t previous_length = 0;
    for (size_t i = 0; i < 2; ++i) {
        const char *id = deps->inline_id[i];
        if (!id) continue;
        size_t len = reference_length(i ? &clause->right : &clause->left,id);
        if (i && len == previous_length && !memcmp(deps->inline_id[0],id,len)) continue;
        if (!first) md_write(w,",");
        first = false;
        md_write(w,"{\"役割\":\"判断\",\"対象ID\":");
        md_quote_n(w,id,len);
        md_write(w,"}");
        previous_length = len;
    }
    md_write(w,"]");
}

static void write_new_operand(MdWriter *w, const MdSurfaceOperand *arg, const char *selected) {
    if (selected) {
        md_write(w,"{\"種別\":\"判断参照\",\"識別\":");
        md_quote_n(w,selected,reference_length(arg,selected));
        md_write(w,"}");
    } else if (arg->reference_kind == MD_SURFACE_REFERENCE_LATEST) {
        md_write(w,"{\"種別\":\"文脈参照\",\"対象\":\"直近の結果\"}");
    } else {
        md_write(w,"{\"種別\":\"整数\",\"値\":");
        md_quote_n(w,arg->integer,strlen(arg->integer));
        md_write(w,"}");
    }
}

static void write_name(MdWriter *w, const char *source, MdSurfaceSpan span) {
    size_t n = span.end-span.begin;
    md_write(w,md_identifier(source+span.begin,n) ? ",\"識別\":" : ",\"表記\":");
    write_span(w,source,span);
}

static void write_is_a(MdWriter *w,const char *source,MdSurfaceSpan subject,MdSurfaceSpan object,
                       bool negative,bool variable)
{
    md_write(w,"{\"関係\":\"is-a\",\"役割\":{\"subject\":{\"種別\":");
    md_write(w,variable ? "\"束縛変数\"" : "\"対象\"");
    write_name(w,source,subject);
    md_write(w,"},\"object\":{\"種別\":\"概念\"");
    write_name(w,source,object);
    md_write(w,negative ? "}},\"極性\":\"否定\"}" : "}},\"極性\":\"肯定\"}");
}

static void write_reference_pointer(MdWriter *w,const char *source,MdSurfaceSpan pointer)
{
    if (!pointer.end) return;
    md_write(w,",\"ポインター\":");
    write_span(w,source,pointer);
}

static void write_chat_target_path(MdWriter *w,const char *source,MdSurfaceTargetKind type,
                                   MdSurfaceSpan span,MdSurfaceSpan pointer) {
    switch (type) {
    case MD_SURFACE_TARGET_DOCUMENT_ID:
    case MD_SURFACE_TARGET_LATEST_DOCUMENT:
        md_write(w,"{\"種別\":\"資料\"");
        break;
    case MD_SURFACE_TARGET_JUDGMENT_ID:
    case MD_SURFACE_TARGET_LATEST_JUDGMENT:
        md_write(w,"{\"種別\":\"判断\"");
        break;
    case MD_SURFACE_TARGET_CONDITION_ID:
        md_write(w,"{\"種別\":\"条件\"");
        break;
    case MD_SURFACE_TARGET_TEXT:
        md_write(w,"{\"種別\":\"原文\",\"原文位置\":");
        span_json(w,span);
        md_write(w,"}");
        return;
    case MD_SURFACE_TARGET_TOPIC:
        md_write(w,"{\"種別\":\"話題\",\"原文位置\":");
        span_json(w,span);
        md_write(w,"}");
        return;
    default:
        md_write(w,"{\"種別\":\"未確定\"}");
        return;
    }
    if (type == MD_SURFACE_TARGET_DOCUMENT_ID || type == MD_SURFACE_TARGET_JUDGMENT_ID ||
        type == MD_SURFACE_TARGET_CONDITION_ID) {
        md_write(w,",\"識別\":");
        write_span(w,source,span);
    }
    write_reference_pointer(w,source,pointer);
    md_write(w,"}");
}

static void write_chat_target(MdWriter *w,const char *source,MdSurfaceTargetKind type,MdSurfaceSpan span)
{
    write_chat_target_path(w,source,type,span,(MdSurfaceSpan){0});
}

static bool write_count(MdWriter *w, size_t value) {
    char text[32];
    int n = snprintf(text,sizeof(text),"%zu",value);
    if (n <= 0 || (size_t)n >= sizeof(text)) {
        w->ok = false;
        return false;
    }
    md_write(w,text);
    return w->ok;
}

static void write_web_reuse_policy(MdWriter *w) {
    md_write(w,",\"既取得可\":true,\"鮮度秒\":");
    (void)write_count(w,MD_WEB_DEFAULT_FRESHNESS_SECONDS);
}

static void write_dialogue_op(MdWriter *w, const char *source, const MdSurface *clause) {
    if (clause->operation && !strcmp(clause->operation,"取消") &&
        clause->object_kind==MD_SURFACE_TARGET_RECORD_ID && clause->object.end>clause->object.begin) {
        md_write(w,"\"目的\":\"会話状態\",\"対象\":\"記録\",\"操作\":{\"演算\":\"取消\",\"対象ID\":");
        write_span(w,source,clause->object);
        return;
    }
    md_write(w,"\"目的\":\"会話状態\",\"対象\":\"処理参照\",\"操作\":{\"演算\":");
    md_quote_n(w,clause->operation,strlen(clause->operation));
    if (clause->question.end) {
        md_write(w,",\"質問ID\":");
        write_span(w,source,clause->question);
    }
    if (clause->selection) {
        md_write(w,",\"番号\":");
        (void)write_count(w,clause->selection);
    }
    md_write(w,",\"選択\":");
    if (clause->quantity_selector.end) {
        md_write(w,"{\"種別\":\"数量前提\",\"群位置\":");
        span_json(w,clause->quantity_selector);
        md_write(w,",\"単位ID\":");
        md_quote_n(w,clause->left.unit_id,strlen(clause->left.unit_id));
        md_write(w,",\"値\":");
        write_new_operand(w,&clause->left,NULL);
        md_write(w,",\"原文位置\":");
        span_json(w,clause->left.quantity_span);
        if (clause->right.quantity_span.end) {
            md_write(w,",\"元値\":{\"単位ID\":");
            md_quote_n(w,clause->right.unit_id,strlen(clause->right.unit_id));
            md_write(w,",\"値\":");
            write_new_operand(w,&clause->right,NULL);
            md_write(w,",\"原文位置\":");
            span_json(w,clause->right.quantity_span);
            md_write(w,"}");
        }
        md_write(w,"}");
    } else if (clause->output_locale) {
        md_write(w,"{\"種別\":\"言語\",\"値\":");
        md_quote_n(w,clause->output_locale,strlen(clause->output_locale));
        md_write(w,"}");
    } else write_chat_target(w,source,clause->object_kind,clause->object);
    if (clause->comparison_kind != MD_SURFACE_TARGET_NONE) {
        md_write(w,",\"元対象\":");
        write_chat_target(w,source,clause->comparison_kind,clause->comparison);
    }
    if (clause->correction_judgment.end) {
        md_write(w,",\"判断ID\":");
        write_span(w,source,clause->correction_judgment);
    }
}

static const char *dialogue_subject_name(MdLanguageObservationSubject subject) {
    switch (subject) {
        case MD_LANGUAGE_SUBJECT_UNSTATED: return "未特定";
        case MD_LANGUAGE_SUBJECT_SPEAKER: return "話者";
        case MD_LANGUAGE_SUBJECT_SPEAKER_GROUP: return "話者集団";
        case MD_LANGUAGE_SUBJECT_ADDRESSEE: return "聞き手";
    }
    return NULL;
}

static const char *dialogue_tense_name(MdLanguageObservationTense tense) {
    switch (tense) {
        case MD_LANGUAGE_TENSE_PRESENT: return "現在";
        case MD_LANGUAGE_TENSE_PAST: return "過去";
        case MD_LANGUAGE_TENSE_FUTURE: return "未来";
    }
    return NULL;
}

static const char *dialogue_topic_name(MdLanguageInteractionTopic topic) {
    switch (topic) {
        case MD_LANGUAGE_TOPIC_ANY: return "任意";
        case MD_LANGUAGE_TOPIC_STATE: return "状態";
        case MD_LANGUAGE_TOPIC_ACTIVITY: return "活動";
        case MD_LANGUAGE_TOPIC_EXPLICIT: return "明示";
    }
    return NULL;
}

static const char *dialogue_state_kind_name(MdLanguageObservationKind kind) {
    switch (kind) {
        case MD_LANGUAGE_STATE_WELLBEING: return "体調";
        case MD_LANGUAGE_STATE_MOOD: return "気分";
        case MD_LANGUAGE_STATE_WORKLOAD: return "仕事量";
        case MD_LANGUAGE_STATE_READINESS: return "準備";
    }
    return NULL;
}

static const char *dialogue_greeting_name(MdLanguageGreeting greeting) {
    switch (greeting) {
        case MD_LANGUAGE_GREETING_NEUTRAL: return "中立";
        case MD_LANGUAGE_GREETING_MORNING: return "朝";
        case MD_LANGUAGE_GREETING_AFTERNOON: return "午後";
        case MD_LANGUAGE_GREETING_EVENING: return "夜";
    }
    return NULL;
}

static void write_meaning_string(MdWriter *w, bool *first, const char *key, const char *value) {
    if (!value) { w->ok=false; return; }
    if (!*first) md_write(w,",");
    *first=false;
    md_quote_n(w,key,strlen(key));
    md_write(w,":");
    md_quote_n(w,value,strlen(value));
}

static void write_meaning_optional_string(MdWriter *w, bool *first, const char *key,
                                          const char *value) {
    if (value) write_meaning_string(w,first,key,value);
}

static void write_meaning_span(MdWriter *w, bool *first, const char *key, MdChatSpan span,
                               size_t base, size_t available) {
    if (span.begin==span.end) return;
    if (span.begin>span.end || span.end>available) {
        w->ok=false;
        return;
    }
    if (!*first) md_write(w,",");
    *first=false;
    md_quote_n(w,key,strlen(key));
    md_write(w,":");
    span_json(w,(MdSurfaceSpan){base+span.begin,base+span.end});
}

static void write_question_role_array(MdWriter *w,const char *source,
                                      const MdLanguageQuestionRole *roles,size_t count,
                                      size_t base,size_t available) {
    md_write(w,"[");
    for (size_t i=0;i<count;++i) {
        const MdLanguageQuestionRole *role=&roles[i];
        const char *name=md_language_semantic_role_name(role->role);
        if (!name || role->source_begin>=role->source_end || role->source_end>available) {
            w->ok=false;
            return;
        }
        if (i) md_write(w,",");
        md_write(w,"{\"役割\":");
        md_quote_n(w,name,strlen(name));
        md_write(w,",\"値\":");
        write_span(w,source,(MdSurfaceSpan){base+role->source_begin,base+role->source_end});
        md_write(w,",\"位置\":");
        span_json(w,(MdSurfaceSpan){base+role->source_begin,base+role->source_end});
        md_write(w,"}");
    }
    md_write(w,"]");
}

static void write_question_condition_node(MdWriter *w,const char *source,
                                          const MdLanguageQuestionConditionMeaning *condition,
                                          size_t index,size_t base,size_t available,size_t depth) {
    if (!condition || index>=condition->node_count ||
        condition->node_count>MD_LANGUAGE_CONDITION_NODE_LIMIT ||
        depth>=MD_LANGUAGE_CONDITION_NODE_LIMIT) {
        w->ok=false;
        return;
    }
    const MdLanguageQuestionConditionNode *node=&condition->nodes[index];
    if (node->source.begin>=node->source.end || node->source.end>available) {
        w->ok=false;
        return;
    }
    if (node->kind==MD_LANGUAGE_CONDITION_AND || node->kind==MD_LANGUAGE_CONDITION_OR) {
        const char *operation=node->kind==MD_LANGUAGE_CONDITION_AND ? "論理積" : "論理和";
        if (node->left>=condition->node_count || node->right>=condition->node_count ||
            node->left==node->right || node->left==index || node->right==index) {
            w->ok=false;
            return;
        }
        md_write(w,"{\"演算\":");
        md_quote_n(w,operation,strlen(operation));
        md_write(w,",\"原文位置\":");
        span_json(w,(MdSurfaceSpan){base+node->source.begin,base+node->source.end});
        md_write(w,",\"項\":[");
        write_question_condition_node(w,source,condition,node->left,base,available,depth+1u);
        md_write(w,",");
        write_question_condition_node(w,source,condition,node->right,base,available,depth+1u);
        md_write(w,"]}");
        return;
    }
    if (node->kind!=MD_LANGUAGE_CONDITION_ATOM ||
        node->role_count>MD_CHAT_SEMANTIC_ROLE_LIMIT ||
        (!node->predicate_id && !node->role_count)) {
        w->ok=false;
        return;
    }
    md_write(w,"{");
    bool first=true;
    write_meaning_optional_string(w,&first,"述語ID",node->predicate_id);
    if (!first) md_write(w,",");
    first=false;
    md_write(w,node->negative ? "\"否定\":true" : "\"否定\":false");
    write_meaning_span(w,&first,"原文位置",node->source,base,available);
    if (!first) md_write(w,",");
    md_write(w,"\"意味役割\":");
    write_question_role_array(w,source,node->roles,node->role_count,base,available);
    md_write(w,"}");
}

static void write_question_condition_scope(MdWriter *w,const char *source,
                                           const MdLanguageQuestionConditionMeaning *condition,
                                           const MdLanguageQuestionConditionScope *scope,
                                           size_t base,size_t available,bool legacy_atom) {
    if (!condition || !scope || !scope->relation_id || scope->root>=condition->node_count) {
        w->ok=false;
        return;
    }
    const MdLanguageQuestionConditionNode *root=&condition->nodes[scope->root];
    bool flat_atom=legacy_atom && condition->scope_count==1u && condition->node_count==1u &&
                   scope->root==0u && root->kind==MD_LANGUAGE_CONDITION_ATOM &&
                   root->source.begin==scope->source.begin && root->source.end==scope->source.end;
    md_write(w,"{");
    bool first=true;
    write_meaning_string(w,&first,"関係ID",scope->relation_id);
    write_meaning_span(w,&first,"原文位置",scope->source,base,available);
    if (flat_atom) {
        write_meaning_optional_string(w,&first,"述語ID",root->predicate_id);
        if (!first) md_write(w,",");
        first=false;
        md_write(w,root->negative ? "\"否定\":true" : "\"否定\":false");
        if (!first) md_write(w,",");
        md_write(w,"\"意味役割\":");
        write_question_role_array(w,source,root->roles,root->role_count,base,available);
    } else {
        if (!first) md_write(w,",");
        md_write(w,"\"条件式\":");
        write_question_condition_node(w,source,condition,scope->root,base,available,0u);
    }
    md_write(w,"}");
}

static void write_dialogue_meaning(MdWriter *w, const char *source,const MdSurface *clause,
                                   bool interaction_modalities) {
    MdSurfaceMeaningKind kind=clause->dialogue_meaning.kind;
    if (kind==MD_SURFACE_MEANING_NONE) return;
    if ((kind!=MD_SURFACE_MEANING_INTERACTION && kind!=MD_SURFACE_MEANING_OBSERVATION &&
         kind!=MD_SURFACE_MEANING_GREETING && kind!=MD_SURFACE_MEANING_QUESTION) ||
        (kind==MD_SURFACE_MEANING_GREETING ? clause->span.begin>=clause->span.end :
         kind==MD_SURFACE_MEANING_QUESTION ?
            clause->dialogue_meaning.value.question.source_offset>MD_TEXT_LIMIT :
            clause->object.begin>clause->object.end)) {
        w->ok=false;
        return;
    }
    size_t base=0, available=0;
    if (kind==MD_SURFACE_MEANING_QUESTION) {
        base=clause->dialogue_meaning.value.question.source_offset;
        available=MD_TEXT_LIMIT-base;
    } else if (kind!=MD_SURFACE_MEANING_GREETING) {
        base=clause->object.begin;
        available=clause->object.end-base;
    }
    bool first=true;
    md_write(w,",\"意味\":{");
    if (kind==MD_SURFACE_MEANING_GREETING) {
        size_t source_bytes=clause->span.end-clause->span.begin;
        write_meaning_string(w,&first,"意味種別","挨拶");
        write_meaning_string(w,&first,"挨拶種別",dialogue_greeting_name(clause->dialogue_meaning.value.greeting.kind));
        write_meaning_string(w,&first,"原文言語",clause->dialogue_meaning.value.greeting.source_english ? "en" : "ja");
        write_meaning_span(w,&first,"原文位置",(MdChatSpan){0,source_bytes},clause->span.begin,source_bytes);
    } else if (kind==MD_SURFACE_MEANING_INTERACTION) {
        const MdLanguageInteraction *value=&clause->dialogue_meaning.value.interaction;
        write_meaning_string(w,&first,"意味種別","会話");
        write_meaning_string(w,&first,"行為",clause->operation);
        write_meaning_string(w,&first,"主語",dialogue_subject_name(value->subject));
        write_meaning_string(w,&first,"時制",dialogue_tense_name(value->tense));
        write_meaning_string(w,&first,"話題",dialogue_topic_name(value->topic));
        if (interaction_modalities && value->kind==MD_LANGUAGE_INTERACTION_ACTIVITY) {
            if (!first) md_write(w,",");
            first=false;
            md_write(w,value->negative ? "\"否定\":true" : "\"否定\":false");
            md_write(w,",");
            md_write(w,value->ability ? "\"能力\":true" : "\"能力\":false");
        }
        write_meaning_optional_string(w,&first,"時点",value->time);
        write_meaning_optional_string(w,&first,"ラベル",value->label);
        write_meaning_optional_string(w,&first,"ラベル英語",value->label_english);
        write_meaning_span(w,&first,"主語位置",value->subject_source,base,available);
        write_meaning_span(w,&first,"対象位置",value->term_source,base,available);
        write_meaning_span(w,&first,"相手位置",value->counterpart_source,base,available);
        write_meaning_span(w,&first,"時点位置",value->time_source,base,available);
    } else if (kind==MD_SURFACE_MEANING_QUESTION) {
        const MdSurfaceQuestion *value=&clause->dialogue_meaning.value.question;
        const MdLanguageQuestionMeaning *question=&value->meaning;
        const MdLanguageQuestionConditionMeaning *condition=&question->condition_meaning;
        const char *role=md_language_semantic_role_name(question->asked_role);
        bool has_condition=question->condition.begin<question->condition.end;
        if ((question->polar_question &&
             (!question->predicate_id || question->inherited_predicate ||
              question->asked_role!=MD_LANGUAGE_ROLE_UNRESOLVED)) ||
            (has_condition && (!condition->scope_count || !condition->node_count ||
             condition->scope_count>MD_LANGUAGE_CONDITION_NODE_LIMIT ||
             condition->node_count>MD_LANGUAGE_CONDITION_NODE_LIMIT)) ||
            (!has_condition && (condition->scope_count || condition->node_count)) ||
            (!question->polar_question && !question->inherited_predicate &&
             (!question->predicate_id || !role)) ||
            (question->inherited_predicate && question->predicate_id) ||
            question->source.begin>=question->source.end ||
            question->constraint_count>MD_CHAT_SEMANTIC_ROLE_LIMIT) {
            w->ok=false;
            return;
        }
        for (size_t i=0;i<condition->scope_count;++i) {
            const MdLanguageQuestionConditionScope *scope=&condition->scopes[i];
            if (!scope->relation_id || scope->source.begin<question->condition.begin ||
                scope->source.begin>=scope->source.end || scope->source.end>question->condition.end ||
                scope->root>=condition->node_count) {
                w->ok=false;
                return;
            }
        }
        write_meaning_string(w,&first,"意味種別","質問");
        if (question->polar_question) {
            write_meaning_string(w,&first,"述語ID",question->predicate_id);
            write_meaning_string(w,&first,"質問形式","真偽");
            if (!first) md_write(w,",");
            first=false;
            md_write(w,question->negative ? "\"否定\":true" : "\"否定\":false");
            if (!first) md_write(w,",");
            first=false;
            md_write(w,question->referential_subject ? "\"主語参照\":true" :
                                                     "\"主語参照\":false");
        } else if (question->inherited_predicate) {
            if (!first) md_write(w,",");
            first=false;
            md_write(w,"\"述語継承\":true");
        } else {
            write_meaning_string(w,&first,"述語ID",question->predicate_id);
            write_meaning_string(w,&first,"質問役割",role);
        }
        if (has_condition) {
            md_write(w,",\"条件意味\":");
            if (condition->scope_count==1u) {
                write_question_condition_scope(w,source,condition,&condition->scopes[0],
                                               base,available,true);
            } else {
                md_write(w,"[");
                for (size_t i=0;i<condition->scope_count;++i) {
                    if (i) md_write(w,",");
                    write_question_condition_scope(w,source,condition,&condition->scopes[i],
                                                   base,available,false);
                }
                md_write(w,"]");
            }
        }
        write_meaning_span(w,&first,"質問位置",question->source,base,available);
        if (!first) md_write(w,",");
        first=false;
        md_write(w,question->polar_question ? "\"意味役割\":" : "\"条件役割\":");
        write_question_role_array(w,source,question->constraints,question->constraint_count,
                                  base,available);
    } else {
        const MdLanguageObservation *value=&clause->dialogue_meaning.value.observation;
        write_meaning_string(w,&first,"意味種別","状態");
        write_meaning_string(w,&first,"行為",clause->operation);
        write_meaning_string(w,&first,"分類",dialogue_state_kind_name(value->kind));
        write_meaning_string(w,&first,"状態",value->state);
        write_meaning_string(w,&first,"状態英語",value->state_english);
        write_meaning_string(w,&first,"主語",dialogue_subject_name(value->subject));
        write_meaning_string(w,&first,"時制",dialogue_tense_name(value->tense));
        if (!first) md_write(w,",");
        first=false;
        md_write(w,value->negative ? "\"否定\":true" : "\"否定\":false");
        write_meaning_optional_string(w,&first,"時点",value->time);
        write_meaning_span(w,&first,"主語位置",value->subject_source,base,available);
        write_meaning_span(w,&first,"述語位置",value->predicate_source,base,available);
        write_meaning_span(w,&first,"時点位置",value->time_source,base,available);
    }
    md_write(w,"}");
}

static void write_chat_operation(MdWriter *w, const char *source, const MdSurface *clause,
                                 const SurfaceDependencies *deps,
                                 const MdInputProfile *profile) {
    md_write(w,"\"目的\":\"会話応答\",\"対象\":\"意味対象\",\"操作\":{\"演算\":\"会話\",\"機能\":");
    md_quote_n(w,clause->operation,strlen(clause->operation));
    if (clause->relation_id) {
        md_write(w,",\"関係ID\":");
        md_quote_n(w,clause->relation_id,strlen(clause->relation_id));
    }
    if (profile->surface.c70_revision>=230u && clause->source_freshness)
        md_write(w,",\"鮮度要求\":\"最新\"");
    write_dialogue_meaning(w,source,clause,profile->language.interaction_modalities);
    md_write(w,",\"参照\":");
    if (deps->chat_result) {
        md_write(w,deps->chat_evidence ? "{\"種別\":\"資料\",\"識別\":" : "{\"種別\":\"判断\",\"識別\":");
        md_quote_n(w,deps->previous,strlen(deps->previous));
        if (deps->typed_quantity) md_write(w,",\"成果操作\":\"数量合計\"");
        md_write(w,"}");
    } else if (deps->missing_result) {
        md_write(w,"{\"種別\":\"成果未確定\"}");
    } else if (clause->referenced_operation) {
        md_write(w,"{\"種別\":\"判断\",\"成果操作\":");
        md_quote_n(w,clause->referenced_operation,strlen(clause->referenced_operation));
        md_write(w,"}");
    } else write_chat_target(w,source,clause->object_kind,clause->object);
    if (clause->comparison_kind != MD_SURFACE_TARGET_NONE) {
        md_write(w,",\"比較先\":");
        write_chat_target(w,source,clause->comparison_kind,clause->comparison);
    }
    if (clause->result_part) {
        md_write(w,",\"参照部分\":");
        (void)write_count(w,clause->result_part);
    }
    if (clause->focus.end) {
        md_write(w,",\"抽出焦点\":");
        span_json(w,clause->focus);
    }
    if (clause->unresolved_constraint.end) {
        md_write(w,",\"未解決制約位置\":");
        span_json(w,clause->unresolved_constraint);
    }
    if (clause->role_question.end || clause->role_replacement.end || clause->draft_role) {
        if (!clause->role_replacement.end || (clause->draft_role && clause->role_question.end)) { w->ok=false; return; }
        if (clause->draft_role) {
            md_write(w,",\"役割変更\":{\"作文項目\":");
            md_quote_n(w,clause->draft_role,strlen(clause->draft_role));
        } else {
            if (!clause->role_question.end) { w->ok=false; return; }
            md_write(w,",\"役割変更\":{\"質問位置\":");
            span_json(w,clause->role_question);
        }
        md_write(w,",\"置換位置\":");
        span_json(w,clause->role_replacement);
        md_write(w,"}");
    }
    if (clause->preserve_names || clause->preserve_tense) {
        md_write(w,",\"意味制約\":{");
        bool first_constraint = true;
        if (clause->preserve_names) {
            md_write(w,"\"固有名詞保持\":true");
            first_constraint = false;
        }
        if (clause->preserve_tense) {
            if (!first_constraint) md_write(w,",");
            md_write(w,"\"時制保持\":true");
        }
        md_write(w,"}");
    }
    md_write(w,",\"表示\":{");
    const struct { const char *key, *value; } display[] = {
        {"言語",clause->output_locale},{"形式",clause->output_format},
        {"文体",clause->style},{"量種別",clause->amount_kind}
    };
    bool first = true;
    for (size_t i = 0; i < sizeof display / sizeof display[0]; ++i) {
        if (!display[i].value) continue;
        if (!first) md_write(w,",");
        first = false;
        md_quote_n(w,display[i].key,strlen(display[i].key));
        md_write(w,":");
        md_quote_n(w,display[i].value,strlen(display[i].value));
    }
    if (clause->amount) {
        char count[32];
        int n = snprintf(count,sizeof(count),"%zu",(size_t)clause->amount);
        if (n <= 0 || (size_t)n >= sizeof(count)) {
            w->ok = false;
            return;
        }
        if (!first) md_write(w,",");
        md_write(w,"\"量\":");
        md_write(w,count);
    }
    if (clause->audience.end || clause->deadline.end || clause->purpose.end || clause->prohibition.end ||
        clause->message.end || clause->action.end || clause->draft_format || clause->draft_meta.end) {
        md_write(w,"},\"作文\":{");
        const struct { const char *key; MdSurfaceSpan span; } roles[] = {
            {"読者",clause->audience},{"期限",clause->deadline},{"目的",clause->purpose},
            {"禁止事項",clause->prohibition},{"伝達内容",clause->message},{"依頼行動",clause->action}
        };
        bool first_role = true;
        for (size_t i = 0; i < sizeof roles / sizeof roles[0]; ++i) {
            if (!roles[i].span.end) continue;
            if (!first_role) md_write(w,",");
            first_role = false;
            md_quote_n(w,roles[i].key,strlen(roles[i].key));
            md_write(w,":");
            span_json(w,roles[i].span);
        }
        if (clause->draft_format) {
            if (!first_role) md_write(w,",");
            first_role = false;
            md_write(w,"\"文書形式\":");
            md_quote_n(w,clause->draft_format,strlen(clause->draft_format));
        }
        if (clause->deadline_kind) {
            if (!first_role) md_write(w,",");
            first_role = false;
            md_write(w,"\"期限区分\":");
            md_quote_n(w,clause->deadline_kind,strlen(clause->deadline_kind));
        }
        if (clause->draft_reported || clause->draft_literal_word || clause->draft_meta.end) {
            if (!first_role) md_write(w,",");
            if (clause->draft_reported) md_write(w,"\"伝達形式\":\"報告\"");
            if (clause->draft_literal_word) {
                if (clause->draft_reported) md_write(w,",");
                md_write(w,"\"禁止形式\":\"語\"");
            }
            if (clause->draft_meta.end) {
                if (clause->draft_reported || clause->draft_literal_word) md_write(w,",");
                md_write(w,"\"付帯指示位置\":");
                span_json(w,clause->draft_meta);
            }
        }
    }
    md_write(w,"}");
}

static void write_condition_expression(MdWriter *w, const char *source,
                                       const MdSurfaceCondition *condition, size_t index);

static void write_clause(MdWriter *w, const char *source, const MdSurface *clause,
                         const SurfaceDependencies *deps, const MdInputProfile *profile) {
    MdSurfaceCondition guard_expression={0};
    const char *guard_source=NULL;
    bool has_guard_expression=false;
    if (clause->unresolved_condition.end>clause->unresolved_condition.begin &&
        clause->unresolved_condition.end<=MD_TEXT_LIMIT) {
        guard_source=source+clause->unresolved_condition.begin;
        MdSurfaceConditionStatus parsed=md_surface_condition_profile(
            guard_source,clause->unresolved_condition.end-clause->unresolved_condition.begin,
            profile->surface,&guard_expression);
        has_guard_expression=parsed==MD_SURFACE_CONDITION && !guard_expression.register_condition;
    }
    const MdSurfaceOperand *operands[MD_SURFACE_QUANTITY_LIMIT] = {&clause->left,&clause->right};
    size_t terms = clause->quantity_count ? clause->quantity_count : 2u;
    if (terms < 2 || terms > MD_SURFACE_QUANTITY_LIMIT) { w->ok = false; return; }
    for (size_t i = 2; i < terms; ++i) operands[i] = &clause->quantity_more[i-2u];
    if (clause->kind == MD_SURFACE_ARITHMETIC) {
        md_write(w,"\"目的\":\"算術結果\",\"対象\":\"整数\",\"操作\":{\"演算\":");
        md_quote_n(w,clause->operation,strlen(clause->operation));
        md_write(w,",\"被演算子\":[");
        write_new_operand(w,&clause->left,deps->inline_id[0]);
        md_write(w,",");
        write_new_operand(w,&clause->right,deps->inline_id[1]);
        for (size_t i = 2; i < terms; ++i) {
            md_write(w,",");
            write_new_operand(w,operands[i],NULL);
        }
        md_write(w,"]");
    } else if (clause->kind == MD_SURFACE_RELATION) {
        md_write(w,"\"目的\":\"関係の判断\",\"対象\":\"命題\",\"操作\":{\"演算\":");
        const char *act=clause->operation;
        if (!act || (strcmp(act,"前提提示") && strcmp(act,"代名詞提示") &&
                     strcmp(act,"代名詞照会") && strcmp(act,"仮説候補"))) act="関係照会";
        md_quote_n(w,act,strlen(act));
        md_write(w,",\"命題\":");
        write_is_a(w,source,clause->subject,clause->object,clause->negative_relation,false);
    } else if (clause->kind == MD_SURFACE_CHAT) {
        write_chat_operation(w,source,clause,deps,profile);
    } else if (clause->kind == MD_SURFACE_DIALOGUE) {
        write_dialogue_op(w,source,clause);
    } else if (clause->kind == MD_SURFACE_EXACT_CALCULATION) {
        md_write(w,"\"目的\":\"専門処理\",\"対象\":\"数値\",\"操作\":{\"演算\":\"厳密計算\",\"計算種別\":");
        md_quote_n(w,clause->operation,strlen(clause->operation));
        md_write(w,",\"数値位置列\":[");
        for (size_t i = 0; i < clause->exact_count; ++i) {
            if (i) md_write(w,",");
            span_json(w,clause->exact_operands[i]);
        }
        md_write(w,"]");
        if (clause->object_kind != MD_SURFACE_TARGET_NONE) {
            md_write(w,",\"数値参照\":");
            md_write(w,deps->missing_result ? "{\"種別\":\"未確定\"" : "{\"種別\":\"判断\"");
            if (deps->chat_result) {
                md_write(w,",\"識別\":");
                md_quote_n(w,deps->previous,strlen(deps->previous));
            }
            if (clause->fields[0].end) {
                md_write(w,",\"ポインター\":");
                write_span(w,source,clause->fields[0]);
            }
            md_write(w,"}");
        }
    } else if (clause->kind == MD_SURFACE_TYPED_MODEL) {
        md_write(w,"\"目的\":\"専門処理\",\"対象\":\"資料\",\"操作\":{\"演算\":");
        md_quote_n(w,clause->operation,strlen(clause->operation));
        if (clause->object_kind != MD_SURFACE_TARGET_NONE) {
            md_write(w,",\"参照\":");
            if (clause->referenced_operation && !strcmp(clause->referenced_operation,"添付集合"))
                md_write(w,"{\"種別\":\"添付集合\"}");
            else write_chat_target(w,source,clause->object_kind,clause->object);
        }
        if (clause->output_format && !strcmp(clause->output_format,"資料差替え")) {
            md_write(w,",\"資料差替え\":[");
            span_json(w,clause->fields[0]);
            md_write(w,",");
            span_json(w,clause->fields[1]);
            md_write(w,"]");
        } else if (clause->amount==2u && !strcmp(clause->operation,"CSV図表")) {
            if (!strcmp(clause->output_format,"差替え")) {
                md_write(w,",\"差替え\":{\"絞込\":{\"列\":");
                write_span(w,source,clause->fields[0]);
                md_write(w,",\"値\":");
                write_span(w,source,clause->fields[1]);
                md_write(w,"}}");
            } else {
                md_write(w,",\"定義\":{\"群列\":");
                write_span(w,source,clause->fields[0]);
                md_write(w,",\"値列\":");
                write_span(w,source,clause->fields[1]);
                md_write(w,",\"題名\":");
                write_span(w,source,clause->fields[1]);
                md_write(w,",\"集計\":");
                md_quote_n(w,clause->output_format,strlen(clause->output_format));
                md_write(w,"}");
            }
        } else if (clause->plan.revision) {
            md_write(w,",\"差替え\":{");
            bool field=false;
            if (clause->plan.count) {
                md_write(w,"\"工程変更\":[");
                for (size_t i=0;i<clause->plan.count;++i) {
                    const MdSurfacePlanTask *task=&clause->plan.tasks[i];
                    if (i) md_write(w,",");
                    md_write(w,"{\"識別\":");
                    write_span(w,source,task->name);
                    if (task->duration_present) {
                        md_write(w,",\"所要分\":");
                        write_surface_uint(w,task->duration_minutes);
                    }
                    if (task->people_present) {
                        md_write(w,",\"人数\":");
                        write_surface_uint(w,task->people);
                    }
                    if (task->predecessor_count) {
                        md_write(w,",\"先行\":[");
                        for (size_t predecessor=0;predecessor<task->predecessor_count;++predecessor) {
                            if (predecessor) md_write(w,",");
                            write_span(w,source,task->predecessors[predecessor]);
                        }
                        md_write(w,"]");
                    }
                    md_write(w,"}");
                }
                md_write(w,"]");
                field=true;
            }
            if (clause->plan.deadline_present) {
                if (field) md_write(w,",");
                md_write(w,"\"期限分\":");
                write_surface_uint(w,clause->plan.deadline_minutes);
                field=true;
            }
            if (clause->plan.people) {
                if (field) md_write(w,",");
                md_write(w,"\"人数\":");
                write_surface_uint(w,clause->plan.people);
                field=true;
            }
            if (clause->plan.parallel_present) {
                if (field) md_write(w,",");
                md_write(w,clause->plan.parallel ? "\"並行可\":true" : "\"並行可\":false");
            }
            md_write(w,"}");
        } else if (clause->plan.count) {
            md_write(w,",\"定義\":{\"工程\":[");
            for (size_t i=0;i<clause->plan.count;++i) {
                const MdSurfacePlanTask *task=&clause->plan.tasks[i];
                if (i) md_write(w,",");
                md_write(w,"{\"識別\":");
                write_span(w,source,task->name);
                md_write(w,",\"所要分\":");
                write_surface_uint(w,task->duration_minutes);
                if (task->predecessor_count) {
                    md_write(w,",\"先行\":[");
                    for (size_t predecessor=0;predecessor<task->predecessor_count;++predecessor) {
                        if (predecessor) md_write(w,",");
                        write_span(w,source,task->predecessors[predecessor]);
                    }
                    md_write(w,"]");
                }
                md_write(w,"}");
            }
            md_write(w,"]");
            if (clause->plan.deadline_present) {
                md_write(w,",\"期限分\":");
                write_surface_uint(w,clause->plan.deadline_minutes);
            }
            if (clause->plan.people) {
                md_write(w,",\"人数\":");
                write_surface_uint(w,clause->plan.people);
            }
            if (clause->plan.parallel_present)
                md_write(w,clause->plan.parallel ? ",\"並行可\":true" : ",\"並行可\":false");
            md_write(w,"}");
        } else if (clause->fields[0].end) {
            MdSurfaceSpan span = clause->fields[0];
            MdJson json;
            if (!md_json_parse(&json,source+span.begin,span.end-span.begin)) { w->ok = false; return; }
            md_write(w,",");
            md_quote_n(w,clause->output_format,strlen(clause->output_format));
            md_write(w,":");
            md_write_json(w,&json,0);
        }
    } else if (clause->kind==MD_SURFACE_SPANISH) {
        md_write(w,"\"目的\":\"専門処理\",\"対象\":\"資料\",\"操作\":{\"演算\":\"短文多言語訳\",\"文体\":");
        md_quote_n(w,clause->style,strlen(clause->style));
        if (clause->referenced_operation) {
            md_write(w,",\"選択\":");md_quote_n(w,clause->referenced_operation,strlen(clause->referenced_operation));
        } else {
            md_write(w,",\"翻訳元\":");md_quote_n(w,clause->output_format,strlen(clause->output_format));
            md_write(w,",\"翻訳先\":");md_quote_n(w,clause->output_locale,strlen(clause->output_locale));
            if (clause->object_kind==MD_SURFACE_TARGET_DOCUMENT_ID) {
                md_write(w,",\"参照\":");write_chat_target(w,source,clause->object_kind,clause->object);
            } else {
                md_write(w,",\"原文位置\":");span_json(w,clause->object);
            }
        }
    } else if (clause->kind == MD_SURFACE_FIELD_REVIEW) {
        md_write(w,"\"目的\":\"専門処理\",\"対象\":\"資料\",\"操作\":{\"演算\":\"資料項目比較\",\"選択\":");
        md_write(w,clause->after_previous ? "\"前回比較\"" : "\"添付資料\"");
        md_write(w,",\"入力位置列\":[");
        for (size_t i=0;i<clause->amount;++i) {
            if (i) md_write(w,",");
            span_json(w,clause->fields[i]);
        }
        md_write(w,"]");
    } else if (clause->kind == MD_SURFACE_SPECIALIZED) {
        md_write(w,"\"目的\":\"専門処理\",\"対象\":\"資料\",\"操作\":{\"演算\":");
        md_quote_n(w,clause->operation,strlen(clause->operation));
        md_write(w,",\"参照\":");
        MdSurfaceSpan pointer=clause->result_pointer;
        if (clause->document_media) {
            md_write(w,"{\"種別\":\"資料\",\"媒体\":");
            md_quote_n(w,clause->document_media,strlen(clause->document_media));
            md_write(w,"}");
        } else if (deps->missing_result && clause->part_reference) {
            md_write(w,"{\"種別\":\"未確定\"");
            write_reference_pointer(w,source,pointer);
            md_write(w,"}");
        } else if (deps->chat_result && (clause->part_reference || pointer.end || clause->table_result_reference ||
                   (clause->after_previous && !strcmp(clause->operation,"JSON値選択")))) {
            md_write(w,"{\"種別\":\"判断\",\"識別\":");
            md_quote_n(w,deps->previous,strlen(deps->previous));
            write_reference_pointer(w,source,pointer);
            md_write(w,"}");
        } else {
            write_chat_target_path(w,source,clause->object_kind,clause->object,pointer);
        }
        if (clause->numeric_selection) md_write(w,",\"数値限定\":true");
        if (clause->comparison_kind != MD_SURFACE_TARGET_NONE) {
            md_write(w,",\"比較参照\":");
            write_chat_target(w,source,clause->comparison_kind,clause->comparison);
        }
        if (clause->referenced_operation) {
            md_write(w,",\"計算種別\":");
            md_quote_n(w,clause->referenced_operation,strlen(clause->referenced_operation));
        }
        if (clause->amount) {
            md_write(w,",\"入力位置列\":[");
            for (size_t i = 0; i < clause->amount; ++i) {
                if (i) md_write(w,",");
                span_json(w,clause->fields[i]);
            }
            md_write(w,"]");
        }
        if (!strcmp(clause->operation,"資料関係照合") &&
            (clause->display_issue || clause->output_format || clause->display_limit)) {
            md_write(w,",\"表示\":{");
            if (clause->display_issue) {
                md_write(w,"\"問題\":");
                md_quote_n(w,clause->display_issue,strlen(clause->display_issue));
            } else {
                if (clause->output_format) {
                    md_write(w,"\"形式\":");
                    md_quote_n(w,clause->output_format,strlen(clause->output_format));
                }
                if (clause->display_limit) {
                    char number[32];
                    int digits=snprintf(number,sizeof number,"%zu",clause->display_limit);
                    if (digits<1 || (size_t)digits>=sizeof number) { w->ok=false; return; }
                    if (clause->output_format) md_write(w,",");
                    md_write(w,"\"最大文字数\":");
                    md_write(w,number);
                    if (clause->output_locale) {
                        md_write(w,",\"言語\":");
                        md_quote_n(w,clause->output_locale,strlen(clause->output_locale));
                    }
                }
            }
            md_write(w,"}");
        }
    } else if (clause->kind == MD_SURFACE_CSV) {
        md_write(w,"\"目的\":\"専門処理\",\"対象\":\"資料\",\"操作\":{\"演算\":\"CSV構造化\",\"形式\":");
        md_quote_n(w,clause->output_format,strlen(clause->output_format));
        md_write(w,",\"参照\":");
        write_chat_target(w,source,clause->object_kind,clause->object);
    } else if (clause->kind == MD_SURFACE_ANSWER_AUDIO) {
        md_write(w,"\"目的\":\"専門処理\",\"対象\":\"応答\",\"操作\":{\"演算\":\"応答音声化\",\"参照\":");
        write_chat_target(w,source,clause->object_kind,clause->object);
        if (clause->save_output) md_write(w,",\"保存\":true");
    } else if (clause->kind == MD_SURFACE_SAVE_RESULT) {
        md_write(w,"\"目的\":\"外部作用\",\"対象\":\"出力受渡し\",\"操作\":{\"演算\":\"作用送出\",\"保存成果\":");
        write_chat_target(w,source,clause->object_kind,clause->object);
    } else if (clause->kind == MD_SURFACE_FICTION) {
        md_write(w,"\"目的\":\"専門処理\",\"対象\":\"文章\",\"操作\":{\"演算\":");
        md_write(w,clause->conversational_followup ? "\"創作文数変更\"" : "\"短編創作\"");
        md_write(w,",\"条件\":{");
        if (clause->fiction.issue) {
            md_write(w,"\"不足\":");
            md_quote_n(w,clause->fiction.issue,strlen(clause->fiction.issue));
        } else if (clause->conversational_followup) {
            char count[2]={(char)('0'+clause->fiction.sentences),0};
            md_write(w,"\"文数\":"); md_write(w,count);
        } else {
            const char *keys[]={"ジャンル","調子","読者","文体"};
            const char *values[]={clause->fiction.genre,clause->fiction.tone,clause->fiction.audience,clause->fiction.voice};
            for (size_t i=0;i<4u;++i) {
                if (i) md_write(w,",");
                md_quote_n(w,keys[i],strlen(keys[i])); md_write(w,":");
                md_quote_n(w,values[i],strlen(values[i]));
            }
            char number[8];
            snprintf(number,sizeof number,"%u",(unsigned)clause->fiction.sentences);
            md_write(w,",\"文数\":"); md_write(w,number);
            if (clause->fiction.protagonist.end) { md_write(w,",\"主人公位置\":"); span_json(w,clause->fiction.protagonist); }
            if (clause->fiction.setting.end) { md_write(w,",\"舞台位置\":"); span_json(w,clause->fiction.setting); }
            md_write(w,",\"道具位置\":[");
            for (size_t i=0;i<clause->fiction.prop_count;++i) {
                if (i) md_write(w,",");
                span_json(w,clause->fiction.props[i]);
            }
            md_write(w,"]");
        }
        md_write(w,"}");
    } else if (clause->kind == MD_SURFACE_EVENT) {
        md_write(w,"\"目的\":\"専門処理\",\"対象\":\"会話文脈\",\"操作\":{\"演算\":\"会話文脈更新\",\"発話行為\":");
        md_quote_n(w,clause->operation,strlen(clause->operation));
        if (!strcmp(clause->operation,"選択") && clause->selection) {
            char number[32];
            int length=snprintf(number,sizeof number,"%zu",clause->selection);
            if (length<1 || (size_t)length>=sizeof number) { w->ok=false; return; }
            md_write(w,",\"番号\":");
            md_write(w,number);
        }
        if (!strcmp(clause->operation,"話題復帰") || !strcmp(clause->operation,"話題開始")) {
            md_write(w,",\"話題位置\":"); span_json(w,clause->focus);
            if (clause->message.end) { md_write(w,",\"付記位置\":"); span_json(w,clause->message); }
        } else if (clause->focus.end) {
            md_write(w,",\"焦点位置\":"); span_json(w,clause->focus);
            md_write(w,",\"発話位置\":"); span_json(w,clause->subject);
            if (clause->action.end) { md_write(w,",\"述語位置\":"); span_json(w,clause->action); }
            if (clause->question.end) { md_write(w,",\"質問位置\":"); span_json(w,clause->question); }
            md_write(w,clause->negative_relation ? ",\"否定\":true" : ",\"否定\":false");
        }
        if (clause->predicate_id) {
            md_write(w,",\"述語ID\":");
            md_quote_n(w,clause->predicate_id,strlen(clause->predicate_id));
            md_write(w,",\"意味役割\":[");
            for (size_t i=0;i<clause->semantic_role_count;++i) {
                if (i) md_write(w,",");
                md_write(w,"{\"役割\":");
                md_quote_n(w,clause->semantic_roles[i].name,strlen(clause->semantic_roles[i].name));
                md_write(w,",\"値\":");
                write_span(w,source,clause->semantic_roles[i].source);
                md_write(w,",\"位置\":");
                span_json(w,clause->semantic_roles[i].source);
                md_write(w,"}");
            }
            md_write(w,"]");
        }
    } else if (clause->kind == MD_SURFACE_NEWS_ARTICLE) {
        char number[2] = {(char)('0'+clause->selection),'\0'};
        md_write(w,"\"目的\":\"専門処理\",\"対象\":\"資料\",\"操作\":{\"演算\":\"ニュース記事照会\",\"番号\":");
        md_write(w,number);
    } else if (clause->kind == MD_SURFACE_SAVED_NEWS) {
        md_write(w,"\"目的\":\"専門処理\",\"対象\":\"資料\",\"操作\":{\"演算\":\"ニュース本文選択\",\"対象日\":");
        if (clause->operation) md_quote_n(w,clause->operation,strlen(clause->operation));
        else write_span(w,source,clause->object);
    } else if (clause->kind == MD_SURFACE_WEB_CATALOG) {
        char url[MD_WEB_URL_LIMIT+1u];
        if (!md_web_catalog_request((MdWebCatalog)clause->selection,source+clause->object.begin,
                                    clause->object.end-clause->object.begin,url)) { w->ok = false; return; }
        md_write(w,"\"目的\":\"原典候補の探索\",\"対象\":\"公開資料\",\"操作\":{\"演算\":\"書誌候補探索\",\"URL\":");
        md_quote_n(w,url,strlen(url));
        write_web_reuse_policy(w);
    } else if (clause->kind == MD_SURFACE_WEB_CANDIDATE) {
        char number[2] = {(char)('0'+clause->selection),'\0'};
        md_write(w,"\"目的\":\"原典の取得\",\"対象\":\"公開資料\",\"操作\":{\"演算\":\"ウェブ取得\"");
        write_web_reuse_policy(w);
        md_write(w,",\"候補選択\":{");
        if (clause->object.end>clause->object.begin) {
            md_write(w,"\"作用ID\":");
            write_span(w,source,clause->object);
        } else md_write(w,"\"直近\":true");
        md_write(w,",\"番号\":");
        md_write(w,number);
        md_write(w,"}");
    } else if (clause->kind == MD_SURFACE_WEB_SOURCE || clause->kind == MD_SURFACE_WEB_CONTINUE) {
        md_write(w,"\"目的\":\"原典の取得\",\"対象\":\"公開資料\",\"操作\":{\"演算\":\"ウェブ取得\"");
        if (clause->kind == MD_SURFACE_WEB_CONTINUE) {
            md_write(w,",\"続行\":true");
            if (clause->object.end) {
                md_write(w,",\"前回判断ID\":");
                write_span(w,source,clause->object);
            }
        } else {
            write_web_reuse_policy(w);
            md_write(w,",\"URL\":");
            write_span(w,source,clause->object);
        }
    } else if (clause->kind == MD_SURFACE_CONVERSION) {
        md_write(w,"\"目的\":\"専門処理\",\"対象\":\"数量\",\"操作\":{\"演算\":\"単位換算\"");
        if (clause->conversion_source_quantity) {
            md_write(w,",\"数量条件位置\":");
            span_json(w,clause->conversion_selector);
        } else if (!clause->conversion_source_judgment) {
            md_write(w,",\"数値位置\":");
            span_json(w,clause->conversion_amount);
            md_write(w,",\"元単位位置\":");
            span_json(w,clause->conversion_from);
        }
        md_write(w,",\"換算先位置\":");
        span_json(w,clause->conversion_to);
        if (clause->object_kind != MD_SURFACE_TARGET_NONE) {
            md_write(w,",\"参照\":");
            write_chat_target(w,source,clause->object_kind,clause->object);
        }
    } else if (clause->kind == MD_SURFACE_DOCUMENT) {
        md_write(w,"\"目的\":\"引用\",\"対象\":\"資料\",\"操作\":{\"演算\":\"引用\",\"選択\":");
        if (clause->document_reference == MD_SURFACE_REFERENCE_ID) {
            md_write(w,"\"識別\",\"対象ID\":");
            write_span(w,source,clause->object);
        } else if (clause->document_reference == MD_SURFACE_REFERENCE_LATEST) {
            md_write(w,"\"直近\"");
        } else {
            md_write(w,"\"原文\",\"資料位置\":");
            span_json(w,clause->object);
        }
    } else {
        md_write(w,"\"目的\":\"意味の確定\",\"対象\":\"未確定\",\"操作\":{\"演算\":\"未解決\"");
        if (clause->unresolved_quantity_goal != MD_SURFACE_QUANTITY_GOAL_NONE) {
            md_write(w,clause->unresolved_quantity_goal == MD_SURFACE_QUANTITY_GOAL_REMAINDER ?
                     ",\"数量目標\":{\"種別\":\"残数\",\"原文位置\":" :
                     ",\"数量目標\":{\"種別\":\"合計\",\"原文位置\":");
            span_json(w,clause->unresolved_quantity_span);
            if (clause->quantity_property.end) {
                md_write(w,",\"性質位置\":");
                span_json(w,clause->quantity_property);
                md_write(w,",\"範囲位置\":");
                span_json(w,clause->quantity_topic);
            }
            md_write(w,"}");
        }
    }
    md_write(w,"},\"条件参照\":[");
    bool have_condition=false;
    if (clause->condition_reference_count>MD_CONDITION_REFERENCE_LIMIT ||
        (clause->condition_exception && clause->condition_reference_count>1u)) {
        w->ok=false;
        return;
    }
    if (clause->condition_reference_count) {
        for (size_t i=0;i<clause->condition_reference_count;++i) {
            if (have_condition) md_write(w,",");
            if (clause->condition_exception) md_write(w,"{\"識別\":");
            write_span(w,source,clause->condition_references[i]);
            if (clause->condition_exception) md_write(w,",\"否定\":true}");
            have_condition=true;
        }
    } else if (clause->condition.end && !clause->condition_revision_request) {
        if (clause->condition_exception) md_write(w,"{\"識別\":");
        write_span(w,source,clause->condition);
        if (clause->condition_exception) md_write(w,",\"否定\":true}");
        have_condition=true;
    }
    if (deps->condition[0]) {
        if (have_condition) md_write(w,",");
        md_quote_n(w,deps->condition,strlen(deps->condition));
    }
    md_write(w,"],\"制約\":{");
    bool first = true;
    if (clause->negative_request) {
        md_write(w,"\"操作否定\":true");
        first = false;
    }
    if (clause->quantity_selector.end && clause->negative_relation) {
        if (!first) md_write(w,",");
        md_write(w,"\"数量前提否定\":true");
        first = false;
    }
    if (clause->unresolved_condition.end && !deps->condition[0]) {
        if (!first) md_write(w,",");
        if (has_guard_expression) {
            md_write(w,"\"条件式\":");
            write_condition_expression(w,guard_source,&guard_expression,guard_expression.root);
        } else {
            md_write(w,clause->condition_exception ? "\"未解決例外\":" : "\"未解決条件\":");
            write_span(w,source,clause->unresolved_condition);
        }
        first = false;
    }
    bool related_quantity = clause->quantity_relation != MD_SURFACE_QUANTITY_NONE;
    if (!clause->quantity_selector.end && (clause->left.unit.end || clause->right.unit.end || related_quantity)) {
        if (!first) md_write(w,",");
        md_write(w,"\"数量単位\":[");
        for (size_t i = 0; i < terms; ++i) {
            const MdSurfaceOperand *term = operands[i];
            if (i) md_write(w,",");
            if (term->unit_id && (term->unit.end || related_quantity))
                md_quote_n(w,term->unit_id,strlen(term->unit_id));
            else if (!term->unit.end) md_write(w,"null");
            else write_span(w,source,term->unit);
        }
        md_write(w,"]");
        first = false;
    }
    if (!clause->quantity_selector.end && clause->left.quantity_span.end && clause->right.quantity_span.end) {
        if (!first) md_write(w,",");
        md_write(w,"\"数量根拠\":[");
        for (size_t i = 0; i < terms; ++i) {
            if (i) md_write(w,",");
            span_json(w,operands[i]->quantity_span);
        }
        md_write(w,"]");
        first = false;
    }
    if (clause->persist_quantity_groups) {
        if (!first) md_write(w,",");
        md_write(w,"\"数量群\":[");
        for (size_t i = 0; i < terms; ++i) {
            if (i) md_write(w,",");
            span_json(w,operands[i]->quantity_group);
        }
        md_write(w,"]");
        first = false;
    }
    if (clause->counted_target.end) {
        if (!first) md_write(w,",");
        md_write(w,"\"計数対象\":");
        span_json(w,clause->counted_target);
        first = false;
    }
    if (clause->quantity_relation != MD_SURFACE_QUANTITY_NONE) {
        if (!first) md_write(w,",");
        md_write(w,clause->quantity_relation == MD_SURFACE_QUANTITY_SUBSET ?
                 "\"数量関係\":{\"種類\":\"全体部分\",\"原文位置\":" :
                 "\"数量関係\":{\"種類\":\"取出し\",\"原文位置\":");
        span_json(w,clause->quantity_relation_span);
        if (clause->quantity_scope.end) {
            md_write(w,",\"範囲\":");
            span_json(w,clause->quantity_scope);
        }
        md_write(w,"}");
        first = false;
    }
    if (clause->time_kind) {
        if (!first) md_write(w,",");
        md_write(w,"\"時点\":{\"識別\":");
        md_quote_n(w,clause->time_kind,strlen(clause->time_kind));
        md_write(w,",\"原文位置\":");
        span_json(w,clause->temporal);
        md_write(w,"}");
    }
    md_write(w,"},\"原文位置\":");
    span_json(w,clause->span);
}

static void write_origin_text(MdWriter *w, const MdScope *scope, const char *mode,
                               const char *text, size_t length) {
    md_write(w,"\"本体\":{\"主体\":");
    md_quote_n(w,scope->actor,strlen(scope->actor));
    md_write(w,",\"入力種別\":");
    md_quote_n(w,mode,strlen(mode));
    md_write(w,",\"原文\":");
    md_quote_n(w,text,length);
}

static void write_condition_term(MdWriter *w, const char *source, const MdSurfaceOperand *term) {
    if (term->condition_reference) {
        md_write(w,"{\"種別\":\"条件参照\",\"識別\":");
        write_span(w,source,term->reference);
    } else if (term->reference.end) {
        md_write(w,"{\"種別\":\"根拠参照\",\"識別\":");
        write_span(w,source,term->reference);
    } else if (term->unit_id) {
        char exact[256];
        if (!md_math_canonicalize_text(term->integer,strlen(term->integer),exact,sizeof exact)) {
            w->ok=false;
            return;
        }
        md_write(w,"{\"種別\":\"数量\",\"値\":");
        md_write(w,exact);
        md_write(w,",\"単位ID\":");
        md_quote_n(w,term->unit_id,strlen(term->unit_id));
        md_write(w,"}");
        return;
    } else if (strchr(term->integer,'/')) {
        char exact[256];
        if (!md_math_canonicalize_text(term->integer,strlen(term->integer),exact,sizeof exact)) {
            w->ok=false;
            return;
        }
        md_write(w,exact);
        return;
    } else {
        md_write(w,strchr(term->integer,'.') ?
                 "{\"種別\":\"有限十進\",\"値\":" :
                 "{\"種別\":\"整数\",\"値\":");
        md_quote_n(w,term->integer,strlen(term->integer));
    }
    md_write(w,"}");
}

static void write_condition_expression(MdWriter *w, const char *source,
                                        const MdSurfaceCondition *condition, size_t index) {
    static const char *const operators[] = {
        [MD_PREDICATE_EQUAL]="等値",[MD_PREDICATE_LESS]="未満",[MD_PREDICATE_AT_MOST]="以下",
        [MD_PREDICATE_GREATER]="超過",[MD_PREDICATE_AT_LEAST]="以上",[MD_PREDICATE_EXISTS]="存在",
        [MD_PREDICATE_NOT]="否定",[MD_PREDICATE_AND]="論理積",[MD_PREDICATE_OR]="論理和"
    };
    const MdSurfaceConditionNode *node = &condition->nodes[index];
    const char *operation = operators[node->kind];
    md_write(w,"{\"演算\":");
    md_quote_n(w,operation,strlen(operation));
    if (node->kind == MD_PREDICATE_AND || node->kind == MD_PREDICATE_OR) {
        md_write(w,",\"項\":[");
        write_condition_expression(w,source,condition,node->left);
        md_write(w,",");
        write_condition_expression(w,source,condition,node->right);
        md_write(w,"]");
    } else if (node->kind == MD_PREDICATE_NOT) {
        md_write(w,",\"項\":");
        write_condition_expression(w,source,condition,node->left);
    } else if (node->kind == MD_PREDICATE_EXISTS) {
        md_write(w,",\"項\":");
        write_condition_term(w,source,&node->first);
    } else {
        md_write(w,",\"左\":");
        write_condition_term(w,source,&node->first);
        md_write(w,",\"右\":");
        write_condition_term(w,source,&node->second);
    }
    md_write(w,"}");
}

static MdStatus prepare_condition(const MdScope *scope, size_t turn, const char *source, size_t n,
                                   const char *condition_source,
                                   const MdSurfaceCondition *condition, const char *version,
                                   const char *replaces, MdInput *input) {
    char oid[MD_ID_LIMIT+1], id[MD_ID_LIMIT+1], pid[MD_ID_LIMIT+1];
    const char *record_kind=condition->register_condition ? "条件" : "要求";
    if (!md_make_id(oid,"origin",turn) ||
        !md_make_id(id,condition->register_condition ? "condition" : "request",turn) ||
        (!condition->register_condition && !md_make_id(pid,"process",turn))) return MD_ERROR;
    *input = (MdInput){.source=source,.source_len=n,.condition_replaces=replaces};
    MdWriter origin = {input->origin,0,sizeof(input->origin),true};
    md_record_start(&origin,"原文",oid,scope);
    write_origin_text(&origin,scope,"自然文",source,n);
    md_write(&origin,",\"入力版\":");
    md_quote_n(&origin,version,strlen(version));
    md_write(&origin,"}}");

    MdWriter record = {input->request,0,sizeof(input->request),true};
    md_record_start(&record,record_kind,id,scope);
    if (condition->register_condition) {
        md_write(&record,"\"本体\":{\"式\":");
        write_condition_expression(&record,condition_source,condition,condition->root);
        md_write(&record,"}}");
    } else {
        char end[32];
        int length=snprintf(end,sizeof end,"%zu",n);
        if (length<1 || (size_t)length>=sizeof end) return MD_ERROR;
        md_write(&record,"\"依存\":[{\"役割\":\"原文\",\"対象ID\":");
        md_quote_n(&record,oid,strlen(oid));
        md_write(&record,"}],\"本体\":{\"処理ID\":");
        md_quote_n(&record,pid,strlen(pid));
        md_write(&record,",\"原文参照\":");
        md_quote_n(&record,oid,strlen(oid));
        md_write(&record,",\"主語\":");
        md_quote_n(&record,scope->actor,strlen(scope->actor));
        md_write(&record,",\"目的\":\"条件評価\",\"対象\":\"条件式\",\"操作\":{\"演算\":\"条件評価\",\"式\":");
        write_condition_expression(&record,condition_source,condition,condition->root);
        md_write(&record,"},\"条件参照\":[],\"制約\":{},\"原文位置\":{\"開始\":0,\"終了\":");
        md_write(&record,end);
        md_write(&record,"}}}");
    }
    return origin.ok && record.ok ? MD_OK : MD_REJECTED;
}

static MdStatus prepare_relation_rule(const MdScope *scope,size_t turn,const char *source,size_t n,
                                      const MdSurface *rule,const char *version,MdInput *input)
{
    if (rule->negative_request || rule->unresolved_condition.end || rule->condition_exception ||
        !rule->rule_premise_count || rule->rule_premise_count>MD_SURFACE_RULE_PREMISE_LIMIT)
        return MD_REJECTED;
    char oid[MD_ID_LIMIT+1], eid[MD_ID_LIMIT+1];
    if (!md_make_id(oid,"origin",turn) || !md_make_id(eid,"evidence",turn)) return MD_ERROR;
    *input=(MdInput){.source=source,.source_len=n};
    MdWriter origin={input->origin,0,sizeof input->origin,true};
    md_record_start(&origin,"原文",oid,scope);
    write_origin_text(&origin,scope,"自然文",source,n);
    md_write(&origin,",\"入力版\":");
    md_quote_n(&origin,version,strlen(version));
    md_write(&origin,"}}");

    const bool variable=rule->rule_variable.end!=0;
    MdWriter record={input->request,0,sizeof input->request,true};
    md_record_start(&record,"根拠",eid,scope);
    md_write(&record,"\"本体\":{\"情報源区分\":\"明示入力\",\"認識種別\":\"仮定\",\"規則\":{\"前件\":[");
    for (size_t i=0;i<rule->rule_premise_count;++i) {
        const MdSurfaceRuleAtom *premise=&rule->rule_premises[i];
        if (i) md_write(&record,",");
        write_is_a(&record,source,variable ? rule->rule_variable : premise->subject,
                   premise->object,premise->negative,variable);
    }
    md_write(&record,"],\"後件\":");
    write_is_a(&record,source,variable ? rule->rule_variable : rule->rule_subject,
               rule->rule_object,rule->rule_negative,variable);
    md_write(&record,"}");
    if (rule->condition.end) {
        md_write(&record,",\"適用条件\":[");
        write_span(&record,source,rule->condition);
        md_write(&record,"]");
    }
    md_write(&record,"}}");
    return origin.ok && record.ok ? MD_OK : MD_REJECTED;
}

static bool budgeted_document(const MdSurfaceDocument *document)
{
    const MdSurface *clause=&document->clauses[0];
    return document->count==1u && clause->display_limit && !clause->display_issue &&
           clause->operation && !strcmp(clause->operation,"資料関係照合");
}

static void write_surface_meaning(MdWriter *w,const char *source,
                                  const MdSurface *clauses,size_t count,bool serial_sources,
                                  bool save_complete,const SurfaceDependencies *deps,
                                  const MdInputProfile *profile,MdSurfaceSpan span)
{
    if (!clauses || !count || count>MD_SURFACE_CLAUSES) { w->ok=false; return; }
    if (count==1u) {
        write_clause(w,source,&clauses[0],&deps[0],profile);
        return;
    }
    md_write(w,"\"目的\":\"複合依頼\",\"対象\":\"処理集合\",\"操作\":{\"演算\":\"複合\"");
    if (serial_sources) md_write(w,",\"連続取得\":true");
    md_write(w,",\"部分\":[");
    for (size_t i=0;i<count;++i) {
        char part[24];
        if (!part_name(part,i)) { w->ok=false; return; }
        if (i) md_write(w,",");
        md_write(w,"{\"部分ID\":");
        md_quote_n(w,part,strlen(part));
        md_write(w,",\"依存\":");
        write_dependencies(w,&clauses[i],&deps[i],NULL);
        md_write(w,",");
        write_clause(w,source,&clauses[i],&deps[i],profile);
        if (clauses[i].after_previous) md_write(w,",\"順序\":\"前の部分の後\"");
        md_write(w,"}");
    }
    md_write(w,"]");
    if (save_complete) md_write(w,",\"全件保存\":true");
    md_write(w,"},\"条件参照\":[],\"制約\":{},\"原文位置\":");
    span_json(w,span);
}

static bool write_surface_interpretation_parts(MdWriter *w,const MdSurface *clauses,size_t count,
                                               bool serial_sources,bool save_complete,
                                               const SurfaceDependencies *deps,size_t number,
                                               const char *source,MdSurfaceSpan span,const char *origin,
                                               const MdInputProfile *profile)
{
    if (!clauses || !count || count>MD_SURFACE_CLAUSES || !deps ||
        number>MD_SURFACE_INTERPRETATIONS)
        return false;
    char id[32];
    int written=snprintf(id,sizeof id,"meaning%zu",number);
    if (written<1 || (size_t)written>=sizeof id) return false;
    md_write(w,"{\"識別\":");
    md_quote_n(w,id,(size_t)written);
    md_write(w,",\"依存\":");
    const SurfaceDependencies empty={0};
    write_dependencies(w,&clauses[0],count==1u ? &deps[0] : &empty,origin);
    md_write(w,",");
    write_surface_meaning(w,source,clauses,count,serial_sources,save_complete,deps,profile,span);
    md_write(w,"}");
    return w->ok;
}

static bool write_surface_interpretation(MdWriter *w,const MdSurfaceInterpretation *meaning,
                                         size_t number,const char *source,size_t source_bytes,
                                         size_t turn,const char *origin,
                                         const MdInputProfile *profile,
                                         const MdInputContext *previous_context)
{
    if (!meaning || !meaning->count || meaning->count>MD_SURFACE_CLAUSES) return false;
    SurfaceDependencies deps[MD_SURFACE_CLAUSES];
    for (size_t i=0;i<meaning->count;++i)
        if (!surface_dependencies(meaning->clauses,meaning->count,source,turn,i,profile,
                                  previous_context,&deps[i])) return false;
    return write_surface_interpretation_parts(w,meaning->clauses,meaning->count,
                                               meaning->serial_sources,meaning->save_complete,
                                               deps,number,source,(MdSurfaceSpan){0,source_bytes},origin,
                                               profile);
}

static bool same_surface_dependencies(const MdSurface *clause,const SurfaceDependencies *left,
                                      const SurfaceDependencies *right)
{
    if (left->chat_result!=right->chat_result || left->chat_evidence!=right->chat_evidence ||
        left->missing_result!=right->missing_result || left->typed_quantity!=right->typed_quantity ||
        strcmp(left->previous,right->previous) || strcmp(left->condition,right->condition)) return false;
    for (size_t i=0;i<2u;++i) {
        const char *a=left->inline_id[i],*b=right->inline_id[i];
        if (!a || !b) { if (a!=b) return false; continue; }
        size_t length=reference_length(i ? &clause->right : &clause->left,a);
        if (length!=reference_length(i ? &clause->right : &clause->left,b) ||
            memcmp(a,b,length)) return false;
    }
    return true;
}

static bool dependency_is_part(const char *id,size_t turn,size_t part)
{
    char expected[MD_ID_LIMIT+1];
    int n=snprintf(expected,sizeof expected,"judgment-%zu.part-%zu",turn,part+1u);
    return n>0 && (size_t)n<sizeof expected && !strcmp(id,expected);
}

static bool dependency_targets_turn_part(const MdSurface *clause,const SurfaceDependencies *deps,
                                         size_t turn)
{
    if (deps->previous[0])
        for (size_t i=0;i<MD_SURFACE_CLAUSES;++i)
            if (dependency_is_part(deps->previous,turn,i)) return true;
    for (size_t i=0;i<2u;++i) {
        const char *id=deps->inline_id[i];
        if (!id) continue;
        size_t length=reference_length(i ? &clause->right : &clause->left,id);
        char expected[MD_ID_LIMIT+1];
        for (size_t part=0;part<MD_SURFACE_CLAUSES;++part) {
            int n=snprintf(expected,sizeof expected,"judgment-%zu.part-%zu",turn,part+1u);
            if (n>0 && (size_t)n==length && !memcmp(id,expected,length)) return true;
        }
    }
    return false;
}

static bool independent_surface_regions(const MdSurfaceDocument *document,const char *source,
                                        size_t turn,const MdInputProfile *profile,
                                        const MdInputContext *previous_context,
                                        size_t *prefix_out,size_t *suffix_out)
{
    if (prefix_out) *prefix_out=0;
    if (suffix_out) *suffix_out=0;
    if (!document || !profile->surface.compound_clause_candidates ||
        !profile->surface.unresolved_candidate_ties || document->interpretations_truncated ||
        document->interpretation_count<2u || document->interpretation_count>MD_SURFACE_INTERPRETATIONS)
        return false;
    const MdSurfaceInterpretation *first=&document->interpretations[0];
    if (!first->count || first->count>MD_SURFACE_CLAUSES || first->serial_sources) return false;
    size_t minimum=first->count;
    for (size_t candidate=1;candidate<document->interpretation_count;++candidate) {
        const MdSurfaceInterpretation *meaning=&document->interpretations[candidate];
        if (!meaning->count || meaning->count>MD_SURFACE_CLAUSES ||
            meaning->save_complete!=first->save_complete ||
            meaning->serial_sources!=first->serial_sources) return false;
        if (meaning->count<minimum) minimum=meaning->count;
    }
    size_t common=0;
    while (common<minimum) {
        const MdSurface *clause=&first->clauses[common];
        bool shared=true;
        for (size_t candidate=1;candidate<document->interpretation_count;++candidate) {
            const MdSurfaceInterpretation *meaning=&document->interpretations[candidate];
            if (!md_surface_same_meaning(clause,&meaning->clauses[common])) { shared=false; break; }
        }
        if (!shared) break;
        ++common;
    }
    size_t suffix=0;
    while (common+suffix<minimum) {
        const MdSurface *clause=&first->clauses[first->count-1u-suffix];
        bool shared=true;
        for (size_t candidate=1;candidate<document->interpretation_count;++candidate) {
            const MdSurfaceInterpretation *meaning=&document->interpretations[candidate];
            if (!md_surface_same_meaning(clause,&meaning->clauses[meaning->count-1u-suffix])) {
                shared=false;
                break;
            }
        }
        if (!shared) break;
        ++suffix;
    }
    if (!common && !suffix) return false;
    for (size_t candidate=0;candidate<document->interpretation_count;++candidate)
        if (document->interpretations[candidate].count<=common+suffix) return false;
    SurfaceDependencies shared_dependencies[MD_SURFACE_CLAUSES];
    for (size_t i=0;i<common;++i) {
        if (!surface_dependencies(first->clauses,first->count,source,turn,i,profile,
                                  previous_context,&shared_dependencies[i]) ||
            shared_dependencies[i].missing_result) return false;
        for (size_t candidate=1;candidate<document->interpretation_count;++candidate) {
            SurfaceDependencies other;
            if (!surface_dependencies(document->interpretations[candidate].clauses,
                                      document->interpretations[candidate].count,source,turn,i,
                                      profile,previous_context,&other) ||
                other.missing_result ||
                !same_surface_dependencies(&first->clauses[i],&shared_dependencies[i],&other))
                return false;
        }
    }
    for (size_t candidate=0;candidate<document->interpretation_count;++candidate) {
        const MdSurfaceInterpretation *meaning=&document->interpretations[candidate];
        size_t end=meaning->count-suffix;
        for (size_t i=common;i<end;++i) {
            const MdSurface *remaining=&meaning->clauses[i];
            SurfaceDependencies deps;
            if (remaining->part_reference || remaining->after_previous ||
                !surface_dependencies(meaning->clauses,meaning->count,source,turn,i,profile,
                                      previous_context,&deps) || deps.missing_result ||
                dependency_targets_turn_part(remaining,&deps,turn)) return false;
        }
    }
    for (size_t i=0;i<suffix;++i) {
        size_t first_index=first->count-suffix+i;
        const MdSurface *clause=&first->clauses[first_index];
        if (clause->part_reference || clause->after_previous ||
            !surface_dependencies(first->clauses,first->count,source,turn,first_index,profile,
                                  previous_context,&shared_dependencies[i]) ||
            shared_dependencies[i].missing_result ||
            dependency_targets_turn_part(clause,&shared_dependencies[i],turn)) return false;
        for (size_t candidate=1;candidate<document->interpretation_count;++candidate) {
            const MdSurfaceInterpretation *meaning=&document->interpretations[candidate];
            size_t index=meaning->count-suffix+i;
            SurfaceDependencies other;
            if (meaning->clauses[index].part_reference || meaning->clauses[index].after_previous ||
                !surface_dependencies(meaning->clauses,meaning->count,source,turn,index,profile,
                                      previous_context,&other) || other.missing_result ||
                dependency_targets_turn_part(&meaning->clauses[index],&other,turn) ||
                !same_surface_dependencies(clause,&shared_dependencies[i],&other)) return false;
        }
    }
    if (prefix_out) *prefix_out=common;
    if (suffix_out) *suffix_out=suffix;
    return true;
}

static MdStatus prepare_factored_ambiguity(const MdScope *scope,size_t turn,const char *source,size_t n,
                                           const char *version,
                                           const MdSurfaceDocument *document,size_t common,size_t suffix,
                                           const MdInputProfile *profile,
                                           const MdInputContext *previous_context,MdInput *input)
{
    char oid[MD_ID_LIMIT+1],qid[MD_ID_LIMIT+1],pid[MD_ID_LIMIT+1];
    if (!md_make_id(oid,"origin",turn) || !md_make_id(qid,"request",turn) ||
        !md_make_id(pid,"process",turn)) return MD_ERROR;
    input->source=source;
    input->source_len=n;
    input->rechecking=false;
    input->effect_access=NULL;
    input->knowledge=NULL;
    input->web_access=NULL;
    MdWriter origin={input->origin,0,sizeof input->origin,true};
    md_record_start(&origin,"原文",oid,scope);
    write_origin_text(&origin,scope,"自然文",source,n);
    md_write(&origin,",\"入力版\":");
    md_quote_n(&origin,version,strlen(version));
    md_write(&origin,"}}");
    if (!origin.ok) return MD_REJECTED;

    MdWriter w={input->request,0,sizeof input->request,true};
    md_record_start(&w,"要求",qid,scope);
    md_write(&w,"\"依存\":[{\"役割\":\"原文\",\"対象ID\":");
    md_quote_n(&w,oid,strlen(oid));
    md_write(&w,"}],\"本体\":{\"処理ID\":");
    md_quote_n(&w,pid,strlen(pid));
    md_write(&w,",\"原文参照\":");
    md_quote_n(&w,oid,strlen(oid));
    md_write(&w,",\"主語\":");
    md_quote_n(&w,scope->actor,strlen(scope->actor));
    md_write(&w,",\"目的\":\"複合依頼\",\"対象\":\"処理集合\",\"操作\":{\"演算\":\"複合\"");
    const MdSurfaceInterpretation *first=&document->interpretations[0];
    if (first->serial_sources) md_write(&w,",\"連続取得\":true");
    md_write(&w,",\"部分\":[");
    SurfaceDependencies deps[MD_SURFACE_CLAUSES];
    for (size_t i=0;i<common;++i)
        if (!surface_dependencies(first->clauses,first->count,source,turn,i,profile,
                                 previous_context,&deps[i])) return MD_REJECTED;
    for (size_t i=0;i<common;++i) {
        char part[24];
        if (!part_name(part,i)) return MD_ERROR;
        if (i) md_write(&w,",");
        md_write(&w,"{\"部分ID\":");
        md_quote_n(&w,part,strlen(part));
        md_write(&w,",\"依存\":");
        write_dependencies(&w,&first->clauses[i],&deps[i],NULL);
        md_write(&w,",");
        write_clause(&w,source,&first->clauses[i],&deps[i],profile);
        if (first->clauses[i].after_previous) md_write(&w,",\"順序\":\"前の部分の後\"");
        md_write(&w,"}");
    }
    char unresolved_part[24];
    if (!part_name(unresolved_part,common)) return MD_ERROR;
    size_t begin=n,end=0;
    for (size_t i=0;i<document->interpretation_count;++i) {
        const MdSurfaceInterpretation *meaning=&document->interpretations[i];
        size_t residual_end=meaning->count-suffix;
        for (size_t clause=common;clause<residual_end;++clause) {
            const MdSurfaceSpan span=meaning->clauses[clause].span;
            if (span.begin>=span.end || span.end>n) return MD_REJECTED;
            if (span.begin<begin) begin=span.begin;
            if (span.end>end) end=span.end;
        }
    }
    if (begin>=end) return MD_REJECTED;
    if (common) md_write(&w,",");
    md_write(&w,"{\"部分ID\":");
    md_quote_n(&w,unresolved_part,strlen(unresolved_part));
    md_write(&w,",\"依存\":[],\"目的\":\"意味の確定\",\"対象\":\"未確定\",\"操作\":{\"演算\":\"未解決\",\"解釈候補\":[");
    for (size_t i=0;i<document->interpretation_count;++i) {
        const MdSurfaceInterpretation *meaning=&document->interpretations[i];
        size_t residual_end=meaning->count-suffix;
        size_t residual_count=residual_end-common;
        SurfaceDependencies residual_dependencies[MD_SURFACE_CLAUSES];
        for (size_t clause=common;clause<residual_end;++clause)
            if (!surface_dependencies(meaning->clauses,meaning->count,source,turn,clause,profile,
                                      previous_context,&residual_dependencies[clause-common]))
                return MD_REJECTED;
        if (i) md_write(&w,",");
        if (!write_surface_interpretation_parts(&w,&meaning->clauses[common],residual_count,
                                                meaning->serial_sources,meaning->save_complete,
                                                residual_dependencies,i+1u,source,
                                                (MdSurfaceSpan){meaning->clauses[common].span.begin,
                                                                meaning->clauses[residual_end-1u].span.end},
                                                oid,profile))
            return MD_REJECTED;
    }
    md_write(&w,"]},\"条件参照\":[],\"制約\":{},\"原文位置\":");
    span_json(&w,(MdSurfaceSpan){begin,end});
    md_write(&w,"}");
    for (size_t i=0;i<suffix;++i) {
        size_t clause=first->count-suffix+i;
        SurfaceDependencies suffix_dependencies;
        if (!surface_dependencies(first->clauses,first->count,source,turn,clause,profile,
                                  previous_context,&suffix_dependencies)) return MD_REJECTED;
        char part[24];
        if (!part_name(part,common+1u+i)) return MD_ERROR;
        md_write(&w,",{\"部分ID\":");
        md_quote_n(&w,part,strlen(part));
        md_write(&w,",\"依存\":");
        write_dependencies(&w,&first->clauses[clause],&suffix_dependencies,NULL);
        md_write(&w,",");
        write_clause(&w,source,&first->clauses[clause],&suffix_dependencies,profile);
        md_write(&w,"}");
    }
    if (first->save_complete) md_write(&w,",\"全件保存\":true");
    md_write(&w,"},\"条件参照\":[],\"制約\":{},\"原文位置\":");
    span_json(&w,(MdSurfaceSpan){0,n});
    md_write(&w,"}}");
    return w.ok && origin.ok ? MD_OK : MD_REJECTED;
}

static MdStatus prepare_ambiguous_surface(const MdScope *scope,size_t turn,const char *source,size_t n,
                                          MdInputGrammar grammar,const char *version,
                                          const MdSurfaceDocument *document,
                                          const MdInputProfile *profile,
                                          const MdInputContext *previous_context,MdInput *input)
{
    size_t common=0,suffix=0;
    if (independent_surface_regions(document,source,turn,profile,previous_context,&common,&suffix))
        return prepare_factored_ambiguity(scope,turn,source,n,version,document,common,suffix,
                                          profile,previous_context,input);
    MdStatus status=prepare(scope,turn,source,n,false,grammar,version,true,input);
    if (status!=MD_OK || !document->interpretation_count ||
        document->interpretation_count>MD_SURFACE_INTERPRETATIONS) return status;
    char origin[MD_ID_LIMIT+1];
    if (!md_make_id(origin,"origin",turn)) return MD_ERROR;
    const char *marker=strstr(input->request,"},\"条件参照\":[");
    if (!marker) return MD_ERROR;
    size_t prefix=(size_t)(marker-input->request);
    char request[sizeof input->request];
    memcpy(request,input->request,prefix);
    request[prefix]='\0';
    MdWriter w={request,prefix,sizeof request,true};
    md_write(&w,",\"解釈候補\":[");
    for (size_t i=0;i<document->interpretation_count;++i) {
        if (i) md_write(&w,",");
        if (!write_surface_interpretation(&w,&document->interpretations[i],i+1u,source,n,turn,
                                          origin,profile,previous_context)) return MD_REJECTED;
    }
    md_write(&w,"]");
    if (document->interpretations_truncated) md_write(&w,",\"候補超過\":true");
    md_write(&w,marker);
    if (!w.ok) return MD_REJECTED;
    memcpy(input->request,request,w.len+1u);
    return MD_OK;
}

static MdStatus prepare_surface(const MdScope *scope, size_t turn, const char *source, size_t n,
                                const MdSurfaceDocument *document, const MdInputProfile *profile,
                                const MdInputContext *previous_context, MdInput *input) {
    MdInputGrammar grammar=profile->grammar;
    const char *version = input_versions[grammar];
    if (document->count==1u && document->clauses[0].condition_revision_request) {
        MdSurfaceSpan expression=document->clauses[0].condition;
        if (document->ambiguous || !previous_context || !previous_context->condition_id ||
            !expression.end || expression.begin>=expression.end || expression.end>n)
            return MD_REJECTED;
        MdSurfaceCondition condition;
        MdSurfaceConditionStatus parsed=md_surface_condition_profile(
            source+expression.begin,expression.end-expression.begin,profile->surface,&condition);
        if (parsed!=MD_SURFACE_CONDITION) return MD_REJECTED;
        condition.register_condition=true;
        return prepare_condition(scope,turn,source,n,source+expression.begin,&condition,version,
                                 previous_context->condition_id,input);
    }
    if (document->ambiguous)
        return version ? prepare_ambiguous_surface(scope,turn,source,n,grammar,version,document,
                                                    profile,previous_context,input) : MD_REJECTED;
    if (document->count==1u && !document->save_complete && !document->serial_sources &&
        document->clauses[0].kind==MD_SURFACE_RELATION_RULE) {
        if (profile->surface.c70_revision<125u) return MD_REJECTED;
        return prepare_relation_rule(scope,turn,source,n,&document->clauses[0],version,input);
    }
    char oid[MD_ID_LIMIT+1], qid[MD_ID_LIMIT+1], pid[MD_ID_LIMIT+1];
    if (!md_make_id(oid,"origin",turn) || !md_make_id(qid,"request",turn) ||
        !md_make_id(pid,"process",turn) || !document->count || document->count > MD_SURFACE_CLAUSES)
        return MD_ERROR;
    SurfaceDependencies deps[MD_SURFACE_CLAUSES];
    for (size_t i = 0; i < document->count; ++i)
        if (!surface_dependencies(document->clauses,document->count,source,turn,i,profile,
                                  previous_context,&deps[i]))
            return MD_REJECTED;
    input->source = source;
    input->source_len = n;
    input->rechecking = false;
    input->effect_access = NULL;
    input->knowledge = NULL;
    input->web_access = NULL;
    MdWriter origin = {input->origin,0,sizeof(input->origin),true};
    md_record_start(&origin,"原文",oid,scope);
    write_origin_text(&origin,scope,"自然文",source,n);
    md_write(&origin,",\"入力版\":");
    md_quote_n(&origin,version,strlen(version));
    if (profile->surface.c70_revision>=30u && budgeted_document(document)) {
        const char *locale=document->clauses[0].output_locale;
        if (!locale) return MD_REJECTED;
        md_write(&origin,",\"表示言語\":");
        md_quote_n(&origin,locale,strlen(locale));
    }
    md_write(&origin,"}}");
    MdWriter w = {input->request,0,sizeof(input->request),true};
    md_record_start(&w,"要求",qid,scope);
    md_write(&w,"\"依存\":");
    const SurfaceDependencies empty = {0};
    write_dependencies(&w,&document->clauses[0],document->count == 1 ? &deps[0] : &empty,oid);
    md_write(&w,",\"本体\":{\"処理ID\":");
    md_quote_n(&w,pid,strlen(pid));
    md_write(&w,",\"原文参照\":");
    md_quote_n(&w,oid,strlen(oid));
    md_write(&w,",\"主語\":");
    md_quote_n(&w,scope->actor,strlen(scope->actor));
    md_write(&w,",");
    write_surface_meaning(&w,source,document->clauses,document->count,document->serial_sources,
                          document->save_complete,deps,profile,(MdSurfaceSpan){0,n});
    md_write(&w,"}}");
    return w.ok && origin.ok ? MD_OK : MD_REJECTED;
}

MdStatus md_input_prepare_document_with_confidence(const MdScope *scope, size_t turn, const char *label,
                                                   const char *citation, const char *source, size_t n,
                                                   const MdDocumentProjection *projection,
                                                   const unsigned *confidence, MdInputGrammar grammar,
                                                   MdInput *input) {
    unsigned c70_revision=md_input_profile(grammar).surface.c70_revision;
    bool attributed=c70_revision==43u;
    bool csv=c70_revision==41u || c70_revision==42u;
    if (attributed!=(confidence!=NULL) ||
        !md_document_encode_with_confidence(scope,turn,label,citation,source,n,projection,csv,
                                            confidence,input->request)) return MD_REJECTED;
    char oid[MD_ID_LIMIT+1];
    if (!md_make_id(oid,"origin",turn)) return MD_ERROR;
    input->source = source;
    input->source_len = n;
    input->rechecking = false;
    input->effect_access = NULL;
    input->knowledge = NULL;
    input->web_access = NULL;
    MdWriter w = {input->origin,0,sizeof(input->origin),true};
    md_record_start(&w,"原文",oid,scope);
    write_origin_text(&w,scope,"資料本文",source,n);
    if (c70_revision==17u || c70_revision==33u || csv || attributed) {
        const char *version=input_versions[grammar];
        md_write(&w,",\"入力版\":");
        md_quote_n(&w,version,strlen(version));
    }
    md_write(&w,",\"資料名称\":");
    md_quote_n(&w,label,strlen(label));
    if (citation) {
        md_write(&w,",\"出所\":");
        md_quote_n(&w,citation,strlen(citation));
    }
    if (confidence) {
        md_write(&w,",\"信頼度\":");
        md_document_confidence_write(&w,*confidence);
    }
    if (projection) {
        md_write(&w,",\"資料構造\":");
        md_document_projection_write(&w,projection);
    }
    md_write(&w,"}}");
    return w.ok ? MD_OK : MD_REJECTED;
}

MdStatus md_input_prepare_document(const MdScope *scope, size_t turn, const char *label, const char *citation,
                                   const char *source, size_t n, const MdDocumentProjection *projection,
                                   MdInputGrammar grammar, MdInput *input) {
    return md_input_prepare_document_with_confidence(scope,turn,label,citation,source,n,projection,
                                                     NULL,grammar,input);
}

static unsigned grammar_revision(MdInputGrammar grammar)
{
    if ((unsigned)grammar>=sizeof input_versions/sizeof *input_versions || !input_versions[grammar])
        return 0u;
    const char *marker=strrchr(input_versions[grammar],'r');
    if (!marker || marker[1]<'0' || marker[1]>'9') return 0u;
    unsigned revision=0u;
    for (const char *at=marker+1;*at;++at) {
        if (*at<'0' || *at>'9') return 0u;
        revision=revision*10u+(unsigned)(*at-'0');
    }
    return revision;
}

MdInputProfile md_input_profile(MdInputGrammar grammar)
{
    MdInputProfile profile={.grammar=grammar};
    bool c50=grammar>=MD_INPUT_C50_R1 && grammar<=MD_INPUT_C50_LAST;
    bool c70=grammar>=MD_INPUT_C70_R1 && grammar<=MD_INPUT_CURRENT;
    unsigned c50_revision=c50 ? (unsigned)(grammar-MD_INPUT_C50_R1)+1u : 0u;
    unsigned c70_revision=c70 ? grammar_revision(grammar) : 0u;
    bool shared_c50_unknown_nouns=(c50 && c50_revision>=70u) || (c70 && c70_revision>=171u);
    bool shared_c50_interactions=(c50 && c50_revision>=71u) || (c70 && c70_revision>=171u);
    profile.core_c50_revision=c50 ? c50_revision :
                              c70 ? (unsigned)(MD_INPUT_C50_LAST-MD_INPUT_C50_R1)+1u : 0u;
    bool c50_shared_language=c50 && grammar>=MD_INPUT_C50_R42;
    bool c50_compositional_completion=c50 && grammar>=MD_INPUT_C50_R45;
    unsigned contextual_questions=0u;
    if (c50 && grammar>=MD_INPUT_C50_R43) {
        contextual_questions=MD_LANGUAGE_CONTEXT_QUESTION_ALL;
        if (grammar>=MD_INPUT_C50_R54) contextual_questions|=MD_LANGUAGE_CONTEXT_QUANTITY_QUESTION;
        if (grammar>=MD_INPUT_C50_R59) contextual_questions|=MD_LANGUAGE_CONTEXT_POLAR_QUESTION;
        if (grammar>=MD_INPUT_C50_R64) contextual_questions|=MD_LANGUAGE_CONTEXT_ANAPHORIC_WH;
        if (c50_revision>=95u) contextual_questions|=MD_LANGUAGE_CONTEXT_INHERITED_ROLE_QUESTION;
    } else if (c70) {
        contextual_questions=c70_revision>=111u ? MD_LANGUAGE_CONTEXT_QUESTION_ALL :
                             c70_revision>=110u ? MD_LANGUAGE_CONTEXT_TIME_QUESTION|MD_LANGUAGE_CONTEXT_REASON_QUESTION :
                             c70_revision>=109u ? MD_LANGUAGE_CONTEXT_TIME_QUESTION : 0u;
        if (c70_revision>=155u) contextual_questions|=MD_LANGUAGE_CONTEXT_QUANTITY_QUESTION;
        if (c70_revision>=161u) contextual_questions|=MD_LANGUAGE_CONTEXT_POLAR_QUESTION;
        if (c70_revision>=138u) contextual_questions|=MD_LANGUAGE_CONTEXT_ANAPHORIC_WH;
        if (c70_revision>=226u) contextual_questions|=MD_LANGUAGE_CONTEXT_INHERITED_ROLE_QUESTION;
    }
    profile.language=(MdLanguageOptions){
        .extended=grammar>=MD_INPUT_C50_R3,
        .contextual=grammar>=MD_INPUT_C50_R4,
        .grammar_profile=grammar>=MD_INPUT_C50_R42 ?
                         MD_LANGUAGE_GRAMMAR_COMPOSITIONAL_CONTEXT : MD_LANGUAGE_GRAMMAR_STANDARD,
        .dictionary_modifiers=(c50 && grammar>=MD_INPUT_C50_R37) || (c70 && c70_revision>=76u),
        .contextual_omissions=(c50 && grammar>=MD_INPUT_C50_R38) || (c70 && c70_revision>=77u),
        .common_role_resolution=c50_shared_language || (c70 && c70_revision>=88u),
        .cross_sentence_role_resolution=c50_shared_language || (c70 && c70_revision>=113u),
        .resolve_compound_subject_by_roles=(c50 && c50_revision>=82u) || (c70 && c70_revision>=178u),
        .contextual_verb_selection=c50_shared_language || (c70 && c70_revision>=97u),
        .verb_argument_profiles=(c50 && grammar>=MD_INPUT_C50_R40) || (c70 && c70_revision>=79u),
        .verb_profile_link_constraints=(c50 && c50_revision>=75u) || (c70 && c70_revision>=172u),
        .verb_profile_type_refinement=(c50 && c50_revision>=76u) || (c70 && c70_revision>=173u),
        .contextual_verb_profiles=(c50 && c50_revision>=78u) || (c70 && c70_revision>=175u),
        .discourse=grammar>=MD_INPUT_C50_R5,
        .semantic_roles=grammar>=MD_INPUT_C50_R6,
        .opaque_nouns=shared_c50_unknown_nouns,
        .interaction_activity=shared_c50_interactions,
        .interaction_modalities=(c50 && c50_revision>=79u) || (c70 && c70_revision>=176u),
        .aspectual=grammar>=MD_INPUT_C50_R7,
        .partial_clauses=grammar>=MD_INPUT_C50_R8,
        .partial_disjunctions=c50_compositional_completion || (c70 && c70_revision>=133u),
        .noun_morphology=grammar>=MD_INPUT_C50_R8,
        .grounded_references=grammar>=MD_INPUT_C50_R9,
        .mixed_script_nominals=grammar>=MD_INPUT_C50_R9,
        .temporal_evidence=grammar>=MD_INPUT_C50_R10,
        .reader_commas=grammar>=MD_INPUT_C50_R10,
        .sense_alignment=grammar>=MD_INPUT_C50_R10,
        .conditional_inflection=grammar>=MD_INPUT_C50_R11,
        .argument_subtypes=grammar>=MD_INPUT_C50_R12,
        .transport_entry=grammar>=MD_INPUT_C50_R13,
        .composite_predicates=grammar>=MD_INPUT_C50_R14,
        .multiword_predicates=(c50 && grammar>=MD_INPUT_C50_R55) || (c70 && c70_revision>=156u),
        .separable_multiword_predicates=(c50 && grammar>=MD_INPUT_C50_R56) || (c70 && c70_revision>=157u),
        .equivalent_labels=grammar>=MD_INPUT_C50_R14,
        .nominal_relations=grammar>=MD_INPUT_C50_R16,
        .nominal_relation_chains=c50_compositional_completion || (c70 && c70_revision>=98u),
        .predicative_aspect=grammar>=MD_INPUT_C50_R19,
        .verbal_aspect=grammar>=MD_INPUT_C50_R25,
        .locative_references=grammar>=MD_INPUT_C50_R26,
        .partial_nominals=grammar>=MD_INPUT_C50_R28,
        .strict_role_proof=grammar>=MD_INPUT_C50_R31,
        .unexpressed_agent=grammar>=MD_INPUT_C50_R33,
        .structured_edits=(c50 && grammar>=MD_INPUT_C50_R51) || (c70 && c70_revision>=149u)
    };
    profile.surface=(MdSurfaceProfile){
        .dialogue_revision=c70 ? c70_revision>=64u ? 36u : c70_revision>=63u ? 35u : 34u :
                           c50 && grammar>=MD_INPUT_C50_R2 ? c50_revision : 0u,
        .c50_revision=c50_revision,
        .c70_revision=c70_revision,
        .shared_action_meanings=(c50 && grammar>=MD_INPUT_C50_R85) ||
                                (c70 && c70_revision>=99u),
        .contextual_question_features=contextual_questions,
        .chat=c50 || c70,
        .dialogue=c70 || (c50 && grammar>=MD_INPUT_C50_R2),
        .normalized_dialogue=(c50 && grammar>=MD_INPUT_C50_R57) || (c70 && c70_revision>=158u),
        .normalized_greeting=(c50 && grammar>=MD_INPUT_C50_R58) || (c70 && c70_revision>=159u),
        .activity_events=(c50 && c50_revision>=63u) || (c70 && c70_revision>=160u),
        .compound_clause_candidates=(c50 && c50_revision>=74u) || (c70 && c70_revision>=172u),
        .draft_role_edits=(c50 && c50_revision>=90u) || (c70 && c70_revision>=84u),
        .role_replacements=(c50 && c50_revision>=90u) || (c70 && c70_revision>=70u),
        .contextual_source_answers=(c50 && c50_revision>=68u) || (c70 && c70_revision>=167u),
        .contextual_dialogue_answers=(c50 && c50_revision>=41u) || (c70 && c70_revision>=80u),
        .contextual_surface_questions=(c50 && c50_revision>=92u) || (c70 && c70_revision>=224u),
        .free_text_translation=(c50 && c50_revision>=42u) || (c70 && c70_revision>=114u),
        .typed_context_questions=(c50 && c50_revision>=95u) || (c70 && c70_revision>=226u),
        .typed_polar_questions=(c50 && c50_revision>=98u) || (c70 && c70_revision>=229u),
        .unresolved_candidate_ties=(c50 && c50_revision>=91u) || (c70 && c70_revision>=222u)
    };
    profile.natural_text=grammar>=MD_INPUT_C40_R2;
    profile.multiline_natural_text=(c50 && c50_revision>=72u) || (c70 && c70_revision>=74u);
    profile.chat_result_references=grammar>=MD_INPUT_C50_R14;
    profile.conversation_state=(c50 && grammar>=MD_INPUT_C50_R44) || (c70 && c70_revision>=5u);
    profile.discourse_reference_binding=(c50 && c50_revision>=93u) || (c70 && c70_revision>=7u);
    profile.semantic_organization=(c50 && grammar>=MD_INPUT_C50_R46) || (c70 && c70_revision>=144u);
    profile.exact_text_organization=(c50 && grammar>=MD_INPUT_C50_R47) || (c70 && c70_revision>=145u);
    profile.typed_quantities=(c50 && grammar>=MD_INPUT_C50_R48) || (c70 && c70_revision>=146u);
    profile.verb_role_meaning=(c50 && grammar>=MD_INPUT_C50_R53) || (c70 && c70_revision>=151u);
    profile.contextual_result_selection=(c50 && grammar>=MD_INPUT_C50_R61) || (c70 && c70_revision>=116u);
    profile.unnumbered_contextual_extraction=(c50 && c50_revision>=80u) || (c70 && c70_revision>=177u);
    profile.explicit_web_request=(c50 && grammar>=MD_INPUT_C50_R66) || (c70 && c70_revision>=51u);
    profile.routed_web_retrieval=(c50 && grammar>=MD_INPUT_C50_R87) || (c70 && c70_revision>=52u);
    profile.topic_source_lookup=(c50 && grammar>=MD_INPUT_C50_R90) || (c70 && c70_revision>=8u);
    profile.typed_question_source_lookup=(c50 && grammar>=MD_INPUT_C50_R96) ||
                                         (c70 && c70_revision>=227u);
    profile.contextual_topic_answers=(c50 && c50_revision>=90u) || (c70 && c70_revision>=166u);
    profile.unindexed_topic_lookup=(c50 && grammar>=MD_INPUT_C50_R90) || (c70 && c70_revision>=154u);
    profile.typed_context_source=(c50 && grammar>=MD_INPUT_C50_R69) || (c70 && c70_revision>=162u);
    profile.legacy_context_source=(c50 && grammar>=MD_INPUT_C50_R68) || (c70 && c70_revision>=87u);
    profile.surface.topic_source_lookup=profile.topic_source_lookup;
    profile.surface.typed_question_source_lookup=profile.typed_question_source_lookup;
    profile.language_data_version=grammar>=MD_INPUT_C50_R5 ? md_language_data_version() : NULL;
    profile.session_features=
        (c70 && c70_revision>=3u ? MD_INPUT_SESSION_RELATIVE_NEWS_TIME : 0u) |
        (c70 && c70_revision>=8u ? MD_INPUT_SESSION_ACTOR_MEMORY : 0u) |
        (c70 && c70_revision>=85u ? MD_INPUT_SESSION_ACTOR_INPUT_V85 : 0u) |
        (c70 && c70_revision>=49u ? MD_INPUT_SESSION_COMPOUND_WEB_SOURCES : 0u) |
        (c70 && c70_revision>=1u ? MD_INPUT_SESSION_EFFECT_ACCESS : 0u) |
        (c70 && c70_revision>=1u ? MD_INPUT_SESSION_WEB_ACCESS : 0u) |
        (c70 && c70_revision>=47u ? MD_INPUT_SESSION_SPEECH_OUTPUT : 0u) |
        (c70 && c70_revision>=59u ? MD_INPUT_SESSION_COMPOUND_RESULTS : 0u) |
        (c70 && c70_revision>=57u ? MD_INPUT_SESSION_LARGE_BINARY_RESULTS : 0u) |
        (c70 && c70_revision>=124u ? MD_INPUT_SESSION_CONDITION_RECHECKS : 0u) |
        (c70 && c70_revision>=17u ? MD_INPUT_SESSION_RELATED_JUDGMENT_RECHECKS : 0u) |
        (profile.core_c50_revision>=5u ? MD_INPUT_SESSION_CONVERGED_RECHECKS : 0u) |
        (profile.core_c50_revision>=32u ? MD_INPUT_SESSION_COMPACT_RECHECKS : 0u) |
        (c70 && c70_revision>=8u ? MD_INPUT_SESSION_EFFECT_PREMISES : 0u) |
        (c70 && c70_revision>=6u ? MD_INPUT_SESSION_METERED_WEB : 0u) |
        (c70 && c70_revision>=4u ? MD_INPUT_SESSION_TYPED_STRUCTURED_REPLAY : 0u) |
        (c70 && c70_revision>=49u ? MD_INPUT_SESSION_COMPOUND_REPLAY : 0u) |
        (c70 && c70_revision>=30u ? MD_INPUT_SESSION_LOCALE_REPLAY : 0u);
    return profile;
}

bool md_input_has_session_feature(const MdInputProfile *profile, MdInputSessionFeature feature)
{
    return profile && (profile->session_features & (unsigned)feature) == (unsigned)feature;
}

MdStatus md_input_prepare_version_with_context(const MdScope *scope, size_t turn, const char *source, size_t n,
                                               bool structured, MdInputGrammar grammar,
                                               const char *presentation_locale,
                                               const MdInputContext *previous_context, MdInput *input) {
    MdInputProfile profile=md_input_profile(grammar);
    if (profile.natural_text && !structured && !previous_context) {
        profile.surface.contextual_dialogue_answers=false;
        profile.surface.contextual_surface_questions=false;
    }
    if (profile.language.interaction_activity)
        profile.surface.language_options=&profile.language;
    if (profile.natural_text && !structured && source && n && n <= MD_TEXT_LIMIT &&
        md_utf8_valid(source,n) && !memchr(source,'\0',n) && !(n >= 3 && !memcmp(source,"\xef\xbb\xbf",3))) {
        bool multiline=memchr(source,'\n',n)!=NULL || memchr(source,'\r',n)!=NULL;
        if (profile.surface.c70_revision>=49u && multiline) {
            MdSurfaceDocument list;
            bool parsed=md_surface_parse_profile(source,n,profile.surface,&list);
            if (parsed) return prepare_surface(scope,turn,source,n,&list,&profile,previous_context,input);
        }
        if (!profile.multiline_natural_text && multiline) return MD_REJECTED;
        if (profile.explicit_web_request) {
            MdSurfaceDocument web;
            MdSurfaceWebStatus parsed=md_surface_web_request(source,n,profile.surface,&web);
            if (parsed==MD_SURFACE_WEB_REQUEST)
                return prepare_surface(scope,turn,source,n,&web,&profile,previous_context,input);
            if (parsed==MD_SURFACE_INVALID_WEB_REQUEST) return MD_REJECTED;
        }
        char left[22], right[22];
        if (!parse_expression(source,n,left,right)) {
            const char *dialogue_version = input_versions[grammar];
            if (profile.language.discourse) {
                MdSurfaceCondition expression;
                MdSurfaceConditionStatus parsed = md_surface_condition_profile(
                    source,n,profile.surface,&expression);
                if (parsed == MD_SURFACE_CONDITION)
                    return prepare_condition(scope,turn,source,n,source,&expression,dialogue_version,
                                             NULL,input);
                if (parsed == MD_SURFACE_INVALID_CONDITION) return MD_REJECTED;
            }
            MdSurfaceDocument document = {0};
            if (profile.surface.dialogue &&
                md_surface_parse_profile(source,n,profile.surface,&document)) {
                if (profile.surface.c70_revision>=30u && budgeted_document(&document)) {
                    document.clauses[0].output_locale=presentation_locale;
                }
                return prepare_surface(scope,turn,source,n,&document,&profile,previous_context,input);
            }
            if (profile.surface.chat && !profile.surface.dialogue &&
                md_surface_parse_profile(source,n,profile.surface,&document)) {
                for (size_t i = 0; i < document.count; ++i)
                    if (document.clauses[i].kind == MD_SURFACE_CHAT)
                        return prepare_surface(scope,turn,source,n,&document,&profile,previous_context,input);
            }
            if (!profile.surface.chat && !profile.surface.dialogue &&
                md_surface_parse_document(source,n,&document))
                return prepare_surface(scope,turn,source,n,&document,&profile,previous_context,input);
        }
    }
    return prepare(scope,turn,source,n,structured,grammar,NULL,false,input);
}

MdStatus md_input_prepare_version(const MdScope *scope, size_t turn, const char *source, size_t n,
                                  bool structured, MdInputGrammar grammar, const char *presentation_locale,
                                  MdInput *input) {
    return md_input_prepare_version_with_context(scope,turn,source,n,structured,grammar,
                                                presentation_locale,NULL,input);
}

MdStatus md_input_prepare(const MdScope *scope, size_t turn, const char *source, size_t n,
                          bool structured, MdInput *input) {
    return md_input_prepare_version(scope,turn,source,n,structured,MD_INPUT_CURRENT,"ja",input);
}

