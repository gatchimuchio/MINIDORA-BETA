/* SPDX-License-Identifier: Apache-2.0 */
#include "chat_ja_morphx_private.h"

/* 五段の各音便、一段、サ変、カ変の基底を別個に持ち、
   派生語幹を再び一段として活用する。られるは受身・可能を
   詞形だけで一意化しない。 */
typedef struct {const char*u,*a,*i,*e,*o,*te,*ta;} Row;
static const Row rows[]={
    {"う","わ","い","え","お","って","った"},
    {"く","か","き","け","こ","いて","いた"},
    {"ぐ","が","ぎ","げ","ご","いで","いだ"},
    {"す","さ","し","せ","そ","して","した"},
    {"つ","た","ち","て","と","って","った"},
    {"ぬ","な","に","ね","の","んで","んだ"},
    {"ぶ","ば","び","べ","ぼ","んで","んだ"},
    {"む","ま","み","め","も","んで","んだ"},
    {"る","ら","り","れ","ろ","って","った"}
};
typedef struct {char s[MX_FORM_MAX];MxClass cls;} Word;
static bool concat(char out[MX_FORM_MAX],const char*a,const char*b){
    size_t x=strlen(a),y=strlen(b);if(x+y>=MX_FORM_MAX)return false;
    memmove(out,a,x);memmove(out+x,b,y+1);return true;
}
static bool append(char out[MX_FORM_MAX],const char*b){return concat(out,out,b);}
static bool lemma_stem(const char*lemma,MxClass cls,char out[MX_FORM_MAX]){
    size_t n=strlen(lemma),drop=cls==MX_SURU||cls==MX_KURU?6u:3u;
    if(cls==MX_KURU){strcpy(out,"来");return true;}
    if(n<drop||n-drop>=MX_FORM_MAX)return false;
    memcpy(out,lemma,n-drop);out[n-drop]=0;return true;
}
static const Row *row_for(MxClass cls){return cls==MX_IKU?rows+MX_GKU:cls<=MX_GRU?rows+cls:NULL;}
static bool derived(const MxLex*lex,MxVoice voice,bool short_causative,Word*w){
    char root[MX_FORM_MAX];if(!lemma_stem(lex->lemma,lex->cls,root))return false;
    w->cls=lex->cls;
    if(voice==MX_ACTIVE){if(strlen(lex->lemma)>=MX_FORM_MAX)return false;strcpy(w->s,lex->lemma);return true;}
    if((lex->frame&MX_NO_PASSIVE)&&(voice==MX_PASSIVE||voice==MX_POTENTIAL))return false;
    if(voice==MX_PASSIVE&&(!(lex->frame&MX_TRANS)||(lex->frame&(MX_GIVE|MX_RECEIVE))))return false;
    if((voice==MX_CAUSATIVE||voice==MX_CAUSATIVE_PASSIVE)&&(lex->frame&MX_STATIC))return false;
    const Row*r=row_for(lex->cls);const char*part=NULL;
    switch(voice){
    case MX_ACTIVE:return false;
    case MX_PASSIVE:part=r?"れる":lex->cls==MX_SURU?"される":"られる";break;
    case MX_CAUSATIVE:part=r?"せる":lex->cls==MX_SURU?"させる":"させる";break;
    case MX_CAUSATIVE_PASSIVE:
        if(short_causative&&(!r||lex->cls==MX_GSU))return false;
        part=r?(short_causative?"される":"せられる"):"させられる";break;
    case MX_POTENTIAL:part=r?"る":lex->cls==MX_SURU?"できる":"られる";break;
    }
    if(r&&!append(root,voice==MX_POTENTIAL?r->e:r->a))return false;
    if(!part||!concat(w->s,root,part))return false;
    w->cls=MX_ICHIDAN;return true;
}
static bool te_form(const Word*w,char out[MX_FORM_MAX]){
    char root[MX_FORM_MAX];if(!lemma_stem(w->s,w->cls,root))return false;
    const Row*r=row_for(w->cls);const char*s=r?r->te:w->cls==MX_SURU?"して":"て";
    if(w->cls==MX_IKU)s="って";
    if(w->cls==MX_GU&&(!strcmp(w->s,"問う")||!strcmp(w->s,"請う")))s="うて";
    return concat(out,root,s);
}
static bool renyo_form(const Word*w,char out[MX_FORM_MAX]){
    char root[MX_FORM_MAX];if(!lemma_stem(w->s,w->cls,root))return false;
    const Row*r=row_for(w->cls);return concat(out,root,r?r->i:w->cls==MX_SURU?"し":"");
}
static bool nonpast_form(const Word*w,char out[MX_FORM_MAX]){return concat(out,w->s,"");}
static bool finite(const Word*w,MxMood mood,EvTense tense,bool neg,bool polite,char out[MX_FORM_MAX]){
    char root[MX_FORM_MAX];if(!lemma_stem(w->s,w->cls,root))return false;
    const Row*r=row_for(w->cls);const char*ending=NULL;
    if(mood==MX_ASSERT){
        if(polite){if(!renyo_form(w,root))return false;ending=neg?(tense==EV_PAST?"ませんでした":"ません"):(tense==EV_PAST?"ました":"ます");}
        else if(neg){
            if(!strcmp(w->s,"ある"))return concat(out,"",tense==EV_PAST?"なかった":"ない");
            if(!append(root,r?r->a:w->cls==MX_SURU?"し":""))return false;
            ending=tense==EV_PAST?"なかった":"ない";
        }else if(tense==EV_NONPAST)return nonpast_form(w,out);
        else if(tense==EV_PAST){ending=r?r->ta:w->cls==MX_SURU?"した":"た";
            if(w->cls==MX_IKU)ending="った";
            if(w->cls==MX_GU&&(!strcmp(w->s,"問う")||!strcmp(w->s,"請う")))ending="うた";
        }else return false;
    }else if(mood==MX_IF){
        if(polite)return false;
        if(tense==EV_PAST){return finite(w,MX_ASSERT,EV_PAST,neg,false,out)&&append(out,"ら");}
        if(neg){return finite(w,MX_ASSERT,EV_NONPAST,true,false,out)&&strlen(out)>=3&&(out[strlen(out)-3]=0,append(out,"ければ"));}
        if(!append(root,r?r->e:w->cls==MX_SURU?"すれ":w->cls==MX_KURU?"れ":"れ"))return false;
        ending="ば";
    }else if(mood==MX_WILL){
        if(neg||tense!=EV_NONPAST)return false;
        if(polite){if(!renyo_form(w,root))return false;ending="ましょう";}
        else {if(!append(root,r?r->o:w->cls==MX_SURU?"し":""))return false;ending=r?"う":"よう";}
    }else if(mood==MX_REQUEST){
        if(tense!=EV_NONPAST||!polite)return false;
        if(neg)return finite(w,MX_ASSERT,EV_NONPAST,true,false,out)&&append(out,"でください");
        return te_form(w,out)&&append(out,"ください");
    }else if(mood==MX_DESIRE){
        if(!renyo_form(w,root))return false;
        ending=neg?(tense==EV_PAST?"たくなかった":"たくない"):(tense==EV_PAST?"たかった":"たい");
        if(!concat(out,root,ending))return false;
        return !polite||append(out,"です");
    }else if(mood==MX_OBLIGATION){
        if(tense!=EV_NONPAST)return false;
        if(!nonpast_form(w,out)||!append(out,neg?"必要はない":"必要がある"))return false;
        if(polite){size_t n=strlen(out);if(neg)return append(out,"です");out[n-6]=0;return append(out,"あります");}
        return true;
    }else if(mood==MX_PERMISSION){
        if(tense!=EV_NONPAST||neg)return false;
        return te_form(w,out)&&append(out,polite?"もいいです":"もいい");
    }
    return ending&&concat(out,root,ending);
}
static bool auxiliary(const Word*w,MxAspect aspect,Word*out){
    if(aspect==MX_BARE){*out=*w;return true;}
    const char*tail=NULL;MxClass cls=MX_ICHIDAN;bool renyo=false;
    switch(aspect){
    case MX_BARE:break;case MX_ONGOING:tail="いる";break;
    case MX_FINISHED:tail="しまう";cls=MX_GU;break;
    case MX_PREPARED:tail="おく";cls=MX_GKU;break;
    case MX_RESULTATIVE:tail="ある";cls=MX_GRU;break;
    case MX_TRY:tail="みる";break;
    case MX_CONTINUE:tail="続ける";renyo=true;break;
    case MX_START:tail="始める";renyo=true;break;
    case MX_END:tail="終える";renyo=true;break;
    case MX_DIRECTION_OUT:tail="いく";cls=MX_IKU;break;
    case MX_DIRECTION_IN:tail="くる";cls=MX_GRU;break;
    case MX_ABILITY:tail="ことができる";break;
    case MX_BENEFIT_GIVE:tail="あげる";break;
    case MX_BENEFIT_RECEIVE:tail="もらう";cls=MX_GU;break;
    case MX_BENEFIT_KURU:tail="くれる";break;
    }
    if(!tail)return false;
    char stem[MX_FORM_MAX];
    if(aspect==MX_ABILITY){if(!nonpast_form(w,stem))return false;}
    else if(renyo){if(!renyo_form(w,stem))return false;}
    else if(!te_form(w,stem))return false;
    if(!concat(out->s,stem,tail))return false;
    out->cls=cls;return true;
}
/* 複合した来るは「くる/きた/こない」という音をそのまま扱う。 */
static bool direction_in(const Word*w,MxMood mood,EvTense t,bool neg,bool polite,char out[MX_FORM_MAX]){
    if(mood!=MX_ASSERT)return false;
    if(!te_form(w,out))return false;
    const char*s=polite?(neg?(t==EV_PAST?"きませんでした":"きません"):(t==EV_PAST?"きました":"きます")):
        neg?(t==EV_PAST?"こなかった":"こない"):(t==EV_PAST?"きた":"くる");
    return append(out,s);
}
static bool make_form(const MxLex*lex,MxVoice voice,MxAspect asp,MxMood mood,EvTense t,bool neg,bool polite,bool shorthand,char out[MX_FORM_MAX]){
    if(t!=EV_NONPAST&&t!=EV_PAST)return false;
    if(asp==MX_ABILITY&&voice!=MX_ACTIVE)return false;
    if(asp>=MX_BENEFIT_GIVE&&voice!=MX_ACTIVE)return false;
    if(asp==MX_RESULTATIVE&&(!(lex->frame&MX_TRANS)||voice!=MX_ACTIVE))return false;
    if(asp!=MX_BARE&&mood!=MX_ASSERT&&mood!=MX_IF)return false;
    Word d={0},a={0};if(!derived(lex,voice,shorthand,&d))return false;
    if(asp==MX_DIRECTION_IN)return direction_in(&d,mood,t,neg,polite,out);
    if(asp==MX_RESULTATIVE&&neg){ /* 「てない」と「てある」の否定は別命題。 */
        if(!polite||!te_form(&d,out))return false;
        return append(out,t==EV_PAST?"ありませんでした":"ありません");
    }
    return auxiliary(&d,asp,&a)&&finite(&a,mood,t,neg,polite,out);
}
bool mx_generate(const MxLex*lex,MxVoice voice,MxAspect asp,MxMood mood,EvTense t,bool neg,bool polite,char out[MX_FORM_MAX]){
    out[0]=0;return make_form(lex,voice,asp,mood,t,neg,polite,false,out);
}
static bool same_morph(const MxMorph*a,const MxMorph*b){return a->lex==b->lex&&a->voice==b->voice&&a->aspect==b->aspect&&a->mood==b->mood&&a->tense==b->tense&&a->negative==b->negative&&a->explicit_ability==b->explicit_ability;}
static void add(MxMorphs*out,MxMorph m){
    for(size_t j=0;j<out->n;j++)if(same_morph(out->v+j,&m))return;
    if(out->n==MX_MORPH_MAX){out->limited=true;return;}out->v[out->n++]=m;
}
/* 一つの語面の全活用分析を列挙する。受身/可能の同形を
   呼び出し順で選ばず、格の解析に渡す。 */
bool mx_conjugate(JaReadSpan text,MxMorphs*out){
    *out=(MxMorphs){0};if(!text.n||text.n>=MX_FORM_MAX)return false;
    size_t n=0;const MxLex*lex=mx_lexicon(&n);char root[MX_FORM_MAX],surface[MX_FORM_MAX];
    for(size_t j=0;j<n&&!out->limited;j++){
        if(!lemma_stem(lex[j].lemma,lex[j].cls,root)||(!jr_prefix(text,root)&&(strcmp(lex[j].lemma,"ある")||(!jr_prefix(text,"ない")&&!jr_prefix(text,"なかった")))))continue;
        for(int v=MX_ACTIVE;v<=MX_POTENTIAL;v++)for(int a=MX_BARE;a<=MX_BENEFIT_KURU;a++){
            if((a==MX_ABILITY&&v!=MX_ACTIVE)||(a>=MX_BENEFIT_GIVE&&v!=MX_ACTIVE))continue;
            for(int mood=MX_ASSERT;mood<=MX_PERMISSION;mood++){
                if(a!=MX_BARE&&mood!=MX_ASSERT&&mood!=MX_IF)continue;
                for(int ti=0;ti<2;ti++)for(int neg=0;neg<2;neg++)for(int pol=0;pol<2;pol++){
                    EvTense t=ti?EV_PAST:EV_NONPAST;
                    for(int shortform=0;shortform<=(v==MX_CAUSATIVE_PASSIVE);shortform++){
                        if(!make_form(lex+j,(MxVoice)v,(MxAspect)a,(MxMood)mood,t,neg!=0,pol!=0,shortform!=0,surface)||!jr_is(text,surface))continue;
                        MxMorph m={lex+j,(MxVoice)v,(MxAspect)a,(MxMood)mood,t,neg!=0,false,false};
                        if(a==MX_ABILITY){m.voice=MX_POTENTIAL;m.aspect=MX_BARE;m.explicit_ability=true;}
                        m.ambiguous_rareru=(v==MX_PASSIVE||v==MX_POTENTIAL)&&(lex[j].cls==MX_ICHIDAN||lex[j].cls==MX_KURU);
                        /* サ変の「できる」は同形受身と競合しない。 */
                        add(out,m);
                    }
                }
            }
        }
    }
    return out->n&&!out->limited;
}
bool mx_nonactual(const MxMorph*m){return m->voice==MX_POTENTIAL||m->voice==MX_CAUSATIVE||m->voice==MX_CAUSATIVE_PASSIVE||m->mood!=MX_ASSERT||m->aspect==MX_TRY||m->aspect==MX_START||m->aspect==MX_CONTINUE||m->aspect==MX_ONGOING||m->aspect==MX_RESULTATIVE;}
