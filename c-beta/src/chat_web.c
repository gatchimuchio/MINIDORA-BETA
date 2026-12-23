/* SPDX-License-Identifier: Apache-2.0 */
#include "chat_internal.h"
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
/* Non-JavaScript general search adapter. Only result title/snippet pairs
 * and their destination URLs are admitted; no scripts, cookies, navigation
 * or challenge handling. A changed/blocked HTML response fails closed. */
static const char *tag_end(const char *p){
    char quote=0;for(;*p;p++){if(quote){if(*p==quote)quote=0;}else if(*p=='\''||*p=='"')quote=*p;else if(*p=='>')return p;}return NULL;
}
static char *attribute(const char *p,const char *end,const char *name){
    while(p<end&&!isspace((unsigned char)*p))p++;
    while(p<end){
        while(p<end&&isspace((unsigned char)*p))p++;
        const char *start=p;while(p<end&&!isspace((unsigned char)*p)&&*p!='=')p++;
        size_t n=(size_t)(p-start);while(p<end&&isspace((unsigned char)*p))p++;
        if(p==end)break;
        if(!n){p++;continue;}
        if(*p!='=')continue;
        p++;while(p<end&&isspace((unsigned char)*p))p++;
        if(p==end)break;
        char quote=(*p=='\''||*p=='"')?*p++:0;const char *value=p;
        while(p<end&&(quote?*p!=quote:!isspace((unsigned char)*p)))p++;
        if(strlen(name)==n&&!memcmp(start,name,n))return chat_slice(value,(size_t)(p-value));
        if(quote&&p<end)p++;
    }
    return NULL;
}
static bool class_has(const char *cls,const char *name){
    if(!cls)return false;
    size_t n=strlen(name);const char *p=cls;
    while((p=strstr(p,name))){if((p==cls||isspace((unsigned char)p[-1]))&&(!p[n]||isspace((unsigned char)p[n])))return true;p+=n;}
    return false;
}
static int hex_digit(unsigned char c){
    if(c>='0'&&c<='9')return c-'0';
    if(c>='a'&&c<='f')return c-'a'+10;
    if(c>='A'&&c<='F')return c-'A'+10;
    return -1;
}
static char *destination(const char *raw){
    char *clean=raw?clean_text(raw,true):NULL;if(!clean)return NULL;
    const char *p=clean;
    if(!strncmp(p,"//duckduckgo.com/l/?",sizeof("//duckduckgo.com/l/?")-1)||!strncmp(p,"https://duckduckgo.com/l/?",sizeof("https://duckduckgo.com/l/?")-1)||!strncmp(p,"/l/?",4)){
        const char *u=strstr(p,"uddg=");if(!u){free(clean);return NULL;}u+=5;
        ChatBuf b={0};
        while(*u&&*u!='&'){
            unsigned char ch=(unsigned char)*u++;
            if(ch=='%'){if(!u[0]||!u[1]){free(clean);free(b.s);return NULL;}int a=hex_digit((unsigned char)u[0]),z=hex_digit((unsigned char)u[1]);if(a<0||z<0){free(clean);free(b.s);return NULL;}ch=(unsigned char)(16*a+z);u+=2;}
            if(!ch||ch<32||ch==127){free(clean);free(b.s);return NULL;}
            char c=(char)ch;cb_addn(&b,&c,1);
        }
        free(clean);clean=cb_take(&b);if(!clean)return NULL;
    }
    if(strlen(clean)>=2048||(strncmp(clean,"https://",8)&&strncmp(clean,"http://",7))||strpbrk(clean,"\r\n\t <>\\\"")||!chat_utf8(clean)){free(clean);return NULL;}
    return clean;
}
bool web_parse_general_html(const char *body,SearchResults *r){
    if(!body||!chat_utf8(body))return false;
    char *title=NULL,*url=NULL;
    for(const char *p=body;(p=strchr(p,'<'))!=NULL&&r->count<5;){
        const char *end=tag_end(p+1);if(!end)break;
        const char *t=p+1;bool a=t[0]=='a'&&isspace((unsigned char)t[1]),div=!strncmp(t,"div",3)&&isspace((unsigned char)t[3]);
        if(a||div){
            char *cls=attribute(t,end,"class");
            bool heading=a&&class_has(cls,"result__a"),snippet=class_has(cls,"result__snippet");free(cls);
            if(heading||snippet){
                const char *close=strstr(end+1,a?"</a>":"</div>");if(!close)break;
                char *raw=chat_slice(end+1,(size_t)(close-end-1));char *value=raw?clean_text(raw,true):NULL;free(raw);
                if(heading){free(title);free(url);title=value;char *h=attribute(t,end,"href");url=destination(h);free(h);}
                else{
                    if(title&&*title&&url&&value&&*value){r->hits[r->count++]=(SearchHit){title,url,value};title=url=NULL;value=NULL;}
                    free(value);
                }
                p=close+(a?4:6);continue;
            }
        }
        p=end+1;
    }
    free(title);free(url);
    /* Empty/challenge/markup drift is not a successful web search. */
    return r->count>0;
}
/* 一般検索の別提供元が返すRSSの明示的な結果だけを採用する。
 * XML外部実体・DTD・リダイレクト・実行可能内容を処理しない。
 * 各結果の出典URLは提供元の実際の値を保持する。 */
static char *rss_field(const char *a,const char *z,const char *name){
    char open[40],close[40];snprintf(open,sizeof open,"<%s>",name);snprintf(close,sizeof close,"</%s>",name);
    const char *p=strstr(a,open);if(!p||p>=z)return NULL;
    p+=strlen(open);const char *end=strstr(p,close);if(!end||end>z)return NULL;
    const char *again=strstr(end+strlen(close),open);if(again&&again<z)return NULL;
    if(end-p>=12&&!memcmp(p,"<![CDATA[",9)&&!memcmp(end-3,"]]>",3)){p+=9;end-=3;}
    char *raw=chat_slice(p,(size_t)(end-p));if(!raw)return NULL;
    char *v=clean_text(raw,true);free(raw);
    return v;
}
bool web_parse_general_rss(const char *body,SearchResults *r){
    if(!body||!chat_utf8(body)||strstr(body,"<!DOCTYPE")||strstr(body,"<!ENTITY"))return false;
    const char *root=strstr(body,"<rss"),*root_end=strstr(body,"</rss>"),*channel=strstr(body,"<channel>"),*end=strstr(body,"</channel>");
    if(!root||!root_end||!channel||!end||!(root<channel&&channel<end&&end<root_end))return false;
    SearchResults candidate={0};bool ok=true;
    const char *p=channel;
    while(candidate.count<5&&(p=strstr(p,"<item>"))&&p<end){
        p+=6;const char *z=strstr(p,"</item>"),*nested=strstr(p,"<item>");
        if(!z||z>end||(nested&&nested<z)){ok=false;break;}
        char *title=rss_field(p,z,"title"),*snippet=rss_field(p,z,"description"),*url=rss_field(p,z,"link");
        if(title&&*title&&strlen(title)<1024&&snippet&&*snippet&&url){
            char *clean=destination(url);
            if(clean){
                bool repeated=false;
                for(size_t j=0;j<candidate.count;j++)if(!strcmp(candidate.hits[j].url,clean))repeated=true;
                if(!repeated){candidate.hits[candidate.count++]=(SearchHit){title,clean,snippet};title=snippet=NULL;clean=NULL;}
                free(clean);
            }
        }
        free(title);free(snippet);free(url);p=z+7;
    }
    if(!ok||!candidate.count){search_results_free(&candidate);return false;}
    *r=candidate;return true;
}
static char *query_escape(const char *query){
    static const char digits[]="0123456789ABCDEF";ChatBuf b={0};
    for(const unsigned char *p=(const unsigned char*)query;*p;p++){
        unsigned char c=*p;
        if((c>='A'&&c<='Z')||(c>='a'&&c<='z')||(c>='0'&&c<='9')||strchr("-._~",(int)c))cb_addn(&b,(const char*)p,1);
        else{char enc[3]={'%',digits[c>>4],digits[c&15]};cb_addn(&b,enc,3);}
    }
    return cb_take(&b);
}
bool web_search(const char *query,const char *endpoint,MdWebProvider provider,SearchResults *r){
    *r=(SearchResults){0};
    if(!web_endpoint_valid(endpoint)){snprintf(r->error,sizeof(r->error),"invalid search endpoint");return false;}
    if(!web_available()){snprintf(r->error,sizeof(r->error),"network support is not built");return false;}
    if(!query||!*query||strlen(query)>CHAT_QUERY_MAX){snprintf(r->error,sizeof(r->error),"invalid query length");return false;}
    char *encoded=query_escape(query);ChatBuf u={0},body={0};
    bool eng=chat_is_english(query),general=!endpoint&&provider==MD_WEB_GENERAL,wiki=!endpoint&&!general;
    if(encoded){
        if(wiki)cb_fmt(&u,"https://%s.wikipedia.org/w/api.php?action=query&generator=search&gsrnamespace=0&gsrlimit=5&prop=extracts&exintro=1&explaintext=1&exlimit=5&format=json&formatversion=2&gsrsearch=%s",eng?"en":"ja",encoded);
        else if(general)cb_fmt(&u,"https://html.duckduckgo.com/html/?q=%s",encoded);
        else cb_fmt(&u,"%s%cformat=json&q=%s",endpoint,strchr(endpoint,'?')?'&':'?',encoded);
    }
    char *url=cb_take(&u);bool ok=false;long status=0;char error[160]="could not construct request";
    if(url&&*url&&web_http_get(url,&body,&status,error,sizeof(error))){
        ok=body.s&&(general?web_parse_general_html(body.s,r):web_parse_response(body.s,wiki,eng,r));
        if(!ok)snprintf(error,sizeof(error),"HTTP %ld; %s",status,general?"general search response unavailable or unsupported":"invalid search response");
    }
    /* 一般検索要求を百科事典の検索で置換しない。第一提供元が
       不可用なら、別提供元の公開RSS検索を一度だけ問い合わせる。
       HTTP拒否・チャレンジへの再送や回避操作は行わない。 */
    if(!ok&&general&&encoded){
        char first[160];snprintf(first,sizeof first,"%s",error);
        search_results_free(r);free(body.s);body=(ChatBuf){0};free(url);url=NULL;u=(ChatBuf){0};
        if(cb_fmt(&u,"https://www.bing.com/search?q=%s&format=rss",encoded)){
            url=cb_take(&u);char second[160]="could not construct RSS request";
            if(url&&web_http_get(url,&body,&status,second,sizeof second)){
                ok=body.s&&web_parse_general_rss(body.s,r);
                if(!ok)snprintf(second,sizeof second,"HTTP %ld; RSS search response unavailable or unsupported",status);
            }
            if(!ok)snprintf(error,sizeof error,"general providers: %.62s; %.72s",first,second);
        }else free(u.s);
    }
    free(encoded);
    if(!ok){search_results_free(r);snprintf(r->error,sizeof(r->error),"%s",error);}
    free(url);free(body.s);return ok;
}
