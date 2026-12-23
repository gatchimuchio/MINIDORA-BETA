/* SPDX-License-Identifier: Apache-2.0 */
#include "chat_internal.h"
#include "chat_plan.h"

/* Span grammar: author intent, topic, audience and requested relations are
 * independent. The literal input is never treated as source evidence. */
static bool at(const char *s,const char *prefix){
    for(;*prefix;prefix++,s++)if(!*s||tolower((unsigned char)*s)!=tolower((unsigned char)*prefix))return false;
    return true;
}
static const char *loc(const char *s,const char *needle){
    for(;*s;s++)if(at(s,needle))return s;
    return NULL;
}
static bool ends(const char *s,const char *tail){
    size_t n=strlen(s),m=strlen(tail);return n>=m&&at(s+n-m,tail);
}
static void trim_end(char *s){
    const char *const marks[]={".","?","!","。","？","！",",","、"," "};
    bool change=true;while(change){change=false;for(size_t i=0;i<sizeof marks/sizeof *marks;i++)if(ends(s,marks[i])){
        s[strlen(s)-strlen(marks[i])]=0;change=true;break;
    }}
}
static char *part(const char *a,const char *z){
    char *s=chat_slice(a,(size_t)(z-a));if(!s)return NULL;
    char *t=chat_trim(s);free(s);if(t)trim_end(t);return t;
}
static const char *first(const char *a,const char *const *needles,size_t n,size_t *which){
    const char *out=NULL;for(size_t i=0;i<n;i++){const char *x=loc(a,needles[i]);if(x&&(!out||x<out)){out=x;*which=i;}}
    return out;
}
void writeplan_free(WritePlan *p){
    free(p->topic);free(p->audience);for(size_t i=0;i<p->other_count;i++)free(p->others[i]);for(size_t i=0;i<p->count;i++)free(p->axes[i]);*p=(WritePlan){0};
}
bool writeplan_clone(const WritePlan *p,WritePlan *out){
    *out=*p;out->topic=out->audience=NULL;out->count=out->other_count=0;
    memset(out->axes,0,sizeof out->axes);memset(out->others,0,sizeof out->others);
    if(p->topic&&!(out->topic=chat_dup(p->topic)))goto fail;
    if(p->audience&&!(out->audience=chat_dup(p->audience)))goto fail;
    for(size_t i=0;i<p->count;i++){out->axes[out->count]=chat_dup(p->axes[i]);if(!out->axes[out->count])goto fail;out->count++;}
    for(size_t i=0;i<p->other_count;i++){out->others[out->other_count]=chat_dup(p->others[i]);if(!out->others[out->other_count])goto fail;out->other_count++;}
    return true;
fail:writeplan_free(out);return false;
}
const char *writeplan_subject(const WritePlan *p,size_t i){return !i?p->topic:i<=p->other_count?p->others[i-1]:NULL;}
void writer_state_free(WriterState *s){
    if(!s)return;
    writeplan_free(&s->plan);
    for(size_t i=0;i<s->n;i++){free(s->coords[i].subject);free(s->coords[i].relation);free(s->coords[i].selected);free(s->coords[i].origin);evidence_free(&s->coords[i].evidence);}
    free(s);
}
bool writer_coordinate_set(WriteCoordinate *c,const char *subject,const char *relation,const Evidence *e,const char *selected,const char *origin,bool external,bool session){
    c->subject=chat_dup(subject);c->relation=chat_dup(relation);c->selected=chat_dup(selected);c->origin=chat_dup(origin);c->external=external;c->session=session;
    if(!c->subject||!c->relation||!c->selected||!c->origin)return false;
    for(size_t i=0;i<e->n;i++){
        const MdDecisionEvidence *v=&e->e[i];if(!evidence_add(&c->evidence,v->value,v->origin,v->document,v->version))return false;
    }
    return true;
}
bool writer_state_clone(const WriterState *s,WriterState **out){
    *out=NULL;if(!s)return true;
    WriterState *v=calloc(1,sizeof(*v));if(!v)return false;
    bool ok=writeplan_clone(&s->plan,&v->plan);v->visible_origins=s->visible_origins;v->scene_units=s->scene_units;
    for(size_t i=0;i<s->n&&ok;i++){v->n++;const WriteCoordinate *c=&s->coords[i];ok=writer_coordinate_set(&v->coords[i],c->subject,c->relation,&c->evidence,c->selected,c->origin,c->external,c->session);}
    if(!ok){writer_state_free(v);return false;}*out=v;return true;
}
static bool axes(WritePlan *p,const char *a,const char *end){
    const char *const en[]={","," and "};
    const char *const ja[]={"、","，","と","および","及び"};
    const char *const *sep=p->english?en:ja;size_t n=p->english?sizeof en/sizeof *en:sizeof ja/sizeof *ja;
    while(a<end){
        while(a<end&&isspace((unsigned char)*a))a++;
        if(p->english&&at(a,"and "))a+=4;
        if(a>=end){p->valid=false;return true;}
        size_t which=0;const char *z=first(a,sep,n,&which);if(!z||z>=end)z=end;
        if(p->count==WRITE_AXES){p->valid=false;return true;}
        char *axis=part(a,z);if(!axis)return false;
        if(p->english&&at(axis,"its "))memmove(axis,axis+4,strlen(axis+4)+1);
        if(p->english&&at(axis,"the "))memmove(axis,axis+4,strlen(axis+4)+1);
        if(!*axis||strlen(axis)>128){free(axis);p->valid=false;return true;}
        for(size_t i=0;i<p->count;i++)if(chat_equal(axis,p->axes[i]))p->valid=false;
        p->axes[p->count++]=axis;
        if(z==end)break;
        a=z+strlen(sep[which]);
    }
    if(!p->count)p->valid=false;
    return true;
}
static bool audience_supported(const char *a){
    return !a||chat_equal(a,"beginners")||chat_equal(a,"a beginner")||chat_equal(a,"general readers")||
        chat_equal(a,"non-specialists")||chat_equal(a,"初心者")||chat_equal(a,"一般読者")||chat_equal(a,"非専門家");
}
static bool scoped_topic(const char *s){
    return s&&*s&&strlen(s)<=384&&!strpbrk(s,"\r\n:\";")&&!chat_contains(s,"「")&&!chat_contains(s,"『");
}
static bool extra_controls(const char *s){
    const char *const controls[]={" without "," do not "," must "," mustn't "," never "," except "," in the style of "," using "," based on "," from the "," according to "," set in "," with "," only "," not "," exactly "," at least "," at most "," by "," because "," under "," unless ","禁止","以外","ただし","条件","に基づ","を用い","しない","せず","必ず"};
    for(size_t i=0;i<sizeof controls/sizeof *controls;i++)if(chat_contains(s,controls[i]))return true;
    return false;
}
static bool subjects(WritePlan *p,const char *a,const char *end){
    const char *const en[]={","," and "};const char *const ja[]={"、","と","および","及び"};
    const char *const *sep=p->english?en:ja;size_t count=p->english?2:4;
    size_t n=0;
    while(a<end){
        while(a<end&&isspace((unsigned char)*a))a++;
        if(p->english&&at(a,"and "))a+=4;
        if(p->english&&at(a,"the "))a+=4;
        if(a>=end||n==WRITE_SUBJECTS){p->valid=false;return true;}
        size_t which=0;const char *z=first(a,sep,count,&which);if(!z||z>end)z=end;
        char *v=part(a,z);if(!v)return false;
        if(!scoped_topic(v)||extra_controls(v)){free(v);p->valid=false;return true;}
        for(size_t i=0;i<n;i++)if(chat_equal(writeplan_subject(p,i),v))p->valid=false;
        if(n==0)p->topic=v;else p->others[p->other_count++]=v;
        n++;if(z==end)break;a=z+strlen(sep[which]);if(a>=end){p->valid=false;return true;}
    }
    if(n<2||n*p->count>WRITE_AXES)p->valid=false;
    return true;
}
static bool parse_en(char *s,WritePlan *p){
    const char *a=s,*end=s+strlen(s);
    const char *const commands[]={"could you please ","could you ","please ","can you "};
    for(size_t i=0;i<sizeof commands/sizeof *commands;i++)if(at(a,commands[i])){a+=strlen(commands[i]);break;}
    const char *const work[]={"write ","draft ","compose ","create ","prepare ","generate ","produce ","give me "};
    for(size_t i=0;i<sizeof work/sizeof *work;i++)if(at(a,work[i])){p->document=true;a+=strlen(work[i]);break;}
    bool explain=false,compare=false;
    if(!p->document){if(at(a,"explain ")){explain=true;a+=8;}else if(at(a,"describe ")){explain=true;a+=9;}else if(at(a,"compare ")){explain=compare=true;a+=8;}else return true;}
    else {
        if(at(a,"a "))a+=2;else if(at(a,"an "))a+=3;
        if(at(a,"short ")){a+=6;p->brief=true;}else if(at(a,"brief ")){a+=6;p->brief=true;}
        const char *const genres[]={"article ","report ","overview ","explanation ","guide ","essay ","poem ","dialogue ","conversation ","plan ","action plan ","proposal ","comparison "};
        size_t g=0;for(;g<sizeof genres/sizeof *genres;g++)if(at(a,genres[g]))break;
        if(g==sizeof genres/sizeof *genres)return true;
        a+=strlen(genres[g]);
        p->kind=g<6||g==12?WP_EXPOSITION:g==6?WP_POEM:g<9?WP_DIALOGUE:WP_PLAN;
        compare=g==12;
        if(p->kind==WP_EXPOSITION&&at(a,"comparing ")){compare=true;a+=10;}else{
        const char *const prep[]={"about ","on ","of ","regarding ","to ","for "};
        size_t k=0;for(;k<sizeof prep/sizeof *prep;k++)if(at(a,prep[k]))break;
        if(k==sizeof prep/sizeof *prep){p->kind=WP_NONE;return true;}
        if(p->kind!=WP_PLAN&&k>=4){p->kind=WP_NONE;return true;}
        a+=strlen(prep[k]);
        }
    }
    if(explain)p->kind=WP_EXPOSITION;
    const char *const facet[]={" covering "," including "," addressing "," focusing on "};
    size_t which=0;const char *z=first(a,facet,sizeof facet/sizeof *facet,&which);
    /* Existing general topical exposition remains the fallback. */
    if(p->kind==WP_EXPOSITION&&!z&&(!p->session_scope||compare)){
        if(!p->document||compare){p->kind=WP_NONE;return true;}
        p->automatic=p->auto_axes=true;
    }
    p->handled=true;p->valid=true;
    const char *topic_end=z?z:end;
    const char *aud=loc(a," for ");if(aud&&p->kind!=WP_PLAN){
        const char *aud_end=(z&&aud<z)?z:end;
        p->audience=part(aud+5,aud_end);if(!p->audience)return false;
        if(aud<topic_end)topic_end=aud;
    }
    if(z){
        const char *axis_end=aud&&aud>z?aud:end;
        if(p->kind!=WP_EXPOSITION)p->valid=false;
        else if(!axes(p,z+strlen(facet[which]),axis_end))return false;
    }
    if(at(a,"the ")&&p->kind==WP_EXPOSITION)a+=4;
    if(a>topic_end){p->valid=false;return true;}
    if(compare){if(!subjects(p,a,topic_end))return false;}else{p->topic=part(a,topic_end);if(!p->topic)return false;}
    if(!scoped_topic(p->topic)||!audience_supported(p->audience)||extra_controls(p->topic))p->valid=false;
    for(size_t i=0;i<p->count;i++)if(extra_controls(p->axes[i]))p->valid=false;
    /* A complex or source-bearing subject belongs to the existing owner
       parser. The default-facet route cannot silently clip its conditions. */
    if(p->automatic&&!p->valid){writeplan_free(p);p->english=true;}
    return true;
}
static bool parse_ja(char *s,WritePlan *p){
    const char *end=s+strlen(s);
    const char *const endings[]={"についての詩を書いて","の詩を書いて","についての対話を書いて","についての会話を書いて","ための計画書を書いて","ための計画を作って","についての計画書を書いて"};
    for(size_t i=0;i<sizeof endings/sizeof *endings;i++)if(ends(s,endings[i])){
        p->handled=p->valid=p->document=true;p->kind=i<2?WP_POEM:i<4?WP_DIALOGUE:WP_PLAN;
        p->topic=part(s,end-strlen(endings[i]));if(!p->topic)return false;
        p->valid=scoped_topic(p->topic)&&!extra_controls(p->topic);return true;
    }
    const char *const fin[]={"含めて説明して","含めて解説して","含めて記事を書いて","含めて解説を書いて","含めて説明文を書いて","含めて報告書を書いて","含めて比較して","含めて比較記事を書いて"};
    size_t f=0;for(;f<sizeof fin/sizeof *fin;f++)if(ends(s,fin[f]))break;
    const char *about=loc(s,"について"),*begin=NULL,*axis_end=NULL,*topic_end=NULL;
    const char *topic_start=s;
    if(f<sizeof fin/sizeof *fin&&about){begin=about+strlen("について");if(at(begin,"、"))begin+=strlen("、");axis_end=end-strlen(fin[f]);topic_end=about;p->document=f>=2&&f!=6;}
    else {
        const char *lead=loc(s,"を含めて、");
        const char *const tail[]={"について説明して","について解説して","についての記事を書いて","についての解説を書いて","についての報告書を書いて"};
        size_t i=0;for(;i<sizeof tail/sizeof *tail;i++)if(ends(s,tail[i]))break;
        if(!lead||i==sizeof tail/sizeof *tail){
            const char *const genres[]={"についての記事を書いて","について記事を書いて","についての報告書を書いて","について報告書を書いて","について説明文を書いて","についての説明文を書いて","について文章を書いて","について短い文章を書いて","についての概要を書いて","について解説を書いて","についての段落を書いて"};
            for(size_t j=0;j<sizeof genres/sizeof *genres;j++)if(ends(s,genres[j])){
                char *topic=part(s,end-strlen(genres[j]));if(!topic)return false;
                if(!scoped_topic(topic)||extra_controls(topic)){free(topic);return true;}
                p->kind=WP_EXPOSITION;p->handled=p->valid=p->document=p->automatic=p->auto_axes=true;p->topic=topic;p->brief=j==7;
                if(j==10){p->prose_units=1;p->prose_unit=OUT_PARAGRAPHS;p->prose_count_explicit=true;}
                return true;
            }
            return true;
        }
        begin=s;axis_end=lead;topic_start=lead+strlen("を含めて、");topic_end=end-strlen(tail[i]);p->document=i>=2;
    }
    p->handled=p->valid=true;p->kind=WP_EXPOSITION;
    if(begin>=axis_end||topic_start>=topic_end){p->valid=false;return true;}
    if((size_t)(axis_end-begin)>=strlen("を")&&!strncmp(axis_end-strlen("を"),"を",strlen("を")))axis_end-=strlen("を");
    const char *const aud[]={"初心者向けに","一般読者向けに","非専門家向けに"};
    for(size_t i=0;i<sizeof aud/sizeof *aud;i++)if(at(begin,aud[i])){
        p->audience=part(begin,begin+strlen(aud[i])-strlen("向けに"));if(!p->audience)return false;
        begin+=strlen(aud[i]);if(at(begin,"、"))begin+=strlen("、");break;
    }
    if(!axes(p,begin,axis_end))return false;
    if(f==6||f==7){if(!subjects(p,topic_start,topic_end))return false;}else{p->topic=part(topic_start,topic_end);if(!p->topic)return false;}
    if(!scoped_topic(p->topic)||extra_controls(p->topic)||!audience_supported(p->audience))p->valid=false;
    for(size_t i=0;i<p->count;i++)if(extra_controls(p->axes[i]))p->valid=false;
    return true;
}
bool writeplan_parse(const char *input,WritePlan *p){
    *p=(WritePlan){0};
    if(strlen(input)>CHAT_QUERY_MAX||strpbrk(input,"\r\n")||chat_contains(input,"Notes:")||chat_contains(input,"資料:"))return true;
    p->english=chat_is_english(input);char *s=chat_trim(input);if(!s)return false;
    trim_end(s);
    /* Explicit data ownership is a request qualifier, not a relation
       name. Restrict it to the outer authoring shell. */
    if(p->english){
        const char *const sources[]={" from our conversation"," based on what i said"," from what i told you"," using our conversation"};
        for(size_t i=0;i<sizeof sources/sizeof *sources;i++)if(ends(s,sources[i])){
            s[strlen(s)-strlen(sources[i])]=0;p->session_scope=true;break;
        }
    }else{
        const char *const sources[]={"会話で述べた内容から、","会話で述べた内容に基づいて、","先ほどの会話から、"};
        for(size_t i=0;i<sizeof sources/sizeof *sources;i++)if(at(s,sources[i])){
            memmove(s,s+strlen(sources[i]),strlen(s+strlen(sources[i]))+1);p->session_scope=true;break;
        }
    }
    bool ok=prose_parse(s,p);
    if(ok&&!p->handled)ok=p->english?parse_en(s,p):parse_ja(s,p);
    if(ok&&p->session_scope&&p->kind!=WP_EXPOSITION)p->valid=false;
    free(s);return ok;
}
const char *writeplan_relation(const Knowledge *k,const char *axis){
    const char *canonical=kb_alias(k,"relation",axis);
    if(!chat_equal(canonical,axis))return canonical;
    static const struct {const char *alias,*relation;} map[]={
        {"what it is","definition"},{"meaning","definition"},{"定義","definition"},{"classification","is_a"},{"category","is_a"},{"broader concepts","is_a"},{"分類","is_a"},{"上位概念","is_a"},
        {"mechanism","principle"},{"working principle","principle"},{"how it works","principle"},{"動作原理","principle"},
        {"inputs","input"},{"outputs","output"},{"用途","use"},{"uses","use"},{"applications","use"},
        {"example","example"},{"examples","example"},{"具体例","example"},{"benefits","benefit"},{"advantages","benefit"},{"利点","benefit"},
        {"limitations","limitation"},{"drawbacks","limitation"},{"欠点","limitation"},{"制約","limitation"},{"risks","risk"},{"危険性","risk"},
        {"costs","cost"},{"費用","cost"},{"history","history"},{"歴史","history"},{"components","composition"},{"構成要素","composition"}
    };
    for(size_t i=0;i<sizeof map/sizeof *map;i++)if(chat_equal(axis,map[i].alias))return map[i].relation;
    return canonical; /* no assumed equivalence for arbitrary facets */
}
const char *writeplan_subject_key(const Knowledge *k,const char *topic){
    const char *subject=kb_alias(k,"entity",topic);
    for(size_t i=0;i<k->count;i++)if(chat_equal(subject,k->facts[i].subject))return subject;
    /* A determiner is optional only when its removal identifies an
       actual registered subject. Do not alter unknown names or senses. */
    const char *const articles[]={"the ","a ","an "};
    for(size_t j=0;j<sizeof articles/sizeof *articles;j++)if(at(topic,articles[j])){
        const char *alt=kb_alias(k,"entity",topic+strlen(articles[j]));
        for(size_t i=0;i<k->count;i++)if(chat_equal(alt,k->facts[i].subject))return alt;
    }
    return subject;
}
bool writeplan_auto_axes(const Knowledge *k,WritePlan *p){
    if(p->count||!p->topic||p->other_count)return true;
    const char *subject=writeplan_subject_key(k,p->topic);
    static const char *const order[]={"definition","principle","input","output","use","composition","is_a","cause","example","benefit","limitation","risk","location","period","unit","formula","history","cost"};
    size_t cap=p->brief?4:WRITE_AXES;
    if(p->prose_count_explicit&&p->prose_unit==OUT_PARAGRAPHS&&p->prose_units==1)cap=4;
    const char *observed[WRITE_AXES]={0};size_t n=0;
    for(size_t i=0;i<sizeof order/sizeof *order&&n<cap;i++){
        for(size_t j=0;j<k->count;j++)if(chat_equal(k->facts[j].subject,subject)){
            const char *r=k->facts[j].relation;
            size_t z=strlen(order[i]);bool parallel=p->english&&strlen(r)==z+3&&!strncmp(r,order[i],z)&&!strcmp(r+z,"_en");
            if(chat_equal(r,order[i])||parallel){observed[n++]=order[i];break;}
        }
    }
    /* Include domain-specific stored relations without hardcoding each
       subject. Exclude memory and alternate-language duplicate axes. */
    for(size_t j=0;j<k->count&&n<cap;j++){
        const Fact *f=&k->facts[j];if(!chat_equal(f->subject,subject)||ends(f->relation,"_en")||chat_equal(f->relation,"memory"))continue;
        bool seen=false;for(size_t i=0;i<n;i++)if(chat_equal(observed[i],f->relation))seen=true;
        if(!seen)observed[n++]=f->relation;
    }
    if(!n)observed[n++]="definition"; /* evidence still required */
    for(size_t i=0;i<n;i++){p->axes[p->count]=chat_dup(observed[i]);if(!p->axes[p->count])return false;p->count++;}
    return true;
}
void writefollow_free(WriteFollow *f){free(f->operand);free(f->replacement);*f=(WriteFollow){0};}
bool writefollow_parse(const char *input,WriteFollow *f){
    *f=(WriteFollow){0};if(strlen(input)>CHAT_QUERY_MAX||strpbrk(input,"\r\n:;"))return true;
    char *s=chat_trim(input);if(!s)return false;trim_end(s);f->english=chat_is_english(s);
    const char *a=s,*z=s+strlen(s);if(at(a,"please "))a+=7;if(at(a,"now "))a+=4;
    static const struct {const char *head;WriteFollowKind kind;bool draft;} en[]={
        {"do the same for ",WF_NEW_SUBJECT,false},{"same for ",WF_NEW_SUBJECT,false},{"write the same kind of document about ",WF_NEW_SUBJECT,false},
        {"also cover ",WF_ADD_AXES,false},{"also discuss ",WF_ADD_AXES,false},{"also explain ",WF_ADD_AXES,false},{"add coverage of ",WF_ADD_AXES,false},{"add a section on ",WF_ADD_AXES,true},{"include a section on ",WF_ADD_AXES,true},{"add a section about ",WF_ADD_AXES,true},{"add sections on ",WF_ADD_AXES,true},
        {"remove the section on ",WF_REMOVE_AXES,true},{"remove the section about ",WF_REMOVE_AXES,true},{"drop the section on ",WF_REMOVE_AXES,true},
        {"replace the section on ",WF_REPLACE_AXIS,true},{"change the audience to ",WF_AUDIENCE,true}
    };
    for(size_t i=0;i<sizeof en/sizeof *en;i++)if(at(a,en[i].head)){
        f->kind=en[i].kind;f->draft=en[i].draft;a+=strlen(en[i].head);break;
    }
    if(f->kind){
        const char *const suffix[]={" in the draft"," to the draft"," in your previous answer"};
        for(size_t i=0;i<sizeof suffix/sizeof *suffix;i++)if(ends(a,suffix[i])){z-=strlen(suffix[i]);f->draft=i<2;break;}
        if(f->kind==WF_REPLACE_AXIS){
            const char *link=loc(a," with ");if(link&&link<z){f->replacement=part(link+6,z);if(!f->replacement){free(s);return false;}z=link;}
        }
    }else{
        static const struct {const char *tail;WriteFollowKind kind;bool draft;} ja[]={
            {"についても同じように",WF_NEW_SUBJECT,false},{"についても同じ形式で",WF_NEW_SUBJECT,false},
            {"も観点に追加して",WF_ADD_AXES,false},
            {"の節を追加して",WF_ADD_AXES,true},{"の節を削除して",WF_REMOVE_AXES,true},{"向けに変更して",WF_AUDIENCE,true}
        };
        if(at(a,"下書きに")){a+=strlen("下書きに");f->draft=true;}
        for(size_t i=0;i<sizeof ja/sizeof *ja;i++)if(ends(a,ja[i].tail)){
            f->kind=ja[i].kind;f->draft|=ja[i].draft;z-=strlen(ja[i].tail);break;
        }
    }
    if(f->kind){
        f->operand=part(a,z);if(!f->operand){free(s);return false;}
        f->valid=scoped_topic(f->operand)&&!extra_controls(f->operand)&&
            (f->kind!=WF_REPLACE_AXIS||(scoped_topic(f->replacement)&&!extra_controls(f->replacement)));
    }
    free(s);return true;
}
bool writefollow_apply(const Knowledge *k,const WriteFollow *f,const WritePlan *old,WritePlan *p){
    *p=(WritePlan){0};p->handled=true;p->english=f->english;
    if(!f->valid||!old)return true;
    if(!writeplan_clone(old,p))return false;
    if(f->kind==WF_NEW_SUBJECT){
        if(p->other_count){p->valid=false;return true;}
        if(!chat_text(&p->topic,f->operand))return false;
        if(p->auto_axes){for(size_t i=0;i<p->count;i++){free(p->axes[i]);p->axes[i]=NULL;}p->count=0;}
    }else if(f->kind==WF_AUDIENCE){
        if(p->kind!=WP_EXPOSITION||!audience_supported(f->operand)){p->valid=false;return true;}
        if(!chat_text(&p->audience,f->operand))return false;
    }else{
        if(p->kind!=WP_EXPOSITION){p->valid=false;return true;}
        p->auto_axes=false;
        if(f->kind==WF_ADD_AXES){
            /* Interpret additions as dimensions, not literal prose.
               Preserve original ordering and every unaffected axis. */
            WritePlan delta={0};delta.english=f->english;delta.valid=true;
            bool ok=axes(&delta,f->operand,f->operand+strlen(f->operand));
            if(!ok){writeplan_free(&delta);return false;}
            if(!delta.valid||p->count+delta.count>WRITE_AXES/(1+p->other_count))p->valid=false;
            else for(size_t i=0;i<delta.count&&p->valid;i++){
                const char *relation=writeplan_relation(k,delta.axes[i]);
                for(size_t j=0;j<p->count;j++)if(chat_equal(relation,writeplan_relation(k,p->axes[j])))p->valid=false;
                if(p->valid){char *a=chat_dup(delta.axes[i]);if(!a){writeplan_free(&delta);return false;}p->axes[p->count++]=a;}
            }
            writeplan_free(&delta);
        }else{
            size_t index=p->count;const char *rel=writeplan_relation(k,f->operand);
            for(size_t i=0;i<p->count;i++)if(chat_equal(rel,writeplan_relation(k,p->axes[i]))){index=i;break;}
            if(index==p->count){p->valid=false;return true;}
            if(f->kind==WF_REMOVE_AXES){
                if(p->count==1){p->valid=false;return true;}
                free(p->axes[index]);for(size_t i=index+1;i<p->count;i++)p->axes[i-1]=p->axes[i];
                p->axes[--p->count]=NULL;
            }else if(!chat_text(&p->axes[index],f->replacement))return false;
        }
    }
    return true;
}
/* Generation uses theme or action as an explicit operand. Creative scenes
 * are imaginary; they add no facts to the knowledge or conversation graph. */
/* Creative semantics are fictional scene roles, not asserted facts. A
 * dictionary class selects a relation vocabulary, never a finished poem.
 * An ambiguous or absent sense stays a symbolic interpretation. */
typedef struct {
    const char *category,*ja_category;
    const char *en[7],*ja[7]; /* setting, sensory object, change, trace, obstacle, action, value */
} CreativeDomain;
static const CreativeDomain creative_domains[]={
    {"animal","動物",{"the shelter","footsteps","a sudden movement","a track in the earth","an unfamiliar sound","watch without disturbing it","room to live"},{"隠れ場所","足音","突然の身動き","土に残る足跡","聞き慣れない音","邪魔をせず見守る","生きるための余地"}},
    {"plant","植物",{"the garden","a new leaf","a stem turning toward the light","a seed in the soil","a dry season","make room for growth","time to take root"},{"庭","新しい葉","光へ向かう茎","土の中の種","乾いた季節","育つ場所を用意する","根を張る時間"}},
    {"atmospheric phenomenon","気象",{"the open sky","a pale horizon","a change in the wind","a trace on the window","a gathering cloud","watch the sky change","a moment of clear light"},{"空の下","淡い地平線","風向きの変化","窓に残る痕跡","集まる雲","空の変化を見守る","ひとときの光"}},
    {"location","場所",{"the road","a distant landmark","a path opening ahead","a mark on a map","an unfamiliar crossing","find a way through","a place to return to"},{"道の上","遠くの目印","前方に開ける道","地図の印","見知らぬ分かれ道","通れる道を探す","帰る場所"}},
    {"artifact","人工物",{"the workshop","the grain of a surface","a change under careful hands","a mark of use","a worn part","examine how it works","a purpose worth preserving"},{"作業場","表面の手触り","手を加えるたびの変化","使われた痕跡","すり減った部品","仕組みを確かめる","守りたい役割"}},
    {"feeling","感情",{"a quiet room","the warmth of a voice","a pause in a conversation","a word remembered later","a difficult silence","listen without interrupting","a little understanding"},{"静かな部屋","声のぬくもり","会話の間","後から思い出す言葉","気まずい沈黙","遮らず耳を傾ける","小さな理解"}},
    {"event","出来事",{"a meeting place","voices in the distance","a change of direction","a recollection of what happened","an unexpected delay","notice what has changed","a next step"},{"待ち合わせの場所","遠くの声","向きの変化","起きたことの記憶","予期せぬ遅れ","何が変わったか確かめる","次の一歩"}},
    {"abstraction","抽象概念",{"a table between two people","an unfinished note","a change of perspective","a phrase in the margin","an unanswered question","compare two ways of seeing it","a shared understanding"},{"二人の間の机","書きかけのメモ","見方の変化","余白の言葉","残った問い","二つの見方を比べる","共通の理解"}},
    {NULL,NULL,{"a place left unnamed","a scrap of paper","a shift in the silence","a line in a notebook","a question without an answer","look at it from another angle","a new possibility"},{"名のない場所","一片の紙","沈黙の変化","ノートの一行","答えのない問い","別の角度から眺める","新しい可能性"}}
};
static size_t creative_domain(const Knowledge *k,const WritePlan *p){
    const size_t fallback=sizeof creative_domains/sizeof *creative_domains-1;
    if(!k->lexicon)return fallback;
    const char *head=p->english?strrchr(p->topic,' '):NULL;
    for(unsigned pass=0;pass<(head?2u:1u);pass++){
        const char *term=pass?head+1:p->topic;
        for(size_t i=0;i<fallback;i++){
            LexClassResult r=LEX_UNOBSERVED;ChatBuf proof={0};
            bool ok=lexicon_classify(k->lexicon,term,creative_domains[i].category,&r,&proof);free(proof.s);
            if(ok&&r==LEX_CONFIRMED)return i;
            if(!p->english){r=LEX_UNOBSERVED;proof=(ChatBuf){0};ok=lexicon_classify(k->lexicon,term,creative_domains[i].ja_category,&r,&proof);free(proof.s);if(ok&&r==LEX_CONFIRMED)return i;}
        }
    }return fallback;
}
/* A progression keeps introduction, observed change, contrast and resolution
 * in that order, inserting distinct semantic relations for longer requests. */
#define CREATIVE_STEPS 12
typedef struct {unsigned phase,left,right;} CreativeStep;
static const CreativeStep scene_steps[CREATIVE_STEPS]={
    {0,0,0},{1,1,0},{2,2,1},{3,3,2},{4,4,3},{5,0,4},
    {6,4,5},{7,5,3},{8,3,1},{9,6,5},{10,6,2},{11,6,0}
};
/* The short form retains the four core relations. Longer forms elaborate
 * the same imaginary scene instead of appending independent filler. */
static unsigned scene_phase(size_t i,size_t n){
    /* A nested selection of scene roles. Expanding a generated artifact
       adds roles without changing or deleting earlier fictional events. */
    static const unsigned priority[CREATIVE_STEPS]={0,11,3,6,1,4,7,9,2,5,8,10};
    bool present[CREATIVE_STEPS]={0};for(size_t j=0;j<n&&j<CREATIVE_STEPS;j++)present[priority[j]]=true;
    for(unsigned phase=0;phase<CREATIVE_STEPS;phase++)if(present[phase]){if(!i)return phase;i--;}
    return 0;
}

static bool creative_line(const WritePlan *p,const CreativeDomain *d,unsigned phase,unsigned alt,ChatBuf *b){
    const CreativeStep *s=&scene_steps[phase];const char *const *v=p->english?d->en:d->ja;
    const char *x=v[s->left],*y=v[s->right],*topic=p->topic;
    /* Each pair expresses the same scene relation with different grammar. */
    static const char *const pen[CREATIVE_STEPS][2]={
        {"I carry the thought of %s into %s.","Into %s I carry the thought of %s."},
        {"Beside %s, I notice %s.","I notice %s there beside %s."},
        {"I watch %s and remember %s.","Remembering %s, I watch %s."},
        {"I keep %s as a trace of %s.","As a trace of %s I keep %s."},
        {"Beyond %s there remains %s.","There remains %s beyond %s."},
        {"Within %s I face %s.","I face %s within %s."},
        {"Faced with %s, I choose to %s.","I choose to %s when faced with %s."},
        {"I try to %s and keep %s in mind.","Keeping %s in mind, I try to %s."},
        {"I set %s beside the memory of %s.","Beside the memory of %s I set %s."},
        {"I seek %s as I try to %s.","As I try to %s, I seek %s."},
        {"I find %s in %s.","In %s I find %s."},
        {"I carry the thought of %s toward %s.","Toward %s I carry the thought of %s."}
    };
    static const char *const pja[CREATIVE_STEPS][2]={
        {"%sを胸に、%sへ向かう。","%sへ向かう胸に、%sがある。"},
        {"%sの傍ら、%sに気づく。","%sに気づく、その傍らに%sがある。"},
        {"%sを眺め、%sを思い出す。","%sを思いながら、%sを眺める。"},
        {"%sを、%sの痕跡として残す。","%sの痕跡として残したい、%sを。"},
        {"%sの向こうに、%sが残る。","%sが残る、%sの向こうに。"},
        {"%sで、%sと向き合う。","%sと向き合う、その場所は%s。"},
        {"%sの前で、%sことを選ぶ。","%sことを選ぶ、%sの前で。"},
        {"%s。そのとき、%sを心に留める。","%sを心に留めながら、%s。"},
        {"%sを、%sの記憶と重ねる。","%sの記憶に重ねる、%sを。"},
        {"%sを求めて、%s。","%s。その先に求めるのは%s。"},
        {"%sを、%sの中に見つける。","%sの中に見つける、%sを。"},
        {"%sを胸に、%sを求める。","%sを求める胸に、%sがある。"}
    };
    static const char *const den[CREATIVE_STEPS][2]={
        {"A: When we talk about %s, can we start in %s?","A: In %s, can we start talking about %s?"},
        {"B: Near %s I noticed %s.","B: I noticed %s near %s."},
        {"A: Did %s remind you of %s?","A: Were you reminded of %s by %s?"},
        {"B: I kept %s as a trace of %s.","B: As a trace of %s, I kept %s."},
        {"A: Beyond %s, are we still facing %s?","A: Are we still facing %s beyond %s?"},
        {"B: Here in %s, we face %s.","B: We face %s here in %s."},
        {"A: Faced with %s, could we %s?","A: Could we %s when faced with %s?"},
        {"B: Let's try to %s and keep %s in mind.","B: Keeping %s in mind, let's try to %s."},
        {"A: Could %s help us remember %s?","A: Can we remember %s through %s?"},
        {"B: To find %s, we can try to %s.","B: We can try to %s in order to find %s."},
        {"A: Can we find %s through %s?","A: Through %s, can we find %s?"},
        {"B: Let's remember %s as we seek %s.","B: As we seek %s, let's remember %s."}
    };
    static const char *const dja[CREATIVE_STEPS][2]={
        {"A「%sのこと、%sから話し始めようか？」","A「%sで、%sについて話そうか？」"},
        {"B「%sの傍らで、%sに気づいたよ。」","B「%sに気づいたの。%sの傍らで。」"},
        {"A「%sを見て、%sを思い出した？」","A「%sを思い出したのは、%sがきっかけ？」"},
        {"B「%sを、%sの痕跡として残したよ。」","B「%sの痕跡として%sを残したんだ。」"},
        {"A「%sの向こうには、まだ%sがあるのかな？」","A「まだ%sがあるのかな、%sの向こうに。」"},
        {"B「%sで、%sと向き合っているね。」","B「%sと向き合っているね、この%sで。」"},
        {"A「%sを前に、%sことはできるかな？」","A「%sことはできるかな、%sを前に。」"},
        {"B「%sことを試そう。%sも忘れずに。」","B「%sを忘れずに、%sことを試そう。」"},
        {"A「%sで、%sを思い出せるかな？」","A「%sを思い出す手がかりになるかな、%sは。」"},
        {"B「%sを求めて、%sことから始めよう。」","B「%sことから始めよう。求めるのは%sだね。」"},
        {"A「%sを、%sから見つけられるかな？」","A「%sから、%sを見つけられるかな？」"},
        {"B「%sを忘れずに、%sを求めよう。」","B「%sを求めよう、%sを忘れずに。」"}
    };
    if(phase==0)x=topic;
    if(phase==1){x=v[0];y=v[1];}
    if(phase==11){x=topic;y=v[6];} /* closing connects to the original theme */
    const char *fmt=p->english?(p->kind==WP_POEM?pen[phase][alt]:den[phase][alt]):(p->kind==WP_POEM?pja[phase][alt]:dja[phase][alt]);
    /* Dialogue role belongs to the step, not a real speaker. Caller
       serializes consecutive alternating speakers independently. */
    if(p->kind==WP_DIALOGUE)fmt+=p->english?3:4; /* A: / A「 */
    return cb_fmt(b,fmt,alt?y:x,alt?x:y);
}
size_t writeplan_creative_count(const OutContract *format,size_t minimum){
    size_t n=4;const int choices[]={OUT_LINES,OUT_SENTENCES,OUT_ITEMS,OUT_BULLETS,OUT_NUMBERED};
    for(size_t i=0;i<sizeof choices/sizeof *choices;i++)if(format->range[choices[i]].active){
        const OutRange *r=&format->range[choices[i]];
        if(r->min&&r->min<=CREATIVE_STEPS&&n<r->min)n=r->min;
        if(r->max&&r->max<n)n=r->max;
    }
    if(!n)n=1;
    if(n<minimum)n=minimum;
    return n>CREATIVE_STEPS?CREATIVE_STEPS:n;
}
static bool creative(const Knowledge *k,const WritePlan *p,const OutContract *format,size_t minimum,ChatBuf *b,ChatBuf *proof,bool *complete){
    size_t n=writeplan_creative_count(format,minimum);
    size_t domain=creative_domain(k,p);
    SurfacePlan plan={0};char *owned[CREATIVE_STEPS][2]={{0}};bool ok=true;
    plan.n=n;
    for(size_t i=0;i<n&&ok;i++){
        SurfaceUnit *u=&plan.units[i];u->join=i?"\n":"";u->count=2;
        for(unsigned a=0;a<2&&ok;a++){
            ChatBuf line={0};
            unsigned phase=scene_phase(i,n);
            if(p->kind==WP_DIALOGUE)ok=cb_add(&line,p->english?(phase%2?"B: ":"A: "):(phase%2?"B「":"A「"));
            if(ok)ok=creative_line(p,&creative_domains[domain],phase,a,&line);
            if(ok){owned[i][a]=cb_take(&line);ok=owned[i][a]!=NULL;}else free(line.s);
            u->alt[a]=owned[i][a];
        }
    }
    char *raw=NULL,*result=NULL,*obs=NULL;bool pass=false;
    if(ok)ok=contract_compose(format,&plan,&raw,&result,&pass,&obs);
    if(ok)ok=cb_add(b,raw)&&cb_fmt(proof,"; creative-domain=%s; semantic-units=%zu; format=%s",creative_domains[domain].category?creative_domains[domain].category:"symbolic",n,pass?"verified":"not established");
    for(size_t i=0;i<n;i++)for(size_t a=0;a<2;a++)free(owned[i][a]);
    free(raw);free(result);free(obs);*complete=ok&&pass;return ok;
}
static bool proposal(const WritePlan *p,ChatBuf *b,ChatBuf *proof){
    enum {SCOPE=1,BASE=2,OPTIONS=4,CHOSEN=8,TRIED=16,VERIFIED=32};
    const MdPlanAction acts[]={{0,0,SCOPE,0,0},{SCOPE,0,BASE,0,1},{BASE,0,OPTIONS,0,2},{OPTIONS,0,CHOSEN,0,3},{CHOSEN,0,TRIED,0,4},{TRIED,0,VERIFIED,0,5}};
    MdPlanPath path={0};if(!plan_solve(0,VERIFIED,0,acts,sizeof acts/sizeof *acts,&path)||!path.found)return false;
    static const char *const en[]={
        "Agree on the scope, owner and acceptance conditions for the goal. Record exclusions before committing resources.",
        "Observe the current state. Record available resources, constraints, relevant measurements and the starting point.",
        "Identify feasible approaches. Compare their effort, expected effect, dependencies and failure conditions.",
        "Select an approach only after comparing it with the acceptance conditions. Assign responsibility and agree on a checkpoint.",
        "Conduct a bounded trial within the agreed scope. Record results and deviations; stop on an unaccepted risk.",
        "Compare the observed outcome with the agreed acceptance conditions. If they are unmet, revise the approach or stop; do not declare completion."
    };
    static const char *const ja[]={
        "目標を適用する範囲、責任者、受入条件を合意する。資源投入前に対象外の条件も記録する。",
        "現状を観測し、利用可能な資源、制約、測定項目、初期状態を記録する。",
        "実行可能な複数の方法を挙げ、工数、期待効果、依存関係、失敗条件を比較する。",
        "受入条件との照合後に方法を選定し、責任者と確認時点を定める。",
        "合意した範囲内で試行し、結果・逸脱を記録する。未承認のリスクが発生した場合は停止する。",
        "観測結果と受入条件を照合する。不適合なら方法を修正するか停止し、完了とは判定しない。"
    };
    if(!cb_fmt(b,p->english?"# Proposed plan: %s\n\n":"# 計画案：%s\n\n",p->topic))return false;
    for(size_t i=0;i<path.count;i++){
        unsigned label=path.actions[i];if(label>=sizeof en/sizeof *en)return false;
        if(!cb_fmt(b,"%zu. %s\n",i+1,p->english?en[label]:ja[label]))return false;
    }
    return cb_add(b,p->english?"\nThis is a proposed sequence, not evidence of execution. Dates, resources and numerical acceptance thresholds require the owner's confirmation.":"\nこの文書は計画案であり、実行結果ではない。日程・資源・数値受入基準は責任者による確定を要する。")&&cb_fmt(proof,"; state-path=%zu; terminal-mask=%llu",path.count,(unsigned long long)path.states[path.count]);
}
/* Compact exposition is derived from selected meaning, not from the
 * source's old headings. Every alternate retains its requested axis,
 * exact value and topic binding. Origin may be retained in the typed
 * result for local knowledge; externally retrieved or explicitly
 * requested provenance remains visible in every alternate. */
static bool fact_period(const char *s,bool en){
    return en?(ends(s,".")||ends(s,"!")||ends(s,"?")):(ends(s,"。")||ends(s,"！")||ends(s,"？"));
}
static bool fact_fragment(const char *s,bool en){
    (void)en;char *parts[3]={0};size_t n=lang_sentences(s,parts,3);
    for(size_t i=0;i<n;i++)free(parts[i]);
    /* Question/exclamation marks and multiline assertions cannot be
       folded into a compound sentence as if they were noun phrases. */
    return n==1&&!strpbrk(s,"\r\n!?")&&!chat_contains(s,"？")&&!chat_contains(s,"！");
}
static bool fact_variant(const WritePlan *p,const WriteFact *f,size_t index,unsigned variant,bool visible_origin,bool last,ChatBuf *b){
    const char *topic=f->subject?f->subject:p->topic,*axis=f->axis,*value=f->value;
    size_t len=strlen(value);bool punct=fact_period(value,p->english);
    /* Keep all original qualifications and internal punctuation. Only
       the final ordinary terminator is relocated, never a question or
       exclamation that would change the assertion's force. */
    bool plain_stop=p->english?ends(value,"."):ends(value,"。");
    if(plain_stop)len-=p->english?1u:3u;
    if(p->english){
        if(variant==0&&p->automatic&&!f->external&&!f->session){
            bool noun_definition=chat_equal(f->relation,"definition")&&(at(value,"a ")||at(value,"an ")||at(value,"the "));
            bool nominal_role=!chat_equal(f->relation,"definition")&&!strpbrk(value,"\r\n:;!?")&&fact_fragment(value,true);
            if(noun_definition){
                if(at(topic,"the ")||at(topic,"a ")||at(topic,"an "))cb_fmt(b,"%s%s refers to ",at(topic,"the ")?"The term ":"The expression ",strchr(topic,' ')+1);else cb_fmt(b,"The term %s refers to ",topic);
                /* Article capitalization is purely sentential, not a
                   change to the defined concept. */
                char initial=(char)tolower((unsigned char)*value);cb_addn(b,&initial,1);value++;len--;
            }else if(nominal_role&&index&&!p->other_count)cb_fmt(b,"Its %s is ",axis);
            else if(nominal_role)cb_fmt(b,"The %s of %s is ",axis,topic);
            else cb_fmt(b,"%s — %s: ",topic,axis);
        }else if(variant==0)cb_fmt(b,"%s — %s: ",topic,axis);
        else if(variant==1)cb_fmt(b,"%s of %s: ",axis,topic);
        else if(variant==2){if(index&&!p->other_count)cb_fmt(b,"Its %s: ",axis);else cb_fmt(b,"%s / %s: ",topic,axis);}
        else cb_fmt(b,"For %s, the %s is: ",topic,axis);
    }else{
        if(variant==0)cb_fmt(b,"%sの%s：",topic,axis);
        else if(variant==1)cb_fmt(b,"%sについて、%sは",topic,axis);
        else if(variant==2){if(index&&!p->other_count)cb_fmt(b,"その%s：",axis);else cb_fmt(b,"%sの%s：",topic,axis);}
        else cb_fmt(b,"%sにおける%s：",topic,axis);
    }
    if(f->external&&!cb_add(b,p->english?"source claim: ":"資料の主張："))return false;
    if(f->session&&!cb_add(b,p->english?"speaker statement: ":"会話での発言："))return false;
    if(!cb_addn(b,value,len))return false;
    if(visible_origin&&f->origin&&*f->origin)if(!cb_fmt(b,p->english?" (Source: %s)":"（根拠：%s）",f->origin))return false;
    if(last){
        if(!punct||plain_stop||visible_origin)return cb_add(b,p->english?".":"。");
        return !b->failed;
    }
    return cb_add(b,p->english?";":"；");
}
bool writeplan_fact_surface(const WritePlan *p,const WriteFact *facts,size_t n,const OutContract *format,bool visible_origin,char **base,bool *fulfilled,ChatBuf *proof){
    *base=NULL;*fulfilled=false;
    if(!n||n>WRITE_AXES)return true;
    bool fold=true;
    for(size_t i=0;i<n;i++){
        if(!facts[i].value||!facts[i].axis||!*facts[i].value)return true;
        if(!fact_fragment(facts[i].value,p->english))fold=false;
    }
    /* A group boundary is independent of the choice of surface at
       each coordinate. Search balanced groupings without reordering or
       dropping a fact. For non-atomic payloads, keep original boundaries. */
    bool ok=true;
    size_t min=n,max=n;
    if(fold){min=1;max=n;}
    if(format->range[OUT_SENTENCES].active&&fold){
        const OutRange *r=&format->range[OUT_SENTENCES];if(r->min>min)min=r->min;if(r->max<max)max=r->max;
        if(min>max)return true;
    }
    for(size_t groups=max;groups>=min&&groups&&ok&&!*fulfilled;groups--){
        SurfacePlan plan={0};char *owned[WRITE_AXES][SURFACE_ALTS]={{0}};bool group_start[WRITE_AXES]={0};
        plan.n=n;
        for(size_t g=0;g<groups;g++)group_start[g*n/groups]=true;
        for(size_t i=0;i<n&&ok;i++){
            SurfaceUnit *u=&plan.units[i];u->count=SURFACE_ALTS;
            u->join=!i?"":group_start[i]?(p->document&&(!p->automatic||!p->prose_count_explicit||p->prose_unit!=OUT_PARAGRAPHS||p->prose_units>1)?"\n\n":p->english?" ":""):p->english?" ":"";
            bool last=i+1==n||group_start[i+1];
            for(unsigned a=0;a<SURFACE_ALTS&&ok;a++){
                ChatBuf b={0};ok=fact_variant(p,&facts[i],i,a,visible_origin,last,&b);
                if(ok){owned[i][a]=cb_take(&b);ok=owned[i][a]!=NULL;}else free(b.s);
                u->alt[a]=owned[i][a];
            }
        }
        char *raw=NULL,*out=NULL,*observation=NULL;bool pass=false;
        if(ok)ok=contract_compose(format,&plan,&raw,&out,&pass,&observation);
        if(ok&&pass){*base=raw;raw=NULL;*fulfilled=true;ok=cb_fmt(proof,"; composed-fact-coordinates=%zu; groups=%zu; verified=%s",n,groups,observation?observation:"yes");}
        for(size_t i=0;i<n;i++)for(size_t j=0;j<SURFACE_ALTS;j++)free(owned[i][j]);
        free(raw);free(out);free(observation);
    }
    if(!ok){free(*base);*base=NULL;*fulfilled=false;}
    return ok;
}
bool writeplan_generate(const Knowledge *k,const WritePlan *p,const OutContract *format,size_t minimum,ChatBuf *out,ChatBuf *proof,bool *complete){
    *complete=false;if(!p->valid)return true;
    if(!cb_fmt(proof,"generation-kind=%d; scoped-topic=%s",(int)p->kind,p->topic))return false;
    bool ok=false;
    switch(p->kind){case WP_POEM:case WP_DIALOGUE:return creative(k,p,format,minimum,out,proof,complete);
        case WP_PLAN:ok=proposal(p,out,proof);break;case WP_PROSE:return prose_generate(k,p,format,out,proof,complete);default:return true;}
    *complete=ok;return ok;
}
