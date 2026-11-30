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
    bool has_content = action.bytes || message.bytes;
    if (!has_content && (!input->preview || !(audience.bytes || purpose.bytes || deadline.bytes)))
        return MD_COMPOSE_NEEDS_CONTENT;
    if (action.bytes) action = (MdCompositionField){input->action,strlen(input->action)};
    deadline = resolved_deadline(deadline,input->deadline_kind,input->english);
    MdWriter writer = {out,0,MD_COMPOSITION_CAP,true};
    if (input->format == MD_COMPOSE_EMAIL) {
        write_line(&writer,input->english ? "To " : "宛先 ",audience);
        write_line(&writer,input->english ? "Subject " : "件名 ",purpose);
    } else {
        write_line(&writer,"",purpose);
        write_line(&writer,input->english ? "For " : "対象 ",audience);
    }
    if (writer.len && has_content) md_write(&writer,"\n");
    if (message.bytes) {
        write_field(&writer,message);
        if (!sentence_mark(message)) md_write(&writer,input->english ? "." : "。");
    }
    if (action.bytes) {
        if (message.bytes) md_write(&writer,"\n\n");
        md_write(&writer,input->english ? "Requested action\n" : "依頼内容\n");
        write_field(&writer,action);
    }
    if (deadline.bytes) {
        if (has_content) md_write(&writer,"\n\n");
        md_write(&writer,input->english ? "Deadline " : "期限 ");
        write_field(&writer,deadline);
    }
    if (has_content && input->format == MD_COMPOSE_EMAIL && input->polite && !input->concise)
        md_write(&writer,input->english ? "\n\nThank you." : "\n\nよろしくお願いいたします。");
    if (!writer.ok) {
        out[0] = '\0';
        return MD_COMPOSE_LIMIT;
    }
    return MD_COMPOSE_COMPLETE;
}
