#include "chat.h"
#include "../internal.h"
#include "language.h"

#include <string.h>

enum { TERM_CAPACITY = MD_TEXT_LIMIT, FOCUS_LIMIT = 24, GROUP_LIMIT = 16 };

typedef struct {
    MdChatSpan span;
    size_t term_begin, term_end;
    bool selected, matches;
} Passage;

typedef struct {
    MdChatSpan example;
    size_t last_passage;
    unsigned coverage;
    bool displayed;
} Term;

typedef struct {
    size_t terms_used, links_used;
    Term terms[TERM_CAPACITY];
    size_t links[TERM_CAPACITY];
} Terms;

typedef enum { GAP, LATIN, HAN, HIRAGANA, KATAKANA, LETTERS } Script;

static uint32_t rune(const char *text, size_t *at) {
    const unsigned char *p = (const unsigned char *)text + *at;
    uint32_t ch = *p;
    ++*at;
    if (ch < 0x80) return ch;
    unsigned width = ch < 0xe0 ? 2u : ch < 0xf0 ? 3u : 4u;
    ch &= 0x7fu >> width;
    for (unsigned i = 1; i < width; ++i) ch = (ch << 6) | (p[i] & 0x3fu);
    *at += width - 1u;
    return ch;
}

static bool space(uint32_t ch) {
    return ch == ' ' || ch == '\t' || ch == '\n' || ch == '\r' || ch == 0x3000;
}

static unsigned lower_ascii(unsigned ch) {
    return ch >= 'A' && ch <= 'Z' ? ch + ('a' - 'A') : ch;
}

static bool alnum_ascii(unsigned ch) {
    ch = lower_ascii(ch);
    return (ch >= 'a' && ch <= 'z') || (ch >= '0' && ch <= '9') || ch == '_';
}

static Script script(uint32_t ch) {
    if (alnum_ascii(ch) || (ch >= 0xc0 && ch <= 0x24f && ch != 0xd7 && ch != 0xf7)) return LATIN;
    if ((ch >= 0x3400 && ch <= 0x9fff) || (ch >= 0x20000 && ch <= 0x323af)) return HAN;
    if (ch >= 0x3041 && ch <= 0x309f) return HIRAGANA;
    if (ch >= 0x30a1 && ch <= 0x30ff && ch != 0x30fb) return KATAKANA;
    if ((ch >= 0x370 && ch <= 0x52f) || (ch >= 0xac00 && ch <= 0xd7a3)) return LETTERS;
    return GAP;
}

static bool equal_folded(const char *a, size_t an, const char *b, size_t bn) {
    if (an != bn) return false;
    for (size_t i = 0; i < an; ++i)
        if (lower_ascii((unsigned char)a[i]) != lower_ascii((unsigned char)b[i])) return false;
    return true;
}

static bool grammatical_word(const char *text, size_t n) {
    static const char *const words[] = {
        "a","an","and","are","as","at","be","but","by","for","from","has","have","in","is","it",
        "of","on","or","that","the","these","this","those","to","was","were","will","with",
        "です","ます","でした","ました","しかし","また","について"
    };
    for (size_t i = 0; i < sizeof(words)/sizeof(*words); ++i)
        if (equal_folded(text,n,words[i],strlen(words[i]))) return true;
    return false;
}

static bool token(const char *text, size_t length, size_t *cursor, MdChatSpan *span) {
    while (*cursor < length) {
        size_t begin = *cursor, end = begin;
        Script kind = script(rune(text,&end));
        *cursor = end;
        if (kind == GAP) continue;
        size_t chars = 1;
        for (size_t next = end; next < length; next = end) {
            if (script(rune(text,&next)) != kind) break;
            end = next;
            ++chars;
            if (kind == HAN) break;
        }
        /* Overlap Han pairs so a term can cross an unknown word boundary. */
        if (kind != HAN) *cursor = end;
        if ((kind == HIRAGANA && chars == 1) || grammatical_word(text+begin,end-begin)) continue;
        *span = (MdChatSpan){begin,end};
        return true;
    }
    return false;
}

static bool bounds(const char *text, size_t length, size_t begin, size_t end) {
    return begin < end && end <= length && ((unsigned char)text[begin] & 0xc0u) != 0x80u &&
           (end == length || ((unsigned char)text[end] & 0xc0u) != 0x80u);
}

static MdChatSpan trim(const char *text, size_t begin, size_t end) {
    size_t first = end, last = end;
    for (size_t at = begin; at < end;) {
        size_t before = at;
        if (space(rune(text,&at))) continue;
        if (first == end) first = before;
        last = at;
    }
    return (MdChatSpan){first,last};
}

static uint32_t closing(uint32_t ch) {
    switch (ch) {
    case '"': return '"';
    case '(': return ')';
    case '[': return ']';
    case '{': return '}';
    case 0x2018: return 0x2019;
    case 0x201c: return 0x201d;
    case 0xff08: return 0xff09;
    case 0x3008: return 0x3009;
    case 0x300a: return 0x300b;
    case 0x300c: return 0x300d;
    case 0x300e: return 0x300f;
    case 0x3010: return 0x3011;
    default: return 0;
    }
}

static bool punctuation(uint32_t ch) {
    return ch == '.' || ch == '!' || ch == '?' || ch == 0x3002 || ch == 0xff01 || ch == 0xff1f ||
           ch == 0xff0e;
}

static bool list_separator(uint32_t ch) {
    return ch == ',' || ch == ';' || ch == 0x3001 || ch == 0xff0c || ch == 0xff1b;
}

typedef struct {
    Passage *all;
    size_t count;
} PassageList;

static bool append_passage(void *context, MdChatSpan span) {
    PassageList *list = context;
    if (list->count == MD_CHAT_PASSAGE_LIMIT) return false;
    list->all[list->count++].span = span;
    return true;
}

static bool visit_passage(const char *text, size_t begin, size_t end,
                           MdChatVisitPassage visit, void *context) {
    MdChatSpan span = trim(text,begin,end);
    return span.begin == span.end || visit(context,span);
}

static bool passages(const char *text, size_t begin, size_t end, bool lines,
                     bool strict, MdChatVisitPassage visit, void *context) {
    uint32_t groups[GROUP_LIMIT] = {0};
    size_t depth = 0, start = begin;
    for (size_t at = begin; at < end;) {
        size_t before = at;
        uint32_t ch = rune(text,&at);
        size_t look = at;
        uint32_t following = look < end ? rune(text,&look) : 0;
        bool boundary = false;
        if (depth && ch == groups[depth-1]) --depth;
        else if (closing(ch)) {
            if (depth == GROUP_LIMIT) return false;
            groups[depth++] = closing(ch);
        } else if ((ch == '\n' || ch == '\r') && !depth) {
            if (lines) boundary = true;
            else if (!strict) boundary = true;
            else {
                /* A wrapped line can continue a qualified sentence. Do not
                   detach its second line and promote it to a standalone claim. */
                size_t next = at;
                if (ch == '\r' && next < end && text[next] == '\n') ++next;
                while (next < end && (text[next] == ' ' || text[next] == '\t')) ++next;
                boundary = next == end || text[next] == '\n' || text[next] == '\r';
            }
        } else if (lines && !depth && list_separator(ch) &&
                   !(ch == ',' && before > begin && at < end &&
                     text[before-1u] >= '0' && text[before-1u] <= '9' &&
                     text[at] >= '0' && text[at] <= '9')) {
            boundary = true;
        } else if (!depth && punctuation(ch)) {
            /* Dots within tokens and terminators within quotations or
               parentheses cannot end the outer sentence. */
            bool terminator = ch != '.' || !following || space(following);
            boundary = terminator && !punctuation(following);
        }
        if (boundary) {
            size_t passage_end = (lines && list_separator(ch)) || ch == '\n' || ch == '\r' ? before : at;
            if (!visit_passage(text,start,passage_end,visit,context)) return false;
            start = at;
        }
    }
    return (!strict || !depth) && visit_passage(text,start,end,visit,context);
}

bool md_chat_each_passage(const char *source, size_t bytes, MdChatVisitPassage visit, void *context) {
    return source && visit && md_utf8_valid(source,bytes) && !memchr(source,'\0',bytes) &&
           passages(source,0,bytes,false,true,visit,context);
}

bool md_chat_paragraph_break(const char *source, size_t begin, size_t end) {
    unsigned lines = 0;
    for (size_t i = begin; i < end; ++i) {
        if (source[i] == '\n' && i > begin && source[i-1] == '\r') continue;
        if ((source[i] == '\n' || source[i] == '\r') && ++lines > 1) return true;
    }
    return false;
}

bool md_chat_source_gap_clear(const char *source, size_t length, size_t begin, size_t end) {
    if (!source || begin > end || end > length || md_chat_paragraph_break(source,begin,end)) return false;
    if (begin == end) return true;
    MdChatResult omitted;
    return md_chat_select(MD_CHAT_LINES,source,length,begin,end,NULL,0,1,&omitted) == MD_CHAT_NOT_FOUND;
}

static bool phrase_at(const char *text, MdChatSpan range, const char *topic, MdChatSpan focus) {
    size_t n = focus.end - focus.begin;
    if (n > range.end - range.begin) return false;
    const char *key = topic+focus.begin;
    for (size_t at = range.begin; at <= range.end-n; ++at) {
        if (((unsigned char)text[at] & 0xc0u) == 0x80u) continue;
        if (alnum_ascii((unsigned char)key[0]) && at > range.begin &&
            alnum_ascii((unsigned char)text[at-1])) continue;
        if (alnum_ascii((unsigned char)key[n-1]) && at+n < range.end &&
            alnum_ascii((unsigned char)text[at+n])) continue;
        if (equal_folded(text+at,n,key,n)) return true;
    }
    return false;
}

static bool match_topic(const char *text, MdChatSpan range, const char *topic, MdChatSpan focus,
                        const MdChatSpan *words, size_t count) {
    if (focus.begin == focus.end) return true;
    if (phrase_at(text,range,topic,focus)) return true;
    if (count <= 1) return false;
    for (size_t i = 0; i < count; ++i)
        if (!phrase_at(text,range,topic,words[i])) return false;
    return true;
}

static size_t find_term(const char *text, const Terms *index, MdChatSpan span) {
    for (size_t i = 0; i < index->terms_used; ++i) {
        MdChatSpan example = index->terms[i].example;
        if (equal_folded(text+span.begin,span.end-span.begin,
                         text+example.begin,example.end-example.begin)) return i;
    }
    return index->terms_used;
}

static bool index_passage(const char *text, Passage *p, size_t number, Terms *index) {
    p->term_begin = index->links_used;
    size_t at = p->span.begin;
    MdChatSpan lexeme;
    while (token(text,p->span.end,&at,&lexeme)) {
        size_t slot = find_term(text,index,lexeme);
        if (slot == index->terms_used) {
            if (slot == TERM_CAPACITY) return false;
            index->terms[index->terms_used++] = (Term){lexeme,0,0,false};
        }
        Term *item = &index->terms[slot];
        if (item->last_passage == number) continue;
        if (index->links_used == TERM_CAPACITY) return false;
        item->last_passage = number;
        ++item->coverage;
        index->links[index->links_used++] = slot;
    }
    p->term_end = index->links_used;
    return true;
}

static unsigned weight(const Terms *index, const Passage *p) {
    unsigned score = 0;
    for (size_t i = p->term_begin; i < p->term_end; ++i) {
        const Term *term = &index->terms[index->links[i]];
        if (!term->displayed) score += term->coverage > 1u ? 2u * term->coverage : 1u;
    }
    size_t count = p->term_end - p->term_begin;
    return (unsigned)(256u * score / (count + 3u));
}

static bool duplicate(const char *text, const Passage *all, size_t count, size_t candidate) {
    MdChatSpan span = all[candidate].span;
    for (size_t i = 0; i < count; ++i) {
        MdChatSpan other = all[i].span;
        if (all[i].selected && equal_folded(text+span.begin,span.end-span.begin,
                                            text+other.begin,other.end-other.begin)) return true;
    }
    return false;
}

typedef struct {
    uint64_t fingerprint;
    size_t representative;
    bool covered;
} SummaryGroup;

static uint64_t meaning_fingerprint(const MdLanguageMeaning *meaning) {
    uint64_t fingerprint = UINT64_C(14695981039346656037) ^ (uint64_t)meaning->negative;
    for (const unsigned char *p = (const unsigned char *)meaning->key; *p; ++p)
        fingerprint = (fingerprint ^ *p) * UINT64_C(1099511628211);
    return fingerprint ? fingerprint : 1u;
}

static void group_meanings(const char *text, const Passage *all, size_t count, SummaryGroup *groups) {
    size_t scope_begin = 0;
    for (size_t i = 0; i < count; ++i) {
        groups[i].representative = i;
        MdChatSpan current = all[i].span;
        if (i && md_chat_paragraph_break(text,all[i-1].span.end,current.begin)) scope_begin = i;
        MdLanguageMeaning meaning;
        if (!md_language_meaning(text+current.begin,current.end-current.begin,&meaning)) {
            scope_begin = i+1;
            continue;
        }
        groups[i].fingerprint = meaning_fingerprint(&meaning);
        for (size_t k = scope_begin; k < i; ++k) {
            if (groups[k].representative != k || groups[k].fingerprint != groups[i].fingerprint) continue;
            MdChatSpan peer = all[k].span;
            MdLanguageMeaning other;
            /* The fingerprint only narrows candidates. A full proof is
               required before folding two original passages together. */
            if (md_language_meaning(text+peer.begin,peer.end-peer.begin,&other) &&
                meaning.negative == other.negative && !strcmp(meaning.key,other.key)) {
                groups[i].representative = k;
                break;
            }
        }
    }
}

static bool summarize(const char *text, Passage *all, size_t count, size_t limit, SummaryGroup *groups) {
    Terms index = {0};
    for (size_t i = 0; i < count; ++i)
        if (!index_passage(text,&all[i],i+1,&index)) return false;
    for (size_t i = 0; i < limit; ++i) {
        size_t best = count;
        unsigned best_score = 0;
        for (size_t p = 0; p < count; ++p) {
            if (!all[p].matches || all[p].selected) continue;
            if (groups ? groups[groups[p].representative].covered : duplicate(text,all,count,p)) continue;
            unsigned score = weight(&index,&all[p]);
            if (best == count || score > best_score) {
                best = p;
                best_score = score;
            }
        }
        if (best == count) break;
        all[best].selected = true;
        if (groups) groups[groups[best].representative].covered = true;
        for (size_t t = all[best].term_begin; t < all[best].term_end; ++t)
            index.terms[index.links[t]].displayed = true;
    }
    return true;
}

static MdChatStatus select_passages(MdChatOperation operation, const char *source, size_t length,
                                    const MdChatSpan *ranges, size_t range_count,
                                    const char *topic, size_t topic_length, size_t limit,
                                    MdChatResult *out, MdChatSummary *semantic) {
    if (!out) return MD_CHAT_INVALID;
    *out = (MdChatResult){0};
    if (!(operation == MD_CHAT_SUMMARY || operation == MD_CHAT_EXTRACT || operation == MD_CHAT_LINES ||
          operation == MD_CHAT_ORGANIZE) ||
        !source || length > MD_TEXT_LIMIT || !ranges || !range_count ||
        range_count > MD_CHAT_PASSAGE_LIMIT ||
        !md_utf8_valid(source,length) || memchr(source,'\0',length) ||
        (!topic && topic_length) || (topic &&
         (topic_length > MD_TEXT_LIMIT || !md_utf8_valid(topic,topic_length) || memchr(topic,'\0',topic_length))))
        return MD_CHAT_INVALID;
    for (size_t i=0; i<range_count; ++i)
        if (!bounds(source,length,ranges[i].begin,ranges[i].end) ||
            (i && ranges[i-1u].end > ranges[i].begin)) return MD_CHAT_INVALID;
    if (limit > MD_CHAT_RESULT_LIMIT) return MD_CHAT_LIMIT;
    if (!limit) limit = operation == MD_CHAT_SUMMARY ? 3u : MD_CHAT_RESULT_LIMIT;
    MdChatSpan focus = topic ? trim(topic,0,topic_length) : (MdChatSpan){0,0};
    MdChatSpan words[FOCUS_LIMIT];
    MdChatSpan word;
    size_t word_count = 0, cursor = focus.begin;
    while (topic && token(topic,focus.end,&cursor,&word)) {
        if (word_count == FOCUS_LIMIT) return MD_CHAT_LIMIT;
        words[word_count++] = word;
    }

    Passage all[MD_CHAT_PASSAGE_LIMIT] = {0};
    PassageList list = {.all=all};
    for (size_t i=0; i<range_count; ++i)
        if (!passages(source,ranges[i].begin,ranges[i].end,operation == MD_CHAT_LINES,false,
                      append_passage,&list)) return MD_CHAT_LIMIT;
    const size_t count = list.count;
    size_t hits = 0;
    for (size_t i = 0; i < count; ++i) {
        all[i].matches = match_topic(source,all[i].span,topic,focus,words,word_count);
        if (all[i].matches) ++hits;
    }
    if (!hits) return MD_CHAT_NOT_FOUND;
    SummaryGroup groups[MD_CHAT_PASSAGE_LIMIT] = {0};
    if (operation == MD_CHAT_SUMMARY) {
        if (semantic) group_meanings(source,all,count,groups);
        if (!summarize(source,all,count,limit,semantic ? groups : NULL)) return MD_CHAT_LIMIT;
    }
    size_t equivalents = 0;
    for (size_t i = 0; i < count && out->count < limit; ++i) {
        if (!(operation == MD_CHAT_SUMMARY ? all[i].selected : all[i].matches)) continue;
        size_t choice = out->count++;
        out->spans[choice] = all[i].span;
        if (!semantic) continue;
        for (size_t k = 0; k < count; ++k) {
            if (k == i || groups[k].representative != groups[i].representative) continue;
            semantic->equivalents[equivalents++] = all[k].span;
            ++semantic->equivalent_count[choice];
        }
    }
    if (!semantic) out->more = hits > out->count;
    else for (size_t i = 0; i < count; ++i) {
        if (all[i].matches && !groups[groups[i].representative].covered) {
            out->more = true;
            break;
        }
    }
    return MD_CHAT_FOUND;
}

MdChatStatus md_chat_select(MdChatOperation operation, const char *source, size_t length,
                            size_t begin, size_t end, const char *topic, size_t topic_length,
                            size_t limit, MdChatResult *out) {
    MdChatSpan range={begin,end};
    return select_passages(operation,source,length,&range,1u,topic,topic_length,limit,out,NULL);
}

MdChatStatus md_chat_select_ranges(MdChatOperation operation, const char *source, size_t length,
                                   const MdChatSpan *ranges, size_t range_count,
                                   const char *topic, size_t topic_length, size_t limit,
                                   MdChatResult *out) {
    return select_passages(operation,source,length,ranges,range_count,topic,topic_length,
                           limit,out,NULL);
}

MdChatStatus md_chat_summarize_semantic(const char *source, size_t length, size_t begin, size_t end,
                                       const char *topic, size_t topic_length, size_t limit,
                                       MdChatSummary *out) {
    if (!out) return MD_CHAT_INVALID;
    *out = (MdChatSummary){0};
    MdChatSpan range={begin,end};
    return select_passages(MD_CHAT_SUMMARY,source,length,&range,1u,topic,topic_length,limit,
                           &out->selected,out);
}
