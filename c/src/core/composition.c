#include "composition.h"

#include "../internal.h"

#include <string.h>

typedef struct {
    const char *text;
    size_t bytes;
} MdCompositionField;

static bool spacing(unsigned char ch) {
    return ch == ' ' || ch == '\t' || ch == '\n';
}

static size_t leading_space(const char *text, size_t remaining) {
    if (spacing((unsigned char)text[0])) return 1;
    if (remaining >= 3 && !memcmp(text,"　",3)) return 3;
    if (remaining >= 2 && !memcmp(text,"\xc2\xa0",2)) return 2;
    return 0;
}

static size_t trailing_space(const char *text, size_t remaining) {
    if (spacing((unsigned char)text[remaining-1])) return 1;
    if (remaining >= 3 && !memcmp(text+remaining-3,"　",3)) return 3;
    if (remaining >= 2 && !memcmp(text+remaining-2,"\xc2\xa0",2)) return 2;
    return 0;
}

static MdCompositionStatus read_field(MdCompositionField *field, const char *text,
                                      size_t limit, bool multiline) {
    *field = (MdCompositionField){0};
    if (!text) return MD_COMPOSE_COMPLETE;
    const size_t n = strlen(text);
    if (n > limit) return MD_COMPOSE_LIMIT;
    if (!md_utf8_valid(text,n)) return MD_COMPOSE_INVALID;
    for (size_t i = 0; i < n; ++i) {
        unsigned char ch = (unsigned char)text[i];
        if (ch < 0x20u && !(multiline && spacing(ch))) return MD_COMPOSE_INVALID;
        if (ch == 0x7fu || (ch == 0xc2u && (unsigned char)text[i+1] <= 0x9fu))
            return MD_COMPOSE_INVALID;
    }
    if (!multiline && (strstr(text,"\xe2\x80\xa8") || strstr(text,"\xe2\x80\xa9")))
        return MD_COMPOSE_INVALID;
    size_t first = 0, end = n;
    size_t space;
    while (first < end && (space = leading_space(text+first,end-first)) > 0)
        first += space;
    while (end > first && (space = trailing_space(text+first,end-first)) > 0)
        end -= space;
    field->text = text + first;
    field->bytes = end - first;
    return MD_COMPOSE_COMPLETE;
}

static void write_field(MdWriter *out, MdCompositionField field) {
    if (!out->ok || !field.bytes) return;
    if (field.bytes >= out->cap - out->len) {
        out->ok = false;
        return;
    }
    memcpy(out->buf+out->len,field.text,field.bytes);
    out->len += field.bytes;
    out->buf[out->len] = '\0';
}

static size_t sentence_mark(MdCompositionField field) {
    static const char *const marks[] = {".","?","!","。","？","！","…","．"};
    for (size_t i = 0; i < sizeof(marks)/sizeof(*marks); ++i) {
        const size_t width = strlen(marks[i]);
        if (field.bytes >= width && !memcmp(field.text+field.bytes-width,marks[i],width))
            return width;
    }
    return 0;
}

static MdCompositionStatus body_sentence_count(MdCompositionField field, size_t *count) {
    *count = 0;
    if (!field.bytes) return MD_COMPOSE_COMPLETE;
    MdChatResult passages;
    MdChatStatus status = md_chat_select(MD_CHAT_EXTRACT,field.text,field.bytes,0,field.bytes,
                                         NULL,0,MD_CHAT_RESULT_LIMIT,&passages);
    if (status == MD_CHAT_LIMIT || passages.more) return MD_COMPOSE_LIMIT;
    if (status != MD_CHAT_FOUND) return MD_COMPOSE_INVALID;
    /* Newlines separate passages for extraction. Only a marked interior
       passage ends a sentence in the literal body. */
    for (size_t i = 0; i < passages.count; ++i) {
        MdChatSpan span = passages.spans[i];
        MdCompositionField part = {field.text+span.begin,span.end-span.begin};
        if (sentence_mark(part) || i+1 == passages.count) ++*count;
    }
    return MD_COMPOSE_COMPLETE;
}

/* Present explicit Japanese source sentences as a polite report without
   choosing a different verb or altering any condition in the message. */
static MdCompositionStatus report_quoted_body(MdCompositionField *message, char text[1025]) {
    MdChatResult passages;
    MdChatStatus status = md_chat_select(MD_CHAT_EXTRACT,message->text,message->bytes,0,message->bytes,
                                         NULL,0,MD_CHAT_RESULT_LIMIT,&passages);
    if (status == MD_CHAT_LIMIT || passages.more) return MD_COMPOSE_LIMIT;
    if (status != MD_CHAT_FOUND) return MD_COMPOSE_INVALID;
    MdWriter w = {text,0,1025,true};
    for (size_t i = 0; i < passages.count; ++i) {
        MdChatSpan span = passages.spans[i];
        MdCompositionField part = {message->text+span.begin,span.end-span.begin};
        size_t mark = sentence_mark(part);
        if (mark) {
            const char *suffix = part.text+part.bytes-mark;
            if ((mark != sizeof("。")-1u || memcmp(suffix,"。",mark)) &&
                (mark != 1u || *suffix != '.')) return MD_COMPOSE_CONSTRAINT;
            part.bytes -= mark;
        } else if (i+1 < passages.count) return MD_COMPOSE_CONSTRAINT;
        if (!part.bytes) return MD_COMPOSE_INVALID;
        md_write(&w,"「");
        write_field(&w,part);
        md_write(&w,"」とお知らせいたします。");
    }
    if (!w.ok) return MD_COMPOSE_LIMIT;
    *message = (MdCompositionField){text,w.len};
    return MD_COMPOSE_COMPLETE;
}

static MdCompositionStatus render_body(const MdCompositionInput *input, MdCompositionField *message,
                                       size_t sentences, char text[1025]) {
    if (!input->grammar || !message->bytes) return MD_COMPOSE_INVALID;
    MdLanguageOptions presentation = *input->grammar;
    presentation.english = input->english;
    presentation.polite = input->polite;
    presentation.concise = input->concise;
    presentation.keep_source_language = false;
    MdLanguageResult rendered;
    MdLanguageStatus status = md_language_draft_body(message->text,message->bytes,sentences,
                                                     &presentation,&rendered);
    if (status == MD_LANGUAGE_LIMIT) return MD_COMPOSE_LIMIT;
    if (status == MD_LANGUAGE_CONSTRAINT) return MD_COMPOSE_CONSTRAINT;
    if (status == MD_LANGUAGE_INVALID) return MD_COMPOSE_INVALID;
    if (status != MD_LANGUAGE_COMPLETE) return MD_COMPOSE_UNSUPPORTED_CONTENT;
    MdWriter writer = {text,0,1025,true};
    for (size_t i = 0; i < rendered.count; ++i) {
        const MdLanguagePiece *piece = &rendered.pieces[i];
        if (i && presentation.english) md_write(&writer," ");
        const char *link = md_language_link_word(piece->leading_link,presentation.english);
        if (link) {
            md_write(&writer,link);
            md_write(&writer,presentation.english ? ", " : "、");
        }
        md_write(&writer,piece->text);
    }
    if (!writer.ok) return MD_COMPOSE_LIMIT;
    *message = (MdCompositionField){text,writer.len};
    return MD_COMPOSE_COMPLETE;
}

static MdCompositionField resolved_deadline(MdCompositionField label, const char *kind,
                                            bool english) {
    static const struct { const char *en, *ja; } relative[] = {
        {"today","今日"}, {"tomorrow","明日"}, {"yesterday","昨日"}, {"now","今"}
    };
    if (!label.bytes || !kind) return label;
    for (size_t i = 0; i < sizeof(relative)/sizeof(*relative); ++i) {
        if (!strcmp(kind,relative[i].en)) {
            const char *term = english ? relative[i].en : relative[i].ja;
            return (MdCompositionField){term,strlen(term)};
        }
    }
    return label;
}

static void write_line(MdWriter *out, const char *label, MdCompositionField value) {
    if (!value.bytes) return;
    md_write(out,label);
    write_field(out,value);
    md_write(out,"\n");
}

MdCompositionStatus md_composition_render(const MdCompositionInput *input,
                                           char out[MD_COMPOSITION_CAP]) {
    if (!out) return MD_COMPOSE_INVALID;
    out[0] = '\0';
    if (!input || (input->format != MD_COMPOSE_EMAIL &&
        input->format != MD_COMPOSE_NOTE && input->format != MD_COMPOSE_NOTICE))
        return MD_COMPOSE_INVALID;
    MdCompositionField audience, purpose, deadline, action, message;
    const struct {
        MdCompositionField *field;
        const char *text;
        size_t limit;
        bool multiline;
    } fields[] = {
        {&audience,input->audience,256,false}, {&purpose,input->purpose,256,false},
        {&deadline,input->deadline,256,false}, {&action,input->action,512,false},
        {&message,input->message,1024,true}
    };
    for (size_t i = 0; i < sizeof(fields)/sizeof(*fields); ++i) {
        MdCompositionStatus status = read_field(fields[i].field,fields[i].text,
                                                fields[i].limit,fields[i].multiline);
        if (status != MD_COMPOSE_COMPLETE) return status;
    }
    char generated_action[MD_LANGUAGE_PIECE_CAP] = {0};
    if (action.bytes) {
        if (!input->grammar) return MD_COMPOSE_UNSUPPORTED_CONTENT;
        MdLanguageOptions grammar = *input->grammar;
        grammar.english = input->english;
        grammar.polite = input->polite;
        grammar.concise = input->concise;
        grammar.friendly = input->friendly;
        grammar.keep_source_language = false;
        grammar.compose_dialogue = true;
        MdLanguageStatus status = md_language_compose_intent(action.text,action.bytes,
                                                              &grammar,generated_action);
        if (status == MD_LANGUAGE_LIMIT) return MD_COMPOSE_LIMIT;
        if (status == MD_LANGUAGE_INVALID) return MD_COMPOSE_INVALID;
        if (status == MD_LANGUAGE_CONSTRAINT) return MD_COMPOSE_CONSTRAINT;
        if (status != MD_LANGUAGE_COMPLETE) return MD_COMPOSE_UNSUPPORTED_CONTENT;
        size_t bytes = strlen(generated_action);
        if (!bytes || bytes >= sizeof(generated_action)) return MD_COMPOSE_LIMIT;
        action = (MdCompositionField){generated_action,bytes};
    }
    bool has_content = action.bytes || message.bytes;
    if (!has_content && (!input->preview || !(audience.bytes || purpose.bytes || deadline.bytes)))
        return MD_COMPOSE_NEEDS_CONTENT;
    if (input->sentences > MD_LANGUAGE_PIECE_LIMIT) return MD_COMPOSE_LIMIT;
    size_t body_sentences = input->sentences;
    if (body_sentences && has_content) {
        size_t action_sentences;
        MdCompositionStatus status = body_sentence_count(action,&action_sentences);
        if (status != MD_COMPOSE_COMPLETE) return status;
        if (action_sentences > body_sentences) return MD_COMPOSE_CONSTRAINT;
        body_sentences -= action_sentences;
        if (message.bytes && !body_sentences) return MD_COMPOSE_CONSTRAINT;
        if (!message.bytes && body_sentences) return MD_COMPOSE_CONSTRAINT;
    }
    char rendered[1025];
    if (input->analyze_message) {
        MdCompositionStatus status = render_body(input,&message,body_sentences,rendered);
        if (status != MD_COMPOSE_COMPLETE) return status;
    } else if (input->sentences && has_content) {
        size_t message_sentences;
        MdCompositionStatus status = body_sentence_count(message,&message_sentences);
        if (status != MD_COMPOSE_COMPLETE) return status;
        if (body_sentences != message_sentences) return MD_COMPOSE_CONSTRAINT;
    }
    if (input->grammar && input->polite && !input->english && !input->analyze_message && message.bytes) {
        MdCompositionStatus status = report_quoted_body(&message,rendered);
        if (status != MD_COMPOSE_COMPLETE) return status;
    }
    deadline = resolved_deadline(deadline,input->deadline_kind,input->english);
    MdWriter writer = {out,0,MD_COMPOSITION_CAP,true};
    if (input->format == MD_COMPOSE_EMAIL) {
        write_line(&writer,input->english ? "To " : "宛先 ",audience);
        write_line(&writer,input->english ? "Subject " : "件名 ",purpose);
    } else if (input->preview || input->format == MD_COMPOSE_NOTICE) {
        write_line(&writer,"",purpose);
        write_line(&writer,input->english ? "For " : "対象 ",audience);
    }
    if (writer.len && has_content) md_write(&writer,"\n");
    if (message.bytes) {
        if (input->grammar && input->english && !input->analyze_message && input->polite)
            md_write(&writer,"Please note the following\n");
        write_field(&writer,message);
        if (!sentence_mark(message)) md_write(&writer,input->english ? "." : "。");
    }
    if (action.bytes) {
        if (message.bytes) md_write(&writer,"\n\n");
        write_field(&writer,action);
    }
    if (deadline.bytes) {
        if (has_content) md_write(&writer,"\n\n");
        md_write(&writer,input->english ? "Deadline " : "期限 ");
        write_field(&writer,deadline);
    }
    if (has_content && input->format == MD_COMPOSE_EMAIL && input->polite && !input->concise && !input->sentences)
        md_write(&writer,input->english ? "\n\nThank you." : "\n\nよろしくお願いいたします。");
    if (!writer.ok) {
        out[0] = '\0';
        return MD_COMPOSE_LIMIT;
    }
    return MD_COMPOSE_COMPLETE;
}
