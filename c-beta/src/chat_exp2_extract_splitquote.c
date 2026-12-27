/* SPDX-License-Identifier: Apache-2.0 */
#include "chat_exp2_extract_private.h"

/* A direct quotation interrupted by its reporting clause is one utterance,
 * not two independently attributed fragments. Require the two quote
 * boundaries, adjacent comma-delimited attribution and exact question
 * content/actor matching. Never assert the quotation as a world fact. */
static bool xq_report(const char*s){return NRX_IS(s,"said","asked","replied","answered","shouted","whispered","remarked","exclaimed","responded","told","wrote");}
static bool xq_verb(const char*q,const char*s){
    if(!strcmp(q,"say"))return NRX_IS(s,"said","replied","answered","shouted","whispered","remarked","exclaimed","responded");
    if(!strcmp(q,"ask"))return !strcmp(s,"asked");
    if(!strcmp(q,"reply"))return NRX_IS(s,"replied","responded");
    if(!strcmp(q,"answer"))return !strcmp(s,"answered");
    if(!strcmp(q,"tell"))return !strcmp(s,"told");
    if(!strcmp(q,"write"))return !strcmp(s,"wrote");
    return !strcmp(q,s);
}
static const char*xq_skip(const char*a,const char*z){while(a<z&&isspace((unsigned char)*a))a++;return a;}
static const char*xq_trim(const char*a,const char*z){while(z>a&&isspace((unsigned char)z[-1]))z--;return z;}
static bool xq_literal(const NrxTokens*t,NrxSpan a,const char*b,const char*z){
    NrxTokens s=nrx_tokenize(b,z);return !s.overflow&&nrx_same(t,a,&s,(NrxSpan){0,s.n});
}
bool reading_exp2_extract_splitquote(const Knowledge*k,const char*body,const ReadIndex*i,const char*q,Evidence*out,bool*polar){
    (void)i;if(!k||!body||!q||out->n)return true;*polar=false;
    NrxTokens ask=nrx_tokenize(q,q+strlen(q));if(ask.overflow||ask.n<3||!NRX_IS(ask.w[0].k,"who","what"))return true;
    bool who=nrx_eq(&ask,0,"who");size_t v=1;char verb[80]={0};NrxSpan actor={0},content={0};
    if(who){if(!nrx_lemma(k,&ask,1,LX_PAST,verb))return true;content=(NrxSpan){2,ask.n};if(!strchr(q,'"')&&!strstr(q,"“"))return true;}
    else{if(!nrx_eq(&ask,1,"did"))return true;v=ask.n-1;if(!nrx_lemma(k,&ask,v,LX_BASE,verb))return true;actor=(NrxSpan){2,v};if(!ex_noun(k,&ask,actor)||ex_pronoun(ask.w[actor.a].k))return true;}
    const char*end=body+strlen(body),*p=body;NrxPick pick={0};
    while(p<end&&!pick.conflict&&!pick.failed){
        unsigned op=ex_quote(p,end);if(!op){p++;continue;}
        if(op==3&&memcmp(p,"“",3)){p+=op;continue;}
        const char*a=p+op,*z=op==1?strchr(a,'"'):strstr(a,"”");if(!z)break;
        const char*az=xq_trim(a,z);if(az==a||az[-1]!=','){p=z+op;continue;}az=xq_trim(a,az-1);
        const char*r=z+op,*s=r;while(s<end&&s-r<180&&!ex_quote(s,end)&&!strchr(".?!;\n",*s))s++;
        unsigned so=ex_quote(s,end);if(!so||so!=op||(so==3&&memcmp(s,"“",3))){p=z+op;continue;}
        const char*rz=xq_trim(r,s);if(rz==r||rz[-1]!=','){p=z+op;continue;}
        NrxTokens attr=nrx_tokenize(xq_skip(r,rz),rz-1);if(attr.overflow||attr.n<2||attr.n>10||!ex_safe_coord(&attr,0,attr.n)){p=z+op;continue;}
        size_t at=0;while(at<attr.n&&!xq_report(attr.w[at].k))at++;
        if(at==attr.n||!xq_verb(verb,attr.w[at].k)){p=z+op;continue;}
        NrxSpan person=at==0?(NrxSpan){1,attr.n}:at+1==attr.n?(NrxSpan){0,at}:(NrxSpan){0};
        if(!ex_noun(k,&attr,person)||ex_pronoun(attr.w[person.a].k)){p=z+op;continue;}
        const char*b=s+so,*bz=so==1?strchr(b,'"'):strstr(b,"”");if(!bz)break;
        const char*bt=xq_trim(b,bz);while(bt>b&&strchr(".!?",bt[-1]))bt--;
        if(az<=a||bt<=b){p=bz+so;continue;}
        ChatBuf value={0};char*one=chat_slice(a,(size_t)(az-a)),*two=chat_slice(b,(size_t)(bt-b));
        if(!one||!two||!cb_add(&value,one)||!cb_add(&value," ")||!cb_add(&value,two))pick.failed=true;
        else if(who&&xq_literal(&ask,content,value.s,value.s+strlen(value.s)))ex_add_span(&pick,&attr,person,(ExText){p,bz+so},false);
        else if(!who&&ex_np_equal(&attr,person,&ask,actor))nrx_accept_value(&pick,value.s,p,bz+so);
        free(one);free(two);free(value.s);p=bz+so;
    }
    return nrx_finish(&pick,out,"reading-expanded-splitquote-v2");
}
