/* SPDX-License-Identifier: Apache-2.0 */
#include "chat_plan.h"
#include <stdlib.h>
#define STATE_LIMIT 4096
typedef struct {uint64_t state;int parent;unsigned action;size_t depth;} Node;
bool plan_solve(uint64_t initial,uint64_t goal,uint64_t forbidden,const MdPlanAction *actions,size_t n,MdPlanPath *out){
    if(!out)return false;
    *out=(MdPlanPath){0};if((goal&forbidden)||(!actions&&n)||n>256)return false;
    for(size_t i=0;i<n;i++)if((actions[i].require&actions[i].forbid)||(actions[i].add&actions[i].remove))return false;
    Node *nodes=calloc(STATE_LIMIT,sizeof(*nodes));if(!nodes)return false;
    size_t count=1,head=0;int finish=-1;nodes[0]=(Node){initial,-1,0,0};
    while(head<count){
        Node cur=nodes[head];size_t current=head++;
        if((cur.state&goal)==goal&&!(cur.state&forbidden)){finish=(int)current;break;}
        if(cur.depth==MD_PLAN_MAX_STEPS){out->exhausted=true;continue;}
        for(size_t i=0;i<n;i++){
            const MdPlanAction *a=&actions[i];
            if((cur.state&a->require)!=a->require||(cur.state&a->forbid))continue;
            uint64_t next=(cur.state&~a->remove)|a->add;bool seen=false;
            for(size_t j=0;j<count;j++)if(nodes[j].state==next){seen=true;break;}
            if(seen)continue;
            if(count==STATE_LIMIT){out->exhausted=true;continue;}
            nodes[count++]=(Node){next,(int)current,a->label,cur.depth+1};
        }
    }
    out->visited=count;
    if(finish>=0){
        out->found=true;out->count=nodes[finish].depth;int j=finish;
        for(size_t step=out->count;step>0;step--){
            out->actions[step-1]=nodes[j].action;out->states[step]=nodes[j].state;j=nodes[j].parent;
        }
        out->states[0]=initial;
    }
    free(nodes);return true;
}
