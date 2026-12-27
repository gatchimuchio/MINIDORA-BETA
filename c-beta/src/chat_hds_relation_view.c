/* SPDX-License-Identifier: Apache-2.0 */
#include "chat_hds_relations_private.h"

bool hr_value_same(const char*a,const char*b){
    return a&&b?hm_same(a,b):a==b;
}
const char *hr_after(const char*s,const char*p){
    if(!s||!p)return NULL;
    size_t n=strlen(p);if(strlen(s)<=n||!isspace((unsigned char)s[n]))return NULL;
    for(size_t j=0;j<n;j++)if(tolower((unsigned char)s[j])!=tolower((unsigned char)p[j]))return NULL;
    s+=n;while(isspace((unsigned char)*s))s++;return *s?s:NULL;
}
const char *hr_article(const char*s){
    const char*p;if((p=hr_after(s,"the"))||(p=hr_after(s,"a"))||(p=hr_after(s,"an")))return p;
    return s;
}
static bool hr_one(const char*s,const char*const*list){
    if(!s)return false;
    for(size_t j=0;list[j];j++)if(chat_equal(s,list[j]))return true;
    return false;
}
static bool hr_words(const char*s){
    static const char*const banned[]={"and","or","nor","but","not","no","never","maybe","possibly","former","other","another","alleged","uncertain","some","any","only","who","which","that",NULL};
    if(!s||!*s||strchr(s,'\n')||strchr(s,',')||strchr(s,';')||strchr(s,'"')||strchr(s,'?'))return false;
    for(size_t j=0;banned[j];j++)if(chat_ascii_word_match(s,banned[j]))return false;
    return strlen(s)<256;
}
bool hr_reference(const char*s){
    static const char*const pron[]={"he","she","it","they","him","her","them","we","us","i","me","you","this","that","these","those","here","there","someone","something","anyone","anything","everyone","everything","nobody","nothing",NULL};
    if(!hr_words(s)||hr_after(s,"a")||hr_after(s,"an")||hr_after(s,"all")||hr_after(s,"each")||hr_after(s,"every"))return false;
    return !hr_one(s,pron);
}
static bool hr_name(const char*s){
    return hr_reference(s)&&s&&isupper((unsigned char)*s)&&hr_article(s)==s&&!strchr(s,'\'');
}
bool hr_only(const HmFrame*f,unsigned mask){
    if(f->multiple_roles)return false;
    for(unsigned r=0;r<HM_ROLES;r++)if(f->role[r]&&!(mask&HR_ROLE(r)))return false;
    return true;
}
bool hr_atomic(const HmFrame*f){
    return f->predicate&&!f->speech&&!f->japanese&&!f->qualifier&&!f->complement&&!f->modal&&
        f->scope==HM_ASSERT&&f->tense!=HM_TENSE_ANY&&f->tense!=HM_FUTURE&&
        !(f->aspect&(HM_PROGRESS|HM_PERFECT));
}
bool hr_asserted(const HmFrame*f){return hr_atomic(f)&&!f->negative&&!f->aspect;}
bool hr_domain(const HmFrame*a,const HmFrame*b){
    return a->tense==b->tense&&a->scope==b->scope&&a->japanese==b->japanese&&
      hr_value_same(a->modal,b->modal)&&hr_value_same(a->qualifier,b->qualifier)&&
      hr_value_same(a->role[HM_TIME],b->role[HM_TIME]);
}
bool hr_pair(const HmFrame*f){
    return hr_only(f,HR_PAIR)&&f->role[HM_SUBJECT]&&f->role[HM_OBJECT]&&
      !hm_same(f->role[HM_SUBJECT],f->role[HM_OBJECT]);
}
HmFrame hr_coordinates(const HmFrame*f,HmRelation relation,const char*p,const char*a,const char*b){
    HmFrame r=*f;
    for(size_t j=0;j<HM_ROLES;j++)if(j!=HM_TIME)r.role[j]=NULL;
    r.predicate=(char*)p;r.role[HM_SUBJECT]=(char*)a;r.role[HM_OBJECT]=(char*)b;
    r.relation=relation;r.action=NULL;r.alias=NULL;r.relative_head=NULL;r.relative_full=NULL;r.dative=false;r.aspect=0;r.complement=0;r.multiple_roles=0;
    r.projection=true;r.derived=true;
    return r;
}
static const char *hr_universal(const char*s){
    const char*p;if((p=hr_after(s,"all"))||(p=hr_after(s,"every"))||(p=hr_after(s,"each")))return p;
    return NULL;
}
bool hr_class_match(const char*member,const char*generic){
    const char*a=hr_article(member),*b=hr_universal(generic);
    if(!a||!b||!hr_words(a)||!hr_words(b))return false;
    if(hm_same(a,b))return true;
    /* The complete modifier prefix must match; only noun-head number
       morphology may vary. No dropping modifiers or hidden universal. */
    const char*x=strrchr(a,' '),*y=strrchr(b,' ');
    if((x==NULL)!=(y==NULL))return false;
    if(x&&y){
        if(x-a!=y-b)return false;
        for(size_t j=0;j<(size_t)(x-a);j++)if(tolower((unsigned char)a[j])!=tolower((unsigned char)b[j]))return false;
        a=x+1;b=y+1;
    }
    return lexical_noun_equal(a,b);
}
static bool hr_view_clone(HmFrame*out,const HmFrame*view){return hm_frame_clone(out,view);}
static bool hr_transfer(const HmFrame*f,HmFrame*out){
    static const char*const verbs[]={"give","receive","lend","borrow","sell","buy",NULL};
    if(!hr_one(f->predicate,verbs)||!hr_only(f,HR_PAIR|HR_ROLE(HM_ORIGIN)|HR_ROLE(HM_RECIPIENT)|HR_ROLE(HM_DESTINATION))||
      !hr_reference(f->role[HM_SUBJECT])||!hr_words(f->role[HM_OBJECT]))return true;
    const char*source=f->role[HM_ORIGIN],*to=f->role[HM_RECIPIENT];
    if(f->role[HM_DESTINATION]){
        if(to)return true;
        to=hr_after(f->role[HM_DESTINATION],"to");if(!to)return true;
    }
    if(source){source=hr_after(source,"from");if(!source)return true;}
    if(chat_equal(f->predicate,"give")||chat_equal(f->predicate,"lend")||chat_equal(f->predicate,"sell")){
        if(source||!hr_reference(to))return true;
        HmFrame v=*f;v.relation=HM_TRANSFER;v.action=NULL;v.alias=NULL;v.projection=true;v.role[HM_DESTINATION]=NULL;v.role[HM_RECIPIENT]=(char*)to;
        return hr_view_clone(out,&v);
    }
    if(to||!hr_reference(source))return true;
    HmFrame v=*f;v.relation=HM_TRANSFER;v.action=NULL;v.alias=NULL;v.projection=true;
    return hr_view_clone(out,&v);
}
/* Raw observation -> an optional owned typed hypothesis. A request can
 * use the same transformation; no question-specific source rewriting. */
bool hm_relation_view(const Knowledge*k,const HmFrame*f,HmFrame*out){
    (void)k;*out=(HmFrame){0};
    if(!f||!hr_atomic(f)||f->aspect||f->relation!=HM_PREDICATE)return true;
    const char*s=f->role[HM_SUBJECT],*o=f->role[HM_OBJECT];
    if(chat_equal(f->predicate,"be")){
        if(hr_only(f,HR_PAIR|HR_ROLE(HM_PLACE))&&hr_reference(s)&&!o){
            const char*place=f->role[HM_PLACE],*in;
            if((in=hr_after(place,"in"))||(in=hr_after(place,"within"))||(in=hr_after(place,"inside"))){
                if(hr_reference(in)&&!hm_same(s,in)){HmFrame v=hr_coordinates(f,HM_CONTAIN,"contain",in,s);return hr_view_clone(out,&v);}
            }
        }
        if(!hr_pair(f))return true;
        if(!hr_kin_view(f,out))return false;
        if(out->predicate)return true;
        if(!hr_words(s)||!hr_words(o))return true;
        bool sd=hr_after(s,"the")!=NULL,od=hr_after(o,"the")!=NULL;
        if((hr_name(s)&&(hr_name(o)||od))||(hr_name(o)&&sd)){
            HmFrame v=hr_coordinates(f,HM_EQUAL,"equal",s,o);return hr_view_clone(out,&v);
        }
        if(hr_after(o,"a")||hr_after(o,"an")||hr_universal(s)){
            if(!(hr_reference(s)||hr_universal(s)))return true;
            HmFrame v=hr_coordinates(f,HM_CLASS,"be",s,o);return hr_view_clone(out,&v);
        }
        return true;
    }
    if(chat_equal(f->predicate,"contain")&&hr_pair(f)&&hr_reference(s)&&hr_reference(o)){
        HmFrame v=hr_coordinates(f,HM_CONTAIN,"contain",s,o);return hr_view_clone(out,&v);
    }
    if(hr_kin(f->predicate)&&hr_pair(f)&&hr_reference(s)&&hr_reference(o)){
        /* The underlying observation must already carry an explicit
           copular family relation; lexical uses such as 'father a bill'
           are not treated as kinship. */
        return true;
    }
    return hr_transfer(f,out);
}
