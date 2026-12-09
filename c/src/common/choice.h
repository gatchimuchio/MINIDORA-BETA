#ifndef MINIDORA_COMMON_CHOICE_H
#define MINIDORA_COMMON_CHOICE_H

#include <stdbool.h>
#include <stddef.h>

#define MD_CHOICE_LIMIT 26u

typedef struct {
    size_t begin;
    size_t end;
} MdChoiceSpan;

typedef struct {
    MdChoiceSpan question;
    MdChoiceSpan options[MD_CHOICE_LIMIT];
    size_t count;
    bool has_question_mark;
} MdChoiceText;

bool md_choice_text_parse(const char *text, size_t length, MdChoiceText *parsed);

#endif
