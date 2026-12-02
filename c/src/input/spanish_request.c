#include "surface.h"
#include <string.h>

typedef struct {
    const char *s;
    size_t b, e;
} Phrase;
static unsigned char fold(unsigned char c) { return c >= 'A' && c <= 'Z' ? c + 32u : c; }
static bool same(const char *s, size_t n, const char *word)
{
    if (strlen(word) != n)
        return false;
    for (size_t i = 0; i < n; ++i)
        if (fold((unsigned char)s[i]) != fold((unsigned char)word[i]))
            return false;
    return true;
}
static void trim(Phrase *v)
{
    while (v->b < v->e && (v->s[v->b] == ' ' || v->s[v->b] == '\t'))
        ++v->b;
    while (v->b < v->e && (v->s[v->e - 1] == ' ' || v->s[v->e - 1] == '\t'))
        --v->e;
}
static bool take(Phrase *v, const char *word, bool back)
{
    size_t n = strlen(word);
    if (n > v->e - v->b || !same(v->s + (back ? v->e - n : v->b), n, word))
        return false;
    if (back)
        v->e -= n;
    else
        v->b += n;
    trim(v);
    return true;
}
static const char *lang(Phrase *v, bool back)
{
    static const char *const w[][2] = {{"スペイン語", "es"}, {"español", "es"}, {"Spanish", "es"},
                                       {"日本語", "ja"},     {"japonés", "ja"}, {"Japanese", "ja"},
                                       {"英語", "en"},       {"inglés", "en"},  {"English", "en"}};
    for (size_t i = 0; i < sizeof w / sizeof *w; ++i)
        if (take(v, w[i][0], back))
            return w[i][1];
    return NULL;
}
static bool revision(Phrase q, MdSurface *op)
{
    static const struct {
        const char *text, *scope;
    } anchors[] = {{"la traducción anterior", "履歴"},
                   {"la traducción de antes", "履歴"},
                   {"la última traducción", "履歴"},
                   {"la traducción inmediatamente anterior", "直前"},
                   {"esa traducción", "直前"},
                   {"esta traducción", "直前"},
                   {"the previous translation", "履歴"},
                   {"the earlier translation", "履歴"},
                   {"the last translation", "履歴"},
                   {"the immediately previous translation", "直前"},
                   {"the immediately preceding translation", "直前"},
                   {"that translation", "直前"}};
    static const struct {
        const char *anchor, *scope;
    } ja[] = {{"前回の", "履歴"}, {"先ほどの", "履歴"}, {"さっきの", "履歴"},
              {"前の", "履歴"},   {"直前の", "直前"},   {"その", "直前"}};
    (void)take(&q, "Por favor,", false);
    bool cmd = take(&q, "haz ", false) || take(&q, "reescribe ", false) || take(&q, "make ", false) ||
               take(&q, "rewrite ", false);
    const char *scope = NULL;
    if (cmd) {
        for (size_t i = 0; i < sizeof anchors / sizeof *anchors; ++i)
            if (take(&q, anchors[i].text, false)) {
                scope = anchors[i].scope;
                break;
            }
        (void)(take(&q, "en un tono ", false) || take(&q, "in a ", false));
        (void)(take(&q, "más ", false) || take(&q, "more ", false));
        (void)take(&q, " style", true);
    } else {
        for (size_t i = 0; i < sizeof ja / sizeof *ja; ++i)
            if (take(&q, ja[i].anchor, false)) {
                scope = ja[i].scope;
                break;
            }
        if (!take(&q, "翻訳結果を", false) && !take(&q, "訳文を", false) && !take(&q, "翻訳を", false) &&
            !take(&q, "訳を", false))
            return false;
        if (!take(&q, "にしてください", true) && !take(&q, "にして", true))
            return false;
    }
    if (!scope)
        return false;
    if (take(&q, "formal", false) || take(&q, "polite", false) || take(&q, "丁寧", false) ||
        take(&q, "敬体", false))
        op->style = "polite";
    else if (take(&q, "informal", false) || take(&q, "casual", false) || take(&q, "plain", false) ||
             take(&q, "less formal", false) || take(&q, "くだけた文体", false) || take(&q, "常体", false))
        op->style = "plain";
    else
        return false;
    op->referenced_operation = scope;
    return q.b == q.e;
}
bool md_surface_spanish(const char *text, size_t bytes, MdSurfaceDocument *out)
{
    if (!text || !bytes || !out)
        return false;
    Phrase v = {text, 0, bytes};
    trim(&v);
    Phrase cmd = v;
    (void)(take(&cmd, "。", true) || take(&cmd, ".", true) || take(&cmd, "?", true));
    MdSurface op = {0};
    op.kind = MD_SURFACE_SPANISH;
    op.span = (MdSurfaceSpan){v.b, v.e};
    if (!revision(cmd, &op)) {
        const char *from = NULL, *to = NULL;
        Phrase content = v;
        bool bound = false;
        size_t sep = v.b;
        while (sep < v.e && text[sep] != ':' && !(v.e - sep >= 3 && !memcmp(text + sep, "：", 3)))
            ++sep;
        if (sep < v.e) {
            Phrase head = {text, v.b, sep};
            trim(&head);
            if (take(&head, "translate ", false)) {
                from = "en";
                (void)take(&head, "this ", false);
                if (take(&head, "from ", false))
                    from = lang(&head, false);
                if (take(&head, "into ", false) || take(&head, "to ", false))
                    to = lang(&head, false);
            } else if (take(&head, "traduce ", false)) {
                from = "es";
                (void)take(&head, "esto ", false);
                if (take(&head, "del ", false) || take(&head, "de ", false))
                    from = lang(&head, false);
                if (take(&head, "al ", false) || take(&head, "a ", false))
                    to = lang(&head, false);
            } else if (take(&head, "次の文を", false) || take(&head, "次の文章を", false)) {
                from = "ja";
                const char *first = lang(&head, false);
                if (first && take(&head, "から", false)) {
                    from = first;
                    to = lang(&head, false);
                } else
                    to = first;
                if (!take(&head, "に翻訳して", false) && !take(&head, "に訳して", false))
                    to = NULL;
            }
            if (from && to && head.b == head.e) {
                content.b = sep + (text[sep] == ':' ? 1 : 3);
                trim(&content);
                bound = true;
            }
        }
        if (!bound) {
            content = cmd;
            if (!take(&content, "に翻訳して", true) && !take(&content, "に訳して", true))
                return false;
            to = lang(&content, true);
            from = take(&content, "から", true) ? lang(&content, true) : "ja";
            if (!take(&content, "を", true))
                return false;
        }
        if (!from || !to || !strcmp(from, to) || (strcmp(from, "es") && strcmp(to, "es")))
            return false;
        const char *const quoted[][2] = {{"「", "」"}, {"«", "»"}, {"\"", "\""}, {"“", "”"}};
        for (size_t i = 0; i < sizeof quoted / sizeof *quoted; ++i) {
            Phrase q = content;
            if (take(&q, quoted[i][0], false) && take(&q, quoted[i][1], true)) {
                content = q;
                break;
            }
        }
        if (content.b == content.e)
            return false;
        op.object = (MdSurfaceSpan){content.b, content.e};
        op.output_locale = to;
        op.output_format = from;
        op.style = "preserve";
    }
    out->count = 1;
    out->clauses[0] = op;
    return true;
}
