/* SPDX-License-Identifier: Apache-2.0 */
#include "chat_ja_read_private.h"

/* 助詞により役割を束縛する。格の候補を複数列挙し、完全に
   解析できた候補が異なる場合には何も採用候補へ渡さない。 */
typedef struct { const char *surface; JaReadRole role; } Marker;
static const Marker marks[]={
    {"を使って",JR_INSTRUMENT},{"を用いて",JR_INSTRUMENT},{"を使用して",JR_INSTRUMENT},
    {"を利用して",JR_INSTRUMENT},{"と一緒に",JR_COMPANION},{"とともに",JR_COMPANION},
    {"に向かって",JR_DESTINATION},{"に向けて",JR_DESTINATION},{"を経由して",JR_PLACE},
    {"に対して",JR_DESTINATION},{"について",JR_TOPIC},{"に関して",JR_TOPIC},
    {"のために",JR_CAUSE},{"を理由に",JR_CAUSE},{"として",JR_RESULT},
    {"から",JR_ORIGIN},{"まで",JR_ENDPOINT},{"へ",JR_DESTINATION},{"に",JR_DESTINATION},
    {"で",JR_PLACE},{"を",JR_OBJECT},{"と",JR_COMPANION},{"は",JR_SUBJECT},{"が",JR_SUBJECT}
};
typedef struct {
    const Knowledge*k;
    JaReadFrame pick;
    bool query,found,ambiguous,limited;
    unsigned visited;
} Parser;

static bool standalone_verb(const Knowledge*k,JaReadSpan raw,JaReadFrame*f){
    if(!raw.n||raw.n>=128)return false;
    char verb[130];
    verb[0]=' ';memcpy(verb+1,raw.s,raw.n);verb[raw.n+1]=0;
    VerbMatch m={0};
    if(morph_verb_ja(k,verb,&m)&&m.offset==1&&strlen(m.predicate)<sizeof f->predicate){
        strcpy(f->predicate,m.predicate);f->tense=m.tense;f->negative=m.negative;return true;
    }
    JaVerbs vs={0};
    if(!morph_ja_dictionary(k,verb+1,&vs)||vs.limited)return false;
    if(vs.n){
        /* 同じ活用面の別の語義は作用座標の推測で結合しない。 */
        for(size_t j=1;j<vs.n;j++)if(strcmp(vs.v[j].lemma,vs.v[0].lemma)||vs.v[j].tense!=vs.v[0].tense||vs.v[j].negative!=vs.v[0].negative)return false;
        strcpy(f->predicate,vs.v[0].lemma);f->tense=vs.v[0].tense;f->negative=vs.v[0].negative;return true;
    }
    /* 未登録作用にも生産的な漢語サ変活用を許す。名詞句と
       動作を切る助詞は別経路で明示されている必要がある。 */
    static const struct {const char*s;EvTense t;bool neg;} tails[]={
        {"しませんでした",EV_PAST,true},{"しなかった",EV_PAST,true},{"しません",EV_NONPAST,true},{"しない",EV_NONPAST,true},
        {"しました",EV_PAST,false},{"した",EV_PAST,false},{"します",EV_NONPAST,false},{"する",EV_NONPAST,false}
    };
    for(size_t j=0;j<sizeof tails/sizeof*tails;j++){
        JaReadSpan stem=raw;if(!jr_cut_tail(&stem,tails[j].s)||!stem.n||stem.n+7>=sizeof f->predicate)continue;
        bool valid=true;
        for(size_t i=0;i<stem.n;){
            uint32_t cp;size_t z;
            if(!jr_codepoint(stem,i,&cp,&z)){valid=false;break;}
            if(!((cp>=0x3400&&cp<=0x9fff)||(cp>=0x20000&&cp<=0x2fa1f)||(cp>=0x30a1&&cp<=0x30fa)||cp==0x30fc||cp==0x3005)){
                valid=false;break;
            }i+=z;
        }
        if(!valid)continue;
        memcpy(f->predicate,stem.s,stem.n);memcpy(f->predicate+stem.n,"する",7);
        f->tense=tails[j].t;f->negative=tails[j].neg;return true;
    }
    return false;
}
/* テ形を同じ日本語の過去形へ還元し既存活用分析を再使用する。
   進行/持続の命題を完了命題として扱わない。 */
static bool verb_surface(const Knowledge*k,JaReadSpan raw,JaReadFrame*f){
    static const struct {const char*s;EvTense tense;bool neg;JaReadAspect aspect;} forms[]={
        {"ていませんでした",EV_PAST,true,JR_CONTINUOUS},{"でいませんでした",EV_PAST,true,JR_CONTINUOUS},
        {"ていなかった",EV_PAST,true,JR_CONTINUOUS},{"でいなかった",EV_PAST,true,JR_CONTINUOUS},
        {"ていました",EV_PAST,false,JR_CONTINUOUS},{"でいました",EV_PAST,false,JR_CONTINUOUS},
        {"ていません",EV_NONPAST,true,JR_CONTINUOUS},{"でいません",EV_NONPAST,true,JR_CONTINUOUS},
        {"ていない",EV_NONPAST,true,JR_CONTINUOUS},{"でいない",EV_NONPAST,true,JR_CONTINUOUS},
        {"ている",EV_NONPAST,false,JR_CONTINUOUS},{"でいる",EV_NONPAST,false,JR_CONTINUOUS},
        {"ています",EV_NONPAST,false,JR_CONTINUOUS},{"でいます",EV_NONPAST,false,JR_CONTINUOUS},
        {"ていた",EV_PAST,false,JR_CONTINUOUS},{"でいた",EV_PAST,false,JR_CONTINUOUS},
        {"てしまった",EV_PAST,false,JR_COMPLETED},{"でしまった",EV_PAST,false,JR_COMPLETED},
        {"てしまいました",EV_PAST,false,JR_COMPLETED},{"でしまいました",EV_PAST,false,JR_COMPLETED},
        {"ておいた",EV_PAST,false,JR_COMPLETED},{"でおいた",EV_PAST,false,JR_COMPLETED}
    };
    f->verb_surface=raw;f->aspect=JR_SIMPLE;
    for(size_t i=0;i<sizeof forms/sizeof*forms;i++){
        JaReadSpan stem=raw;
        if(!jr_cut_tail(&stem,forms[i].s)||!stem.n||stem.n>=124)continue;
        char base[128];memcpy(base,stem.s,stem.n);
        memcpy(base+stem.n,!strncmp(forms[i].s,"て",3)?"た":"だ",4);
        if(!standalone_verb(k,jr_cspan(base),f))return false;
        if(f->negative||f->tense!=EV_PAST)return false;
        f->aspect=forms[i].aspect;f->tense=forms[i].tense;f->negative=forms[i].neg;
        return true;
    }
    return standalone_verb(k,raw,f);
}
static bool future_marker(JaReadSpan s){
    return jr_is(s,"明日")||jr_is(s,"明後日")||jr_is(s,"来週")||jr_is(s,"来月")||jr_is(s,"来年");
}
static bool temporal_past(JaReadSpan s){
    return jr_is(s,"昨日")||jr_is(s,"一昨日")||jr_is(s,"先週")||jr_is(s,"先月")||jr_is(s,"昨年")||jr_is(s,"昨夜");
}
static bool declared_np(const Knowledge*k,JaReadSpan v,bool query,JaReadRole role){
    if(!v.n)return false;
    for(int i=0;i<JR_ROLE_COUNT;i++)if(jr_interrogative(v,(JaReadRole)i)>=0)return query&&jr_interrogative(v,role)>=0;
    if(role==JR_TIME)return jr_time_span(v);
    if(role==JR_MANNER)return jr_manner_span(k,v);
    return jr_nominal_atom(k,v,false)||((role==JR_ORIGIN||role==JR_ENDPOINT)&&jr_time_span(v));
}
static bool role_for(const Knowledge*k,JaReadSpan v,const Marker*m,bool query,JaReadRole*r){
    *r=m->role;
    if(!strcmp(m->surface,"に")){
        if(jr_time_span(v))*r=JR_TIME;
        else if(jr_manner_span(k,v))*r=JR_MANNER;
    }else if(!strcmp(m->surface,"で")){
        if(jr_place_span(k,v))*r=JR_PLACE;
        else if(jr_tool_span(k,v)||jr_interrogative(v,JR_INSTRUMENT)>=0)*r=JR_INSTRUMENT;
        else if(jr_manner_span(k,v)||jr_is(v,"手作業")||jr_is(v,"自動操作"))*r=JR_MANNER;
        else return false;
    }else if(!strcmp(m->surface,"を経由して")){
        if(!jr_place_span(k,v))return false;
    }
    if(!declared_np(k,v,query,*r))return false;
    return true;
}
static bool has_explicit_subject(const JaReadFrame*f){return f->role[JR_SUBJECT].n||f->ask==JR_SUBJECT;}
static void offer(Parser*p,JaReadFrame f){
    if(!has_explicit_subject(&f))return;
    /* 相対時制も原文の時の座標と整合させる。日付の年を仮定しない。 */
    if(future_marker(f.role[JR_TIME])){
        if(f.tense==EV_PAST)return;
        f.tense=EV_FUTURE;
    }
    if(temporal_past(f.role[JR_TIME])&&f.tense!=EV_PAST)return;
    if(p->found&&!jr_frame_same(&p->pick,&f))p->ambiguous=true;
    else if(!p->found){p->pick=f;p->found=true;}
}
static JaReadSpan skip_separator(JaReadSpan s){
    s=jr_trim(s);
    while(jr_cut_head(&s,"、")||jr_cut_head(&s,",")){}
    return s;
}
static bool unmarked_manner(const Knowledge*k,JaReadSpan s,bool query){
    static const char*const examples[]={"ゆっくり","しっかり","そっと","きちんと","はっきり","こっそり","すばやく","素早く","力強く","どう"};
    for(size_t j=0;j<sizeof examples/sizeof*examples;j++)if(jr_is(s,examples[j]))return query||(!jr_is(s,"どう")&&!jr_is(s,"どのように")&&!jr_is(s,"どんなふうに"));
    if((!jr_suffix(s,"く")&&!jr_suffix(s,"り")&&!jr_suffix(s,"と"))||!k||!k->lexicon||s.n>=128)return false;
    char raw[128];memcpy(raw,s.s,s.n);raw[s.n]=0;LexSenses m={0};
    return lexicon_senses(k->lexicon,raw,LEX_JA,LEX_ADV,&m)&&m.n&&!m.limited;
}
static bool bind_unmarked_manner(JaReadFrame*f,JaReadSpan v,bool query){
    if(jr_is(v,"どのように"))v.n-=3;
    else if(jr_is(v,"どんなふうに"))v.n-=3;
    return jr_frame_bind(f,JR_MANNER,v,query);
}
static void parse_roles(Parser*p,JaReadSpan rest,JaReadFrame f,unsigned depth);
static void recurse(Parser*p,JaReadSpan tail,JaReadFrame f,unsigned depth){
    tail=skip_separator(tail);
    if(tail.n)parse_roles(p,tail,f,depth+1);
}
static void parse_roles(Parser*p,JaReadSpan rest,JaReadFrame f,unsigned depth){
    if(p->ambiguous||p->limited||!rest.n)return;
    if(++p->visited>8192||depth>JR_ROLE_COUNT){p->limited=true;return;}
    if(has_explicit_subject(&f)){
        JaReadFrame terminal=f;
        if(verb_surface(p->k,rest,&terminal))offer(p,terminal);
    }
    /* 全候補の形態境界を検査する。助詞内部の仮分割は、名詞
       と述語の双方を完全に消費しなければ候補にならない。 */
    for(size_t i=0;i<rest.n&&!p->ambiguous&&!p->limited;){
        uint32_t cp;size_t w;
        if(!jr_codepoint(rest,i,&cp,&w)){p->limited=true;return;}
        if(i){
            JaReadSpan part=jr_trim((JaReadSpan){rest.s,i}),tail={rest.s+i,rest.n-i};
            for(size_t j=0;j<sizeof marks/sizeof*marks;j++){
                if(!jr_prefix(tail,marks[j].surface))continue;
                size_t z=strlen(marks[j].surface);
                if(z==tail.n)continue;
                bool longer=false;
                for(size_t h=0;h<sizeof marks/sizeof*marks;h++)if(strlen(marks[h].surface)>z&&jr_prefix(tail,marks[h].surface)){longer=true;break;}
                if(longer)continue;
                JaReadRole r;JaReadFrame a=f;
                if(role_for(p->k,part,marks+j,p->query,&r)&&jr_frame_bind(&a,r,part,p->query))
                    recurse(p,(JaReadSpan){tail.s+z,tail.n-z},a,depth);
            }
            /* 助詞のない明示時・副詞の境界。直後に格助詞がある
               場合はそちらだけを使い、同一表現の二重束縛を防ぐ。 */
            bool marker=false;
            for(size_t j=0;j<sizeof marks/sizeof *marks;j++)if(jr_prefix(tail,marks[j].surface)){marker=true;break;}
            if(!marker&&part.n<=72){
                JaReadFrame a=f;
                if(jr_time_span(part)&&jr_frame_bind(&a,JR_TIME,part,p->query))recurse(p,tail,a,depth);
                a=f;if(unmarked_manner(p->k,part,p->query)&&bind_unmarked_manner(&a,part,p->query))recurse(p,tail,a,depth);
                a=f;if(p->query&&jr_interrogative(part,JR_CAUSE)>=0&&jr_frame_bind(&a,JR_CAUSE,part,true))recurse(p,tail,a,depth);
            }
        }
        i+=w;
    }
}
bool jr_event_parse(const Knowledge*k,JaReadSpan clause,bool query,JaReadFrame*out){
    *out=(JaReadFrame){0};
    bool qmark=false;
    if(query){if(!jr_question_scope(&clause,&qmark))return false;}
    else{
        if(!jr_assertion_scope(clause))return false;
        jr_cut_tail(&clause,"。");
    }
    if(!clause.n||clause.n>JR_CLAUSE_MAX)return false;
    /* 強く型づけされた「名詞句の属性」は独立した名詞処理を使う。 */
    JaReadFrame f={0};f.kind=JR_EVENT;f.ask=qmark?JR_POLAR:JR_NO_ASK;
    Parser p={0};p.k=k;p.query=query;
    parse_roles(&p,clause,f,0);
    if(!p.found||p.ambiguous||p.limited||(query?p.pick.ask==JR_NO_ASK:p.pick.ask!=JR_NO_ASK))return false;
    *out=p.pick;return true;
}
