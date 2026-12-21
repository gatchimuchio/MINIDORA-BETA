/* SPDX-License-Identifier: Apache-2.0 */
#include "chat_internal.h"
#include <errno.h>
#ifdef _WIN32
#include <windows.h>
#endif
static void fact_free(Fact *f){free(f->subject);free(f->relation);free(f->value);free(f->origin);free(f->document);*f=(Fact){0};}
static bool field_ok(const char *s,size_t max){return s&&*s&&strlen(s)<=max&&chat_utf8(s)&&!strchr(s,'\t')&&!strchr(s,'\r')&&!strchr(s,'\n');}
bool kb_add(Knowledge *k,const char *s,const char *r,const char *v,bool user,const char *origin,const char *document){
    if(k->count>=CHAT_FACT_MAX||!field_ok(s,CHAT_QUERY_MAX)||!field_ok(r,CHAT_QUERY_MAX)||!field_ok(v,CHAT_TEXT_MAX)||!field_ok(origin,2048)||!document||!*document||strlen(document)>CHAT_TEXT_MAX)return false;
    Fact f={chat_dup(s),chat_dup(r),chat_dup(v),chat_dup(origin),chat_dup(document),user};
    if(!f.subject||!f.relation||!f.value||!f.origin||!f.document){fact_free(&f);return false;}
    if(k->count==k->capacity){size_t cap=k->capacity?k->capacity*2:256;Fact *p=realloc(k->facts,cap*sizeof(*p));if(!p){fact_free(&f);return false;}k->facts=p;k->capacity=cap;}
    k->facts[k->count++]=f;return true;
}
static char *read_line(FILE *file){
    ChatBuf b={0};int ch;
    while((ch=fgetc(file))!=EOF&&ch!='\n'){if(b.n>=CHAT_TEXT_MAX*2){while(ch!=EOF&&ch!='\n')ch=fgetc(file);b.failed=true;break;}char c=(char)ch;cb_addn(&b,&c,1);}
    if(ch==EOF&&!b.n&&!b.failed){free(b.s);return NULL;}
    if(b.n&&b.s[b.n-1]=='\r')b.s[--b.n]=0;
    return cb_take(&b);
}
static size_t split(char *s,char **fields,size_t max){
    size_t n=1;fields[0]=s;
    for(;*s;s++)if(*s=='\t'){if(n==max)return 0;*s=0;fields[n++]=s+1;}
    return n;
}
static bool load_facts(Knowledge *k,const char *path,bool user,bool optional){
    if(!path)return optional;
    FILE *f=fopen(path,"rb");if(!f)return optional&&errno==ENOENT;
    bool ok=true;char *line;
    while((line=read_line(f))){
        if(*line&&*line!='#'){
            char *fields[4];size_t n=split(line,fields,4);
            if(n!=3&&n!=4){ok=false;free(line);break;}
            ChatBuf doc={0};cb_fmt(&doc,"%s | %s | %s",fields[0],fields[1],fields[2]);char *body=cb_take(&doc);
            ok=body&&kb_add(k,fields[0],fields[1],fields[2],user,user?"利用者の明示記憶":n==4?fields[3]:"内蔵知識",body);
            free(body);
        }free(line);if(!ok)break;
    }if(ferror(f)||(!feof(f)&&ok))ok=false;fclose(f);return ok;
}
static bool load_aliases(Knowledge *k,const char *path){
    FILE *f=fopen(path,"rb");if(!f)return false;
    bool ok=true;char *line;
    while((line=read_line(f))){
        if(*line&&*line!='#'){
            char *x[3];size_t n=split(line,x,3);
            if(n!=3||!field_ok(x[0],32)||!field_ok(x[1],1024)||!field_ok(x[2],1024)){free(line);ok=false;break;}
            if(k->alias_count==k->alias_capacity){size_t cap=k->alias_capacity?k->alias_capacity*2:128;Alias *p=realloc(k->aliases,cap*sizeof(*p));if(!p){free(line);ok=false;break;}k->aliases=p;k->alias_capacity=cap;}
            Alias a={chat_dup(x[0]),chat_dup(x[1]),chat_dup(x[2])};
            if(!a.kind||!a.alias||!a.canonical){free(a.kind);free(a.alias);free(a.canonical);free(line);ok=false;break;}
            k->aliases[k->alias_count++]=a;
        }free(line);
    }if(ferror(f)||(!feof(f)&&ok))ok=false;fclose(f);return ok;
}
bool kb_open(Knowledge *k,const char *facts,const char *vocab,const char *memory){
    *k=(Knowledge){0};
    k->memory_path=chat_dup(memory);
    if((memory&&!k->memory_path)||!load_facts(k,facts,false,false)||!load_aliases(k,vocab)||!load_facts(k,memory,true,true)){kb_close(k);return false;}return true;
}
void kb_close(Knowledge *k){
    for(size_t i=0;i<k->count;i++)fact_free(&k->facts[i]);
    for(size_t i=0;i<k->alias_count;i++){free(k->aliases[i].kind);free(k->aliases[i].alias);free(k->aliases[i].canonical);}
    free(k->facts);free(k->aliases);free(k->memory_path);*k=(Knowledge){0};
}
const char *kb_alias(const Knowledge *k,const char *kind,const char *text){
    for(size_t i=0;i<k->alias_count;i++)if((!strcmp(k->aliases[i].kind,kind)||(!strncmp(k->aliases[i].kind,kind,strlen(kind))&&k->aliases[i].kind[strlen(kind)]=='-'))&&chat_equal(k->aliases[i].alias,text))return k->aliases[i].canonical;
    return text;
}
const char *kb_label(const Knowledge *k,const char *kind,const char *canonical,bool english){
    const char *wanted=english?"en":"ja";char tag[64];snprintf(tag,sizeof(tag),"%s-%s",kind,wanted);
    for(size_t i=0;i<k->alias_count;i++)if(!strcmp(k->aliases[i].kind,tag)&&!strcmp(k->aliases[i].canonical,canonical))return k->aliases[i].alias;
    return canonical;
}
static bool memory_save(const Knowledge *k){
    if(!k->memory_path)return true;
    ChatBuf b={0};cb_fmt(&b,"%s.tmp",k->memory_path);char *temp=cb_take(&b);if(!temp)return false;
    FILE *f=fopen(temp,"wb");if(!f){free(temp);return false;}
    bool ok=true;for(size_t i=0;i<k->count;i++)if(k->facts[i].user){
        const Fact *x=&k->facts[i];if(fprintf(f,"%s\t%s\t%s\n",x->subject,x->relation,x->value)<0)ok=false;
    }if(fclose(f)!=0)ok=false;
    /* POSIX rename atomically replaces. On Windows an existing target may fail;
     * preserve prior file rather than delete it on failure. */
    #ifdef _WIN32
    if(ok&&!MoveFileExA(temp,k->memory_path,MOVEFILE_REPLACE_EXISTING|MOVEFILE_WRITE_THROUGH))ok=false;
#else
    if(ok&&rename(temp,k->memory_path)!=0)ok=false;
#endif
    if(!ok)remove(temp);
    free(temp);return ok;
}
bool kb_remember(Knowledge *k,const char *s,const char *r,const char *v){
    ChatBuf b={0};cb_fmt(&b,"%s | %s | %s",s,r,v);char *doc=cb_take(&b);
    if(!doc)return false;
    size_t old=k->count;bool ok=kb_add(k,s,r,v,true,"利用者の明示記憶",doc);free(doc);
    if(ok&&!memory_save(k)){fact_free(&k->facts[old]);k->count=old;ok=false;}return ok;
}
bool kb_forget(Knowledge *k,const char *s,const char *r,size_t *removed){
    *removed=0;size_t n=k->count;Fact *old=malloc((n?n:1)*sizeof(*old));if(!old)return false;
    if(n)memcpy(old,k->facts,n*sizeof(*old));
    size_t kept=0;
    for(size_t i=0;i<n;i++)if(old[i].user&&chat_equal(old[i].subject,s)&&(!r||chat_equal(old[i].relation,r)))(*removed)++;
        else k->facts[kept++]=old[i];
    k->count=kept;
    if(!memory_save(k)){if(n)memcpy(k->facts,old,n*sizeof(*old));k->count=n;*removed=0;free(old);return false;}
    for(size_t i=0;i<n;i++)if(old[i].user&&chat_equal(old[i].subject,s)&&(!r||chat_equal(old[i].relation,r)))fact_free(&old[i]);
    free(old);return true;
}
static bool seen(char **out,size_t n,const char *s){for(size_t i=0;i<n;i++)if(chat_equal(out[i],s))return true;return false;}
typedef struct {const char *canonical;size_t len,pos;} EntityMatch;
static void add_match(EntityMatch *m,size_t *n,size_t cap,const char *subject,const char *query,const char *needle){
    if(!*needle||!chat_ascii_word_match(query,needle))return;
    size_t len=strlen(needle),pos=0;
    /* ASCII casefold matching; locate first matching byte position. */
    for(size_t i=0;query[i];i++)if(chat_ascii_word_match(query+i,needle)){
        char *p=chat_slice(query+i,len);bool equal=p&&chat_equal(p,needle);free(p);if(equal){pos=i;break;}
    }
    for(size_t i=0;i<*n;i++)if(chat_equal(m[i].canonical,subject)){if(len>m[i].len)m[i]=(EntityMatch){subject,len,pos};return;}
    if(*n<cap)m[(*n)++]=(EntityMatch){subject,len,pos};
}
size_t kb_entities(const Knowledge *k,const char *query,char **out,size_t cap){
    EntityMatch m[128];size_t n=0;
    for(size_t i=0;i<k->alias_count;i++)if(!strncmp(k->aliases[i].kind,"entity",6))add_match(m,&n,128,k->aliases[i].canonical,query,k->aliases[i].alias);
    for(size_t i=0;i<k->count;i++)add_match(m,&n,128,k->facts[i].subject,query,k->facts[i].subject);
    for(size_t i=1;i<n;i++){EntityMatch x=m[i];size_t j=i;while(j&&(m[j-1].pos>x.pos||(m[j-1].pos==x.pos&&m[j-1].len<x.len))){m[j]=m[j-1];j--;}m[j]=x;}
    size_t r=0,end=0;for(size_t i=0;i<n&&r<cap;i++){
        if(i&&m[i].pos<end)continue;
        if(!seen(out,r,m[i].canonical)){out[r]=chat_dup(m[i].canonical);if(!out[r])break;r++;end=m[i].pos+m[i].len;}
    }return r;
}
const char *kb_relation(const Knowledge *k,const char *query){
    const char *r=NULL;size_t max=0;
    for(size_t i=0;i<k->alias_count;i++){
        const Alias *a=&k->aliases[i];if(strncmp(a->kind,"relation",8))continue;
        size_t n=strlen(a->alias);
        if(chat_equal(a->canonical,"definition"))continue;
        if(n>max&&chat_ascii_word_match(query,a->alias)){r=a->canonical;max=n;}
    }return r;
}
bool kb_collect(const Knowledge *k,const char *subject,const char *relation,Evidence *ev){
    for(size_t i=0;i<k->count;i++){
        const Fact *x=&k->facts[i];if(chat_equal(x->subject,subject)&&chat_equal(x->relation,relation)){
            if(ev->n>=CHAT_EVIDENCE_MAX)return false;
            if(!evidence_add(ev,x->value,x->origin,x->document,"v1"))return false;
        }
    }return true;
}
bool kb_properties(const Knowledge *k,const char *subject,char **out,size_t max){
    size_t n=0;
    for(size_t i=0;i<k->count&&n<max;i++)if(chat_equal(k->facts[i].subject,subject)&&!seen(out,n,k->facts[i].relation)){
        out[n]=chat_dup(k->facts[i].relation);if(!out[n])break;n++;}
    return n>0;
}
/* A positive transitive classification requires an explicit path. Absence
 * never becomes negation; no postulated inverse or closed-world inference. */
bool kb_is_a(const Knowledge *k,const char *subject,const char *class_name,Evidence *ev){
    const char *queue[256];size_t parent[256];const Fact *edge[256];size_t n=1,head=0;
    queue[0]=subject;parent[0]=0;edge[0]=NULL;
    while(head<n){
        size_t here=head++;if(chat_equal(queue[here],class_name)&&here){
            size_t path[256],pn=0;for(size_t j=here;j;j=parent[j])path[pn++]=j;
            ChatBuf proof={0};for(size_t j=pn;j>0;j--){const Fact *f=edge[path[j-1]];cb_fmt(&proof,"%s%s → %s [%s]",j==pn?"":"; ",f->subject,f->value,f->origin);}
            char *doc=cb_take(&proof);bool ok=doc&&evidence_add(ev,doc,"明示分類関係の推移閉包",doc,"v1");free(doc);return ok;
        }
        for(size_t i=0;i<k->count;i++){const Fact *f=&k->facts[i];if(!chat_equal(f->subject,queue[here])||!chat_equal(f->relation,"is_a"))continue;
            bool exists=false;for(size_t j=0;j<n;j++)if(chat_equal(queue[j],f->value))exists=true;
            if(!exists){if(n==256)return false;queue[n]=f->value;parent[n]=here;edge[n]=f;n++;}
        }
    }return true;
}
bool kb_related(const Knowledge *k,const char *query,Evidence *ev){
    char *entities[4]={0};size_t n=kb_entities(k,query,entities,4);
    ChatBuf found={0};size_t cnt=0;
    for(size_t i=0;i<n;i++){for(size_t j=0;j<k->count&&cnt<8;j++){
        const Fact *f=&k->facts[j];if(chat_equal(f->subject,entities[i])&&chat_equal(f->relation,"definition")){
            cb_fmt(&found,"%s%s: %s [%s]",cnt?"\n":"",kb_label(k,"entity",f->subject,chat_is_english(query)),f->value,f->origin);cnt++;
        }
    }free(entities[i]);}
    char *v=cb_take(&found);bool ok=v!=NULL;if(ok&&*v)ok=evidence_add(ev,v,"内蔵知識の関連項目（検索結果）",v,"v1");free(v);return ok;
}
