/* SPDX-License-Identifier: Apache-2.0 */
#include "chat_internal.h"
#define CC_UNITS 512
#define CC_SUBJECTS 64
#define CC_AXES 128
#define CC_EDGES 128
static bool at(const char *s,const char *p){while(*p){if(!*s||tolower((unsigned char)*s++)!=tolower((unsigned char)*p++))return false;}return true;}
static bool same(const char *a,const char *b){return a&&b&&chat_equal(a,b);}
static const char *loc(const char *s,const char *p){for(;*s;s++)if(at(s,p))return s;return NULL;}
static bool ends(const char *s,const char *p){size_t n=strlen(s),m=strlen(p);return n>=m&&at(s+n-m,p);}
static bool any(const char *s,const char *const *a,size_t n){for(size_t i=0;i<n;i++)if(loc(s,a[i]))return true;return false;}
static char *span(const char *a,const char *z){if(!z||z<a)return NULL;char *x=chat_slice(a,(size_t)(z-a)),*v=x?chat_trim(x):NULL;free(x);return v;}
static void finish(char *s){size_t n=strlen(s);while(n&&(isspace((unsigned char)s[n-1])||s[n-1]=='.'||s[n-1]=='!'||s[n-1]=='?'))s[--n]=0;if(n>=3&&(ends(s,"。")||ends(s,"？")||ends(s,"！")))s[n-3]=0;}
static const char *polite(const char *s){const char *const heads[]={"please ","could you ","can you ","would you "};for(size_t i=0;i<4;i++)if(at(s,heads[i]))return s+strlen(heads[i]);return s;}
static const char *unquoted_find(const char *s,const char *pat){
    const char *close=NULL;
    for(const char *p=s;*p;){
        if(close&&at(p,close)){p+=strlen(close);close=NULL;continue;}
        if(!close){
            if(at(p,"\"")){close="\"";p++;continue;}
            if(at(p,"「")){close="」";p+=3;continue;}
            if(at(p,"『")){close="』";p+=3;continue;}
            if(at(p,"“")){close="”";p+=3;continue;}
            if(at(p,pat))return p;
        }
        p++;
    }
    return NULL;
}
static const char *first(const char *s,const char *const *markers,size_t count,size_t *width){
    const char *z=NULL;*width=0;
    for(size_t i=0;i<count;i++){const char *p=unquoted_find(s,markers[i]);if(p&&(!z||p<z||(p==z&&strlen(markers[i])>*width))){z=p;*width=strlen(markers[i]);}}
    return z;
}
void content_request_free(ContentRequest *p){
    for(size_t i=0;i<p->count;i++)free(p->sources[i].name);
    for(size_t i=0;i<p->target_count;i++)free(p->targets[i]);
    free(p->control);free(p->genre);*p=(ContentRequest){0};
}
static bool source_add(ContentRequest *p,ContentOwner owner,const char *name,size_t revision){
    for(size_t i=0;i<p->count;i++)if(p->sources[i].owner==owner&&((!name&&!p->sources[i].name)||(name&&same(name,p->sources[i].name)))&&revision==p->sources[i].revision){p->valid=false;return true;}
    if(p->count==CONTENT_SOURCES){p->valid=false;return true;}
    ContentRef *r=&p->sources[p->count++];*r=(ContentRef){.owner=owner,.name=name?chat_dup(name):NULL,.revision=revision};return !name||r->name!=NULL;
}
/* Explicit ownership phrases, with exact name and optional revision.
 * No incidental mention of a draft is a source selector. */
static bool task_source_add(ContentRequest *p,const TaskSelection *selection){
    if(!selection->valid)p->valid=false;
    for(size_t i=0;i<p->count;i++)if(p->sources[i].owner==CS_TASK){
        const TaskSelection *prior=&p->sources[i].selection;
        if(prior->all||selection->all||(prior->mask&selection->mask)){p->valid=false;return true;}
    }
    if(p->count==CONTENT_SOURCES){p->valid=false;return true;}
    p->sources[p->count++]=(ContentRef){.owner=CS_TASK,.selection=*selection};return true;
}

static bool source_item(ContentRequest *p,const char *raw,bool *recognized){
    *recognized=true;
    TaskSelection selection={0};if(!task_selection(raw,&selection))return false;
    if(selection.handled)return task_source_add(p,&selection);
    NamedReferenceRequest nr={0};bool named_answers=false;
    if(named_reference_source(raw,&nr,&named_answers)){
        if(!nr.valid){p->valid=false;return source_add(p,named_answers?CS_NAMED_REFERENCE_ANSWERS:CS_NAMED_REFERENCE,nr.name,nr.revision);}
        return source_add(p,named_answers?CS_NAMED_REFERENCE_ANSWERS:CS_NAMED_REFERENCE,nr.name,nr.revision);
    }
    unsigned answers=task_answer_sources(raw,true);
    if(answers==1)return source_add(p,CS_PASSAGE_ANSWERS,NULL,0);
    if(answers==2)return source_add(p,CS_REFERENCE_ANSWERS,NULL,0);
    if(same(raw,"the reference")||same(raw,"reference")||same(raw,"retained reference")||same(raw,"参照資料"))return source_add(p,CS_REFERENCE,NULL,0);
    if(same(raw,"the draft")||same(raw,"current draft")||same(raw,"draft")||same(raw,"下書き")||same(raw,"前の文書"))return source_add(p,CS_DRAFT,NULL,0);
    if(same(raw,"the previous answer")||same(raw,"the result")||same(raw,"previous answer")||same(raw,"直前の回答")||same(raw,"その結果"))return source_add(p,CS_PREVIOUS,NULL,0);
    if(same(raw,"these notes")||same(raw,"the following notes")||same(raw,"the following material")||same(raw,"the supplied material")||same(raw,"the following text")||same(raw,"this material")||same(raw,"the following")||same(raw,"以下の資料")||same(raw,"次の資料")||same(raw,"以下のメモ")||same(raw,"次のメモ"))return source_add(p,CS_INLINE,NULL,0);
    const char *a=NULL;const char *const prefixes[]={"draft named ","the draft named ","saved draft ","下書き「","文書「"};
    for(size_t i=0;i<5;i++)if(at(raw,prefixes[i])){a=raw+strlen(prefixes[i]);if(i>=3)a-=3;break;}
    if(!a){*recognized=false;return true;}
    const char *close=NULL;
    if(at(a,"\"")){a++;close="\"";}else if(at(a,"「")){a+=3;close="」";}else if(at(a,"“")){a+=3;close="”";}
    if(!close){p->valid=false;return true;}
    const char *z=strstr(a,close);if(!z||z==a){p->valid=false;return true;}
    char *name=span(a,z);if(!name)return false;const char *tail=z+strlen(close);
    while(isspace((unsigned char)*tail))tail++;
    size_t revision=0;
    if(*tail){
        if(at(tail,"version "))tail+=8;else if(at(tail,"第"))tail+=3;else p->valid=false;
        char *end=NULL;unsigned long n=strtoul(tail,&end,10);
        if(end==tail||!n||n>1000000000ul||(*end&&strcmp(end,"版")))p->valid=false;else revision=(size_t)n;
    }
    bool ok=source_add(p,CS_NAMED,name,revision);free(name);return ok;
}
bool content_named_source(const char *scope,ContentRef *out,bool *recognized,bool *valid){
    *out=(ContentRef){0};*recognized=false;*valid=false;
    const char *const names[]={"reference named ","the reference named ","accepted answers from reference named ","answers from reference named ",
        "draft named ","the draft named ","saved draft ","参照資料「","参照資料の採用回答「","下書き「","文書「"};
    bool named=false;for(size_t i=0;i<sizeof names/sizeof *names;i++)if(at(scope,names[i])){named=true;break;}
    if(!named)return true;
    ContentRequest p={.valid=true};
    bool ok=source_item(&p,scope,recognized);
    *recognized=true;*valid=ok&&p.valid&&p.count==1;
    if(ok&&p.count==1){*out=p.sources[0];p.sources[0].name=NULL;}
    content_request_free(&p);return ok;
}
static bool source_list(ContentRequest *p,const char *s,bool *matched){
    *matched=false;const char *a=s,*end=s+strlen(s);bool all=true;size_t initial=p->count;
    TaskSelection selection={0};if(!task_selection(s,&selection))return false;
    if(selection.handled&&selection.valid){*matched=true;return task_source_add(p,&selection);}
    do{
        const char *const separators[]={" and ",", ","と","および","、"};
        size_t w=0;const char *z=first(a,separators,p->english?2:5,&w);if(!z)z=end;
        char *v=span(a,z);if(!v)return false;finish(v);
        bool recognized=false,ok=source_item(p,v,&recognized);free(v);
        if(!ok)return false;
        if(!recognized)all=false;
        if(z==end)break;
        a=z+w;
    }while(a<=end);
    *matched=all&&p->count>initial;
    if(!all&&p->count>initial)p->valid=false;
    return true;
}
/* Recognize the outer operation before any question text is inspected.
 * The same typed source list is shared with authoring and comparison. */
ContentMode content_question_mode(const char *input,const char **scope,const char **end,const char **question){
    const char *a=polite(input);
    const char *const each[]={"question about each of ","answer separately from ","read each of ","資料ごとの質問 ","資料別の質問 "};
    const char *const common[]={"question common to ","find a common answer in ","answer in common from ","資料共通の質問 ","共通回答の質問 "};
    ContentMode mode=CONTENT_NONE;
    for(size_t i=0;i<sizeof each/sizeof *each;i++)if(at(a,each[i])){a+=strlen(each[i]);mode=CONTENT_READ_EACH;break;}
    if(mode==CONTENT_NONE)for(size_t i=0;i<sizeof common/sizeof *common;i++)if(at(a,common[i])){a+=strlen(common[i]);mode=CONTENT_READ_COMMON;break;}
    if(mode==CONTENT_NONE)return mode;
    const char *const delims[]={":","："};size_t w=0;const char *z=first(a,delims,2,&w);
    if(scope)*scope=a;
    if(end)*end=z?z:a+strlen(a);
    if(question)*question=z?z+w:NULL;
    return mode;
}
static bool target_list(ContentRequest *p,const char *s){
    const char *a=s,*end=s+strlen(s);size_t n=0;
    while(a<end){
        const char *const separators[]={" and ",", ","と","、"};
        size_t w=0;const char *z=first(a,p->english?separators:separators+2,2,&w);if(!z)z=end;
        char *v=span(a,z);if(!v)return false;finish(v);
        if(at(v,"the "))memmove(v,v+4,strlen(v+4)+1);
        if((at(v,"\"")&&ends(v,"\""))||(at(v,"「")&&ends(v,"」"))){size_t q=at(v,"\"")?1:3;size_t bytes=strlen(v);if(bytes>2*q){v[bytes-q]=0;memmove(v,v+q,strlen(v+q)+1);}}
        if(!*v||strlen(v)>128||strpbrk(v,"\"\r\n:;?!")||p->target_count==CONTENT_TARGETS)p->valid=false;
        else {for(size_t i=0;i<p->target_count;i++)if(same(p->targets[i],v))p->valid=false;p->targets[p->target_count++]=v;v=NULL;}
        free(v);n++;if(z==end)break;a=z+w;
    }
    if(n<2)p->valid=false;
    return true;
}
bool content_request(const char *input,ContentRequest *p){
    *p=(ContentRequest){0};p->valid=true;
    const char *scope_start=NULL,*scope_end=NULL,*question=NULL;
    ContentMode read=content_question_mode(input,&scope_start,&scope_end,&question);
    if(read!=CONTENT_NONE){
        p->mode=read;p->handled=true;p->english=chat_is_english(polite(input));p->literal=question;
        p->control=span(input,scope_end);if(!p->control)return false;
        if(!question||!*question||scope_end-scope_start>CHAT_TEXT_MAX){p->valid=false;return true;}
        char *scope=span(scope_start,scope_end);if(!scope)return false;
        bool matched=false,ok=source_list(p,scope,&matched);free(scope);if(!ok)return false;
        p->valid=p->valid&&matched&&p->count>=2;
        for(size_t i=0;i<p->count;i++){
            ContentOwner o=p->sources[i].owner;
            if(o!=CS_REFERENCE&&o!=CS_NAMED_REFERENCE&&o!=CS_DRAFT&&o!=CS_NAMED)p->valid=false;
        }
        return true;
    }
    size_t w=0;const char *const delims[]={":","："};const char *body=first(input,delims,2,&w);
    const char *end=body?body:input+strlen(input);
    if((size_t)(end-input)>CHAT_TEXT_MAX)return true;
    char *h=span(input,end);if(!h)return false;finish(h);const char *s=polite(h);
    p->english=chat_is_english(s);p->control=h;p->literal=body?body+w:NULL;
    p->layout=loc(s," as a table")||loc(s," in a table")||loc(s,"表形式")?R_TABLE:loc(s," in bullet points")||loc(s,"箇条書き")?R_BULLETS:R_PARAGRAPHS;
    const char *a=s,*source=NULL,*targets=NULL;char *owned=NULL;bool recognized=false,open_exposition=false;
    if(p->english){
        const char *const verbs[]={"compare ","contrast ","analyze ","analyse ","synthesize ","synthesise ","integrate ","explain the relationships in "};
        for(size_t i=0;i<sizeof(verbs)/sizeof(*verbs);i++)if(at(a,verbs[i])){
            p->mode=i<2?CONTENT_COMPARE:i<4?CONTENT_ANALYZE:CONTENT_SYNTHESIZE;a+=strlen(verbs[i]);recognized=true;break;
        }
        if(!recognized){
            const char *const writes[]={"write ","draft ","prepare ","compose ","create ","generate ","produce "};
            for(size_t i=0;i<sizeof(writes)/sizeof(*writes);i++)if(at(a,writes[i])){a+=strlen(writes[i]);p->document=true;break;}
            if(p->document){
                if(at(a,"a "))a+=2;else if(at(a,"an "))a+=3;else if(at(a,"the "))a+=4;
                const char *const from[]={" based on "," using "," from "," of "};
                size_t width=0;const char *z=first(a,from,4,&width);
                if(z){
                    p->genre=span(a,z);if(!p->genre)return false;
                    const char *const compare[]={"comparative","comparison","contrast"};
                    const char *const analysis[]={"analysis","analytical","assessment"};
                    const char *const synth[]={"synthesis","explanatory","integrated explanation","integrated report"};
                    p->mode=any(p->genre,compare,3)?CONTENT_COMPARE:any(p->genre,analysis,3)?CONTENT_ANALYZE:any(p->genre,synth,4)?CONTENT_SYNTHESIZE:CONTENT_NONE;
                    if(p->mode!=CONTENT_NONE){recognized=true;source=z+width;}
                    else {
                        /* Expository documents can use the same semantic
                           composition regardless of the requested heading.
                           Do not treat a fictional scene or correspondence
                           as an analytical report merely because it has sources. */
                        const char *const exposition[]={"report","memo","brief","overview","summary","notes","review","outline","guide","document","explanation","assessment"};
                        for(size_t i=0;i<sizeof exposition/sizeof *exposition;i++)if(chat_ascii_word_match(p->genre,exposition[i])){open_exposition=true;break;}
                        if(open_exposition){recognized=true;source=z+width;p->mode=CONTENT_SYNTHESIZE;}
                    }
                }
            }
        }else{
            const char *const from[]={" based on "," using "," from "," according to "};size_t width=0;
            const char *z=first(a,from,4,&width);
            NamedReferenceRequest nr={0};bool answer_owner=false;
            if(named_reference_source(a,&nr,&answer_owner))source=a;
            else if(z){owned=span(a,z);if(!owned)return false;targets=owned;source=z+width;}
            else source=a;
        }
    }else{
        bool cmp=loc(s,"比較して")||loc(s,"比較文")||loc(s,"比較報告")||loc(s,"比較表");
        bool ana=loc(s,"分析して")||loc(s,"分析文")||loc(s,"分析報告");
        bool syn=loc(s,"統合して")||loc(s,"統合説明")||loc(s,"関係を説明して")||loc(s,"総合的に説明");
        if(cmp||ana||syn){
            p->mode=cmp?CONTENT_COMPARE:ana?CONTENT_ANALYZE:CONTENT_SYNTHESIZE;recognized=true;
            p->document=loc(s,"書いて")||loc(s,"作成して")||loc(s,"にして")||loc(s,"作って");
            if(p->document){p->genre=chat_dup(cmp?"比較報告書":ana?"分析報告書":"統合説明文");if(!p->genre)return false;}
            const char *const sourcewords[]={"参照資料への全回答","参照資料への採用回答","提示資料への全回答","提示資料への採用回答","参照資料と下書き","参照資料と直前の回答","参照資料","下書き","直前の回答","その結果","以下の資料","次の資料","以下のメモ","次のメモ"};
            if(at(s,"参照資料「")||at(s,"参照資料の採用回答「")){
                const char *const terminal[]={"を比較して","を分析して","を統合して","から","に基づいて"};size_t tw=0;
                const char *z=first(s,terminal,5,&tw);
                if(z){owned=span(s,z);if(!owned)return false;source=owned;}
            }
            if(!source)for(size_t i=0;i<sizeof(sourcewords)/sizeof(*sourcewords);i++)if(at(s,sourcewords[i])){source=sourcewords[i];break;}
            if(!source){
                const char *const ends[]={"を比較して","を分析して","を統合して","を関係","から","に基づいて"};
                size_t w=0;const char *z=first(s,ends,sizeof ends/sizeof *ends,&w);
                if(z){char *selector=span(s,z);if(!selector)return false;TaskSelection selection={0};
                    bool valid=task_selection(selector,&selection);free(selector);if(!valid)return false;
                    if(selection.handled&&!task_source_add(p,&selection))return false;
                }
            }
            if(!source&&body&&cmp&&!p->count){
                const char *z=loc(s,"を比較して");if(z){owned=span(s,z);if(!owned)return false;targets=owned;}
            }
        }
    }
    if(!recognized){free(owned);content_request_free(p);return true;}
    /* A bare public comparison/explanation is not a document-source
       request and continues to the ordinary factual path. */
    if(source){
        const char *const tails[]={" as a table"," in a table"," in bullet points"," in exactly"," in at most"," in at least"," briefly"};size_t width=0;
        const char *z=first(source,tails,7,&width);char *scope=span(source,z?z:source+strlen(source));
        if(!scope){free(owned);return false;}finish(scope);
        bool matched=false,ok=source_list(p,scope,&matched);
        if(!ok){free(scope);free(owned);return false;}
        if(!matched){
            if(!p->document&&body&&p->mode==CONTENT_COMPARE&&!targets&&p->count==0){free(owned);owned=scope;scope=NULL;targets=owned;}
            else if(!body&&!p->count){free(scope);free(owned);content_request_free(p);return true;}
            else p->valid=false;
        }
        free(scope);
    }
    if(open_exposition&&(p->count<2||body)){free(owned);content_request_free(p);return true;}
    if(targets&&*targets){
        if(p->mode!=CONTENT_COMPARE)p->valid=false;
        else if(!target_list(p,targets)){free(owned);return false;}
    }
    free(owned);
    if(body){
        if(!p->count){if(!source_add(p,CS_INLINE,NULL,0))return false;}
        if(p->count!=1||p->sources[0].owner!=CS_INLINE)p->valid=false;
    }else{
        if(!p->count){content_request_free(p);return true;}
        for(size_t i=0;i<p->count;i++)if(p->sources[i].owner==CS_INLINE)p->valid=false;
    }
    p->handled=true;
    return true;
}
/* A unit owns its exact surface and source identity. Property
 * observations are extracted only from fully matched, unqualified
 * present-state forms; condition/tense/modality never disappear. */
typedef struct {
    char *raw,*subject,*relation,*value,*q_unit;
    char *left,*right;
    char *origin,*event_key,*event_actor,*event_alt,*source_question,*source_answer;
    size_t source,ordinal;
    ConvRelation link;
    DocEdgeKind discourse;
    DocDiscourseSet relations;
    long double number;
    bool property,numeric,linked,recognized,negative,supplied,event_qualified,event_contextual;
    unsigned scoped_result; /* 0: none; 1: calculation; 2: analysis; 3: qualified coordinate; 4: multi-proposition source answer */
} Unit;
typedef struct {Unit *u;size_t n;bool limited,english;} Corpus;
static void unit_free(Unit *u){doc_discourse_set_free(&u->relations);free(u->raw);free(u->subject);free(u->relation);free(u->value);free(u->q_unit);free(u->left);free(u->right);free(u->origin);free(u->event_key);free(u->event_actor);free(u->event_alt);free(u->source_question);free(u->source_answer);}
static void corpus_free(Corpus *c){for(size_t i=0;i<c->n;i++)unit_free(&c->u[i]);free(c->u);*c=(Corpus){0};}
struct ContentMaterial {Corpus c;AuthorPlan *author;WriterState *writer;FormSnapshot form;};
const WriterState *content_material_writer(const ContentMaterial *m){return m?m->writer:NULL;}
bool content_material_set_writer(ContentMaterial **m,const WriterState *writer){
    if(!writer){if(*m){writer_state_free((*m)->writer);(*m)->writer=NULL;}return true;}
    WriterState *copy=NULL;if(!writer_state_clone(writer,&copy))return false;
    if(!*m){*m=calloc(1,sizeof(**m));if(!*m){writer_state_free(copy);return false;}}
    writer_state_free((*m)->writer);(*m)->writer=copy;return true;
}
const FormSnapshot *content_material_form(const ContentMaterial *m){return m&&m->form.base?&m->form:NULL;}
bool content_material_set_form(ContentMaterial **m,const FormSnapshot *form){
    if(!form||!form->base||!form->format.handled){
        if(*m)form_snapshot_free(&(*m)->form);
        return true;
    }
    bool created=!*m;
    if(created){*m=calloc(1,sizeof(**m));if(!*m)return false;}
    if(!form_snapshot_set(&(*m)->form,form->base,&form->format)){
        if(created){content_material_free(*m);*m=NULL;}return false;
    }
    return true;
}
const AuthorPlan *content_material_author(const ContentMaterial *m){return m?m->author:NULL;}
bool content_material_from_author(const AuthorPlan *p,ContentMaterial **m){
    *m=calloc(1,sizeof(**m));if(!*m)return false;
    (*m)->author=calloc(1,sizeof(AuthorPlan));if(!(*m)->author||!author_clone(p,(*m)->author)){content_material_free(*m);*m=NULL;return false;}
    return true;
}
void content_material_free(ContentMaterial *m){if(m){writer_state_free(m->writer);form_snapshot_free(&m->form);corpus_free(&m->c);if(m->author){author_free(m->author);free(m->author);}free(m);}}
static bool unit_clone(const Unit *in,Unit *out){
    *out=*in;out->relations=(DocDiscourseSet){0};
    out->raw=out->subject=out->relation=out->value=out->q_unit=out->left=out->right=out->origin=out->event_key=out->event_actor=out->event_alt=out->source_question=out->source_answer=NULL;
#define CLONE(field) if(in->field&&!(out->field=chat_dup(in->field)))return false
    CLONE(raw);CLONE(subject);CLONE(relation);CLONE(value);CLONE(q_unit);CLONE(left);CLONE(right);CLONE(origin);CLONE(event_key);CLONE(event_actor);CLONE(event_alt);CLONE(source_question);CLONE(source_answer);
#undef CLONE
    return doc_discourse_set_clone(&in->relations,&out->relations);
}
bool content_material_clone(const ContentMaterial *m,ContentMaterial **copy){
    *copy=NULL;if(!m)return true;
    ContentMaterial *z=NULL;
    if(m->author){if(!content_material_from_author(m->author,&z))return false;}
    else{
        z=calloc(1,sizeof(*z));if(!z)return false;
        z->c.english=m->c.english;z->c.limited=m->c.limited;
        if(m->c.u){
            z->c.u=calloc(m->c.n?m->c.n:1,sizeof(*z->c.u));if(!z->c.u){free(z);return false;}
            for(size_t i=0;i<m->c.n;i++)if(!unit_clone(&m->c.u[i],&z->c.u[z->c.n++])){content_material_free(z);return false;}
        }
    }
    if(!content_material_set_form(&z,&m->form)||!content_material_set_writer(&z,m->writer)){content_material_free(z);return false;}
    *copy=z;return true;
}
static bool unsafe_term(const char *s){
    const char *const forbidden[]={" and "," or "," but "," because "," if "," when "," after "," before "," unless "," while "," although "," not "," may "," might "," possibly "," probably "," approximately "," estimated "," according to "," at least "," at most "," more than "," less than "," than "," only ","not ","may ","might ","about ","perhaps ","maybe ","なら","場合","ので","から","しかし","ただし","かもしれ","だろう","可能性","ではない","でない","ではありません","に限り","以上","以下","未満","見込み","推定","約","以前","以後","前は","後は","昨日","明日","当時","現在","、","；"};
    return !s||!*s||strlen(s)>160||!strncmp(s,"- ",2)||strpbrk(s,"[]#*`")||strpbrk(s,"\r\n?!;:\"(),")||any(s,forbidden,sizeof(forbidden)/sizeof(*forbidden));
}
static bool source_bound(const char *s){
    const char *const pronouns[]={"it","its","they","their","this","that","these","those","he","she","his","her","former","latter","our","my","your","それ","これ","その","この","前者","後者","彼","私","僕"};
    for(size_t i=0;i<sizeof(pronouns)/sizeof(*pronouns);i++)if(chat_ascii_word_match(s,pronouns[i]))return true;
    return false;
}
static bool bind_property(const Knowledge *k,Unit *u){
    Knowledge blank={0},p={0};char *affirmative=NULL;
    bool negative=false;
    if(chat_is_english(u->raw)&&loc(u->raw," is not ")){
        affirmative=chat_replace(u->raw," is not "," is ");negative=affirmative!=NULL;
    }else if(!chat_is_english(u->raw)){
        const char *const neg[]={"ではありません。","ではない。","ではありません","ではない"};
        for(size_t i=0;i<4;i++)if(ends(u->raw,neg[i])){affirmative=chat_slice(u->raw,strlen(u->raw)-strlen(neg[i]));negative=affirmative!=NULL;break;}
    }
    bool parsed=passage_fact(&blank,&p,affirmative?affirmative:u->raw);free(affirmative);
    if(!parsed||p.count!=1){kb_close(&p);return true;}
    Fact *f=&p.facts[0];char *raw=chat_dup(u->raw);if(!raw){kb_close(&p);return false;}finish(raw);
    bool exact=false,ok=true,en=chat_is_english(raw);
    if(en){
        const char *const art[]={"","The "},*const poss[]={"'s","’s"};
        for(size_t i=0;i<2&&!exact;i++)for(size_t j=0;j<2&&!exact;j++){
            ChatBuf b={0};cb_fmt(&b,"%s%s%s %s is %s%s",art[i],f->subject,poss[j],f->relation,negative?"not ":"",f->value);exact=b.s&&same(raw,b.s);ok&=!b.failed;free(b.s);
        }
        for(size_t i=0;i<2&&!exact;i++){
            ChatBuf b={0};cb_fmt(&b,"The %s of %s%s is %s%s",f->relation,art[i],f->subject,negative?"not ":"",f->value);exact=b.s&&same(raw,b.s);ok&=!b.failed;free(b.s);
        }
    }else{
        const char *const endings[]={"","です","である"},*const excluded[]={"ではない","ではありません"};
        for(size_t i=0;i<(negative?2u:3u)&&!exact;i++){
            ChatBuf b={0};cb_fmt(&b,"%sの%sは%s%s",f->subject,f->relation,f->value,negative?excluded[i]:endings[i]);exact=b.s&&same(raw,b.s);ok&=!b.failed;free(b.s);
        }
    }
    free(raw);
    /* Numeric quantities have their own exact grammar. Text values are
       only comparable as stated values (not material/category inference). */
    long double number=0;char *q_unit=NULL;bool numeric=quantity_read(f->value,&number,&q_unit);
    bool qualified=unsafe_term(f->subject)||source_bound(f->subject)||unsafe_term(f->relation)||unsafe_term(f->value)||source_bound(f->value);
    if(ok&&exact&&!qualified){
        u->subject=chat_dup(kb_alias(k,"entity",f->subject));
        u->relation=chat_dup(kb_alias(k,"relation",f->relation));u->value=chat_dup(f->value);
        u->q_unit=q_unit;q_unit=NULL;u->number=number;u->numeric=numeric;u->negative=negative;u->property=u->recognized=true;
        ok=u->subject&&u->relation&&u->value;
    }
    free(q_unit);kb_close(&p);return ok;
}
static bool bind_link(const Knowledge *k,Unit *u){
    if(u->property||strpbrk(u->raw,"[]#*`"))return true;
    if(strpbrk(u->raw,"?\"\r\n")||loc(u->raw,"？")||loc(u->raw,"「")||loc(u->raw,"『")||loc(u->raw,"“"))return true;
    ConvPlan p={0};if(!conv_parse(k,u->raw,NULL,&p))return false;
    bool ok=true;
    if(p.handled&&!p.ambiguous&&!p.contextual&&p.act==CV_RESPOND&&p.count==1){
        ConvFrame *f=&p.frames[0];
        if(f->right&&f->left&&(f->relation==CV_REASON||f->relation==CV_CONDITION||f->relation==CV_PURPOSE||f->relation==CV_CONTRAST||f->relation==CV_SEQUENCE||f->relation==CV_PRIORITY||f->relation==CV_DISTINCTION)){
            u->linked=u->recognized=true;u->link=f->relation;u->negative=f->negative;
            u->left=chat_dup(f->left);u->right=chat_dup(f->right);ok=u->left&&u->right;
        }else if(f->relation==CV_REPORT||f->relation==CV_NORM||f->relation==CV_SCOPE||f->relation==CV_ATTITUDE||f->relation==CV_PREFERENCE||f->relation==CV_INTENTION) {u->recognized=true;u->link=f->relation;}
    }
    conv_free(&p);return ok;
}
static ConvRelation discourse_link(DocEdgeKind kind){
    return kind==DOC_EDGE_CAUSE?CV_REASON:kind==DOC_EDGE_CONTRAST?CV_CONTRAST:CV_SEQUENCE;
}
static bool bind_discourse(const Knowledge *k,Unit *u){
    if(u->property||u->recognized)return true;
    if(!doc_discourse_set(k,u->raw,&u->relations))return false;
    if(u->relations.n){
        DocDiscourseObservation *o=&u->relations.v[0];
        u->discourse=o->kind;u->link=discourse_link(o->kind);
        u->left=chat_dup(o->from);u->right=chat_dup(o->to);
        if(!u->left||!u->right)return false;
        u->linked=u->recognized=true;
    }
    return true;
}
static bool bind_event(const Knowledge *k,Unit *u){
    if(u->property||u->linked||u->recognized)return true;
    DocObservation o={0};bool ok=doc_observation(k,u->raw,&o);
    if(ok&&o.recognized){
        u->event_key=o.key;u->event_actor=o.actor;u->event_alt=o.alternate;
        o.key=o.actor=o.alternate=NULL;u->negative=o.negative;u->event_qualified=o.qualified;u->event_contextual=o.contextual;
        u->recognized=true;
    }
    doc_observation_free(&o);return ok;
}
static bool unit_add(const Knowledge *k,Corpus *c,const char *raw,size_t source,size_t ordinal,const char *origin){
    if(c->n==CC_UNITS){c->limited=true;return true;}
    Unit *u=&c->u[c->n++];u->raw=chat_dup(raw);u->source=source;u->ordinal=ordinal;u->origin=chat_dup(origin);
    if(!u->raw||(origin&&!u->origin))return false;
    return strlen(raw)>CHAT_TEXT_MAX?true:bind_property(k,u)&&bind_discourse(k,u)&&bind_event(k,u)&&(u->discourse||u->event_key||bind_link(k,u));
}
static bool result_unit(const Knowledge *k,Corpus *c,const ResultItem *r,size_t source,size_t ordinal){
    /* An extracted answer is a coordinate, not a new assertion. Its
       complete supporting source statement enters composition with URL. */
    if(r->kind==RESULT_SOURCE_ANSWER){
        size_t start=c->n;
        if(!r->document||!unit_add(k,c,r->document,source,ordinal,r->origin))return false;
        if(c->n==start)return true;
        Unit *u=&c->u[start];
        u->source_question=chat_dup(r->subject);u->source_answer=chat_dup(r->value);
        if(u->raw&&(strchr(u->raw,'\n')||!u->recognized||(!at(r->origin,"https://")&&!at(r->origin,"http://")))){
            u->property=u->linked=false;u->discourse=DOC_EDGE_NONE;u->recognized=true;u->scoped_result=4;
            free(u->event_key);free(u->event_actor);free(u->event_alt);u->event_key=u->event_actor=u->event_alt=NULL;
        }
        return u->source_question&&u->source_answer;
    }
    if(r->kind==RESULT_FACT){
        if(c->n==CC_UNITS){c->limited=true;return true;}
        Unit *u=&c->u[c->n++];u->source=source;u->ordinal=ordinal;u->origin=chat_dup(r->origin);if(r->origin&&!u->origin)return false;u->supplied=r->supplied;
        ChatBuf b={0};cb_fmt(&b,c->english?"%s / %s: %s":"%s / %s：%s",r->subject,r->relation,r->value);u->raw=cb_take(&b);
        if(!u->raw)return false;
        if(unsafe_term(r->subject)||unsafe_term(r->relation)||unsafe_term(r->value)||source_bound(r->subject)||source_bound(r->value)){
            /* An adopted coordinate may contain a complex description.
               Retain it verbatim and scoped; never treat its qualifiers
               as a comparable scalar or attempt an unsupported inference. */
            u->scoped_result=3;u->recognized=true;return true;
        }
        u->subject=chat_dup(kb_alias(k,"entity",r->subject));u->relation=chat_dup(kb_alias(k,"relation",r->relation));u->value=chat_dup(r->value);
        u->property=u->recognized=true;u->numeric=quantity_read(u->value,&u->number,&u->q_unit);
        return u->subject&&u->relation&&u->value;
    }
    /* Analysis and raw retrieved material do not become scalar facts.
       Their exact text and provenance are retained as scoped observations. */
    if(!unit_add(k,c,r->value,source,ordinal,r->origin))return false;
    if(c->n&&r->kind!=RESULT_SOURCE){
        Unit *u=&c->u[c->n-1];
        if(u->source==source&&u->ordinal==ordinal){u->property=u->linked=false;u->discourse=DOC_EDGE_NONE;u->recognized=true;u->scoped_result=r->kind==RESULT_CALC?1u:2u;free(u->event_key);free(u->event_actor);free(u->event_alt);u->event_key=u->event_actor=u->event_alt=NULL;}
    }
    return true;
}
static bool corpus_build(const Knowledge *k,const ContentSource *sources,size_t count,bool en,Corpus *c){
    c->english=en;c->u=calloc(CC_UNITS,sizeof(*c->u));if(!c->u)return false;
    bool ok=true;
    for(size_t i=0;i<count&&ok;i++){
        const ContentSource *s=&sources[i];
        size_t start=c->n;
        if(s->material&&s->material->writer){
            const WriterState *writer=s->material->writer;
            if(writer->plan.kind==WP_EXPOSITION){
                for(size_t j=0;j<writer->n&&ok;j++){
                    const WriteCoordinate *x=&writer->coords[j];
                    ResultItem result={0};result.kind=x->external?RESULT_SOURCE:RESULT_FACT;
                    result.subject=(char*)kb_label(k,"entity",x->subject,en);
                    result.relation=(char*)kb_label(k,"relation",x->relation,en);
                    result.value=x->selected;result.origin=x->origin;result.supplied=true;
                    ok=result_unit(k,c,&result,i,j);
                }
            }else if(s->text&&*s->text){
                ok=unit_add(k,c,s->text,i,0,"Generated fictional or proposed content, not factual evidence");
                if(ok&&c->n>start){Unit *u=&c->u[c->n-1];u->property=u->linked=u->recognized=false;u->discourse=DOC_EDGE_NONE;free(u->event_key);u->event_key=NULL;free(u->event_actor);u->event_actor=NULL;free(u->event_alt);u->event_alt=NULL;}
            }else c->limited=true;
        }else if(s->material&&s->material->author){
            if(s->text&&*s->text){ok=unit_add(k,c,s->text,i,0,"Authored communication; not factual evidence");if(ok&&c->n>start){Unit *u=&c->u[c->n-1];u->property=u->linked=u->recognized=false;u->discourse=DOC_EDGE_NONE;free(u->event_key);free(u->event_actor);free(u->event_alt);u->event_key=u->event_actor=u->event_alt=NULL;}}else c->limited=true;
        }else if(s->material&&s->material->c.u){
            const Corpus *src=&s->material->c;
            c->limited|=src->limited;
            for(size_t j=0;j<src->n&&ok;j++){
                if(c->n==CC_UNITS){c->limited=true;break;}
                Unit *u=&c->u[c->n++];
                ok=unit_clone(&src->u[j],u);
                u->source=i;u->ordinal=j;
            }
        }else if(s->result&&s->result->complete&&s->result->n){
            for(size_t j=0;j<s->result->n&&ok;j++)ok=result_unit(k,c,&s->result->items[j],i,j);
        }else if(s->text&&*s->text){
            char **parts=calloc(CHAT_DOCUMENT_SEGMENTS,sizeof(*parts));if(!parts)return false;
            size_t n=lang_notes(s->text,parts,CHAT_DOCUMENT_SEGMENTS);
            if(!n||n>=CHAT_DOCUMENT_SEGMENTS)c->limited=true;
            for(size_t j=0;j<n;j++){if(ok)ok=unit_add(k,c,parts[j],i,j,NULL);free(parts[j]);}
            free(parts);
        }else c->limited=true;
        for(size_t j=start;j<c->n&&ok;j++){
            Unit *u=&c->u[j];
            if((!s->material||(!s->material->author&&!s->material->c.u))&&s->label){
                ChatBuf b={0};cb_fmt(&b,"%s [%zu]%s%s",s->label,u->ordinal+1,u->origin?": ":"",u->origin?u->origin:"");
                char *origin=cb_take(&b);if(!origin)ok=false;else{free(u->origin);u->origin=origin;}
            }
        }
    }
    return ok;
}
/* Rhetorical analysis over the corpus: bind dimensions before comparing
 * values, and keep all parallel observations rather than inventing a
 * unique value for a conflicting subject/attribute. */
typedef struct {const char *name,*label;bool found;} Subject;
typedef struct {const char *name,*label;} Axis;
typedef struct {
    size_t representative,count;
    bool conflict;
} Cell;
typedef struct {
    Subject subjects[CC_SUBJECTS];Axis axes[CC_AXES];
    size_t ns,na;
    Cell *cells;
    bool limited,missing_target;
} Matrix;
static size_t subject_id(const Matrix *m,const char *name){for(size_t i=0;i<m->ns;i++)if(same(m->subjects[i].name,name))return i;return SIZE_MAX;}
static size_t axis_id(const Matrix *m,const char *name){for(size_t i=0;i<m->na;i++)if(same(m->axes[i].name,name))return i;return SIZE_MAX;}
static Cell *cell(Matrix *m,size_t axis,size_t subject){return &m->cells[axis*CC_SUBJECTS+subject];}
static bool comparable(const Unit *a,const Unit *b,int *order,long double *delta,const char **unit){
    if(a->numeric&&b->numeric)return quantity_order(a->number,a->q_unit,b->number,b->q_unit,order,delta,unit);
    return false;
}
static bool equal_value(const Unit *a,const Unit *b){
    int order=0;
    if(a->negative!=b->negative)return false;
    if(comparable(a,b,&order,NULL,NULL))return !order;
    return !(a->numeric||b->numeric)&&same(a->value,b->value);
}
static bool matrix_build(const Knowledge *k,const ContentRequest *p,const Corpus *c,Matrix *m){
    m->cells=calloc(CC_AXES*CC_SUBJECTS,sizeof(*m->cells));if(!m->cells)return false;
    for(size_t i=0;i<p->target_count;i++){
        const char *name=kb_alias(k,"entity",p->targets[i]);
        if(subject_id(m,name)!=SIZE_MAX){m->limited=true;continue;}
        m->subjects[m->ns++]=(Subject){name,p->targets[i],false};
    }
    for(size_t i=0;i<c->n;i++){
        const Unit *u=&c->u[i];if(!u->property)continue;
        size_t j=subject_id(m,u->subject),a=axis_id(m,u->relation);
        if(j==SIZE_MAX){
            if(p->target_count)continue;
            if(m->ns==CC_SUBJECTS){m->limited=true;continue;}
            j=m->ns++;m->subjects[j]=(Subject){u->subject,kb_label(k,"entity",u->subject,p->english),true};
        }else m->subjects[j].found=true;
        if(a==SIZE_MAX){
            if(m->na==CC_AXES){m->limited=true;continue;}
            a=m->na++;m->axes[a]=(Axis){u->relation,kb_label(k,"relation",u->relation,p->english)};
        }
        Cell *x=cell(m,a,j);
        if(!x->count)x->representative=i;else if(!equal_value(u,&c->u[x->representative]))x->conflict=true;
        x->count++;
    }
    for(size_t j=0;j<m->ns;j++)if(!m->subjects[j].found)m->missing_target=true;
    return true;
}
static bool cite_unit(ChatBuf *b,const Unit *u){return cb_fmt(b," [S%zu.%zu]",u->source+1,u->ordinal+1);}
static bool value_text(ChatBuf *b,const Unit *u,bool en){
    return (!u->negative||cb_add(b,en?"not ":"非："))&&cb_add(b,u->value)&&cite_unit(b,u);
}
static bool cell_values(ChatBuf *b,const Corpus *c,const Matrix *m,size_t ai,size_t sj){
    bool first_value=true;
    for(size_t i=0;i<c->n;i++){
        const Unit *u=&c->u[i];
        if(!u->property||!same(u->subject,m->subjects[sj].name)||!same(u->relation,m->axes[ai].name))continue;
        if(!first_value&&!cb_add(b,c->english?"; ":"／"))return false;
        first_value=false;if(!value_text(b,u,c->english))return false;
    }
    return !first_value||cb_add(b,c->english?"not supplied":"記述なし");
}
/* A comparison says what the provided observations support, not what is
 * desirable, causally proven, or universally true. Numeric deltas are
 * computed by the same quantity contract used by the deliberation path. */
static bool axis_finding(const Corpus *c,Matrix *m,size_t ai,ChatBuf *b,ContentOutput *out,bool *usable){
    bool en=c->english;*usable=false;
    size_t present=0,min=SIZE_MAX,max=SIZE_MAX;bool conflict=false,any_numeric=false,all_numeric=true,all_equal=true,signed_value=false;size_t first_index=SIZE_MAX;
    for(size_t j=0;j<m->ns;j++){
        Cell *x=cell(m,ai,j);if(!x->count)continue;present++;
        const Unit *u=&c->u[x->representative];any_numeric|=u->numeric;all_numeric&=u->numeric;signed_value|=u->negative;
        if(x->conflict)conflict=true;
        if(first_index==SIZE_MAX)first_index=j;else if(!equal_value(u,&c->u[cell(m,ai,first_index)->representative]))all_equal=false;
    }
    if(conflict){
        out->conflict=true;return cb_add(b,en?"More than one distinct observation is recorded for at least one subject; conditions or versions must be reconciled before selecting a value.":"同じ対象について異なる観測値が記録されている。条件・版の違いを確認するまで値を一つに確定できない。");
    }
    if(present<2)return cb_add(b,en?"No second recorded value is available for comparison.":"比較できる別対象の記述がない。");
    if(signed_value){
        /* Excluded values are not positive measurements. */
        if(all_equal){*usable=true;out->derived++;return cb_add(b,en?"The supplied exclusions match; they do not establish a positive value.":"提示された否定条件は一致するが、肯定値は確定しない。");}
        return cb_add(b,en?"A negative/excluded value cannot be treated as a measured value; retain the polarity of each observation.":"否定された値を測定値とみなせないため、各記述の否定を維持する。");
    }
    if(all_numeric){
        bool valid=true;const char *delta_unit=NULL;long double delta=0;
        for(size_t j=0;j<m->ns;j++){
            Cell *x=cell(m,ai,j);if(!x->count)continue;
            if(min==SIZE_MAX){min=max=j;continue;}
            const Unit *u=&c->u[x->representative];int order=0;
            if(!comparable(u,&c->u[cell(m,ai,min)->representative],&order,NULL,NULL)){valid=false;break;}
            if(order<0)min=j;
            if(!comparable(u,&c->u[cell(m,ai,max)->representative],&order,NULL,NULL)){valid=false;break;}
            if(order>0)max=j;
        }
        int order=0;
        if(valid)valid=comparable(&c->u[cell(m,ai,max)->representative],&c->u[cell(m,ai,min)->representative],&order,&delta,&delta_unit);
        if(!valid){out->conflict=true;return cb_add(b,en?"The dimensions or unit spellings are incompatible; no numeric ordering is justified.":"次元または単位表記が一致せず、数値の大小を確定できない。");}
        *usable=true;out->derived++;
        if(!order)return cb_add(b,en?"The recorded quantities are equivalent after unit normalization.":"単位を正規化すると記録された数量は等しい。");
        if(present==2){
            return cb_fmt(b,en?"%s's recorded %s exceeds %s's by %.12Lg%s%s.":"%sの%sは%sより%.12Lg%s%s大きい。",m->subjects[max].label,m->axes[ai].label,m->subjects[min].label,delta,*delta_unit?" ":"",delta_unit);
        }
        if(!cb_add(b,en?"Highest recorded value: ":"記録上の最大："))return false;
        bool first_max=true,first_min=true;
        for(size_t j=0;j<m->ns;j++)if(cell(m,ai,j)->count){
            int cmp=0;const Unit *u=&c->u[cell(m,ai,j)->representative];
            if(comparable(u,&c->u[cell(m,ai,max)->representative],&cmp,NULL,NULL)&&!cmp){
                if(!first_max&&!cb_add(b,en?", ":"、"))return false;
                first_max=false;if(!cb_add(b,m->subjects[j].label))return false;
            }
        }
        if(!cb_fmt(b,en?" (%s). Lowest recorded value: ":"（%s）。記録上の最小：",c->u[cell(m,ai,max)->representative].value))return false;
        for(size_t j=0;j<m->ns;j++)if(cell(m,ai,j)->count){
            int cmp=0;const Unit *u=&c->u[cell(m,ai,j)->representative];
            if(comparable(u,&c->u[cell(m,ai,min)->representative],&cmp,NULL,NULL)&&!cmp){
                if(!first_min&&!cb_add(b,en?", ":"、"))return false;
                first_min=false;if(!cb_add(b,m->subjects[j].label))return false;
            }
        }
        return cb_fmt(b,en?" (%s). The difference is %.12Lg%s%s.":"（%s）。差は%.12Lg%s%s。",c->u[cell(m,ai,min)->representative].value,delta,*delta_unit?" ":"",delta_unit);
    }
    if(any_numeric){out->conflict=true;return cb_add(b,en?"Numeric and non-numeric descriptions cannot establish a quantitative difference.":"数値と非数値の記述から数量差を確定できない。");}
    *usable=true;out->derived++;
    return cb_add(b,all_equal?(en?"The recorded descriptions match.":"記録された値の記述は一致する。"):(en?"The recorded descriptions differ; the material gives no basis for ranking them.":"記録された値の記述は異なるが、優劣を決める根拠はない。"));
}
static bool source_overlap(const Corpus *c){
    for(size_t i=0;i<c->n;i++)if(c->u[i].property)for(size_t j=i+1;j<c->n;j++)
        if(c->u[j].property&&c->u[i].source!=c->u[j].source&&same(c->u[i].subject,c->u[j].subject)&&same(c->u[i].relation,c->u[j].relation))return true;
    return false;
}
static bool source_findings(const Corpus *c,const Matrix *m,const ContentSource *sources,size_t count,ChatBuf *b,ContentOutput *out,bool *usable){
    bool en=c->english,ok=cb_add(b,en?"\n\n## Comparison by source":"\n\n## 資料別の比較");
    for(size_t j=0;j<m->ns&&ok;j++)for(size_t a=0;a<m->na&&ok;a++){
        const Unit *values[CONTENT_SOURCES]={0};bool inconsistent[CONTENT_SOURCES]={0};size_t covered=0;
        for(size_t i=0;i<c->n;i++){
            const Unit *u=&c->u[i];if(!u->property||!same(u->subject,m->subjects[j].name)||!same(u->relation,m->axes[a].name))continue;
            if(!values[u->source]){values[u->source]=u;covered++;}
            else if(!equal_value(values[u->source],u))inconsistent[u->source]=true;
        }
        if(!covered)continue;
        ok=cb_fmt(b,"\n\n**%s / %s.** ",m->subjects[j].label,m->axes[a].label);
        for(size_t i=0;i<count&&ok;i++){
            if(i)ok=cb_add(b,en?"; ":"／");
            if(ok)ok=cb_fmt(b,"%s: ",sources[i].label);
            if(!values[i]){if(ok)ok=cb_add(b,en?"not supplied":"記述なし");continue;}
            if(inconsistent[i]){out->conflict=true;if(ok)ok=cb_add(b,en?"inconsistent observations":"観測値が競合");continue;}
            if(ok)ok=value_text(b,values[i],en);
        }
        if(ok)ok=cb_add(b,en?".":"。");
        for(size_t i=0;i<count&&ok;i++)if(values[i]&&!inconsistent[i])for(size_t z=i+1;z<count&&ok;z++)if(values[z]&&!inconsistent[z]){
            const Unit *u=values[i],*v=values[z];int order=0;long double delta=0;const char *unit=NULL;
            if(equal_value(u,v)){*usable=true;out->derived++;ok=cb_fmt(b,en?" %s and %s report equivalent observations.":" %sと%sの記述は一致する。",sources[i].label,sources[z].label);}
            else if(!u->negative&&!v->negative&&comparable(u,v,&order,&delta,&unit)){
                *usable=true;out->derived++;ok=cb_fmt(b,en?" %s reports a value %.12Lg%s%s higher than %s.":" %sの記録値は%.12Lg%s%s大きい（比較先：%s）。",sources[order>0?i:z].label,delta,*unit?" ":"",unit,sources[order>0?z:i].label);
            }else if(!u->numeric&&!v->numeric&&!u->negative&&!v->negative){
                *usable=true;out->derived++;ok=cb_fmt(b,en?" %s and %s report different descriptions.":" %sと%sの記述は異なる。",sources[i].label,sources[z].label);
            }else{out->conflict=true;ok=cb_add(b,en?" An ordered comparison cannot be established from these values.":" これらの値の大小は確定できない。");}
        }
    }
    return ok;
}
static bool table_cell(ChatBuf *b,const char *s){
    for(;*s;s++){
        if(*s=='|'||*s=='\\'){if(!cb_add(b,"\\"))return false;}
        if(*s=='\n'||*s=='\r'){if(!cb_add(b," "))return false;}
        else if(!cb_addn(b,s,1))return false;
    }
    return true;
}
static bool matrix_render(const Corpus *c,Matrix *m,const ContentRequest *p,ChatBuf *b,ContentOutput *out,bool *usable){
    *usable=false;if(!m->na)return true;
    bool en=c->english,table=p->layout==R_TABLE,ok=true;
    if(table){
        ok=cb_add(b,en?"\n\n| Property |":"\n\n| 属性 |");
        for(size_t j=0;j<m->ns&&ok;j++)ok=cb_add(b," ")&&table_cell(b,m->subjects[j].label)&&cb_add(b," |");
        if(ok)ok=cb_add(b,en?" Interpretation |\n|---|":" 解釈 |\n|---|");
        for(size_t j=0;j<=m->ns&&ok;j++)ok=cb_add(b,"---|");
    }else if(p->mode==CONTENT_SYNTHESIZE){
        ok=cb_add(b,en?"\n\n## Integrated descriptions":"\n\n## 対象ごとの統合記述");
        for(size_t j=0;j<m->ns&&ok;j++){
            size_t n=0;for(size_t a=0;a<m->na;a++)if(cell(m,a,j)->count)n++;
            if(!n)continue;
            ok=cb_add(b,"\n\n");
            bool first_property=true;
            for(size_t a=0;a<m->na&&ok;a++)if(cell(m,a,j)->count){
                const Cell *coordinate=cell(m,a,j);
                if(!first_property)ok=cb_add(b,en?" ":"");
                first_property=false;
                if(coordinate->conflict){
                    if(ok)ok=cb_fmt(b,en?"The sources give competing descriptions of the %s of %s: ":"%sの%sについては資料間で記述が競合している：",en?m->axes[a].label:m->subjects[j].label,en?m->subjects[j].label:m->axes[a].label)&&cell_values(b,c,m,a,j)&&cb_add(b,en?".":"。");
                    out->conflict=true;
                }else{
                    const Unit *u=&c->u[coordinate->representative];
                    if(ok)ok=cb_fmt(b,en?"The recorded %s of %s is %s%s.":"資料では%sの%sは%s%sと記録されている。",
                        en?m->axes[a].label:m->subjects[j].label,en?m->subjects[j].label:m->axes[a].label,
                        en?(u->negative?"not ":""):u->value,en?u->value:(u->negative?"ではない":""))&&cite_unit(b,u);
                    /* Preserve distinct reported quantities/wording and every
                       origin even when the comparison treats values as equal. */
                    for(size_t i=0;i<c->n&&ok;i++){
                        const Unit *v=&c->u[i];if(i==coordinate->representative||!v->property||!same(v->subject,u->subject)||!same(v->relation,u->relation))continue;
                        if(strcmp(v->value,u->value))ok=cb_fmt(b,en?" The equivalent recorded value is %s%s.":" 同じ座標には%s%sと記録されている。",en?(v->negative?"not ":""):v->value,en?v->value:(v->negative?"ではない":""));
                        if(ok)ok=cite_unit(b,v);
                    }
                }
            }
            if(n>1){out->derived++;*usable=true;}
        }
    }
    if(p->mode==CONTENT_SYNTHESIZE&&m->ns==1&&!table){for(size_t a=0;a<m->na;a++)if(cell(m,a,0)->conflict)out->conflict=true;return ok;}
    if(!table)ok=ok&&cb_add(b,en?"\n\n## Findings by property":"\n\n## 属性別の分析");
    for(size_t a=0;a<m->na&&ok;a++){
        ChatBuf finding={0};bool comparable_axis=false;ok=axis_finding(c,m,a,&finding,out,&comparable_axis);*usable|=comparable_axis;
        if(table){
            if(ok)ok=cb_add(b,"\n| ")&&table_cell(b,m->axes[a].label)&&cb_add(b," |");
            for(size_t j=0;j<m->ns&&ok;j++){
                ChatBuf value={0};ok=cell_values(&value,c,m,a,j)&&cb_add(b," ")&&table_cell(b,value.s)&&cb_add(b," |");free(value.s);
            }
            if(ok)ok=cb_add(b," ")&&table_cell(b,finding.s)&&cb_add(b," |");
        }else{
            if(ok)ok=cb_fmt(b,p->layout==R_BULLETS?"\n- **%s.** ":"\n\n**%s.** ",m->axes[a].label);
            size_t seen=0;
            for(size_t j=0;j<m->ns&&ok;j++){
                if(seen++)ok=cb_add(b,en?"; ":"、");
                if(ok)ok=cb_fmt(b,"%s: ",m->subjects[j].label)&&cell_values(b,c,m,a,j);
            }
            if(ok)ok=cb_add(b,en?". ":"。")&&cb_add(b,finding.s);
        }
        free(finding.s);
    }
    return ok;
}
/* Exact proposition identity (or a shared structured concept) is the
 * join key, never topic overlap. Source-bound pronouns are not joined. */
static bool same_proposition(const Knowledge *k,const char *a,const char *b,bool en){
    if(source_bound(a)||source_bound(b))return false;
    char *x=meaning_key(a),*y=meaning_key(b);bool yes=same(x,y);free(x);free(y);if(yes)return true;
    Concept l={0},r={0};MeaningGraph empty={0};
    yes=concept_parse(k,&empty,a,en,&l)&&concept_parse(k,&empty,b,en,&r)&&l.structured&&r.structured&&!l.ambiguous&&!r.ambiguous&&concept_equal(&l,&r);
    concept_free(&l);concept_free(&r);return yes;
}
static bool link_display(ChatBuf *b,const Unit *u,bool en){
    const char *l=u->left,*r=u->right;bool ok=true;
    if(u->discourse==DOC_EDGE_WHEN)
        return cb_fmt(b,en?"The material describes \"%s\" occurring when \"%s\" occurred.":"資料は「%s」と「%s」の同時的な関係を記述している。",r,l)&&cite_unit(b,u);
    switch(u->link){
        case CV_REASON:ok=cb_fmt(b,en?"The material attributes \"%s\" to \"%s\".":"資料は「%s」の理由を「%s」としている。",r,l);break;
        case CV_CONDITION:ok=cb_fmt(b,en?"The material states a conditional relation: if \"%s\", then \"%s\".":"資料は「%s」なら「%s」という条件関係を示す。",l,r);break;
        case CV_PURPOSE:ok=cb_fmt(b,en?"The purpose stated for \"%s\" is \"%s\".":"「%s」の目的として「%s」が示されている。",r,l);break;
        case CV_SEQUENCE:ok=cb_fmt(b,en?"The material places \"%s\" before \"%s\".":"資料は「%s」に続く事象を「%s」としている。",l,r);break;
        case CV_CONTRAST:ok=cb_fmt(b,en?"The material contrasts \"%s\" with \"%s\".":"資料は「%s」と「%s」を対比している。",l,r);break;
        case CV_PRIORITY:case CV_DISTINCTION:
            /* The raw sentence retains the direction of preference or
               distinction, which may otherwise be ambiguous. */
            ok=cb_fmt(b,en?"Stated relation: %s":"提示された関係：%s",u->raw);break;
        default:ok=cb_add(b,u->raw);break;
    }
    return ok&&cite_unit(b,u);
}
/* Compose novel explanatory chains from exact endpoints. A branch is
 * shown separately; a cycle is not an independent explanation.
 * No cross-document anaphor or generic object identity is assumed. */
static bool relationship_render(const Knowledge *k,const Corpus *c,ChatBuf *b,ContentOutput *out){
    /* Independent edge views retain the original source unit and its
       proof address. A single sentence can contribute several relations
       without splitting its stored material or duplicating its evidence. */
    Unit edges[CC_EDGES];size_t n=0;bool ok=true,en=c->english;
    for(size_t i=0;i<c->n;i++)if(c->u[i].linked){
        const Unit *u=&c->u[i];size_t count=u->relations.n?u->relations.n:1;
        for(size_t j=0;j<count;j++){
            if(n==CC_EDGES){out->limited=true;break;}
            edges[n]=*u;
            if(u->relations.n){
                const DocDiscourseObservation *o=&u->relations.v[j];
                edges[n].left=o->from;edges[n].right=o->to;edges[n].discourse=o->kind;edges[n].link=discourse_link(o->kind);
            }
            n++;
        }
    }
    if(!n)return true;
    bool *joins=calloc(n*n,sizeof(*joins));if(!joins)return false;
    bool *covered=calloc(n,sizeof(*covered));if(!covered){free(joins);return false;}
    for(size_t i=0;i<n;i++)for(size_t j=0;j<n;j++){
        const Unit *a=&edges[i],*z=&edges[j];
        if(i!=j&&!a->negative&&!z->negative&&a->source==z->source&&a->link==z->link&&(a->link==CV_REASON||a->link==CV_CONDITION)&&same_proposition(k,a->right,z->left,en))joins[i*n+j]=true;
    }
    ok=cb_add(b,en?"\n\n## Relationships and explanation":"\n\n## 関係と説明");
    size_t composed=0;
    for(size_t start=0;start<n&&ok;start++){
        bool incoming=false;for(size_t j=0;j<n;j++)incoming|=joins[j*n+start];
        if(incoming)continue;
        /* Produce a path for each outgoing branch, extending only along
           unique successors. Other branches remain explicit below. */
        for(size_t branch=0;branch<n&&ok;branch++)if(joins[start*n+branch]){
            if(composed>=CC_EDGES){out->limited=true;break;}
            size_t path[16]={start,branch},len=2;bool cycle=false;
            while(len<16){
                size_t next=SIZE_MAX,options=0;
                for(size_t j=0;j<n;j++)if(joins[path[len-1]*n+j]){next=j;options++;}
                if(options!=1)break;
                for(size_t j=0;j<len;j++)if(path[j]==next)cycle=true;
                if(cycle)break;
                path[len++]=next;
            }
            if(cycle){out->limited=true;continue;}
            const Unit *a=&edges[start];
            ok=cb_add(b,a->link==CV_REASON?(en?"\n\nThe stated causal explanation connects ":"\n\n資料中の因果説明を接続すると、"):(en?"\n\nThe stated conditions form a dependency from ":"\n\n資料中の条件関係を接続すると、"));
            if(ok)ok=cb_fmt(b,en?"\"%s\"":"「%s」",a->left);
            for(size_t j=0;j<len&&ok;j++){
                const Unit *u=&edges[path[j]];covered[path[j]]=true;
                ok=cb_fmt(b,en?" to \"%s\"":"から「%s」へ",u->right)&&cite_unit(b,u);
            }
            if(ok)ok=cb_add(b,a->link==CV_REASON?(en?". These are the source's causal claims, not an independent causal proof.":"とつながる。これは資料が述べる因果関係であり、独立に実証した因果ではない。"):(en?". The consequent is conditional on the initial premise, not an established outcome.":"と依存する。帰結は最初の前提が成立する場合のもので、成立済みの事実ではない。"));
            composed++;out->derived++;
        }
    }
    /* Include standalone relations and branches not in a composed chain.
       A negative relation remains the literal, not a positive link. */
    for(size_t i=0;i<n&&ok;i++){
        const Unit *u=&edges[i];
        if(!covered[i]){
            ok=cb_add(b,"\n\n")&&(u->negative?(cb_add(b,u->raw)&&cite_unit(b,u)):link_display(b,u,en));
            if(ok&&u->discourse)out->derived++;
        }
    }
    /* Source identity and time remain distinct. Opposite ordering of
       the same stated coordinates in one document cannot establish a
       unique chronology; separate documents need context to compare. */
    for(size_t i=0;i<n&&ok;i++)for(size_t j=i+1;j<n&&ok;j++){
        const Unit *a=&edges[i],*z=&edges[j];
        if(a->source==z->source&&a->discourse==DOC_EDGE_BEFORE&&z->discourse==DOC_EDGE_BEFORE&&
           same_proposition(k,a->left,z->right,en)&&same_proposition(k,a->right,z->left,en)){
            out->conflict=true;
            ok=cb_add(b,en?"\n\nThe source gives opposite ordering for the same stated event descriptions; a unique chronology cannot be established.":"\n\n同一の事象記述に対し資料は逆の時間順序を示しており、時系列を一意に確定できない。")&&cite_unit(b,a)&&cite_unit(b,z);
        }
    }
    free(covered);free(joins);return ok;
}
/* Events use the same strict clause-coordinate identity as the
 * alternative surface realizer. Do not interpret different events as
 * incompatible values of a scalar property, or infer missing events. */
/* Merge only inside the same fully stated coordinate and polarity.
 * Each supporting observation remains individually addressable in the
 * proof register; repetitions are not additional world facts. */
static bool event_equivalent(const Unit *a,const Unit *b){
    return !a->event_contextual&&!b->event_contextual&&!a->event_qualified&&!b->event_qualified&&
        same(a->event_key,b->event_key)&&a->negative==b->negative;
}
static bool event_sentence(const Corpus *c,size_t i,bool *seen,ChatBuf *b,ContentOutput *out,bool *usable){
    const Unit *u=&c->u[i];seen[i]=true;
    bool ok=cb_add(b,u->event_alt?u->event_alt:u->raw)&&cite_unit(b,u);
    out->derived++;
    for(size_t j=i+1;j<c->n&&ok;j++){
        const Unit *v=&c->u[j];
        if(!seen[j]&&event_equivalent(u,v)){seen[j]=true;ok=cite_unit(b,v);*usable=true;}
    }
    return ok;
}
static bool event_render(const Corpus *c,ChatBuf *b,ContentOutput *out,bool *usable){
    bool en=c->english,ok=true;size_t n=0;
    for(size_t i=0;i<c->n;i++)if(c->u[i].event_key)n++;
    if(!n)return true;
    bool *seen=calloc(c->n,sizeof(*seen));if(!seen)return false;
    ok=cb_add(b,en?"\n\n## Recorded events and actions":"\n\n## 資料に記載された事象・作用");
    for(size_t i=0;i<c->n&&ok;i++){
        const Unit *u=&c->u[i];if(!u->event_key||seen[i])continue;
        ok=cb_fmt(b,en?"\n\n**%s.** ":"\n\n**%s：** ",u->event_actor);
        if(ok)ok=event_sentence(c,i,seen,b,out,usable);
        for(size_t j=i+1;j<c->n&&ok;j++){
            const Unit *v=&c->u[j];if(!v->event_key||seen[j]||u->event_contextual||v->event_contextual||!same(u->event_actor,v->event_actor))continue;
            ok=cb_add(b," ")&&event_sentence(c,j,seen,b,out,usable);
        }
    }
    for(size_t i=0;i<c->n&&ok;i++){
        const Unit *u=&c->u[i];if(!u->event_key||u->event_contextual||u->event_qualified)continue;
        for(size_t j=i+1;j<c->n&&ok;j++){
            const Unit *v=&c->u[j];if(!v->event_key||v->event_contextual||v->event_qualified||!same(u->event_key,v->event_key)||u->negative==v->negative)continue;
            out->conflict=true;
            ok=cb_add(b,en?"\n\nThe supplied statements have opposing polarity for the same stated event coordinates; reconciliation requires additional context.":"\n\n同一の事象座標について資料に肯定・否定が競合している。確定には追加の文脈が必要である。")&&cite_unit(b,u)&&cite_unit(b,v);
        }
    }
    free(seen);return ok;
}
/* The coordinate and its answer remain separate from the textual
 * support. If independently adopted answers diverge for the same
 * question, a new document cannot silently select one. */
static bool answer_conflicts(const Corpus *c,ChatBuf *b,ContentOutput *out){
    bool ok=true;
    for(size_t i=0;i<c->n&&ok;i++)for(size_t j=i+1;j<c->n&&ok;j++){
        const Unit *u=&c->u[i],*v=&c->u[j];
        if(!same(u->source_question,v->source_question)||same(u->source_answer,v->source_answer))continue;
        out->conflict=true;
        ok=cb_fmt(b,c->english?"\n\nDifferent accepted source answers for \"%s\": %s":"\n\n同一の質問「%s」に対する採用資料の回答が異なる：%s",u->source_question,u->source_answer)&&
            cite_unit(b,u)&&cb_fmt(b,c->english?" versus %s":" と %s",v->source_answer)&&cite_unit(b,v)&&
            cb_add(b,c->english?". Additional evidence or scope is needed.":"。根拠または適用範囲の追加確認が必要である。");
    }
    return ok;
}
static bool scoped_result_render(const Corpus *c,ChatBuf *b,ContentOutput *out){
    bool ok=true,started=false;
    for(size_t i=0;i<c->n&&ok;i++){
        const Unit *u=&c->u[i];if(!u->scoped_result)continue;
        if(!started){started=true;ok=cb_add(b,c->english?"\n\n## Other scoped findings":"\n\n## その他の範囲限定記述");}
        if(ok&&u->scoped_result==4)ok=cb_fmt(b,c->english?"\n\nWithin the supplied source, the answer to \"%s\" is %s.":"\n\n提示資料の範囲では「%s」への回答は%s。",u->source_question,u->source_answer)&&cite_unit(b,u);
        else if(ok)ok=cb_fmt(b,u->scoped_result==1?(c->english?"\n\nThe calculation yields %s":"\n\n計算結果は%s"):u->scoped_result==2?(c->english?"\n\nAnalysis within the supplied premises: %s":"\n\n提示前提の範囲での分析：%s"):(c->english?"\n\nRecorded description: %s":"\n\n記録された記述：%s"),u->raw)&&cite_unit(b,u);
        out->derived++;
    }
    return ok;
}
/* Recognized discourse acts are not silently relegated to an appendix.
 * Preserve the statement and its modality rather than elevating a report,
 * intention, norm or preference to an observed world fact. */
static bool rhetoric_render(const Corpus *c,ChatBuf *b,ContentOutput *out){
    bool ok=true,started=false;
    for(size_t i=0;i<c->n&&ok;i++){
        const Unit *u=&c->u[i];
        if(!u->recognized||u->property||u->linked||u->event_key||u->scoped_result)continue;
        const char *label=NULL;
        switch(u->link){
            case CV_REPORT: label=c->english?"Reported statement":"報告された記述";break;
            case CV_NORM: label=c->english?"Stated norm":"提示された規範";break;
            case CV_SCOPE: label=c->english?"Stated scope":"提示された適用範囲";break;
            case CV_ATTITUDE: label=c->english?"Stated position":"提示された立場";break;
            case CV_PREFERENCE: label=c->english?"Stated preference":"提示された選好";break;
            case CV_INTENTION: label=c->english?"Stated intention":"提示された意向";break;
            default: break;
        }
        if(!label){out->uninterpreted++;continue;}
        if(!started){started=true;ok=cb_add(b,c->english?"\n\n## Positions and scope":"\n\n## 立場・意向・適用範囲");}
        if(ok)ok=cb_fmt(b,c->english?"\n\n%s: %s":"\n\n%s：%s",label,u->raw)&&cite_unit(b,u);
        out->derived++;
    }
    return ok;
}
/* Joint realization is permitted for purely supplied text. External
 * evidence, selected versions, or calculated/accepted coordinates always
 * keep their visible proof register. The full original corpus survives
 * a compact realization in ContentMaterial. */
static bool compact_render(const Knowledge *k,const Corpus *c,const ContentRequest *p,const ContentSource *sources,size_t count,ContentOutput *out){
    const OutContract *f=p->format;
    if(count!=1||!p->document||p->mode!=CONTENT_SYNTHESIZE||p->target_count||p->layout==R_TABLE||!f||!f->handled||!c->n||c->n>SURFACE_UNITS||
        f->uppercase||f->lowercase||f->no_comma||f->json||f->quoted||f->prefix||f->suffix)return true;
    for(size_t i=0;i<count;i++)if(sources[i].result||sources[i].material)return true;
    SurfacePlan plan={0};char *owned[SURFACE_UNITS]={0};bool ok=true;
    for(size_t i=0;i<c->n&&ok;i++){
        const Unit *u=&c->u[i];SurfaceUnit *v=&plan.units[plan.n++];
        v->join=i?" ":"";v->alt[v->count++]=u->raw;
        if(u->property&&chat_is_english(u->raw)==c->english){
            const char *subject=kb_label(k,"entity",u->subject,c->english),*relation=kb_label(k,"relation",u->relation,c->english);
            ChatBuf b={0};ok=cb_fmt(&b,c->english?"The %s of %s is %s%s.":"%sの%sは%s%s。",c->english?relation:subject,c->english?subject:relation,c->english?(u->negative?"not ":""):u->value,c->english?u->value:(u->negative?"ではない":"である"));
            if(ok){owned[i]=cb_take(&b);ok=owned[i]!=NULL;if(ok)v->alt[v->count++]=owned[i];}free(b.s);
        }else if(u->event_alt&&!u->event_contextual&&!u->event_qualified&&chat_is_english(u->raw)==c->english)v->alt[v->count++]=u->event_alt;
    }
    char *base=NULL,*text=NULL,*observation=NULL;bool satisfied=false;
    if(ok)ok=contract_compose(f,&plan,&base,&text,&satisfied,&observation);
    if(ok&&satisfied){
        free(out->text);out->text=text;text=NULL;out->base=base;base=NULL;
    }
    free(base);free(text);free(observation);
    for(size_t i=0;i<c->n;i++)free(owned[i]);
    return ok;
}
static bool source_register(const Corpus *c,const ContentSource *sources,size_t count,ChatBuf *b,ChatBuf *proof){
    bool ok=cb_add(b,c->english?"\n\n## Source statements":"\n\n## 根拠となる資料記述");
    for(size_t s=0;s<count&&ok;s++){
        const char *label=sources[s].label?sources[s].label:(c->english?"supplied material":"提示資料");
        ok=cb_fmt(b,"\n\n**S%zu — %s**",s+1,label)&&cb_fmt(proof,"\nSource %zu: %s\n",s+1,label);
        for(size_t i=0;i<c->n&&ok;i++){
            const Unit *u=&c->u[i];if(u->source!=s)continue;
            ok=cb_fmt(b,"\n- [S%zu.%zu] %s",s+1,u->ordinal+1,u->raw)&&cb_fmt(proof,"[S%zu.%zu] %s\n",s+1,u->ordinal+1,u->raw);
            if(ok&&u->origin&&*u->origin)ok=cb_fmt(b,c->english?" (Evidence: %s)":"（根拠：%s）",u->origin)&&cb_fmt(proof,"Origin: %s\n",u->origin);
        }
    }
    return ok;
}
void content_output_free(ContentOutput *out){free(out->text);free(out->provenance);free(out->base);content_material_free(out->material);*out=(ContentOutput){0};}
bool content_compose(const Knowledge *k,const ContentRequest *p,const ContentSource *sources,size_t count,ContentOutput *out){
    *out=(ContentOutput){0};Corpus c={0};Matrix m={0};
    bool ok=corpus_build(k,sources,count,p->english,&c)&&matrix_build(k,p,&c,&m);ChatBuf b={0},proof={0};
    out->units=c.n;out->limited=c.limited||m.limited;
    for(size_t i=0;i<c.n;i++)if(!c.u[i].recognized)out->uninterpreted++;
    bool en=p->english,usable=false;
    const char *genre=p->genre?p->genre:p->mode==CONTENT_COMPARE?(en?"Comparison":"比較"):p->mode==CONTENT_ANALYZE?(en?"Analysis":"分析"):(en?"Integrated explanation":"統合説明");
    if(ok&&c.n){
        ok=cb_fmt(&b,"## %s\n\n",genre)&&cb_fmt(&b,en?"The following findings are limited to the %zu supplied source(s).":"以下は提示された%zu件の資料の範囲での記述・分析である。",count);
        if(ok){if(p->mode==CONTENT_COMPARE&&count>1&&source_overlap(&c))ok=source_findings(&c,&m,sources,count,&b,out,&usable);else ok=matrix_render(&c,&m,p,&b,out,&usable);}
        if(ok&&m.missing_target){
            ok=cb_add(&b,en?"\n\nNo property observations were found for: ":"\n\n次の指定対象については属性記述を確認できない：");
            for(size_t i=0;i<m.ns&&ok;i++)if(!m.subjects[i].found)ok=cb_fmt(&b,"%s%s",m.subjects[i].label,i+1<m.ns?"; ":"");
        }
        if(ok)ok=relationship_render(k,&c,&b,out);
        if(ok)ok=event_render(&c,&b,out,&usable);
        if(ok)ok=scoped_result_render(&c,&b,out);
        if(ok)ok=rhetoric_render(&c,&b,out);
        if(ok)ok=answer_conflicts(&c,&b,out);
        if(ok&&out->uninterpreted)ok=cb_fmt(&b,en?"\n\n%zu source unit(s) could not be integrated semantically; their literal wording is retained below.":"\n\n%zu件の記述は意味関係を統合できていないため、以下に原文を保持する。",out->uninterpreted);
        if(ok&&out->limited)ok=cb_add(&b,en?"\n\nThe source or composition exceeded the current interpretation bounds.":"\n\n資料または内容構成が現在の処理上限を超えている。");
        if(ok)ok=source_register(&c,sources,count,&b,&proof);
        out->complete=!out->limited&&!out->uninterpreted&&!m.missing_target&&!out->conflict&&
            (p->mode==CONTENT_COMPARE?usable&&!out->conflict:out->derived>0||m.na>0);
        if(ok&&b.n&&b.n<=CHAT_DOCUMENT_MAX){
            out->text=cb_take(&b);out->provenance=cb_take(&proof);ok=out->text&&out->provenance;
        }else if(ok)out->limited=true;
    }
    if(ok&&out->text&&out->complete)ok=compact_render(k,&c,p,sources,count,out);
    if(ok&&out->text&&out->complete){
        out->material=calloc(1,sizeof(*out->material));if(!out->material)ok=false;
        else{out->material->c=c;c=(Corpus){0};}
    }
    free(b.s);free(proof.s);free(m.cells);corpus_free(&c);
    if(!ok)content_output_free(out);
    return ok;
}
