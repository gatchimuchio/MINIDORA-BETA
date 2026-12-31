/* SPDX-License-Identifier: Apache-2.0 */
#include "chat_ja_discourse_private.h"

typedef struct{const char*surface;JdSpeech action;EvTense tense;bool neg;} Report;
static const Report reports[]={
    {"言いませんでした",JD_SPEECH,EV_PAST,true},{"言わなかった",JD_SPEECH,EV_PAST,true},{"言いません",JD_SPEECH,EV_NONPAST,true},{"言わない",JD_SPEECH,EV_NONPAST,true},
    {"言いました",JD_SPEECH,EV_PAST,false},{"言った",JD_SPEECH,EV_PAST,false},{"言います",JD_SPEECH,EV_NONPAST,false},{"言う",JD_SPEECH,EV_NONPAST,false},
    {"述べませんでした",JD_SPEECH,EV_PAST,true},{"述べなかった",JD_SPEECH,EV_PAST,true},{"述べない",JD_SPEECH,EV_NONPAST,true},
    {"述べました",JD_SPEECH,EV_PAST,false},{"述べた",JD_SPEECH,EV_PAST,false},{"述べます",JD_SPEECH,EV_NONPAST,false},{"述べる",JD_SPEECH,EV_NONPAST,false},
    {"話しませんでした",JD_SPEECH,EV_PAST,true},{"話さなかった",JD_SPEECH,EV_PAST,true},{"話さない",JD_SPEECH,EV_NONPAST,true},
    {"話しました",JD_SPEECH,EV_PAST,false},{"話した",JD_SPEECH,EV_PAST,false},{"話します",JD_SPEECH,EV_NONPAST,false},{"話す",JD_SPEECH,EV_NONPAST,false},
    {"発言しました",JD_SPEECH,EV_PAST,false},{"発言した",JD_SPEECH,EV_PAST,false},{"発言する",JD_SPEECH,EV_NONPAST,false},{"発言しなかった",JD_SPEECH,EV_PAST,true},
    {"報告しませんでした",JD_REPORT,EV_PAST,true},{"報告しなかった",JD_REPORT,EV_PAST,true},{"報告しない",JD_REPORT,EV_NONPAST,true},
    {"報告しました",JD_REPORT,EV_PAST,false},{"報告した",JD_REPORT,EV_PAST,false},{"報告します",JD_REPORT,EV_NONPAST,false},{"報告する",JD_REPORT,EV_NONPAST,false},
    {"説明しませんでした",JD_EXPLAIN,EV_PAST,true},{"説明しなかった",JD_EXPLAIN,EV_PAST,true},{"説明しない",JD_EXPLAIN,EV_NONPAST,true},
    {"説明しました",JD_EXPLAIN,EV_PAST,false},{"説明した",JD_EXPLAIN,EV_PAST,false},{"説明します",JD_EXPLAIN,EV_NONPAST,false},{"説明する",JD_EXPLAIN,EV_NONPAST,false},
    {"回答しませんでした",JD_ANSWER,EV_PAST,true},{"回答しなかった",JD_ANSWER,EV_PAST,true},{"回答しない",JD_ANSWER,EV_NONPAST,true},
    {"回答しました",JD_ANSWER,EV_PAST,false},{"回答した",JD_ANSWER,EV_PAST,false},{"回答します",JD_ANSWER,EV_NONPAST,false},{"回答する",JD_ANSWER,EV_NONPAST,false},
    {"答えました",JD_ANSWER,EV_PAST,false},{"答えた",JD_ANSWER,EV_PAST,false},{"答える",JD_ANSWER,EV_NONPAST,false},{"答えなかった",JD_ANSWER,EV_PAST,true},
    {"伝えませんでした",JD_TELL,EV_PAST,true},{"伝えなかった",JD_TELL,EV_PAST,true},{"伝えない",JD_TELL,EV_NONPAST,true},
    {"伝えました",JD_TELL,EV_PAST,false},{"伝えた",JD_TELL,EV_PAST,false},{"伝えます",JD_TELL,EV_NONPAST,false},{"伝える",JD_TELL,EV_NONPAST,false},
    {"告げました",JD_TELL,EV_PAST,false},{"告げた",JD_TELL,EV_PAST,false},{"告げる",JD_TELL,EV_NONPAST,false},{"告げなかった",JD_TELL,EV_PAST,true},
    {"書きませんでした",JD_WRITE,EV_PAST,true},{"書かなかった",JD_WRITE,EV_PAST,true},{"書かない",JD_WRITE,EV_NONPAST,true},
    {"書きました",JD_WRITE,EV_PAST,false},{"書いた",JD_WRITE,EV_PAST,false},{"書きます",JD_WRITE,EV_NONPAST,false},{"書く",JD_WRITE,EV_NONPAST,false},
    {"思いました",JD_THOUGHT,EV_PAST,false},{"思った",JD_THOUGHT,EV_PAST,false},{"思う",JD_THOUGHT,EV_NONPAST,false},{"思わなかった",JD_THOUGHT,EV_PAST,true},
    {"考えました",JD_THOUGHT,EV_PAST,false},{"考えた",JD_THOUGHT,EV_PAST,false},{"考える",JD_THOUGHT,EV_NONPAST,false},{"考えなかった",JD_THOUGHT,EV_PAST,true}
};
enum {Q_NONE=-2,Q_POLAR=-1,Q_SPEAKER=0,Q_RECIPIENT=1,Q_CONTENT=2};
typedef struct{JdQuote quote;int ask;} QuoteQuery;
static bool who(JaReadSpan s){return jr_is(s,"誰")||jr_is(s,"だれ")||jr_is(s,"どなた")||jr_is(s,"どの人");}
static bool what(JaReadSpan s){return jr_is(s,"何")||jr_is(s,"なに")||jr_is(s,"どんな内容")||jr_is(s,"どのような内容")||jr_is(s,"どんなこと")||jr_is(s,"どのようなこと");}
static bool clean_speaker(const Knowledge*k,JaReadSpan s,bool query){
    if(query&&who(s))return true;
    return jd_context_clean(s)&&jr_nominal_atom(k,s,false);
}
static bool same_people(const JdQuote*a,const JdQuote*b){
    return jr_eq(a->speaker,b->speaker)&&jr_eq(a->recipient,b->recipient);
}
static bool bind_people(const Knowledge*k,JaReadSpan s,bool query,JdQuote*out){
    bool found=false;
    s=jd_trim_clause(s);
    for(size_t i=0;i<s.n;){
        uint32_t cp;size_t z;if(!jr_codepoint(s,i,&cp,&z))return false;
        if(i&&(cp==0x306f||cp==0x304c)){
            JaReadSpan a=jr_trim((JaReadSpan){s.s,i}),b=jr_trim((JaReadSpan){s.s+i+z,s.n-i-z});
            if(clean_speaker(k,a,query)){
                if(b.n&&(!jr_cut_tail(&b,"に")||!clean_speaker(k,b,query))){i+=z;continue;}
                if(found&&(!jr_eq(out->speaker,a)||!jr_eq(out->recipient,b)))return false;
                out->speaker=a;out->recipient=b;found=true;
            }
        }
        i+=z;
    }
    return found;
}
static bool quote_bounds(JaReadSpan s,size_t*start,size_t*end,size_t*openw,size_t*closew){
    uint32_t close=0,open=0;size_t depth=0;
    *start=*end=*openw=*closew=0;
    for(size_t i=0;i<s.n;){
        uint32_t cp;size_t z;if(!jr_codepoint(s,i,&cp,&z))return false;
        if(!depth&&!close){
            if(cp==0x300c||cp==0x300e||cp=='"'||cp==0x201c){
                open=cp;close=cp==0x300c?0x300d:cp==0x300e?0x300f:cp==0x201c?0x201d:'"';
                *start=i;*openw=z;depth=1;
            }
        }else if(depth){
            if(cp==close){
                depth--;if(!depth){*end=i;*closew=z;}
            }else if(cp==open)depth++;
        }else if(cp==0x300c||cp==0x300e||cp=='"'||cp==0x201c)return false;
        i+=z;
    }
    return !depth&&*openw&&*closew;
}
static bool unquoted(const Knowledge*k,JaReadSpan raw,bool query,bool object_marker,JdQuote*out){
    bool found=false;
    for(size_t i=0;i<raw.n;){
        uint32_t cp;size_t z;if(!jr_codepoint(raw,i,&cp,&z))return false;
        if(i&&(cp==0x306f||cp==0x304c)){
            JaReadSpan a=jr_trim((JaReadSpan){raw.s,i}),b=jr_trim((JaReadSpan){raw.s+i+z,raw.n-i-z});
            if(!clean_speaker(k,a,query)||!b.n){i+=z;continue;}
            JaReadSpan recipient={0};
            /* 非引用の内容は受話者と内容の境界を勝手に切らない。
               WH内容が明示された質問だけは「相手に何」の形を受理。 */
            if(query||object_marker){
                JaReadSpan full=b,chosen={0};
                for(size_t j=0;j<full.n;){
                    uint32_t cj;size_t w;if(!jr_codepoint(full,j,&cj,&w))return false;
                    if(j&&cj==0x306b){
                        JaReadSpan r=jr_trim((JaReadSpan){full.s,j}),content=jr_trim((JaReadSpan){full.s+j+w,full.n-j-w});
                        bool value=query&&what(content);
                        if(object_marker&&!value)value=jr_nominal_atom(k,content,false);
                        if(value&&clean_speaker(k,r,query)){
                            if(recipient.n&&!jr_eq(recipient,r))return false;
                            recipient=r;chosen=content;
                        }
                    }j+=w;
                }
                if(chosen.n)b=chosen;
            }
            if(found&&(!jr_eq(out->speaker,a)||!jr_eq(out->recipient,recipient)||!jr_eq(out->content,b)))return false;
            out->speaker=a;out->recipient=recipient;out->content=b;found=true;
        }
        i+=z;
    }
    return found;
}
static bool parse_report(const Knowledge*k,JaReadSpan raw,bool query,QuoteQuery*out){
    *out=(QuoteQuery){0};out->ask=Q_NONE;
    raw=jr_trim(raw);
    if(query){
        bool mark=jr_cut_tail(&raw,"？")||jr_cut_tail(&raw,"?");
        if(jr_cut_tail(&raw,"か"))mark=true;
        jr_cut_tail(&raw,"。");
        if(mark){if(!jr_cut_tail(&raw,"のです"))jr_cut_tail(&raw,"んです");out->ask=Q_POLAR;}
    }else{
        jr_cut_tail(&raw,"。");
        if(jr_suffix(raw,"か")||jr_suffix(raw,"?")||jr_suffix(raw,"？"))return false;
    }
    const Report*r=NULL;
    for(size_t i=0;i<sizeof reports/sizeof*reports;i++){
        if(jr_cut_tail(&raw,reports[i].surface)){r=reports+i;break;}
    }
    if(!r)return false;
    JdQuote f={0};f.action=r->action;f.tense=r->tense;f.negative=r->neg;
    size_t start,end,openw,closew;
    if(quote_bounds(raw,&start,&end,&openw,&closew)){
        JaReadSpan pre=jd_trim_clause((JaReadSpan){raw.s,start});
        JaReadSpan post=jd_trim_clause((JaReadSpan){raw.s+end+closew,raw.n-end-closew});
        f.content=jr_trim((JaReadSpan){raw.s+start+openw,end-start-openw});
        if(!f.content.n)return false;
        if(jr_is(post,"と")||jr_is(post,"を")){
            if(!bind_people(k,pre,query,&f))return false;
        }else if(!pre.n&&(jr_cut_head(&post,"と")||jr_cut_head(&post,"を"))){
            if(!bind_people(k,post,query,&f))return false;
        }else return false;
    }else{
        if(jr_contains(raw,"「")||jr_contains(raw,"」")||jr_contains(raw,"『")||jr_contains(raw,"』")||jr_contains(raw,"\"")||jr_contains(raw,"“"))return false;
        bool object_marker=false;
        if(!jr_cut_tail(&raw,"と")){if(!jr_cut_tail(&raw,"を"))return false;object_marker=true;}
        if(!unquoted(k,raw,query,object_marker,&f))return false;
        /* 表明内容が不明な「そう」と一般語だけでは内容を確定しない。 */
        if(jr_is(f.content,"そう")||jr_is(f.content,"そのこと"))return false;
    }
    if(!f.speaker.n||!f.content.n||!jd_context_clean(f.speaker))return false;
    bool speaker=who(f.speaker),recipient=who(f.recipient),content=what(f.content);
    unsigned asks=(unsigned)speaker+recipient+content;
    if(!query&&asks)return false;
    if(query&&asks>1)return false;
    if(query&&asks){
        out->ask=speaker?Q_SPEAKER:recipient?Q_RECIPIENT:Q_CONTENT;
        if(speaker)f.speaker=(JaReadSpan){0};
        if(recipient)f.recipient=(JaReadSpan){0};
        if(content)f.content=(JaReadSpan){0};
    }else if(query&&out->ask!=Q_POLAR)return false;
    out->quote=f;return true;
}
bool jd_extract_quote(JdGraph*g,JaReadSpan surface,JaReadSpan proof,bool*handled){
    *handled=jr_contains(surface,"「")||jr_contains(surface,"『")||jr_contains(surface,"\"")||jr_contains(surface,"“")||
        jr_contains(surface,"と述べ")||jr_contains(surface,"と言")||jr_contains(surface,"と報告")||jr_contains(surface,"と説明")||
        jr_contains(surface,"と伝")||jr_contains(surface,"と思")||jr_contains(surface,"と考")||jr_contains(surface,"と書");
    QuoteQuery parsed;
    if(!parse_report(g->k,surface,false,&parsed))return true;
    *handled=true;
    if(g->q==JD_QUOTE_MAX){g->limited=true;return true;}
    parsed.quote.proof=proof;g->quotes[g->q++]=parsed.quote;
    /* 内容の命題を「その人の発話の中にある」という非現実
       座標として保持。引用の主張から現実の肯否を生成しない。 */
    char*text=chat_slice(parsed.quote.content.s,parsed.quote.content.n);
    if(!text)return false;
    JaReadScanner sc={text,0,false};JaReadSpan clause;
    while(jr_next_clause(&sc,&clause)){
        JaReadSpan original={parsed.quote.content.s+(clause.s-text),clause.n};
        jd_parse_add(g,original,(JaReadSpan){0},NULL,false,true,true,proof);
    }
    free(text);
    return true;
}
static bool speech_compatible(JdSpeech ask,JdSpeech actual){
    if(ask==actual)return true;
    return ask==JD_SPEECH&&actual!=JD_WRITE&&actual!=JD_THOUGHT;
}
static bool same_content(JaReadSpan a,JaReadSpan b){return jr_eq(jd_trim_clause(a),jd_trim_clause(b));}
bool jd_query_quote(const JdGraph*g,JaReadSpan question,JdAnswer*a){
    QuoteQuery q;
    if(!parse_report(g->k,question,true,&q))return true;
    a->recognized=true;
    for(size_t j=0;j<g->q;j++){
        const JdQuote*x=g->quotes+j,*y=&q.quote;
        if(!speech_compatible(y->action,x->action)||x->tense!=y->tense||
           (y->speaker.n&&!jr_eq(y->speaker,x->speaker))||
           (y->recipient.n&&!jr_eq(y->recipient,x->recipient))||
           (y->content.n&&!same_content(y->content,x->content)))continue;
        bool conflict=false;
        for(size_t h=0;h<g->q;h++){
            const JdQuote*z=g->quotes+h;
            if(x->negative!=z->negative&&x->tense==z->tense&&x->action==z->action&&same_people(x,z)&&same_content(x->content,z->content))conflict=true;
        }
        if(conflict){a->contrary=true;a->have=false;return true;}
        JaReadSpan value={0};
        if(q.ask==Q_POLAR){
            if(x->negative&&!y->recipient.n&&x->recipient.n)continue;
            value=jr_cspan(y->negative==x->negative?"一致":"反証");
        }else{
            if(y->negative!=x->negative)continue;
            if(q.ask==Q_SPEAKER)value=x->speaker;
            if(q.ask==Q_RECIPIENT)value=x->recipient;
            if(q.ask==Q_CONTENT)value=x->content;
        }
        JdProof proof={0};jd_proof_add(&proof,x->proof);
        jd_answer_offer(a,value,q.ask==Q_POLAR,&proof);
    }
    return true;
}
