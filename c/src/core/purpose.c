#include "purpose.h"
#include "journal.h"
#include "chat.h"
#include "../input/input.h"
#include "../input/web.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum { PROFILE_BYTES=(MD_PURPOSE_DOCUMENTS+2)*MD_WIRE_CAP };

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
        p->host_count>MD_PURPOSE_HOSTS) return false;
    size_t q=strlen(p->query);
    if (q && (!md_utf8_valid(p->query,q) || p->query[0]==' ' || p->query[q-1]==' ')) return false;
    for (size_t i=0;i<q;++i) if ((unsigned char)p->query[i]<32) return false;
    MdWriter w={out,0,MD_WIRE_CAP,true};
    md_write(&w,"{\"版\":1,\"種別\":\"用途設定\",\"主体\":"); md_quote_n(&w,actor,strlen(actor));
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
    md_write(&w,"]}");
    return w.ok;
}

static bool document_valid(const char *wire,const char *actor,size_t turn)
{
    MdJson j;
    MdDocumentView v;
    MdDocumentProjection projection;
    if (!md_json_parse(&j,wire,strlen(wire)) || !md_document_read(&j,&v) ||
        (v.projection>=0 && !md_document_projection_read(&j,v.projection,&projection))) return false;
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

static bool parse_metadata(const char *wire,const char *actor,const char *name,MdPurpose *p)
{
    MdJson j;
    if (!md_json_parse(&j,wire,strlen(wire)) ||
        !string_value(&j,md_json_get(&j,0,"用途"),p->name,sizeof p->name) || strcmp(p->name,name) ||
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
    char expected[MD_WIRE_CAP];
    return md_purpose_header(actor,p,expected) && !strcmp(expected,wire);
}

bool md_purpose_verify(const char *actor,const char *header,const char *expected,MdPurpose *p)
{
    MdJson j;
    char name[97];
    if (!md_json_parse(&j,header,strlen(header)) ||
        !string_value(&j,md_json_get(&j,0,"用途"),name,sizeof name) ||
        !parse_metadata(header,actor,name,p)) return false;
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
        for (char *start=first+1;ok && start<=last;) {
            char *end=strchr(start,'\n');
            if (!end || end>last || end-start>=MD_WIRE_CAP || p->count>=MD_PURPOSE_DOCUMENTS) { ok=false; break; }
            *end='\0';
            ok=document_valid(start,actor,p->count+1);
            if (ok) memcpy(p->documents[p->count++],start,(size_t)(end-start)+1);
            start=end+1;
        }
        if (ok) ok=parse_metadata(data,actor,name,p);
    }
    free(data);
    return ok;
}

bool md_purpose_save(const char *dir,const char *actor,MdPurpose *p)
{
    char header[MD_WIRE_CAP];
    char *path=p ? profile_path(dir,actor,p->name) : NULL;
    if (!path || !md_purpose_header(actor,p,header)) { free(path); return false; }
    char *data=malloc(PROFILE_BYTES);
    size_t used=0;
    bool ok=data!=NULL;
    for (size_t i=0;ok && i<=p->count;++i) {
        const char *line=i ? p->documents[i-1] : header;
        size_t n=strlen(line);
        if (i && !document_valid(line,actor,i)) { ok=false; break; }
        memcpy(data+used,line,n);
        used+=n;
        data[used++]='\n';
    }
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

static bool select_passages(const MdDocumentView *doc,const char *query,MdChatResult *found)
{
    const char *text=doc->text->text;
    size_t n=doc->text->text_len, q=strlen(query);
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
        MdJson saved; MdDocumentView doc;
        if (!md_json_parse(&saved,p->documents[k],strlen(p->documents[k])) ||
            !md_document_read(&saved,&doc)) return false;
        const char *text=doc.text->text;
        char sha[65];
        MdChatResult found={0};
        if (!md_artifact_sha256(text,doc.text->text_len,sha) || !select_passages(&doc,p->query,&found))
            return false;
        if (k) md_write(w,",");
        md_write(w,"{\"資料ID\":"); md_quote_n(w,ids[k],strlen(ids[k]));
        md_write(w,",\"名称\":"); md_quote_n(w,doc.label->text,doc.label->text_len);
        md_write(w,",\"SHA256\":"); md_quote_n(w,sha,64);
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

/* A bounded document request grammar; arbitrary instructions remain chat. */
bool md_purpose_request(const char *text)
{
    if (!text) return false;
    char compact[192];
    size_t n=0;
    for (const unsigned char *p=(const unsigned char *)text;*p;++p) {
        if (*p==' ' || *p=='\t') continue;
        if (n+1>=sizeof compact) return false;
        compact[n++]=(char)(*p>='A'&&*p<='Z'? *p+32:*p);
    }
    compact[n]='\0';
    if (!strcmp(compact,"/profilerun")) return true;
    const char *const subject[]={"用途の","設定した","選択した","保存した"};
    const char *const object[]={"資料","文書","添付資料"};
    const char *const verb[]={"を確認して","を読んで","を調べて"};
    for (size_t i=0;i<sizeof subject/sizeof *subject;++i) {
        size_t a=strlen(subject[i]); if (strncmp(compact,subject[i],a)) continue;
        for (size_t j=0;j<sizeof object/sizeof *object;++j) {
            size_t b=strlen(object[j]); if (strncmp(compact+a,object[j],b)) continue;
            for (size_t k=0;k<sizeof verb/sizeof *verb;++k) {
                size_t c=strlen(verb[k]); if (strncmp(compact+a+b,verb[k],c)) continue;
                const char *tail=compact+a+b+c;
                if (!strncmp(tail,"ください",strlen("ください"))) tail+=strlen("ください");
                return !*tail || !strcmp(tail,"。");
            }
        }
    }
    const char *v=compact;
    if (!strncmp(v,"review",6)) v+=6; else if (!strncmp(v,"check",5)) v+=5;
    else if (!strncmp(v,"read",4)) v+=4; else return false;
    if (!strncmp(v,"the",3)) v+=3;
    if (!strncmp(v,"saved",5)) v+=5;
    if (strncmp(v,"profile",7)) return false;
    v+=7;
    return !strcmp(v,"documents") || !strcmp(v,"documents.") || !strcmp(v,"document") || !strcmp(v,"document.");
}
