/* SPDX-License-Identifier: Apache-2.0 */
#include "chat_internal.h"
#ifdef MD_WITH_CURL
#include <curl/curl.h>
#endif
typedef struct {const char *p,*end;size_t depth;} Json;
static void ws(Json *j){while(j->p<j->end&&isspace((unsigned char)*j->p))j->p++;}
static bool eat(Json *j,char c){ws(j);if(j->p<j->end&&*j->p==c){j->p++;return true;}return false;}
static bool utf8_code(ChatBuf *b,unsigned c){
    char s[4];size_t n;
    if(!c||c>0x10ffff||(c>=0xd800&&c<=0xdfff))return false;
    if(c<0x80){s[0]=(char)c;n=1;}else if(c<0x800){s[0]=(char)(0xc0|(c>>6));s[1]=(char)(0x80|(c&63));n=2;}
    else if(c<0x10000){s[0]=(char)(0xe0|(c>>12));s[1]=(char)(0x80|((c>>6)&63));s[2]=(char)(0x80|(c&63));n=3;}
    else{s[0]=(char)(0xf0|(c>>18));s[1]=(char)(0x80|((c>>12)&63));s[2]=(char)(0x80|((c>>6)&63));s[3]=(char)(0x80|(c&63));n=4;}
    return cb_addn(b,s,n);
}
static bool hex4(Json *j,unsigned *v){
    *v=0;for(int i=0;i<4;i++){if(j->p==j->end)return false;unsigned char c=(unsigned char)*j->p++;unsigned n;
        if(c>='0'&&c<='9')n=c-'0';else if(c>='a'&&c<='f')n=c-'a'+10;else if(c>='A'&&c<='F')n=c-'A'+10;else return false;*v=(*v<<4)|n;}
    return true;
}
static char *json_string(Json *j){
    if(!eat(j,'"'))return NULL;
    ChatBuf b={0};
    while(j->p<j->end){unsigned char c=(unsigned char)*j->p++;
        if(c=='"'){char *s=cb_take(&b);if(s&&!chat_utf8(s)){free(s);return NULL;}return s;}
        if(c<32)break;
        if(c=='\\'){if(j->p==j->end)break;c=(unsigned char)*j->p++;
            if(c=='u'){unsigned cp;if(!hex4(j,&cp))break;
                if(cp>=0xd800&&cp<=0xdbff){unsigned lo;if(j->end-j->p<2||j->p[0]!='\\'||j->p[1]!='u')break;j->p+=2;if(!hex4(j,&lo)||lo<0xdc00||lo>0xdfff)break;cp=0x10000+((cp-0xd800)<<10)+lo-0xdc00;}
                if(!utf8_code(&b,cp))break;
                continue;
            }if(c=='n')c='\n';else if(c=='r')c='\r';else if(c=='t')c='\t';else if(c=='b')c='\b';else if(c=='f')c='\f';else if(c!='"'&&c!='\\'&&c!='/')break;
        }char a=(char)c;if(!cb_addn(&b,&a,1))break;
    }free(b.s);return NULL;
}
static bool skip_value(Json *j){
    ws(j);if(j->p==j->end||j->depth>=40)return false;char c=*j->p;
    if(c=='"'){char *s=json_string(j);bool ok=s!=NULL;free(s);return ok;}
    if(c=='{'||c=='['){j->p++;j->depth++;char end=c=='{'?'}':']';if(eat(j,end)){j->depth--;return true;}
        do{if(c=='{'){char *k=json_string(j);if(!k)return false;free(k);if(!eat(j,':'))return false;}if(!skip_value(j))return false;}while(eat(j,','));j->depth--;return eat(j,end);}
    const char *start=j->p;while(j->p<j->end&&!isspace((unsigned char)*j->p)&&!strchr(",]}",*j->p))j->p++;return j->p>start;
}
static bool field(Json *j,const char *name,Json *out){
    if(!eat(j,'{'))return false;
    do{char *s=json_string(j);if(!s)return false;bool match=!strcmp(s,name);free(s);if(!eat(j,':'))return false;
        if(match){*out=*j;return true;}if(!skip_value(j))return false;
    }while(eat(j,','));return false;
}
static char *get_str(Json j,const char *name){Json v;if(!field(&j,name,&v))return NULL;return json_string(&v);}
static char *clean_text(const char *s,bool html){
    ChatBuf b={0};bool tag=false;for(size_t i=0;s[i];i++){
        if(html&&s[i]=='<'){tag=true;continue;}if(tag){if(s[i]=='>')tag=false;continue;}
        if(html&&s[i]=='&'){const char *es[]={"&amp;","&lt;","&gt;","&quot;","&#39;","&nbsp;"};const char *vs[]={"&","<",">","\"","'"," "};bool done=false;
            for(size_t z=0;z<6;z++)if(!strncmp(s+i,es[z],strlen(es[z]))){cb_add(&b,vs[z]);i+=strlen(es[z])-1;done=true;break;}
            if(done)continue;
        }unsigned char c=(unsigned char)s[i];char x=(c<32||c==127)?' ':(char)c;cb_addn(&b,&x,1);
        if(b.n>=12000){while(b.n&&((unsigned char)b.s[b.n-1]&0xc0)==0x80)b.n--;if(b.n&&(unsigned char)b.s[b.n-1]>=0xc0)b.n--;b.s[b.n]=0;cb_add(&b," …");break;}
    }return cb_take(&b);
}
void search_results_free(SearchResults *r){for(size_t i=0;i<r->count;i++){free(r->hits[i].title);free(r->hits[i].snippet);free(r->hits[i].url);}*r=(SearchResults){0};}
bool web_parse_response(const char *body,bool wiki,bool eng,SearchResults *r){
    Json root={body,body+strlen(body),0},list,tmp;
    bool passage=false;
    if(wiki){Json check=root;if(!field(&check,"query",&tmp)){Json done;return field(&root,"batchcomplete",&done);}
        Json q=tmp;passage=field(&q,"pages",&list);
        if(!passage&&!field(&tmp,"search",&list))return false;}
    else if(!field(&root,"results",&list))return false;
    if(!eat(&list,'['))return false;
    ws(&list);if(eat(&list,']'))return true;
    do{
        Json item=list;char *title=get_str(item,"title"),*snippet=get_str(item,passage?"extract":wiki?"snippet":"content"),*url=NULL;
        if(wiki){Json id;if(field(&item,"pageid",&id)){ws(&id);const char *p=id.p;while(id.p<id.end&&isdigit((unsigned char)*id.p))id.p++;if(id.p>p&&id.p-p<20){ChatBuf b={0};cb_fmt(&b,"https://%s.wikipedia.org/?curid=",eng?"en":"ja");cb_addn(&b,p,(size_t)(id.p-p));url=cb_take(&b);}}}
        else url=get_str(item,"url");
        if(title&&snippet&&url&&(!strncmp(url,"https://",8)||!strncmp(url,"http://",7))&&strlen(url)<2048&&strlen(title)<1024&&!strpbrk(url,"\r\n\t")){
            char *clean=clean_text(snippet,!passage),*ct=clean_text(title,!passage);
            if(clean&&ct&&*clean&&*ct){r->hits[r->count++]=(SearchHit){ct,url,clean};url=NULL;}else{free(clean);free(ct);}
        }free(title);free(snippet);free(url);
        if(!skip_value(&list))return false;
        if(r->count==5)return true;
    }while(eat(&list,','));return eat(&list,']');
}
#ifdef MD_WITH_CURL
static size_t receive(char *ptr,size_t size,size_t nmemb,void *ctx){
    ChatBuf *b=ctx;if(size&&nmemb>SIZE_MAX/size)return 0;size_t n=size*nmemb;
    if(n>524288-b->n||!cb_addn(b,ptr,n))return 0;
    return n;
}
#endif
bool web_search(const char *query,const char *endpoint,SearchResults *r){
    *r=(SearchResults){0};
#ifndef MD_WITH_CURL
    (void)query;(void)endpoint;snprintf(r->error,sizeof(r->error),"libcurl support is not built");return false;
#else
    if(endpoint&&strncmp(endpoint,"https://",8)){snprintf(r->error,sizeof(r->error),"HTTPS endpoint required");return false;}
    if(curl_global_init(CURL_GLOBAL_DEFAULT)!=CURLE_OK)return false;
    CURL *c=curl_easy_init();if(!c){curl_global_cleanup();return false;}
    char *encoded=curl_easy_escape(c,query,0);ChatBuf u={0},b={0};bool eng=chat_is_english(query),wiki=!endpoint;
    if(encoded){if(wiki)cb_fmt(&u,"https://%s.wikipedia.org/w/api.php?action=query&generator=search&gsrnamespace=0&gsrlimit=5&prop=extracts&exintro=1&explaintext=1&exlimit=5&format=json&formatversion=2&gsrsearch=%s",eng?"en":"ja",encoded);
        else cb_fmt(&u,"%s%cformat=json&q=%s",endpoint,strchr(endpoint,'?')?'&':'?',encoded);}
    curl_free(encoded);char *url=cb_take(&u);bool ok=false;long status=0;
    if(url&&*url){
        curl_easy_setopt(c,CURLOPT_URL,url);curl_easy_setopt(c,CURLOPT_WRITEFUNCTION,receive);curl_easy_setopt(c,CURLOPT_WRITEDATA,&b);
        curl_easy_setopt(c,CURLOPT_USERAGENT,"MiniDora-C-Beta/0.2 (https://github.com/gatchimuchio/MINIDORA-BETA)");curl_easy_setopt(c,CURLOPT_CONNECTTIMEOUT,5L);curl_easy_setopt(c,CURLOPT_TIMEOUT,15L);
        curl_easy_setopt(c,CURLOPT_FOLLOWLOCATION,0L);
        curl_easy_setopt(c,CURLOPT_SSL_VERIFYPEER,1L);curl_easy_setopt(c,CURLOPT_SSL_VERIFYHOST,2L);
#if LIBCURL_VERSION_NUM >= 0x075500
        curl_easy_setopt(c,CURLOPT_PROTOCOLS_STR,"https");
#else
        curl_easy_setopt(c,CURLOPT_PROTOCOLS,(long)CURLPROTO_HTTPS);
#endif
        CURLcode rc=curl_easy_perform(c);curl_easy_getinfo(c,CURLINFO_RESPONSE_CODE,&status);
        if(rc==CURLE_OK&&status==200&&b.s)ok=web_parse_response(b.s,wiki,eng,r);
        if(!ok){search_results_free(r);snprintf(r->error,sizeof(r->error),"HTTP %ld; %s",status,rc==CURLE_OK&&status==200?"invalid search response":curl_easy_strerror(rc));}
    }free(url);free(b.s);curl_easy_cleanup(c);curl_global_cleanup();return ok;
#endif
}

bool web_available(void){
#ifdef MD_WITH_CURL
    return true;
#else
    return false;
#endif
}
