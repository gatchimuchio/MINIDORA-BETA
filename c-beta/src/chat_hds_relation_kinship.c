/* SPDX-License-Identifier: Apache-2.0 */
#include "chat_hds_relations_private.h"

/* The table is a relation schema, not a catalogue of facts. Narrow
 * gendered terms imply generic positive relations but not their
 * negative counterparts. */
typedef struct{const char*name,*base,*inverse;} HrKin;
static const HrKin family[]={
 {"parent","parent","child"},{"father","parent",NULL},{"mother","parent",NULL},
 {"child","child","parent"},{"son","child",NULL},{"daughter","child",NULL},
 {"sibling","sibling","sibling"},{"brother","sibling",NULL},{"sister","sibling",NULL},
 {"grandparent","grandparent","grandchild"},{"grandfather","grandparent",NULL},{"grandmother","grandparent",NULL},
 {"grandchild","grandchild","grandparent"},{"grandson","grandchild",NULL},{"granddaughter","grandchild",NULL},
 {"great-grandparent","great-grandparent","great-grandchild"},{"great-grandfather","great-grandparent",NULL},{"great-grandmother","great-grandparent",NULL},
 {"great-grandchild","great-grandchild","great-grandparent"},{"great-grandson","great-grandchild",NULL},{"great-granddaughter","great-grandchild",NULL},
 {"ancestor","ancestor","descendant"},{"descendant","descendant","ancestor"},
 {"cousin","cousin","cousin"},{"spouse","spouse","spouse"},{"wife","spouse",NULL},{"husband","spouse",NULL}
};
static const HrKin *hr_find_kin(const char*s){
    if(s)for(size_t j=0;j<sizeof family/sizeof*family;j++)if(chat_equal(s,family[j].name))return family+j;
    return NULL;
}
bool hr_kin(const char*s){return hr_find_kin(s)!=NULL;}
static bool hr_kin_operand(const char*s,const char**name,char**owner){
    const char*p=hr_article(s);*owner=NULL;*name=NULL;
    if(!p)return true;
    size_t n=strlen(p);
    for(size_t j=0;j<sizeof family/sizeof*family;j++){
        const char*head=family[j].name;
        const char*x=hr_after(p,head);x=hr_after(x,"of");
        if(x&&hr_reference(x)){*name=head;*owner=chat_dup(x);return *owner!=NULL;}
        size_t z=strlen(head);
        if(n>z+3&&p[n-z-1]==' '&&p[n-z-2]=='s'&&p[n-z-3]=='\''&&chat_equal(p+n-z,head)){
            char*o=chat_slice(p,n-z-3);if(!o)return false;
            if(hr_reference(o)){*name=head;*owner=o;return true;}free(o);
        }
    }
    const char*x=hr_after(p,"married");x=hr_after(x,"to");
    if(x&&hr_reference(x)){*name="spouse";*owner=chat_dup(x);return *owner!=NULL;}
    return true;
}
bool hr_kin_view(const HmFrame*f,HmFrame*out){
    const char*name=NULL,*person=f->role[HM_SUBJECT];char*owner=NULL;
    if(!hr_kin_operand(f->role[HM_OBJECT],&name,&owner))return false;
    if(!name){person=f->role[HM_OBJECT];if(!hr_kin_operand(f->role[HM_SUBJECT],&name,&owner))return false;}
    bool ok=true;
    if(name&&hr_reference(person)&&!hm_same(person,owner)){
        HmFrame v=hr_coordinates(f,HM_KINSHIP,name,person,owner);ok=hm_frame_clone(out,&v);
    }
    free(owner);return ok;
}
/* Parent links retain the gender-specific or symmetric premise from
 * which each weaker generic/inverse relation follows. */
bool hr_kin_single(HmGraph*g,size_t i){
    HmFrame f=g->v[i];
    const HrKin*r=hr_find_kin(f.predicate);if(!r||!hr_pair(&f))return true;
    const char*a=f.role[HM_SUBJECT],*b=f.role[HM_OBJECT];
    if(!hr_reference(a)||!hr_reference(b))return true;
    if(r->inverse){
        HmFrame v=hr_coordinates(&f,HM_KINSHIP,r->inverse,b,a);
        if(!hr_insert(g,&v,i,SIZE_MAX))return false;
    }
    if(!f.negative&&!chat_equal(r->name,r->base)){
        HmFrame v=hr_coordinates(&f,HM_KINSHIP,r->base,a,b);
        if(!hr_insert(g,&v,i,SIZE_MAX))return false;
    }
    if(!f.negative&&(chat_equal(r->name,"parent")||chat_equal(r->name,"grandparent")||chat_equal(r->name,"great-grandparent"))){
        HmFrame v=hr_coordinates(&f,HM_KINSHIP,"ancestor",a,b);
        if(!hr_insert(g,&v,i,SIZE_MAX))return false;
    }
    return true;
}
bool hr_kin_compose(HmGraph*g,size_t i,size_t j){
    HmFrame a=g->v[i],b=g->v[j];
    const char*s=a.role[HM_SUBJECT],*m=a.role[HM_OBJECT],*u=b.role[HM_SUBJECT],*o=b.role[HM_OBJECT];
    if(!hr_pair(&a)||!hr_pair(&b)||!hr_reference(s)||!hr_reference(m)||!hr_reference(u)||!hr_reference(o))return true;
    const HrKin*ar=hr_find_kin(a.predicate),*br=hr_find_kin(b.predicate);
    if(!ar||!br)return true;
    bool ap=chat_equal(ar->base,"parent"),bp=chat_equal(br->base,"parent");
    if(ap&&bp&&hm_same(s,u)&&!hm_same(m,o)){
        HmFrame v=hr_coordinates(&a,HM_KINSHIP,"sibling",m,o);if(!hr_insert(g,&v,i,j))return false;
    }
    if(!hm_same(m,u)||hm_same(s,o))return true;
    const char*p=NULL;
    if(ap&&bp){
        p=chat_equal(a.predicate,"mother")?"grandmother":chat_equal(a.predicate,"father")?"grandfather":"grandparent";
    }else if((ap&&chat_equal(br->base,"grandparent"))||(bp&&chat_equal(ar->base,"grandparent"))){
        p=chat_equal(a.predicate,"mother")||chat_equal(a.predicate,"grandmother")?"great-grandmother":
          chat_equal(a.predicate,"father")||chat_equal(a.predicate,"grandfather")?"great-grandfather":"great-grandparent";
    }
    else if(chat_equal(a.predicate,"ancestor")&&chat_equal(b.predicate,"ancestor"))p="ancestor";
    if(p){HmFrame v=hr_coordinates(&a,HM_KINSHIP,p,s,o);return hr_insert(g,&v,i,j);}
    return true;
}
