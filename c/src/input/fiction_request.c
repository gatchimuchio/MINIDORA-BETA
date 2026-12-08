#include "surface.h"

#include <string.h>

typedef struct { const char *s; size_t n; } Part;
typedef struct { const char *form, *value; } Term;

static unsigned lower_ascii(unsigned char c) { return c>='A' && c<='Z' ? c+32u : c; }
static bool begins(Part p,const char *word) {
    size_t n=strlen(word);
    if (p.n<n) return false;
    for (size_t i=0;i<n;++i)
        if (lower_ascii((unsigned char)p.s[i])!=lower_ascii((unsigned char)word[i])) return false;
    return true;
}
static bool take(Part *p,const char *word) {
    if (!begins(*p,word)) return false;
    size_t n=strlen(word); p->s+=n; p->n-=n; return true;
}
static bool ends(Part *p,const char *word) {
    size_t n=strlen(word);
    if (p->n<n || !begins((Part){p->s+p->n-n,n},word)) return false;
    p->n-=n; return true;
}
static Part trimmed(Part p) {
    while (take(&p," ") || take(&p,"　") || take(&p,"\t")) {}
    while (ends(&p," ") || ends(&p,"　") || ends(&p,"\t")) {}
    return p;
}
static const char *term(Part *p,const Term *list,size_t count) {
    for (size_t i=0;i<count;++i) if (take(p,list[i].form)) return list[i].value;
    return NULL;
}
#define TERMS(a) (a), (sizeof(a)/sizeof(*(a)))
static const Term genre[]={{"短編小説","short"},{"fairy tale","tale"},{"物語","story"},{"お話","story"},
    {"童話","tale"},{"小説","short"},{"短編","short"},{"story","story"},{"fiction","short"}};
static const Term tone[]={{"心温まる","warm"},{"心あたたまる","warm"},{"温かい","warm"},{"暖かい","warm"},
    {"不思議な","mystery"},{"神秘的な","mystery"},{"楽しい","playful"},{"ユーモラスな","playful"},
    {"mysterious","mystery"},{"warm","warm"},{"playful","playful"},{"neutral","neutral"}};
static const Term audience[]={{"幼児","young"},{"未就学児","young"},{"小学生","child"},{"子ども","child"},
    {"大人","adult"},{"一般","general"},{"young children","young"},{"children","child"},{"adults","adult"},{"general","general"}};
static const Term voice[]={{"です・ます調","polite"},{"ですます調","polite"},{"丁寧な文体","polite"},
    {"敬体","polite"},{"常体","plain"},{"formal","polite"},{"plain","plain"}};

static bool assign(const char **slot,const char *value) {
    if (*slot && strcmp(*slot,value)) return false;
    *slot=value; return true;
}
static bool named(Part p,const char *base,MdSurfaceSpan *slot) {
    p=trimmed(p);
    if (take(&p,"「")) { if (!ends(&p,"」")) return false; }
    else if (take(&p,"『")) { if (!ends(&p,"』")) return false; }
    else if (take(&p,"\"")) { if (!ends(&p,"\"")) return false; }
    p=trimmed(p);
    if (!p.n || p.n>192u) return false;
    for (size_t i=0;i<p.n;++i) {
        unsigned char c=(unsigned char)p.s[i];
        if (c<32u || c==127u || c=='?' || c=='!' || c==';') return false;
    }
    if (slot->end)
        return p.n==slot->end-slot->begin && !memcmp(p.s,base+slot->begin,p.n);
    *slot=(MdSurfaceSpan){(size_t)(p.s-base),(size_t)(p.s-base)+p.n}; return true;
}
static bool assign_term(Part p,const Term *list,size_t n,const char **slot) {
    p=trimmed(p);
    const char *value=term(&p,list,n);
    p=trimmed(p);
    return value && !p.n && assign(slot,value);
}
static size_t count_word(Part *p) {
    static const char *const jp[]={"一","二","三","四","五","六","七","八"};
    static const char *const full[]={"１","２","３","４","５","６","７","８"};
    static const char *const en[]={"one","two","three","four","five","six","seven","eight"};
    for (size_t i=0;i<8u;++i) {
        char digit[2]={(char)('1'+i),0};
        if (take(p,digit) || take(p,jp[i]) || take(p,full[i]) || take(p,en[i])) return i+1u;
    }
    return 0;
}
static bool count_clause(Part *p,MdSurface *s) {
    Part tail=*p;
    size_t count=count_word(&tail);
    tail=trimmed(tail);
    if (!count || !(take(&tail,"文") || take(&tail,"sentences") || take(&tail,"sentence"))) return false;
    if (s->fiction.sentences && s->fiction.sentences!=count) return false;
    s->fiction.sentences=count;
    *p=trimmed(tail); return true;
}
static size_t delimiter(Part p) {
    if (begins(p,"。") || begins(p,"！") || begins(p,"？") || begins(p,"；")) return 3u;
    return p.n && strchr(".;!?\n",p.s[0]) ? 1u : 0u;
}
static Part clause(Part *text) {
    Part next=*text;
    size_t i=0,sep=0;
    while (i<next.n && !(sep=delimiter((Part){next.s+i,next.n-i}))) ++i;
    text->s+=i+sep; text->n-=i+sep; return trimmed((Part){next.s,i});
}
static bool hiragana(Part p) {
    if (p.n<3u) return false;
    const unsigned char *b=(const unsigned char *)p.s;
    return b[0]==0xe3u && ((b[1]==0x81u && b[2]>=0x81u) || (b[1]==0x82u && b[2]<=0x9fu));
}
static bool elements(Part p,const char *base,MdSurface *s) {
    size_t start=0;
    const char *close=NULL;
    for (size_t i=0;i<=p.n;) {
        Part rest={p.s+i,p.n-i};
        if (close) {
            if (i==p.n) return false;
            if (begins(rest,close)) { i+=strlen(close); close=NULL; }
            else ++i;
            continue;
        }
        if (begins(rest,"「") || begins(rest,"『") || begins(rest,"\"")) {
            close=begins(rest,"「") ? "」" : begins(rest,"『") ? "』" : "\"";
            i+=strlen(close); continue;
        }
        bool particle=begins(rest,"と") && !(i>=3u && hiragana((Part){p.s+i-3u,3u}) &&
                                             hiragana((Part){rest.s+3u,rest.n-3u}));
        size_t step=i==p.n ? 0 : begins(rest," and ") ? 5u : particle || begins(rest,"、") ? 3u :
                    begins(rest,",") ? 1u : 0;
        if (!step && i<p.n) { ++i; continue; }
        MdSurfaceSpan v={0};
        if (!named((Part){p.s+start,i-start},base,&v) || s->fiction.prop_count==3u) return false;
        for (size_t k=0;k<s->fiction.prop_count;++k) {
            MdSurfaceSpan prev=s->fiction.props[k];
            if (v.end-v.begin==prev.end-prev.begin && !memcmp(base+prev.begin,base+v.begin,v.end-v.begin)) return false;
        }
        s->fiction.props[s->fiction.prop_count++]=v;
        if (!step) break;
        i+=step; start=i;
    }
    return true;
}
static bool frame_modifier(Part *p,const char *base,MdSurface *s) {
    static const struct { const char *marker; bool hero; } roles[]={
        {"が主人公の",true},{"を主人公にした",true},{"を主人公として",true},
        {"を舞台にした",false},{"を舞台として",false}
    };
    for (size_t i=1;i<p->n;++i) {
        Part rest={p->s+i,p->n-i};
        for (size_t j=0;j<sizeof roles/sizeof *roles;++j) {
            Part tail=rest;
            if (!take(&tail,roles[j].marker)) continue;
            if (!named((Part){p->s,i},base,roles[j].hero ? &s->fiction.protagonist : &s->fiction.setting))
                s->fiction.issue="conflict";
            *p=trimmed(tail); return true;
        }
    }
    return false;
}
static bool setting_clause(Part p,const char *base,MdSurface *s) {
    (void)ends(&p,"です");
    p=trimmed(p);
    if (take(&p,"主人公は") || take(&p,"protagonist:") || take(&p,"character:") ||
        ends(&p,"を主人公にして") || ends(&p,"が主人公")) return named(p,base,&s->fiction.protagonist);
    if (take(&p,"舞台は") || take(&p,"setting:") || ends(&p,"を舞台にして") || ends(&p,"を舞台に"))
        return named(p,base,&s->fiction.setting);
    if (take(&p,"小道具は") || take(&p,"道具は") || take(&p,"props:") || ends(&p,"を登場させて"))
        return elements(p,base,s);
    if (take(&p,"対象読者は") || take(&p,"読者は") || take(&p,"audience:"))
        return assign_term(p,TERMS(audience),&s->fiction.audience);
    if (take(&p,"文体は") || take(&p,"文体:") || take(&p,"style:")) return assign_term(p,TERMS(voice),&s->fiction.voice);
    if (take(&p,"調子は") || take(&p,"tone:")) return assign_term(p,TERMS(tone),&s->fiction.tone);
    (void)(take(&p,"文数は") || take(&p,"本文は") || take(&p,"length:"));
    p=trimmed(p);
    return count_clause(&p,s) && !p.n;
}

/* A writing verb takes a genre, with independent constraints on the resulting
   brief. Only definite requests enter this path, including invalid briefs
   which must retain their unresolved constraints. */
bool md_surface_fiction(const char *text,size_t bytes,MdSurfaceDocument *out) {
    Part rest={text,bytes}, head=clause(&rest);
    MdSurface s={.kind=MD_SURFACE_FICTION,.span={0,bytes}};
    Part edit=head;
    bool previous=take(&edit,"その物語を") || take(&edit,"前の物語を") ||
                  take(&edit,"rewrite the story in ") || take(&edit,"make that story ");
    if (previous) {
        edit=trimmed(edit);
        if (ends(&edit,"にしてください") || ends(&edit,"にして")) edit=trimmed(edit);
        s.conversational_followup=true;
        if (!count_clause(&edit,&s) || edit.n || trimmed(rest).n) s.fiction.issue="constraint";
        *out=(MdSurfaceDocument){0};
        out->count=1; out->clauses[0]=s;
        return true;
    }
    bool english=take(&head,"write ") || take(&head,"create ") || take(&head,"compose ");
    if (!english && !(ends(&head,"書いてください") || ends(&head,"作ってください") ||
                      ends(&head,"創作してください") || ends(&head,"書いて") || ends(&head,"作って") ||
                      ends(&head,"創作して"))) return false;
    head=trimmed(head); (void)ends(&head,"を");
    if (english) (void)(take(&head,"a ") || take(&head,"an "));
    /* Consume modifiers before the head noun. All must bind to defined roles. */
    while (head.n) {
        head=trimmed(head);
        if (take(&head,"短い") || take(&head,"short ")) continue;
        const char *value=term(&head,TERMS(tone));
        if (value) { if (!assign(&s.fiction.tone,value)) s.fiction.issue="conflict"; continue; }
        value=term(&head,TERMS(audience));
        if (value) {
            if (!(take(&head,"向けの") || take(&head,"向けに")) || !assign(&s.fiction.audience,value)) return false;
            continue;
        }
        if (count_clause(&head,&s)) { (void)(take(&head,"の") || take(&head,"で")); continue; }
        value=term(&head,TERMS(voice));
        if (value) {
            if (!(take(&head,"で") || take(&head,"の")) || !assign(&s.fiction.voice,value)) return false;
            continue;
        }
        s.fiction.genre=term(&head,TERMS(genre));
        if (s.fiction.genre || !frame_modifier(&head,text,&s)) break;
    }
    if (!s.fiction.genre) return false;
    if (head.n) {
        (void)take(&head,"を"); head=trimmed(head);
        (void)count_clause(&head,&s);
        (void)take(&head,"で");
        if (head.n) s.fiction.issue="constraint";
    }
    while (rest.n) {
        Part item=clause(&rest);
        if (item.n && !setting_clause(item,text,&s)) s.fiction.issue="constraint";
    }
    if (!s.fiction.tone) s.fiction.tone="neutral";
    if (!s.fiction.audience) s.fiction.audience="general";
    if (!s.fiction.voice) s.fiction.voice="plain";
    if (!s.fiction.sentences) s.fiction.sentences=4u;
    *out=(MdSurfaceDocument){0};
    out->count=1; out->clauses[0]=s;
    return true;
}
