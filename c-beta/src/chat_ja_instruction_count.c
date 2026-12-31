/* SPDX-License-Identifier: Apache-2.0 */
#include "chat_internal.h"
#include "chat_ja_instruction.h"

/* 和数字の位取り・桁列・全角算用数字を区別する。
 * 異なる表記法の無制限な混合と桁の逆順は採用しない。 */
static int digit(const char *p,size_t *width,int *script){
    if(*p>='0'&&*p<='9'){*width=1;*script=1;return *p-'0';}
    static const char*d[]={"〇","一","二","三","四","五","六","七","八","九"};
    static const char*f[]={"０","１","２","３","４","５","６","７","８","９"};
    for(int i=0;i<10;i++){
        if(!strncmp(p,d[i],3)){*width=3;*script=2;return i;}
        if(!strncmp(p,f[i],3)){*width=3;*script=1;return i;}
    }
    if(!strncmp(p,"零",3)){*width=3;*script=2;return 0;}
    return -1;
}
static size_t scale(const char *p){
    if(!strncmp(p,"十",3))return 10;
    if(!strncmp(p,"百",3))return 100;
    if(!strncmp(p,"千",3))return 1000;
    if(!strncmp(p,"万",3))return 10000;
    return 0;
}
bool ja_instruction_count(const char **text,size_t *number){
    const char *start=*text,*p=start;size_t total=0,group=0,seq=0;
    size_t previous=10000,count=0;int style=0;
    bool unit=false,have_group=false,have_man=false;int last=-1;
    while(*p){
        size_t w=0;int sc=0,v=digit(p,&w,&sc);
        if(v>=0){
            if(style&&style!=sc)return false;
            style=sc;
            if(unit&&last>=0)return false;
            if(seq>10000||(seq==10000&&v>0))return false;
            seq=seq*10+(size_t)v;count++;
            last=v;p+=w;continue;
        }
        size_t u=scale(p);if(!u)break;
        if(style==1||count>1)return false;
        style=2;unit=true;
        if(u==10000){
            if(have_man||last==0)return false;
            size_t vgroup=group+(last<0?0:(size_t)last);
            if(!vgroup){if(have_group)return false;vgroup=1;}
            if(vgroup>10)return false;
            total=vgroup*10000;have_man=true;group=0;previous=10000;
        }else{
            if(u>=previous||last==0)return false;
            group+=(last<0?1:(size_t)last)*u;previous=u;
        }
        last=-1;seq=0;count=0;have_group=true;p+=3;
    }
    if(p==start)return false;
    size_t answer=unit?total+group+(last<0?0:(size_t)last):seq;
    if(answer>100000)return false;
    *number=answer;*text=p;return true;
}
