/* SPDX-License-Identifier: Apache-2.0 */
#include "chat_ja_morphx_private.h"

/* 助詞の表面と意味格を分離する。主格=行為者という仮定を
   受身・使役・可能・授受にそのまま適用しない。 */
typedef struct {const char*text;MxCase slot;} Marker;
static const Marker markers[]={
    {"によって",MX_AGENT},{"により",MX_AGENT},{"を使って",MX_TOOL_CASE},
    {"を用いて",MX_TOOL_CASE},{"を使用して",MX_TOOL_CASE},{"と一緒に",MX_WITH},
    {"とともに",MX_WITH},{"に向かって",MX_TO_CASE},{"に向けて",MX_TO_CASE},
    {"から",MX_FROM_CASE},{"まで",MX_TO_CASE},{"へ",MX_TO_CASE},{"に",MX_DAT},{"で",MX_DE},
    {"と",MX_WITH},{"を",MX_ACC},{"が",MX_NOM},{"は",MX_TOP}
};
static bool any(JaReadSpan s,const char*const*v,size_t n){for(size_t j=0;j<n;j++)if(jr_is(s,v[j]))return true;return false;}
static const char*const who[]={"誰","だれ","どなた","どの人","どの担当者"};
static const char*const what[]={"何","なに","どれ","どの物","どの対象","何物"};
static const char*const where[]={"どこ","何処","どの場所","どの施設","どの地点"};
static const char*const when[]={"いつ","何時","何日","何月","何年","どの時点"};
static const char*const how[]={"どう","どのよう","どのように","どんなふう","どんな方法"};
static const char*const tool[]={"何","なに","どんな道具","何の道具","どの工具","どの手段","何の手段"};
#define ANY(s,v) any(s,v,sizeof v/sizeof*v)
int mx_wh(JaReadSpan s,MxRole r){
    if(ANY(s,who))return r==MX_ACTOR||r==MX_THEME||r==MX_CAUSER||r==MX_RECIPIENT||r==MX_ORIGIN||r==MX_DESTINATION||r==MX_COMPANION||r==MX_BENEFICIARY?(int)r:MX_NO_ASK;
    if(ANY(s,what))return r==MX_THEME||r==MX_ACTOR||r==MX_TOOL?(int)r:MX_NO_ASK;
    if(ANY(s,where))return r==MX_ORIGIN||r==MX_DESTINATION||r==MX_LOCATION?(int)r:MX_NO_ASK;
    if(ANY(s,when))return r==MX_TIME?(int)r:MX_NO_ASK;
    if(ANY(s,how))return r==MX_MANNER?(int)r:MX_NO_ASK;
    if(ANY(s,tool))return r==MX_TOOL?(int)r:MX_NO_ASK;
    return MX_NO_ASK;
}
static bool interrogative(JaReadSpan s){for(int i=0;i<(int)MX_ROLE_MAX;i++)if(mx_wh(s,(MxRole)i)>=0)return true;return false;}
static bool bind(MxFrame*f,MxRole r,JaReadSpan v,bool q){
    if(!v.n)return true;
    if(f->role[r].n||f->ask==(int)r)return false;
    if(interrogative(v)){if(!q||mx_wh(v,r)<0||f->ask>=0)return false;f->ask=r;}
    else f->role[r]=v;
    return true;
}
static bool present(const MxFrame*f,MxRole r){return f->role[r].n||f->ask==(int)r;}
static bool nom(MxSurface const*s,JaReadSpan*subject,JaReadSpan*object_ga){
    const JaReadSpan top=s->role[MX_TOP],ga=s->role[MX_NOM];
    *subject=top.n?top:ga;*object_ga=top.n?ga:(JaReadSpan){0};return true;
}
static bool temporal(const Knowledge*k,MxFrame*f,JaReadSpan v,bool q){
    (void)k;return bind(f,MX_TIME,v,q);
}
static bool common_roles(const Knowledge*k,const MxSurface*s,MxFrame*f,bool q){
    if(s->role[MX_BARE_TIME].n&&!temporal(k,f,s->role[MX_BARE_TIME],q))return false;
    if(s->role[MX_BARE_MANNER].n&&!bind(f,MX_MANNER,s->role[MX_BARE_MANNER],q))return false;
    if(s->role[MX_TOOL_CASE].n&&!bind(f,MX_TOOL,s->role[MX_TOOL_CASE],q))return false;
    JaReadSpan de=s->role[MX_DE];
    if(de.n){
        if(jr_place_span(k,de)||mx_wh(de,MX_LOCATION)>=0){if(!bind(f,MX_LOCATION,de,q))return false;}
        else if(jr_tool_span(k,de)||mx_wh(de,MX_TOOL)>=0){if(!bind(f,MX_TOOL,de,q))return false;}
        else if(jr_manner_span(k,de)){if(!bind(f,MX_MANNER,de,q))return false;}
        else return false;
    }
    return !s->role[MX_WITH].n||bind(f,MX_COMPANION,s->role[MX_WITH],q);
}
static bool destination(const Knowledge*k,MxFrame*f,JaReadSpan to,JaReadSpan from,JaReadSpan dat,bool q,unsigned flags){
    if(dat.n){
        if(jr_time_span(dat)||mx_wh(dat,MX_TIME)>=0){if(!temporal(k,f,dat,q))return false;}
        else if(jr_manner_span(k,dat)||mx_wh(dat,MX_MANNER)>=0){if(!bind(f,MX_MANNER,dat,q))return false;}
        else if(flags&MX_TO){
            if(!bind(f,(flags&MX_GIVE)?MX_RECIPIENT:MX_DESTINATION,dat,q))return false;
        }else if((flags&MX_RECEIVE)&&!from.n){if(!bind(f,MX_ACTOR,dat,q))return false;}
        else if((flags&MX_FROM)&&!from.n){if(!bind(f,MX_ORIGIN,dat,q))return false;}
        else return false;
    }
    if(to.n&&(!(flags&MX_TO)||!bind(f,(flags&MX_GIVE)?MX_RECIPIENT:MX_DESTINATION,to,q)))return false;
    if(from.n&&(!(flags&MX_FROM)||!bind(f,(flags&MX_RECEIVE)?MX_ACTOR:MX_ORIGIN,from,q)))return false;
    return true;
}
static bool fill_gap(MxFrame*f,const MxSurface*s,bool q){
    if(!s->cleft)return true;
    int r=s->missing;
    /* 分裂文の「誰/何」は、係る空格が一意のときだけ束縛する。 */
    if(r==MX_GAP_WHO||r==MX_GAP_WHAT||r==MX_GAP_RELATIVE){
        int candidate=MX_NO_ASK;unsigned n=0;unsigned flags=f->m.lex->frame;
        const bool whoq=r==MX_GAP_WHO;
        if(f->m.voice==MX_PASSIVE){
            if(!present(f,MX_THEME)&&(!whoq||!present(f,MX_ACTOR))){candidate=MX_THEME;n++;}
            if(!present(f,MX_ACTOR)&&whoq){candidate=MX_ACTOR;n++;}
        }else if(f->m.voice==MX_CAUSATIVE||f->m.voice==MX_CAUSATIVE_PASSIVE){
            if(!present(f,MX_CAUSER)&&whoq){candidate=MX_CAUSER;n++;}
            if(!present(f,MX_ACTOR)&&whoq){candidate=MX_ACTOR;n++;}
            if(!present(f,MX_THEME)&&(flags&MX_TRANS)&&!whoq){candidate=MX_THEME;n++;}
        }else if(flags&(MX_GIVE|MX_RECEIVE)){
            if(!present(f,MX_ACTOR)&&whoq){candidate=MX_ACTOR;n++;}
            if(!present(f,MX_RECIPIENT)&&whoq){candidate=MX_RECIPIENT;n++;}
            if(!present(f,MX_THEME)&&!whoq){candidate=MX_THEME;n++;}
        }else{
            if(!present(f,MX_ACTOR)){candidate=MX_ACTOR;n++;}
            if((flags&MX_TRANS)&&!present(f,MX_THEME)){candidate=MX_THEME;n++;}
        }
        if(n!=1)return false;
        r=candidate;
    }else if(r==MX_GAP_WHERE){
        unsigned flags=f->m.lex->frame;
        if((flags&(MX_PATH|MX_TO))==(MX_PATH|MX_TO)&&!present(f,MX_DESTINATION))r=MX_DESTINATION;
        else r=MX_LOCATION;
    }
    if(r<0||r>=(int)MX_ROLE_MAX||present(f,(MxRole)r))return false;
    if(q){if(f->ask>=0)return false;f->ask=r;}
    else if(!s->gap.n||!bind(f,(MxRole)r,s->gap,false))return false;
    f->cleft=q;f->relative=!q;return true;
}
bool mx_frame_from_surface(const Knowledge*k,const MxSurface*s,const MxMorph*m,bool q,bool polar,MxFrame*out){
    MxFrame f={0};f.m=*m;f.ask=q&&polar?MX_POLAR:MX_NO_ASK;
    unsigned flags=m->lex->frame;JaReadSpan subj={0},ga={0};nom(s,&subj,&ga);
    JaReadSpan wo=s->role[MX_ACC],ni=s->role[MX_DAT],agent=s->role[MX_AGENT];
    JaReadSpan to=s->role[MX_TO_CASE],from=s->role[MX_FROM_CASE];
    if(!common_roles(k,s,&f,q))return false;
    if(m->mood==MX_IF&&!q)return false;
    if(m->voice==MX_PASSIVE){
        /* 間接受身・持主受身は別命題。被害者を直接対象に置換しない。 */
        if(wo.n||ga.n||!(flags&MX_TRANS)||(flags&(MX_GIVE|MX_RECEIVE)))return false;
        if(agent.n&&ni.n&&!jr_time_span(ni)&&mx_wh(ni,MX_TIME)<0&&!jr_manner_span(k,ni))return false;
        if(!bind(&f,MX_THEME,subj,q))return false;
        if(agent.n){if(!bind(&f,MX_ACTOR,agent,q))return false;}
        else if(ni.n&&!jr_time_span(ni)&&mx_wh(ni,MX_TIME)<0&&!jr_manner_span(k,ni)){
            if(!bind(&f,MX_ACTOR,ni,q))return false;
            ni=(JaReadSpan){0};
        }
        /* られるの無主体受身/尊敬/可能は、態を推測しない。 */
        if(m->ambiguous_rareru&&!present(&f,MX_ACTOR))return false;
        if(!destination(k,&f,to,from,ni,q,flags))return false;
    }else if(m->voice==MX_CAUSATIVE||m->voice==MX_CAUSATIVE_PASSIVE){
        if(ga.n||agent.n)return false;
        if(m->voice==MX_CAUSATIVE){
            if(!bind(&f,MX_CAUSER,subj,q))return false;
            if(ni.n&&!jr_time_span(ni)&&mx_wh(ni,MX_TIME)<0){if(!bind(&f,MX_ACTOR,ni,q))return false;
            ni=(JaReadSpan){0};}
            else if(wo.n&&(flags&MX_INTRANS)&&!(flags&MX_TRANS)){if(!bind(&f,MX_ACTOR,wo,q))return false;wo=(JaReadSpan){0};}
        }else{
            if(!bind(&f,MX_ACTOR,subj,q))return false;
            if(ni.n&&!jr_time_span(ni)&&mx_wh(ni,MX_TIME)<0){if(!bind(&f,MX_CAUSER,ni,q))return false;ni=(JaReadSpan){0};}
        }
        if(wo.n&&(!(flags&MX_TRANS)||!bind(&f,MX_THEME,wo,q)))return false;
        if(!destination(k,&f,to,from,ni,q,flags))return false;
        /* 貸借・授受の使役は行為者/受領者を混同しない。 */
        if(flags&(MX_GIVE|MX_RECEIVE))return false;
    }else if(m->aspect==MX_RESULTATIVE){
        if(agent.n||ga.n||wo.n||!bind(&f,MX_THEME,subj,q)||!destination(k,&f,to,from,ni,q,flags))return false;
    }else if(m->aspect==MX_BENEFIT_RECEIVE){
        if(agent.n||ga.n||(flags&(MX_GIVE|MX_RECEIVE)))return false;
        if(!bind(&f,MX_BENEFICIARY,subj,q))return false;
        if(ni.n&&!jr_time_span(ni)&&mx_wh(ni,MX_TIME)<0){if(!bind(&f,MX_ACTOR,ni,q))return false;
            ni=(JaReadSpan){0};}
        else if(from.n){if(!bind(&f,MX_ACTOR,from,q))return false;from=(JaReadSpan){0};}
        if(wo.n&&(!(flags&MX_TRANS)||!bind(&f,MX_THEME,wo,q)))return false;
        if(!destination(k,&f,to,from,ni,q,flags))return false;
    }else if(m->aspect==MX_BENEFIT_GIVE||m->aspect==MX_BENEFIT_KURU){
        if(agent.n||ga.n||(flags&(MX_GIVE|MX_RECEIVE)))return false;
        if(!bind(&f,MX_ACTOR,subj,q))return false;
        if(ni.n&&!jr_time_span(ni)&&mx_wh(ni,MX_TIME)<0){if(!bind(&f,MX_BENEFICIARY,ni,q))return false;ni=(JaReadSpan){0};}
        if(wo.n&&(!(flags&MX_TRANS)||!bind(&f,MX_THEME,wo,q)))return false;
        if(!destination(k,&f,to,from,ni,q,flags))return false;
    }else{
        if(agent.n)return false;
        if(m->voice==MX_POTENTIAL){
            /* 一段/カ変のられるは、明示された二重主格の可能か
               ことができるでのみ認定する。尊敬表現は保留する。 */
            if(m->ambiguous_rareru&&!ga.n&&!m->explicit_ability)return false;
            if(ga.n){if(wo.n||!(flags&MX_TRANS))return false;wo=ga;}
        }else if(ga.n)return false;
        if(!bind(&f,(flags&MX_RECEIVE)?MX_RECIPIENT:MX_ACTOR,subj,q))return false;
        if(wo.n){
            if(flags&MX_TRANS){if(!bind(&f,MX_THEME,wo,q))return false;}
            else if(flags&MX_PATH){if(!bind(&f,MX_LOCATION,wo,q))return false;}
            else return false;
        }
        if(!destination(k,&f,to,from,ni,q,flags))return false;
    }
    if(!fill_gap(&f,s,q))return false;
    if(m->voice==MX_PASSIVE){if(!present(&f,MX_THEME))return false;}
    else if(m->voice==MX_CAUSATIVE||m->voice==MX_CAUSATIVE_PASSIVE){if(!present(&f,MX_ACTOR)||!present(&f,MX_CAUSER))return false;}
    else if(m->aspect==MX_RESULTATIVE){if(!present(&f,MX_THEME))return false;}
    else if(m->aspect==MX_BENEFIT_RECEIVE){if(!present(&f,MX_BENEFICIARY)||!present(&f,MX_ACTOR))return false;}
    else if(flags&MX_RECEIVE){if(!present(&f,MX_RECIPIENT))return false;}
    else if(!present(&f,MX_ACTOR))return false;
    if(q?f.ask==MX_NO_ASK:f.ask!=MX_NO_ASK)return false;
    JaReadSpan time=f.role[MX_TIME];
    if(jr_is(time,"明日")||jr_is(time,"明後日")||jr_is(time,"来週")||jr_is(time,"来月")||jr_is(time,"来年")){
        if(f.m.tense==EV_PAST)return false;
        f.m.tense=EV_FUTURE;
    }
    if((jr_is(time,"昨日")||jr_is(time,"一昨日")||jr_is(time,"先週")||jr_is(time,"先月")||jr_is(time,"昨年"))&&f.m.tense!=EV_PAST)return false;
    *out=f;return true;
}

/* 同形態の複数解釈を全探索する。部分的に認識した作用は
   名詞句・助詞境界を最後まで検査するまでは採用しない。 */
typedef struct {const Knowledge*k;bool q,polar,found,ambiguous,limited;unsigned visited;MxFrame best;} Parser;
static bool same_parse(const MxFrame*a,const MxFrame*b){
    if(a->m.lex!=b->m.lex||a->m.voice!=b->m.voice||a->m.aspect!=b->m.aspect||a->m.mood!=b->m.mood||a->m.tense!=b->m.tense||a->m.negative!=b->m.negative||a->ask!=b->ask)return false;
    for(size_t i=0;i<MX_ROLE_MAX;i++)if(!jr_eq(a->role[i],b->role[i]))return false;
    return true;
}
static void offer(Parser*p,MxFrame*f,JaReadSpan verb){
    f->verb=verb;
    if(p->found&&!same_parse(&p->best,f))p->ambiguous=true;
    else if(!p->found){p->best=*f;p->found=true;}
}
static bool noun(const Knowledge*k,JaReadSpan s,bool q){return q&&interrogative(s)?true:jr_nominal_atom(k,s,false);}
static bool bare_manner(const Knowledge*k,JaReadSpan s,bool q){
    static const char*const manner[]={"ゆっくり","そっと","素早く","すばやく","きちんと","しっかり","静かに","丁寧に","慎重に","どう","どのように"};
    if(ANY(s,manner))return q||!interrogative(s);
    return !interrogative(s)&&s.n>=6&&jr_suffix(s,"く")&&jr_manner_span(k,s);
}
static JaReadSpan separator(JaReadSpan s){s=jr_trim(s);while(jr_cut_head(&s,"、")||jr_cut_head(&s,",")){}return s;}
static void visit(Parser*p,JaReadSpan rest,MxSurface s,unsigned depth){
    if(p->ambiguous||p->limited||!rest.n)return;
    if(++p->visited>MX_VISIT_MAX||depth>MX_CASE_COUNT){p->limited=true;return;}
    if(s.cleft||s.role[MX_NOM].n||s.role[MX_TOP].n){
        MxMorphs ms={0};
        if(mx_conjugate(rest,&ms))for(size_t j=0;j<ms.n;j++){
            MxFrame f={0};if(mx_frame_from_surface(p->k,&s,ms.v+j,p->q,p->polar,&f))offer(p,&f,rest);
        }
        if(ms.limited)p->limited=true;
    }
    for(size_t i=0;i<rest.n&&!p->limited&&!p->ambiguous;){
        uint32_t cp;size_t w;if(!jr_codepoint(rest,i,&cp,&w)){p->limited=true;return;}(void)cp;
        if(i){
            JaReadSpan part=jr_trim((JaReadSpan){rest.s,i}),tail={rest.s+i,rest.n-i};bool marked=false;
            for(size_t j=0;j<sizeof markers/sizeof*markers;j++){
                const Marker*m=markers+j;if(!jr_prefix(tail,m->text))continue;marked=true;
                size_t z=strlen(m->text);bool longer=false;
                for(size_t h=0;h<sizeof markers/sizeof*markers;h++)if(strlen(markers[h].text)>z&&jr_prefix(tail,markers[h].text)){longer=true;break;}
                if(longer||z==tail.n||s.role[m->slot].n)continue;
                bool valid=noun(p->k,part,p->q);
                if(m->slot==MX_DAT)valid=valid||jr_time_span(part)||jr_manner_span(p->k,part);
                if(m->slot==MX_DE)valid=valid||jr_place_span(p->k,part)||jr_tool_span(p->k,part)||jr_manner_span(p->k,part);
                if(!valid)continue;
                MxSurface a=s;a.role[m->slot]=part;visit(p,separator((JaReadSpan){tail.s+z,tail.n-z}),a,depth+1);
            }
            if(!marked&&part.n<=72){
                if(!s.role[MX_BARE_TIME].n&&(jr_time_span(part)||(p->q&&mx_wh(part,MX_TIME)>=0))){MxSurface a=s;a.role[MX_BARE_TIME]=part;visit(p,separator(tail),a,depth+1);}
                if(!s.role[MX_BARE_MANNER].n&&bare_manner(p->k,part,p->q)){
                    MxSurface a=s;a.role[MX_BARE_MANNER]=part;
                    /* 「丁寧に」格あり表記との重複を回避。 */
                    jr_cut_tail(&a.role[MX_BARE_MANNER],"に");visit(p,separator(tail),a,depth+1);
                }
            }
        }
        i+=w;
    }
}
bool mx_parse_surface(const Knowledge*k,JaReadSpan text,bool q,bool polar,int gap,JaReadSpan value,MxFrame*out){
    *out=(MxFrame){0};if(!text.n||text.n>JR_CLAUSE_MAX)return false;
    Parser p={0};p.k=k;p.q=q;p.polar=polar;
    MxSurface s={0};s.cleft=gap!=MX_NO_ASK;s.missing=gap;s.gap=value;
    visit(&p,separator(text),s,0);
    if(!p.found||p.ambiguous||p.limited)return false;
    *out=p.best;return true;
}
/* 原文句の境界を壊す引用/伝聞/条件・選言・不確定を拒否する。
   述語そのものの希求・許可・試行は独立した様態として扱う。 */
static bool source_safe(JaReadSpan s){
    static const char*const deny[]={"「","」","『","』","【","】","〈","〉","《","》","（","）","(",")","[","]","\"","“","”","‘","’",
        "もし","仮に","ならば","であれば","だったら","としたら","の場合","かもしれ","かも知れ","おそらく","たぶん","多分","恐らく","可能性","推定では","推測では","未確認","らしい","ようだ","そうだ",
        "と聞","と述べ","と報","と考","と思","と言","と信","と主張","と仮定","とのこと","とされ","という","予定","はず","でしょう","だろう","つもり",
        "または","あるいは","もしくは","どちらか","ではなく","だけでなく","に限り","にかかわらず","一方で","けれど","しかし","のに","ながら","及び","および","さらに","そして","その後","ので","ため、","したため","するため","不明","未確定","未測定","?","？","！","!","；",";","：",":"};
    for(size_t j=0;j<sizeof deny/sizeof*deny;j++)if(jr_contains(s,deny[j]))return false;
    return s.n!=0;
}
bool mx_clean_sentence(JaReadSpan*text,bool q,bool*polar){
    *text=jr_trim(*text);*polar=false;
    if(q){if(jr_cut_tail(text,"？")||jr_cut_tail(text,"?"))*polar=true;else jr_cut_tail(text,"。");if(jr_cut_tail(text,"か"))*polar=true;
        if(*polar){if(!jr_cut_tail(text,"のです"))jr_cut_tail(text,"んです");}}
    else {jr_cut_tail(text,"。");if(jr_suffix(*text,"か")||jr_suffix(*text,"？")||jr_suffix(*text,"?"))return false;}
    return source_safe(*text);
}
bool mx_frame_parse(const Knowledge*k,JaReadSpan text,bool q,MxFrame*out){
    JaReadSpan proof=text;bool polar=false;
    if(!mx_clean_sentence(&text,q,&polar))return false;
    if(mx_parse_surface(k,text,q,polar,MX_NO_ASK,(JaReadSpan){0},out)){out->proof=proof;return true;}
    return mx_relative_frame(k,proof,q,out);
}
