#include "meaning_quantity.h"

#include "special_math.h"
#include "../input/surface.h"

#include <limits.h>
#include <stdint.h>
#include <string.h>

bool md_meaning_metric_operator(const char *text, size_t available)
{
    static const char *const tokens[] = {"/","*","^","／","·","⋅","×","±","∓","毎"};
    for (size_t i=0;i<sizeof tokens/sizeof *tokens;++i) {
        size_t count=strlen(tokens[i]);
        if (count<=available && !memcmp(text,tokens[i],count)) return true;
    }
    return false;
}

bool md_meaning_source_quantity_start(const char *text, size_t begin, size_t offset)
{
    if (offset==begin) return true;
    size_t left=offset;
    while (left>begin && (text[left-1u]==' ' || text[left-1u]=='\t')) --left;
    if (left==begin) return true;
    if (left<offset) {
        size_t token=left-1u;
        while (token>begin && ((unsigned char)text[token]&0xc0u)==0x80u) --token;
        return !md_meaning_metric_operator(text+token,left-token) && text[token]!='+' && text[token]!='-' &&
               (left-token!=strlen("−") || memcmp(text+token,"−",left-token)) &&
               (left-token!=strlen("＋") || memcmp(text+token,"＋",left-token)) &&
               (left-token!=strlen("－") || memcmp(text+token,"－",left-token));
    }
    unsigned char previous=(unsigned char)text[offset-1u];
    if (previous<0x80u) {
        if ((previous>='0' && previous<='9') || (previous>='A' && previous<='Z') ||
            (previous>='a' && previous<='z')) return false;
        return previous!='+' && previous!='-' && previous!='.' && previous!=',' &&
               previous!='/' && previous!='_';
    }
    size_t start=offset-1u;
    while (start>begin && ((unsigned char)text[start]&0xc0u)==0x80u) --start;
    char normalized[192];
    if (md_meaning_metric_operator(text+start,offset-start) ||
        md_surface_number_text(text+start,offset-start,normalized)) return false;
    static const char *const joins[]={"－","−","＋","．","／","，"};
    for (size_t i=0;i<sizeof joins/sizeof *joins;++i)
        if (strlen(joins[i])==offset-start && !memcmp(text+start,joins[i],offset-start)) return false;
    return true;
}

bool md_meaning_source_quantity_end(MdKnowledge *knowledge, const char *text,
                                    size_t offset, size_t end)
{
    if (offset==end) return true;
    unsigned char next=(unsigned char)text[offset];
    if (next<0x80u) {
        if (next==' ' || next=='\t' || next=='\r' || next=='\n') {
            size_t after=offset;
            while (after<end && (text[after]==' ' || text[after]=='\t')) ++after;
            if (md_meaning_metric_operator(text+after,end-after) ||
                (end-after>=4u &&
                 (text[after]=='p' || text[after]=='P') &&
                 (text[after+1u]=='e' || text[after+1u]=='E') &&
                 (text[after+2u]=='r' || text[after+2u]=='R') &&
                 (text[after+3u]==' ' || text[after+3u]=='\t'))) return false;
            size_t token=after;
            while (token<end && !strchr(" \t\r\n.,;:!?)\"'",text[token])) ++token;
            char unit[64];
            return token==after || !md_knowledge_unit(knowledge,text+after,token-after,unit);
        }
        if (next=='.' && offset+1u<end && text[offset+1u]!=' ' &&
            text[offset+1u]!='\t' && text[offset+1u]!='\r' &&
            text[offset+1u]!='\n' && text[offset+1u]!='\"' && text[offset+1u]!=')')
            return false;
        return next!=0u && strchr(".,;:!?)]'\"",next)!=NULL;
    }
    static const char *const delimiters[]={
        "。","、","」","』","）","　","です","だった","でした","である","を","が","と","の","に","ほど","以上","以下"
    };
    for (size_t i=0;i<sizeof delimiters/sizeof *delimiters;++i) {
        size_t len=strlen(delimiters[i]);
        if (len<=end-offset && !memcmp(text+offset,delimiters[i],len)) return true;
    }
    return false;
}

bool md_meaning_measure_unit_character(unsigned char c)
{
    return c>=0x80u || (c>='A' && c<='Z') || (c>='a' && c<='z') ||
           (c>='0' && c<='9') || c=='-';
}

static size_t meaning_quantity_unit_end(MdKnowledge *knowledge, const char *text,
                                        size_t begin, size_t end, char unit[64])
{
    size_t scan=begin,best_end=0;
    char best[64]={0};
    bool separated=false;
    while (scan<end && scan-begin<64u) {
        unsigned char c=(unsigned char)text[scan];
        if (c==' ' || c=='\t') {
            if (scan==begin || separated) break;
            separated=true;
            ++scan;
            continue;
        }
        if (!md_meaning_measure_unit_character(c) && !md_meaning_metric_operator(text+scan,end-scan)) break;
        separated=false;
        ++scan;
        char candidate[64];
        if (md_knowledge_unit(knowledge,text+begin,scan-begin,candidate) &&
            md_meaning_source_quantity_end(knowledge,text,scan,end)) {
            best_end=scan;
            memcpy(best,candidate,strlen(candidate)+1u);
        }
    }
    if (!best_end) return 0;
    memcpy(unit,best,strlen(best)+1u);
    return best_end;
}

static size_t meaning_quantity_raw_unit_end(MdKnowledge *knowledge, const char *text,
                                             size_t begin, size_t end, char label[64])
{
    if (begin>=end || !md_meaning_measure_unit_character((unsigned char)text[begin])) return 0;
    size_t at=begin,best_end=0;
    while (at<end && at-begin<64u) {
        size_t next=at+1u;
        while (next<end && ((unsigned char)text[next]&0xc0u)==0x80u) ++next;
        if (md_meaning_source_quantity_end(knowledge,text,next,end)) { best_end=next; break; }
        at=next;
    }
    if (!best_end || best_end-begin>=64u) return 0;
    memcpy(label,text+begin,best_end-begin);
    label[best_end-begin]='\0';
    return best_end;
}

static void meaning_quantity_slot(const MdLanguageMeaning *meaning, size_t begin, size_t end,
                                  unsigned *role, unsigned *nominal)
{
    size_t best=SIZE_MAX;
    bool tied=false;
    *role=UINT_MAX;
    *nominal=UINT_MAX;
    for (size_t i=0;i<meaning->anchor_count;++i) {
        const MdLanguageMeaningAnchor *anchor=&meaning->anchors[i];
        size_t distance=end<=anchor->begin ? anchor->begin-end :
                         begin>=anchor->end ? begin-anchor->end : 0u;
        if (distance<best) {
            best=distance;
            tied=false;
            *role=anchor->role;
            *nominal=anchor->nominal;
        } else if (distance==best && (anchor->role!=*role || anchor->nominal!=*nominal)) tied=true;
    }
    if (tied) { *role=UINT_MAX; *nominal=UINT_MAX; }
}

bool md_meaning_collect_quantities(MdKnowledge *knowledge, const char *text, size_t bytes,
                                  MdLanguageMeaning *meaning)
{
    if (!text || !meaning) return false;
    meaning->quantity_count=0;
    meaning->quantities_complete=true;
    for (size_t at=0;at<bytes;) {
        size_t number_bytes=0;
        char amount[192];
        if (!md_surface_number_prefix(text+at,bytes-at,&number_bytes,amount)) { ++at; continue; }
        if (!md_meaning_source_quantity_start(text,0,at)) { at+=number_bytes; continue; }
        size_t number_end=at+number_bytes;
        if ((number_end<bytes && text[number_end]=='-' && number_end+1u<bytes &&
             text[number_end+1u]>='0' && text[number_end+1u]<='9') ||
            (memchr(amount,'/',strlen(amount)) && number_end<bytes && text[number_end]=='/')) return false;
        char exact[256];
        if (!md_math_amount_from_text(amount,strlen(amount),exact)) return false;

        MdLanguageMeaningQuantity quantity={0};
        memcpy(quantity.amount,amount,strlen(amount)+1u);
        quantity.source_begin=at;
        size_t unit_begin=number_end;
        while (unit_begin<bytes && (text[unit_begin]==' ' || text[unit_begin]=='\t')) ++unit_begin;
        char unit[64]={0};
        size_t unit_end=unit_begin<bytes ?
            meaning_quantity_unit_end(knowledge,text,unit_begin,bytes,unit) : 0u;
        size_t value_end=number_end;
        if (unit_end) {
            quantity.has_unit=true;
            quantity.unit_known=true;
            memcpy(quantity.unit,unit,strlen(unit)+1u);
            size_t label_bytes=unit_end-unit_begin;
            if (label_bytes<sizeof quantity.unit_text) {
                memcpy(quantity.unit_text,text+unit_begin,label_bytes);
                quantity.unit_text[label_bytes]='\0';
            }
            value_end=unit_end;
        } else if (unit_begin<bytes) {
            char label[64]={0};
            size_t raw_end=meaning_quantity_raw_unit_end(knowledge,text,unit_begin,bytes,label);
            if (raw_end) {
                quantity.has_unit=true;
                memcpy(quantity.unit_text,label,strlen(label)+1u);
                value_end=raw_end;
            }
        }

        quantity.source_end=value_end;
        meaning_quantity_slot(meaning,at,value_end,&quantity.role,&quantity.nominal);
        for (size_t i=0;i<meaning->quantity_count;++i)
            if (meaning->quantities[i].role==quantity.role &&
                meaning->quantities[i].nominal==quantity.nominal) ++quantity.ordinal;
        if (meaning->quantity_count==MD_LANGUAGE_MEANING_QUANTITIES) return false;
        meaning->quantities[meaning->quantity_count++]=quantity;
        at=value_end>at ? value_end : number_end;
    }
    return true;
}
