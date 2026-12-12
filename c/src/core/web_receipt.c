#include "web_receipt.h"
#include "../input/web_catalog.h"
#include "web_query.h"

#include <inttypes.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static const char *const statuses[] = {
    "本文取得済","不許可","未接続","期限超過","通信失敗","HTTP失敗",
    "転送不許可","媒体未対応","上限超過","本文不在","本文不正"
};

const char *md_web_status_label(MdWebStatus status) {
    return (unsigned)status < sizeof statuses / sizeof statuses[0] ? statuses[status] : NULL;
}

static void item(MdWriter *w, const char *name, const char *value) {
    md_quote_n(w,name,strlen(name));
    md_write(w,":");
    md_quote_n(w,value,strlen(value));
}

static bool diagnostic_stage(const char *stage) {
    const char *const expected[] = {"authority","platform","dns","peer","session","connect","request",
                                   "request-options","send","headers","metadata","body","digest","deadline",
                                   "redirect-location","redirect-authority","redirect-limit","redirect-cycle",
                                   "redirect-pending","redirect-retry","redirect-time"};
    for (size_t i = 0; i < sizeof expected / sizeof expected[0]; ++i)
        if (!strcmp(stage,expected[i])) return true;
    return false;
}

static bool unsigned_field(const MdJson *j, int at, unsigned maximum, unsigned *out) {
    if (at < 0 || j->nodes[at].kind != MD_JSON_NUMBER) return false;
    unsigned value = 0;
    for (size_t i = 0; i < j->nodes[at].text_len; ++i) {
        char c = j->nodes[at].text[i];
        if (c < '0' || c > '9') return false;
        unsigned digit = (unsigned)(c-'0');
        if (digit > maximum || value > (maximum-digit)/10u) return false;
        value = value*10u+digit;
    }
    *out = value;
    return true;
}

static bool result_fields(const MdWebResult *r) {
    if (!md_web_status_label(r->status) || r->http_status > 599 ||
        r->body_size > MD_WEB_ENTITY_LIMIT || !md_web_entity(r) ||
        (r->stage[0] && !diagnostic_stage(r->stage)) || (!r->stage[0] && r->system_error) ||
        (r->status == MD_WEB_OK && r->stage[0]) ||
        (r->retrieved_at[0] && !md_web_stamp_valid(r->retrieved_at))) return false;
    if (r->status != MD_WEB_OK) return r->body_size == 0 && !r->content_sha256[0];
    if (!r->body_size || (r->byte_limit && r->body_size > r->byte_limit) || r->http_status != 200 || !r->final_url[0] || !r->retrieved_at[0] ||
        strlen(r->content_sha256) != 64) return false;
    if (!md_web_media_supported(r->media_type)) return false;
    if (strcmp(r->media_type,"application/pdf")) {
        if (memchr(md_web_entity(r),'\0',r->body_size) || !md_utf8_valid(md_web_entity(r),r->body_size)) return false;
        for (size_t i=0;i<r->body_size;++i)
            if ((unsigned char)md_web_entity(r)[i]<0x20u && md_web_entity(r)[i]!='\r' &&
                md_web_entity(r)[i]!='\n' && md_web_entity(r)[i]!='\t') return false;
    }
    char digest[65];
    return md_web_body_sha256(md_web_entity(r),r->body_size,digest) && !strcmp(digest,r->content_sha256);
}

void md_web_observe(MdWebObservation *o, const char *host, MdWebMode mode) {
    o->interpreted = o->response.status;
    if (o->response.status == MD_WEB_OK) {
        if (mode==MD_WEB_CATALOG) o->interpreted=md_web_catalog_content(&o->response,&o->content);
        else if (mode==MD_WEB_SOURCE && md_web_catalog_article_url(o->response.final_url))
            o->interpreted=md_web_catalog_article_content(&o->response,host,&o->content);
        else o->interpreted=md_web_content(&o->response,host,&o->content);
    }
}

bool md_web_has_material(const MdWebObservation *o, MdWebMode mode) {
    return mode == MD_WEB_SOURCE && o->interpreted == MD_WEB_OK && o->content.text_size != 0;
}

static const char *observed_status(const MdWebObservation *o, MdWebMode mode) {
    if (o->interpreted != MD_WEB_OK) return md_web_status_label(o->interpreted);
    if (mode != MD_WEB_SOURCE) return o->content.candidate_count ? "候補のみ" : "候補不在";
    return o->content.text_size ? "本文取得済" : "本文不在";
}

static void candidate_records(MdWriter *w, const MdWebContent *c) {
    /* Preserve the receipt contract: the list was incomplete if a source row
       was rejected or the bounded candidate capacity was reached. */
    md_write(w,(c->candidate_invalid || c->candidate_limit) ?
             ",\"候補制限\":true,\"候補\":[" : ",\"候補制限\":false,\"候補\":[");
    for (size_t i = 0; i < c->candidate_count; ++i) {
        const MdWebCandidate *candidate = &c->candidates[i];
        char index[128];
        int n = snprintf(index,sizeof(index),"%s{\"番号\":%zu,\"原典位置\":{\"開始\":%zu,\"終了\":%zu},",
                         i ? "," : "",i+1,candidate->begin,candidate->end);
        if (n <= 0 || (size_t)n >= sizeof(index)) { w->ok = false; return; }
        md_write(w,index);
        item(w,"URL",candidate->url);
        md_write(w,","); item(w,"名称",candidate->label);
        md_write(w,"}");
    }
    md_write(w,"]");
}

void md_web_write_spans(MdWriter *w, const MdWebContent *c) {
    md_write(w,"[");
    for (size_t i = 0; i < c->span_count; ++i) {
        const MdWebSpan *s = &c->spans[i];
        char numbers[224];
        int n=s->page_number ?
            snprintf(numbers,sizeof numbers,"%s{\"開始\":%zu,\"終了\":%zu,\"本文開始\":%zu,\"本文終了\":%zu,\"PDFページ\":%zu}",
                     i ? "," : "",s->begin,s->end,s->text_begin,s->text_end,s->page_number) :
            snprintf(numbers,sizeof numbers,"%s{\"開始\":%zu,\"終了\":%zu,\"本文開始\":%zu,\"本文終了\":%zu}",
                     i ? "," : "",s->begin,s->end,s->text_begin,s->text_end);
        if (n <= 0 || (size_t)n >= sizeof(numbers)) { w->ok = false; return; }
        md_write(w,numbers);
    }
    md_write(w,"]");
}

static void observed_metadata(MdWriter *w, const MdWebContent *c) {
    if (c->published[0]) {
        md_write(w,",\"情報時点\":");
        md_quote_n(w,c->published,strlen(c->published));
        char span[112];
        int n = snprintf(span,sizeof(span),",\"時点位置\":{\"開始\":%zu,\"終了\":%zu}",
                         c->published_begin,c->published_end);
        if (n <= 0 || (size_t)n >= sizeof(span)) { w->ok = false; return; }
        md_write(w,span);
    } else md_write(w,",\"情報時点\":null");
    if (c->version[0]) {
        md_write(w,","); item(w,"資料版",c->version);
        char span[112];
        int n = snprintf(span,sizeof(span),",\"版位置\":{\"開始\":%zu,\"終了\":%zu}",
                         c->version_begin,c->version_end);
        if (n <= 0 || (size_t)n >= sizeof(span)) { w->ok = false; return; }
        md_write(w,span);
    }
}

static const char *const retry_types[] = {
    [MD_WEB_RETRY_MISSING] = "MISSING",
    [MD_WEB_RETRY_VALUE] = "VALUE",
    [MD_WEB_RETRY_INVALID] = "INVALID",
    [MD_WEB_RETRY_MULTIPLE] = "MULTIPLE",
    [MD_WEB_RETRY_RANGE] = "RANGE"
};

static bool write_retry(MdWriter *w, const MdWebResult *r, const MdWebReceiptPolicy *policy)
{
    int64_t due;
    MdWebRetryHeader type=md_web_retry_observe(r,&due);
    if (type==MD_WEB_RETRY_UNOBSERVED && policy->route_limit) type=md_web_redirect_wait(r,&due);
    if (type == MD_WEB_RETRY_UNOBSERVED) return true;
    if (!policy->rich || !r->final_url[0]) return false;
    md_write(w,",\"Retry-After\":{");
    item(w,"種別",retry_types[type]);
    if (type == MD_WEB_RETRY_VALUE) {
        md_write(w,",");
        item(w,"原値",r->retry_value);
    }
    md_write(w,",\"再開Unix秒\":");
    if (due) {
        char number[24];
        int n = snprintf(number,sizeof number,"%" PRId64,due);
        if (n <= 0 || (size_t)n >= sizeof number) return false;
        md_write(w,number);
    } else md_write(w,"null");
    md_write(w,"}");
    return w->ok;
}

static const char *route_host(const MdWebReceiptPolicy *policy, const char *url)
{
    for (size_t i=0; i<policy->route_host_count; ++i)
        if (md_web_url_allowed(url,policy->route_hosts[i])) return policy->route_hosts[i];
    return NULL;
}

static bool receipt_route(const MdWebResult *r, const char *url, const char *host,
                           const MdWebReceiptPolicy *policy)
{
    if (!policy->route_limit)
        return !r->hop_count && strncmp(r->stage,"redirect-",9u) &&
               (!r->final_url[0] || md_web_same_resource(r->final_url,url,host));
    if (!policy->rich || !policy->route_hosts || !policy->route_host_count ||
        policy->route_host_count>MD_WEB_GRANT_LIMIT || policy->route_limit>MD_WEB_HOP_LIMIT ||
        r->hop_count>policy->route_limit || !route_host(policy,url)) return false;
    if (!r->hop_count) return !r->http_status && !r->final_url[0];
    if (!md_web_same_resource(r->hops[0].url,url,host)) return false;
    const MdWebHop *response=NULL;
    const char *response_host=NULL;
    for (size_t i=0; i<r->hop_count; ++i) {
        const MdWebHop *hop=&r->hops[i];
        const char *grant=route_host(policy,hop->url);
        if (!grant || hop->status>599u || (hop->status && hop->status<200u) ||
            (i+1u<r->hop_count && !md_web_redirect_status(hop->status))) return false;
        for (size_t earlier=0; earlier<i; ++earlier)
            if (md_web_same_resource(r->hops[earlier].url,hop->url,grant)) return false;
        if (hop->status) {
            response=hop;
            response_host=grant;
        }
    }
    if (!response) return !r->http_status && !r->final_url[0];
    return r->http_status==response->status &&
           md_web_same_resource(r->final_url,response->url,response_host);
}

static bool receipt_redirect_wait(const MdWebObservation *o,size_t turn,
                                  const MdWebReceiptPolicy *policy)
{
    const MdWebRetryReference *prior=&o->redirect_wait;
    const MdWebResult *result=&o->response;
    if (!policy->wait_evidence) return !prior->turn;
    if (!policy->route_limit || !policy->rich) return false;
    if (strcmp(result->stage,"redirect-retry")) return !prior->turn;
    if (result->status!=MD_WEB_REDIRECT || !result->hop_count ||
        !md_web_redirect_status(result->hops[result->hop_count-1u].status)) return false;
    int64_t deadline;
    if (md_web_redirect_wait(result,&deadline)!=MD_WEB_RETRY_UNOBSERVED) return !prior->turn;
    int64_t received, checked;
    if (!prior->turn || prior->turn>=turn || prior->due<0 ||
        !md_web_unix_seconds(result->retrieved_at,&received) ||
        !md_web_unix_seconds(prior->checked,&checked) || checked<received ||
        (prior->due && checked>=prior->due)) return false;
    const char *host=route_host(policy,result->location);
    char target[MD_WEB_URL_LIMIT+1];
    if (!host || !md_web_redirect_url(result->final_url,result->location,target) ||
        strcmp(result->location,target)) return false;
    for (size_t i=0;i<result->hop_count;++i)
        if (md_web_same_resource(result->hops[i].url,target,host)) return false;
    return true;
}

static void write_route(MdWriter *w, const MdWebResult *r)
{
    md_write(w,",\"接続経路\":[");
    for (size_t i=0; i<r->hop_count; ++i) {
        const MdWebHop *hop=&r->hops[i];
        md_write(w,i ? ",{" : "{");
        item(w,"URL",hop->url);
        char tail[40];
        int n=snprintf(tail,sizeof tail,",\"HTTP状態\":%u}",hop->status);
        if (n<=0 || (size_t)n>=sizeof tail) { w->ok=false; return; }
        md_write(w,tail);
    }
    md_write(w,"]");
}

static bool write_receipt(MdWriter *w,const MdScope *scope,size_t turn,const char *rid,const char *intent,
                          const char *id,const char *url,const char *host,
                          const MdWebObservation *o,const MdWebReceiptPolicy *policy)
{
    const MdWebResult *r=&o->response;
    md_record_start(w,"作用結果",rid,scope);
    md_write(w,"\"依存\":[{\"役割\":\"作用意図\",");
    item(w,"対象ID",intent);
    md_write(w,"}],\"本体\":{");
    item(w,"手段",MD_WEB_METHOD);
    md_write(w,","); item(w,"作用ID",id);
    md_write(w,","); item(w,"許可ホスト",host);
    md_write(w,","); item(w,"要求URL",url);
    md_write(w,","); item(w,"最終URL",r->final_url);
    md_write(w,","); item(w,"結果状態",policy->rich ? observed_status(o,policy->mode) : md_web_status_label(r->status));
    md_write(w,","); item(w,"取得時点",r->retrieved_at);
    md_write(w,","); item(w,"資料種別",r->media_type);
    char position[128];
    int n = snprintf(position,sizeof(position),",\"HTTP状態\":%u",r->http_status);
    if (n <= 0 || (size_t)n >= sizeof(position)) return false;
    md_write(w,position);
    if (policy->route_limit && (r->hop_count!=1u || (r->http_status>=300u && r->http_status<400u)))
        write_route(w,r);
    if (policy->rich) {
        md_write(w,policy->wait_evidence ? ",\"観測版\":3" : ",\"観測版\":2");
        if (policy->mode != MD_WEB_SOURCE) md_write(w,",\"探索\":true");
        if (policy->mode == MD_WEB_CATALOG) md_write(w,",\"書誌候補\":true");
        if (r->byte_limit && r->byte_limit < MD_WEB_ENTITY_LIMIT) {
            n = snprintf(position,sizeof position,",\"取得上限\":%zu",r->byte_limit);
            if (n < 1 || (size_t)n >= sizeof position) return false;
            md_write(w,position);
        }
        if (policy->metered && r->bytes_read != r->body_size) {
            if (r->body_size || r->bytes_read > (r->byte_limit ? r->byte_limit : MD_WEB_ENTITY_LIMIT)) return false;
            n = snprintf(position,sizeof position,",\"読取済バイト\":%zu",r->bytes_read);
            if (n < 1 || (size_t)n >= sizeof position) return false;
            md_write(w,position);
        }
        observed_metadata(w,&o->content);
    } else md_write(w,",\"情報時点\":null");
    if (!write_retry(w,r,policy)) return false;
    if (o->redirect_wait.turn &&
        !md_web_write_retry_reference(w,&o->redirect_wait,r->location)) return false;
    if (r->stage[0]) {
        md_write(w,",");
        item(w,"取得段階",r->stage);
        n = snprintf(position,sizeof(position),",\"技術コード\":%u",r->system_error);
        if (n <= 0 || (size_t)n >= sizeof(position)) return false;
        md_write(w,position);
    }
    if (r->status == MD_WEB_OK) {
        char evidence[MD_ID_LIMIT+1];
        if (!md_make_id(evidence,"evidence",turn)) return false;
        if (!policy->rich || md_web_has_material(o,policy->mode)) {
            md_write(w,",");
            item(w,"資料ID",evidence);
        }
        n = snprintf(position,sizeof(position),policy->rich ?
                     ",\"受領範囲\":{\"開始\":0,\"終了\":%zu}," :
                     ",\"本文位置\":{\"開始\":0,\"終了\":%zu},",r->body_size);
        if (n <= 0 || (size_t)n >= sizeof(position)) return false;
        md_write(w,position);
        item(w,"内容SHA256",r->content_sha256);
        bool pdf=!strcmp(r->media_type,"application/pdf");
        if (r->body_size > MD_WEB_BODY_LIMIT || pdf) {
            if (!policy->rich && !pdf) return false;
            md_write(w,",\"受領原文分割\":true");
        } else {
            md_write(w,policy->rich ? ",\"受領原文\":" : ",\"本文\":");
            md_quote_n(w,r->body,r->body_size);
        }
        if (policy->rich && policy->mode != MD_WEB_SOURCE &&
            o->interpreted == MD_WEB_OK) candidate_records(w,&o->content);
        if (policy->rich && md_web_has_material(o,policy->mode)) {
            md_write(w,",\"抽出本文\":");
            md_quote_n(w,o->content.text,o->content.text_size);
            md_write(w,",\"原典対応\":");
            md_web_write_spans(w,&o->content);
            if (policy->previous_evidence && policy->previous_hash) {
                md_write(w,",\"比較\":{");
                item(w,"前資料ID",policy->previous_evidence);
                md_write(w,",");
                item(w,"関係",strcmp(policy->previous_hash,r->content_sha256) ? "内容変更" : "同一内容");
                md_write(w,"}");
            }
        }
    }
    md_write(w,"}}");
    return w->ok;
}

char *md_web_receipt_encode(const MdScope *scope,size_t turn,const char *id,
                            const char *url,const char *host,const MdWebObservation *o,
                            const MdWebReceiptPolicy *policy)
{
    const MdWebResult *r=&o->response;
    char rid[MD_ID_LIMIT+1],intent[MD_ID_LIMIT+1];
    if (!result_fields(r) || !receipt_route(r,url,host,policy) ||
        !receipt_redirect_wait(o,turn,policy) ||
        !md_make_id(rid,"web-receipt",turn) || !md_make_id(intent,"judgment",turn)) return NULL;
    char *wire=NULL;
    size_t limit=MD_RECORD_LIMIT;
    for (;;) {
        char *grown=realloc(wire,limit+1u);
        if (!grown) break;
        wire=grown;
        MdWriter w={wire,0,limit+1u,true};
        if (write_receipt(&w,scope,turn,rid,intent,id,url,host,o,policy)) return wire;
        if (w.ok || limit==MD_WEB_RECEIPT_LIMIT) break;
        limit=limit>MD_WEB_RECEIPT_LIMIT/2u ? MD_WEB_RECEIPT_LIMIT : limit*2u;
    }
    free(wire);
    return NULL;
}

static bool receipt_text_is(const MdJson *j,int object,const char *key,const char *text,MdJsonKind kind)
{
    int field=md_json_get(j,object,key);
    size_t size=strlen(text);
    return field>=0 && j->nodes[field].kind==kind &&
           j->nodes[field].text_len==size && !memcmp(j->nodes[field].text,text,size);
}

bool md_web_receipt_parse(MdJson *parsed,const char *wire,char **arena)
{
    size_t size=strlen(wire);
    *arena=NULL;
    if (size<=MD_JSON_LIMIT) return md_json_parse(parsed,wire,size);
    if (size>MD_WEB_RECEIPT_LIMIT || wire[0]!='{' ||
        memchr(wire,'\r',size) || memchr(wire,'\n',size)) return false;
    size_t capacity=size+MD_JSON_NODES*2u+1u;
    char *buffer=malloc(capacity);
    if (!buffer) return false;
    /* The receipt schema needs only the key and value nodes of a bounded
       shallow object. Grow its decoded text storage independently. */
    MdJsonStorage storage={.nodes=parsed->nodes,.arena=buffer,.node_cap=MD_JSON_NODES,
                           .arena_cap=capacity,.byte_cap=MD_WEB_RECEIPT_LIMIT,.depth_limit=8u};
    if (md_json_parse_document_into(&storage,wire,size,NULL)!=MD_JSON_PARSE_OK) {
        free(buffer);
        return false;
    }
    parsed->count=storage.count;
    parsed->used=storage.used;
    int body=md_json_get(parsed,0,"本体");
    if (!receipt_text_is(parsed,0,"版","1",MD_JSON_NUMBER) ||
        !receipt_text_is(parsed,0,"種別","作用結果",MD_JSON_STRING) ||
        body<0 || parsed->nodes[body].kind!=MD_JSON_OBJECT ||
        !receipt_text_is(parsed,body,"手段",MD_WEB_METHOD,MD_JSON_STRING)) {
        free(buffer);
        return false;
    }
    *arena=buffer;
    return true;
}

static bool field_copy(const MdJson *j, int body, const char *name,
                       char *out, size_t cap, size_t *size) {
    int k = md_json_get(j,body,name);
    if (k < 0 || j->nodes[k].kind != MD_JSON_STRING || j->nodes[k].text_len >= cap ||
        memchr(j->nodes[k].text,'\0',j->nodes[k].text_len)) return false;
    memcpy(out,j->nodes[k].text,j->nodes[k].text_len+1);
    if (size) *size = j->nodes[k].text_len;
    return true;
}

static bool restore_source_projection(const MdJson *j,int body,const MdWebResult *response,
                                      MdWebContent *content)
{
    MdWebContent restored={0};
    int spans=md_json_get(j,body,"原典対応");
    if (!field_copy(j,body,"抽出本文",restored.text,sizeof restored.text,&restored.text_size) ||
        !restored.text_size || spans<0 || j->nodes[spans].kind!=MD_JSON_ARRAY) return false;
    bool pdf=!strcmp(response->media_type,"application/pdf");
    for (int row=j->nodes[spans].child; row>=0; row=j->nodes[row].next) {
        unsigned begin,end,text_begin,text_end,page_number=0;
        int page=md_json_get(j,row,"PDFページ");
        if (restored.span_count==MD_WEB_SPAN_LIMIT || j->nodes[row].kind!=MD_JSON_OBJECT ||
            !unsigned_field(j,md_json_get(j,row,"開始"),MD_WEB_ENTITY_LIMIT,&begin) ||
            !unsigned_field(j,md_json_get(j,row,"終了"),MD_WEB_ENTITY_LIMIT,&end) ||
            !unsigned_field(j,md_json_get(j,row,"本文開始"),MD_WEB_BODY_LIMIT,&text_begin) ||
            !unsigned_field(j,md_json_get(j,row,"本文終了"),MD_WEB_BODY_LIMIT,&text_end) ||
            (page>=0 && !unsigned_field(j,page,MD_WEB_SPAN_LIMIT,&page_number)) ||
            begin>=end || end>response->body_size || text_begin>=text_end || text_end>restored.text_size ||
            (pdf ? (page_number!=restored.span_count+1u || begin!=0u || end!=response->body_size) :
                   page_number!=0u))
            return false;
        if (restored.span_count) {
            const MdWebSpan *prior=&restored.spans[restored.span_count-1u];
            if (text_begin<prior->text_end ||
                (pdf ? (begin!=prior->begin || end!=prior->end || page_number!=prior->page_number+1u) :
                       begin<prior->end)) return false;
        }
        restored.spans[restored.span_count++]=(MdWebSpan){begin,end,text_begin,text_end,page_number};
    }
    if (!restored.span_count) return false;
    *content=restored;
    return true;
}

static bool same_source_projection(const MdWebContent *left,const MdWebContent *right)
{
    if (left->text_size!=right->text_size || left->span_count!=right->span_count ||
        memcmp(left->text,right->text,left->text_size)) return false;
    for (size_t i=0; i<left->span_count; ++i) {
        const MdWebSpan *a=&left->spans[i], *b=&right->spans[i];
        if (a->begin!=b->begin || a->end!=b->end ||
            a->text_begin!=b->text_begin || a->text_end!=b->text_end ||
            a->page_number!=b->page_number) return false;
    }
    return true;
}

static bool identity_source_projection(const MdWebContent *content,const MdWebResult *response)
{
    const char *raw=md_web_entity(response);
    if (!strcmp(response->media_type,"application/pdf") || !raw || !content->text_size ||
        content->text_size>response->body_size || content->span_count!=1u ||
        memcmp(content->text,raw,content->text_size)) return false;
    const MdWebSpan *span=&content->spans[0];
    if (span->begin!=0u || span->text_begin!=0u || span->text_end!=content->text_size ||
        span->page_number) return false;
    if (span->end==response->body_size) return content->text_size==response->body_size;
    return !strcmp(response->media_type,"text/plain") && span->end==content->text_size;
}

static bool read_retry(const MdJson *j, int at, MdWebResult *r)
{
    if (at < 0) return true;
    char type[16];
    if (!field_copy(j,at,"種別",type,sizeof type,NULL)) return false;
    for (unsigned i = MD_WEB_RETRY_MISSING; i < sizeof retry_types / sizeof retry_types[0]; ++i) {
        if (strcmp(type,retry_types[i])) continue;
        r->retry_header = (MdWebRetryHeader)i;
        return i != MD_WEB_RETRY_VALUE ||
               field_copy(j,at,"原値",r->retry_value,sizeof r->retry_value,NULL);
    }
    return false;
}

static bool read_route(const MdJson *j, int at, const char *url,
                       const MdWebReceiptPolicy *policy, MdWebResult *r)
{
    if (!policy->route_limit) return at<0;
    if (at<0) {
        size_t bytes=strlen(url);
        if (bytes>MD_WEB_URL_LIMIT) return false;
        memcpy(r->hops[0].url,url,bytes+1u);
        r->hops[0].status=r->http_status;
        r->hop_count=1;
        return true;
    }
    if (j->nodes[at].kind!=MD_JSON_ARRAY) return false;
    for (int row=j->nodes[at].child; row>=0; row=j->nodes[row].next) {
        if (r->hop_count>=MD_WEB_HOP_LIMIT || j->nodes[row].kind!=MD_JSON_OBJECT) return false;
        MdWebHop *hop=&r->hops[r->hop_count];
        if (!field_copy(j,row,"URL",hop->url,sizeof hop->url,NULL) ||
            !unsigned_field(j,md_json_get(j,row,"HTTP状態"),599,&hop->status)) return false;
        ++r->hop_count;
    }
    return true;
}

bool md_web_receipt_decode(const MdScope *scope,size_t turn,const char *id,
                            const char *url,const char *host,const char *wire,const MdJson *j,
                            const MdWebReceiptPolicy *policy,const char *entity,size_t entity_bytes,
                            MdWebObservation *o)
{
    *o = (MdWebObservation){0};
    MdWebResult *r = &o->response;
    r->prioritize_articles = policy->metered && policy->mode == MD_WEB_DISCOVERY;
    int body = md_json_get(j,0,"本体"), http = md_json_get(j,body,"HTTP状態");
    char label[48];
    if (!field_copy(j,body,"結果状態",label,sizeof(label),NULL) ||
        !field_copy(j,body,"最終URL",r->final_url,sizeof(r->final_url),NULL) ||
        !field_copy(j,body,"取得時点",r->retrieved_at,sizeof(r->retrieved_at),NULL) ||
        !field_copy(j,body,"資料種別",r->media_type,sizeof(r->media_type),NULL) ||
        !unsigned_field(j,http,599,&r->http_status) ||
        !read_route(j,md_json_get(j,body,"接続経路"),url,policy,r) ||
        !receipt_route(r,url,host,policy)) return false;
    int budget = md_json_get(j,body,"取得上限");
    if (budget >= 0) {
        unsigned limit;
        if (!unsigned_field(j,budget,MD_WEB_ENTITY_LIMIT-1u,&limit) || !limit) return false;
        r->byte_limit = limit;
    }
    int stage = md_json_get(j,body,"取得段階"), code = md_json_get(j,body,"技術コード");
    if ((stage >= 0 || code >= 0) &&
        (!field_copy(j,body,"取得段階",r->stage,sizeof(r->stage),NULL) ||
         !unsigned_field(j,code,UINT_MAX,&r->system_error))) return false;
    unsigned status = 0;
    while (status < sizeof statuses / sizeof statuses[0] && strcmp(label,statuses[status])) ++status;
    if (policy->rich && (entity || md_json_get(j,body,"受領原文") >= 0)) status = MD_WEB_OK;
    if (status >= sizeof statuses / sizeof statuses[0]) return false;
    r->status = (MdWebStatus)status;
    if (!read_retry(j,md_json_get(j,body,"Retry-After"),r) ||
        !md_web_read_retry_reference(j,body,&o->redirect_wait)) return false;
    if (o->redirect_wait.turn &&
        !field_copy(j,md_json_get(j,body,"再取得判断"),"対象URL",
                    r->location,sizeof r->location,NULL)) return false;
    if (entity) {
        bool pdf=!strcmp(r->media_type,"application/pdf");
        r->extended = (char *)entity;
        r->body_size = entity_bytes;
        if (!entity_bytes || r->body_size > MD_WEB_ENTITY_LIMIT ||
            (!pdf && (!policy->rich || r->body_size <= MD_WEB_BODY_LIMIT ||
                      strlen(entity)!=entity_bytes || memchr(entity,'\0',entity_bytes))) ||
            !field_copy(j,body,"内容SHA256",r->content_sha256,sizeof(r->content_sha256),NULL)) return false;
    } else if (entity_bytes || (r->status == MD_WEB_OK &&
        (!field_copy(j,body,policy->rich ? "受領原文" : "本文",r->body,sizeof(r->body),&r->body_size) ||
         !field_copy(j,body,"内容SHA256",r->content_sha256,sizeof(r->content_sha256),NULL)))) return false;
    r->bytes_read = r->body_size;
    int partial = md_json_get(j,body,"読取済バイト");
    if (partial >= 0) {
        unsigned count;
        if (!policy->metered || r->status == MD_WEB_OK ||
            !unsigned_field(j,partial,(unsigned)(r->byte_limit ? r->byte_limit : MD_WEB_ENTITY_LIMIT),&count) || !count)
            return false;
        r->bytes_read = count;
    }
    const char *final_host=policy->route_limit ?
        md_web_result_host(r,policy->route_hosts,policy->route_host_count) : host;
    md_web_observe(o,final_host ? final_host : host,policy->mode);
    int projected=md_json_get(j,body,"抽出本文"), mapped=md_json_get(j,body,"原典対応");
    if (projected>=0 || mapped>=0) {
        MdWebContent saved={0};
        if (!policy->rich || policy->mode!=MD_WEB_SOURCE || r->status!=MD_WEB_OK ||
            projected<0 || mapped<0 ||
            !restore_source_projection(j,body,r,&saved)) return false;
        if (!same_source_projection(&saved,&o->content)) {
            if (!identity_source_projection(&saved,r)) return false;
            o->content=saved;
            o->interpreted=MD_WEB_OK;
        }
    }
    char *canonical=md_web_receipt_encode(scope,turn,id,url,host,o,policy);
    bool valid=canonical && !strcmp(wire,canonical);
    free(canonical);
    return valid;
}
