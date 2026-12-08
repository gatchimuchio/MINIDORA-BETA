#include "spanish.h"
#include "notice_time.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* Lexical correspondences of the frozen short-notice vocabulary. */
typedef struct {
    const char *ja, *en, *enplural, *es, *esplural;
    bool feminine, generic_object_plural;
} Noun;
static const Noun nouns[] = {
    {"図書館", "library", "libraries", "biblioteca", "bibliotecas", true, false},
    {"博物館", "museum", "museums", "museo", "museos", false, false},
    {"美術館", "gallery", "galleries", "galería", "galerías", true, false},
    {"駅", "station", "stations", "estación", "estaciones", true, false},
    {"店", "store", "stores", "tienda", "tiendas", true, false},
    {"売店", "shop", "shops", "quiosco", "quioscos", false, false},
    {"事務所", "office", "offices", "oficina", "oficinas", true, false},
    {"学校", "school", "schools", "escuela", "escuelas", true, false},
    {"部屋", "room", "rooms", "sala", "salas", true, false},
    {"会場", "venue", "venues", "recinto", "recintos", false, false},
    {"ホール", "hall", "halls", "auditorio", "auditorios", false, false},
    {"ゲート", "gate", "gates", "portal", "portales", false, false},
    {"ドア", "door", "doors", "puerta", "puertas", true, false},
    {"会議", "meeting", "meetings", "reunión", "reuniones", true, false},
    {"イベント", "event", "events", "evento", "eventos", false, false},
    {"授業", "class", "classes", "clase", "clases", true, false},
    {"レッスン", "lesson", "lessons", "lección", "lecciones", true, false},
    {"講習会", "workshop", "workshops", "taller", "talleres", false, false},
    {"展示会", "exhibition", "exhibitions", "exposición", "exposiciones", true, false},
    {"講演", "lecture", "lectures", "conferencia", "conferencias", true, false},
    {"セッション", "session", "sessions", "sesión", "sesiones", true, false},
    {"コンサート", "concert", "concerts", "concierto", "conciertos", false, false},
    {"電車", "train", "trains", "tren", "trenes", false, false},
    {"バス", "bus", "buses", "autobús", "autobuses", false, false},
    {"便", "flight", "flights", "vuelo", "vuelos", false, false},
    {"受付", "registration", "registrations", "inscripción", "inscripciones", true, false},
    {"サービス", "service", "services", "servicio", "servicios", false, false},
    {"チケット", "ticket", "tickets", "entrada", "entradas", true, true},
    {"本", "book", "books", "libro", "libros", false, true},
    {"鍵", "key", "keys", "llave", "llaves", true, false},
    {"用紙", "form", "forms", "formulario", "formularios", false, true},
    {"書類", "document", "documents", "documento", "documentos", false, true},
    {"かばん", "bag", "bags", "bolsa", "bolsas", true, false},
    {"品物", "item", "items", "artículo", "artículos", false, true},
    {"機材", "equipment", "equipment", "equipo", "equipos", false, false},
    {"申請", "application", "applications", "solicitud", "solicitudes", true, false},
    {"職員", "staff member", "staff members", "miembro del personal", "miembros del personal", false, false},
    {"価格", "price", "prices", "precio", "precios", false, false},
    {"合計", "total", "totals", "total", "totales", false, false},
    {"料金", "fee", "fees", "tarifa", "tarifas", true, false},
    {"重さ", "weight", "weights", "peso", "pesos", false, false},
    {"距離", "distance", "distances", "distancia", "distancias", true, false},
};

typedef enum { PRESENT, PAST, FUTURE, ABILITY } Tense;
typedef struct {
    const Noun *noun;
    int pronoun;
    bool plural, indefinite, bare;
    char name[81];
} Nominal;
typedef struct {
    const char *base, *third, *past, *es, *changed, *ja, *plain;
    bool object;
} Verb;
enum {
    BRING,
    OPEN,
    CLOSE,
    START,
    END,
    ARRIVE,
    LEAVE,
    RETURN,
    ACCEPT,
    CANCEL,
    POSTPONE,
    ATTEND,
    CONTINUE,
    RESUME,
    BE,
    RAIN,
    SNOW
};
static const Verb verbs[] = {
    {"bring", "brings", "brought", "traer", "", "持参", "持参する", true},
    {"open", "opens", "opened", "abrir", "", "開館", "開く", false},
    {"close", "closes", "closed", "cerrar", "cierr", "閉館", "閉まる", false},
    {"start", "starts", "started", "empezar", "empiez", "開始", "始まる", false},
    {"end", "ends", "ended", "terminar", "", "終了", "終わる", false},
    {"arrive", "arrives", "arrived", "llegar", "", "到着", "着く", false},
    {"leave", "leaves", "left", "salir", "", "出発", "出る", false},
    {"return", "returns", "returned", "devolver", "devuelv", "返却", "返す", true},
    {"accept", "accepts", "accepted", "aceptar", "", "受理", "受け付ける", true},
    {"cancel", "cancels", "cancelled", "cancelar", "", "中止", "中止する", true},
    {"postpone", "postpones", "postponed", "aplazar", "", "延期", "延期する", true},
    {"attend", "attends", "attended", "asistir", "", "出席", "出席する", true},
    {"continue", "continues", "continued", "continuar", "continú", "継続", "続く", false},
    {"resume", "resumes", "resumed", "reanudar", "", "再開", "再開する", false},
    {"be", "is", "was", "ser", "", "", "", false},
    {"rain", "rains", "rained", "llover", "lluev", "", "", false},
    {"snow", "snows", "snowed", "nevar", "niev", "", "", false}};
static const char *const pronouns[][3] = {
    {"私", "I", "yo"},  {"あなた", "you", "tú"}, {"私たち", "we", "nosotros"}, {"彼ら", "they", "ellos"},
    {"彼", "he", "él"}, {"彼女", "she", "ella"}, {"それ", "it", "ello"}};
static const char *const days[][3] = {{"今日", "today", "hoy"},
                                      {"昨日", "yesterday", "ayer"},
                                      {"明日", "tomorrow", "mañana"},
                                      {"明後日", "the day after tomorrow", "pasado mañana"},
                                      {"一昨日", "the day before yesterday", "anteayer"}};
typedef struct {
    const char *ja, *en, *ens, *es, *ess;
} Unit;
static const Unit units[] = {{"円", "yen", "yen", "yen", "yenes"},
                             {"ドル", "dollar", "dollars", "dólar", "dólares"},
                             {"kg", "kg", "kg", "kg", "kg"},
                             {"g", "g", "g", "g", "g"},
                             {"m", "m", "m", "m", "m"},
                             {"km", "km", "km", "km", "km"},
                             {"%", "%", "%", "%", "%"},
                             {"人", "person", "people", "persona", "personas"}};
typedef struct {
    Nominal subj, obj;
    MdNoticeTime temporal;
    bool extended, strict, extended10;
    int verb, day, hour, minute, unit;
    char amount[32];
    Tense tense;
    bool negative, polite;
} Notice;
#define COUNT(a) (sizeof(a) / sizeof((a)[0]))
static bool ascii_space(char c) { return c == ' ' || c == '\t' || c == '\r' || c == '\n'; }
static unsigned char lower(unsigned char c) { return c >= 'A' && c <= 'Z' ? c + 32u : c; }
static bool latin_upper(unsigned char c) { return c >= 0x80u && c <= 0x9eu && c != 0x97u; }
static bool is_weather(int verb) { return verb == RAIN || verb == SNOW; }
static void strip(char *s)
{
    size_t a = 0, n = strlen(s);
    while (a < n && ascii_space(s[a]))
        ++a;
    while (n > a && ascii_space(s[n - 1]))
        --n;
    memmove(s, s + a, n - a);
    s[n - a] = '\0';
}
static bool equiv_mode(const char *a, const char *b, size_t n, bool unicode)
{
    for (size_t i = 0; i < n; ++i) {
        unsigned char first = (unsigned char)a[i], second = (unsigned char)b[i];
        if (unicode && i && (unsigned char)a[i - 1] == 0xc3u && (unsigned char)b[i - 1] == 0xc3u) {
            if (latin_upper(first))
                first = (unsigned char)(first + 32u);
            if (latin_upper(second))
                second = (unsigned char)(second + 32u);
        }
        if (lower(first) != lower(second))
            return false;
    }
    return true;
}
static bool equiv(const char *a, const char *b, size_t n) { return equiv_mode(a, b, n, false); }
static bool term(const char *a, const char *b) { return strlen(a) == strlen(b) && equiv(a, b, strlen(b)); }
static bool cut_mode(char *s, const char *p, bool word, bool unicode)
{
    size_t n = strlen(p);
    if (strlen(s) < n || !equiv_mode(s, p, n, unicode) ||
        (word && s[n] && !ascii_space(s[n]) && s[n] != ','))
        return false;
    memmove(s, s + n, strlen(s + n) + 1);
    strip(s);
    return true;
}
static bool cut(char *s, const char *p, bool word) { return cut_mode(s, p, word, false); }
static bool exact_cpy(char *dest, size_t cap, const char *s, size_t n)
{
    if (n >= cap)
        return false;
    memcpy(dest, s, n);
    dest[n] = '\0';
    return true;
}
static int person(const Nominal *n, bool polite)
{
    if (n->pronoun == 1)
        return 0;
    if (n->pronoun == 2)
        return polite ? 2 : 1;
    if (n->pronoun == 3)
        return 3;
    return n->plural || n->pronoun == 4 ? 4 : 2;
}
static bool proper_name(const char *s)
{
    size_t n = strlen(s);
    unsigned char c = (unsigned char)s[0];
    if (!n || n > 80 ||
        !((c >= 'A' && c <= 'Z') ||
          (c == 0xc3u && (unsigned char)s[1] >= 0x80u && (unsigned char)s[1] <= 0x9eu)))
        return false;
    for (size_t i = 0; i < n; ++i) {
        c = (unsigned char)s[i];
        if (c < 128 && !((c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || c == '-' || c == '\''))
            return false;
    }
    return true;
}
static bool upper_initial(const char *s, size_t n)
{
    unsigned char c = (unsigned char)s[0];
    return (c >= 'A' && c <= 'Z') || (n >= 2 && c == 0xc3u && latin_upper((unsigned char)s[1]));
}
static bool name_word(const char *s, size_t n)
{
    if (!upper_initial(s, n))
        return false;
    for (size_t i = 0; i < n; ++i) {
        unsigned char c = (unsigned char)s[i];
        if ((lower(c) >= 'a' && lower(c) <= 'z') || c == '-' || c == '\'')
            continue;
        if (c == 0xc3u && i + 1 < n) {
            unsigned char trail = (unsigned char)s[i + 1];
            if (latin_upper(trail) || (trail >= 0xa0u && trail <= 0xbfu && trail != 0xb7u)) {
                ++i;
                continue;
            }
        }
        if (c == 0xe2u && n - i >= 3 && !memcmp(s + i, "’", 3)) {
            i += 2;
            continue;
        }
        return false;
    }
    return true;
}
static size_t name_span(const char *s, Locale l, bool whole)
{
    static const char *const connectors[] = {"de", "del", "la", "las", "los", "y"};
    static const char *const reserved[] = {"el", "la", "los", "las", "un", "una", "unos", "unas", "si", "no"};
    size_t i = 0, last = 0;
    for (size_t words = 0; words < 5 && s[i]; ++words) {
        size_t n = strcspn(s + i, " ,\t\r\n");
        if (!n || i + n >= sizeof(((Nominal *)0)->name))
            break;
        if (!words && l == ES)
            for (size_t k = 0; k < COUNT(reserved); ++k)
                if (strlen(reserved[k]) == n && equiv(s, reserved[k], n))
                    return 0;
        if (name_word(s + i, n))
            last = i + n;
        else {
            bool link = false;
            if (words && l == ES)
                for (size_t k = 0; k < COUNT(connectors); ++k)
                    if (strlen(connectors[k]) == n && !memcmp(s + i, connectors[k], n))
                        link = true;
            if (!link)
                break;
        }
        i += n;
        while (ascii_space(s[i]))
            ++i;
    }
    return whole && s[last] ? 0 : last;
}
static bool nominal(char *s, Locale l, Nominal *out, bool subject, bool extended, bool strict,
                    bool contracted, bool *polite)
{
    if (subject) {
        if (l == ES && cut(s, "usted", true)) {
            out->pronoun = 2;
            *polite = true;
            return true;
        }
        size_t match = COUNT(pronouns), longest = 0, length = strlen(s);
        for (size_t i = 0; i < COUNT(pronouns); ++i) {
            const char *p = pronouns[i][l];
            size_t n = strlen(p);
            if (n > longest && n <= length && equiv_mode(s, p, n, strict) &&
                (l == JA || !s[n] || ascii_space(s[n]))) {
                match = i;
                longest = n;
            }
        }
        if (match < COUNT(pronouns)) {
            out->pronoun = (int)match + 1;
            if (l == ES && match == 1)
                *polite = false;
            return cut_mode(s, pronouns[match][l], l != JA, strict);
        }
    }
    int article = contracted ? 0 : -1;
    if (l == ES && !contracted) {
        static const char *const articles[] = {"el", "la", "los", "las", "un", "una", "unos", "unas"};
        for (size_t i = 0; i < COUNT(articles); ++i)
            if (cut(s, articles[i], true)) {
                article = (int)i;
                break;
            }
    } else if (l == EN) {
        if (cut(s, "the", true))
            article = 0;
        else if (cut(s, "an", true) || cut(s, "a", true))
            article = 4;
    }
    if (l == JA && extended && cut(s, "ある", false))
        article = 4;
    bool pl = l == JA && cut(s, "複数の", false);
    for (size_t i = 0; i < COUNT(nouns); ++i) {
        const Noun *k = &nouns[i];
        if (l == ES && article >= 0 && (bool)(article % 2) != k->feminine)
            continue;
        for (int many = 0; many <= 1; ++many) {
            if (l == ES && article >= 0 && ((article % 4) >= 2) != (many != 0))
                continue;
            if (l == JA && many)
                continue;
            const char *v = l == JA   ? k->ja
                            : l == EN ? (many ? k->enplural : k->en)
                                      : (many ? k->esplural : k->es);
            if (!cut_mode(s, v, l != JA, strict))
                continue;
            if (strict && l == ES && article < 0 && !many && strcmp(k->en, k->enplural))
                return false;
            out->noun = k;
            out->bare = extended && article < 0 && (l != JA || !subject);
            out->plural = pl || many || (l == JA && out->bare && k->generic_object_plural);
            out->indefinite = article >= 4;
            return true;
        }
    }
    if (article >= 0 || pl || (!subject && !strict))
        return false;
    if (strict) {
        size_t n = name_span(s, l, !subject || l == JA);
        if (!n || !exact_cpy(out->name, sizeof out->name, s, n))
            return false;
        return cut_mode(s, out->name, l != JA, true);
    }
    size_t n = strcspn(s, " ,\t");
    if (!exact_cpy(out->name, sizeof out->name, s, n) || !proper_name(out->name))
        return false;
    return cut(s, out->name, l != JA);
}
static void show_nominal(const Nominal *n, Locale l, bool polite, char out[160])
{
    if (n->pronoun) {
        snprintf(out, 160, "%s",
                 l == ES && n->pronoun == 2 && polite ? "usted" : pronouns[n->pronoun - 1][l]);
        return;
    }
    if (!n->noun) {
        snprintf(out, 160, "%s", n->name);
        return;
    }
    const Noun *k = n->noun;
    if (l == JA) {
        snprintf(out, 160, "%s%s", n->plural ? "複数の" : "", k->ja);
        return;
    }
    const char *word = l == ES ? (n->plural ? k->esplural : k->es) : (n->plural ? k->enplural : k->en);
    if (n->bare && (n->plural || !strcmp(k->en, k->enplural))) {
        snprintf(out, 160, "%s", word);
        return;
    }
    const char *article = l == EN ? (n->indefinite ? (n->plural                   ? "some"
                                                      : strchr("aeiou", k->en[0]) ? "an"
                                                                                  : "a")
                                                   : "the")
                          : n->indefinite
                              ? (n->plural ? (k->feminine ? "unas" : "unos") : (k->feminine ? "una" : "un"))
                              : (n->plural ? (k->feminine ? "las" : "los") : (k->feminine ? "la" : "el"));
    snprintf(out, 160, "%s %s", article, word);
}
static void spanish_verb(const Notice *c, bool polite, char out[128])
{
    const Verb *v = &verbs[c->verb];
    int p = person(&c->subj, polite);
    size_t n = strlen(v->es) - 2;
    const char *pre = c->negative ? "no " : "", *stem = v->es, *end = "";
    static const char *const prs[][5] = {
        {"o", "as", "a", "amos", "an"}, {"o", "es", "e", "emos", "en"}, {"o", "es", "e", "imos", "en"}};
    static const char *const past[][5] = {{"é", "aste", "ó", "amos", "aron"},
                                          {"í", "iste", "ió", "imos", "ieron"}};
    static const char *const future[] = {"é", "ás", "á", "emos", "án"}, *const can[] = {"puedo", "puedes",
                                                                                        "puede", "podemos",
                                                                                        "pueden"};
    static const char *const be[] = {"soy", "eres", "es", "somos", "son"}, *const was[] = {"fui", "fuiste",
                                                                                           "fue", "fuimos",
                                                                                           "fueron"};
    static const char *const brought[] = {"traje", "trajiste", "trajo", "trajimos", "trajeron"},
                             *const ref[] = {"me ", "te ", "se ", "nos ", "se "};
    int group = v->es[n] == 'a' ? 0 : v->es[n] == 'e' ? 1 : 2;
    if (c->tense == ABILITY) {
        snprintf(out, 128, "%s%s %s", pre, can[p], v->es);
        return;
    }
    if (c->tense == FUTURE) {
        stem = c->verb == LEAVE ? "saldr" : v->es;
        n = strlen(stem);
        end = future[p];
    } else if (c->verb == BE || (c->verb == BRING && c->tense == PAST)) {
        stem = c->verb == BRING ? brought[p] : c->tense == PAST ? was[p] : be[p];
        n = strlen(stem);
    } else if (c->tense == PRESENT) {
        if (p == 0 && c->verb == LEAVE)
            stem = "salg";
        else if (p == 0 && c->verb == BRING)
            stem = "traig";
        else if (p != 3 && *v->changed)
            stem = v->changed;
        if (stem != v->es)
            n = strlen(stem);
        end = prs[group][p];
    } else {
        if (p == 0 && c->verb == START)
            stem = "empec";
        else if (p == 0 && c->verb == ARRIVE)
            stem = "llegu";
        else if (p == 0 && c->verb == POSTPONE)
            stem = "aplac";
        if (stem != v->es)
            n = strlen(stem);
        end = past[group == 0 ? 0 : 1][p];
    }
    snprintf(out, 128, "%s%s%.*s%s", pre, c->verb == RESUME ? ref[p] : "", (int)n, stem, end);
}
static void english_verb(const Notice *c, bool plain, char out[128])
{
    const Verb *v = &verbs[c->verb];
    int p = person(&c->subj, false);
    const char *aux = "", *base = v->base, *neg = "";
    if (c->tense == FUTURE)
        aux = "will";
    else if (c->tense == ABILITY)
        aux = "can";
    else if (c->verb == BE) {
        aux = c->tense == PAST ? (p == 0 || p == 2 ? "was" : "were")
                               : (p == 0   ? "am"
                                  : p == 2 ? "is"
                                           : "are");
        base = "";
    } else if (c->negative)
        aux = c->tense == PAST ? "did" : p == 2 ? "does" : "do";
    else
        base = c->tense == PAST ? v->past : p == 2 ? v->third : v->base;
    if (c->negative) {
        neg = plain && strcmp(aux, "am") ? "n't" : " not";
        if (plain && !strcmp(aux, "will"))
            aux = "wo";
        if (plain && !strcmp(aux, "can"))
            aux = "ca";
        if (!plain && !strcmp(aux, "can"))
            neg = "not";
    }
    snprintf(out, 128, "%s%s%s%s", aux, neg, *aux && *base ? " " : "", base);
}
static void japanese_verb(const Notice *c, bool polite, char out[128])
{
    const Verb *v = &verbs[c->verb];
    if (is_weather(c->verb)) {
        const char *form;
        if (c->tense == PAST)
            form = c->negative ? (polite ? "降りませんでした" : "降らなかった") : (polite ? "降りました" : "降った");
        else
            form = c->negative ? (polite ? "降りません" : "降らない") : (polite ? "降ります" : "降る");
        snprintf(out, 128, "%s", form);
        return;
    }
    if (c->verb == BE) {
        const char *s = c->tense == PAST ? (c->negative ? (polite ? "ではありませんでした" : "ではなかった")
                                                        : (polite ? "でした" : "だった"))
                                         : (c->negative ? (polite ? "ではありません" : "ではない")
                                                        : (polite ? "です" : "だ"));
        snprintf(out, 128, "%s", s);
        return;
    }
    const char *form =
        c->tense == ABILITY
            ? (c->negative ? (polite ? "できません" : "できない") : (polite ? "できます" : "できる"))
        : c->tense == PAST
            ? (c->negative ? (polite ? "しませんでした" : "しなかった") : (polite ? "しました" : "した"))
            : (c->negative ? (polite ? "しません" : "しない") : (polite ? "します" : "する"));
    snprintf(out, 128, "%s%s", v->ja, form);
}

static bool digit(char c) { return c >= '0' && c <= '9'; }
static void erase(char *s, size_t at, size_t n)
{
    memmove(s + at, s + at + n, strlen(s + at + n) + 1);
    size_t k = 0;
    for (size_t i = 0; s[i]; ++i)
        if (!ascii_space(s[i]) || (k && s[k - 1] != ' '))
            s[k++] = ascii_space(s[i]) ? ' ' : s[i];
    s[k] = '\0';
    strip(s);
}
static bool bounded_word(const char *s, size_t at, const char *word)
{
    size_t n = strlen(word);
    return (!at || ascii_space(s[at - 1]) || s[at - 1] == ',') && strlen(s + at) >= n &&
           equiv(s + at, word, n) && (!s[at + n] || ascii_space(s[at + n]) || s[at + n] == ',');
}
static bool number2(const char *s, size_t *n, int *value)
{
    if (!digit(*s))
        return false;
    *n = digit(s[1]) ? 2u : 1u;
    *value = s[0] - '0';
    if (*n == 2)
        *value = *value * 10 + (s[1] - '0');
    return !digit(s[*n]);
}
static bool clock_at(const char *s, Locale l, size_t *used, int *hh, int *mm)
{
    size_t i = 0, k;
    int hour, minute = 0;
    int halfday = -1;
    if (l == JA && (!strncmp(s, "午前", strlen("午前")) || !strncmp(s, "午後", strlen("午後")))) {
        halfday = !strncmp(s, "午後", strlen("午後"));
        i = strlen("午前");
    } else if (l != JA) {
        const char *prefix = l == ES ? "a las " : "at ";
        if (strlen(s) >= strlen(prefix) && equiv(s, prefix, strlen(prefix)))
            i = strlen(prefix);
        else if (l == ES && strlen(s) >= 5 && equiv(s, "a la ", 5))
            i = 5;
        else
            return false;
    }
    if (!number2(s + i, &k, &hour))
        return false;
    i += k;
    if (l == JA) {
        if (strncmp(s + i, "時", 3))
            return false;
        i += 3;
        if (number2(s + i, &k, &minute)) {
            i += k;
            if (strncmp(s + i, "分", 3))
                return false;
            i += 3;
        }
        if (!strncmp(s + i, "半", 3) && !minute) {
            i += 3;
            minute = 30;
        }
        if (!strncmp(s + i, "に", 3))
            i += 3;
        if (halfday >= 0) {
            if (!hour || hour > 12)
                return false;
            hour = hour % 12 + halfday * 12;
        }
    } else {
        if (s[i] == ':') {
            ++i;
            if (!number2(s + i, &k, &minute) || k != 2)
                return false;
            i += k;
        }
        const char *const modifiers[] = {" AM",          " PM",          " de la mañana",
                                         " de la tarde", " de la noche", " del mediodía"};
        for (size_t m = 0; m < COUNT(modifiers); ++m) {
            size_t n = strlen(modifiers[m]);
            if (strlen(s + i) < n || !equiv(s + i, modifiers[m], n))
                continue;
            if (hour < 1 || hour > 12)
                return false;
            if (m == 0 || m == 2) {
                if (hour == 12)
                    hour = 0;
            } else if (m == 4) {
                if (hour == 12)
                    hour = 0;
                else
                    hour += 12;
            } else if (hour < 12)
                hour += 12;
            i += n;
            break;
        }
        if (s[i] && !ascii_space(s[i]) && s[i] != ',')
            return false;
    }
    if (hour > 23 || minute > 59)
        return false;
    *hh = hour;
    *mm = minute;
    *used = i;
    return true;
}
static bool timing(char *s, Locale l, Notice *c)
{
    c->day = -1;
    c->hour = -1;
    if (c->extended) {
        for (size_t i = 0; s[i];) {
            MdNoticeTime one = {0};
            bool boundary = l == JA || !i || ascii_space(s[i - 1]) || s[i - 1] == ',';
            size_t used = boundary ? md_notice_time_read(s + i, l, &one) : 0;
            if (!used) {
                ++i;
                continue;
            }
            if (!md_notice_time_add(&c->temporal, &one))
                return false;
            if (s[i + used] == ',')
                ++used;
            erase(s, i, used);
            i = 0;
        }
        if (c->temporal.date == MD_DATE_RELATIVE)
            c->day = c->temporal.relative;
        return true;
    }
    /* Parse clocks before day words so Spanish AM expressions remain whole. */
    for (size_t i = 0; s[i];) {
        size_t used = 0;
        int h, m;
        if ((l == JA || !i || ascii_space(s[i - 1])) && clock_at(s + i, l, &used, &h, &m)) {
            if (c->hour >= 0)
                return false;
            c->hour = h;
            c->minute = m;
            if (s[i + used] == ',')
                ++used;
            erase(s, i, used);
            i = 0;
        } else
            ++i;
    }
    for (size_t i = 0; s[i];) {
        bool removed = false;
        for (size_t d = 0; d < COUNT(days); ++d) {
            const char *word = days[d][l];
            size_t n = strlen(word);
            if (l == JA ? (strncmp(s + i, word, n) != 0) : !bounded_word(s, i, word))
                continue;
            if (c->day >= 0)
                return false;
            c->day = (int)d;
            if (s[i + n] == ',')
                ++n;
            erase(s, i, n);
            removed = true;
            i = 0;
            break;
        }
        if (!removed)
            ++i;
    }
    return true;
}
static bool amount(char *s, Locale l, Notice *c)
{
    if (l == ES)
        (void)cut(s, "de", true);
    size_t i = 0;
    if (s[i] == '-' || s[i] == '+')
        ++i;
    size_t first = i;
    while (digit(s[i]))
        ++i;
    if (first == i)
        return false;
    if (s[i] == '.' || (l == ES && s[i] == ',')) {
        ++i;
        size_t a = i;
        while (digit(s[i]))
            ++i;
        if (i == a)
            return false;
    }
    if (!exact_cpy(c->amount, sizeof c->amount, s, i))
        return false;
    for (size_t k = 0; k < i; ++k)
        if (c->amount[k] == ',')
            c->amount[k] = '.';
    memmove(s, s + i, strlen(s + i) + 1);
    strip(s);
    for (size_t k = 0; k < COUNT(units); ++k) {
        const Unit *u = &units[k];
        if (c->strict && l == ES) {
            const char *label = !strcmp(c->amount, "1") ? u->es : u->ess;
            if (strlen(s) != strlen(label) || !equiv_mode(s, label, strlen(label), true))
                continue;
            c->unit = (int)k;
            return true;
        }
        if (!term(s, l == JA   ? u->ja
                     : l == ES ? u->es
                               : u->en) &&
            !term(s, l == JA   ? u->ja
                     : l == ES ? u->ess
                               : u->ens))
            continue;
        c->unit = (int)k;
        return true;
    }
    return false;
}
static void predicate(const Notice *c, Locale l, bool polite, char out[128])
{
    if (l == ES)
        spanish_verb(c, polite, out);
    else if (l == JA)
        japanese_verb(c, polite, out);
    else
        english_verb(c, !polite, out);
}
static bool japanese_form(const char *s, const Notice *c, bool polite)
{
    char form[128];
    japanese_verb(c, polite, form);
    if (term(s, form))
        return true;
    if (c->extended10) {
        enum { SURU, ICHIDAN, GODAN_KU, GODAN_SU, GODAN_RU };
        static const struct { int verb, class; const char *stem; } lemmas[] = {
            {OPEN, SURU, "開店"}, {OPEN, SURU, "開場"}, {OPEN, GODAN_KU, "開"},
            {CLOSE, SURU, "閉店"}, {CLOSE, SURU, "閉場"}, {CLOSE, GODAN_RU, "閉ま"},
            {START, GODAN_RU, "始ま"}, {END, GODAN_RU, "終わ"},
            {ARRIVE, GODAN_KU, "着"}, {LEAVE, SURU, "発車"}, {LEAVE, ICHIDAN, "出"},
            {RETURN, GODAN_SU, "返"}, {ACCEPT, ICHIDAN, "受け付け"}, {ACCEPT, GODAN_RU, "受け取"},
            {CANCEL, GODAN_SU, "取り消"}, {ATTEND, SURU, "参加"}, {CONTINUE, GODAN_KU, "続"}
        };
        static const struct {const char *plain, *negative, *polite, *past, *ability;} forms[] = {
            {"する", "し", "し", "した", "でき"}, {"る", "", "", "た", "られ"},
            {"く", "か", "き", "いた", "け"}, {"す", "さ", "し", "した", "せ"},
            {"る", "ら", "り", "った", "れ"}
        };
        for (size_t i = 0; i < COUNT(lemmas); ++i) {
            if (lemmas[i].verb != c->verb)
                continue;
            int type = lemmas[i].class;
            const char *root = "", *ending;
            if (c->tense == ABILITY) {
                root = forms[type].ability;
                ending = c->negative ? (polite ? "ません" : "ない") : (polite ? "ます" : "る");
            } else if (polite) {
                root = forms[type].polite;
                ending = c->tense == PAST ? (c->negative ? "ませんでした" : "ました") :
                                             (c->negative ? "ません" : "ます");
            } else if (c->negative) {
                root = forms[type].negative;
                ending = c->tense == PAST ? "なかった" : "ない";
            } else {
                ending = c->tense == PAST ? forms[type].past : forms[type].plain;
            }
            snprintf(form,sizeof form,"%s%s%s",lemmas[i].stem,root,ending);
            if (term(s, form))
                return true;
        }
        return false;
    }
    const char *lemma = verbs[c->verb].plain;
    if (c->tense == PRESENT && !c->negative && !polite && *lemma && term(s, lemma))
        return true;
    /* Facility nouns use a lexicalized action with the same inflection. */
    if (c->verb == OPEN || c->verb == CLOSE) {
        const char *const alt[] = {c->verb == OPEN ? "開店" : "閉店", c->verb == OPEN ? "開場" : "閉場"};
        for (size_t i = 0; i < COUNT(alt); ++i) {
            char contracted[128];
            snprintf(contracted, sizeof contracted, "%s%s", alt[i], form + strlen(verbs[c->verb].ja));
            if (term(s, contracted))
                return true;
        }
    }
    return false;
}
static bool temporal_complement(const Notice *notice)
{
    return notice->temporal.date != MD_DATE_NONE || notice->temporal.time != MD_TIME_NONE;
}
static bool english_clitic(char *s, size_t cap)
{
    static const char *const clitics[][2] = {{"'m"," am"},{"'re"," are"},{"'s"," is"},{"'ll"," will"}};
    for (size_t p = 0; p < COUNT(pronouns); ++p) {
        size_t n = strlen(pronouns[p][EN]), bytes = strlen(s);
        if (n >= bytes || !equiv(s,pronouns[p][EN],n))
            continue;
        for (size_t i = 0; i < COUNT(clitics); ++i) {
            size_t m = strlen(clitics[i][0]), k = strlen(clitics[i][1]);
            if (n + m > bytes || !equiv(s+n,clitics[i][0],m) ||
                (s[n+m] && !ascii_space(s[n+m])) || bytes - m + k >= cap)
                continue;
            memmove(s+n+k,s+n+m,bytes-n-m+1);
            memcpy(s+n,clitics[i][1],k);
            return true;
        }
    }
    return false;
}
static bool parse_clause(const char *source, Locale l, bool extended, bool strict, bool extended10, Notice *out)
{
    char s[768];
    if (!exact_cpy(s, sizeof s, source, strlen(source)))
        return false;
    Notice basis = {0};
    basis.unit = -1;
    basis.extended = extended;
    basis.strict = strict;
    basis.extended10 = extended10;
    basis.polite = true;
    strip(s);
    bool clitic = extended10 && l == EN && english_clitic(s,sizeof s);
    if (!timing(s, l, &basis))
        return false;
    int japanese_weather = -1;
    bool impersonal = false, climate_nominal = false;
    if (strict && l == JA) {
        char *climate = s;
        if (temporal_complement(&basis) && !strncmp(climate, "は", 3))
            climate += 3;
        if (cut(climate, "雨が", false))
            japanese_weather = RAIN;
        else if (cut(climate, "雪が", false))
            japanese_weather = SNOW;
        else if (cut(climate, "雨", false)) {
            japanese_weather = RAIN;
            climate_nominal = true;
        } else if (cut(climate, "雪", false)) {
            japanese_weather = SNOW;
            climate_nominal = true;
        }
        if (japanese_weather >= 0 && climate != s)
            memmove(s, climate, strlen(climate) + 1);
    }
    if (japanese_weather >= 0) {
        basis.subj.pronoun = 7;
    } else if (l == JA) {
        char *topic = strstr(s, "は");
        if (!topic && extended10)
            topic = strstr(s, "が");
        if (!topic)
            return false;
        *topic = '\0';
        char nom[160];
        if (!exact_cpy(nom, sizeof nom, s, strlen(s)) ||
            !nominal(nom, JA, &basis.subj, true, extended, strict, false, &basis.polite) || *nom)
            return false;
        memmove(s, topic + 3, strlen(topic + 3) + 1);
    } else if (!nominal(s, l, &basis.subj, true, extended, strict, false, &basis.polite) || (strict && !*s)) {
        if (!strict || l != ES)
            return false;
        /* A Spanish impersonal clause starts directly at the predicate. */
        if (!exact_cpy(s, sizeof s, source, strlen(source)))
            return false;
        strip(s);
        memset(&basis.temporal, 0, sizeof basis.temporal);
        if (!timing(s, l, &basis))
            return false;
        basis.subj = (Nominal){.pronoun = 7};
        impersonal = true;
    }
    bool found = false;
    for (size_t v = 0; v < (strict ? COUNT(verbs) : (size_t)RAIN); ++v) {
        bool weather_verb = is_weather((int)v);
        if ((impersonal && !weather_verb) || (l == ES && !impersonal && weather_verb) ||
            (l == EN && weather_verb && basis.subj.pronoun != 7) ||
            (l == JA && (japanese_weather >= 0 ? (int)v != japanese_weather : weather_verb)))
            continue;
        for (int t = PRESENT; t <= ABILITY; ++t) {
            if ((l == JA && t == FUTURE) ||
                ((basis.day == 1 || basis.day == 4) && t != PAST && t != ABILITY) ||
                ((basis.day == 2 || basis.day == 3) && t == PAST))
                continue;
            if ((v == BE || weather_verb) && t == ABILITY)
                continue;
            for (int neg = 0; neg <= 1; ++neg)
                for (int style = 0; style <= 1; ++style) {
                    Notice c = basis;
                    c.verb = (int)v;
                    c.tense = (Tense)t;
                    c.negative = neg != 0;
                    if (l == ES && basis.subj.pronoun == 2 && basis.polite != (style != 0))
                        continue;
                    c.polite = l == ES ? basis.polite : style != 0 && !clitic;
                    char rest[768], form[128];
                    memcpy(rest, s, strlen(s) + 1);
                    if (l == JA) {
                        if (verbs[v].object) {
                            const char *particle = strict && v == ATTEND ? "に" : "を";
                            char *object = strstr(rest, particle);
                            if (!object)
                                continue;
                            *object = '\0';
                            char obj[160];
                            if (!exact_cpy(obj, sizeof obj, rest, strlen(rest)) ||
                                !nominal(obj, JA, &c.obj, false, extended, strict, false, &c.polite) || *obj)
                                continue;
                            memmove(rest, object + 3, strlen(object + 3) + 1);
                        } else if (v == BE) {
                            japanese_verb(&c, style != 0, form);
                            size_t n = strlen(rest), m = strlen(form);
                            if (m > n || strcmp(rest + n - m, form))
                                continue;
                            rest[n - m] = '\0';
                            if (!(strict && !*rest && temporal_complement(&c)) && !amount(rest, JA, &c))
                                continue;
                            rest[0] = '\0';
                        }
                        if (v != BE) {
                            Notice form_notice = c;
                            if (climate_nominal) {
                                if (c.negative)
                                    continue;
                                form_notice.verb = BE;
                            }
                            if (!japanese_form(rest, &form_notice, style != 0))
                                continue;
                        }
                    } else {
                        predicate(&c, l, style != 0, form);
                        if (!cut_mode(rest, form, true, strict) &&
                            !(extended10 && l == EN && v == CANCEL && t == PAST && !neg &&
                              cut_mode(rest, "canceled", true, strict)))
                            continue;
                        if (v == BE) {
                            if (!(strict && !*rest && temporal_complement(&c)) &&
                                ((strict && l == ES && temporal_complement(&c)) || !amount(rest, l, &c)))
                                continue;
                        } else if (verbs[v].object) {
                            bool contracted = false;
                            if (l == ES && v == ATTEND) {
                                contracted = strict && cut(rest, "al", true);
                                if (!contracted && !cut(rest, "a", true) && strict)
                                    continue;
                            }
                            if (!nominal(rest, l, &c.obj, false, extended, strict, contracted, &c.polite) ||
                                *rest)
                                continue;
                        } else if (*rest)
                            continue;
                    }
                    if (found &&
                        (out->verb != c.verb || out->tense != c.tense || out->negative != c.negative))
                        return false;
                    if (!found || (style && l != ES))
                        *out = c;
                    found = true;
                }
        }
    }
    return found;
}
static void english_output_clitic(const Notice *c, char verb[128])
{
    if (!c->subj.pronoun)
        return;
    if (c->tense == FUTURE && !c->negative && !strncmp(verb,"will ",5)) {
        memmove(verb+4,verb+5,strlen(verb+5)+1);
        memcpy(verb,"'ll ",4);
    } else if (c->verb == BE && c->tense == PRESENT) {
        if (!strncmp(verb,"am",2))
            memcpy(verb,"'m",2);
        else if (!strcmp(verb,"is"))
            memcpy(verb,"'s",3);
        else if (!strcmp(verb,"are"))
            memcpy(verb,"'re",4);
    }
}
static bool render(const Notice *c, Locale l, const char *style, bool initial, bool end_sentence,
                   bool condition, MdWriter *w)
{
    bool polite = strcmp(style, "plain") && (!strcmp(style, "polite") || c->polite);
    char subject[160], object[160] = "", verb[128], clock[96] = "", amount_text[96] = "", date[96];
    show_nominal(&c->subj, l, polite, subject);
    Notice view = *c;
    if (l != JA && !condition && is_weather(c->verb) && c->tense == PRESENT && (c->day == 2 || c->day == 3))
        view.tense = FUTURE;
    predicate(&view, l, polite, verb);
    if (c->extended10 && l == EN && !polite)
        english_output_clitic(&view,verb);
    if (verbs[c->verb].object)
        show_nominal(&c->obj, l, polite, object);
    if (c->hour >= 0) {
        if (l == JA) {
            if (c->minute)
                snprintf(clock, sizeof clock, "%d時%d分に", c->hour, c->minute);
            else
                snprintf(clock, sizeof clock, "%d時に", c->hour);
        } else {
            int h = l == EN ? (c->hour % 12 == 0 ? 12 : c->hour % 12) : c->hour;
            char hs[20];
            if (c->minute)
                snprintf(hs, sizeof hs, "%d:%02d", h, c->minute);
            else
                snprintf(hs, sizeof hs, "%d", h);
            snprintf(clock, sizeof clock, "%s%s%s",
                     l == EN        ? "at "
                     : c->hour == 1 ? "a la "
                                    : "a las ",
                     hs,
                     l == ES        ? ""
                     : c->hour < 12 ? " AM"
                                    : " PM");
        }
    }
    if (c->unit >= 0) {
        char v[32];
        memcpy(v, c->amount, strlen(c->amount) + 1);
        if (l == ES)
            for (size_t i = 0; v[i]; ++i)
                if (v[i] == '.')
                    v[i] = ',';
        const Unit *u = &units[c->unit];
        bool one = !strcmp(v, "1");
        snprintf(amount_text, sizeof amount_text, "%s%s%s", v, l == JA ? "" : " ",
                 l == JA   ? u->ja
                 : l == ES ? (one ? u->es : u->ess)
                           : (one ? u->en : u->ens));
    }
    const char *day = c->day >= 0 ? days[c->day][l] : "";
    if (c->extended) {
        md_notice_time_render(&c->temporal, l, c->verb == BE, date, clock);
        day = date;
    }
    if (l == JA) {
        if (!is_weather(c->verb)) {
            md_write(w, subject);
            md_write(w, "は");
        }
        md_write(w, day);
        md_write(w, clock);
        md_write(w, amount_text);
        if (*object) {
            md_write(w, object);
            md_write(w, c->strict && c->verb == ATTEND ? "に" : "を");
        }
        if (is_weather(c->verb))
            md_write(w, c->verb == RAIN ? "雨が" : "雪が");
        md_write(w, verb);
        if (end_sentence)
            md_write(w, "。");
    } else {
        if (l != ES || !is_weather(c->verb)) {
            if (initial && subject[0] >= 'a' && subject[0] <= 'z')
                subject[0] = (char)(subject[0] - 32);
            else if (initial && c->strict && (unsigned char)subject[0] == 0xc3u &&
                     (unsigned char)subject[1] >= 0xa0u && (unsigned char)subject[1] <= 0xbeu &&
                     (unsigned char)subject[1] != 0xb7u)
                subject[1] = (char)((unsigned char)subject[1] - 32u);
            md_write(w, subject);
            if (!c->extended10 || l != EN || verb[0] != '\'')
                md_write(w, " ");
        } else if (initial && verb[0] >= 'a' && verb[0] <= 'z')
            verb[0] = (char)(verb[0] - 32);
        md_write(w, verb);
        if (*object) {
            if (l == ES && c->verb == ATTEND && c->strict && !strncmp(object, "el ", 3)) {
                md_write(w, " al ");
                md_write(w, object + 3);
            } else {
                md_write(w, l == ES && c->verb == ATTEND ? " a " : " ");
                md_write(w, object);
            }
        }
        if (*amount_text) {
            md_write(w, l == ES ? " de " : " ");
            md_write(w, amount_text);
        }
        if (*day) {
            md_write(w, " ");
            md_write(w, day);
        }
        if (*clock) {
            md_write(w, " ");
            md_write(w, clock);
        }
        if (end_sentence)
            md_write(w, ".");
    }
    return w->ok;
}

typedef struct {
    int weather; /* 1 is rain and 2 is snow. Zero uses the parsed notice. */
    bool present, negative, inverted;
    Notice notice;
    char source[768];
} Condition;

static const char *const weather[][3][2] = {
    {{"雨が降る", "雨が降らない"}, {"it rains", "it does not rain"}, {"llueve", "no llueve"}},
    {{"雪が降る", "雪が降らない"}, {"it snows", "it does not snow"}, {"nieva", "no nieva"}}};

static bool read_condition(char *clause, Locale l, bool extended, bool strict, bool extended10, Condition *c)
{
    strip(clause);
    char *separator;
    size_t skip;
    if (l == JA) {
        const char *const markers[] = {"場合は、", "場合、", "なら、"};
        separator = NULL;
        skip = 0;
        for (size_t i = 0; i < COUNT(markers); ++i) {
            separator = strstr(clause, markers[i]);
            if (separator) {
                skip = strlen(markers[i]);
                break;
            }
        }
        if (!separator)
            return true;
    } else {
        bool found = cut(clause, l == ES ? "si" : "if", true);
        if (strict && l == EN && !found)
            c->inverted = cut(clause, "unless", true);
        if (!found && !c->inverted)
            return true;
        separator = strchr(clause, ',');
        if (!separator)
            return false;
        skip = 1;
    }
    c->present = true;
    if (!exact_cpy(c->source, sizeof c->source, clause, (size_t)(separator - clause)))
        return false;
    strip(c->source);
    memmove(clause, separator + skip, strlen(separator + skip) + 1);
    strip(clause);
    for (size_t i = 0; i < COUNT(weather); ++i)
        for (int neg = 0; neg < 2; ++neg)
            if (term(c->source, weather[i][l][neg])) {
                c->weather = (int)i + 1;
                c->negative = (neg != 0) != c->inverted;
                return true;
            }
    if (strict && l == JA) {
        const char *const names[] = {"雨", "雪"};
        for (size_t i = 0; i < COUNT(names); ++i)
            if (term(c->source, names[i])) {
                c->weather = (int)i + 1;
                return true;
            }
    }
    if (!parse_clause(c->source, l, extended, strict, extended10, &c->notice) || c->notice.tense == FUTURE)
        return false;
    c->notice.negative = c->notice.negative != c->inverted;
    return true;
}

static bool write_condition(const Condition *c, Locale l, const char *style, bool extended10, MdWriter *w)
{
    if (!c->present)
        return true;
    if (l != JA)
        md_write(w, l == EN ? "If " : "Si ");
    if (c->weather) {
        if (extended10 && l == EN && c->negative && !strcmp(style, "plain")) {
            Notice condition = {.subj = {.pronoun = 7}, .verb = c->weather == 1 ? RAIN : SNOW,
                                .tense = PRESENT, .negative = true};
            char verb[128];
            english_verb(&condition, true, verb);
            md_write(w, "it ");
            md_write(w, verb);
        } else
            md_write(w, weather[c->weather - 1][l][c->negative]);
    }
    else {
        char body[768];
        MdWriter nested = {body, 0, sizeof body, true};
        if (!render(&c->notice, l, l == JA ? "plain" : style, false, true, true, &nested))
            return false;
        size_t punct = l == JA ? strlen("。") : 1;
        if (nested.len < punct)
            return false;
        body[nested.len - punct] = '\0';
        if (l == JA && c->notice.verb == BE && c->notice.tense == PRESENT && !c->notice.negative) {
            /* A nominal clause uses the attributive copula before 場合. */
            size_t n = strlen(body), end = strlen("だ");
            if (n < end || strcmp(body + n - end, "だ"))
                return false;
            body[n - end] = '\0';
            md_write(w, body);
            md_write(w, "の");
        } else
            md_write(w, body);
    }
    md_write(w, l == JA ? "場合は、" : ", ");
    return w->ok;
}

typedef enum { SINGLE, ADDITION, CONTRAST } Connector;

static Connector split_join(char *s, Locale l, char **tail, size_t *offset)
{
    static const struct {
        Locale locale;
        const char *surface;
        Connector kind;
    } join[] = {{JA, "が、", CONTRAST},   {JA, "し、", ADDITION},    {JA, "、そして", ADDITION},
                {EN, ", but ", CONTRAST}, {EN, " but ", CONTRAST},   {EN, ", and ", ADDITION},
                {EN, " and ", ADDITION},  {ES, ", pero ", CONTRAST}, {ES, " pero ", CONTRAST},
                {ES, ", y ", ADDITION},   {ES, " y ", ADDITION},     {ES, " e ", ADDITION}};
    size_t size = strlen(s);
    for (size_t i = 0; i < size; ++i) {
        for (size_t k = 0; k < COUNT(join); ++k) {
            if (join[k].locale != l)
                continue;
            size_t n = strlen(join[k].surface);
            if (size - i < n || !equiv(s + i, join[k].surface, n))
                continue;
            s[i] = '\0';
            *offset = i + n;
            *tail = s + *offset;
            return join[k].kind;
        }
    }
    return SINGLE;
}

static const char *separator(Connector kind, Locale l, const Notice *tail, const char *style)
{
    if (l == JA)
        return kind == CONTRAST ? "が、" : "し、";
    if (l == EN)
        return kind == CONTRAST ? ", but " : ", and ";
    if (kind == CONTRAST)
        return ", pero ";
    char subject[160];
    bool polite = strcmp(style, "plain") && (!strcmp(style, "polite") || tail->polite);
    show_nominal(&tail->subj, ES, polite, subject);
    const char *s = subject;
    if (lower((unsigned char)*s) == 'h')
        ++s;
    if (lower((unsigned char)*s) == 'i' && lower((unsigned char)s[1]) != 'e')
        return " e ";
    return " y ";
}

static void write_clause_basis(const Notice *c, size_t start, size_t at, const Condition *condition,
                               Connector joined, MdWriter *basis)
{
    char meta[170];
    snprintf(meta, sizeof meta, "{\"開始\":%zu,\"終了\":%zu,\"述語\":\"%s\",\"時制\":\"%s\",\"否定\":%s",
             start, at, verbs[c->verb].base,
             c->tense == PAST      ? "過去"
             : c->tense == ABILITY ? "可能"
             : c->tense == FUTURE  ? "未来"
                                   : "非過去",
             c->negative ? "true" : "false");
    md_write(basis, meta);
    if (condition && condition->present) {
        md_write(basis, ",\"条件節\":");
        md_quote_n(basis, condition->source, strlen(condition->source));
        if (condition->inverted)
            md_write(basis, ",\"条件反転\":true");
    }
    char role[160];
    show_nominal(&c->subj, EN, true, role);
    md_write(basis, ",\"主語\":");
    md_quote_n(basis, role, strlen(role));
    if (verbs[c->verb].object) {
        show_nominal(&c->obj, EN, true, role);
        md_write(basis, ",\"対象\":");
        md_quote_n(basis, role, strlen(role));
    }
    if (c->day >= 0) {
        md_write(basis, ",\"相対日\":");
        md_quote_n(basis, days[c->day][JA], strlen(days[c->day][JA]));
    }
    if (c->extended)
        md_notice_time_basis(&c->temporal, basis);
    if (joined != SINGLE)
        md_write(basis, joined == CONTRAST ? ",\"接続\":\"対比\"" : ",\"接続\":\"並列\"");
    if (c->hour >= 0) {
        snprintf(meta, sizeof meta, ",\"時\":%d,\"分\":%d", c->hour, c->minute);
        md_write(basis, meta);
    }
    if (c->unit >= 0) {
        md_write(basis, ",\"数量\":");
        md_quote_n(basis, c->amount, strlen(c->amount));
        md_write(basis, ",\"単位\":");
        md_quote_n(basis, units[c->unit].en, strlen(units[c->unit].en));
    }
    md_write(basis, "}");
}

static bool sentence_period(const char *src, size_t start, size_t at, size_t size, Locale l, bool strict)
{
    if (at > start && at + 1 < size && digit(src[at - 1]) && digit(src[at + 1]))
        return false;
    if (!strict || l != EN)
        return true;
    bool first_dot = at > start && at + 1 < size && lower((unsigned char)src[at + 1]) == 'm' &&
                     (lower((unsigned char)src[at - 1]) == 'a' || lower((unsigned char)src[at - 1]) == 'p') &&
                     (at - start == 1 || ascii_space(src[at - 2]));
    if (first_dot && (at + 2 == size || src[at + 2] == '.' || ascii_space(src[at + 2])))
        return false;
    bool second_dot = at - start >= 3 && lower((unsigned char)src[at - 1]) == 'm' && src[at - 2] == '.' &&
                      (lower((unsigned char)src[at - 3]) == 'a' || lower((unsigned char)src[at - 3]) == 'p') &&
                      (at - start == 3 || ascii_space(src[at - 4]));
    if (second_dot && at + 1 < size) {
        if (src[at + 1] == ',')
            return false;
        size_t next = at + 1;
        while (next < size && ascii_space(src[next]))
            ++next;
        char tail[768];
        MdNoticeTime time = {0};
        size_t n = size - next;
        if (n >= sizeof tail)
            n = sizeof tail - 1;
        (void)exact_cpy(tail, sizeof tail, src + next, n);
        tail[strcspn(tail, ".")] = '\0';
        if (md_notice_time_read(tail, l, &time) ||
            (n >= 4 && (equiv(tail, "and ", 4) || equiv(tail, "but ", 4))))
            return false;
    }
    return true;
}

static bool translate_line(const char *src, size_t begin, size_t end, Locale l, Locale target, const char *style,
                           bool extended, bool strict, bool extended10, MdWriter *w, MdWriter *basis, size_t *count)
{
    size_t line_count = 0;
    for (size_t at = begin; at < end;) {
        while (at < end && ascii_space(src[at]))
            ++at;
        if (at == end)
            break;
        size_t start = at;
        size_t marker_begin = start, marker_size = 0;
        if (strict && start + 2 <= end && (src[start] == '-' || src[start] == '*') &&
            ascii_space(src[start + 1])) {
            at += 2;
            marker_size = 2;
            while (at < end && ascii_space(src[at]))
                ++at;
            start = at;
        }
        while (at < end) {
            if (src[at] == '.' && sentence_period(src, start, at, end, l, strict))
                break;
            if (end - at >= 3 && !memcmp(src + at, "。", 3))
                break;
            ++at;
        }
        char clause[768];
        Notice c = {0}, second = {0};
        Condition condition = {0};
        if ((!strict && *count >= 8) || at == start || !exact_cpy(clause, sizeof clause, src + start, at - start) ||
            !read_condition(clause, l, extended, strict, extended10, &condition))
            return false;
        char *tail = NULL;
        size_t right_start = 0;
        Connector joined = extended ? split_join(clause, l, &tail, &right_start) : SINGLE;
        size_t left_end = strlen(clause);
        if (!parse_clause(clause, l, extended, strict, extended10, &c) ||
            (joined != SINGLE && (condition.present || !parse_clause(tail, l, extended, strict, extended10, &second))))
            return false;
        if (*count)
            md_write(basis, ",");
        if (line_count && target != JA)
            md_write(w, " ");
        if (marker_size) {
            char marker[3] = {src[marker_begin], ' ', '\0'};
            md_write(w, marker);
        }
        if (!write_condition(&condition, target, style, extended10, w) ||
            !render(&c, target, style, !condition.present, joined == SINGLE, false, w))
            return false;
        if (joined != SINGLE) {
            md_write(w, separator(joined, target, &second, style));
            if (!render(&second, target, style, false, true, false, w))
                return false;
        }
        write_clause_basis(&c, start, joined == SINGLE ? at : start + left_end, &condition, SINGLE, basis);
        if (joined != SINGLE) {
            md_write(basis, ",");
            write_clause_basis(&second, start + right_start, at, NULL, joined, basis);
        }
        ++*count;
        ++line_count;
        if (at < end)
            at += src[at] == '.' ? 1u : 3u;
    }
    return w->ok && basis->ok;
}

bool md_spanish_translate(const char *src, size_t bytes, const char *from, const char *to, const char *style,
                          bool extended, bool strict, bool extended10, char *out, size_t cap, MdWriter *basis)
{
    Locale l = !strcmp(from, "ja") ? JA : !strcmp(from, "en") ? EN : ES;
    Locale target = !strcmp(to, "ja") ? JA : !strcmp(to, "en") ? EN : ES;
    MdWriter w = {out, 0, cap, true};
    out[0] = '\0';
    md_write(basis, "[");
    size_t count = 0;
    for (size_t begin = 0; begin < bytes;) {
        size_t end = bytes;
        if (extended10) {
            end = begin;
            while (end < bytes && src[end] != '\n' && src[end] != '\r')
                ++end;
        }
        if (begin)
            md_write(&w, "\n");
        if (!translate_line(src, begin, end, l, target, style, extended, strict, extended10, &w, basis, &count))
            return false;
        begin = end;
        if (begin < bytes && src[begin++] == '\r' && begin < bytes && src[begin] == '\n')
            ++begin;
    }
    md_write(basis, "]");
    return count > 0 && w.ok && basis->ok;
}
