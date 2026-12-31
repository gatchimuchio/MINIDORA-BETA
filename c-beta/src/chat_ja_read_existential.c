/* SPDX-License-Identifier: Apache-2.0 */
#include "chat_ja_read_private.h"

/* 存在の主体・領域・対象・数量を同一命題に保存する。
   「に」の表面一致から所有権を推測しない。 */
static const struct {const char *surface,*predicate;EvTense tense;bool neg;} existential_forms[]={
    {"ありませんでした","存在",EV_PAST,true},{"なかった","存在",EV_PAST,true},
    {"ありません","存在",EV_NONPAST,true},{"ない","存在",EV_NONPAST,true},
    {"ありました","存在",EV_PAST,false},{"あった","存在",EV_PAST,false},{"あります","存在",EV_NONPAST,false},{"ある","存在",EV_NONPAST,false},
    {"いませんでした","生物存在",EV_PAST,true},{"いなかった","生物存在",EV_PAST,true},
    {"いません","生物存在",EV_NONPAST,true},{"いない","生物存在",EV_NONPAST,true},
    {"いました","生物存在",EV_PAST,false},{"いた","生物存在",EV_PAST,false},{"います","生物存在",EV_NONPAST,false},{"いる","生物存在",EV_NONPAST,false},
    {"存在しなかった","存在",EV_PAST,true},{"存在しない","存在",EV_NONPAST,true},
    {"存在しました","存在",EV_PAST,false},{"存在した","存在",EV_PAST,false},{"存在します","存在",EV_NONPAST,false},{"存在する","存在",EV_NONPAST,false}
};
static bool count_wh(JaReadSpan s){
    const char*const a[]={"いくつ","何個","何本","何枚","何台","何人","何匹","何羽","何冊","何基","何棟","何回","何組","何両","何隻","何頭","何件","何点","何袋","何箱","何戸","何杯","何足","何機","何面","何種類"};
    for(size_t i=0;i<sizeof a/sizeof*a;i++)if(jr_is(s,a[i]))return true;
    return false;
}
static bool numeral(JaReadSpan s){
    bool digit=false,kanji=false;
    for(size_t i=0;i<s.n;){
        uint32_t cp;size_t z;if(!jr_codepoint(s,i,&cp,&z))return false;
        if((cp>='0'&&cp<='9')||(cp>=0xff10&&cp<=0xff19))digit=true;
        else if(cp==0x4e00||cp==0x4e8c||cp==0x4e09||cp==0x56db||cp==0x4e94||cp==0x516d||cp==0x4e03||cp==0x516b||cp==0x4e5d||cp==0x5341||cp==0x767e||cp==0x5343||cp==0x4e07||cp==0x96f6||cp==0x5104)kanji=true;
        else return false;
        if(digit&&kanji)return false;
        i+=z;
    }
    return digit||kanji;
}
static bool cardinality(JaReadSpan s){
    static const char*const units[]={"種類","ヶ所","か所","箇所","個","本","枚","台","人","匹","羽","冊","基","棟","回","組","両","隻","頭","件","点","袋","箱","戸","杯","足","機","面","束","対","セット","脚"};
    for(size_t i=0;i<sizeof units/sizeof*units;i++){
        JaReadSpan n=s;
        if(jr_cut_tail(&n,units[i])&&numeral(n))return true;
    }
    return false;
}
static bool strip_count(JaReadSpan *s,JaReadSpan*out,bool query){
    *out=(JaReadSpan){0};
    for(size_t i=0;i<s->n;){
        uint32_t cp;size_t z;if(!jr_codepoint(*s,i,&cp,&z))return false;
        (void)cp;
        JaReadSpan tail=jr_trim((JaReadSpan){s->s+i,s->n-i});
        if((query&&count_wh(tail))||cardinality(tail)){
            *out=tail;s->n=i;*s=jr_trim(*s);return true;
        }
        i+=z;
    }
    return true;
}
static bool bind_exists(const Knowledge*k,JaReadFrame*f,JaReadSpan container,JaReadSpan thing,JaReadSpan count,bool query,bool holder){
    if(!container.n||!thing.n)return false;
    bool where=jr_interrogative(container,JR_PLACE)>=0;
    bool person=jr_interrogative(container,JR_SUBJECT)>=0;
    JaReadRole region=holder&&!jr_place_span(k,container)&&!where?JR_SUBJECT:JR_PLACE;
    if(!((query&&(where||person))||jr_nominal_atom(k,container,false)))return false;
    if(!((query&&jr_interrogative(thing,JR_OBJECT)>=0)||jr_nominal_atom(k,thing,false)))return false;
    if(!jr_frame_bind(f,region,container,query)||!jr_frame_bind(f,JR_OBJECT,thing,query))return false;
    if(count.n){
        if(count_wh(count)){
            if(!query||f->ask>=0)return false;
            f->ask=JR_RESULT;
        }else f->role[JR_RESULT]=count;
    }
    return true;
}
static void offer(JaReadFrame*out,const JaReadFrame*v,bool*have,bool*conflict){
    if(*have&&!jr_frame_same(out,v))*conflict=true;
    else if(!*have){*out=*v;*have=true;}
}
bool jr_exist_parse(const Knowledge*k,JaReadSpan clause,bool query,JaReadFrame*out){
    *out=(JaReadFrame){0};
    bool qmark=false;
    if(query){if(!jr_question_scope(&clause,&qmark))return false;}
    else{if(!jr_assertion_scope(clause))return false;jr_cut_tail(&clause,"。");}
    JaReadFrame f={0};f.kind=JR_EXISTENCE;f.ask=query&&qmark?JR_POLAR:JR_NO_ASK;
    bool terminal=false;
    /* 複合形「存在する」を短い終端「する」へ落とさない。 */
    for(size_t i=0;i<sizeof existential_forms/sizeof*existential_forms;i++){
        if(jr_cut_tail(&clause,existential_forms[i].surface)){
            strcpy(f.predicate,existential_forms[i].predicate);f.tense=existential_forms[i].tense;f.negative=existential_forms[i].neg;terminal=true;break;
        }
    }
    if(!terminal||!clause.n)return false;
    JaReadSpan count;
    if(!strip_count(&clause,&count,query))return false;
    bool have=false,conflict=false;
    for(size_t i=0;i<clause.n&&!conflict;){
        uint32_t cp;size_t z;if(!jr_codepoint(clause,i,&cp,&z))return false;
        JaReadSpan lhs=jr_trim((JaReadSpan){clause.s,i}),rest={clause.s+i,clause.n-i};
        if(i&&cp==0x306b){ /* 領域に（は）対象が */
            bool holder=jr_prefix(rest,"には");size_t n=holder?6:3;
            if(n<rest.n){
                JaReadSpan rhs=jr_trim((JaReadSpan){rest.s+n,rest.n-n});
                if(jr_cut_tail(&rhs,"が")||jr_cut_tail(&rhs,"は")){
                    JaReadFrame v=f;
                    if(bind_exists(k,&v,lhs,rhs,count,query,holder))offer(out,&v,&have,&conflict);
                }
            }
        }
        if(i&&(cp==0x304c||cp==0x306f)){ /* 対象が/は領域に */
            bool holder=false;
            JaReadSpan rhs=jr_trim((JaReadSpan){rest.s+z,rest.n-z});
            if(jr_cut_tail(&rhs,"に")){
                JaReadFrame v=f;
                if(bind_exists(k,&v,rhs,lhs,count,query,holder))offer(out,&v,&have,&conflict);
            }
        }
        i+=z;
    }
    if(!have||conflict||(query?out->ask==JR_NO_ASK:out->ask!=JR_NO_ASK)){*out=(JaReadFrame){0};return false;}
    return true;
}
