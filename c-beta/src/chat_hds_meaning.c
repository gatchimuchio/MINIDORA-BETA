/* SPDX-License-Identifier: Apache-2.0 */
#include "chat_hds_meaning.h"

/* Shared value ownership, non-destructive observation and proof composition.
 * No result is chosen here; contradictory observations remain distinct. */
#define HM_FRAME_LIMIT 8192u

static bool copy_text(char**d,const char*s){
    *d=s?chat_dup(s):NULL;return !s||*d;
}
void hm_frame_free(HmFrame*f){
    if(!f)return;
    free(f->predicate);free(f->source);free(f->action);free(f->alias);free(f->qualifier);free(f->modal);
    free(f->relative_head);free(f->relative_full);
    for(size_t r=0;r<HM_ROLES;r++)free(f->role[r]);
    *f=(HmFrame){0};
}
bool hm_frame_clone(HmFrame*d,const HmFrame*s){
    if(!d||!s)return false;
    *d=*s;d->predicate=d->source=d->action=d->alias=d->qualifier=d->modal=d->relative_head=d->relative_full=NULL;
    for(size_t r=0;r<HM_ROLES;r++)d->role[r]=NULL;
    bool ok=copy_text(&d->predicate,s->predicate)&&copy_text(&d->source,s->source)&&
      copy_text(&d->action,s->action)&&copy_text(&d->alias,s->alias)&&copy_text(&d->qualifier,s->qualifier)&&copy_text(&d->modal,s->modal)&&
      copy_text(&d->relative_head,s->relative_head)&&copy_text(&d->relative_full,s->relative_full);
    for(size_t r=0;r<HM_ROLES&&ok;r++)ok=copy_text(&d->role[r],s->role[r]);
    if(!ok)hm_frame_free(d);
    return ok;
}
static const char*hm_bare(const char*s){
    if(!s)return "";
    while(isspace((unsigned char)*s))s++;
    if((s[0]=='t'||s[0]=='T')&&strlen(s)>4&&tolower((unsigned char)s[1])=='h'&&tolower((unsigned char)s[2])=='e'&&s[3]==' ')return s+4;
    if((s[0]=='a'||s[0]=='A')&&s[1]==' ')return s+2;
    if((s[0]=='a'||s[0]=='A')&&s[1]&&(s[1]=='n'||s[1]=='N')&&s[2]==' ')return s+3;
    return s;
}
/* Lexical NP equivalence is not a licence to assert co-reference: callers
 * must additionally account for identity, determiners and source scope. */
bool hm_same(const char*a,const char*b){
    if(!a||!b)return a==b;
    a=hm_bare(a);b=hm_bare(b);
    while(*a&&*b){
        if(isspace((unsigned char)*a)&&isspace((unsigned char)*b)){
            do{a++;}while(isspace((unsigned char)*a));
            do{b++;}while(isspace((unsigned char)*b));
        }else if(tolower((unsigned char)*a++)!=tolower((unsigned char)*b++))return false;
    }
    while(isspace((unsigned char)*a))a++;
    while(isspace((unsigned char)*b))b++;
    return !*a&&!*b;
}
bool hm_predicate_same(const Knowledge*k,const char*a,const char*b){
    if(!a||!b)return a==b;
    if(chat_equal(a,b))return true;
    if(openverb_is(a)||openverb_is(b))return openverb_identity(a,b);
    return k&&k->lexicon&&lexicon_equivalent(k->lexicon,a,b,LEX_EN,LEX_VERB);
}
static bool hm_textsame(const char*a,const char*b){return a&&b?chat_equal(a,b):a==b;}
static bool frame_same(const HmFrame*a,const HmFrame*b,bool proof){
    if(!hm_textsame(a->predicate,b->predicate)||!hm_textsame(a->action,b->action)||!hm_textsame(a->alias,b->alias)||
       !hm_textsame(a->qualifier,b->qualifier)||!hm_textsame(a->modal,b->modal)||!hm_textsame(a->relative_head,b->relative_head)||
       !hm_textsame(a->relative_full,b->relative_full)||a->tense!=b->tense||a->scope!=b->scope||
       a->aspect!=b->aspect||a->complement!=b->complement||a->multiple_roles!=b->multiple_roles||a->negative!=b->negative||
       a->speech!=b->speech||a->projection!=b->projection||a->japanese!=b->japanese||a->relation!=b->relation||a->dative!=b->dative)return false;
    for(size_t h=0;h<HM_ROLES;h++)if(!hm_textsame(a->role[h],b->role[h]))return false;
    return !proof||((a->source_positioned==b->source_positioned)&&
       (!a->source_positioned||a->source_offset==b->source_offset)&&
       (a->source&&b->source?!strcmp(a->source,b->source):a->source==b->source));
}
bool hm_source_valid(const char*body,const char*source){
    if(!body||!source||!*source)return false;
    if(strstr(body,source))return true;
    const char*a=source;size_t count=0;
    while(*a){
        const char*z=strchr(a,'\n');if(!z)z=a+strlen(a);
        const char*x=a,*y=z;while(x<y&&isspace((unsigned char)*x))x++;
        while(y>x&&isspace((unsigned char)y[-1]))y--;
        if(x==y)return false;
        char*line=chat_slice(x,(size_t)(y-x));if(!line)return false;
        bool got=strstr(body,line)!=NULL;free(line);if(!got)return false;
        count++;a=*z?z+1:z;
    }
    return count!=0;
}
void hm_graph_free(HmGraph*g){
    if(!g)return;
    for(size_t j=0;j<g->n;j++)hm_frame_free(g->v+j);
    free(g->v);free(g->source_owner);*g=(HmGraph){0};
}
bool hm_graph_add(HmGraph*g,const HmFrame*f){
    if(!g||!f)return false;
    if(!f->predicate||!*f->predicate||!f->source||!*f->source)return true;
    if(g->body&&!hm_source_valid(g->body,f->source))return true;
    if(f->source_positioned){
        if(!g->body)return true;
        size_t length=strlen(g->body),span=strlen(f->source);
        if(f->source_offset>length||span>length-f->source_offset||
           memcmp(g->body+f->source_offset,f->source,span))return true;
    }
    if(hm_graph_locate(g,f)!=SIZE_MAX)return true;
    if(g->n>=HM_FRAME_LIMIT){g->limited=true;return true;}
    /* Clone before realloc: f can be an existing graph frame. */
    HmFrame x={0};if(!hm_frame_clone(&x,f))return false;
    if(g->n==g->cap){
        size_t c=g->cap?g->cap*2:32;if(c>HM_FRAME_LIMIT)c=HM_FRAME_LIMIT;
        HmFrame*p=realloc(g->v,c*sizeof*p);
        if(!p){hm_frame_free(&x);return false;}
        g->v=p;g->cap=c;
    }
    g->v[g->n++]=x;
    return true;
}
size_t hm_graph_locate(const HmGraph*g,const HmFrame*f){
    if(!g||!f)return SIZE_MAX;
    for(size_t j=0;j<g->n;j++)if(frame_same(g->v+j,f,true))return j;
    return SIZE_MAX;
}
bool hm_graph_derive(HmGraph*g,const HmFrame*f,size_t a,size_t b){
    if(!g||!f||a>=g->n||(b!=SIZE_MAX&&b>=g->n))return false;
    HmFrame x={0};if(!hm_frame_clone(&x,f))return false;
    ChatBuf p={0};bool ok=cb_add(&p,g->v[a].source);
    if(ok&&b!=SIZE_MAX&&!hm_textsame(g->v[a].source,g->v[b].source))
        ok=cb_add(&p,"\n")&&cb_add(&p,g->v[b].source);
    if(!ok){hm_frame_free(&x);free(p.s);return false;}
    free(x.source);x.source=cb_take(&p);x.source_positioned=false;x.source_offset=0;x.derived=true;x.parent[0]=a;x.parent[1]=b;
    ok=x.source&&hm_graph_add(g,&x);
    hm_frame_free(&x);return ok;
}
void hm_requests_free(HmRequests*r){
    if(!r)return;
    for(size_t j=0;j<r->n;j++){
        hm_frame_free(&r->v[j].frame);free(r->v[j].class_name);free(r->v[j].time_prep);free(r->v[j].context_proof);
    }
    *r=(HmRequests){0};
}
bool hm_request_add(HmRequests*set,const HmRequest*r){
    if(!set||!r)return false;
    if(!r->frame.predicate||!*r->frame.predicate)return true;
    if(r->ask< -2||r->ask>=HM_ROLES)return true;
    for(size_t j=0;j<set->n;j++){
        const HmRequest*x=set->v+j;
        if(x->ask==r->ask&&x->measure==r->measure&&x->polar==r->polar&&x->open==r->open&&x->passive==r->passive&&
          x->count==r->count&&x->person==r->person&&x->containment==r->containment&&
          x->event_bound==r->event_bound&&(!x->event_bound||x->event_index==r->event_index)&&
          x->edge_query==r->edge_query&&x->edge_reverse==r->edge_reverse&&x->edge_relation==r->edge_relation&&hm_textsame(x->class_name,r->class_name)&&
          hm_textsame(x->time_prep,r->time_prep)&&hm_textsame(x->context_proof,r->context_proof)&&frame_same(&x->frame,&r->frame,false))return true;
    }
    if(set->n==HM_REQUEST_CAP){set->limited=true;return true;}
    HmRequest x=*r;x.frame=(HmFrame){0};x.class_name=x.time_prep=x.context_proof=NULL;
    if(!hm_frame_clone(&x.frame,&r->frame)||!copy_text(&x.class_name,r->class_name)||
     !copy_text(&x.time_prep,r->time_prep)||!copy_text(&x.context_proof,r->context_proof)){
        hm_frame_free(&x.frame);free(x.class_name);free(x.time_prep);free(x.context_proof);return false;
    }
    set->v[set->n++]=x;return true;
}
