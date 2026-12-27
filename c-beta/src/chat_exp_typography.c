/* SPDX-License-Identifier: Apache-2.0 */
#include "chat_exp_repair.h"

/* Reversible typography normalization with original-byte coordinates.
 * Text normalization is not new evidence. Every accepted source fragment
 * is mapped back to the original bytes, including multi-fragment proofs. */
bool reading_registry_expanded_raw(const Knowledge*,const char*,const char*,Evidence*,bool*,bool*);
typedef struct {char*text;size_t*at;size_t n;bool changed;} EtText;
static void et_free(EtText*t){free(t->text);free(t->at);*t=(EtText){0};}
static bool et_text(const char*s,EtText*t){
    size_t n=strlen(s);t->text=malloc(n+1);t->at=malloc((n+1)*sizeof *t->at);
    if(!t->text||!t->at){et_free(t);return false;}
    size_t j=0;
    for(size_t z=0;z<n;){
        size_t step=1;char c=s[z];
        if(!strncmp(s+z,"’",3)||!strncmp(s+z,"‘",3)){c='\'';step=3;}
        else if(!strncmp(s+z,"“",3)||!strncmp(s+z,"”",3)){c='"';step=3;}
        else if(!strncmp(s+z,"\xc2\xa0",2)){c=' ';step=2;}
        else if(!strncmp(s+z,"\xe2\x80\xaf",3)||!strncmp(s+z,"\xe2\x80\x89",3)){c=' ';step=3;}
        else if(!strncmp(s+z,"\r\n",2)){c='\n';step=2;}
        else if(c=='\t'){c=' ';}
        t->changed|=step!=1||c!=s[z];t->at[j]=z;t->text[j++]=c;z+=step;
    }
    t->text[j]=0;t->at[j]=n;t->n=j;return true;
}
static bool et_unquoted(const char*s,size_t a,size_t z){
    bool dq=false,sq=false;
    for(size_t j=0;j<z;j++){
        char c=s[j];
        if(c=='"'){if(!sq)dq=!dq;if(j>=a)return false;continue;}
        if(!dq&&c=='\''){
            bool left=j&&isalnum((unsigned char)s[j-1]),right=isalnum((unsigned char)s[j+1]);
            if(!(left&&right)&&(sq||!left)){sq=!sq;if(j>=a)return false;}
        }
        if(j>=a&&(dq||sq))return false;
    }
    return !dq&&!sq;
}
static bool et_span(ChatBuf*b,const char*source,const EtText*t,const char*a,size_t n){
    if(!n)return false;
    char*piece=chat_slice(a,n);if(!piece)return false;
    const char*hit=t->text;
    while((hit=strstr(hit,piece))!=NULL){
        size_t off=(size_t)(hit-t->text);
        if(et_unquoted(t->text,off,off+n))break;
        hit++;
    }
    free(piece);if(!hit)return false;
    size_t pos=(size_t)(hit-t->text);
    return cb_addn(b,source+t->at[pos],t->at[pos+n]-t->at[pos]);
}
static char*et_proof(const char*source,const EtText*t,const char*proof){
    if(!proof||!*proof)return NULL;
    ChatBuf b={0};
    if(et_span(&b,source,t,proof,strlen(proof)))return cb_take(&b);
    free(b.s);b=(ChatBuf){0};
    const char*p=proof;size_t count=0;
    while(*p){
        const char*z=strchr(p,'\n');if(!z)z=p+strlen(p);
        const char*a=p;while(a<z&&isspace((unsigned char)*a))a++;
        while(z>a&&isspace((unsigned char)z[-1]))z--;
        if(a<z){
            if(count++&&!cb_add(&b,"\n")){free(b.s);return NULL;}
            if(!et_span(&b,source,t,a,(size_t)(z-a))){free(b.s);return NULL;}
        }
        const char*next=strchr(p,'\n');if(!next)break;p=next+1;
    }
    if(!count){free(b.s);return NULL;}
    return cb_take(&b);
}
bool reading_exp_typography(const Knowledge*k,const char*body,const ReadIndex*i,const char*q,Evidence*out,bool*p){
    (void)i;if(!k||!body||!q||!out||!p||out->n||strlen(body)>65536||strlen(q)>1024)return true;
    EtText b={0},x={0};if(!et_text(body,&b)||!et_text(q,&x)){et_free(&b);et_free(&x);return false;}
    bool ok=true,conflict=false,polar=false;Evidence e={0},mapped={0};*p=false;
    if((b.changed||x.changed)&&er_explicit(x.text)){
        ok=reading_registry_raw_status(k,b.text,x.text,&e,&polar,&conflict);
        if(ok&&!conflict&&!e.n)ok=reading_registry_expanded_raw(k,b.text,x.text,&e,&polar,&conflict);
        for(size_t j=0;j<e.n&&ok&&!conflict;j++){
            const MdDecisionEvidence*r=e.e+j;
            char*proof=et_proof(body,&b,r->document);
            if(!proof){conflict=true;break;}
            /* Leave derived numerical/boolean answers untouched; map
               literal answer surface wherever it is part of the proof. */
            char*value=NULL;
            if(!polar&&strstr(r->document,r->value))value=et_proof(body,&b,r->value);
            ok=evidence_add(&mapped,value?value:r->value,"提示資料（可逆文字座標）",proof,"reading-typography-v1");
            free(value);free(proof);
        }
        if(ok&&!conflict&&mapped.n&&reading_raw_proof_valid(body,&mapped)){
            ErPick pick={0};er_offer(&pick,body,&mapped,polar);ok=er_finish(&pick,out,p,ok);
        }
    }
    evidence_free(&mapped);evidence_free(&e);et_free(&b);et_free(&x);return ok;
}
