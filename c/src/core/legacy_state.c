#ifndef _WIN32
#ifndef _POSIX_C_SOURCE
#define _POSIX_C_SOURCE 200809L
#endif
#endif

#include "legacy_state.h"
#include "../internal.h"
#include "common/artifact.h"
#include "common/json.h"

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <winsqlite/winsqlite3.h>
#else
#include <sqlite3.h>
#endif

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum { LEGACY_TURN_LIMIT=MD_MAX_TURNS };

typedef struct {
    char *input_id,*input,*answer,*reason,*lifecycle,*result_id,*evidence,*calculation;
    unsigned version;
} MdLegacyTurn;

struct MdLegacyState {
    sqlite3 *db;
    MdScope scope;
    char schema[64];
    char *database_path;
    MdLegacyTurn turns[LEGACY_TURN_LIMIT];
    size_t count;
};

static bool schema_supported_bytes(const char *schema,size_t size)
{
    static const char *const supported[]={
        "minidora-rust/0.7.0-alpha.11",
        "minidora-rust/0.7.0-alpha.10",
        "minidora-rust/0.7.0-alpha.9",
        "minidora-rust/0.7.0-alpha.8",
        "minidora-rust/0.7.0-alpha.7"
    };
    for (size_t i=0;i<sizeof supported/sizeof *supported;++i)
        if (strlen(supported[i])==size && !memcmp(supported[i],schema,size)) return true;
    return false;
}

static bool lifecycle_supported_bytes(const unsigned char *lifecycle,int length)
{
    static const char *const supported[]={"RECEIVED","SEALED","RUNNING","ADOPTED","COMMIT",
        "SUSPEND","REJECT","FAIL","CANCEL"};
    if (!lifecycle || length<=0) return false;
    for (size_t i=0;i<sizeof supported/sizeof *supported;++i)
        if ((int)strlen(supported[i])==length && !memcmp(lifecycle,supported[i],(size_t)length)) return true;
    return false;
}

static char *copy_bytes(const char *bytes,size_t size)
{
    if (size==SIZE_MAX) return NULL;
    char *copy=malloc(size+1u);
    if (!copy) return NULL;
    memcpy(copy,bytes,size);copy[size]='\0';
    return copy;
}

static bool add_capacity(size_t *capacity,size_t amount)
{
    if (*capacity>SIZE_MAX-amount) return false;
    *capacity+=amount;return true;
}

static bool utf8_path_file(const char *path,FILE **file)
{
#ifdef _WIN32
    int count=MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,path,-1,NULL,0);
    wchar_t *wide=count>0?malloc((size_t)count*sizeof *wide):NULL;
    if (!wide) return false;
    bool valid=MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,path,-1,wide,count)==count;
    FILE *opened=NULL;
    if (valid && _wfopen_s(&opened,wide,L"rb")!=0) opened=NULL;
    *file=opened;
    free(wide);
    return valid && *file!=NULL;
#else
    *file=fopen(path,"rb");
    return *file!=NULL;
#endif
}

static char *database_candidate(const char *root)
{
    size_t size=strlen(root),child_size=sizeof "state.sqlite3";
    if (size>SIZE_MAX-child_size-1u) return NULL;
    char *path=malloc(size+child_size+1u);
    if (!path) return NULL;
    memcpy(path,root,size);
    size_t at=size;
    if (at && root[at-1u]!='/' && root[at-1u]!='\\') path[at++]='/';
    memcpy(path+at,"state.sqlite3",child_size);
    return path;
}

static sqlite3 *open_readonly(const char *path)
{
    sqlite3 *db=NULL;
    if (sqlite3_open_v2(path,&db,SQLITE_OPEN_READONLY|SQLITE_OPEN_NOMUTEX,NULL)!=SQLITE_OK) {
        sqlite3_close(db);
        return NULL;
    }
    (void)sqlite3_busy_timeout(db,1000);
    return db;
}

static char *open_source(const char *source,sqlite3 **db)
{
    *db=open_readonly(source);
    if (*db) return md_copy(source);
    char *candidate=database_candidate(source);
    if (!candidate) return NULL;
    *db=open_readonly(candidate);
    if (!*db) { free(candidate);return NULL; }
    return candidate;
}

static bool load_schema(sqlite3 *db,char schema[64])
{
    sqlite3_stmt *statement=NULL;
    if (sqlite3_prepare_v2(db,"SELECT value FROM store_metadata WHERE key='schema'",-1,
                           &statement,NULL)!=SQLITE_OK) return false;
    bool ok=sqlite3_step(statement)==SQLITE_ROW;
    const unsigned char *value=ok?sqlite3_column_text(statement,0):NULL;
    int length=ok?sqlite3_column_bytes(statement,0):0;
    if (!value || length<=0 || length>=64 ||
        !schema_supported_bytes((const char *)value,(size_t)length)) ok=false;
    if (ok) { memcpy(schema,value,(size_t)length);schema[length]='\0'; }
    sqlite3_finalize(statement);
    return ok;
}

static int storage_node(const MdJsonStorage *storage,const char *path)
{
    int node=-1;
    return md_json_storage_pointer(storage,path,strlen(path),&node)==MD_POINTER_OK?node:-1;
}

static const MdJsonNode *storage_string(const MdJsonStorage *storage,const char *path)
{
    int node=storage_node(storage,path);
    return node>=0 && storage->nodes[node].kind==MD_JSON_STRING?&storage->nodes[node]:NULL;
}

static bool storage_number(const MdJsonStorage *storage,const char *path,uint64_t *value)
{
    int node=storage_node(storage,path);
    if (node<0 || storage->nodes[node].kind!=MD_JSON_NUMBER ||
        !storage->nodes[node].text_len || storage->nodes[node].text_len>20u) return false;
    char number[21];memcpy(number,storage->nodes[node].text,storage->nodes[node].text_len);
    number[storage->nodes[node].text_len]='\0';
    char *end=NULL;unsigned long long parsed=strtoull(number,&end,10);
    if (!end || *end) return false;
    *value=(uint64_t)parsed;return true;
}

static int storage_member(const MdJsonStorage *storage,int object,const char *key)
{
    if (!storage || object<0 || (size_t)object>=storage->count || !key ||
        storage->nodes[object].kind!=MD_JSON_OBJECT) return -1;
    size_t length=strlen(key);
    for (int child=storage->nodes[object].child;child>=0;child=storage->nodes[child].next)
        if (storage->nodes[child].key_len==length &&
            !memcmp(storage->nodes[child].key,key,length)) return child;
    return -1;
}

static bool storage_raw_value(const MdJsonStorage *storage,const char *source,size_t source_size,
                              int node,const char **value,size_t *length)
{
    if (!storage || !storage->spans || node<0 || (size_t)node>=storage->count || !source ||
        !value || !length) return false;
    MdJsonSpan span=storage->spans[node];
    if (span.end<span.begin || span.end>source_size) return false;
    *value=source+span.begin;*length=span.end-span.begin;
    return true;
}

typedef struct {
    const char *source_key,*wire_key;
    MdJsonKind kind;
    bool required,nullable;
} LegacyEvidenceField;

static const LegacyEvidenceField legacy_evidence_fields[]={
    {"id","識別",MD_JSON_STRING,true,false},
    {"mode","方式",MD_JSON_STRING,true,false},
    {"packet_kind","種別",MD_JSON_STRING,true,false},
    {"request_uri","依頼URI",MD_JSON_STRING,true,false},
    {"final_uri","最終URI",MD_JSON_STRING,true,false},
    {"redirect_chain","転送履歴",MD_JSON_ARRAY,true,false},
    {"observed_at_unix_ms","観測時刻MS",MD_JSON_NUMBER,true,false},
    {"provider_id","提供元",MD_JSON_STRING,true,false},
    {"http_status","HTTP状態",MD_JSON_NUMBER,true,false},
    {"raw_sha256","本文SHA256",MD_JSON_STRING,true,false},
    {"extracted_text","抽出本文",MD_JSON_STRING,false,true},
    {"parser_version","抽出器版",MD_JSON_STRING,true,false},
    {"independence_group","独立群",MD_JSON_STRING,true,false},
    {"failure","失敗",MD_JSON_STRING,false,true},
    {"retry_after","再試行",MD_JSON_OBJECT,false,true}
};

static bool legacy_evidence_item(const MdJsonStorage *storage,const char *source,size_t source_size,
                                 int item,size_t *capacity,MdWriter *writer)
{
    if (item<0 || (size_t)item>=storage->count || storage->nodes[item].kind!=MD_JSON_OBJECT)
        return false;
    bool first=true;
    if (capacity && !add_capacity(capacity,2u)) return false;
    if (writer) md_write(writer,"{");
    for (size_t i=0;i<sizeof legacy_evidence_fields/sizeof *legacy_evidence_fields;++i) {
        const LegacyEvidenceField *field=&legacy_evidence_fields[i];
        int value_node=storage_member(storage,item,field->source_key);
        if (value_node<0) {
            if (field->required) return false;
            continue;
        }
        MdJsonKind kind=storage->nodes[value_node].kind;
        if (kind!=field->kind && !(field->nullable && kind==MD_JSON_NULL)) return false;
        const char *raw_value=NULL;size_t raw_length=0;
        if (!storage_raw_value(storage,source,source_size,value_node,&raw_value,&raw_length)) return false;
        size_t key_length=strlen(field->wire_key);
        if (capacity) {
            if ((!first && !add_capacity(capacity,1u)) || !add_capacity(capacity,key_length+3u) ||
                !add_capacity(capacity,raw_length)) return false;
        }
        if (writer) {
            if (!first) md_write(writer,",");
            md_quote_n(writer,field->wire_key,key_length);md_write(writer,":");
            md_write_n(writer,raw_value,raw_length);
        }
        first=false;
    }
    if (first) return false;
    if (writer) md_write(writer,"}");
    return !writer || writer->ok;
}

static bool legacy_evidence_array(const MdJsonStorage *storage,const char *source,size_t source_size,
                                  int evidence_node,char **out)
{
    *out=NULL;
    if (evidence_node<0) return true;
    if ((size_t)evidence_node>=storage->count || storage->nodes[evidence_node].kind!=MD_JSON_ARRAY)
        return false;
    size_t capacity=3u;
    size_t count=0;
    for (int item=storage->nodes[evidence_node].child;item>=0;item=storage->nodes[item].next) {
        if (count++ && !add_capacity(&capacity,1u)) return false;
        if (!legacy_evidence_item(storage,source,source_size,item,&capacity,NULL)) return false;
    }
    char *wire=malloc(capacity);
    if (!wire) return false;
    MdWriter writer={wire,0,capacity,true};md_write(&writer,"[");
    count=0;
    for (int item=storage->nodes[evidence_node].child;item>=0;item=storage->nodes[item].next) {
        if (count++) md_write(&writer,",");
        if (!legacy_evidence_item(storage,source,source_size,item,NULL,&writer)) writer.ok=false;
    }
    md_write(&writer,"]");
    if (!writer.ok) { free(wire);return false; }
    *out=wire;return true;
}

static bool legacy_calculation(const MdJsonStorage *storage,const char *source,size_t source_size,
                              int result_node,char **out)
{
    *out=NULL;
    int calculation=storage_member(storage,result_node,"calculation");
    if (calculation<0 || storage->nodes[calculation].kind==MD_JSON_NULL) return true;
    if (storage->nodes[calculation].kind!=MD_JSON_OBJECT) return false;
    const char *value=NULL;size_t length=0;
    if (!storage_raw_value(storage,source,source_size,calculation,&value,&length)) return false;
    *out=copy_bytes(value,length);
    return *out!=NULL;
}

static bool storage_equal(const MdJsonStorage *storage,const char *path,const char *expected)
{
    const MdJsonNode *node=storage_string(storage,path);
    return node && node->text_len==strlen(expected) && !memcmp(node->text,expected,node->text_len);
}

static bool make_blob_path(const char *database,const char *hash,char **out)
{
    size_t size=strlen(database),hash_size=strlen(hash);
    const char *last1=strrchr(database,'/'),*last2=strrchr(database,'\\');
    const char *last=last1;
    if (last2 && (!last || last2>last)) last=last2;
    if (last) size=(size_t)(last-database);
    if (size>SIZE_MAX-hash_size-sizeof "blobs/"-1u) return false;
    char *path=malloc(size+sizeof "blobs/"+hash_size+1u);
    if (!path) return false;
    memcpy(path,database,size);
    size_t at=size;
    if (at && path[at-1u]!='/' && path[at-1u]!='\\') path[at++]='/';
    memcpy(path+at,"blobs/",sizeof "blobs/"-1u);at+=sizeof "blobs/"-1u;
    memcpy(path+at,hash,hash_size+1u);
    *out=path;return true;
}

static bool read_blob(const char *database,const char *hash,char **bytes,size_t *size)
{
    if (strlen(hash)!=64u) return false;
    for (size_t i=0;i<64u;++i) if (!((hash[i]>='0'&&hash[i]<='9') || (hash[i]>='a'&&hash[i]<='f'))) return false;
    char *path=NULL;FILE *file=NULL;
    if (!make_blob_path(database,hash,&path) || !utf8_path_file(path,&file)) { free(path);return false; }
    free(path);
    bool ok=fseek(file,0,SEEK_END)==0;
    long end=ok?ftell(file):-1;
    ok=ok && end>=0 && (unsigned long)end<=MD_JSON_WIDE_BYTE_LIMIT && fseek(file,0,SEEK_SET)==0;
    size_t length=ok?(size_t)end:0;
    char *buffer=ok?malloc(length+1u):NULL;
    if (!buffer) ok=false;
    if (ok) ok=fread(buffer,1,length,file)==length && !ferror(file);
    if (fclose(file)!=0) ok=false;
    char digest[65];
    if (ok) ok=md_artifact_sha256(buffer,length,digest) && !strcmp(digest,hash);
    if (!ok) { free(buffer);return false; }
    buffer[length]='\0';*bytes=buffer;*size=length;return true;
}

static bool parse_state(const char *raw,size_t size,const char *actor,const char *conversation,
                        uint64_t revision,const char *lifecycle,MdLegacyTurn *turn,bool *included)
{
    *included=false;
    size_t node_cap=size/2u+1u;
    MdJsonNode *nodes=calloc(node_cap,sizeof *nodes);
    MdJsonSpan *spans=calloc(node_cap,sizeof *spans);
    size_t arena_size=size>SIZE_MAX/2u?0:size*2u+1u;
    char *arena=arena_size?malloc(arena_size):NULL;
    if (!nodes || !spans || !arena) { free(nodes);free(spans);free(arena);return false; }
    MdJsonStorage storage={.nodes=nodes,.spans=spans,.arena=arena,
        .node_cap=node_cap,.arena_cap=arena_size,.byte_cap=size,
        .depth_limit=MD_JSON_WIDE_DEPTH_LIMIT};
    bool ok=md_json_parse_document_into(&storage,raw,size,NULL)==MD_JSON_PARSE_OK;
    const MdJsonNode *actor_node=ok?storage_string(&storage,"/actor_id"):NULL;
    const MdJsonNode *case_node=ok?storage_string(&storage,"/case_id"):NULL;
    const MdJsonNode *schema_node=ok?storage_string(&storage,"/schema_version"):NULL;
    const MdJsonNode *life_node=ok?storage_string(&storage,"/lifecycle"):NULL;
    uint64_t stored_revision=0;
    ok=ok && actor_node && case_node && schema_node && life_node &&
       actor_node->text_len==strlen(actor) && !memcmp(actor_node->text,actor,actor_node->text_len) &&
       case_node->text_len==strlen(conversation) && !memcmp(case_node->text,conversation,case_node->text_len) &&
       schema_supported_bytes(schema_node->text,schema_node->text_len) &&
       life_node->text_len==strlen(lifecycle) && !memcmp(life_node->text,lifecycle,life_node->text_len) &&
       storage_number(&storage,"/revision",&stored_revision) && stored_revision==revision;
    int bundle_node=ok?storage_node(&storage,"/bundle"):-1;
    if (ok && !strcmp(lifecycle,"RECEIVED") &&
        (bundle_node<0 || storage.nodes[bundle_node].kind==MD_JSON_NULL)) {
        free(nodes);free(spans);free(arena);return true;
    }
    const MdJsonNode *request_actor=ok?storage_string(&storage,"/bundle/request/actor_id"):NULL;
    const MdJsonNode *request_case=ok?storage_string(&storage,"/bundle/request/case_id"):NULL;
    const MdJsonNode *input_id=ok?storage_string(&storage,"/bundle/request/input_id"):NULL;
    const MdJsonNode *input=ok?storage_string(&storage,"/bundle/request/text"):NULL;
    uint64_t input_version=0;
    ok=ok && request_actor && request_case && input_id && input &&
       request_actor->text_len==strlen(actor) && !memcmp(request_actor->text,actor,request_actor->text_len) &&
       request_case->text_len==strlen(conversation) && !memcmp(request_case->text,conversation,request_case->text_len) &&
       storage_number(&storage,"/bundle/request/input_version",&input_version) && input_version<=UINT_MAX &&
       input->text_len<=MD_JSON_WIDE_BYTE_LIMIT && md_utf8_valid(input->text,input->text_len) &&
       !memchr(input->text,'\0',input->text_len);
    const MdJsonNode *answer=ok?storage_string(&storage,"/result/text"):NULL;
    const MdJsonNode *reason=ok?storage_string(&storage,"/result/reason"):NULL;
    if (ok && !answer) reason=storage_string(&storage,"/reason");
    if (ok && !answer && !reason && !strcmp(lifecycle,"COMMIT")) ok=false;
    if (ok && answer && (!md_utf8_valid(answer->text,answer->text_len) || memchr(answer->text,'\0',answer->text_len))) ok=false;
    if (ok && reason && (!md_utf8_valid(reason->text,reason->text_len) || memchr(reason->text,'\0',reason->text_len))) ok=false;
    int result_node=ok?storage_member(&storage,0,"result"):-1;
    if (ok && result_node>=0 && storage.nodes[result_node].kind!=MD_JSON_NULL &&
        storage.nodes[result_node].kind!=MD_JSON_OBJECT) ok=false;
    if (ok && result_node>=0 && storage.nodes[result_node].kind==MD_JSON_OBJECT) {
        int id_node=storage_member(&storage,result_node,"id");
        if (id_node<0 || storage.nodes[id_node].kind!=MD_JSON_STRING ||
            !storage.nodes[id_node].text_len || storage.nodes[id_node].text_len>MD_ID_LIMIT ||
            !md_utf8_valid(storage.nodes[id_node].text,storage.nodes[id_node].text_len) ||
            memchr(storage.nodes[id_node].text,'\0',storage.nodes[id_node].text_len)) ok=false;
        else {
            turn->result_id=copy_bytes(storage.nodes[id_node].text,storage.nodes[id_node].text_len);
            if (!turn->result_id) ok=false;
        }
        int evidence_node=storage_member(&storage,result_node,"evidence");
        if (ok) ok=legacy_evidence_array(&storage,raw,size,evidence_node,&turn->evidence) &&
                   legacy_calculation(&storage,raw,size,result_node,&turn->calculation);
    }
    if (ok) {
        turn->input_id=copy_bytes(input_id->text,input_id->text_len);
        turn->input=copy_bytes(input->text,input->text_len);
        turn->answer=answer?copy_bytes(answer->text,answer->text_len):NULL;
        turn->reason=reason?copy_bytes(reason->text,reason->text_len):NULL;
        turn->lifecycle=md_copy(lifecycle);
        turn->version=(unsigned)input_version;
        ok=turn->input_id && turn->input && (!answer || turn->answer) &&
           (!reason || turn->reason) && turn->lifecycle;
        *included=ok;
    }
    free(nodes);free(spans);free(arena);
    return ok;
}

static void turn_release(MdLegacyTurn *turn)
{
    free(turn->input_id);free(turn->input);free(turn->answer);free(turn->reason);free(turn->lifecycle);
    free(turn->result_id);free(turn->evidence);free(turn->calculation);
    *turn=(MdLegacyTurn){0};
}

static MdLegacyTurn *find_turn(MdLegacyState *state,const char *input_id,unsigned version)
{
    for (size_t i=0;i<state->count;++i)
        if (state->turns[i].version==version && !strcmp(state->turns[i].input_id,input_id)) return &state->turns[i];
    return NULL;
}

static bool same_scope(sqlite3 *db,const char *actor,const char *conversation)
{
    sqlite3_stmt *statement=NULL;
    if (sqlite3_prepare_v2(db,"SELECT actor_id FROM case_registry WHERE case_id=?1",-1,&statement,NULL)!=SQLITE_OK)
        return false;
    bool ok=sqlite3_bind_text(statement,1,conversation,-1,SQLITE_TRANSIENT)==SQLITE_OK &&
            sqlite3_step(statement)==SQLITE_ROW;
    const unsigned char *value=ok?sqlite3_column_text(statement,0):NULL;
    int length=ok?sqlite3_column_bytes(statement,0):0;
    ok=value && length>=0 && (size_t)length==strlen(actor) &&
       !memcmp(value,actor,(size_t)length) && sqlite3_step(statement)==SQLITE_DONE;
    sqlite3_finalize(statement);return ok;
}

static char *journal_path(const char *database,const char *actor,const char *conversation)
{
    size_t a=strlen(database),b=strlen(actor),c=strlen(conversation);
    if (a>SIZE_MAX-b-c-sizeof ".c--.jsonl") return NULL;
    size_t capacity=a+b+c+sizeof ".c--.jsonl";
    char *path=malloc(capacity);
    if (!path) return NULL;
    int n=snprintf(path,capacity,"%s.c-%s-%s.jsonl",database,actor,conversation);
    if (n<=0 || (size_t)n>=capacity) { free(path);return NULL; }
    return path;
}

static bool legacy_digest_text(const unsigned char *value,int length)
{
    if (!value || length!=64) return false;
    for (int i=0;i<length;++i)
        if (!((value[i]>='0' && value[i]<='9') || (value[i]>='a' && value[i]<='f'))) return false;
    return true;
}

static bool append_identity_bytes(char *buffer,size_t capacity,size_t *used,
                                  const char *value,size_t length)
{
    if (!buffer || !used || !value || *used>=capacity || length>capacity-*used-1u) return false;
    memcpy(buffer+*used,value,length);
    *used+=length;
    buffer[*used]='\0';
    return true;
}

static bool revision_event_digest(const char *conversation,uint64_t revision,
                                 bool parent_null,const unsigned char *parent_hash,int parent_bytes,
                                 const unsigned char *state_hash,int state_bytes,char digest[65])
{
    static const char prefix[]="[\"utf8-sorted-json-v1\",[\"case-revision-event-v1\",";
    char canonical[MD_ID_LIMIT*6u+512u],number[32];
    size_t used=0;
    int number_bytes=snprintf(number,sizeof number,"%llu",(unsigned long long)revision);
    if (number_bytes<=0 || (size_t)number_bytes>=sizeof number ||
        !legacy_digest_text(state_hash,state_bytes) ||
        (!parent_null && !legacy_digest_text(parent_hash,parent_bytes)) ||
        !append_identity_bytes(canonical,sizeof canonical,&used,prefix,sizeof prefix-1u) ||
        !md_json_quote(canonical,sizeof canonical,&used,conversation,strlen(conversation)) ||
        !append_identity_bytes(canonical,sizeof canonical,&used,",",1u) ||
        !append_identity_bytes(canonical,sizeof canonical,&used,number,(size_t)number_bytes) ||
        !append_identity_bytes(canonical,sizeof canonical,&used,",",1u)) return false;
    if (parent_null) {
        if (!append_identity_bytes(canonical,sizeof canonical,&used,"null",sizeof "null"-1u)) return false;
    } else if (!md_json_quote(canonical,sizeof canonical,&used,(const char *)parent_hash,64u)) return false;
    if (!append_identity_bytes(canonical,sizeof canonical,&used,",",1u) ||
        !md_json_quote(canonical,sizeof canonical,&used,(const char *)state_hash,64u) ||
        !append_identity_bytes(canonical,sizeof canonical,&used,"]]",2u)) return false;
    return md_artifact_sha256(canonical,used,digest);
}

MdLegacyState *md_legacy_state_open(const char *source,const char *actor,
                                    const char *conversation,char **journal_path_out)
{
    if (journal_path_out) *journal_path_out=NULL;
    if (!source || !actor || !conversation || !journal_path_out ||
        !md_identifier(actor,strlen(actor)) || !md_identifier(conversation,strlen(conversation))) return NULL;
    MdLegacyState *state=calloc(1,sizeof *state);
    if (!state) return NULL;
    state->database_path=open_source(source,&state->db);
    bool ok=state->database_path && sqlite3_exec(state->db,"PRAGMA query_only=ON;BEGIN",NULL,NULL,NULL)==SQLITE_OK &&
            load_schema(state->db,state->schema) && same_scope(state->db,actor,conversation);
    if (ok) {
        memcpy(state->scope.actor,actor,strlen(actor)+1u);
        memcpy(state->scope.conversation,conversation,strlen(conversation)+1u);
        *journal_path_out=journal_path(state->database_path,actor,conversation);
        ok=*journal_path_out!=NULL;
    }
    sqlite3_stmt *rows=NULL;
    if (ok) ok=sqlite3_prepare_v2(state->db,
        "SELECT revision,parent_revision,state_sha256,parent_hash,event_hash,lifecycle FROM case_revision WHERE case_id=?1 ORDER BY revision",
        -1,&rows,NULL)==SQLITE_OK &&
        sqlite3_bind_text(rows,1,conversation,-1,SQLITE_TRANSIENT)==SQLITE_OK;
    uint64_t expected_revision=0;
    char previous_event_hash[65]={0};
    int row_code=SQLITE_DONE;
    while (ok && (row_code=sqlite3_step(rows))==SQLITE_ROW) {
        sqlite3_int64 revision=sqlite3_column_int64(rows,0);
        bool parent_null=sqlite3_column_type(rows,1)==SQLITE_NULL;
        sqlite3_int64 parent=sqlite3_column_int64(rows,1);
        const unsigned char *hash=sqlite3_column_text(rows,2);
        bool parent_hash_null=sqlite3_column_type(rows,3)==SQLITE_NULL;
        const unsigned char *parent_hash=sqlite3_column_text(rows,3);
        const unsigned char *event_hash=sqlite3_column_text(rows,4),*life=sqlite3_column_text(rows,5);
        int hash_bytes=sqlite3_column_bytes(rows,2),parent_hash_bytes=sqlite3_column_bytes(rows,3);
        int event_hash_bytes=sqlite3_column_bytes(rows,4),life_bytes=sqlite3_column_bytes(rows,5);
        char calculated_event_hash[65];
        if (revision<0 || (uint64_t)revision!=expected_revision ||
            (expected_revision==0 ? !parent_null : parent_null || parent!=(sqlite3_int64)(expected_revision-1u)) ||
            !legacy_digest_text(hash,hash_bytes) || !legacy_digest_text(event_hash,event_hash_bytes) ||
            (expected_revision==0 ? !parent_hash_null : parent_hash_null ||
             !legacy_digest_text(parent_hash,parent_hash_bytes) || parent_hash_bytes!=64 ||
             memcmp(parent_hash,previous_event_hash,64u)) ||
            !revision_event_digest(conversation,(uint64_t)revision,parent_hash_null,parent_hash,
                                   parent_hash_bytes,hash,hash_bytes,calculated_event_hash) ||
            memcmp(event_hash,calculated_event_hash,64u) ||
            !lifecycle_supported_bytes(life,life_bytes) ||
            expected_revision==UINT64_MAX) { ok=false;break; }
        memcpy(previous_event_hash,event_hash,64u);previous_event_hash[64]='\0';
        ++expected_revision;
        char *raw=NULL;size_t bytes=0;
        if (!read_blob(state->database_path,(const char *)hash,&raw,&bytes)) { ok=false;break; }
        MdLegacyTurn parsed={0};
        bool included=false;
        char lifecycle[16];
        memcpy(lifecycle,life,(size_t)life_bytes);lifecycle[life_bytes]='\0';
        ok=parse_state(raw,bytes,actor,conversation,(uint64_t)revision,lifecycle,&parsed,&included);
        free(raw);
        if (!ok || !included) { turn_release(&parsed);continue; }
        MdLegacyTurn *turn=find_turn(state,parsed.input_id,parsed.version);
        if (!turn) {
            if (state->count==LEGACY_TURN_LIMIT) { turn_release(&parsed);ok=false;break; }
            turn=&state->turns[state->count++];
        } else turn_release(turn);
        *turn=parsed;
    }
    if (rows) {
        if (ok && row_code!=SQLITE_DONE) ok=false;
        if (sqlite3_finalize(rows)!=SQLITE_OK) ok=false;
    }
    if (state->db) {
        if (ok && sqlite3_exec(state->db,"COMMIT",NULL,NULL,NULL)!=SQLITE_OK) ok=false;
        if (!ok) (void)sqlite3_exec(state->db,"ROLLBACK",NULL,NULL,NULL);
        if (sqlite3_close(state->db)!=SQLITE_OK) ok=false;
        state->db=NULL;
    }
    if (!ok) { free(*journal_path_out);*journal_path_out=NULL;md_legacy_state_close(state);return NULL; }
    return state;
}

size_t md_legacy_state_count(const MdLegacyState *state)
{
    return state?state->count:0u;
}

static char *legacy_origin(const MdLegacyState *state,const MdLegacyTurn *turn,size_t ordinal)
{
    char id[MD_ID_LIMIT+1];
    if (!md_make_id(id,"legacy-origin",ordinal)) return NULL;
    size_t capacity=strlen(turn->input)*6u+strlen(state->scope.actor)*6u+
                    strlen(state->scope.conversation)*6u+512u;
    if (capacity<strlen(turn->input)) return NULL;
    char *wire=malloc(capacity);
    if (!wire) return NULL;
    MdWriter w={wire,0,capacity,true};
    md_record_start(&w,"原文",id,&state->scope);
    md_write(&w,"\"本体\":{\"原文\":");md_quote_n(&w,turn->input,strlen(turn->input));
    md_write(&w,",\"入力版\":\"legacy-rust/v1\",\"旧版\":");
    md_quote_n(&w,state->schema,strlen(state->schema));md_write(&w,"}}");
    if (!w.ok) { free(wire);return NULL; }
    return wire;
}

static char *legacy_decision(const MdLegacyState *state,const MdLegacyTurn *turn,size_t ordinal)
{
    char id[MD_ID_LIMIT+1];
    const char *result_id=turn->result_id;
    if (!result_id) {
        if (!md_make_id(id,"legacy",ordinal)) return NULL;
        result_id=id;
    }
    size_t reason_size=turn->reason?strlen(turn->reason):0u;
    size_t schema_size=strlen(state->schema),capacity=512u;
    if (reason_size>SIZE_MAX/6u || schema_size>SIZE_MAX/6u ||
        !add_capacity(&capacity,reason_size*6u) || !add_capacity(&capacity,schema_size*6u) ||
        (turn->evidence && !add_capacity(&capacity,strlen(turn->evidence)+(sizeof ",\"旧根拠\":")-1u)) ||
        (turn->calculation && !add_capacity(&capacity,strlen(turn->calculation)+(sizeof ",\"旧計算\":")-1u))) return NULL;
    char *wire=malloc(capacity);
    if (!wire) return NULL;
    MdWriter w={wire,0,capacity,true};
    md_record_start(&w,"判断",result_id,&state->scope);
    const char *decision_state="継続",*adoption="未確定";
    if (!strcmp(turn->lifecycle,"COMMIT")) { decision_state="回答確定";adoption="採用"; }
    else if (!strcmp(turn->lifecycle,"REJECT")) { decision_state="回答確定";adoption="不採用"; }
    else if (!strcmp(turn->lifecycle,"CANCEL")) decision_state="取消";
    else if (!strcmp(turn->lifecycle,"FAIL")) decision_state="失敗";
    else if (!strcmp(turn->lifecycle,"ADOPTED")) { decision_state="部分確定";adoption="採用"; }
    md_write(&w,"\"本体\":{\"状態\":");md_quote_n(&w,decision_state,strlen(decision_state));
    md_write(&w,",\"採否\":");md_quote_n(&w,adoption,strlen(adoption));
    md_write(&w,",\"旧状態\":");
    md_quote_n(&w,turn->lifecycle,strlen(turn->lifecycle));md_write(&w,",\"理由\":");
    md_quote_n(&w,turn->reason?turn->reason:"",reason_size);
    md_write(&w,",\"入力ID\":");md_quote_n(&w,turn->input_id,strlen(turn->input_id));
    md_write(&w,",\"入力版\":");char version[32];int n=snprintf(version,sizeof version,"%u",turn->version);
    if (n<=0 || (size_t)n>=sizeof version) w.ok=false;else md_write(&w,version);
    md_write(&w,",\"旧版\":");md_quote_n(&w,state->schema,strlen(state->schema));
    if (turn->evidence) {md_write(&w,",\"旧根拠\":");md_write(&w,turn->evidence);}
    if (turn->calculation) {md_write(&w,",\"旧計算\":");md_write(&w,turn->calculation);}
    md_write(&w,"}}");
    if (!w.ok) { free(wire);return NULL; }
    return wire;
}

static char *legacy_request(const MdLegacyState *state,const MdLegacyTurn *turn,size_t ordinal)
{
    char id[MD_ID_LIMIT+1];
    size_t input_size=strlen(turn->input);
    size_t schema_size=strlen(state->schema),input_id_size=strlen(turn->input_id),capacity=0;
    if (input_size>SIZE_MAX/6u || schema_size>SIZE_MAX/6u || input_id_size>SIZE_MAX/6u ||
        !add_capacity(&capacity,input_size*6u) || !add_capacity(&capacity,schema_size*6u) ||
        !add_capacity(&capacity,input_id_size*6u) || !add_capacity(&capacity,512u) ||
        !md_make_id(id,"legacy-request",ordinal)) return NULL;
    char *wire=malloc(capacity);
    if (!wire) return NULL;
    MdWriter w={wire,0,capacity,true};
    md_record_start(&w,"要求",id,&state->scope);
    md_write(&w,"\"本体\":{\"原文\":");md_quote_n(&w,turn->input,input_size);
    md_write(&w,",\"旧入力ID\":");md_quote_n(&w,turn->input_id,strlen(turn->input_id));
    md_write(&w,",\"旧入力版\":");char version[32];int n=snprintf(version,sizeof version,"%u",turn->version);
    if (n<=0 || (size_t)n>=sizeof version) w.ok=false;else md_write(&w,version);
    md_write(&w,",\"旧版\":");md_quote_n(&w,state->schema,strlen(state->schema));md_write(&w,"}}");
    if (!w.ok) { free(wire);return NULL; }
    return wire;
}

MdStatus md_legacy_state_lookup_input(const MdLegacyState *state,const char *input_id,
                                      unsigned version,MdResult *result)
{
    if (!result) return MD_ERROR;
    *result=(MdResult){0};
    if (!state || !input_id) return MD_REJECTED;
    for (size_t i=0;i<state->count;++i) {
        const MdLegacyTurn *turn=&state->turns[i];
        if (turn->version!=version || strcmp(turn->input_id,input_id)) continue;
        size_t ordinal=i+1u;
        result->origin_wire=legacy_origin(state,turn,ordinal);
        result->input_wire=legacy_request(state,turn,ordinal);
        result->wire=legacy_decision(state,turn,ordinal);
        const char *rendered=turn->answer?turn->answer:turn->reason?turn->reason:turn->lifecycle;
        result->text=md_copy(rendered);
        if (!result->origin_wire || !result->input_wire || !result->wire || !result->text) {
            md_result_release(result);
            return MD_ERROR;
        }
        return MD_OK;
    }
    return MD_REJECTED;
}

bool md_legacy_state_input_matches(const MdLegacyState *state,const char *input_id,
                                   unsigned version,const char *input,size_t bytes,
                                   bool structured,bool *found)
{
    if (!found) return false;
    *found=false;
    if (!state || !input_id || !input) return false;
    for (size_t i=0;i<state->count;++i) {
        const MdLegacyTurn *turn=&state->turns[i];
        if (turn->version!=version || strcmp(turn->input_id,input_id)) continue;
        *found=true;
        return !structured && strlen(turn->input)==bytes && !memcmp(turn->input,input,bytes);
    }
    return false;
}

bool md_legacy_state_history(const MdLegacyState *state,size_t page,const char *result_id,
                             MdHistoryVisitor visit,void *context)
{
    if (!state || !visit || !page) return false;
    size_t first=1u,last=state->count;
    if (result_id) {
        first=last=0;
        for (size_t i=1;i<=state->count;++i) {
            const MdLegacyTurn *turn=&state->turns[i-1u];
            if (turn->result_id && !strcmp(turn->result_id,result_id)) { first=last=i;break; }
        }
        if (!last) return false;
    }
    size_t position=0;
    for (size_t i=last;i>=first && i>0;--i) {
        if (!result_id && position++/20u+1u!=page) continue;
        const MdLegacyTurn *turn=&state->turns[i-1u];
        char *origin=legacy_origin(state,turn,i),*decision=legacy_decision(state,turn,i);
        const char *rendered=turn->answer?turn->answer:turn->reason?turn->reason:turn->lifecycle;
        bool ok=origin && decision && visit(context,true,origin,decision,rendered);
        free(origin);free(decision);
        if (!ok) return false;
    }
    return true;
}

void md_legacy_state_close(MdLegacyState *state)
{
    if (!state) return;
    if (state->db) sqlite3_close(state->db);
    for (size_t i=0;i<state->count;++i) turn_release(&state->turns[i]);
    free(state->database_path);free(state);
}
