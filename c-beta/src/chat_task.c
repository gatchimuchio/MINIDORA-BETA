/* SPDX-License-Identifier: Apache-2.0 */
#include "chat_internal.h"
static bool at(const char *s,const char *p){
    while(*p){if(!*s||tolower((unsigned char)*s++)!=tolower((unsigned char)*p++))return false;}return true;
}
static const char *find(const char *s,const char *p){for(;*s;s++)if(at(s,p))return s;return NULL;}
static bool any(const char *s,const char *const *v,size_t n){for(size_t i=0;i<n;i++)if(find(s,v[i]))return true;return false;}
static bool head(const char *s,const char *const *v,size_t n){for(size_t i=0;i<n;i++)if(at(s,v[i]))return true;return false;}
static const char *polite(const char *s){
    const char *const p[]={"please ","could you ","can you ","would you "};
    for(size_t i=0;i<sizeof(p)/sizeof(*p);i++)if(at(s,p[i]))return s+strlen(p[i]);
    return s;
}
static void finish(char *s){
    size_t n=strlen(s);
    while(n&&(isspace((unsigned char)s[n-1])||s[n-1]=='.'||s[n-1]=='!'||s[n-1]=='?'||s[n-1]==';'))s[--n]=0;
    if(n>=3&&(!strcmp(s+n-3,"。")||!strcmp(s+n-3,"！")||!strcmp(s+n-3,"？")||!strcmp(s+n-3,"；")))s[n-3]=0;
}
static bool action(const char *s){
    s=polite(s);
    const char *const en[]={"calculate ","compute ","convert ","what ","who ","when ","where ","which ","why ","how ","explain ","describe ","compare ","find ","search ","write ","draft ","compose ","prepare ","generate ","create ","summarize ","paraphrase ","rephrase ","rewrite ","turn ","format ","organize ","show ","revise ","edit ","check ","verify ","list ","give me ","tell me ","save ","select ","open ","restore ","delete ","list named "};
    const char *const ja[]={"計算して","計算してください","換算して","教えて","説明して","調べて","比較して","書いて","作成して","作って","要約して","言い換えて","にして","表示して","修正して","確認して","検索して","保存して","選択して","復元して","？"};
    return head(s,en,sizeof(en)/sizeof(*en))||any(s,ja,sizeof(ja)/sizeof(*ja))||strchr(s,'?')!=NULL;
}
void task_free(TaskPlan *p){for(size_t i=0;i<p->n;i++)free(p->steps[i].request);*p=(TaskPlan){0};}
static const char *transition(const char *s,bool *dependent){
    const char *const next[]={"then ","next, ","next ","after that, ","after that ","続けて、","続けて","次に、","次に","その後、","その後","そのうえで、","その上で、"};
    const char *const separate[]={"separately, ","separately ","independently, ","independently ","別件として、","別件として","独立に、","別途、"};
    for(size_t i=0;i<sizeof(next)/sizeof(*next);i++)if(at(s,next[i])){*dependent=true;return s+strlen(next[i]);}
    for(size_t i=0;i<sizeof(separate)/sizeof(*separate);i++)if(at(s,separate[i])){*dependent=false;return s+strlen(separate[i]);}
    return NULL;
}
bool task_plan(const char *input,TaskPlan *p){
    *p=(TaskPlan){0};p->english=chat_is_english(input);
    /* Colon-delimited passages, reference registration, quotations and
       premise scopes remain unit requests. Do not split story plot text. */
    if(strlen(input)>CHAT_TEXT_MAX||strpbrk(input,":\"")||strstr(input,"：")||strstr(input,"「")||strstr(input,"『"))return true;
    char *parts[TASK_MAX]={0};size_t n=lang_notes(input,parts,TASK_MAX);
    if(n==1&&action(parts[0])&&!find(parts[0],"write a story")&&!find(parts[0],"物語")){
        const char *const markers[]={" and then ","、次に、","、続けて、","。次に、","、その結果を"};
        for(size_t j=0;j<sizeof(markers)/sizeof(*markers);j++){
            const char *z=find(parts[0],markers[j]);if(!z)continue;
            const char *tail=z+strlen(markers[j]);
            if(j==4)tail=z+strlen("、");
            if(!action(tail))continue;
            char *first=chat_slice(parts[0],(size_t)(z-parts[0]));char *second=chat_dup(tail);
            if(!first||!second){free(first);free(second);free(parts[0]);return false;}
            if(!action(first)){free(first);free(second);continue;}
            p->handled=p->valid=true;p->n=2;p->steps[0]=(TaskStep){first,false};p->steps[1]=(TaskStep){second,true};
            free(parts[0]);return true;
        }
    }
    if(n<2||!action(parts[0])||find(parts[0],"write a story")||find(parts[0],"物語")){for(size_t i=0;i<n;i++)free(parts[i]);return true;}
    bool saw=false,valid=true;
    for(size_t i=1;i<n;i++){
        bool dep=false;const char *s=transition(parts[i],&dep);
        if(s)saw=true;
        else {valid=false;break;}
    }
    if(!saw){for(size_t i=0;i<n;i++)free(parts[i]);return true;}
    p->handled=true;p->valid=valid;
    if(valid){
        for(size_t i=0;i<n;i++){
            bool dep=false;const char *s=i?transition(parts[i],&dep):parts[i];
            if(!s||!action(s)){p->valid=false;break;}
            char *v=chat_trim(s);if(!v){task_free(p);for(size_t j=0;j<n;j++)free(parts[j]);return false;}
            p->steps[p->n++]=(TaskStep){v,dep};
        }
    }
    for(size_t i=0;i<n;i++)free(parts[i]);
    return true;
}
void artifact_free(ArtifactPlan *p){free(p->genre);free(p->topic);free(p->control);*p=(ArtifactPlan){0};}
static const char *delimiter(const char *s,size_t *w){
    for(const char *p=s;*p;p++){
        if(*p==':'||*p=='\n'){*w=1;return p;}
        if(at(p,"：")){*w=3;return p;}
    }
    *w=0;return s+strlen(s);
}
static char *span(const char *a,const char *b){
    char *v=chat_slice(a,(size_t)(b-a)),*t=v?chat_trim(v):NULL;free(v);return t;
}
static bool parse_genre(ArtifactPlan *p,const char *s,const char *stop){
    const char *const verbs[]={"write ","draft ","prepare ","create ","compose ","generate ","produce ","make "};
    const char *a=s;
    for(size_t i=0;i<sizeof(verbs)/sizeof(*verbs);i++)if(at(a,verbs[i])){a+=strlen(verbs[i]);break;}
    if(at(a,"a "))a+=2;else if(at(a,"an "))a+=3;else if(at(a,"the "))a+=4;
    if(a>=stop)return true;
    p->genre=span(a,stop);if(!p->genre)return false;finish(p->genre);return true;
}
bool artifact_plan(const char *input,ArtifactPlan *p){
    *p=(ArtifactPlan){0};size_t width=0;const char *end=delimiter(input,&width);
    if((size_t)(end-input)>CHAT_TEXT_MAX)return true;
    char *h=span(input,end);if(!h)return false;
    const char *s=polite(h);p->english=chat_is_english(s);
    const char *const rephrase[]={"paraphrase ","rephrase ","rewrite in other words","in your own words","言い換え","別の表現","別の言い回し"};
    const char *const writes[]={"write ","draft ","prepare ","create ","compose ","generate ","produce ","turn ","make "};
    const char *const ja_writes[]={"を書いて","を作成して","を作って","にして","にまとめて","を起草して","を執筆して"};
    const char *const ref[]={"the reference","retained reference","参照資料"};
    const char *const draft[]={"the draft","current draft","active document","下書き","前の文書"};
    const char *const previous[]={"the previous answer","the last answer","the result","the answer above","previous response","that answer","that result","直前の回答","前の回答","直前の結果","その回答","その結果","計算結果","調査結果","検索結果"};
    const char *const inline_mark[]={"from these notes","from the following notes","from this material","from the following material","based on these notes","based on the following notes","using these notes","using the following notes","from the supplied material","素材から","メモから","資料から","次のメモ","次の素材","以下の資料","以下のメモ"};
    const char *const summaries[]={"summarize ","summary of ","要約"};
    const char *const bullets[]={"bullet points","bullet list","箇条書き"};
    const char *const tables[]={"as a table","into a table","表形式","表に"};
    bool rw=(head(s,rephrase,3)||find(s,"言い換えて")||find(s,"別の表現にして")||find(s,"別の言い回しにして")||(at(s,"rewrite ")&&find(s,"in your own words"))),wr=head(s,writes,sizeof(writes)/sizeof(*writes))||any(s,ja_writes,sizeof(ja_writes)/sizeof(*ja_writes));
    bool sum=any(s,summaries,sizeof(summaries)/sizeof(*summaries)),bullet=any(s,bullets,sizeof(bullets)/sizeof(*bullets)),table=any(s,tables,sizeof(tables)/sizeof(*tables));
    bool in=any(s,inline_mark,sizeof(inline_mark)/sizeof(*inline_mark));
    bool r=any(s,ref,sizeof(ref)/sizeof(*ref)),d=any(s,draft,sizeof(draft)/sizeof(*draft)),a=any(s,previous,sizeof(previous)/sizeof(*previous));
    size_t owners=(size_t)r+(size_t)d+(size_t)a;
    if(!rw&&!wr&&!sum&&!bullet&&!table){free(h);return true;}
    /* Existing explicit section / structured requests and old literal edit
       contracts retain their earlier route. Only a source-bound operation
       or an explicit semantic rewrite is compiled here. */
    const char *about=p->english?find(s," about "):find(s,"について");
    const char *const fiction[]={"story","scene","poem","haiku","fiction","dialogue","物語","小説","詩","俳句","会話劇"};
    bool topic=wr&&!rw&&!in&&!owners&&!width&&about&&!any(s,fiction,sizeof(fiction)/sizeof(*fiction));
    if(!rw&&!in&&!owners&&!topic){free(h);return true;}
    p->handled=true;p->valid=owners<=1&&!(width&&owners);
    p->owner=topic?ART_TOPIC:r?ART_REFERENCE:d?ART_DRAFT:a?ART_PREVIOUS:width?ART_INLINE:ART_NO_SOURCE;
    p->literal=width?end+width:NULL;p->layout=table?R_TABLE:bullet?R_BULLETS:R_PARAGRAPHS;
    p->op=rw?ART_REPHRASE:topic?ART_WRITE:sum?ART_SUMMARY:table||bullet?ART_FORMAT:ART_WRITE;
    p->control=h;
    if(topic){
        const char *start=p->english?about+7:s,*stop=p->english?s+strlen(s):about;
        if(p->english){
            const char *const tails[]={" in bullet"," as a table"," in exactly"," for beginners"," for children"," in plain"," briefly"," in detail"};
            for(size_t i=0;i<sizeof(tails)/sizeof(*tails);i++){const char *z=find(start,tails[i]);if(z&&z<stop)stop=z;}
        }
        p->topic=span(start,stop);if(!p->topic){artifact_free(p);return false;}finish(p->topic);
        if(!*p->topic)p->valid=false;
    }
    if(p->op==ART_WRITE){
        /* Keep an open genre label, not an enumerated topic. */
        const char *stop=topic&&p->english?about:s+strlen(s);
        const char *const cuts[]={" from "," using "," based on "," with "," into "};
        if(p->english&&at(s,"turn ")){const char *z=find(s," into ");if(z){s=z+6;}}
        else for(size_t i=0;i<sizeof(cuts)/sizeof(*cuts);i++){const char *z=find(s,cuts[i]);if(z&&z<stop)stop=z;}
        if(p->english){if(!parse_genre(p,s,stop)){artifact_free(p);return false;}}
        else {
            const char *label=chat_contains(s,"メール")?"メール":chat_contains(s,"報告")?"報告書":chat_contains(s,"提案")?"提案書":chat_contains(s,"論説")?"論説文":"文書";
            p->genre=chat_dup(label);if(!p->genre){artifact_free(p);return false;}
        }
        if(!p->genre||!*p->genre||strlen(p->genre)>256)p->valid=false;
    }
    return true;
}
/* Recognized relation transformations are re-parsed and checked for
 * identical orientation, polarity and operands. Nonmatching spans remain
 * source material rather than being silently rewritten. */
static bool frame_match(const ConvFrame *a,const ConvFrame *b){
    return a->relation==b->relation&&a->negative==b->negative&&
        a->left&&b->left&&chat_equal(a->left,b->left)&&
        ((a->right&&b->right&&chat_equal(a->right,b->right))||(!a->right&&!b->right))&&
        ((a->subject&&b->subject&&chat_equal(a->subject,b->subject))||(!a->subject&&!b->subject));
}
static char *surface_case(const char *s,bool initial){
    char *v=chat_dup(s);if(!v)return NULL;
    const char *const words[]={"the ","a ","an ","we ","you ","they ","he ","she ","it "};
    if(head(v,words,sizeof(words)/sizeof(*words)))v[0]=(char)(initial?toupper((unsigned char)v[0]):tolower((unsigned char)v[0]));
    return v;
}
static bool property_alternative(const char *s,char **out){
    Knowledge empty={0},a={0},b={0};ChatBuf form={0},alt={0};bool ok=true;
    if(!passage_fact(&empty,&a,s)||a.count!=1){kb_close(&a);return true;}
    Fact *f=&a.facts[0];char *literal=chat_dup(s);if(!literal){kb_close(&a);return false;}finish(literal);
    bool en=chat_is_english(s);
    if(en){
        /* Exactly reconstruct the input grammar before changing it. This
           excludes compound or otherwise partially parsed statements. */
        const char *const articles[]={"","The "};
        const char *const apostrophes[]={"'s","’s"};
        for(size_t i=0;i<2&&!alt.n;i++)for(size_t j=0;j<2&&!alt.n;j++){
            free(form.s);form=(ChatBuf){0};cb_fmt(&form,"%s%s%s %s is %s",articles[i],f->subject,apostrophes[j],f->relation,f->value);
            if(chat_equal(form.s,literal))cb_fmt(&alt,"The %s of %s%s is %s.",f->relation,i?"the ":"",f->subject,f->value);
        }
        for(size_t i=0;i<2&&!alt.n;i++){
            free(form.s);form=(ChatBuf){0};cb_fmt(&form,"The %s of %s%s is %s",f->relation,i?"the ":"",f->subject,f->value);
            if(chat_equal(form.s,literal))cb_fmt(&alt,"%s%s's %s is %s.",articles[i],f->subject,f->relation,f->value);
        }
    }else {
        cb_fmt(&form,"%sの%sは%sです",f->subject,f->relation,f->value);
        size_t vn=strlen(f->value);
        bool adjective_like=(vn>=3&&!strcmp(f->value+vn-3,"い"))||(vn>=9&&!strcmp(f->value+vn-9,"かった"));
        if(chat_equal(form.s,literal)&&!adjective_like)cb_fmt(&alt,"%sの%sは%sである。",f->subject,f->relation,f->value);
        else{
            free(form.s);form=(ChatBuf){0};cb_fmt(&form,"%sの%sは%sである",f->subject,f->relation,f->value);
            if(chat_equal(form.s,literal))cb_fmt(&alt,"%sの%sは%sです。",f->subject,f->relation,f->value);
        }
    }
    ok=!form.failed&&!alt.failed;
    if(ok&&alt.n&&passage_fact(&empty,&b,alt.s)&&b.count==1&&chat_equal(f->subject,b.facts[0].subject)&&chat_equal(f->relation,b.facts[0].relation)&&chat_equal(f->value,b.facts[0].value)){
        *out=cb_take(&alt);ok=*out!=NULL;
    }
    free(literal);free(form.s);free(alt.s);kb_close(&a);kb_close(&b);return ok;
}
static bool clause_alternative(const Knowledge *k,const char *s,char **out){
    if(!chat_is_english(s)){bool ok=morph_register_ja(k,s,out);if(!ok||*out)return ok;return property_alternative(s,out);}
    DocObservation o={0};bool ok=doc_observation(k,s,&o);
    if(ok&&o.alternate){*out=o.alternate;o.alternate=NULL;}
    doc_observation_free(&o);
    if(ok&&!*out)ok=property_alternative(s,out);
    return ok;
}
static bool rephrase_unit(const Knowledge *k,const char *s,bool productive,char **out){
    *out=NULL;size_t n=strlen(s);
    if(!n||n>CHAT_TEXT_MAX||s[n-1]=='?'||s[n-1]=='!'||strstr(s,"！")||strpbrk(s,"\"\r\n")||strstr(s,"？")||strstr(s,"「")||strstr(s,"『")||strstr(s,"“")||s[0]=='#')return true;
    Knowledge vocab=*k;vocab.facts=NULL;vocab.count=vocab.capacity=0;vocab.memory_path=NULL;
    ConvPlan a={0},b={0};
    if(!conv_parse(&vocab,s,NULL,&a))return false;
    if(!a.handled||a.ambiguous||a.contextual||a.act!=CV_RESPOND||a.count!=1||!a.frames[0].right){conv_free(&a);return productive?clause_alternative(k,s,out):property_alternative(s,out);}
    const ConvFrame *f=&a.frames[0];ChatBuf text={0};
    /* Alternate surface forms bind the same full operand spans. Do not
       alter embedded negation, tense, numbers, qualification or quotation. */
    if(f->english){
        char *l=surface_case(f->left,false),*r=surface_case(f->right,false),*li=surface_case(f->left,true),*ri=surface_case(f->right,true);
        if(!l||!r||!li||!ri){free(l);free(r);free(li);free(ri);conv_free(&a);return false;}
        if(f->relation==CV_REASON&&find(s," because "))cb_fmt(&text,"Because %s, %s.",l,r);
        else if(f->relation==CV_REASON&&at(s,"because "))cb_fmt(&text,"%s because %s.",ri,l);
        else if(f->relation==CV_CONDITION&&at(s,"if "))cb_fmt(&text,"Provided that %s, %s.",l,r);
        else if(f->relation==CV_CONDITION&&(find(s," provided that ")||at(s,"provided that ")))cb_fmt(&text,"If %s, %s.",l,r);
        else if(f->relation==CV_CONTRAST&&find(s," but "))cb_fmt(&text,"Although %s, %s.",l,r);
        else if(f->relation==CV_CONTRAST&&at(s,"although "))cb_fmt(&text,"%s but %s.",li,r);
        else if(f->relation==CV_PURPOSE&&find(s," so that "))cb_fmt(&text,"%s in order that %s.",f->right,f->left);
        else if(f->relation==CV_PURPOSE&&find(s," in order that "))cb_fmt(&text,"%s so that %s.",f->right,f->left);
        free(l);free(r);free(li);free(ri);
    }else{
        if(f->relation==CV_REASON&&(strstr(s,"ので")||strstr(s,"から、"))&&!strstr(s,"という理由で"))cb_fmt(&text,"%sという理由で、%s。",f->left,f->right);
        else if(f->relation==CV_REASON&&strstr(s,"という理由で、"))cb_fmt(&text,"%sので、%s。",f->left,f->right);
        else if(f->relation==CV_CONDITION&&(strstr(s,"なら")||strstr(s,"場合、"))&&!strstr(s,"という条件で"))cb_fmt(&text,"%sという条件で、%s。",f->left,f->right);
        else if(f->relation==CV_CONDITION&&strstr(s,"という条件で、"))cb_fmt(&text,"%sなら、%s。",f->left,f->right);
    }
    bool ok=!text.failed;
    /* The parser normalizes terminal punctuation only. A question or
       exclamation is not a declarative sentence to paraphrase here. */
    if(ok&&text.n&&!chat_equal(s,text.s)&&s[n-1]!='!'&&!strstr(s,"！")){
        ok=conv_parse(&vocab,text.s,NULL,&b);
        if(ok&&b.handled&&!b.ambiguous&&!b.contextual&&b.act==CV_RESPOND&&b.count==1&&frame_match(f,&b.frames[0])){*out=cb_take(&text);ok=*out!=NULL;}
    }
    free(text.s);conv_free(&a);conv_free(&b);if(ok&&productive&&!*out)ok=clause_alternative(k,s,out);return ok;
}
bool artifact_realize(const Knowledge *k,const ArtifactPlan *p,const char *source,char **candidate,size_t *changed,size_t *units,const ContentMaterial *source_material,ContentMaterial **material){
    *material=NULL;*candidate=NULL;*changed=0;*units=0;if(!source||!*source)return true;
    /* Generic authorship can use the same semantic content engine when
       a source fully supports integrated facts/relationships, rather
       than mechanically restating independent sentences. Correspondence
       and explicit rhetoric retain their specialized roles. */
    if(p->op==ART_WRITE&&(p->owner==ART_INLINE||p->owner==ART_REFERENCE||p->owner==ART_DRAFT)&&p->genre&&
       !find(p->genre,"email")&&!find(p->genre,"letter")&&!find(p->genre,"e-mail")&&!find(p->genre,"メール")&&!discourse_anchor(source)){
        ContentRequest request={0};request.mode=CONTENT_SYNTHESIZE;request.english=p->english;request.genre=p->genre;request.layout=p->layout;
        ContentSource body={p->english?"Supplied material":"提示資料",source,source_material,NULL};ContentOutput generated={0};
        if(!content_compose(k,&request,&body,1,&generated))return false;
        if(generated.complete&&generated.derived&&generated.units>1&&!generated.conflict){
            *candidate=generated.text;generated.text=NULL;*material=generated.material;generated.material=NULL;*units=generated.units;*changed=generated.derived;content_output_free(&generated);return true;
        }
        content_output_free(&generated);
    }
    if(p->op==ART_SUMMARY||p->op==ART_FORMAT||(p->op==ART_WRITE&&p->layout==R_TABLE)){
        RequestPlan r={0};r.kind=p->op==ART_SUMMARY?R_SOURCE_SUMMARY:R_SOURCE_REWRITE;r.layout=p->layout;r.english=p->english;r.source=(char*)source;
        return request_document(&r,candidate);
    }
    char **parts=calloc(CHAT_DOCUMENT_SEGMENTS,sizeof(*parts));if(!parts)return false;
    size_t n=lang_sentences(source,parts,CHAT_DOCUMENT_SEGMENTS);*units=n;
    ChatBuf out={0};bool ok=true;
    bool correspondence=p->op==ART_WRITE&&p->genre&&(find(p->genre,"email")||find(p->genre,"e-mail")||find(p->genre,"letter")||find(p->genre,"メール"));
    if(p->op==ART_WRITE&&p->genre&&*p->genre&&!correspondence)ok=cb_fmt(&out,"## %s\n\n",p->genre);
    for(size_t i=0;i<n;i++){
        char *alt=NULL;
        if(ok)ok=rephrase_unit(k,parts[i],p->op==ART_REPHRASE,&alt);
        if(ok){if(alt)(*changed)++;if(i)ok=cb_add(&out,"\n");if(ok&&p->op==ART_WRITE&&p->layout==R_BULLETS)ok=cb_add(&out,"- ");if(ok)ok=cb_add(&out,alt?alt:parts[i]);}
        free(alt);free(parts[i]);
    }
    free(parts);
    if(ok&&n&&out.n<=CHAT_DOCUMENT_MAX&&(p->op!=ART_REPHRASE||*changed)){
        if(correspondence)ok=compose_correspondence(out.s,p->english,candidate);
        else {*candidate=cb_take(&out);ok=*candidate!=NULL;}
    }
    free(out.s);return ok;
}

void result_free(ResultSet *r){
    for(size_t i=0;i<r->n;i++){ResultItem *a=&r->items[i];free(a->subject);free(a->relation);free(a->value);free(a->origin);}
    *r=(ResultSet){0};
}
bool result_add(ResultSet *r,ResultKind kind,const char *subject,const char *relation,const char *value,const char *origin,bool supplied){
    if(r->n==RESULT_MAX){r->complete=false;return true;}
    ResultItem *a=&r->items[r->n++];
    *a=(ResultItem){kind,chat_dup(subject),chat_dup(relation),chat_dup(value),chat_dup(origin),supplied};
    return a->subject&&a->relation&&a->value&&a->origin;
}
bool result_material(const ResultSet *r,bool en,char **source){
    *source=NULL;if(!r->complete||!r->n)return true;
    ChatBuf b={0};bool ok=true;
    for(size_t i=0;i<r->n&&ok;i++){
        const ResultItem *a=&r->items[i];size_t n=strlen(a->value);
        if(i)ok=cb_add(&b,"\n\n");
        if(!ok)break;
        if(a->kind==RESULT_CALC)ok=cb_fmt(&b,en?"The calculation yields %s":"計算結果は%sです",a->value);
        else if(a->kind==RESULT_ANALYSIS)ok=cb_fmt(&b,en?"Analysis within the supplied premises: %s":"提示前提の範囲での分析：%s",a->value);
        else if(a->kind==RESULT_SOURCE)ok=cb_fmt(&b,en?"The retrieved material states: %s":"取得資料には次の記述があります：%s",a->value);
        else if(a->supplied)ok=en?cb_fmt(&b,"According to the supplied material, the recorded %s of %s is %s",a->relation,a->subject,a->value):cb_fmt(&b,"提示資料によると、%sの%sは%sです",a->subject,a->relation,a->value);
        else if(en)ok=cb_fmt(&b,"The recorded %s of %s is %s",a->relation,a->subject,a->value);
        else ok=cb_fmt(&b,"記録上、%sの%sは%sです",a->subject,a->relation,a->value);
        if(ok&&(!n||(a->value[n-1]!='.'&&a->value[n-1]!='!'&&a->value[n-1]!='?'&&!(n>=3&&(!strcmp(a->value+n-3,"。")||!strcmp(a->value+n-3,"！")||!strcmp(a->value+n-3,"？"))))))ok=cb_add(&b,en?".":"。");
        if(ok&&*a->origin)ok=cb_fmt(&b,en?"\nEvidence: %s":"\n根拠：%s",a->origin);
    }
    if(ok&&b.n<=CHAT_DOCUMENT_MAX){*source=cb_take(&b);ok=*source!=NULL;}
    free(b.s);return ok;
}

/* Named documents are explicit owners and independent from session facts.
   Names can be quoted; unquoted names are the complete remaining span. */
void named_draft_request_free(NamedDraftRequest *r){free(r->name);*r=(NamedDraftRequest){0};}
static void nd_free(NamedDraft *d){free(d->name);for(size_t i=0;i<d->n;i++){free(d->versions[i]);content_material_free(d->materials[i]);}*d=(NamedDraft){0};}
void named_drafts_free(NamedDrafts *d){for(size_t i=0;i<d->n;i++)nd_free(&d->items[i]);*d=(NamedDrafts){0};}
size_t named_draft_find(const NamedDrafts *d,const char *name){for(size_t i=0;i<d->n;i++)if(chat_equal(d->items[i].name,name))return i;return SIZE_MAX;}
const char *named_draft_version(const NamedDraft *d,size_t revision){
    if(!d->n)return NULL;
    if(!revision)return d->versions[d->n-1];
    if(revision>d->revision||revision<=d->revision-d->n)return NULL;
    return d->versions[revision-(d->revision-d->n)-1];
}
const ContentMaterial *named_draft_material(const NamedDraft *d,size_t revision){
    if(!named_draft_version(d,revision))return NULL;
    return d->materials[revision?revision-(d->revision-d->n)-1:d->n-1];
}
static bool nd_push(NamedDraft *d,const char *text,const ContentMaterial *material){
    if(d->n&&!strcmp(d->versions[d->n-1],text))return true;
    if(d->revision==SIZE_MAX)return false;
    char *copy=chat_dup(text);ContentMaterial *snapshot=NULL;
    if(!copy||!content_material_clone(material,&snapshot)){free(copy);return false;}
    if(d->n==NAMED_DRAFT_VERSIONS){
        free(d->versions[0]);content_material_free(d->materials[0]);
        memmove(d->versions,d->versions+1,(d->n-1)*sizeof(*d->versions));
        memmove(d->materials,d->materials+1,(d->n-1)*sizeof(*d->materials));d->n--;
    }
    d->versions[d->n]=copy;d->materials[d->n++]=snapshot;d->revision++;return true;
}
bool named_draft_save(NamedDrafts *d,const char *name,const char *text,const ContentMaterial *material){
    if(!name||!*name||!text||!*text||strlen(text)>CHAT_DOCUMENT_MAX)return false;
    size_t i=named_draft_find(d,name);
    if(i==SIZE_MAX){
        if(d->n>=NAMED_DRAFT_MAX)return false;
        i=d->n;d->items[i].name=chat_dup(name);
        if(!d->items[i].name||!nd_push(&d->items[i],text,material)){nd_free(&d->items[i]);return false;}
        d->n++;
    }else if(!nd_push(&d->items[i],text,material))return false;
    d->active=i;d->active_valid=true;return true;
}
bool named_draft_commit(NamedDrafts *d,char **working,ContentMaterial **working_material,const char *text,bool update,ContentMaterial **pending){
    char *copy=chat_dup(text);if(!copy)return false;
    bool unchanged=*working&&!strcmp(*working,text);
    const ContentMaterial *material=*pending?*pending:unchanged?*working_material:NULL;
    if(update&&d->active_valid){
        if(d->active>=d->n||!nd_push(&d->items[d->active],text,material)){free(copy);return false;}
    }else d->active_valid=false;
    if(*pending||!unchanged){content_material_free(*working_material);*working_material=*pending;*pending=NULL;}
    free(*working);*working=copy;return true;
}
void named_draft_delete(NamedDrafts *d,size_t index){
    if(index>=d->n)return;
    nd_free(&d->items[index]);memmove(d->items+index,d->items+index+1,(d->n-index-1)*sizeof(*d->items));d->n--;
    d->items[d->n]=(NamedDraft){0};
    if(d->active_valid){if(d->active==index)d->active_valid=false;else if(d->active>index)d->active--;}
}
bool named_draft_parse(const char *input,NamedDraftRequest *r){
    *r=(NamedDraftRequest){0};char *v=chat_trim(input);if(!v)return false;finish(v);
    const char *s=polite(v);r->english=chat_is_english(s);
    if(chat_equal(s,"list named drafts")||chat_equal(s,"show saved drafts")||chat_equal(s,"保存した下書きの一覧を表示して")){
        r->op=ND_LIST;r->valid=true;free(v);return true;
    }
    static const struct {const char *prefix;NamedDraftOp op;} prefixes[]={
        {"save the draft as ",ND_SAVE},{"save this draft as ",ND_SAVE},{"save the document as ",ND_SAVE},
        {"select draft named ",ND_SELECT},{"open draft named ",ND_SELECT},{"select document named ",ND_SELECT},
        {"show draft named ",ND_SHOW},{"show document named ",ND_SHOW},
        {"restore draft named ",ND_RESTORE},{"delete draft named ",ND_DELETE},
        {"下書きを保存：",ND_SAVE},{"下書きを保存:",ND_SAVE},
        {"下書きを選択：",ND_SELECT},{"下書きを選択:",ND_SELECT},
        {"下書きを表示：",ND_SHOW},{"下書きを表示:",ND_SHOW},
        {"下書きを復元：",ND_RESTORE},{"下書きを復元:",ND_RESTORE},
        {"下書きを削除：",ND_DELETE},{"下書きを削除:",ND_DELETE}
    };
    const char *a=NULL;for(size_t i=0;i<sizeof(prefixes)/sizeof(*prefixes);i++)if(at(s,prefixes[i].prefix)){
        a=s+strlen(prefixes[i].prefix);r->op=prefixes[i].op;break;
    }
    const char *z=NULL;
    if(!a&&at(s,"下書きを「")){
        const char *tail=strstr(s+strlen("下書きを「"),"」として保存して");
        if(tail&&!tail[strlen("」として保存して")]){a=s+strlen("下書きを「");z=tail;r->op=ND_SAVE;}
    }
    if(!a){free(v);return true;}
    const char *tail=NULL;
    if(!z){
        const char *const open[]={"\"","「","『"},*const close[]={"\"","」","』"};
        for(size_t i=0;i<3;i++)if(at(a,open[i])){a+=strlen(open[i]);z=strstr(a,close[i]);if(z)tail=z+strlen(close[i]);else{free(v);return true;}break;}
        if(!z){
            const char *mark=r->english?find(a," version "):find(a," 第");
            if(mark){z=mark;tail=mark;}else z=a+strlen(a);
        }
    }
    r->name=span(a,z);if(!r->name){free(v);return false;}
    bool valid=*r->name&&strlen(r->name)<=128&&!strpbrk(r->name,"\r\n:\";")&&!strstr(r->name,"：")&&!strstr(r->name,"「")&&!strstr(r->name,"」");
    if(tail&&*tail){
        while(isspace((unsigned char)*tail))tail++;
        if(at(tail,"version "))tail+=8;else if(at(tail,"第"))tail+=3;else valid=false;
        char *end=NULL;unsigned long num=strtoul(tail,&end,10);
        if(end==tail||!num||num>1000000000ul||(*end&&strcmp(end,"版")))valid=false;
        else r->revision=(size_t)num;
    }
    if(r->revision&&r->op!=ND_SHOW&&r->op!=ND_RESTORE)valid=false;
    if(r->op==ND_RESTORE&&!r->revision)valid=false;
    r->valid=valid;free(v);return true;
}
