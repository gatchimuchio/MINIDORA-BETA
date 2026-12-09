#include "purpose.h"
#include "journal.h"
#include "chat.h"
#include "../input/input.h"
#include "../input/surface.h"
#include "../input/web.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum { PROFILE_BYTES=(MD_PURPOSE_DOCUMENTS+2)*MD_WIRE_CAP };

static bool valid_digest(const char *digest)
{
    if (!digest || strlen(digest)!=64u) return false;
    for (size_t i=0;i<64u;++i) {
        unsigned char c=(unsigned char)digest[i];
        if (!((c>='0'&&c<='9') || (c>='a'&&c<='f') || (c>='A'&&c<='F'))) return false;
    }
    return true;
}

static bool valid_name(const char *name)
{
    size_t n=name?strlen(name):0;
    if (!n || n>96 || !md_utf8_valid(name,n)) return false;
    for (size_t i=0;i<n;++i) {
        unsigned char c=(unsigned char)name[i];
        if (c<128 && !(c>='a'&&c<='z') && !(c>='A'&&c<='Z') &&
            !(c>='0'&&c<='9') && c!='-' && c!='_') return false;
    }
    return true;
}

static char *profile_path(const char *dir,const char *actor,const char *name)
{
    if (!dir || !*dir || !actor || !md_identifier(actor,strlen(actor)) || !valid_name(name)) return NULL;
    char key[MD_ID_LIMIT+98], hash[65];
    size_t a=strlen(actor)+1, b=strlen(name);
    memcpy(key,actor,a); memcpy(key+a,name,b);
    if (!md_artifact_sha256(key,a+b,hash) || strlen(dir)>SIZE_MAX-90) return NULL;
    size_t cap=strlen(dir)+90;
    char *path=malloc(cap);
    if (path) snprintf(path,cap,"%s/profile-%s.jsonl",dir,hash);
    return path;
}

static char *profile_pdf_path(const char *dir,const char *actor,const char *name,const char *bundle_sha256)
{
    if (!valid_digest(bundle_sha256)) return NULL;
    char *base=profile_path(dir,actor,name);
    if (!base) return NULL;
    size_t n=strlen(base);
    if (n<6u || n>SIZE_MAX-66u) { free(base); return NULL; }
    base[n-6u]='\0';
    char *path=malloc(n+66u);
    if (path) snprintf(path,n+66u,"%s-%s.pdfb",base,bundle_sha256);
    free(base);
    return path;
}

bool md_purpose_host(const MdPurpose *p,const char *host)
{
    if (!p) return true;
    if (host) for (size_t i=0;i<p->host_count;++i) if (!strcmp(p->hosts[i],host)) return true;
    return false;
}

static bool host_valid(const char *host)
{
    char url[MD_WEB_HOST_LIMIT+12];
    int n=snprintf(url,sizeof url,"https://%s/",host);
    return n>0 && (size_t)n<sizeof url && md_web_url_allowed(url,host);
}

bool md_purpose_header(const char *actor,const MdPurpose *p,char out[MD_WIRE_CAP])
{
    if (!valid_name(p->name) || !p->count || p->count>MD_PURPOSE_DOCUMENTS ||
        p->host_count>MD_PURPOSE_HOSTS || p->pdf_count>MD_PURPOSE_DOCUMENTS) return false;
    unsigned storage_version=p->storage_version ? p->storage_version : (p->pdf_count ? 2u : 1u);
    if ((storage_version!=1u && storage_version!=2u) || (storage_version==1u && p->pdf_count)) return false;
    size_t q=strlen(p->query);
    if (q && (!md_utf8_valid(p->query,q) || p->query[0]==' ' || p->query[q-1]==' ')) return false;
    for (size_t i=0;i<q;++i) if ((unsigned char)p->query[i]<32) return false;
    for (size_t i=0;i<p->pdf_count;++i) {
        const MdPurposePdfBundle *bundle=&p->pdf[i];
        if (!valid_digest(bundle->original_sha256) || !valid_digest(bundle->bundle_sha256)) return false;
        for (size_t k=0;k<i;++k)
            if (!strcmp(bundle->original_sha256,p->pdf[k].original_sha256) ||
                !strcmp(bundle->bundle_sha256,p->pdf[k].bundle_sha256)) return false;
    }
    MdWriter w={out,0,MD_WIRE_CAP,true};
    char version[2]={(char)('0'+storage_version),'\0'};
    md_write(&w,"{\"版\":"); md_write(&w,version); md_write(&w,",\"種別\":\"用途設定\",\"主体\":");
    md_quote_n(&w,actor,strlen(actor));
    md_write(&w,",\"用途\":"); md_quote_n(&w,p->name,strlen(p->name));
    md_write(&w,",\"操作\":"); md_write(&w,q?"\"語句検索\"":"\"要約\"");
    md_write(&w,",\"検索語\":"); md_quote_n(&w,p->query,q);
    md_write(&w,",\"保存\":"); md_write(&w,p->write_files?"true":"false");
    md_write(&w,",\"WASM\":"); md_write(&w,p->wasm?"true":"false");
    md_write(&w,",\"読取先\":[");
    for (size_t i=0;i<p->host_count;++i) {
        if (!host_valid(p->hosts[i])) return false;
        for (size_t k=0;k<i;++k) if (!strcmp(p->hosts[k],p->hosts[i])) return false;
        if (i) md_write(&w,",");
        md_quote_n(&w,p->hosts[i],strlen(p->hosts[i]));
    }
    md_write(&w,"]");
    if (storage_version==2u) {
        md_write(&w,",\"PDFバンドル\":[");
        for (size_t i=0;i<p->pdf_count;++i) {
            const MdPurposePdfBundle *bundle=&p->pdf[i];
            if (i) md_write(&w,",");
            if (!bundle->size || bundle->size>MD_STRUCTURED_REPORT_LIMIT) return false;
            md_write(&w,"{\"原本SHA256\":"); md_quote_n(&w,bundle->original_sha256,64u);
            md_write(&w,",\"バンドルSHA256\":"); md_quote_n(&w,bundle->bundle_sha256,64u);
            char size[32];
            int n=snprintf(size,sizeof size,",\"バイト数\":%zu",bundle->size);
            if (n<=0 || (size_t)n>=sizeof size) { w.ok=false; return false; }
            md_write(&w,size);
            md_write(&w,"}");
        }
        md_write(&w,"]");
    }
    md_write(&w,"}");
    return w.ok;
}

static bool document_valid(const char *wire,const char *actor,size_t turn,const MdPurpose *profile)
{
    MdJson j;
    MdDocumentView v;
    MdDocumentProjection projection;
    if (!md_json_parse(&j,wire,strlen(wire)) || !md_document_read(&j,&v) ||
        (v.projection>=0 && !md_document_projection_read(&j,v.projection,&projection))) return false;
    if (v.external_text_bytes) {
        const MdPurposePdfBundle *source;
        MdPdfPage page;
        if (v.projection<0 || !md_purpose_pdf_source(profile,&projection,&source,&page)) return false;
    }
    MdScope scope={0};
    memcpy(scope.actor,actor,strlen(actor)+1);
    memcpy(scope.conversation,"profile",8);
    MdInput input;
    return md_input_prepare_document(&scope,turn,v.label->text,v.source ? v.source->text : NULL,
                                     v.text->text,v.text->text_len,v.projection>=0?&projection:NULL,MD_INPUT_LEGACY,&input)==MD_OK &&
           !strcmp(wire,input.request);
}

static bool string_value(const MdJson *j,int at,char *out,size_t cap)
{
    if (at<0 || j->nodes[at].kind!=MD_JSON_STRING || j->nodes[at].text_len>=cap ||
        strlen(j->nodes[at].text)!=j->nodes[at].text_len) return false;
    memcpy(out,j->nodes[at].text,j->nodes[at].text_len+1);
    return true;
}

static bool size_value(const MdJson *j,int at,size_t limit,size_t *value)
{
    if (at<0 || j->nodes[at].kind!=MD_JSON_NUMBER || !j->nodes[at].text_len) return false;
    size_t result=0;
    for (size_t i=0;i<j->nodes[at].text_len;++i) {
        unsigned char c=(unsigned char)j->nodes[at].text[i];
        if (c<'0' || c>'9') return false;
        size_t digit=(size_t)(c-'0');
        if (digit>limit || result>(limit-digit)/10u) return false;
        result=result*10u+digit;
    }
    *value=result;
    return true;
}

static bool parse_metadata(const char *wire,const char *actor,const char *name,MdPurpose *p)
{
    MdJson j;
    if (!md_json_parse(&j,wire,strlen(wire))) return false;
    int version=md_json_get(&j,0,"版");
    if (version<0 || j.nodes[version].kind!=MD_JSON_NUMBER ||
        (strcmp(j.nodes[version].text,"1") && strcmp(j.nodes[version].text,"2"))) return false;
    p->storage_version=(unsigned)(j.nodes[version].text[0]-'0');
    if (
        !string_value(&j,md_json_get(&j,0,"用途"),p->name,sizeof p->name) || (name && strcmp(p->name,name)) ||
        !string_value(&j,md_json_get(&j,0,"検索語"),p->query,sizeof p->query)) return false;
    int write=md_json_get(&j,0,"保存"), wasm=md_json_get(&j,0,"WASM"), hosts=md_json_get(&j,0,"読取先");
    if (write<0 || wasm<0 || hosts<0 || j.nodes[hosts].kind!=MD_JSON_ARRAY) return false;
    p->write_files=j.nodes[write].kind==MD_JSON_TRUE;
    p->wasm=j.nodes[wasm].kind==MD_JSON_TRUE;
    for (int i=j.nodes[hosts].child;i>=0;i=j.nodes[i].next) {
        if (p->host_count>=MD_PURPOSE_HOSTS ||
            !string_value(&j,i,p->hosts[p->host_count],sizeof p->hosts[0])) return false;
        ++p->host_count;
    }
    int pdfs=md_json_get(&j,0,"PDFバンドル");
    if (p->storage_version==1u) {
        if (pdfs>=0) return false;
    } else {
        if (pdfs<0 || j.nodes[pdfs].kind!=MD_JSON_ARRAY) return false;
        for (int i=j.nodes[pdfs].child;i>=0;i=j.nodes[i].next) {
            MdPurposePdfBundle *bundle;
            if (p->pdf_count>=MD_PURPOSE_DOCUMENTS) return false;
            bundle=&p->pdf[p->pdf_count];
            if (!string_value(&j,md_json_get(&j,i,"原本SHA256"),bundle->original_sha256,
                              sizeof bundle->original_sha256) ||
                !string_value(&j,md_json_get(&j,i,"バンドルSHA256"),bundle->bundle_sha256,
                              sizeof bundle->bundle_sha256) ||
                !size_value(&j,md_json_get(&j,i,"バイト数"),MD_STRUCTURED_REPORT_LIMIT,&bundle->size) ||
                !bundle->size ||
                !valid_digest(bundle->original_sha256) || !valid_digest(bundle->bundle_sha256)) return false;
            ++p->pdf_count;
        }
    }
    char expected[MD_WIRE_CAP];
    return md_purpose_header(actor,p,expected) && !strcmp(expected,wire);
}

void md_purpose_release(MdPurpose *p)
{
    if (!p) return;
    for (size_t i=0;i<p->pdf_count && i<MD_PURPOSE_DOCUMENTS;++i)
        if (p->pdf[i].owned) free((void *)p->pdf[i].data);
    memset(p,0,sizeof *p);
}

bool md_purpose_add_pdf(MdPurpose *p,const void *data,size_t bytes,const char *original_sha256)
{
    MdPdfBundle parsed;
    char digest[65];
    if (!p || !data || !bytes || bytes>MD_STRUCTURED_REPORT_LIMIT || !valid_digest(original_sha256) ||
        !md_pdf_bundle_read(data,bytes,&parsed) || strcmp(parsed.sha256,original_sha256) ||
        !md_artifact_sha256(data,bytes,digest)) return false;
    for (size_t i=0;i<p->pdf_count;++i) {
        if (!strcmp(p->pdf[i].original_sha256,original_sha256))
            return !strcmp(p->pdf[i].bundle_sha256,digest) && p->pdf[i].size==bytes;
    }
    if (p->pdf_count>=MD_PURPOSE_DOCUMENTS) return false;
    MdPurposePdfBundle *bundle=&p->pdf[p->pdf_count++];
    bundle->data=data;
    bundle->size=bytes;
    memcpy(bundle->original_sha256,original_sha256,65u);
    memcpy(bundle->bundle_sha256,digest,65u);
    p->storage_version=2u;
    return true;
}

bool md_purpose_pdf_source(const MdPurpose *p,const MdDocumentProjection *projection,
                           const MdPurposePdfBundle **source,MdPdfPage *page)
{
    if (!p || !projection || !projection->sha256 || !projection->page_number ||
        !projection->external_text_bytes || projection->external_text_bytes<=MD_DOCUMENT_LIMIT ||
        projection->external_text_bytes>MD_PDF_TEXT_LIMIT || !source || !page) return false;
    for (size_t i=0;i<p->pdf_count;++i) {
        const MdPurposePdfBundle *candidate=&p->pdf[i];
        if (!candidate->data || strcmp(candidate->original_sha256,projection->sha256)) continue;
        MdPdfBundle bundle;
        MdPdfPage selected;
        if (!md_pdf_bundle_read(candidate->data,candidate->size,&bundle) ||
            strcmp(bundle.sha256,projection->sha256) || projection->page_number>bundle.count ||
            !md_pdf_bundle_page(&bundle,projection->page_number-1u,&selected) ||
            selected.bytes!=projection->external_text_bytes ||
            selected.projection.page_number!=projection->page_number ||
            selected.projection.page_count!=projection->page_count ||
            selected.projection.page_status!=projection->page_status) return false;
        *source=candidate;
        *page=selected;
        return true;
    }
    return false;
}

bool md_purpose_verify(const char *actor,const char *header,const char *expected,MdPurpose *p)
{
    MdPurpose *metadata=calloc(1,sizeof *metadata);
    char canonical[MD_WIRE_CAP];
    if (!metadata) return false;
    if (!header || !expected || !p || p->count>MD_PURPOSE_DOCUMENTS ||
        !parse_metadata(header,actor,NULL,metadata) || metadata->pdf_count!=p->pdf_count) {
        free(metadata);
        return false;
    }
    for (size_t i=0;i<p->pdf_count;++i)
        if (p->pdf[i].size!=metadata->pdf[i].size ||
            strcmp(p->pdf[i].original_sha256,metadata->pdf[i].original_sha256) ||
            strcmp(p->pdf[i].bundle_sha256,metadata->pdf[i].bundle_sha256)) {
            free(metadata);
            return false;
        }
    memcpy(p->name,metadata->name,sizeof p->name);
    memcpy(p->query,metadata->query,sizeof p->query);
    memcpy(p->hosts,metadata->hosts,sizeof p->hosts);
    p->host_count=metadata->host_count;
    p->write_files=metadata->write_files;
    p->wasm=metadata->wasm;
    p->storage_version=metadata->storage_version;
    free(metadata);
    if (!md_purpose_header(actor,p,canonical) || strcmp(canonical,header)) return false;
    char *payload=malloc(PROFILE_BYTES);
    if (!payload) return false;
    size_t used=0;
    for (size_t i=0;i<=p->count;++i) {
        const char *line=i?p->documents[i-1]:header;
        size_t n=strlen(line);
        memcpy(payload+used,line,n); used+=n; payload[used++]='\n';
    }
    bool ok=md_artifact_sha256(payload,used,p->version) && !strcmp(expected,p->version);
    free(payload);
    return ok;
}

static bool pdf_footer(const MdPurposePdfBundle *bundle,char footer[96],size_t *length)
{
    int n=snprintf(footer,96,"{\"SHA256\":\"%s\"}",bundle->bundle_sha256);
    if (n<=0 || n>=96 || !valid_digest(bundle->bundle_sha256)) return false;
    *length=(size_t)n;
    return true;
}

static bool purpose_pdf_matches_file(const char *path,const MdPurposePdfBundle *bundle)
{
    char footer[96];
    size_t footer_bytes=0, file_bytes=0;
    if (!pdf_footer(bundle,footer,&footer_bytes) || bundle->size>MD_STRUCTURED_REPORT_LIMIT-footer_bytes-1u)
        return false;
    char *existing=md_journal_read_snapshot(path,bundle->size+footer_bytes+1u,&file_bytes);
    bool matches=existing && file_bytes==bundle->size+footer_bytes+1u &&
        !memcmp(existing,bundle->data,bundle->size) &&
        !memcmp(existing+bundle->size,footer,footer_bytes) && existing[file_bytes-1u]=='\n';
    free(existing);
    return matches;
}

static bool purpose_pdf_store(const char *dir,const char *actor,const char *name,
                              const MdPurposePdfBundle *bundle)
{
    char *path=profile_pdf_path(dir,actor,name,bundle->bundle_sha256);
    char footer[96];
    size_t footer_bytes=0;
    char digest[65];
    MdPdfBundle parsed;
    if (!path || !bundle->data || !bundle->size ||
        !pdf_footer(bundle,footer,&footer_bytes) ||
        bundle->size>MD_STRUCTURED_REPORT_LIMIT-footer_bytes-1u ||
        !md_artifact_sha256(bundle->data,bundle->size,digest) || strcmp(digest,bundle->bundle_sha256) ||
        !md_pdf_bundle_read(bundle->data,bundle->size,&parsed) ||
        strcmp(parsed.sha256,bundle->original_sha256)) { free(path); return false; }
    bool ok=md_journal_publish_snapshot(path,(const char *)bundle->data,bundle->size,footer) ||
            purpose_pdf_matches_file(path,bundle);
    free(path);
    return ok;
}

static bool purpose_pdf_load(const char *dir,const char *actor,const char *name,
                             MdPurposePdfBundle *bundle)
{
    char *path=profile_pdf_path(dir,actor,name,bundle->bundle_sha256);
    char footer[96];
    size_t footer_bytes=0, file_bytes=0;
    if (!path || !pdf_footer(bundle,footer,&footer_bytes) || !bundle->size ||
        bundle->size>MD_STRUCTURED_REPORT_LIMIT-footer_bytes-1u) { free(path); return false; }
    char *data=md_journal_read_snapshot(path,bundle->size+footer_bytes+1u,&file_bytes);
    free(path);
    if (!data || file_bytes<=footer_bytes+1u || data[file_bytes-1u]!='\n') { free(data); return false; }
    size_t bytes=file_bytes-footer_bytes-1u;
    char digest[65];
    MdPdfBundle parsed;
    bool ok=bytes==bundle->size && bytes<=MD_STRUCTURED_REPORT_LIMIT &&
        !memcmp(data+bytes,footer,footer_bytes) &&
        md_artifact_sha256(data,bytes,digest) && !strcmp(digest,bundle->bundle_sha256) &&
        md_pdf_bundle_read(data,bytes,&parsed) && !strcmp(parsed.sha256,bundle->original_sha256);
    if (!ok) { free(data); return false; }
    bundle->data=data;
    bundle->size=bytes;
    bundle->owned=true;
    return true;
}

bool md_purpose_load(const char *dir,const char *actor,const char *name,MdPurpose *p)
{
    char *path=profile_path(dir,actor,name);
    if (!p || !path) { free(path); return false; }
    size_t size=0;
    char *data=md_journal_read_snapshot(path,PROFILE_BYTES,&size);
    free(path);
    if (!data || size<90 || data[size-1]!='\n' || memchr(data,0,size)) { free(data); return false; }
    memset(p,0,sizeof *p);
    data[size-1]='\0';
    char *last=strrchr(data,'\n'), *first=strchr(data,'\n');
    char expected[96];
    bool ok=last && first && first<last && md_artifact_sha256(data,(size_t)(last-data)+1,p->version);
    if (ok) {
        snprintf(expected,sizeof expected,"{\"SHA256\":\"%s\"}",p->version);
        ok=!strcmp(last+1,expected);
    }
    if (ok) {
        *first='\0';
        ok=parse_metadata(data,actor,name,p);
        for (char *start=first+1;ok && start<=last;) {
            char *end=strchr(start,'\n');
            if (!end || end>last || end-start>=MD_WIRE_CAP || p->count>=MD_PURPOSE_DOCUMENTS) { ok=false; break; }
            *end='\0';
            memcpy(p->documents[p->count++],start,(size_t)(end-start)+1);
            start=end+1;
        }
    }
    if (ok) {
        for (size_t i=0;ok && i<p->pdf_count;++i)
            ok=purpose_pdf_load(dir,actor,name,&p->pdf[i]);
        for (size_t i=0;ok && i<p->count;++i)
            ok=document_valid(p->documents[i],actor,i+1u,p);
    }
    free(data);
    if (!ok) md_purpose_release(p);
    return ok;
}

bool md_purpose_save(const char *dir,const char *actor,MdPurpose *p)
{
    if (!p || p->count>MD_PURPOSE_DOCUMENTS || p->pdf_count>MD_PURPOSE_DOCUMENTS) return false;
    if (!p->storage_version) p->storage_version=p->pdf_count ? 2u : 1u;
    if (p->pdf_count) p->storage_version=2u;
    char header[MD_WIRE_CAP];
    char *path=p ? profile_path(dir,actor,p->name) : NULL;
    if (!path || !md_purpose_header(actor,p,header)) { free(path); return false; }
    char *data=malloc(PROFILE_BYTES);
    size_t used=0;
    bool ok=data!=NULL;
    for (size_t i=0;ok && i<=p->count;++i) {
        const char *line=i ? p->documents[i-1] : header;
        size_t n=strlen(line);
        if (i && !document_valid(line,actor,i,p)) { ok=false; break; }
        memcpy(data+used,line,n);
        used+=n;
        data[used++]='\n';
    }
    for (size_t i=0;ok && i<p->pdf_count;++i)
        ok=purpose_pdf_store(dir,actor,p->name,&p->pdf[i]);
    char footer[96];
    if (ok) ok=md_artifact_sha256(data,used,p->version);
    if (ok) {
        snprintf(footer,sizeof footer,"{\"SHA256\":\"%s\"}",p->version);
        if (!md_journal_publish_snapshot(path,data,used,footer)) {
            size_t n=0, tail=strlen(footer);
            char *prior=md_journal_read_snapshot(path,PROFILE_BYTES,&n);
            ok=prior && n==used+tail+1 && !memcmp(prior,data,used) &&
               !memcmp(prior+used,footer,tail) && prior[n-1]=='\n';
            free(prior);
        }
    }
    free(data); free(path);
    return ok;
}

static bool select_passages(const char *text,size_t n,const char *query,MdChatResult *found)
{
    size_t q=strlen(query);
    if (!q) {
        MdChatStatus selected=md_chat_select(MD_CHAT_SUMMARY,text,n,0,n,NULL,0,3,found);
        return selected==MD_CHAT_FOUND || selected==MD_CHAT_NOT_FOUND;
    }
    for (size_t begin=0;begin<n;) {
        size_t end=begin; while (end<n && text[end]!='\n') ++end;
        const char *hit=strstr(text+begin,query);
        if (hit && (size_t)(hit-text)+q<=end) {
            if (found->count==MD_CHAT_RESULT_LIMIT) { found->more=true; break; }
            found->spans[found->count++]=(MdChatSpan){begin,end};
        }
        begin=end+1;
    }
    return true;
}

bool md_purpose_review(const MdPurpose *p,const char *const *ids,MdWriter *w)
{
    md_write(w,"{\"種別\":\"JSON\",\"値\":{\"用途\":"); md_quote_n(w,p->name,strlen(p->name));
    md_write(w,",\"用途版\":"); md_quote_n(w,p->version,64);
    md_write(w,",\"検索語\":"); md_quote_n(w,p->query,strlen(p->query));
    md_write(w,",\"資料\":[");
    for (size_t k=0;k<p->count;++k) {
        MdJson saved; MdDocumentView doc; MdDocumentProjection projection={0};
        if (!md_json_parse(&saved,p->documents[k],strlen(p->documents[k])) ||
            !md_document_read(&saved,&doc)) return false;
        const char *text=doc.text->text;
        size_t text_bytes=doc.text->text_len;
        if (doc.external_text_bytes) {
            const MdPurposePdfBundle *source;
            MdPdfPage page;
            if (doc.projection<0 ||
                !md_document_projection_read(&saved,doc.projection,&projection) ||
                !md_purpose_pdf_source(p,&projection,&source,&page)) return false;
            text=page.text;
            text_bytes=page.bytes;
        }
        char sha[65];
        MdChatResult found={0};
        if (!md_artifact_sha256(text,text_bytes,sha) || !select_passages(text,text_bytes,p->query,&found))
            return false;
        if (k) md_write(w,",");
        md_write(w,"{\"資料ID\":"); md_quote_n(w,ids[k],strlen(ids[k]));
        md_write(w,",\"名称\":"); md_quote_n(w,doc.label->text,doc.label->text_len);
        md_write(w,",\"SHA256\":"); md_quote_n(w,sha,64);
        if (doc.external_text_bytes) {
            char page_number[32];
            int n=snprintf(page_number,sizeof page_number,"%zu",projection.page_number);
            if (n<=0 || (size_t)n>=sizeof page_number) { w->ok=false; return false; }
            md_write(w,",\"原本SHA256\":"); md_quote_n(w,projection.sha256,strlen(projection.sha256));
            md_write(w,",\"ページ\":"); md_write(w,page_number);
        }
        md_write(w,",\"抜粋\":[");
        for (size_t i=0;i<found.count;++i) {
            size_t begin=found.spans[i].begin,end=found.spans[i].end,line=1;
            for (size_t a=0;a<begin;++a) if (text[a]=='\n') ++line;
            char span[110];
            snprintf(span,sizeof span,"%s{\"行\":%zu,\"開始\":%zu,\"終了\":%zu,\"本文\":",i?",":"",line,begin,end);
            md_write(w,span); md_quote_n(w,text+begin,end-begin); md_write(w,"}");
        }
        md_write(w,found.more?"],\"続き\":true}":"],\"続き\":false}");
    }
    md_write(w,"]}}");
    return w->ok;
}

/* Keep profile control explicit and reuse the shared document grammar for prose. */
bool md_purpose_request(const char *text)
{
    if (!text) return false;
    char command[32];
    size_t n=0;
    for (const unsigned char *p=(const unsigned char *)text;*p;++p) {
        if (*p==' ' || *p=='\t') continue;
        if (n+1>=sizeof command) { n=0; break; }
        command[n++]=(char)(*p>='A'&&*p<='Z'? *p+32:*p);
    }
    command[n]='\0';
    if (!strcmp(command,"/profilerun")) return true;

    size_t bytes=strlen(text);
    MdSurfaceDocument request={0};
    if (!bytes || bytes>MD_TEXT_LIMIT || !md_surface_parse_chat(text,bytes,&request) || !request.count)
        return false;
    for (size_t i=0;i<request.count;++i)
        if (request.clauses[i].kind!=MD_SURFACE_DOCUMENT) return false;
    return true;
}
