#ifndef _WIN32
#define _POSIX_C_SOURCE 200809L
#endif

#include "knowledge.h"
#include "../internal.h"
#include "condition.h"

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#else
#include <unistd.h>
#ifdef __APPLE__
#include <mach-o/dyld.h>
#endif
#endif

#define KEY_SIZE 64
#define ROW_LIMIT 8192
#define DATA_LIMIT (64L * 1024L * 1024L)
#define MATCH_LIMIT 16
#define INDEX_FIELDS_SIZE (3 * KEY_SIZE + 20)
#define INDEX_ENTRY_SIZE (INDEX_FIELDS_SIZE + 8)
#define CONDITION_CONCEPT "knowledge.condition"
#define CONDITION_RELATION "condition"
#define ALIAS_TEXT_LIMIT 200
#define ALIAS_LINE_LIMIT 384
#define ALIAS_FILE_LIMIT (64L * 1024L)
#define ALIAS_ROWS_LIMIT 512
#define ALIAS_ROLES_LIMIT 16

struct MdKnowledge {
    FILE *data;
    FILE *index;
    FILE *aliases;
    FILE *quantities;
    size_t count;
    size_t evidence_count;
    size_t data_size;
    char generation[KEY_SIZE];
};

static bool executable_path(char *out,size_t capacity,const char *program)
{
    if (!out || capacity < 2u) return false;
#ifdef _WIN32
    (void)program;
    wchar_t wide[MD_KNOWLEDGE_PATH_LIMIT];
    DWORD units=GetModuleFileNameW(NULL,wide,(DWORD)(sizeof wide/sizeof wide[0]));
    if (!units || units>=sizeof wide/sizeof wide[0]) return false;
    wide[units]=L'\0';
    int bytes=WideCharToMultiByte(CP_UTF8,WC_ERR_INVALID_CHARS,wide,-1,
                                  out,(int)capacity,NULL,NULL);
    return bytes>0 && (size_t)bytes<=capacity;
#else
    if (program && *program && realpath(program,out)) return strlen(out)<capacity;
#if defined(__linux__)
    ssize_t length=readlink("/proc/self/exe",out,capacity-1u);
    if (length>0 && (size_t)length<capacity) {
        out[length]='\0';
        return true;
    }
#elif defined(__APPLE__)
    uint32_t length=(uint32_t)capacity;
    if (_NSGetExecutablePath(out,&length)==0) {
        char resolved[MD_KNOWLEDGE_PATH_LIMIT];
        if (realpath(out,resolved)) {
            size_t size=strlen(resolved);
            if (size<capacity) { memcpy(out,resolved,size+1u); return true; }
        }
    }
#endif
    return false;
#endif
}

bool md_knowledge_default_directory(char *out,size_t capacity,const char *program)
{
    if (!out || capacity<32u) return false;
    char executable[MD_KNOWLEDGE_PATH_LIMIT];
    if (!executable_path(executable,sizeof executable,program)) return false;
    char *separator=strrchr(executable,'/');
#ifdef _WIN32
    char *windows_separator=strrchr(executable,'\\');
    if (windows_separator && (!separator || windows_separator>separator))
        separator=windows_separator;
#endif
    if (!separator) return false;
    if (separator==executable) separator[1]='\0';
    else *separator='\0';
    int length=snprintf(out,capacity,"%s/../data/knowledge",executable);
    return length>=0 && (size_t)length<capacity;
}

typedef struct IndexRow {
    char concept[KEY_SIZE];
    char relation[KEY_SIZE];
    char id[KEY_SIZE];
    size_t offset;
    size_t length;
    uint64_t checksum;
} IndexRow;

static bool alnum_ascii(char ch)
{
    return (ch >= 'a' && ch <= 'z') || (ch >= 'A' && ch <= 'Z') ||
           (ch >= '0' && ch <= '9');
}

static bool key_valid(const char *str)
{
    if (str == NULL || !alnum_ascii(str[0])) return false;
    for (size_t i = 1; i < KEY_SIZE; ++i) {
        char ch = str[i];
        if (ch == '\0') return true;
        if (!alnum_ascii(ch) && ch != '-' && ch != '.' && ch != '_') return false;
    }
    return false;
}

static const char *field_text(const MdJson *json, int owner, const char *key)
{
    int index = md_json_get(json, owner, key);
    if (index < 0) return NULL;
    const MdJsonNode *value = &json->nodes[index];
    if (value->kind != MD_JSON_STRING ||
        memchr(value->text, '\0', value->text_len) != NULL) return NULL;
    return value->text;
}

static int field_object(const MdJson *json, int owner, const char *key)
{
    int index = md_json_get(json, owner, key);
    return index >= 0 && json->nodes[index].kind == MD_JSON_OBJECT ? index : -1;
}

static bool field_is(const MdJson *json, int owner, const char *key,
                     const char *test)
{
    const char *value = field_text(json, owner, key);
    return value != NULL && strcmp(value, test) == 0;
}

static bool field_size(const MdJson *json, int owner, const char *key,
                       size_t max, size_t *out)
{
    int index = md_json_get(json, owner, key);
    if (index < 0 || json->nodes[index].kind != MD_JSON_NUMBER) return false;
    const char *text = json->nodes[index].text;
    size_t value = 0;
    for (; *text != '\0'; ++text) {
        if (*text < '0' || *text > '9') return false;
        size_t digit = (size_t)(*text - '0');
        if (value > max / 10 || (value == max / 10 && digit > max % 10)) return false;
        value = 10 * value + digit;
    }
    *out = value;
    return true;
}

static bool hash_text(const char *text)
{
    if (text == NULL || strlen(text) != 64) return false;
    for (size_t i = 0; i < 64; ++i) {
        char ch = text[i];
        if ((ch < '0' || ch > '9') && (ch < 'a' || ch > 'f')) return false;
    }
    return true;
}

static FILE *open_pack_file(const char *directory, const char *leaf)
{
    size_t size = strlen(directory), leaf_size = strlen(leaf);
    if (size == 0 || size > 32759 - leaf_size) return NULL;
    char *path = malloc(size + leaf_size + 2);
    if (path == NULL) return NULL;
    memcpy(path, directory, size);
    path[size++] = '/';
    memcpy(path + size, leaf, leaf_size + 1);
    FILE *file = NULL;
#ifdef _WIN32
    int chars = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, path, -1, NULL, 0);
    if (chars > 0) {
        wchar_t *wide = malloc((size_t)chars * sizeof *wide);
        if (wide != NULL) {
            if (MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, path, -1, wide, chars) != 0) {
                (void)_wfopen_s(&file, wide, L"rb");
            }
            free(wide);
        }
    }
#else
    file = fopen(path, "rb");
#endif
    free(path);
    return file;
}

static bool exact_size(FILE *file, size_t size)
{
    if (fseek(file, 0, SEEK_END) != 0) return false;
    long end = ftell(file);
    return end >= 0 && (size_t)end == size;
}

static bool load_manifest(MdKnowledge *knowledge, const char *directory)
{
    FILE *file = open_pack_file(directory, "manifest.json");
    if (file == NULL) return false;
    char bytes[1024];
    size_t size = fread(bytes, 1, sizeof bytes, file);
    bool complete = size > 0 && size < sizeof bytes && feof(file) && !ferror(file);
    (void)fclose(file);
    if (!complete) return false;
    MdJson json;
    size_t version;
    if (!md_json_parse(&json, bytes, size) ||
        !field_is(&json, 0, "形式", "minidora-knowledge-v1") ||
        !field_size(&json, 0, "版", 1, &version) || version != 1 ||
        !field_is(&json, 0, "本文", "base.jsonl") ||
        !field_is(&json, 0, "索引", "base.idx") ||
        !field_size(&json, 0, "記録数", ROW_LIMIT, &knowledge->count) ||
        !field_size(&json, 0, "根拠数", knowledge->count, &knowledge->evidence_count) ||
        !field_size(&json, 0, "本文バイト", DATA_LIMIT, &knowledge->data_size) ||
        !hash_text(field_text(&json, 0, "本文SHA256")) ||
        !hash_text(field_text(&json, 0, "索引SHA256"))) return false;
    const char *generation = field_text(&json, 0, "知識世代");
    if (!key_valid(generation) || knowledge->evidence_count == 0 ||
        knowledge->data_size == 0) {
        return false;
    }
    memcpy(knowledge->generation, generation, strlen(generation) + 1);
    return true;
}

MdKnowledge *md_knowledge_open(const char *utf8_pack_dir)
{
    if (utf8_pack_dir == NULL) return NULL;
    MdKnowledge *knowledge = calloc(1, sizeof *knowledge);
    if (knowledge == NULL) return NULL;
    if (!load_manifest(knowledge, utf8_pack_dir)) {
        md_knowledge_close(knowledge);
        return NULL;
    }
    knowledge->data = open_pack_file(utf8_pack_dir, "base.jsonl");
    knowledge->index = open_pack_file(utf8_pack_dir, "base.idx");
    if (knowledge->data == NULL || knowledge->index == NULL ||
        setvbuf(knowledge->data, NULL, _IONBF, 0) != 0 ||
        !exact_size(knowledge->data, knowledge->data_size) ||
        !exact_size(knowledge->index,
                    (knowledge->count + knowledge->evidence_count) * INDEX_ENTRY_SIZE)) {
        md_knowledge_close(knowledge);
        return NULL;
    }
    knowledge->aliases = open_pack_file(utf8_pack_dir, "aliases.tsv");
    knowledge->quantities = open_pack_file(utf8_pack_dir, "quantities.tsv");
    return knowledge;
}

MdKnowledge *md_knowledge_open_default(void)
{
    char directory[MD_KNOWLEDGE_PATH_LIMIT];
    if (!md_knowledge_default_directory(directory,sizeof directory,NULL)) return NULL;
    return md_knowledge_open(directory);
}

void md_knowledge_close(MdKnowledge *knowledge)
{
    if (knowledge == NULL) return;
    if (knowledge->data != NULL) (void)fclose(knowledge->data);
    if (knowledge->index != NULL) (void)fclose(knowledge->index);
    if (knowledge->aliases != NULL) (void)fclose(knowledge->aliases);
    if (knowledge->quantities != NULL) (void)fclose(knowledge->quantities);
    free(knowledge);
}

const char *md_knowledge_generation(const MdKnowledge *knowledge)
{
    return knowledge != NULL ? knowledge->generation : NULL;
}

static uint64_t little_endian(const unsigned char *bytes, size_t size)
{
    uint64_t value = 0;
    while (size > 0) {
        --size;
        value = (value << 8) | bytes[size];
    }
    return value;
}

static MdKnowledgeStatus read_index(MdKnowledge *knowledge, size_t index, IndexRow *row)
{
    unsigned char bytes[INDEX_ENTRY_SIZE];
    if (fseek(knowledge->index, (long)(index * INDEX_ENTRY_SIZE), SEEK_SET) != 0 ||
        fread(bytes, 1, sizeof bytes, knowledge->index) != sizeof bytes) {
        return MD_KNOW_IO;
    }
    memcpy(row->concept, bytes, KEY_SIZE);
    memcpy(row->relation, bytes + KEY_SIZE, KEY_SIZE);
    memcpy(row->id, bytes + 2 * KEY_SIZE, KEY_SIZE);
    uint64_t offset = little_endian(bytes + 3 * KEY_SIZE, 8);
    uint64_t length = little_endian(bytes + 3 * KEY_SIZE + 8, 4);
    row->checksum = little_endian(bytes + 3 * KEY_SIZE + 12, 8);
    if (md_checksum64_update(MD_CHECKSUM64_INITIAL, (const char *)bytes, INDEX_FIELDS_SIZE) !=
        little_endian(bytes + INDEX_FIELDS_SIZE, 8) ||
        !key_valid(row->concept) || !key_valid(row->relation) || !key_valid(row->id) ||
        (index < knowledge->evidence_count && strcmp(row->concept, CONDITION_CONCEPT) == 0) ||
        offset >= knowledge->data_size || length == 0 || length > MD_JSON_LIMIT ||
        length >= knowledge->data_size - offset) return MD_KNOW_INVALID;
    row->offset = (size_t)offset;
    row->length = (size_t)length;
    return MD_KNOW_OK;
}

static bool valid_date(const char *date)
{
    if (date == NULL || strlen(date) != 10 || date[4] != '-' || date[7] != '-') return false;
    for (size_t i = 0; i < 10; ++i) {
        if (i != 4 && i != 7 && (date[i] < '0' || date[i] > '9')) return false;
    }
    const int year = 1000 * (date[0] - '0') + 100 * (date[1] - '0') +
                     10 * (date[2] - '0') + (date[3] - '0');
    const int month = 10 * (date[5] - '0') + (date[6] - '0');
    const int day = 10 * (date[8] - '0') + (date[9] - '0');
    if (month < 1 || month > 12 || day < 1) return false;
    const int days[] = {31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
    bool leap = month == 2 && year % 4 == 0 && (year % 100 != 0 || year % 400 == 0);
    return day <= days[month - 1] + (leap ? 1 : 0);
}

static bool optional_date(const MdJson *json, int body, const char *key, const char **out)
{
    if (md_json_get(json, body, key) < 0) {
        *out = NULL;
        return true;
    }
    *out = field_text(json, body, key);
    return valid_date(*out);
}

static bool conditions_valid(const MdJson *json, int body)
{
    int conditions = md_json_get(json, body, "適用条件");
    if (conditions < 0 || json->nodes[conditions].kind != MD_JSON_ARRAY) return false;
    for (int at = json->nodes[conditions].child; at >= 0; at = json->nodes[at].next) {
        const MdJsonNode *condition = &json->nodes[at];
        if (condition->kind != MD_JSON_STRING ||
            memchr(condition->text, '\0', condition->text_len) != NULL ||
            !key_valid(condition->text)) return false;
    }
    return true;
}

static bool not_empty(const char *str)
{
    return str != NULL && *str != '\0';
}

static bool digits(const char *str)
{
    if (str == NULL) return false;
    if (str[0] == '-') ++str;
    if (str[0] == '\0') return false;
    for (; *str != '\0'; ++str) if (*str < '0' || *str > '9') return false;
    return true;
}

static bool justified_value(const MdJson *json, int value)
{
    if (field_is(json, value, "種別", "整数")) {
        return digits(field_text(json, value, "値"));
    }
    if (field_is(json, value, "種別", "概念")) {
        return key_valid(field_text(json, value, "識別"));
    }
    if (field_is(json, value, "種別", "定義")) {
        return not_empty(field_text(json, value, "値"));
    }
    if (!field_is(json, value, "種別", "数量") ||
        !key_valid(field_text(json, value, "単位ID"))) return false;
    int number = field_object(json, value, "値");
    if (number < 0) return false;
    if (field_is(json, number, "種別", "整数")) {
        return digits(field_text(json, number, "値"));
    }
    const char *denominator = field_text(json, number, "分母");
    return field_is(json, number, "種別", "有理数") &&
        digits(field_text(json, number, "分子")) && digits(denominator) &&
        denominator[0] >= '1' && denominator[0] <= '9';
}

static MdKnowledgeStatus classify(MdKnowledge *knowledge, const IndexRow *row,
                                  const char *bytes, const char *as_of, const char *domain)
{
    MdJson json;
    size_t version;
    if (!md_json_parse(&json, bytes, row->length) ||
        !field_size(&json, 0, "版", 1, &version) || version != 1 ||
        !field_is(&json, 0, "識別", row->id)) {
        return MD_KNOW_INVALID;
    }
    int body = field_object(&json, 0, "本体");
    int scope = field_object(&json, 0, "範囲");
    int source = field_object(&json, body, "出所");
    const char *url = field_text(&json, source, "URL");
    if (!field_is(&json, scope, "種別", "共有") ||
        !field_is(&json, body, "知識世代", knowledge->generation) ||
        !not_empty(field_text(&json, source, "名称")) ||
        !not_empty(field_text(&json, source, "箇所")) ||
        url == NULL || strncmp(url, "https://", 8) != 0 || url[8] == '\0') {
        return MD_KNOW_INVALID;
    }
    if (strcmp(row->concept, CONDITION_CONCEPT) == 0) {
        return field_is(&json, 0, "種別", "条件") &&
            strcmp(row->relation, CONDITION_RELATION) == 0 &&
            field_object(&json, body, "式") >= 0 ? MD_KNOW_OK : MD_KNOW_INVALID;
    }
    if (!field_is(&json, 0, "種別", "根拠") ||
        !field_is(&json, body, "情報源区分", "共有基盤") ||
        (!field_is(&json, body, "認識種別", "資料記載") &&
         !field_is(&json, body, "認識種別", "導出")) ||
        !field_is(&json, body, "概念ID", row->concept) ||
        !field_is(&json, body, "関係ID", row->relation) ||
        !conditions_valid(&json, body) ||
        !justified_value(&json, field_object(&json, body, "値"))) return MD_KNOW_INVALID;

    const char *row_domain = field_text(&json, body, "適用域");
    const char *start;
    const char *end;
    if (!key_valid(row_domain) ||
        !optional_date(&json, body, "有効開始", &start) ||
        !optional_date(&json, body, "有効終了", &end) ||
        (start != NULL && end != NULL && strcmp(start, end) >= 0)) return MD_KNOW_INVALID;
    if ((strcmp(row_domain, "general") != 0 && strcmp(row_domain, domain) != 0) ||
        (as_of == NULL && (start != NULL || end != NULL))) return MD_KNOW_OUT_OF_SCOPE;
    if (start != NULL && strcmp(as_of, start) < 0) return MD_KNOW_OUT_OF_SCOPE;
    if (end != NULL && strcmp(as_of, end) >= 0) return MD_KNOW_EXPIRED;
    return MD_KNOW_OK;
}

static MdKnowledgeStatus visit_row(MdKnowledge *knowledge, const IndexRow *row,
                                   const char *as_of, const char *domain,
                                   MdKnowledgeVisit visit, void *context)
{
    char bytes[MD_JSON_LIMIT + 1];
    if (fseek(knowledge->data, (long)row->offset, SEEK_SET) != 0 ||
        fread(bytes, 1, row->length + 1, knowledge->data) != row->length + 1) {
        return MD_KNOW_IO;
    }
    if (bytes[row->length] != '\n' || md_checksum64_update(MD_CHECKSUM64_INITIAL, bytes, row->length) != row->checksum ||
        memchr(bytes, '\n', row->length) != NULL || memchr(bytes, '\r', row->length) != NULL ||
        memchr(bytes, '\0', row->length) != NULL) return MD_KNOW_INVALID;
    bytes[row->length] = '\0';
    MdKnowledgeStatus applicability = classify(knowledge, row, bytes, as_of, domain);
    if (applicability == MD_KNOW_INVALID) return applicability;
    if (!visit(context, bytes, row->offset, row->length, applicability)) return MD_KNOW_LIMIT;
    return applicability;
}

static int compare(const IndexRow *row, const char *concept, const char *relation,
                   const char *id)
{
    if (id != NULL) return strcmp(row->id, id);
    int cmp = strcmp(row->concept, concept);
    return cmp == 0 ? strcmp(row->relation, relation) : cmp;
}

static MdKnowledgeStatus merge_applicability(MdKnowledgeStatus current,
                                              MdKnowledgeStatus candidate)
{
    if (current == MD_KNOW_OK || candidate == MD_KNOW_OK) return MD_KNOW_OK;
    if (current == MD_KNOW_EXPIRED || candidate == MD_KNOW_EXPIRED) return MD_KNOW_EXPIRED;
    if (current == MD_KNOW_OUT_OF_SCOPE || candidate == MD_KNOW_OUT_OF_SCOPE)
        return MD_KNOW_OUT_OF_SCOPE;
    return MD_KNOW_UNKNOWN;
}

static MdKnowledgeStatus lower_bound(MdKnowledge *knowledge, size_t *left, size_t right,
                                     const char *concept, const char *relation, const char *id)
{
    IndexRow row;
    while (*left < right) {
        size_t middle = *left + (right - *left) / 2;
        MdKnowledgeStatus read = read_index(knowledge, middle, &row);
        if (read != MD_KNOW_OK) return read;
        if (compare(&row, concept, relation, id) < 0) *left = middle + 1;
        else right = middle;
    }
    return MD_KNOW_OK;
}

static MdKnowledgeStatus indexed_topic(MdKnowledge *knowledge, const char *concept,
                                       const char *relation)
{
    size_t index = 0;
    MdKnowledgeStatus status = lower_bound(knowledge, &index, knowledge->evidence_count,
                                            concept, relation ? relation : "", NULL);
    if (status != MD_KNOW_OK) return status;
    if (index == knowledge->evidence_count) return MD_KNOW_UNKNOWN;
    IndexRow row;
    status = read_index(knowledge, index, &row);
    if (status != MD_KNOW_OK) return status;
    return !strcmp(row.concept, concept) && (!relation || !strcmp(row.relation, relation)) ?
           MD_KNOW_OK : MD_KNOW_UNKNOWN;
}

static bool topic_key(const char *s, size_t n, char out[ALIAS_TEXT_LIMIT + 1])
{
    if (!s || !n || n > ALIAS_TEXT_LIMIT || !md_utf8_valid(s,n)) return false;
    size_t used = 0;
    bool separate = false;
    for (size_t i = 0; i < n; ++i) {
        unsigned char ch = (unsigned char)s[i];
        bool wide_space = ch == 0xe3u && n-i >= 3 &&
                          (unsigned char)s[i+1] == 0x80u && (unsigned char)s[i+2] == 0x80u;
        if (ch == ' ' || ch == '\t' || wide_space) {
            separate = used != 0;
            if (wide_space) i += 2;
            continue;
        }
        if (ch < 0x20u || ch == 0x7fu) return false;
        if (separate) out[used++] = ' ';
        separate = false;
        if (ch >= 'A' && ch <= 'Z') ch = (unsigned char)(ch + ('a'-'A'));
        out[used++] = (char)ch;
    }
    out[used] = '\0';
    return used != 0;
}

static const char *bare_topic(const char *topic)
{
    static const char *const articles[] = {"a ","an ","the "};
    for (size_t i = 0; i < sizeof articles / sizeof *articles; ++i) {
        size_t n = strlen(articles[i]);
        if (!strncmp(topic,articles[i],n)) return topic+n;
    }
    return topic;
}

static bool topic_matches_alias(const char *topic,const char *label)
{
    if (!strcmp(topic,label) || !strcmp(bare_topic(topic),label)) return true;
    const char *bare=bare_topic(topic),*last=strrchr(bare,' ');
    last=last ? last+1u : bare;
    size_t prefix=(size_t)(last-bare),word=strlen(last),stem=word;
    if (word>=3u && !strcmp(last+word-3u,"ies")) stem=word-3u+1u;
    else if ((word>=4u && (!strcmp(last+word-4u,"ches") || !strcmp(last+word-4u,"shes"))) ||
             (word>=3u && (!strcmp(last+word-3u,"xes") || !strcmp(last+word-3u,"zes"))) ||
             (word>=4u && !strcmp(last+word-4u,"sses"))) stem=word-2u;
    else if (word>3u && last[word-1u]=='s' && last[word-2u]!='s') stem=word-1u;
    if (stem==word || prefix+stem>=ALIAS_TEXT_LIMIT+1u) return false;
    char singular[ALIAS_TEXT_LIMIT+1u];
    memcpy(singular,bare,prefix);
    memcpy(singular+prefix,last,stem);
    singular[prefix+stem]='\0';
    return !strcmp(singular,label);
}

static const char *legacy_topic_role(const char *purpose)
{
    if (!purpose) return NULL;
    if (!strcmp(purpose,"定義") || !strcmp(purpose,"説明")) return "definition";
    if (!strcmp(purpose,"仕組み")) return "prior-process";
    if (!strcmp(purpose,"理由")) return "contributing-cause";
    return NULL;
}

typedef struct {
    char alias[KEY_SIZE];
    char roles[ALIAS_ROLES_LIMIT][KEY_SIZE];
    size_t count;
} TopicChoices;

static bool complete_alias_line(char *line)
{
    size_t length = strlen(line);
    if (!length || line[length-1] != '\n') return false;
    line[length-1] = '\0';
    return !strchr(line,'\r');
}

static bool alias_header(FILE *file, const char *format, const char *expected_generation, long *length)
{
    if (fseek(file,0,SEEK_END) != 0) return false;
    *length = ftell(file);
    if (*length <= 0 || *length > ALIAS_FILE_LIMIT || fseek(file,0,SEEK_SET) != 0) return false;
    char line[ALIAS_LINE_LIMIT];
    if (!fgets(line,sizeof line,file) || !complete_alias_line(line)) return false;
    char *generation = strchr(line,'\t');
    if (!generation) return false;
    *generation++ = '\0';
    return !strcmp(line,format) && !strcmp(generation,expected_generation);
}

static bool match_topic_alias(const char *topic, const char *label, const char *id, char resolved[KEY_SIZE])
{
    char normalized[ALIAS_TEXT_LIMIT + 1];
    if (!topic_key(label,strlen(label),normalized) || strcmp(normalized,label)) return false;
    if (topic_matches_alias(topic,label)) {
        if (resolved[0] && strcmp(resolved,id)) return false;
        memcpy(resolved,id,strlen(id)+1);
    }
    return true;
}

static bool read_topic_choices(MdKnowledge *knowledge, const char *topic,
                               const char *purpose, TopicChoices *out)
{
    FILE *file = knowledge->aliases;
    long length;
    if (!alias_header(file,"minidora-topic-alias-v1",knowledge->generation,&length)) return false;
    char line[ALIAS_LINE_LIMIT];
    size_t rows = 0;
    while (fgets(line,sizeof line,file)) {
        if (++rows > ALIAS_ROWS_LIMIT || !complete_alias_line(line)) return false;
        char *label = strchr(line,'\t');
        if (!label) return false;
        *label++ = '\0';
        char *id = strchr(label,'\t');
        if (!id) return false;
        *id++ = '\0';
        if (!key_valid(id)) return false;
        if (!strcmp(line,"alias")) {
            if (!match_topic_alias(topic,label,id,out->alias)) return false;
        } else if (!strcmp(line,"role")) {
            if (!legacy_topic_role(label)) return false;
            if (!purpose || strcmp(purpose,label)) continue;
            if (out->count == ALIAS_ROLES_LIMIT) return false;
            for (size_t i = 0; i < out->count; ++i)
                if (!strcmp(out->roles[i],id)) return false;
            memcpy(out->roles[out->count++],id,strlen(id)+1);
        } else return false;
    }
    return feof(file) && !ferror(file) && ftell(file) == length && (!purpose || out->count != 0);
}

static bool exact_topic(MdKnowledge *knowledge, const char *topic, size_t length,
                        const char *normalized, const char *alias, char concept[KEY_SIZE])
{
    const char *direct = bare_topic(normalized);
    char exact[KEY_SIZE] = {0};
    if (length < sizeof exact) {
        memcpy(exact,topic,length);
        if (key_valid(exact)) direct = exact;
    }
    const char *selected = alias;
    if (key_valid(direct)) {
        MdKnowledgeStatus exists = indexed_topic(knowledge,direct,NULL);
        if (exists == MD_KNOW_OK) {
            if (*selected && strcmp(selected,direct)) return false;
            selected = direct;
        } else if (exists != MD_KNOW_UNKNOWN) return false;
    }
    if (!*selected) return false;
    memcpy(concept,selected,strlen(selected)+1);
    return true;
}

bool md_knowledge_concept_alias(MdKnowledge *knowledge, const char *concept, bool english,
                                char *out, size_t capacity)
{
    if (!knowledge || !key_valid(concept) || !out || capacity<2u) return false;
    out[0]='\0';
    long length;
    if (!alias_header(knowledge->aliases,"minidora-topic-alias-v1",knowledge->generation,&length))
        return false;
    char best[ALIAS_TEXT_LIMIT+1]={0};
    char line[ALIAS_LINE_LIMIT];
    size_t rows=0;
    while (fgets(line,sizeof line,knowledge->aliases)) {
        if (++rows>ALIAS_ROWS_LIMIT || !complete_alias_line(line)) return false;
        char *label=strchr(line,'\t');
        if (!label) return false;
        *label++='\0';
        char *id=strchr(label,'\t');
        if (!id) return false;
        *id++='\0';
        if (!key_valid(id)) return false;
        if (!strcmp(line,"role")) {
            if (!legacy_topic_role(label)) return false;
            continue;
        }
        if (strcmp(line,"alias")) return false;
        char normalized[ALIAS_TEXT_LIMIT+1];
        if (!topic_key(label,strlen(label),normalized) || strcmp(normalized,label)) return false;
        if (strcmp(id,concept)) continue;
        bool non_ascii=false;
        for (const unsigned char *p=(const unsigned char *)label;*p;++p)
            if (*p>=0x80u) { non_ascii=true; break; }
        if (english==non_ascii) continue;
        size_t label_size=strlen(label), best_size=strlen(best);
        if (label_size>best_size || (label_size==best_size && strcmp(label,best)<0))
            memcpy(best,label,label_size+1u);
    }
    if (!feof(knowledge->aliases) || ferror(knowledge->aliases) ||
        ftell(knowledge->aliases)!=length || !*best || strlen(best)>=capacity) return false;
    memcpy(out,best,strlen(best)+1u);
    return true;
}

/* Spellings missing from the topic pack's ordinary definition aliases.
 * They only identify a unit; an applicable ratio still has to be proved. */
typedef struct { const char *id, *symbol, *alternate, *ja, *en, *plural; } UnitName;
static const UnitName unit_names[] = {
    {"unit.metre","m",NULL,"メートル","metre","metres"},
    {"unit.kilometre","km",NULL,NULL,NULL,NULL},
    {"unit.centimetre","cm",NULL,NULL,NULL,NULL},
    {"unit.millimetre","mm",NULL,NULL,NULL,NULL},
    {"unit.gram","g",NULL,"グラム","gram","grams"},
    {"unit.kilogram","kg",NULL,"キログラム","kilogram","kilograms"},
    {"unit.tonne","t",NULL,NULL,NULL,NULL},
    {"unit.milligram","mg",NULL,NULL,NULL,NULL},
    {"unit.second","s",NULL,NULL,NULL,NULL},
    {"unit.minute","min",NULL,NULL,NULL,NULL},
    {"unit.hour","h",NULL,NULL,NULL,NULL},
    {"unit.day","d",NULL,NULL,NULL,NULL},
    {"unit.millisecond","ms",NULL,NULL,NULL,NULL},
    {"unit.litre","L","l",NULL,NULL,NULL},
    {"unit.millilitre","mL","ml",NULL,NULL,NULL},
    {"unit.hectare","ha",NULL,NULL,NULL,NULL},
    {"unit.square-metre","m²","m2","平方メートル","square metre","square metres"},
    {"unit.cubic-centimetre","cm³","cm3","立方センチメートル","cubic centimetre","cubic centimetres"},
};

const char *md_knowledge_unit_symbol(const char *id)
{
    for (size_t i = 0; i < sizeof unit_names/sizeof *unit_names; ++i)
        if (!strcmp(unit_names[i].id,id)) return unit_names[i].symbol;
    return id;
}

bool md_knowledge_unit(MdKnowledge *knowledge, const char *text, size_t length, char concept[64])
{
    char alias[ALIAS_TEXT_LIMIT+1];
    if (!knowledge || !concept || !topic_key(text,length,alias)) return false;
    for (size_t i = 0; i < sizeof unit_names/sizeof *unit_names; ++i) {
        const UnitName *name = &unit_names[i];
        const char *const symbols[] = {name->symbol,name->alternate};
        for (size_t k = 0; k < sizeof symbols/sizeof *symbols; ++k) {
            const char *symbol = symbols[k];
            if (symbol && strlen(symbol) == length && !memcmp(symbol,text,length)) {
                memcpy(concept,name->id,strlen(name->id)+1u);
                return true;
            }
        }
        const char *const labels[] = {name->ja,name->en,name->plural};
        for (size_t k = 0; k < sizeof labels/sizeof *labels; ++k)
            if (labels[k] && !strcmp(alias,labels[k])) {
                memcpy(concept,name->id,strlen(name->id)+1u);
                return true;
            }
    }
    if (!strcmp(alias,"meter") || !strcmp(alias,"meters")) {
        memcpy(concept,"unit.metre",sizeof "unit.metre");
        return true;
    }
    TopicChoices choices = {0};
    return (!knowledge->aliases || read_topic_choices(knowledge,alias,NULL,&choices)) &&
           exact_topic(knowledge,text,length,alias,choices.alias,concept) && !strncmp(concept,"unit.",5u);
}

bool md_knowledge_table_unit(MdKnowledge *knowledge,const char *text,size_t length,char out[64])
{
    /* Recognize the currency label for same-unit table arithmetic. */
    if ((length==3u && !memcmp(text,"JPY",3u)) ||
        (length==sizeof "円"-1u && !memcmp(text,"円",length))) {
        memcpy(out,"JPY",sizeof "JPY");
        return true;
    }
    return md_knowledge_unit(knowledge,text,length,out);
}

bool md_knowledge_topic(MdKnowledge *knowledge, const char *topic, size_t length,
                        const char *purpose, bool strict_mechanism,
                        char concept[64], char relation[64])
{
    if (!concept || !relation) return false;
    concept[0] = '\0';
    relation[0] = '\0';
    char normalized[ALIAS_TEXT_LIMIT + 1];
    const char *legacy_role = legacy_topic_role(purpose);
    if (!knowledge || !legacy_role || !topic_key(topic,length,normalized)) return false;
    TopicChoices choices = {0};
    if (knowledge->aliases) {
        if (!read_topic_choices(knowledge,normalized,purpose,&choices)) return false;
    } else {
        memcpy(choices.roles[0],legacy_role,strlen(legacy_role)+1);
        choices.count = 1;
    }

    char selected[KEY_SIZE];
    if (!exact_topic(knowledge,topic,length,normalized,choices.alias,selected)) return false;
    bool mechanism = strict_mechanism && !strcmp(purpose,"仕組み");
    for (size_t i = 0; i < choices.count; ++i) {
        const char *role = choices.roles[i];
        if (mechanism && strcmp(role,"contributing-cause") &&
            strcmp(role,"prior-process") && strcmp(role,"leap-rule")) continue;
        MdKnowledgeStatus status = indexed_topic(knowledge,selected,role);
        if (status == MD_KNOW_OK) {
            memcpy(concept,selected,strlen(selected)+1);
            memcpy(relation,role,strlen(role)+1);
            return true;
        }
        if (status != MD_KNOW_UNKNOWN) return false;
    }
    return false;
}

typedef struct {
    char relation[KEY_SIZE], unit[KEY_SIZE];
} QuantityRole;

static bool quantity_topic_key(const char *topic, size_t length, char out[ALIAS_TEXT_LIMIT+1])
{
    if (!topic || !length || length > ALIAS_TEXT_LIMIT) return false;
    char folded[ALIAS_TEXT_LIMIT];
    size_t size = 0;
    for (size_t i = 0; i < length; ++i) {
        const unsigned char *p = (const unsigned char *)topic+i;
        if (length-i >= 3 && p[0] == 0xefu && p[1] == 0xbcu && p[2] >= 0x90u && p[2] <= 0x99u) {
            folded[size++] = (char)('0' + (p[2]-0x90u));
            i += 2;
        } else folded[size++] = topic[i];
    }
    return topic_key(folded,size,out);
}

static bool read_quantity_roles(MdKnowledge *knowledge, const char *topic, const char *property,
                                char alias[KEY_SIZE], QuantityRole roles[ALIAS_ROLES_LIMIT], size_t *count)
{
    FILE *file = knowledge->quantities;
    long length;
    if (!alias_header(file,"minidora-quantity-alias-v1",knowledge->generation,&length)) return false;
    char line[ALIAS_LINE_LIMIT];
    size_t rows = 0;
    while (fgets(line,sizeof line,file)) {
        if (++rows > ALIAS_ROWS_LIMIT || !complete_alias_line(line)) return false;
        char *label = strchr(line,'\t');
        if (!label) return false;
        *label++ = '\0';
        char *id = strchr(label,'\t');
        if (!id) return false;
        *id++ = '\0';
        if (!strcmp(line,"alias")) {
            if (!key_valid(id) || !match_topic_alias(topic,label,id,alias)) return false;
        } else if (!strcmp(line,"count")) {
            char *unit = strchr(id,'\t');
            if (!unit) return false;
            *unit++ = '\0';
            char normalized[ALIAS_TEXT_LIMIT + 1];
            if (!topic_key(label,strlen(label),normalized) || strcmp(normalized,label) ||
                !key_valid(id) || (strcmp(unit,"-") && !key_valid(unit))) return false;
            if (strcmp(label,property)) continue;
            if (*count == ALIAS_ROLES_LIMIT) return false;
            for (size_t i = 0; i < *count; ++i)
                if (!strcmp(roles[i].relation,id)) return false;
            QuantityRole *role = &roles[(*count)++];
            memcpy(role->relation,id,strlen(id)+1);
            if (strcmp(unit,"-")) memcpy(role->unit,unit,strlen(unit)+1);
        } else return false;
    }
    return feof(file) && !ferror(file) && ftell(file) == length && *count != 0;
}

bool md_knowledge_quantity_topic(MdKnowledge *knowledge, const char *topic, size_t topic_length,
                                 const char *property, size_t property_length,
                                 char concept[64], char relation[64], char unit[64])
{
    if (!concept || !relation || !unit) return false;
    concept[0] = relation[0] = unit[0] = '\0';
    char normalized[ALIAS_TEXT_LIMIT+1], counted[ALIAS_TEXT_LIMIT+1];
    if (!knowledge || !knowledge->quantities || !quantity_topic_key(topic,topic_length,normalized) ||
        !topic_key(property,property_length,counted)) return false;

    TopicChoices choices = {0};
    QuantityRole roles[ALIAS_ROLES_LIMIT] = {0};
    size_t count = 0;
    if (knowledge->aliases && !read_topic_choices(knowledge,normalized,NULL,&choices)) return false;
    if (!read_quantity_roles(knowledge,normalized,counted,choices.alias,roles,&count)) return false;
    char selected[KEY_SIZE];
    if (!exact_topic(knowledge,topic,topic_length,normalized,choices.alias,selected)) return false;
    const QuantityRole *match = NULL;
    for (size_t i = 0; i < count; ++i) {
        MdKnowledgeStatus status = indexed_topic(knowledge,selected,roles[i].relation);
        if (status == MD_KNOW_OK) {
            if (match) return false;
            match = &roles[i];
        } else if (status != MD_KNOW_UNKNOWN) return false;
    }
    if (!match) return false;
    memcpy(concept,selected,strlen(selected)+1);
    memcpy(relation,match->relation,strlen(match->relation)+1);
    memcpy(unit,match->unit,strlen(match->unit)+1);
    return true;
}

bool md_knowledge_quantity_value(const char *value, const char *unit)
{
    MdJson j;
    if (!value || !unit || !md_json_parse(&j,value,strlen(value))) return false;
    int amount = 0;
    if (*unit) {
        if (!field_is(&j,0,"種別","数量") || !field_is(&j,0,"単位ID",unit)) return false;
        amount = field_object(&j,0,"値");
        if (amount < 0) return false;
    }
    int64_t integer;
    if (md_integer_term(&j,amount,&integer)) return integer >= 0;
    if (!*unit || !field_is(&j,amount,"種別","有理数")) return false;
    const char *numerator = field_text(&j,amount,"分子"), *denominator = field_text(&j,amount,"分母");
    return numerator && *numerator && denominator && *denominator && *denominator != '0' &&
           strspn(numerator,"0123456789") == strlen(numerator) &&
           strspn(denominator,"0123456789") == strlen(denominator);
}

static MdKnowledgeStatus lookup(MdKnowledge *knowledge, const char *concept,
                                const char *relation, const char *id,
                                const char *generation, const char *as_of, const char *domain,
                                MdKnowledgeVisit visit, void *context)
{
    if (knowledge == NULL) return MD_KNOW_IO;
    if (visit == NULL || (generation != NULL && !key_valid(generation)) ||
        (as_of != NULL && !valid_date(as_of)) ||
        (domain != NULL && !key_valid(domain))) return MD_KNOW_INVALID;
    if (generation != NULL && strcmp(knowledge->generation, generation) != 0) {
        return MD_KNOW_OUT_OF_SCOPE;
    }
    if (domain == NULL) domain = "general";
    size_t left = id == NULL ? 0 : knowledge->evidence_count;
    const size_t table_end = id == NULL ? knowledge->evidence_count :
                             knowledge->evidence_count + knowledge->count;
    MdKnowledgeStatus start = lower_bound(knowledge,&left,table_end,concept,relation,id);
    if (start != MD_KNOW_OK) return start;
    IndexRow row;
    size_t matches = 0;
    MdKnowledgeStatus result = MD_KNOW_UNKNOWN;
    for (size_t at = left; at < table_end; ++at) {
        MdKnowledgeStatus read = read_index(knowledge, at, &row);
        if (read != MD_KNOW_OK) return read;
        if (compare(&row, concept, relation, id) != 0) break;
        if (matches == MATCH_LIMIT || (id != NULL && matches > 0)) return MD_KNOW_LIMIT;
        ++matches;
        MdKnowledgeStatus status = visit_row(knowledge, &row, as_of, domain, visit, context);
        if (status != MD_KNOW_OK && status != MD_KNOW_EXPIRED &&
            status != MD_KNOW_OUT_OF_SCOPE) return status;
        result = merge_applicability(result,status);
    }
    return result;
}

typedef struct {
    const char *concept;
    MdKnowledgeVisit visit;
    void *context;
    bool matched;
} InverseVisit;

static bool visit_inverse_row(void *opaque, const char *bytes, size_t offset, size_t length,
                              MdKnowledgeStatus applicability)
{
    InverseVisit *inverse=opaque;
    MdJson json;
    if (!md_json_parse(&json,bytes,length)) return false;
    int body=field_object(&json,0,"本体");
    int value=field_object(&json,body,"値");
    if (!field_is(&json,value,"種別","概念") ||
        !field_is(&json,value,"識別",inverse->concept)) return true;
    inverse->matched=true;
    return inverse->visit(inverse->context,bytes,offset,length,applicability);
}

static MdKnowledgeStatus lookup_inverse(MdKnowledge *knowledge,const char *concept,
                                        const char *relation,const char *generation,
                                        const char *as_of,const char *domain,
                                        MdKnowledgeVisit visit,void *context)
{
    if (!knowledge) return MD_KNOW_IO;
    if (!key_valid(concept) || !key_valid(relation) || !visit ||
        (generation && !key_valid(generation)) || (as_of && !valid_date(as_of)) ||
        (domain && !key_valid(domain))) return MD_KNOW_INVALID;
    if (generation && strcmp(knowledge->generation,generation)) return MD_KNOW_OUT_OF_SCOPE;
    if (!domain) domain="general";
    MdKnowledgeStatus result=MD_KNOW_UNKNOWN;
    size_t matches=0;
    for (size_t at=0;at<knowledge->evidence_count;++at) {
        IndexRow row;
        MdKnowledgeStatus read=read_index(knowledge,at,&row);
        if (read!=MD_KNOW_OK) return read;
        if (strcmp(row.relation,relation)) continue;
        InverseVisit inverse={concept,visit,context,false};
        MdKnowledgeStatus status=visit_row(knowledge,&row,as_of,domain,visit_inverse_row,&inverse);
        if (!inverse.matched) {
            if (status==MD_KNOW_IO || status==MD_KNOW_INVALID || status==MD_KNOW_LIMIT) return status;
            continue;
        }
        if (matches==MATCH_LIMIT) return MD_KNOW_LIMIT;
        ++matches;
        if (status!=MD_KNOW_OK && status!=MD_KNOW_EXPIRED && status!=MD_KNOW_OUT_OF_SCOPE)
            return status;
        result=merge_applicability(result,status);
    }
    return result;
}

MdKnowledgeStatus md_knowledge_lookup(
    MdKnowledge *knowledge, const char *concept, const char *relation,
    const char *generation, const char *as_of, const char *domain,
    MdKnowledgeVisit visit, void *context)
{
    if (!key_valid(concept) || !key_valid(relation)) return MD_KNOW_INVALID;
    return lookup(knowledge, concept, relation, NULL, generation, as_of, domain, visit, context);
}

MdKnowledgeStatus md_knowledge_lookup_id(
    MdKnowledge *knowledge, const char *id, const char *generation,
    const char *as_of, const char *domain, MdKnowledgeVisit visit, void *context)
{
    if (!key_valid(id)) return MD_KNOW_INVALID;
    return lookup(knowledge, NULL, NULL, id, generation, as_of, domain, visit, context);
}

MdKnowledgeStatus md_knowledge_lookup_inverse(
    MdKnowledge *knowledge,const char *concept,const char *relation,
    const char *generation,const char *as_of,const char *domain,
    MdKnowledgeVisit visit,void *context)
{
    return lookup_inverse(knowledge,concept,relation,generation,as_of,domain,visit,context);
}
