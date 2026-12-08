#include "fiction.h"

#include <string.h>

enum { ARRIVE, SCENE, PROBLEM, CLUE, ACT, ANSWER, RESOLVE, REMEMBER };
enum { FIND_PATH, FIND_OWNER };
static const char *const events[]={"arrival","scene","problem","clue","action","response","resolution","reflection"};
const char *md_fiction_event(unsigned event) { return event<8 ? events[event] : NULL; }
const char *md_fiction_plot(unsigned plot) { return plot==FIND_PATH ? "mark-path" : "find-owner"; }

static bool listed(const char *word,const char *const *list,size_t count) {
    for (size_t i=0;i<count;++i) if (word && !strcmp(word,list[i])) return true;
    return false;
}
#define MEMBER(w,table) listed((w),(table),sizeof(table)/sizeof(*(table)))
bool md_fiction_plan(const MdFictionBrief *brief,MdFictionPlan *plan) {
    static const char *const genres[]={"short","tale","story"}, *const tones[]={"warm","mystery","playful","neutral"};
    static const char *const audience[]={"general","young","child","adult"}, *const voice[]={"plain","polite"};
    if (!brief || !plan || brief->sentences<1u || brief->sentences>8u || brief->prop_count>3u ||
        !MEMBER(brief->genre,genres) || !MEMBER(brief->tone,tones) || !MEMBER(brief->audience,audience) ||
        !MEMBER(brief->voice,voice)) return false;
    uint64_t seed=MD_CHECKSUM64_INITIAL;
    const char *const slots[]={brief->hero,brief->place,brief->genre,brief->tone,
                              brief->props[0],brief->props[1],brief->props[2]};
    for (size_t i=0;i<sizeof slots/sizeof *slots;++i)
        seed=md_checksum64_update(seed,slots[i],strlen(slots[i])+1u);
    unsigned plot=!strcmp(brief->tone,"warm") ? FIND_OWNER :
                  !strcmp(brief->tone,"mystery") ? FIND_PATH : (unsigned)(seed%2u);
    *plan=(MdFictionPlan){.brief=*brief,.plot=plot};
    /* Place and difficulty precede intervention. Extra room adds observations
       and consequences without replacing the events needed for resolution. */
    static const unsigned threshold[]={1,7,1,5,1,6,1,8};
    for (unsigned i=0;i<8u;++i)
        if (brief->sentences>=threshold[i]) plan->events[plan->event_count++]=i;
    return true;
}

static void props(MdWriter *w,const MdFictionBrief *brief,bool en) {
    if (!brief->prop_count) { md_write(w,en ? "a red ribbon" : "赤いリボン"); return; }
    for (size_t i=0;i<brief->prop_count;++i) {
        if (i) md_write(w,en ? (i+1u==brief->prop_count ? " and " : ", ") : "と");
        md_write(w,brief->props[i]);
    }
}

static void japanese_event(MdWriter *w,const MdFictionPlan *p,unsigned event,bool joined) {
    const MdFictionBrief *b=&p->brief;
    bool gentle=!strcmp(b->audience,"young") || !strcmp(b->audience,"child");
    bool owner=p->plot==FIND_OWNER;
    const char *stem="",*link="",*plain="",*polite="";
    switch(event) {
    case ARRIVE:
        if (!strcmp(b->genre,"tale") || gentle) md_write(w,"ある朝、");
        md_write(w,b->hero[0]?b->hero:"ハル"); md_write(w,"は");
        md_write(w,b->place[0]?b->place:"川沿いの広場");
        stem="に着"; link="き"; plain="いた"; polite="きました"; break;
    case SCENE:
        stem=!strcmp(b->tone,"mystery") ? "足音が止まると辺りが静まり返" :
             !strcmp(b->tone,"playful") ? "風に吹かれた葉っぱがくるくる回" : "木の影がゆっくり揺れ";
        if (!strcmp(b->tone,"mystery") || !strcmp(b->tone,"playful")) { link="り"; plain="った"; polite="りました"; }
        else { link="て"; plain="た"; polite="ました"; }
        break;
    case PROBLEM:
        if (owner) { stem="ひとりの子が落とし物を探して困ってい"; link="て"; plain="た"; polite="ました"; }
        else { stem=gentle ? "霧で帰り道が見えなくな" : "霧が道の分かれ目を隠してしま"; 
            link=gentle ? "り" : "い"; plain="った"; polite=gentle ? "りました" : "いました"; }
        break;
    case CLUE:
        stem=owner ? "子どもの目が足元の包みに止ま" : "霧の切れ間に白い石がひとつ見え";
        link=owner?"り":"て"; plain=owner?"った":"た"; polite=owner?"りました":"ました"; break;
    case ACT:
        if (gentle && !strcmp(b->tone,"playful")) md_write(w,"宝さがしみたいに、");
        md_write(w,b->hero[0]?b->hero:"ハル"); md_write(w,"は"); props(w,b,false);
        if (owner) { stem="を拾って高く掲げ"; link="て"; plain="た"; polite="ました"; }
        else { stem="を道しるべに置"; link="き"; plain="いた"; polite="きました"; }
        break;
    case ANSWER:
        stem=owner ? "子どもが手を振って駆け寄" : "霧の向こうから足音が近づ";
        link=owner?"り":"き";plain=owner?"った":"いた";polite=owner?"りました":"きました";break;
    case RESOLVE:
        stem=owner ? "落とし物はその子の手に戻" :
             gentle ? "あとから来た子たちも無事に家に帰" : "後を歩く人たちも道に迷わず帰";
        link="り";plain="った";polite="りました";break;
    case REMEMBER:
        stem=!strcmp(b->audience,"adult") ? "振り返ると、来たときと同じ場所が少しだけ違って見え" :
                                            "帰り道で思い出して笑";
        if (!strcmp(b->audience,"adult")) { link="て";plain="た";polite="ました"; }
        else { link="い";plain="った";polite="いました"; }
        break;
    }
    md_write(w,stem); md_write(w,joined?link:!strcmp(b->voice,"polite")?polite:plain);
    md_write(w,joined?"、":"。");
}
static void english_event(MdWriter *w,const MdFictionPlan *p,unsigned event,bool first) {
    const MdFictionBrief *b=&p->brief;
    bool owner=p->plot==FIND_OWNER;
    const char *hero=b->hero[0]?b->hero:"Haru",*place=b->place[0]?b->place:"the square by the river";
    size_t start=w->len;
    switch(event) {
    case ARRIVE:
        if (!strcmp(b->genre,"tale") || !strcmp(b->audience,"young")) md_write(w,"one morning, ");
        md_write(w,hero); md_write(w," arrived at "); md_write(w,place); break;
    case SCENE: md_write(w,!strcmp(b->tone,"mystery") ? "even the footsteps fell silent" :
        !strcmp(b->tone,"playful") ? "fallen leaves spun like little tops" : "shadows swayed under the trees");break;
    case PROBLEM: md_write(w,owner?"a child was searching for something they had lost":"fog hid the fork in the path");break;
    case CLUE: md_write(w,owner?"the child glanced at a bundle on the ground":"one white stone showed through the mist");break;
    case ACT: md_write(w,hero); md_write(w,owner?" picked up ":" marked the turning with "); props(w,b,true);
        if (owner) md_write(w," and held the find up for the child");
        break;
    case ANSWER: md_write(w,owner?"the child waved and ran over":"footsteps drew closer through the fog");break;
    case RESOLVE: md_write(w,owner?"the child had their treasure back":"the walkers found their way home");break;
    case REMEMBER: md_write(w,!strcmp(b->audience,"adult")?"on the way back the familiar place looked different":
        "the memory brought a smile on the way home");break;
    }
    bool literal_first=event==ACT || (event==ARRIVE && strcmp(b->genre,"tale") && strcmp(b->audience,"young"));
    if (first && !literal_first && w->ok && w->len>start && w->buf[start]>='a' && w->buf[start]<='z')
        w->buf[start]=(char)(w->buf[start]-'a'+'A');
}
bool md_fiction_render(const MdFictionPlan *p,bool english,char out[MD_FICTION_TEXT]) {
    MdWriter w={out,0,MD_FICTION_TEXT,true};
    md_write(&w,english?"[Fiction]\n":"【創作】\n");
    size_t merge=p->event_count-p->brief.sentences;
    for (size_t i=0;i<p->event_count;++i) {
        if (!english) japanese_event(&w,p,p->events[i],i<merge);
        else {
            bool first=!i || i>merge;
            if (i) md_write(&w,first?" ":i==merge?" and ":", ");
            english_event(&w,p,p->events[i],first);
            if (i>=merge) md_write(&w,".");
        }
    }
    return w.ok;
}
