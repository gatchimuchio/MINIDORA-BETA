/* SPDX-License-Identifier: Apache-2.0 */
#include "chat_exp_repair.h"
#include "chat_next_discourse.h"
/* Remove only incidental numeric citations and purely nominal
   parenthetical annotations. Every returned proof maps to the original. */
static bool esp_annotation(const Knowledge*k,const char*a,const char*z,const char*q,bool citation){
    if(z<=a||z-a>160)return false;
    NDWord w[ND_WORD_LIMIT];size_t n=nd_words((NDSpan){a,z},w,ND_WORD_LIMIT);
    if(!n||n>9)return false;
    if(citation){
        for(size_t j=0;j<n;j++)if(strlen(w[j].key)>3||chat_ascii_word_match(q,w[j].key))return false;
        for(const char*t=a;t<z;t++)if(!isdigit((unsigned char)*t)&&!isspace((unsigned char)*t)&&*t!=','&&*t!='-'&&*t!=';')return false;
        return true;
    }
    for(size_t j=0;j<n;j++){
        const char*s=w[j].key;
        if(ND_IS(s,"no","false","incorrect","if","unless","when","because","not","never","without","but","except","or","and","he","she","it","they","is","are","was","were","has","have","had","may","might","would","could","can","did","does","do","said","says","only","also","formerly","previously","later","instead","rather","allegedly","reportedly"))return false;
        if(chat_ascii_word_match(q,s)&&!ND_IS(s,"a","an","the","of","in","on","at","to"))return false;
        if(!isupper((unsigned char)*w[j].s.a)&&!isdigit((unsigned char)*w[j].s.a)&&!ND_IS(s,"a","an","the","of","in","on","at","to")){
            LexVerbs v={0};LexVerb r={0};
            if(lexical_verbs(k,s,&v)&&!v.limited&&lexical_select(&v,LX_PAST|LX_PART|LX_THIRD|LX_ING,NULL,&r)&&r.known)return false;
        }
    }
    for(const char*t=a;t<z;t++)if(*t=='"'||*t=='?'||*t=='!'||*t==';'||*t=='('||*t==')'||*t=='['||*t==']'||*t=='\n')return false;
    return true;
}
static bool esp_map(const char*b,const char*s,const size_t*map,const char*proof,ChatBuf*dst){
    if(!proof||!*proof)return false;
    const char*cur=proof;
    while(*cur){
        const char*z=strchr(cur,'\n');if(!z)z=cur+strlen(cur);
        NDSpan span=nd_trim((NDSpan){cur,z});size_t n=(size_t)(span.z-span.a);
        if(n){
            char*v=nd_slice(span);if(!v)return false;
            const char*a=strstr(s,v);
            if(!a||strstr(a+1,v)){free(v);return false;}
            size_t off=(size_t)(a-s),l=map[off],r=map[off+n-1]+1;
            bool ok=(!dst->n||cb_add(dst,"\n"))&&cb_addn(dst,b+l,r-l);
            free(v);if(!ok)return false;
        }
        cur=*z?z+1:z;
    }
    return dst->n>0;
}
bool reading_exp2_source_parenthesis(const Knowledge*k,const char*b,const ReadIndex*i,const char*q,Evidence*out,bool*p){
    (void)i;if(!k||!b||!q||!out||!p||out->n||strlen(b)>65536||strlen(q)>512||!er_explicit(q)||er_scope(q))return true;
    *p=false;if(!strchr(b,'(')&&!strchr(b,'['))return true;
    size_t n=strlen(b);char*s=malloc(n+1);size_t*map=malloc((n+1)*sizeof*map);
    if(!s||!map){free(s);free(map);return false;}
    size_t m=0;bool changed=false,quoted=false;
    for(size_t x=0;x<n;x++){
        if(b[x]=='"')quoted=!quoted;
        if(!quoted&&(b[x]=='('||b[x]=='[')){
            char close=b[x]=='('?')':']';const char*z=strchr(b+x+1,close);
            if(z&&esp_annotation(k,b+x+1,z,q,b[x]=='[')){
                if(m&&isalnum((unsigned char)s[m-1])&&isalnum((unsigned char)z[1])){s[m]=' ';map[m++]=x;}
                x=(size_t)(z-b);changed=true;continue;
            }
        }
        if(m&&b[x]==' '&&s[m-1]==' '&&changed)continue;
        s[m]=b[x];map[m++]=x;
    }
    s[m]='\0';map[m]=n;
    Evidence e={0};bool ok=true,polar=false,conf=false;
    if(changed)ok=reading_registry_raw_status(k,s,q,&e,&polar,&conf);
    if(ok&&!conf&&e.n){
        const char*cur=s,*end=s+m;NDSpan region;
        while(ok&&!conf&&nd_next_sentence(&cur,end,&region)){
            char*part=nd_slice(region);if(!part){ok=false;break;}
            Evidence rival={0};bool rp=false,rc=false;ok=reading_registry_raw_status(k,part,q,&rival,&rp,&rc);
            if(rc)conf=true;
            for(size_t j=0;j<rival.n;j++)if(rp!=polar||!chat_equal(er_surface(rival.e[j].value),er_surface(e.e[0].value)))conf=true;
            evidence_free(&rival);free(part);
        }
    }
    if(ok&&!conf&&e.n&&reading_raw_proof_valid(s,&e)){
        Evidence projected={0};
        for(size_t j=0;j<e.n&&ok;j++){
            ChatBuf d={0};bool valid=esp_map(b,s,map,e.e[j].document,&d);
            if(!valid||(!polar&&!strstr(b,e.e[j].value))){evidence_free(&projected);free(d.s);break;}
            ok=evidence_add(&projected,e.e[j].value,"原文注記写像",d.s,"reading-parenthesis-v2");free(d.s);
        }
        if(ok&&projected.n==e.n&&reading_raw_proof_valid(b,&projected)){*out=projected;projected=(Evidence){0};*p=polar;}
        evidence_free(&projected);
    }
    evidence_free(&e);free(s);free(map);return ok;
}
