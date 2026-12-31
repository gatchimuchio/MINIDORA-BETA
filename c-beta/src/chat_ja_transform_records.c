/* SPDX-License-Identifier: Apache-2.0 */
#include "chat_ja_transform.h"
static const char *colon(const char*s,size_t*w){
    const char*a=strchr(s,':'),*b=strstr(s,"：");
    if(a&&(!b||a<b)){*w=1;return a;}
    if(b){*w=3;return b;}return NULL;
}
static bool markdown_cell(ChatBuf*b,const char*s){
    for(const char*p=s;*p;p++){
        if(*p=='|'){if(!cb_add(b,"｜"))return false;}
        else if(*p=='\r'||*p=='\n'){if(!cb_add(b," "))return false;}
        else if(!cb_addn(b,p,1))return false;
    }
    return true;
}
static bool speaker(const JtPlan*p,const JtUnits*u,ChatBuf*b,ChatBuf*proof,bool*complete){
    char *speaker[JT_UNITS]={0},*body[JT_UNITS]={0};bool ok=true;
    for(size_t i=0;i<u->n&&ok;i++){
        char *s=jt_span(&u->unit[i]);if(!s){ok=false;break;}
        size_t w=0;const char*x=colon(s,&w);
        if(x&&x!=s&&x-s<=96){
            char*q=chat_slice(s,(size_t)(x-s));speaker[i]=q?chat_trim(q):NULL;free(q);
            body[i]=chat_trim(x+w);
            if(!speaker[i]||!body[i])ok=false;
        }else{
            speaker[i]=chat_dup("話者未記載");body[i]=chat_dup(s);
            if(!speaker[i]||!body[i])ok=false;
        }
        free(s);
    }
    if(ok)ok=cb_add(b,"明示された話者別の発話（各話者内の原文順）\n");
    for(size_t i=0;i<u->n&&ok;i++){
        bool seen=false;for(size_t j=0;j<i;j++)if(chat_equal(speaker[j],speaker[i]))seen=true;
        if(seen)continue;
        ok=cb_fmt(b,"\n%s\n",speaker[i]);
        for(size_t j=i;j<u->n&&ok;j++)if(chat_equal(speaker[i],speaker[j])){
            ok=cb_fmt(b,"- [%zu行] %s\n",u->unit[j].line,body[j])&&jt_proof(proof,p,&u->unit[j],speaker[i]);
        }
    }
    for(size_t i=0;i<u->n;i++){free(speaker[i]);free(body[i]);}
    if(ok)*complete=true;
    return ok;
}
static int coordinate(const char*s){
    static const char*const labels[]={"目的","手段","条件","制約","対象","主体","根拠","入力","出力","判定","停止","その他"};
    for(size_t i=0;i<sizeof labels/sizeof*labels-1;i++)if(!strcmp(s,labels[i]))return (int)i;
    if(!strcmp(s,"方法"))return 1;
    if(!strcmp(s,"限界")||!strcmp(s,"境界"))return 3;
    if(!strcmp(s,"担当者")||!strcmp(s,"責任者"))return 5;
    return 11;
}
static bool coordinates(const JtPlan*p,const JtUnits*u,ChatBuf*b,ChatBuf*proof,bool*complete){
    static const char*const labels[]={"目的","手段","条件","制約","対象","主体","根拠","入力","出力","判定","停止","その他・ラベル不明"};
    int group[JT_UNITS];
    for(size_t i=0;i<u->n;i++){
        char*s=jt_span(&u->unit[i]);if(!s)return false;size_t w=0;const char*x=colon(s,&w);group[i]=11;
        if(x){char*q=chat_slice(s,(size_t)(x-s));char*t=q?chat_trim(q):NULL;free(q);
            if(!t){free(s);return false;}group[i]=coordinate(t);free(t);}
        free(s);
    }
    for(size_t i=0;i<sizeof labels/sizeof*labels;i++){
        size_t n=0;for(size_t j=0;j<u->n;j++)if(group[j]==(int)i)n++;
        if(!n&&i>=4)continue;
        n=0;if(!cb_fmt(b,"\n%s\n",labels[i]))return false;
        for(size_t j=0;j<u->n;j++)if(group[j]==(int)i){
            n++;if(!cb_add(b,"- ")||!cb_addn(b,u->unit[j].a,(size_t)(u->unit[j].b-u->unit[j].a))||
                !cb_add(b,"\n")||!jt_proof(proof,p,&u->unit[j],labels[i]))return false;
        }
        if(!n&&i<4&&!cb_add(b,"- 明示記述なし。\n"))return false;
    }
    *complete=true;return true;
}
/* Field separators belong only to the outer record. Quoted/parenthesized
 * text can contain literal separators with no second field ownership. */
static char*record_separator(char*s,size_t*step){
    unsigned depth=0;bool ascii=false;
    for(char*p=s;*p;){
        if(*p=='"'&&(p==s||p[-1]!='\\')){ascii=!ascii;p++;continue;}
        if(!ascii&&(!strncmp(p,"「",3)||!strncmp(p,"『",3)||!strncmp(p,"（",3)||!strncmp(p,"【",3))){depth++;p+=3;continue;}
        if(!ascii&&(!strncmp(p,"」",3)||!strncmp(p,"』",3)||!strncmp(p,"）",3)||!strncmp(p,"】",3))){if(depth)depth--;p+=3;continue;}
        if(!ascii&&(*p=='('||*p=='['||*p=='{')){depth++;p++;continue;}
        if(!ascii&&(*p==')'||*p==']'||*p=='}')){if(depth)depth--;p++;continue;}
        if(!ascii&&!depth&&(*p==';'||!strncmp(p,"；",3))){*step=*p==';'?1:3;return p;}
        p++;
    }
    return NULL;
}
static int record_axis(const char*s){
    if(!strcmp(s,"担当者")||!strcmp(s,"担当")||!strcmp(s,"責任者"))return 0;
    if(!strcmp(s,"期限")||!strcmp(s,"期日")||!strcmp(s,"納期"))return 1;
    if(!strcmp(s,"作業")||!strcmp(s,"内容")||!strcmp(s,"実施事項"))return 2;
    return -1;
}
static bool record_table(const JtPlan*p,const JtUnits*u,ChatBuf*b,ChatBuf*proof,bool*complete){
    if(!cb_add(b,"明示された作業記録\n\n| 原文行 | 担当者 | 期限 | 作業 | 補足（未分類） |\n|---|---|---|---|---|\n"))return false;
    for(size_t i=0;i<u->n;i++){
        char*s=jt_span(&u->unit[i]);if(!s)return false;char*value[3]={0};ChatBuf unknown={0};bool ok=true;
        char*a=s;
        while(*a&&ok){
            size_t step=0;char*x=record_separator(a,&step);
            char*part=x?chat_slice(a,(size_t)(x-a)):chat_dup(a);
            if(!part){ok=false;break;}
            size_t w=0;const char*z=colon(part,&w);int which=-1;
            if(z){char*q=chat_slice(part,(size_t)(z-part));char*t=q?chat_trim(q):NULL;free(q);if(t){which=record_axis(t);free(t);}}
            if(which>=0){
                char*v=chat_trim(z+w);if(!v){free(part);ok=false;break;}
                if(value[which]&&!chat_equal(value[which],v)){
                    /* Duplicate conflicting fields are explicitly
                     * represented as a conflict, not silently replaced. */
                    ChatBuf conflict={0};ok=cb_fmt(&conflict,"［競合］%s / %s",value[which],v);
                    if(ok){free(value[which]);value[which]=cb_take(&conflict);ok=value[which]!=NULL;}
                    free(conflict.s);free(v);
                }else if(!value[which])value[which]=v;else free(v);
            }else{
                if(unknown.n)ok=cb_add(&unknown,"；");
                if(ok)ok=cb_add(&unknown,part);
            }
            free(part);if(!x)break;a=x+step;
        }
        if(ok)ok=cb_fmt(b,"| %zu | ",u->unit[i].line);
        for(size_t j=0;j<3&&ok;j++)ok=markdown_cell(b,value[j]?value[j]:"［未記載］")&&cb_add(b," | ");
        if(ok)ok=markdown_cell(b,unknown.s?unknown.s:"")&&cb_add(b," |\n")&&jt_proof(proof,p,&u->unit[i],"作業記録の明示ラベル");
        for(size_t j=0;j<3;j++)free(value[j]);
        free(unknown.s);free(s);if(!ok)return false;
    }
    *complete=true;return true;
}
bool jt_records(const JtPlan*p,const JtUnits*u,ChatBuf*b,ChatBuf*proof,bool*complete){
    *complete=false;
    if(p->kind==JT_SPEAKER)return speaker(p,u,b,proof,complete);
    if(p->kind==JT_COORD)return coordinates(p,u,b,proof,complete);
    return record_table(p,u,b,proof,complete);
}
