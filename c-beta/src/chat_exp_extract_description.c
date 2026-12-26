/* SPDX-License-Identifier: Apache-2.0 */
#include "chat_exp_extract_private.h"

/* Copular, appositive, and attributive descriptions are distinct from
 * lexical identity. A descriptor must be explicit and attached to the
 * named anchor; a reverse role query checks the full role coordinate. */
typedef enum{ED_DEFINE,ED_ASPECT,ED_COLOR,ED_SHAPE,ED_OCCUPATION,ED_NATIONALITY,ED_MATERIAL,ED_SIZE,ED_FEEL,ED_FAMOUS,ED_MEANING,ED_REVERSE} EdMode;
typedef struct{NrxTokens t;NrxSpan anchor;EdMode mode;bool past;} EdQuery;
static EdMode ed_type(const char*s){
    if(NRX_IS(s,"color","colour"))return ED_COLOR;
    if(ex_eq(s,"shape"))return ED_SHAPE;
    if(NRX_IS(s,"job","occupation","profession","role"))return ED_OCCUPATION;
    if(ex_eq(s,"nationality"))return ED_NATIONALITY;
    if(NRX_IS(s,"material","composition"))return ED_MATERIAL;
    if(ex_eq(s,"size"))return ED_SIZE;
    if(NRX_IS(s,"mood","feeling","emotion"))return ED_FEEL;
    return ED_DEFINE;
}
static bool ed_parse(const Knowledge*k,const char*q,EdQuery*r){
    NrxTokens t=nrx_tokenize(q,q+strlen(q));if(t.overflow||t.n<3||!ex_safe_coord(&t,0,t.n))return false;
    bool what=ex_eq(t.w[0].k,"what"),who=ex_eq(t.w[0].k,"who"),how=ex_eq(t.w[0].k,"how");if(!what&&!who&&!how)return false;
    r->t=t;r->mode=ED_DEFINE;
    size_t a=2,z=t.n;
    if(what&&t.n>=4&&ed_type(t.w[1].k)!=ED_DEFINE&&nrx_cop(t.w[2].k)){r->mode=ed_type(t.w[1].k);r->past=NRX_IS(t.w[2].k,"was","were");a=3;}
    else if(nrx_cop(t.w[1].k)){
        r->past=NRX_IS(t.w[1].k,"was","were");
        if(what&&ex_eq(t.w[z-1].k,"like")){r->mode=ED_ASPECT;z--;}
        else if(what&&z>4&&ex_eq(t.w[z-1].k,"for")&&NRX_IS(t.w[z-2].k,"known","famous","noted","renowned")){r->mode=ED_FAMOUS;z-=2;}
        else if(how&&ex_eq(t.w[z-1].k,"described")){r->mode=ED_ASPECT;z--;}
        else if(how)return false;
        else if(what&&z>5&&nrx_eq(&t,2,"the")&&ed_type(t.w[3].k)!=ED_DEFINE&&nrx_eq(&t,4,"of")){r->mode=ed_type(t.w[3].k);a=5;}
        else if(what&&z>=4&&ed_type(t.w[z-1].k)!=ED_DEFINE){
            const char*s=t.w[z-2].k;size_t n=strlen(s);
            if(n>2&&ex_eq(s+n-2,"'s")){r->mode=ed_type(t.w[z-1].k);z--;size_t klen=strlen(r->t.w[z-1].k);r->t.w[z-1].k[klen-2]=0;}
        }else if(who&&nrx_eq(&t,a,"the"))r->mode=ED_REVERSE;
    }else if(nrx_do(t.w[1].k)){
        r->past=ex_eq(t.w[1].k,"did");
        if(what&&z>=5&&ex_eq(t.w[z-1].k,"like")&&ex_eq(t.w[z-2].k,"look")){r->mode=ED_ASPECT;z-=2;}
        else if(how&&z>=4&&ex_eq(t.w[z-1].k,"look")){r->mode=ED_ASPECT;z--;}
        else if(how&&z>=4&&ex_eq(t.w[z-1].k,"feel")){r->mode=ED_FEEL;z--;}
        else if(what&&z>=4&&ex_eq(t.w[z-1].k,"mean")){r->mode=ED_MEANING;z--;}
        else return false;
    }else return false;
    r->anchor=(NrxSpan){a,z};
    if(!ex_noun(k,&r->t,r->anchor)||ex_pronoun(r->t.w[a].k))return false;
    /* Plain definitions cannot silently consume a lexical verb question. */
    if(r->mode==ED_DEFINE||r->mode==ED_REVERSE)for(size_t j=a;j<z;j++)if(nrx_finite(k,&r->t,j)&&!r->t.w[j].name&&j>a&&!nrx_det(r->t.w[j-1].k))return false;
    return true;
}
static bool ed_color(const char*s){return NRX_IS(s,"red","orange","yellow","green","blue","purple","violet","pink","brown","black","white","gray","grey","silver","gold","golden","beige","cream","tan","navy","turquoise","teal","maroon","crimson","scarlet","indigo","cyan","magenta","lavender","ivory","amber","ochre","charcoal","khaki","olive","burgundy","aqua");}
static bool ed_shape(const char*s){return NRX_IS(s,"round","circular","square","rectangular","triangular","oval","oblong","hexagonal","flat","spherical","cylindrical","conical","curved","straight","angular","crooked","slanted","irregular","heart-shaped","star-shaped","diamond-shaped");}
static bool ed_size(const char*s){return NRX_IS(s,"small","large","tiny","huge","enormous","massive","little","gigantic","medium","short","tall","long","wide","narrow","thick","thin","compact");}
static bool ed_feel(const char*s){return NRX_IS(s,"happy","sad","afraid","scared","frightened","angry","upset","worried","nervous","anxious","calm","relieved","excited","pleased","proud","disappointed","frustrated","surprised","confused","tired","lonely","grateful","ashamed","embarrassed","joyful","delighted","miserable","uncomfortable","comfortable","satisfied","content","hopeful","sorry","bored","curious","jealous","overwhelmed");}
static bool ed_nationality(const char*s){return NRX_IS(s,"american","british","english","scottish","welsh","irish","japanese","chinese","korean","french","german","italian","spanish","canadian","australian","indian","pakistani","mexican","brazilian","argentine","russian","polish","swedish","norwegian","finnish","danish","greek","turkish","egyptian","nigerian","kenyan","ethiopian","vietnamese","thai","filipino","peruvian","portuguese","belgian","dutch","swiss","austrian","newzealander");}
static bool ed_material(const char*s){return NRX_IS(s,"wood","wooden","metal","metallic","steel","iron","aluminum","aluminium","copper","brass","bronze","glass","plastic","paper","cardboard","stone","rock","marble","granite","ceramic","clay","concrete","cement","rubber","cotton","wool","silk","linen","leather","bamboo","gold","silver","tin","fiber","fibre","nylon","polyester","cork");}
static bool ed_occupation(const Knowledge*k,const char*s){
    if(NRX_IS(s,"doctor","teacher","engineer","mechanic","nurse","manager","director","driver","farmer","lawyer","architect","scientist","artist","writer","author","poet","musician","singer","actor","actress","chef","cook","baker","pilot","captain","soldier","officer","carpenter","plumber","electrician","policeman","firefighter","student","professor","lecturer","researcher","journalist","surgeon","dentist","accountant","clerk","cashier","designer","painter","photographer","merchant","businessman","businesswoman","librarian","technician","inspector","trainer","coach","worker","laborer","labourer","salesperson","shopkeeper","secretary","administrator","receptionist","editor","tailor","weaver","potter","smith","blacksmith","jeweler","jeweller","porter","courier","sailor","fisherman","fisher","guide","gardener","rancher","miner","builder","programmer","developer","translator","interpreter"))return true;
    LexClassResult r=LEX_UNOBSERVED;ChatBuf p={0};bool ok=k->lexicon&&lexicon_classify(k->lexicon,s,"worker",&r,&p);free(p.s);return ok&&r==LEX_CONFIRMED;
}
static bool ed_word(const Knowledge*k,EdMode m,const char*s){
    switch(m){case ED_COLOR:return ed_color(s);case ED_SHAPE:return ed_shape(s);case ED_SIZE:return ed_size(s);case ED_FEEL:return ed_feel(s);case ED_NATIONALITY:return ed_nationality(s);case ED_MATERIAL:return ed_material(s);case ED_OCCUPATION:return ed_occupation(k,s);default:return false;}
}
static bool ed_degree(const char*s){return NRX_IS(s,"very","quite","rather","extremely","really","slightly","somewhat","fairly","remarkably","particularly","deeply","light","dark","pale","bright");}
static NrxSpan ed_value(const Knowledge*k,const EdQuery*q,const NrxTokens*t,NrxSpan x){
    if(!ex_span(x))return (NrxSpan){0};
    x=nrx_strip(t,x);
    if(!ex_span(x)||ex_pronoun(t->w[x.a].k))return (NrxSpan){0};
    if(q->mode==ED_DEFINE||q->mode==ED_ASPECT||q->mode==ED_FAMOUS||q->mode==ED_MEANING||q->mode==ED_REVERSE){
        if(q->mode==ED_DEFINE&&x.z-x.a>16)return (NrxSpan){0};
        if(q->mode==ED_ASPECT&&x.z-x.a>24)return (NrxSpan){0};
        return x;
    }
    if(q->mode==ED_OCCUPATION){
        if(ed_word(k,q->mode,t->w[x.z-1].k))return x;
        return (NrxSpan){0};
    }
    NrxSpan value={0};
    for(size_t j=x.a;j<x.z;j++)if(ed_word(k,q->mode,t->w[j].k)){
        size_t a=j;if(j>x.a&&ed_degree(t->w[j-1].k))a=j-1;
        if(!ex_span(value))value=(NrxSpan){a,j+1};
        else if(j==value.z+1&&nrx_eq(t,value.z,"and"))value.z=j+1;
        else return (NrxSpan){0};
    }
    return value;
}
static size_t ed_end(const Knowledge*k,const NrxTokens*t,size_t a,size_t z,EdMode mode){
    size_t e=a;
    for(;e<z;e++){
        const char*s=t->w[e].k;
        if(e>a&&(nrx_gap(t,e,",;:()[]")||NRX_IS(s,"because","unless","although","while","whereas","but","yet","which","who","when")))break;
        if(ex_eq(s,"and")&&e+1<z&&(t->w[e+1].name||nrx_aux(t->w[e+1].k)||nrx_finite(k,t,e+1))&&!(mode==ED_COLOR&&ed_color(t->w[e+1].k)))break;
        if(mode==ED_DEFINE&&e>a&&nrx_finite(k,t,e)&&!t->w[e].name&&!nrx_det(t->w[e-1].k))break;
    }
    return e;
}
static bool ed_anchor(const NrxTokens*t,NrxSpan x,const EdQuery*q){return ex_np_equal(t,x,&q->t,q->anchor);}
/* Attribute belongs to the noun-phrase head, not to a noun used as a
 * compound modifier ("red bicycle cover" describes the cover). Any
 * following nominal continuation makes the earlier head unproven. */
static bool ed_head_end(const Knowledge*k,const NrxTokens*t,size_t j){
    if(j+1>=t->n||nrx_gap(t,j+1,",;:()[]!?")||ex_join(t->w[j+1].k)||nrx_prep(t->w[j+1].k)||nrx_aux(t->w[j+1].k)||ex_modal(t->w[j+1].k))return true;
    const char*s=t->w[j+1].k;
    if(ex_adverb(s))return true;
    if(!nrx_finite(k,t,j+1))return false;
    LexSenses noun={0};
    if(k->lexicon&&lexicon_nominal_senses(k->lexicon,s,LEX_EN,&noun)&&(noun.n||noun.limited))return false;
    return true;
}
static void ed_submit(const Knowledge*k,const EdQuery*q,const NrxTokens*t,NrxSpan x,ExText proof,NrxPick*p){
    NrxSpan v=ed_value(k,q,t,x);if(ex_span(v))ex_add_span(p,t,v,proof,false);
}
bool reading_exp_extract_description(const Knowledge*k,const char*body,const ReadIndex*i,const char*question,Evidence*out,bool*polar){
    (void)i;if(!k||!body||!question||out->n)return true;*polar=false;
    EdQuery q={0};if(!ed_parse(k,question,&q))return true;
    ExScan scan={body,body+strlen(body),false,false};ExText x;NrxPick p={0};
    while(!p.conflict&&!p.failed&&ex_next(&scan,&x)){
        NrxTokens t=nrx_tokenize(x.a,x.z);if(t.overflow||t.n<2||!ex_safe_coord(&t,0,t.n))continue;
        for(size_t j=1;j<t.n;j++){
            const char*s=t.w[j].k;bool cop=nrx_cop(s),appear=NRX_IS(s,"looks","looked","look","appears","appeared","felt","feels","feel","resembles","resembled","mean","means","meant","works","worked");
            if(!cop&&!appear)continue;
            size_t l=j-1;while(l&&!ex_prev_boundary(&t,l,j))l--;
            NrxSpan actor={l,j};if(!ex_noun(k,&t,actor)||!ex_safe_coord(&t,l,t.n))continue;
            bool past=NRX_IS(s,"was","were","looked","appeared","felt","meant","worked","resembled");
            if(past!=q.past)continue;
            size_t a=j+1;
            if(q.mode==ED_FAMOUS){if(!cop||a+2>=t.n||!NRX_IS(t.w[a].k,"known","famous","noted","renowned")||!nrx_eq(&t,a+1,"for"))continue;a+=2;}
            else if(q.mode==ED_MEANING){if(!NRX_IS(s,"mean","means","meant")&&!(cop&&a+1<t.n&&nrx_eq(&t,a,"defined")&&nrx_eq(&t,a+1,"as")))continue;if(cop)a+=2;}
            else if(q.mode==ED_ASPECT){if(!cop&&!NRX_IS(s,"looks","looked","look","resembles","resembled","appears","appeared"))continue;if(a<t.n&&nrx_eq(&t,a,"like"))a++;else if(cop&&a+1<t.n&&nrx_eq(&t,a,"described")&&nrx_eq(&t,a+1,"as"))a+=2;}
            else if(q.mode==ED_FEEL){if(!cop&&!NRX_IS(s,"felt","feels","feel"))continue;}
            else if(q.mode==ED_OCCUPATION){if(!cop){if(!NRX_IS(s,"works","worked")||a>=t.n||!nrx_eq(&t,a,"as"))continue;a++;}}
            else if(q.mode==ED_MATERIAL){if(!cop)continue;if(a+1<t.n&&NRX_IS(t.w[a].k,"made","built")&&NRX_IS(t.w[a+1].k,"of","from"))a+=2;}
            else if(!cop)continue;
            if(a>=t.n)continue;
            NrxSpan value={a,ed_end(k,&t,a,t.n,q.mode)};
            if(!ex_span(value))continue;
            /* Plain 'what is X' does not extract a verbal predicate,
               a place alone, or a grammatical participant role. */
            if(q.mode==ED_DEFINE&&(lexical_verb_known(k,t.w[a].k,LX_ING|LX_PART)||nrx_prep(t.w[a].k)||ex_modal(t.w[a].k)))continue;
            if(q.mode==ED_REVERSE){
                if(ed_anchor(&t,value,&q)&&ex_proper(&t,actor))ed_submit(k,&q,&t,actor,x,&p);
            }else if(ed_anchor(&t,actor,&q))ed_submit(k,&q,&t,value,x,&p);
        }
        /* Explicit appositive separated by commas, including role-before-name.
           A single comma with no closing boundary cannot establish identity. */
        for(size_t j=1;j+1<t.n;j++)if(nrx_gap(&t,j,",")){
            size_t z=j+1;while(z<t.n&&!nrx_gap(&t,z,","))z++;
            if(z==t.n||!ex_noun(k,&t,(NrxSpan){0,j})||!ex_noun(k,&t,(NrxSpan){j,z}))continue;
            NrxSpan a={0,j},b={j,z};
            if(q.mode==ED_REVERSE){if(ed_anchor(&t,b,&q)&&ex_proper(&t,a))ed_submit(k,&q,&t,a,x,&p);else if(ed_anchor(&t,a,&q)&&ex_proper(&t,b))ed_submit(k,&q,&t,b,x,&p);}
            else if(q.mode!=ED_FAMOUS&&q.mode!=ED_MEANING){if(ed_anchor(&t,a,&q))ed_submit(k,&q,&t,b,x,&p);else if(ed_anchor(&t,b,&q))ed_submit(k,&q,&t,a,x,&p);}
            break;
        }
        /* Attributive noun phrase, e.g. "a red coat". Exact anchor head and
           one literal typed modifier; a second conflicting mention closes
           neither candidate. */
        if(q.mode==ED_COLOR||q.mode==ED_SHAPE||q.mode==ED_SIZE||q.mode==ED_MATERIAL){
            NrxSpan anchor=nrx_strip(&q.t,q.anchor);if(anchor.z-anchor.a!=1)continue;
            for(size_t j=1;j<t.n;j++)if(lexical_noun_equal(t.w[j].k,q.t.w[anchor.a].k)||ex_eq(t.w[j].k,q.t.w[anchor.a].k)){
                size_t end=j;
                /* Skip intervening compound noun/adjective modifiers but
                   never cross a finite predicate or phrase boundary. */
                while(end&&j-end<5&&!ed_word(k,q.mode,t.w[end-1].k)){
                    size_t b=end-1;const char*s=t.w[b].k;LexSenses noun={0},adj={0};
                    if(nrx_det(s)||nrx_prep(s)||ex_join(s)||nrx_aux(s)||ex_adverb(s)||ex_modal(s)||nrx_gap(&t,end,",;:()[]")||nrx_finite(k,&t,b))break;
                    if(!k->lexicon||!((lexicon_nominal_senses(k->lexicon,s,LEX_EN,&noun)&&noun.n&&!noun.limited)||(lexicon_senses(k->lexicon,s,LEX_EN,LEX_ADJ,&adj)&&adj.n&&!adj.limited)))break;
                    end--;
                }
                size_t a=end;while(a&&ed_word(k,q.mode,t.w[a-1].k))a--;
                if(a<end&&a&&ed_degree(t.w[a-1].k))a--;
                if(a<end&&!nrx_gap(&t,j,",;:()[]")&&ed_head_end(k,&t,j))ed_submit(k,&q,&t,(NrxSpan){a,end},x,&p);
            }
        }
    }
    return nrx_finish(&p,out,"reading-extended-description-v1");
}
