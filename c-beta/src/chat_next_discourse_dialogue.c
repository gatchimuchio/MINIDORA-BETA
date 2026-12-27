/* SPDX-License-Identifier: Apache-2.0 */
#include "chat_next_discourse.h"
#include "chat_hds_meaning.h"

/* 明示発話記録。話者、受話者、発話内容、発話作用を別座標として
 * 保存する。引用文の命題を世界事実として採用せず、受話者や発話者
 * が明示されない場合に会話の順序のみから人物を割り当てない。 */
typedef enum {NDD_NONE,NDD_SAY,NDD_ASK,NDD_TELL,NDD_ANSWER,NDD_EXPLAIN,NDD_WARN,NDD_PROMISE,NDD_REPORT,NDD_SHOUT,NDD_WHISPER,NDD_REMARK} NDDVerb;
typedef enum {NDD_CONTENT,NDD_SPEAKER,NDD_LISTENER} NDDRole;
typedef struct {const char*base,*past,*third;NDDVerb v;} NDDForm;
static const NDDForm ndd_forms[]={
    {"say","said","says",NDD_SAY},{"speak","spoke","speaks",NDD_SAY},
    {"ask","asked","asks",NDD_ASK},{"inquire","inquired","inquires",NDD_ASK},{"enquire","enquired","enquires",NDD_ASK},
    {"tell","told","tells",NDD_TELL},{"inform","informed","informs",NDD_TELL},{"remind","reminded","reminds",NDD_TELL},
    {"reply","replied","replies",NDD_ANSWER},{"answer","answered","answers",NDD_ANSWER},{"respond","responded","responds",NDD_ANSWER},
    {"explain","explained","explains",NDD_EXPLAIN},{"clarify","clarified","clarifies",NDD_EXPLAIN},
    {"warn","warned","warns",NDD_WARN},{"caution","cautioned","cautions",NDD_WARN},
    {"promise","promised","promises",NDD_PROMISE},{"pledge","pledged","pledges",NDD_PROMISE},
    {"report","reported","reports",NDD_REPORT},{"announce","announced","announces",NDD_REPORT},{"state","stated","states",NDD_REPORT},
    {"claim","claimed","claims",NDD_REPORT},{"declare","declared","declares",NDD_REPORT},
    {"shout","shouted","shouts",NDD_SHOUT},{"yell","yelled","yells",NDD_SHOUT},{"exclaim","exclaimed","exclaims",NDD_SHOUT},
    {"whisper","whispered","whispers",NDD_WHISPER},{"murmur","murmured","murmurs",NDD_WHISPER},
    {"remark","remarked","remarks",NDD_REMARK},{"comment","commented","comments",NDD_REMARK},{"mention","mentioned","mentions",NDD_REMARK}
};
typedef struct{NDDVerb v;unsigned form;NDSpan actor,receiver,content,proof;bool script;} NDDSpeech;
typedef struct{NDDRole role;NDDVerb v;unsigned form;NDSpan actor,receiver,content,topic;bool fragment,infinitive,quoted;} NDDQuery;
static NDDVerb ndd_verb(const char*s,unsigned*form){
    for(size_t i=0;i<sizeof ndd_forms/sizeof*ndd_forms;i++){
        const NDDForm*f=ndd_forms+i;
        if(!strcmp(s,f->base)){*form=LX_BASE;return f->v;}
        if(!strcmp(s,f->past)){*form=LX_PAST;return f->v;}
        if(!strcmp(s,f->third)){*form=LX_THIRD;return f->v;}
    }
    return NDD_NONE;
}
static bool ndd_dative(NDDVerb v){return v==NDD_TELL||v==NDD_ASK||v==NDD_WARN||v==NDD_PROMISE||v==NDD_ANSWER;}
static bool ndd_matchverb(NDDVerb q,NDDVerb a){
    return q==a||(q==NDD_SAY&&a!=NDD_NONE);
}
static bool ndd_det(const char*s){return ND_IS(s,"a","an","the");}
static bool ndd_modal(const char*s){
    return ND_IS(s,"if","unless","although","whether","maybe","perhaps","possibly","probably","would","could","should","may","might","must","will","can","allegedly","supposedly","reportedly","seemed","seems","planned","wanted","hoped","intended","attempted","not","never","no","neither","nor")||strstr(s,"n't")!=NULL;
}
static bool ndd_nominal(const Knowledge*k,const NDWord*w,size_t a,size_t z){
    if(a>=z||z-a>9||ndd_det(w[z-1].key))return false;
    for(size_t i=a;i<z;i++){
        unsigned form=0;const char*s=w[i].key;
        if(ndd_verb(s,&form)||ndd_modal(s)||ND_IS(s,"and","or","but","that","which","who","what","why","where","when","how","to","at","with","for","from","in","on","by","do","does","did","have","has","had","is","was","were","are","am","he","she","it","him","her","his","hers","they","them","their","i","me","we","us","you","your","this","those","these","there","someone","anyone"))return false;
        if(i>a&&!isupper((unsigned char)*w[i].s.a)&&
           (lexical_verb_known(k,s,LX_PAST)||lexical_verb_known(k,s,LX_THIRD))){
            LexSenses x={0};if(!k->lexicon||!lexicon_nominal_senses(k->lexicon,s,LEX_EN,&x)||!x.n||x.limited)return false;
        }
    }
    return true;
}
static NDSpan ndd_span(const NDWord*w,size_t a,size_t z){return a<z?(NDSpan){w[a].s.a,w[z-1].s.z}:(NDSpan){0};}
static bool ndd_eq(NDSpan a,NDSpan b,bool nominal){
    if(!a.a||!b.a)return !a.a&&!b.a;
    NDWord w[ND_WORD_LIMIT],x[ND_WORD_LIMIT];size_t n=nd_words(a,w,ND_WORD_LIMIT),m=nd_words(b,x,ND_WORD_LIMIT),i=0,j=0;
    if(nominal){while(i<n&&ndd_det(w[i].key))i++;while(j<m&&ndd_det(x[j].key))j++;}
    return nd_words_equal(w+i,n-i,x+j,m-j);
}
static bool ndd_content_same(NDSpan a,NDSpan b){
    if(!ndd_eq(a,b,false))return false;
    /* Preserve interrogative versus declarative surfaces if both include
       explicit terminating punctuation. */
    if(nd_suffix(a,"?")!=nd_suffix(b,"?")&&(nd_suffix(a,"?")||nd_suffix(b,"?")))return false;
    return true;
}
typedef struct{NDSpan whole,text;} NDDQuote;
static bool ndd_open_at(const char*p,const char*end,size_t*width,const char**close){
    if(p>=end)return false;
    if(*p=='"'){*width=1;*close="\"";return true;}
    if(end-p>=3&&!strncmp(p,"“",3)){*width=3;*close="”";return true;}
    if(end-p>=3&&!strncmp(p,"‘",3)){*width=3;*close="’";return true;}
    if(end-p>=3&&!strncmp(p,"「",3)){*width=3;*close="」";return true;}
    return false;
}
static bool ndd_quote(const char**pp,const char*end,NDDQuote*q){
    const char*p=*pp;size_t width=0;const char*close=NULL;
    while(p<end&&!ndd_open_at(p,end,&width,&close))p++;
    if(p==end){*pp=end;return false;}
    const char*a=p+width,*z=a;size_t n=strlen(close);
    while((size_t)(end-z)>=n&&strncmp(z,close,n))z++;
    if((size_t)(end-z)<n){*pp=end;return false;}
    q->whole=(NDSpan){p,z+n};q->text=nd_trim((NDSpan){a,z});
    *pp=z+n;return true;
}
static NDSpan ndd_trim_content(NDSpan s){
    s=nd_trim(s);
    /* Attribution comma inside quote is not part of the quoted words. */
    while(s.z>s.a&&s.z[-1]==',')s.z--;
    return nd_trim(s);
}
static bool ndd_adverb(const char*s){
    return ND_IS(s,"then","later","finally","quickly","slowly","quietly","loudly","softly","calmly","angrily","politely","kindly","gently","sadly","happily","immediately","simply","firmly","solemnly","again","also");
}
static bool ndd_tag(const Knowledge*k,NDSpan s,bool after,NDDSpeech*out){
    NDWord w[ND_WORD_LIMIT];size_t n=nd_words(s,w,ND_WORD_LIMIT);
    if(n<2||n>18)return false;
    size_t a=0;while(a<n&&ndd_adverb(w[a].key))a++;
    size_t v=n;unsigned form=0;NDDVerb verb=NDD_NONE;
    for(size_t j=a;j<n;j++){
        if(ndd_modal(w[j].key))return false;
        unsigned f=0;NDDVerb x=ndd_verb(w[j].key,&f);
        if(x){if(v<n)return false;v=j;verb=x;form=f;}
    }
    if(!verb||v==n||form==LX_BASE)return false;
    size_t b=v+1,z=n;while(b<z&&ndd_adverb(w[b].key))b++;
    while(z>b&&ndd_adverb(w[z-1].key))z--;
    NDSpan actor={0},receiver={0};
    if(v>a){
        size_t ae=v;while(ae>a&&ndd_adverb(w[ae-1].key))ae--;
        if(!ndd_nominal(k,w,a,ae))return false;
        actor=ndd_span(w,a,ae);
        if(b<z){
            bool to=!strcmp(w[b].key,"to");if(to)b++;
            else if(!strcmp(w[b].key,"with")&&b+1==z)b++;
            else if(!ndd_dative(verb))return false;
            if(b<z){if(!ndd_nominal(k,w,b,z))return false;receiver=ndd_span(w,b,z);}
            else if(to)return false;
        }
    }else{
        if(!after||b>=z)return false;
        size_t d=b;while(d<z&&strcmp(w[d].key,"to"))d++;
        if(!ndd_nominal(k,w,b,d))return false;
        actor=ndd_span(w,b,d);
        if(d<z){if(!ndd_nominal(k,w,d+1,z))return false;receiver=ndd_span(w,d+1,z);}
    }
    *out=(NDDSpeech){verb,form,actor,receiver,{0},s,false};return true;
}
static bool ndd_tag_same(const NDDSpeech*a,const NDDSpeech*b){
    return a->v==b->v&&a->form==b->form&&ndd_eq(a->actor,b->actor,true)&&
        ((!a->receiver.a||!b->receiver.a)||ndd_eq(a->receiver,b->receiver,true));
}
static bool ndd_marker(const char*s){return ND_IS(s,"that","whether","if","what","who","whom","where","when","why","how","to","about");}
static bool ndd_clause_start(const Knowledge*k,const NDWord*w,size_t a,size_t z){
    if(a>=z)return false;
    if(ND_IS(w[a].key,"i","you","he","she","it","they","we","this","that","there"))return a+1<z;
    for(size_t j=a+1;j<z&&j-a<=5;j++)
        if(ND_IS(w[j].key,"was","were","is","are","am","did","do","does","had","has","have","can","would","could","will","might","must")||
           (!isupper((unsigned char)*w[j].s.a)&&(lexical_verb_known(k,w[j].key,LX_PAST)||lexical_verb_known(k,w[j].key,LX_THIRD))))return true;
    return false;
}
static bool ndd_indirect(const Knowledge*k,NDSpan s,NDDSpeech*out){
    NDWord w[ND_WORD_LIMIT];size_t n=nd_words(s,w,ND_WORD_LIMIT);
    if(n<3||n>100||nd_suffix(s,"?"))return false;
    for(const char*p=s.a;p<s.z;p++){
        size_t width=0;const char*close=NULL;if(ndd_open_at(p,s.z,&width,&close)||*p==';')return false;
    }
    size_t a=0;while(a<n&&ndd_adverb(w[a].key))a++;
    unsigned form=0;NDDVerb verb=NDD_NONE;size_t v=n;
    for(size_t j=a+1;j<n;j++){
        unsigned f=0;NDDVerb x=ndd_verb(w[j].key,&f);
        if(!x||f==LX_BASE)continue;
        size_t z=j;while(z>a&&ndd_adverb(w[z-1].key))z--;
        if(!ndd_nominal(k,w,a,z))continue;
        v=j;verb=x;form=f;break;
    }
    if(v==n||v+1>=n)return false;
    size_t subend=v;while(subend>a&&ndd_adverb(w[subend-1].key))subend--;
    NDSpan actor=ndd_span(w,a,subend),receiver={0};
    size_t c=v+1;while(c<n&&ndd_adverb(w[c].key))c++;
    if(c>=n)return false;
    bool introduced_to=!strcmp(w[c].key,"to")&&ND_IS(w[v].key,"said","says","spoke","speaks","replied","replies","responded","responds","explained","explains","whispered","whispers","shouted","shouts","remarked","remarks");
    if(introduced_to)c++;
    if(c>=n)return false;
    if((introduced_to||ndd_dative(verb))&&!ndd_marker(w[c].key)){
        size_t m=c+1;while(m<n&&!ndd_marker(w[m].key))m++;
        if(m<n&&ndd_nominal(k,w,c,m)){receiver=ndd_span(w,c,m);c=m;}
        else{
            /* Complementizer omission is common. Bind an explicit
               receiver only where one unique nominal / finite clause
               boundary is actually identifiable. */
            size_t selected=SIZE_MAX;
            for(size_t j=c+1;j<n&&j-c<=8;j++)if(ndd_nominal(k,w,c,j)&&ndd_clause_start(k,w,j,n)){
                if(selected!=SIZE_MAX)return false;
                selected=j;
            }
            if(selected!=SIZE_MAX){receiver=ndd_span(w,c,selected);c=selected;}
            else if(introduced_to||verb==NDD_TELL||verb==NDD_WARN)return false;
        }
    }
    if(!strcmp(w[c].key,"that"))c++;
    if(c>=n)return false;
    if((verb==NDD_TELL||introduced_to)&&!receiver.a)return false;
    *out=(NDDSpeech){verb,form,actor,receiver,ndd_span(w,c,n),s,false};return true;
}
static bool ndd_script_row(const Knowledge*k,NDSpan line,NDDSpeech*out,bool*quoted){
    *quoted=false;line=nd_trim(line);
    const char*colon=memchr(line.a,':',(size_t)(line.z-line.a));if(!colon||colon-line.a>75||colon+1==line.z)return false;
    NDWord w[ND_WORD_LIMIT];size_t n=nd_words((NDSpan){line.a,colon},w,ND_WORD_LIMIT);
    if(!n||n>10||!isupper((unsigned char)*w[0].s.a))return false;
    if(ND_IS(w[0].key,"title","note","subject","heading","chapter","section","summary","warning","answer","question","date","time","from","to","topic","http","https","source","status","result","location","description","instructions","definition","references","example","name","age","city","country","birth","birthplace","occupation","nationality","population","price","color","colour","author","manufacturer","weight","height","area","product","model","employer"))return false;
    size_t d=0;while(d<n&&strcmp(w[d].key,"to"))d++;
    if(!ndd_nominal(k,w,0,d))return false;
    NDSpan receiver={0};if(d<n){if(!ndd_nominal(k,w,d+1,n))return false;receiver=ndd_span(w,d+1,n);}
    NDSpan content=nd_trim((NDSpan){colon+1,line.z});
    const char*p=content.a;NDDQuote quote;
    if(ndd_quote(&p,content.z,&quote)&&quote.whole.a==content.a&&quote.whole.z==content.z){
        *quoted=true;content=quote.text;
    }
    if(content.a==content.z)return false;
    NDDVerb v=nd_suffix(content,"?")?NDD_ASK:NDD_SAY;
    *out=(NDDSpeech){v,0,ndd_span(w,0,d),receiver,ndd_trim_content(content),line,true};return true;
}
static bool ndd_qparse(const Knowledge*k,const char*q,NDDQuery*out){
    memset(out,0,sizeof *out);
    NDSpan text=nd_question(nd_text(q));
    NDWord w[ND_WORD_LIMIT];size_t n=nd_words(text,w,ND_WORD_LIMIT);
    if(n<2||n>70)return false;
    const char*p=text.a;NDDQuote quote={0},extra;
    if(ndd_quote(&p,text.z,&quote)&&ndd_quote(&p,text.z,&extra))return false;
    if(quote.text.a){out->content=ndd_trim_content(quote.text);out->quoted=true;}
    bool who=ND_IS(w[0].key,"who","whom"),what=!strcmp(w[0].key,"what");
    if(!who&&!what)return false;
    size_t a=1;
    if(who&&a+1<n&&ND_IS(w[a].key,"was","is")&&!strcmp(w[a+1].key,"speaking")&&out->content.a){
        out->role=NDD_SPEAKER;out->v=NDD_SAY;out->form=!strcmp(w[a].key,"was")?LX_PAST:LX_THIRD;return true;
    }
    if(what&&a+1<n&&ND_IS(w[a].key,"was","is")&&n>=4&&ND_IS(w[n-1].key,"reply","answer","response","question")){
        size_t end=n-1;NDSpan actor=ndd_span(w,a+1,end);
        if(actor.a&&actor.z-actor.a>=3&&actor.z[-1]=='s'&&actor.z[-2]=='\''){
            actor.z-=2;out->actor=actor;out->role=NDD_CONTENT;
            out->v=!strcmp(w[n-1].key,"question")?NDD_ASK:NDD_ANSWER;
            out->form=!strcmp(w[a].key,"was")?LX_PAST:LX_THIRD;return true;
        }
    }
    if(a+1<n&&ND_IS(w[a].key,"words","phrase","sentence","question")){
        if(!strcmp(w[a].key,"words")||!strcmp(w[a].key,"phrase"))out->fragment=true;
        a++;
    }
    bool inverted=a<n&&ND_IS(w[a].key,"did","does","do");
    if(inverted){out->form=!strcmp(w[a].key,"did")?LX_PAST:!strcmp(w[a].key,"does")?LX_THIRD:LX_BASE;a++;}
    unsigned form=0;NDDVerb verb=NDD_NONE;size_t v=n;
    for(size_t j=a;j<n;j++){
        if(quote.whole.a&&w[j].s.a>=quote.whole.a&&w[j].s.a<quote.whole.z)continue;
        unsigned f=0;NDDVerb x=ndd_verb(w[j].key,&f);
        if(!x||(inverted&&f!=LX_BASE)||(!inverted&&j!=a))continue;
        if(inverted&&!ndd_nominal(k,w,a,j))continue;
        v=j;verb=x;form=f;break;
    }
    if(v==n)return false;
    if(!inverted&&!who)return false;
    out->v=verb;if(!inverted)out->form=form;
    out->role=what?NDD_CONTENT:inverted?NDD_LISTENER:NDD_SPEAKER;
    if(inverted)out->actor=ndd_span(w,a,v);
    size_t b=v+1,end=n;
    /* Remove an explicitly quoted phrase from the role parse, retaining
       any prefixes "the words", and its trailing bound recipient. */
    if(quote.whole.a){
        size_t l=b;while(l<end&&w[l].s.a<quote.whole.a)l++;
        size_t r=l;while(r<end&&w[r].s.z<=quote.whole.z)r++;
        if(l==r)return false;
        if(l>b){
            if(l-b==2&&!strcmp(w[b].key,"the")&&ND_IS(w[b+1].key,"words","phrase","sentence","question"))out->fragment=ND_IS(w[b+1].key,"words","phrase");
            else return false;
        }
        b=r;
        if(b<end&&!strcmp(w[b].key,"to"))b++;
        else if(b<end)return false;
        if(b<end){if(!ndd_nominal(k,w,b,end)||out->role==NDD_LISTENER)return false;out->receiver=ndd_span(w,b,end);}
        return out->role!=NDD_CONTENT;
    }
    if(out->role==NDD_CONTENT&&end>=b+2&&!strcmp(w[end-2].key,"to")&&!strcmp(w[end-1].key,"do")){
        out->infinitive=true;end-=2;
    }
    if(out->role==NDD_CONTENT){
        size_t t=b;while(t<end&&strcmp(w[t].key,"about"))t++;
        if(t<end){if(t+1>=end)return false;out->topic=ndd_span(w,t+1,end);end=t;}
        if(b<end&&!strcmp(w[b].key,"to"))b++;
        if(b<end&&!(end-b==2&&!strcmp(w[b].key,"in")&&!strcmp(w[b+1].key,"reply"))){
            if(!ndd_nominal(k,w,b,end))return false;
            out->receiver=ndd_span(w,b,end);
        }
        return true;
    }
    if(out->role==NDD_LISTENER){
        if(b<end&&!strcmp(w[end-1].key,"to"))end--;
        if(b<end&&!strcmp(w[b].key,"that"))b++;
        if(b<end)out->content=ndd_span(w,b,end);
        return true;
    }
    if(b<end&&ndd_dative(verb)&&!ndd_marker(w[b].key)){
        size_t m=b+1;while(m<end&&!ndd_marker(w[m].key))m++;
        if(ndd_nominal(k,w,b,m)){out->receiver=ndd_span(w,b,m);b=m;}
    }
    if(b<end&&!strcmp(w[b].key,"that"))b++;
    if(b<end)out->content=ndd_span(w,b,end);
    /* An unbound "Who said that?" is not an utterance coordinate. */
    return out->content.a||out->receiver.a;
}
/* Meaning observations are source-local and query-independent. A matrix
   speech event is asserted; its content remains in the complement only.
   The qualifier preserves parser domain (script vs ordinary attribution),
   not a hypothetical speaker or generated answer. */
static const char*ndd_base(NDDVerb v){
    switch(v){
        case NDD_SAY:return "say";case NDD_ASK:return "ask";case NDD_TELL:return "tell";
        case NDD_ANSWER:return "answer";case NDD_EXPLAIN:return "explain";
        case NDD_WARN:return "warn";case NDD_PROMISE:return "promise";case NDD_REPORT:return "report";
        case NDD_SHOUT:return "shout";case NDD_WHISPER:return "whisper";case NDD_REMARK:return "remark";
        default:return NULL;
    }
}
static bool ndd_copy(char**value,NDSpan s){
    *value=s.a?nd_slice(s):NULL;return !s.a||*value!=NULL;
}
static NDSpan ndd_value(const char*s){return s?nd_text(s):(NDSpan){0};}
static HmTime ndd_time(unsigned form){return form==LX_PAST?HM_PAST:form==LX_THIRD||form==LX_BASE?HM_PRESENT:HM_TENSE_ANY;}
static bool ndd_observation(HmGraph*g,const NDDSpeech*s){
    if(!s->actor.a||!s->content.a||!s->proof.a||s->content.z<=s->content.a)return true;
    /* Role proof must include each observed surface; in particular an
       attribution cannot be borrowed across an absent speaker tag. */
    if(s->actor.a<s->proof.a||s->actor.z>s->proof.z||s->content.a<s->proof.a||s->content.z>s->proof.z||
       (s->receiver.a&&(s->receiver.a<s->proof.a||s->receiver.z>s->proof.z)))return true;
    HmFrame f={.scope=HM_ASSERT,.relation=HM_PREDICATE,.speech=true,.tense=ndd_time(s->form),
        .source_positioned=true,.source_offset=(size_t)(s->proof.a-g->body)};
    f.predicate=chat_dup(ndd_base(s->v));f.qualifier=chat_dup(s->script?"dialogue-script":"dialogue-matrix");
    bool ok=f.predicate&&f.qualifier&&ndd_copy(&f.role[HM_SUBJECT],s->actor)&&
       ndd_copy(&f.role[HM_RECIPIENT],s->receiver)&&ndd_copy(&f.role[HM_COMPLEMENT],s->content)&&
       ndd_copy(&f.source,s->proof)&&strstr(g->body,f.source)&&hm_graph_add(g,&f);
    hm_frame_free(&f);return ok;
}
static bool ndd_lines(const Knowledge*k,const char*body,const char*end,HmGraph*g){
    const char*p=body;size_t script_count=0;NDSpan first={0};
    bool distinct=false;
    const char*qp=body;NDDQuote quote={0};bool have=ndd_quote(&qp,end,&quote);
    while(p<end){
        const char*z=memchr(p,'\n',(size_t)(end-p));if(!z)z=end;
        NDDSpeech s={0};bool quoted=false;
        while(have&&quote.whole.z<=p)have=ndd_quote(&qp,end,&quote);
        bool inside=have&&quote.whole.a<z&&p<quote.whole.z&&(quote.whole.a<p||quote.whole.z>z);
        if(!inside&&ndd_script_row(k,(NDSpan){p,z},&s,&quoted)){
            script_count++;
            if(!first.a)first=s.actor;
            else if(!ndd_eq(first,s.actor,true))distinct=true;
        }
        p=z<end?z+1:end;
    }
    p=body;qp=body;have=ndd_quote(&qp,end,&quote);
    while(p<end){
        const char*z=memchr(p,'\n',(size_t)(end-p));if(!z)z=end;
        NDDSpeech s={0};bool quoted=false;
        while(have&&quote.whole.z<=p)have=ndd_quote(&qp,end,&quote);
        bool inside=have&&quote.whole.a<z&&p<quote.whole.z&&(quote.whole.a<p||quote.whole.z>z);
        if(!inside&&ndd_script_row(k,(NDSpan){p,z},&s,&quoted)&&((script_count>=2&&distinct)||quoted||s.receiver.a)&&
           !ndd_observation(g,&s))return false;
        p=z<end?z+1:end;
    }
    return true;
}
static bool ndd_quotes(const Knowledge*k,const char*body,const char*end,HmGraph*g){
    const char*p=body,*previous_end=body;NDDQuote quote;size_t count=0;
    while(ndd_quote(&p,end,&quote)){
        if(++count>512){g->limited=true;return true;}
        const char*left=quote.whole.a;
        while(left>previous_end&&quote.whole.a-left<800&&!strchr(".!?;\n",left[-1]))left--;
        const char*right=quote.whole.z;
        bool next_quote=false;
        while(right<end&&right-quote.whole.z<800){
            size_t width=0;const char*close=NULL;
            if(ndd_open_at(right,end,&width,&close)){next_quote=true;break;}
            if(strchr(".!?;\n",*right))break;
            right++;
        }
        NDDSpeech b={0},a={0};
        bool before=ndd_tag(k,nd_trim((NDSpan){left,quote.whole.a}),false,&b);
        bool after=!next_quote&&ndd_tag(k,nd_trim((NDSpan){quote.whole.z,right}),true,&a);
        /* If two reporting tags exist, both must agree. */
        if(before&&after&&!ndd_tag_same(&b,&a)){previous_end=quote.whole.z;continue;}
        if(before||after){
            NDDSpeech s=before?b:a;
            if(!s.receiver.a&&after)s.receiver=a.receiver;
            s.content=ndd_trim_content(quote.text);
            s.proof=(NDSpan){before?left:quote.whole.a,after?right:quote.whole.z};
            if(!ndd_observation(g,&s))return false;
        }
        previous_end=quote.whole.z;
    }
    return true;
}
/* The generic sentence splitter may interpret punctuation inside a curly
   quote as a sentence boundary. Keep quote ranges in global coordinates
   so the indirect parser never processes a quotation's embedded clause. */
static bool ndd_indirect_observe(const Knowledge*k,const char*body,const char*end,HmGraph*g){
    const char*p=body,*qp=body;NDSpan s;size_t n=0;
    NDDQuote quote={0};bool have=ndd_quote(&qp,end,&quote);
    while(nd_next_sentence(&p,end,&s)){
        if(++n>ND_UNIT_LIMIT){g->limited=true;return true;}
        while(have&&quote.whole.z<=s.a)have=ndd_quote(&qp,end,&quote);
        if(have&&quote.whole.a<s.z&&s.a<quote.whole.z)continue;
        NDDSpeech speech={0};if(ndd_indirect(k,s,&speech)&&!ndd_observation(g,&speech))return false;
    }
    return true;
}
bool hm_observe_dialogue(const Knowledge*k,const char*body,HmGraph*g){
    if(!k||!body||!g)return false;
    if(g->body&&strcmp(body,g->body))return false;
    if(!g->body)g->body=body;
    body=g->body;
    if(strlen(body)>CHAT_DOCUMENT_MAX){g->limited=true;return true;}
    const char*end=body+strlen(body);
    /* Do not turn an incomplete quotation tail into independent script or
       indirect-report facts. The remaining source is incomplete. */
    for(const char*p=body;p<end;){
        size_t width=0;const char*close=NULL;
        if(!ndd_open_at(p,end,&width,&close)){p++;continue;}
        const char*z=strstr(p+width,close);
        if(!z){end=p;g->limited=true;break;}
        p=z+strlen(close);
    }
    return ndd_lines(k,body,end,g)&&ndd_quotes(k,body,end,g)&&ndd_indirect_observe(k,body,end,g);
}
/* Convert the original grammar's request hypothesis into shared role/tense
   coordinates. Query text constrains matching; it is never a proof. */
static bool ndd_request(const Knowledge*k,const char*q,HmRequests*out){
    NDDQuery x;if(!ndd_qparse(k,q,&x))return true;
    HmRequest r={0};HmFrame*f=&r.frame;
    f->predicate=chat_dup(ndd_base(x.v));f->qualifier=chat_dup(x.quoted?"dialogue-quoted-request":"dialogue-request");
    f->speech=true;f->relation=HM_PREDICATE;f->scope=HM_ASSERT;f->tense=ndd_time(x.form);
    f->complement=x.infinitive?1u:0u;
    r.ask=x.role==NDD_CONTENT?HM_COMPLEMENT:x.role==NDD_SPEAKER?HM_SUBJECT:HM_RECIPIENT;
    r.open=x.fragment;
    bool ok=f->predicate&&f->qualifier&&ndd_copy(&f->role[HM_SUBJECT],x.actor)&&ndd_copy(&f->role[HM_RECIPIENT],x.receiver)&&
       ndd_copy(&f->role[HM_COMPLEMENT],x.content)&&ndd_copy(&f->role[HM_TOPIC],x.topic)&&hm_request_add(out,&r);
    hm_frame_free(f);return ok;
}
static bool ndd_project(const HmGraph*g,const HmRequest*q,Evidence*out){
    const HmFrame*r=&q->frame;const char*value=NULL,*source=NULL;
    unsigned ignored=0;NDDVerb verb=ndd_verb(r->predicate,&ignored);
    for(size_t j=0;j<g->n;j++){
        const HmFrame*f=g->v+j;
        if(f->scope!=HM_ASSERT||f->negative||f->modal||!f->speech||f->relation!=HM_PREDICATE||!f->qualifier||
           !(chat_equal(f->qualifier,"dialogue-matrix")||chat_equal(f->qualifier,"dialogue-script"))||
           !f->role[HM_SUBJECT]||!f->role[HM_COMPLEMENT]||!ndd_matchverb(verb,ndd_verb(f->predicate,&ignored)))continue;
        if(f->tense!=HM_TENSE_ANY&&r->tense!=f->tense)continue;
        if(r->role[HM_SUBJECT]&&!ndd_eq(ndd_value(r->role[HM_SUBJECT]),ndd_value(f->role[HM_SUBJECT]),true))continue;
        if(r->role[HM_RECIPIENT]&&!ndd_eq(ndd_value(r->role[HM_RECIPIENT]),ndd_value(f->role[HM_RECIPIENT]),true))continue;
        NDSpan content=ndd_value(f->role[HM_COMPLEMENT]);
        if(r->role[HM_COMPLEMENT]){
            NDSpan asked=ndd_value(r->role[HM_COMPLEMENT]);
            if(!(q->open?nd_text_contains(content,asked):ndd_eq(asked,content,false)))continue;
            if(!q->open&&chat_equal(r->qualifier,"dialogue-quoted-request")&&nd_suffix(asked,"?")&&!nd_suffix(content,"?"))continue;
        }
        if(r->role[HM_TOPIC]&&!nd_text_contains(content,ndd_value(r->role[HM_TOPIC])))continue;
        if(r->complement&&!nd_prefix(content,"to "))continue;
        const char*candidate=f->role[q->ask];
        if(!candidate||!*candidate||!f->source||!strstr(g->body,f->source)||!strstr(f->source,candidate))continue;
        if(value&&!(q->ask==HM_COMPLEMENT?ndd_content_same(ndd_value(value),ndd_value(candidate)):ndd_eq(ndd_value(value),ndd_value(candidate),true)))return true;
        if(!value){value=candidate;source=f->source;}
    }
    return !value||evidence_add(out,value,"提示資料の発話者・受話者・内容の明示座標",source,"reading-next-discourse-dialogue-v1");
}
bool hm_dialogue_surface_project(const Knowledge*k,const HmGraph*g,const char*q,Evidence*out,bool*polar){
    if(!k||!g||!g->body||!q||!out||!polar||out->n)return true;
    *polar=false;
    if(g->limited||strlen(q)>CHAT_QUERY_MAX)return true;
    HmRequests r={0};bool ok=ndd_request(k,q,&r);
    for(size_t j=0;j<r.n&&ok&&!r.limited;j++)ok=ndd_project(g,r.v+j,out);
    hm_requests_free(&r);return ok;
}
bool reading_next_discourse_dialogue(const Knowledge*k,const char*body,const ReadIndex*idx,const char*q,Evidence*out,bool*polar){
    (void)idx;
    if(!k||!body||!q||!out||!polar||out->n)return true;
    *polar=false;
    if(strlen(body)>CHAT_DOCUMENT_MAX||strlen(q)>CHAT_QUERY_MAX)return true;
    NDDQuery query;if(!ndd_qparse(k,q,&query))return true;
    HmGraph g={.body=body};
    bool ok=hm_observe_dialogue(k,body,&g)&&hm_dialogue_surface_project(k,&g,q,out,polar);
    hm_graph_free(&g);return ok;
}
