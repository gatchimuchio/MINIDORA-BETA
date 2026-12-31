/* SPDX-License-Identifier: Apache-2.0 */
#include "chat_ja_table.h"
static bool copy_col(JtbTable*out,const JtbCol*c){
    if(out->nc==JTB_COLS)return false;
    JtbCol*d=out->c+out->nc++;*d=*c;d->name=chat_dup(c->name);d->base=chat_dup(c->base);d->qual=chat_dup(c->qual);
    return d->name&&d->base&&d->qual;
}
static bool copy_cell(JtbCell*d,const JtbCell*c){d->raw=c->raw;d->s=c->s?chat_dup(c->s):NULL;return !c->s||d->s;}
static bool unique_keys(const JtbTable*t,size_t col){
    for(size_t i=0;i<t->nr;i++){
        const char*x=t->r[i].v[col].s;if(jtb_missing(x))return false;
        for(size_t j=0;j<i;j++)if(!strcmp(x,t->r[j].v[col].s))return false;
    }
    return true;
}
bool jtb_join(const JtbTable*a,const JtbTable*b,JqSpan key,int kind,JtbTable*out){
    memset(out,0,sizeof *out);int ka=jtb_col(a,key),kb=jtb_col(b,key);
    if(ka<0||kb<0||!unique_keys(b,(size_t)kb)||a->nc+b->nc-1>JTB_COLS)return false;
    /* Keys are identifiers, not measurements. Do not merge 01 and 1. The left
       key may repeat (many-to-one); the right key must uniquely identify a row. */
    if(a->c[ka].unit||b->c[kb].unit)return false;
    out->raw=jq_proof_union(a->raw,b->raw);
    for(size_t i=0;i<a->nc;i++)if(!copy_col(out,a->c+i))goto fail;
    for(size_t i=0;i<b->nc;i++)if((int)i!=kb&&!copy_col(out,b->c+i))goto fail;
    out->r=calloc(JTB_ROWS,sizeof *out->r);if(!out->r)goto fail;
    for(size_t i=0;i<a->nr;i++){
        const char*x=a->r[i].v[ka].s;if(jtb_missing(x))goto fail;
        size_t j=0;while(j<b->nr&&strcmp(x,b->r[j].v[kb].s))j++;
        if(j==b->nr&&kind==1)goto fail;
        if(j==b->nr&&kind==2)continue;
        JtbRow*r=out->r+out->nr++;r->raw=a->r[i].raw;
        for(size_t c=0;c<a->nc;c++)if(!copy_cell(r->v+c,a->r[i].v+c))goto fail;
        if(j<b->nr){size_t p=a->nc;r->raw=jq_proof_union(r->raw,b->r[j].raw);for(size_t c=0;c<b->nc;c++)if((int)c!=kb&&!copy_cell(r->v+p++,b->r[j].v+c))goto fail;}
    }
    return true;
fail: jtb_free_table(out);return false;
}
