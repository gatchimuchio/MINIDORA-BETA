/* SPDX-License-Identifier: Apache-2.0 */
#include "chat_u_event.h"
/* Nominal entity/attribute observations are Japanese relation coordinates,
 * not event predicates. Only attested copular, possession, or bounded
 * apposition structures can bind their value. */
typedef struct{const char *key,*labels,*values;} Attr;
static const Attr attr[]={
 {"色","color|colour","red|blue|green|black|white|brown|yellow|orange|purple|pink|gray|grey|silver|golden|violet|navy|beige|indigo|turquoise|maroon|crimson|scarlet|teal|cyan|magenta|ivory|cream|tan"},
 {"材質","material|substance","wood|wooden|metal|metallic|iron|steel|copper|brass|bronze|silver|gold|stone|marble|granite|plastic|glass|paper|cardboard|cotton|linen|wool|silk|leather|rubber|clay|ceramic|concrete|cement|brick|bamboo|fabric|polyester|aluminum|aluminium"},
 {"形状","shape","round|circular|square|rectangular|triangular|oval|oblong|spherical|cylindrical|hexagonal|octagonal|flat|curved|straight|diamond-shaped|heart-shaped|star-shaped"},
 {"寸法","size","large|small|tiny|huge|massive|minuscule|gigantic|enormous|medium|compact|miniature|big"},
 {"職業","occupation|profession|job|career","doctor|physician|surgeon|nurse|engineer|teacher|professor|lecturer|lawyer|attorney|judge|architect|carpenter|plumber|electrician|farmer|gardener|scientist|chemist|biologist|geologist|mathematician|physicist|accountant|artist|painter|writer|author|journalist|reporter|editor|soldier|pilot|sailor|policeman|officer|firefighter|cook|chef|baker|butcher|musician|actor|actress|singer|dancer|mechanic|driver|technician|manager|director|designer|tailor|miner|fisherman|librarian|pharmacist|veterinarian|dentist|researcher|therapist|programmer|developer|astronomer|economist|historian|politician|secretary|clerk|merchant|guide|receptionist|waiter|waitress|student"},
 {"国籍","nationality","american|canadian|mexican|brazilian|argentinian|argentine|chilean|peruvian|colombian|british|english|scottish|welsh|irish|french|german|spanish|portuguese|italian|belgian|dutch|swiss|austrian|danish|norwegian|swedish|finnish|icelandic|polish|czech|slovak|hungarian|romanian|greek|bulgarian|serbian|croatian|russian|ukrainian|turkish|israeli|egyptian|moroccan|tunisian|algerian|kenyan|nigerian|ghanaian|ethiopian|south-african|indian|pakistani|bangladeshi|sri-lankan|chinese|japanese|korean|vietnamese|thai|indonesian|malaysian|singaporean|filipino|australian|new-zealander"},
 {"感情","feeling|emotion|mood","happy|sad|angry|upset|excited|frightened|afraid|scared|nervous|anxious|worried|joyful|delighted|relieved|grateful|surprised|shocked|confused|disappointed|annoyed|irritated|ashamed|embarrassed|lonely|proud|bored|calm|peaceful|content|miserable|depressed|ecstatic|furious|pleased|tired|exhausted|hopeful|curious"},
 {"状態","condition|state","new|old|broken|damaged|intact|whole|empty|full|open|closed|locked|unlocked|clean|dirty|wet|dry|warm|cold|hot|soft|hard|smooth|rough|alive|dead|sick|healthy|ready|finished|incomplete|complete"},
 {"名前","name",NULL},{"年齢","age",NULL},{"高さ","height",NULL},{"長さ","length",NULL},{"幅","width",NULL},{"深さ","depth",NULL},{"重量","weight",NULL},{"味","taste","sweet|sour|bitter|salty|spicy|savory|savoury|bland"},
 {"父","father|dad|daddy",NULL},{"母","mother|mom|mum|mommy",NULL},{"兄弟","brother",NULL},{"姉妹","sister",NULL},{"息子","son",NULL},{"娘","daughter",NULL},{"配偶者夫","husband",NULL},{"配偶者妻","wife",NULL},{"配偶者","spouse",NULL},{"両親","parent|parents",NULL},{"子","child|children",NULL},{"祖父","grandfather|granddad|grandpa",NULL},{"祖母","grandmother|grandma",NULL},{"叔父","uncle",NULL},{"叔母","aunt",NULL},{"従兄弟","cousin",NULL},{"甥","nephew",NULL},{"姪","niece",NULL},{"友人","friend",NULL},{"近隣者","neighbor|neighbour",NULL},{"教員","teacher|instructor",NULL},{"指導者","mentor",NULL},{"管理者","manager|supervisor",NULL},{"代表","leader|president|chief",NULL},{"所有者","owner|possessor",NULL},{"創設者","founder",NULL},{"著者","author|writer",NULL},{"製作者","maker|creator|designer",NULL},{"雇用者","employer",NULL},{"使用者","user",NULL}
};
static const char*key_for(const char*w){for(size_t i=0;i<sizeof attr/sizeof*attr;i++)if(ue_one(w,attr[i].labels))return attr[i].key;return NULL;}
static const char*values_for(const char*key){for(size_t i=0;i<sizeof attr/sizeof*attr;i++)if(!strcmp(key,attr[i].key))return attr[i].values;return NULL;}
static bool cop(const UETokens*t,size_t j){return ue_at(t,j,"is|was|are|were|am|become|became|felt|feels|looked|looks");}
static bool direct_cop(const UETokens*t,size_t j){return ue_at(t,j,"is|was|are|were|am");}
static bool same(const char*a,const char*b){return a&&b&&!strcmp(a,b);}
static bool genitive(const UETokens*t,UESpan s,UESpan *owner,UESpan *thing){for(size_t j=s.a+1;j+1<s.z;j++)if(ue_at(t,j,"'s")){*owner=(UESpan){s.a,j};*thing=(UESpan){j+1,s.z};return ue_np(t,*owner)&&ue_np(t,*thing);}return false;}
static bool property_np(const UETokens*t,UESpan s,const char **key,UESpan *entity){UESpan a={0},b={0};if(genitive(t,s,&a,&b)&&b.z-b.a==1){const char*k=key_for(t->w[b.a].k);if(k){*key=k;*entity=a;return true;}}s=ue_trim(t,s);if(s.z>s.a+2&&ue_at(t,s.a+1,"of")){const char*k=key_for(t->w[s.a].k);if(k){*key=k;*entity=(UESpan){s.a+2,s.z};return ue_np(t,*entity);}}return false;}
static bool entity_same(const UETokens*t,UESpan a,const UETokens*u,UESpan b){if(ue_term(t,a,u,b))return true;UESpan oa={0},ta={0},ob={0},tb={0};if(genitive(t,a,&oa,&ta)&&genitive(u,b,&ob,&tb))return ue_term(t,oa,u,ob)&&ue_term(t,ta,u,tb);/* Syntax change from genitive to an explicit `of` is a coordinate view. */
 if(genitive(t,a,&oa,&ta)){for(size_t j=b.a+1;j+1<b.z;j++)if(ue_at(u,j,"of"))return ue_term(t,ta,u,(UESpan){b.a,j})&&ue_term(t,oa,u,(UESpan){j+1,b.z});}
 if(genitive(u,b,&ob,&tb)){for(size_t j=a.a+1;j+1<a.z;j++)if(ue_at(t,j,"of"))return ue_term(t,(UESpan){a.a,j},u,tb)&&ue_term(t,(UESpan){j+1,a.z},u,ob);}return false;}
typedef struct{const char *key;UESpan entity,subvalue;bool owner;UETense tense;} AttrQ;
static bool attr_query(const UETokens*t,AttrQ*q){if(t->n<3||t->bad||t->quotation||ue_unasserted(t,(UESpan){0,t->n}))return false;size_t p=0;memset(q,0,sizeof *q);
 if(ue_at(t,p,"whose")){q->owner=true;p++;for(size_t j=p+1;j<t->n;j++)if(direct_cop(t,j)){q->entity=(UESpan){p,j};q->subvalue=(UESpan){j+1,t->n};q->tense=ue_at(t,j,"was|were")?UE_PAST:UE_PRESENT;return ue_np(t,q->entity);}return false;}
 if(ue_at(t,p,"how")&&t->n>=4){if(ue_at(t,1,"old"))q->key="年齢";else if(ue_at(t,1,"tall|high"))q->key="高さ";else if(ue_at(t,1,"long"))q->key="長さ";else if(ue_at(t,1,"wide"))q->key="幅";else if(ue_at(t,1,"deep"))q->key="深さ";else if(ue_at(t,1,"heavy"))q->key="重量";if(q->key&&direct_cop(t,2)){q->tense=ue_at(t,2,"was|were")?UE_PAST:UE_PRESENT;q->entity=(UESpan){3,t->n};return ue_np(t,q->entity);}if(ue_at(t,1,"did|does")&&ue_at(t,t->n-1,"feel")){q->key="感情";q->tense=ue_at(t,1,"did")?UE_PAST:UE_PRESENT;q->entity=(UESpan){2,t->n-1};return ue_np(t,q->entity);}return false;}
 if(!ue_at(t,p,"what|which|who"))return false;
 if(t->n>=4&&(q->key=key_for(t->w[1].k))&&direct_cop(t,2)){q->tense=ue_at(t,2,"was|were")?UE_PAST:UE_PRESENT;q->entity=(UESpan){3,t->n};return ue_np(t,q->entity);}
 if(!direct_cop(t,1))return false;
 q->tense=ue_at(t,1,"was|were")?UE_PAST:UE_PRESENT;
 if(property_np(t,(UESpan){2,t->n},&q->key,&q->entity))return true;
 if(t->n>=4&&ue_at(t,t->n-1,"called|named")){q->key="名前";q->entity=(UESpan){2,t->n-1};return ue_np(t,q->entity);}
 if(t->n>=5&&ue_at(t,t->n-2,"made|composed|constructed")&&ue_at(t,t->n-1,"of|from")){q->key="材質";q->entity=(UESpan){2,t->n-2};return ue_np(t,q->entity);}
 return false;}
static bool temporal_fit(UETense a,UETense b){return a==UE_ANY||b==UE_ANY||a==b;}
static UESpan value_type(const UETokens*t,UESpan s,const char*key){const char*vals=values_for(key);UESpan value={0};if(vals){UESpan v=ue_trim(t,s);if(!ue_span(v))return value;/* Literal adjectives/nouns of a known category may carry degree or
 * nominal modifiers; preserve the observed lexical value. */for(size_t j=v.a;j<v.z;j++){const char*w=t->w[j].k;if(ue_one(w,vals)){if(ue_span(value))return (UESpan){0,0};value=(UESpan){j,j+1};continue;}if(ue_one(w,"very|quite|rather|extremely|slightly|especially|deep|light|dark|bright|pale|completely|entirely|totally"))continue;if((same(key,"職業")&&ue_one(w,values_for("国籍")))||(same(key,"国籍")&&ue_one(w,values_for("職業")))||(same(key,"職業")&&ue_one(w,"senior|junior|chief|licensed|experienced|skilled|professional|qualified|retired|practicing|medical|civil|mechanical|electrical|software|assistant|associate|research")))continue;return (UESpan){0,0};}return value;}
 if(same(key,"年齢")&&s.z>=s.a+2&&ue_at(t,s.z-1,"old")&&ue_amount(t,s)){size_t z=s.z-1;while(z>s.a+1&&ue_at(t,z-1,"year|years|month|months|day|days"))z--;return (UESpan){s.a,z};}
 if((same(key,"高さ")||same(key,"長さ")||same(key,"幅")||same(key,"深さ")||same(key,"重量"))&&ue_amount(t,s)&&s.z-s.a>=2){const char*last=t->w[s.z-1].k;bool match=(same(key,"高さ")&&ue_one(last,"tall|high"))||(same(key,"長さ")&&ue_one(last,"long"))||(same(key,"幅")&&ue_one(last,"wide"))||(same(key,"深さ")&&ue_one(last,"deep"))||(same(key,"重量")&&ue_one(last,"heavy"));if(match)return (UESpan){s.a,s.z-1};if(same(key,"重量")&&ue_one(last,"kilograms|kg|grams|g|pounds|lb|lbs|tons|tonnes"))return s;}
 return value;}
static bool bad_value(const UETokens*t,UESpan v){for(size_t j=v.a;j<v.z;j++)if(ue_at(t,j,"not|never|no|fake|pretend|imaginary|possible|potential|future|former|alleged|toy|model|imitation|or"))return true;return false;}
static bool project_cop(const UETokens*t,const UETokens*u,const AttrQ*q,size_t at,char**out){UESpan a={0,at},b={at+1,t->n};if(!ue_np(t,a)||!ue_span(b)||bad_value(t,b))return true;UETense ft=ue_at(t,at,"was|were|became|felt|looked")?UE_PAST:UE_PRESENT;if(!temporal_fit(ft,q->tense))return true;
 if(q->owner){UESpan own={0},thing={0};if(genitive(t,a,&own,&thing)&&ue_term(t,thing,u,q->entity)&&(!ue_span(q->subvalue)||ue_term(t,b,u,q->subvalue))){*out=ue_copy(t,own);return *out!=NULL;}return true;}
 const char*key=NULL;UESpan e={0};if(direct_cop(t,at)&&property_np(t,a,&key,&e)&&same(key,q->key)&&entity_same(t,e,u,q->entity)&&ue_np(t,b)){*out=ue_copy(t,b);return *out!=NULL;}
 if(direct_cop(t,at)&&property_np(t,b,&key,&e)&&same(key,q->key)&&entity_same(t,e,u,q->entity)){*out=ue_copy(t,a);return *out!=NULL;}
 if(!entity_same(t,a,u,q->entity))return true;
 if(same(q->key,"材質")&&b.z-b.a>=3&&ue_at(t,b.a,"made|composed|constructed")&&ue_at(t,b.a+1,"of|from")&&ue_np(t,(UESpan){b.a+2,b.z})){*out=ue_copy(t,(UESpan){b.a+2,b.z});return *out!=NULL;}
 if(same(q->key,"名前")&&b.z-b.a>=2&&ue_at(t,b.a,"named|called")&&ue_np(t,(UESpan){b.a+1,b.z})){*out=ue_copy(t,(UESpan){b.a+1,b.z});return *out!=NULL;}
 UESpan val=value_type(t,b,q->key);if(ue_span(val)){*out=ue_copy(t,val);return *out!=NULL;}return true;}
static bool apposition(const UETokens*t,const UETokens*u,const AttrQ*q,char**out){if(q->owner)return true;for(size_t j=1;j<t->n;j++)if(ue_gap(t,j,",")){size_t z=j+1;while(z<t->n&&!ue_gap(t,z,","))z++;if(z>=t->n)break;UESpan left={0,j},right={j,z};if(!ue_np(t,left)||!ue_np(t,right)||bad_value(t,right))break;
 const char*key=NULL;UESpan entity={0};if(property_np(t,left,&key,&entity)&&same(key,q->key)&&entity_same(t,entity,u,q->entity)){*out=ue_copy(t,right);return *out!=NULL;}if(property_np(t,right,&key,&entity)&&same(key,q->key)&&entity_same(t,entity,u,q->entity)){*out=ue_copy(t,left);return *out!=NULL;}
 if(entity_same(t,left,u,q->entity)){UESpan value=value_type(t,right,q->key);if(ue_span(value)){*out=ue_copy(t,value);return *out!=NULL;}}break;}return true;}
/* Observe an adjective modifying the precise requested NP, not every
 * adjective in a sentence. The possessive owner remains part of the key. */
static bool modifier(const UETokens*t,const UETokens*u,const AttrQ*q,char**out){if(q->owner||!ue_span(q->entity)||bad_value(t,(UESpan){0,t->n}))return true;const char*vals=values_for(q->key);if(!vals)return true;UESpan owner={0},thing={0};bool gen=genitive(u,q->entity,&owner,&thing);if(!gen)thing=ue_trim(u,q->entity);if(thing.z-thing.a!=1)return true;const char*head=u->w[thing.a].k;
 for(size_t j=1;j<t->n;j++){if(!ue_at(t,j,head)||!ue_one(t->w[j-1].k,vals)||bad_value(t,(UESpan){j-1,j+1}))continue;if(j>=2&&ue_at(t,j-2,"fake|toy|not|no|possible|former|imaginary"))continue;if(gen){if(j<3||!ue_at(t,j-2,"'s")||j-2<owner.z-owner.a)continue;UESpan o={j-2-(owner.z-owner.a),j-2};if(!ue_term(t,o,u,owner))continue;}else{/* Non-genitive common noun reference must be explicitly definite. */if(j<2||!ue_at(t,j-2,"the"))continue;}*out=ue_copy(t,(UESpan){j-1,j});return *out!=NULL;}return true;}
bool ue_attr_project(const UETokens*t,const UETokens*u,char**out){*out=NULL;AttrQ q={0};if(t->bad||t->quotation||t->question||ue_unasserted(t,(UESpan){0,t->n})||!attr_query(u,&q))return true;
 /* Direct ownership proposition is a possession relation, never derived
 * from an arbitrary genitive (e.g. a person's school is not necessarily owned). */
 if(same(q.key,"所有者")){for(size_t j=1;j+2<t->n;j++)if(ue_at(t,j,"belongs|belonged")&&ue_at(t,j+1,"to")&&ue_term(t,(UESpan){0,j},u,q.entity)&&ue_np(t,(UESpan){j+2,t->n})){*out=ue_copy(t,(UESpan){j+2,t->n});return *out!=NULL;}}
 for(size_t j=1;j<t->n;j++)if(cop(t,j)){if(!project_cop(t,u,&q,j,out)||*out)return *out!=NULL;break;}
 if(!apposition(t,u,&q,out)||*out)return *out!=NULL;
 return modifier(t,u,&q,out);}
