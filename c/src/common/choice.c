#include "choice.h"

#include <string.h>

typedef enum {
    CHOICE_ALPHA_PAREN,
    CHOICE_ALPHA_PERIOD,
    CHOICE_ALPHA_GROUP,
    CHOICE_NUMBER_PAREN,
    CHOICE_NUMBER_PERIOD,
    CHOICE_BULLET
} ChoiceMarkerStyle;

static bool choice_space(char ch)
{
    return ch==' ' || ch=='\t' || ch=='\n' || ch=='\r' || ch=='\f' || ch=='\v';
}

static bool choice_letter(char ch, unsigned *index)
{
    if (ch>='A' && ch<='Z') *index=(unsigned)(ch-'A');
    else if (ch>='a' && ch<='z') *index=(unsigned)(ch-'a');
    else return false;
    return true;
}

static bool choice_line_prefix(const char *text, size_t at)
{
    while (at && text[at-1u]!='\n' && text[at-1u]!='\r') {
        if (text[at-1u]!=' ' && text[at-1u]!='\t') return false;
        --at;
    }
    return true;
}

static bool choice_marker(const char *text, size_t length, size_t at,
                          unsigned *index, ChoiceMarkerStyle *style, size_t *after)
{
    if (at>=length) return false;
    if ((text[at]=='-' || text[at]=='+' || text[at]=='*') && length-at>=2u &&
        (text[at+1u]==' ' || text[at+1u]=='\t') && choice_line_prefix(text,at)) {
        *index=0u;
        *style=CHOICE_BULLET;
        *after=at+1u;
        return true;
    }
    char letter=text[at];
    if (letter=='(' && length-at>=4u && text[at+2u]==')' && choice_space(text[at+3u])) {
        if (!choice_letter(text[at+1u],index)) return false;
        *style=CHOICE_ALPHA_GROUP;
        *after=at+3u;
        return true;
    }
    if (letter>='0' && letter<='9') {
        size_t end=at;
        unsigned number=0;
        while (end<length && text[end]>='0' && text[end]<='9') {
            unsigned digit=(unsigned)(text[end]-'0');
            if (number>MD_CHOICE_LIMIT/10u ||
                (number==MD_CHOICE_LIMIT/10u && digit>MD_CHOICE_LIMIT%10u)) return false;
            number=number*10u+digit;
            ++end;
        }
        if (!number || number>MD_CHOICE_LIMIT || end+1u>=length || !choice_space(text[end+1u]))
            return false;
        if (text[end]==')') *style=CHOICE_NUMBER_PAREN;
        else if (text[end]=='.') *style=CHOICE_NUMBER_PERIOD;
        else return false;
        *index=number-1u;
        *after=end+1u;
        return true;
    }
    if (!choice_letter(letter,index) || length-at<3u || !choice_space(text[at+2u])) return false;
    if (text[at+1u]==')') *style=CHOICE_ALPHA_PAREN;
    else if (text[at+1u]=='.') *style=CHOICE_ALPHA_PERIOD;
    else return false;
    *after=at+2u;
    return true;
}

static MdChoiceSpan choice_trim(const char *text, MdChoiceSpan span)
{
    while (span.begin<span.end && choice_space(text[span.begin])) ++span.begin;
    while (span.begin<span.end && choice_space(text[span.end-1u])) --span.end;
    return span;
}

bool md_choice_text_parse(const char *text, size_t length, MdChoiceText *parsed)
{
    if (!text || !parsed) return false;
    *parsed=(MdChoiceText){0};
    char close[32];
    size_t depth=0;
    size_t first=length;
    ChoiceMarkerStyle style=CHOICE_ALPHA_PAREN;
    for (size_t at=0;at<length;++at) {
        if (!depth && parsed->count==0u && text[at]=='?') parsed->has_question_mark=true;
        if (!depth && parsed->count==0u && length-at>=3u &&
            !memcmp(text+at,"？",3u)) {
            parsed->has_question_mark=true;
            at+=2u;
            continue;
        }
        unsigned label=0;
        ChoiceMarkerStyle marker_style;
        size_t after=0;
        if (!depth && at && choice_space(text[at-1u]) &&
            choice_marker(text,length,at,&label,&marker_style,&after)) {
            if (!parsed->count) {
                if (label==0u) {
                    first=at;
                    style=marker_style;
                    parsed->options[0].begin=after;
                    parsed->count=1u;
                }
            } else if (marker_style==style) {
                if (parsed->count==MD_CHOICE_LIMIT ||
                    (marker_style!=CHOICE_BULLET && label!=(unsigned)parsed->count)) return false;
                parsed->options[parsed->count-1u].end=at;
                parsed->options[parsed->count].begin=after;
                ++parsed->count;
            } else if (label==(unsigned)parsed->count) {
                return false;
            }
            at=after-1u;
            continue;
        }
        if (text[at]=='(' || text[at]=='[' || text[at]=='{') {
            if (depth==sizeof close) return false;
            close[depth++]=text[at]=='(' ? ')' : text[at]=='[' ? ']' : '}';
        } else if (text[at]==')' || text[at]==']' || text[at]=='}') {
            if (!depth || close[--depth]!=text[at]) return false;
        }
    }
    if (depth || parsed->count<2u || first==length) return false;
    parsed->question=choice_trim(text,(MdChoiceSpan){0,first});
    parsed->options[parsed->count-1u].end=length;
    for (size_t i=0;i<parsed->count;++i) {
        parsed->options[i]=choice_trim(text,parsed->options[i]);
        if (parsed->options[i].begin==parsed->options[i].end) return false;
    }
    return parsed->question.begin!=parsed->question.end;
}
