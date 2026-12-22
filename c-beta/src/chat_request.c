/* SPDX-License-Identifier: Apache-2.0 */
#include "chat_internal.h"
static bool at(const char *s,const char *p){while(*p){if(!*s||tolower((unsigned char)*s++)!=tolower((unsigned char)*p++))return false;}return true;}
static const char *find_ci(const char *s,const char *p){for(;*s;s++)if(at(s,p))return s;return NULL;}
static bool ends(const char *s,const char *p){size_t a=strlen(s),b=strlen(p);return a>=b&&at(s+a-b,p);}
static void trim_end(char *s){
    size_t n=strlen(s);while(n&&(isspace((unsigned char)s[n-1])||s[n-1]=='.'||s[n-1]=='!'||s[n-1]=='?'))s[--n]=0;
    if(n>=3&&(!strcmp(s+n-3,"。")||!strcmp(s+n-3,"！")||!strcmp(s+n-3,"？")))s[n-3]=0;
}
void request_free(RequestPlan *p){free(p->topic);free(p->source);*p=(RequestPlan){0};}
static const char *body_start(const char *s){
    const char *a=strchr(s,':'),*b=strstr(s,"："),*c=strstr(s,"\n\n");
    const char *v=a;size_t w=1;
    if(b&&(!v||b<v)){v=b;w=3;}
    if(c&&(!v||c<v)){v=c;w=2;}
    return v?v+w:NULL;
}
static bool has_any(const char *s,const char *const *w,size_t n){for(size_t i=0;i<n;i++)if(chat_contains(s,w[i]))return true;return false;}
static char *topic_after(const char *s,const char *const *markers,size_t n){
    const char *a=NULL;size_t width=0;
    for(size_t i=0;i<n;i++){const char *x=find_ci(s,markers[i]);if(x&&(!a||x<a)){a=x;width=strlen(markers[i]);}}
    if(!a)return NULL;
    a+=width;
    const char *end=a+strlen(a);const char *const tails[]={" in bullet"," as a table"," for beginners"," for children"," in simple"," in plain"," in detail"," briefly","。","、","\n",";","."};
    for(size_t i=0;i<sizeof(tails)/sizeof(*tails);i++){const char *x=find_ci(a,tails[i]);if(x&&x<end)end=x;}
    char *raw=chat_slice(a,(size_t)(end-a)),*v=raw?chat_trim(raw):NULL;free(raw);if(v)trim_end(v);
    return v;
}
static char *topic_before(const char *s,const char *const *markers,size_t n){
    const char *a=NULL;
    for(size_t i=0;i<n;i++){const char *x=strstr(s,markers[i]);if(x&&(!a||x<a))a=x;}
    if(!a)return NULL;
    char *raw=chat_slice(s,(size_t)(a-s)),*v=raw?chat_trim(raw):NULL;free(raw);if(v)trim_end(v);return v;
}
static bool explicit_request(const char *s){
    const char *const head[]={"write ","draft ","compose ","create ","generate ","prepare ","rewrite ","summarize ","produce ","turn ","make ","organize ","format ","give me a ","give me an "};
    for(size_t i=0;i<sizeof(head)/sizeof(*head);i++)if(at(s,head[i]))return true;
    const char *const tail[]={"を書いて","を作って","を作成して","に書き直して","にまとめて","をまとめて","を要約して","に要約して","を生成して","を執筆して","表にして","表に整理して","箇条書きにして"};
    for(size_t i=0;i<sizeof(tail)/sizeof(*tail);i++)if(chat_contains(s,tail[i]))return true;
    return false;
}
bool request_parse(const Knowledge *k,const char *input,RequestPlan *p){
    *p=(RequestPlan){0};p->kind=R_UNSUPPORTED;
    char *trimmed=chat_trim(input);if(!trimmed)return false;
    char *s=trimmed;
    if(at(s,"please "))s+=7;
    if(at(s,"could you "))s+=10;
    else if(at(s,"can you "))s+=8;
    if(at(s,"please "))s+=7;
    const char *body=body_start(s);
    /* The delimiter separates control text from supplied content. Quoted
       source and the rest of a colon-delimited source remain literal. */
    size_t h=body?(size_t)(body-s):strlen(s);
    if(h>CHAT_TEXT_MAX){p->english=chat_is_english(s);free(trimmed);return true;}
    char *head=chat_slice(s,h);if(!head){free(trimmed);return false;}
    p->english=chat_is_english(head);
    if(!explicit_request(head)){free(head);free(trimmed);return true;}
    p->handled=true;
    const char *const bulletin[]={"箇条書き","bullet points","bullet list","bulleted list"};
    const char *const tables[]={"表形式","表にして","表に整理して","as a table","in a table","into a table","table format"};
    const char *const brief[]={"簡潔","短く","brief","concise","short"};
    p->layout=has_any(head,tables,sizeof(tables)/sizeof(*tables))?R_TABLE:has_any(head,bulletin,4)?R_BULLETS:R_PARAGRAPHS;
    p->brief=has_any(head,brief,5);
    const char *const summary[]={"summary","summarize","要約","まとめて"};
    const char *const rewrite[]={"rewrite","rephrase","書き直","言い換え","文章にして","文章を整え"};
    const char *const exposition[]={"article","overview","report","briefing","explanation","introduction","essay","記事","概要","解説","説明文","紹介文","報告文","報告書"};
    if(body&&p->layout!=R_PARAGRAPHS&&!has_any(head,summary,4))p->kind=R_SOURCE_REWRITE;
    else if(body&&has_any(head,summary,4))p->kind=R_SOURCE_SUMMARY;
    else if(body&&(has_any(head,rewrite,6)||has_any(head,exposition,sizeof(exposition)/sizeof(*exposition))))p->kind=R_SOURCE_REWRITE;
    else if(!body&&has_any(head,exposition,sizeof(exposition)/sizeof(*exposition)))p->kind=R_EXPOSITION;
    else if(!body&&has_any(head,summary,4)){
        /* A summary of an unsupplied document cannot be replaced with a
         * world-knowledge lookup. */
        p->kind=R_SOURCE_SUMMARY;p->missing=true;
    }
    if(p->kind==R_SOURCE_SUMMARY||p->kind==R_SOURCE_REWRITE){
        if(body)p->source=chat_trim(body);
        if(!p->source||!*p->source)p->missing=true;
    }else if(p->kind==R_EXPOSITION){
        const char *const en_markers[]={" about "," on "," of "," explaining "};
        const char *const ja_markers[]={"について","に関する","の概要","の解説","の紹介","の説明文","の記事","の報告"};
        p->topic=p->english?topic_after(head,en_markers,4):topic_before(head,ja_markers,8);
        if(!p->topic||!*p->topic)p->missing=true;
        else{
            char *subject=p->topic;
            if(p->english&&at(subject,"the "))subject+=4;
            const char *canonical=kb_alias(k,"entity",subject);bool known=false;
            for(size_t i=0;i<k->count;i++)if(chat_equal(k->facts[i].subject,canonical))known=true;
            if(!known)p->missing=true;
            else if(!chat_text(&p->topic,canonical)){free(head);free(trimmed);request_free(p);return false;}
        }
    }
    /* Do not declare arbitrary compound requests fulfilled. These are
       recognized as conditions, not silently dropped formatting wishes. */
    const char *const strict[]={"exactly ","at least ","less than ","more than ","no more than ","without using ","do not use ","must contain"," must include","以内","以上","以下","文字で","語で","必ず","禁止","含めて"};
    p->unsupported_constraint=has_any(head,strict,sizeof(strict)/sizeof(*strict));
    free(head);free(trimmed);return true;
}
/* Source cells preserve all assertions, including unresolved text. Parsed
 * attributes are an optional view, not newly asserted world knowledge. */
static bool table_cell(ChatBuf *out,const char *s){
    for(;*s;s++){
        if(*s=='|'||*s=='\\'){if(!cb_add(out,"\\"))return false;}
        if(*s=='\r'||*s=='\n'){if(!cb_add(out," "))return false;}
        else {char ch[]={*s,0};if(!cb_add(out,ch))return false;}
    }
    return true;
}
static bool source_table(const RequestPlan *p,ChatBuf *out){
    char **parts=calloc(CHAT_DOCUMENT_SEGMENTS,sizeof(*parts));if(!parts)return false;
    size_t n=lang_sentences(p->source,parts,CHAT_DOCUMENT_SEGMENTS);bool ok=n>0;
    if(ok)ok=cb_add(out,p->english?"| Subject | Relation | Value | Source statement |\n|---|---|---|---|\n":"| 対象 | 関係 | 値 | 原文 |\n|---|---|---|---|\n");
    for(size_t i=0;i<n;i++){
        if(ok&&out->n>CHAT_DOCUMENT_MAX)ok=false;
        if(ok){
            Knowledge literal_vocab={0},parsed={0};
            bool recognized=strlen(parts[i])<=CHAT_TEXT_MAX&&!ends(parts[i],"?")&&!ends(parts[i],"？")&&passage_fact(&literal_vocab,&parsed,parts[i])&&parsed.count==1;
            const Fact *f=recognized?&parsed.facts[0]:NULL;
            ok=cb_add(out,"| ")&&table_cell(out,f?f->subject:"—")&&cb_add(out," | ")
                &&table_cell(out,f?f->relation:p->english?"Unclassified":"未分類")&&cb_add(out," | ")
                &&table_cell(out,f?f->value:"—")&&cb_add(out," | ")&&table_cell(out,parts[i])&&cb_add(out," |\n");
            kb_close(&parsed);
        }
        free(parts[i]);
    }
    free(parts);return ok&&!out->failed&&out->n<=CHAT_DOCUMENT_MAX;
}
static bool rewrite_source(const RequestPlan *p,ChatBuf *out){
    char **parts=calloc(CHAT_DOCUMENT_SEGMENTS,sizeof(*parts));if(!parts)return false;
    size_t n=lang_sentences(p->source,parts,CHAT_DOCUMENT_SEGMENTS);bool ok=n>0;
    for(size_t i=0;i<n;i++){
        if(ok){
            if(i)cb_add(out,p->layout==R_BULLETS?"\n":p->english?" ":"");
            if(p->layout==R_BULLETS)cb_add(out,"- ");
            /* Keep source qualifications, modality and quotation intact.
               A partial event parse cannot justify omitting modifiers. */
            cb_add(out,parts[i]);
            if(!ends(parts[i],".")&&!ends(parts[i],"。")&&!ends(parts[i],"?")&&!ends(parts[i],"？")&&!ends(parts[i],"!")&&!ends(parts[i],"！"))cb_add(out,p->english?".":"。");
        }
        free(parts[i]);
    }
    free(parts);return ok&&!out->failed&&out->n<=CHAT_DOCUMENT_MAX;
}
bool request_document(const RequestPlan *p,char **candidate){
    *candidate=NULL;
    if(p->missing||p->kind==R_UNSUPPORTED||p->kind==R_EXPOSITION||p->unsupported_constraint)return true;
    if(p->kind==R_SOURCE_SUMMARY){if(p->layout!=R_PARAGRAPHS)return true;return summary_document(p->source,candidate);}
    ChatBuf b={0};bool generated=p->layout==R_TABLE?source_table(p,&b):rewrite_source(p,&b);
    if(!generated){bool ok=!b.failed;free(b.s);return ok;}
    *candidate=cb_take(&b);return *candidate!=NULL;
}
