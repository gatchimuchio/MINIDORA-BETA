#ifndef MD_SCIENCE_FIELD_FORMULAS_H
#define MD_SCIENCE_FIELD_FORMULAS_H

static bool sphere_exterior_formula(Model *model,int data,MdWriter *writer)
{
    if (!model_shape(model,data,MD_JSON_OBJECT,3u) ||
        !model_domain(model,true_member(model->input,data,"球面等電位境界") &&
                      true_member(model->input,data,"外来電荷と印加電場なし"))) return false;
    md_write(model->proof,"{\"出所\":\"https://openstax.org/books/university-physics-volume-2/pages/"
                          "7-5-equipotential-surfaces-and-conductors\",\"箇所\":\"7.5 Conductors\"}");
    md_write(writer,",\"記号の意味\":\"q は空洞の電荷と導体の電荷を合わせた総電荷、L は球の中心から観測点までの距離、"
                    "k=1/(4π eps0) は真空のクーロン定数。E は外向き半径方向の符号付き成分。\"," 
                    "\"式比較\":{\"記号\":[\"q\",\"pi\",\"eps0\",\"L\"],\"正値\":[\"pi\",\"eps0\",\"L\"],"
                    "\"略記\":{\"k\":\"1/(4*pi*eps0)\"},"
                    "\"成分\":[{\"変数\":\"E\",\"式\":\"q/(4*pi*eps0*L^2)\"}]}");
    return writer->ok && model->proof->ok;
}

static bool rhombohedral_spacing(Model *model,int data,MdWriter *writer)
{
    const MdJson *json=model->input;
    int indices=md_json_get(json,data,"ミラー指数");
    Scalar edge;
    double angle;
    if (!model_shape(model,indices,MD_JSON_ARRAY,3u) ||
        !read_length_metres(model,md_json_get(json,data,"稜長"),&edge) ||
        !read_angle_radians(model,md_json_get(json,data,"共通角"),&angle)) return false;
    if (!model_domain(model,scalar_positive(&edge) && angle>0.0 && angle<2.0*acos(-1.0)/3.0))
        return false;
    double length;
    if (!scalar_to_double(&edge,&length) || length<=0.0)
        return model_stop(model,"SCIENCE_RESOURCE_LIMIT");

    double index[3];
    size_t at=0;
    for (int item=json->nodes[indices].child;item>=0;item=json->nodes[item].next,++at) {
        Scalar value;
        long integer;
        if (!model_number(model,item,&value) || !model_domain(model,bounded_integer(&value,&integer)))
            return false;
        index[at]=(double)integer;
    }
    double h=index[0],k=index[1],l=index[2];
    if (!model_domain(model,h!=0.0 || k!=0.0 || l!=0.0)) return false;
    /* Project onto (1,1,1) and its orthogonal complement in the inverse metric. */
    double half_sine=sin(angle/2.0);
    double transverse=2.0*half_sine*half_sine, axial=1.0+2.0*cos(angle);
    double sum=h+k+l, hk=h-k, kl=k-l, lh=l-h;
    if (transverse<=0.0 || axial<=0.0) return model_stop(model,"SCIENCE_RESOURCE_LIMIT");
    double reciprocal=(sum*sum/axial+(hk*hk+kl*kl+lh*lh)/transverse)/3.0;
    double spacing=length/sqrt(reciprocal);
    Scalar result;
    if (spacing<=0.0 || !scalar_from_double(spacing,&result))
        return model_stop(model,"SCIENCE_RESOURCE_LIMIT");
    md_write(writer,",\"面間隔\":");
    write_quantity(writer,&result,"unit.metre");
    write_approximation(model,writer);
    return writer->ok && model->proof->ok;
}

static bool rhombohedral_metric_formula(Model *model,int data,MdWriter *writer)
{
    if (!node_kind(model->input,data,MD_JSON_OBJECT)) return model_stop(model,"SCIENCE_INPUT_INVALID");
    size_t fields=size_of(model->input,data);
    if (!model_shape(model,data,MD_JSON_OBJECT,fields==5u ? 5u : 2u) ||
        !model_domain(model,true_member(model->input,data,"原始菱面体格子"))) return false;
    md_write(writer,",\"記号の意味\":\"a>0 は稜長、t=cos α、−1/2<t<1、h,k,l は同時にゼロでないミラー指数。\","
                    "\"導出\":\"G=a²[(1−t)I+tJ]（Jは全成分1）。1/d²=(h,k,l)G⁻¹(h,k,l)ᵀ。\"");
    if (fields==5u && !rhombohedral_spacing(model,data,writer)) return false;
    if (model->conversion_count) md_write(model->proof,",");
    md_write(model->proof,"{\"出所\":\"https://onlinelibrary.wiley.com/iucr/itc/Cb/ch1o2v0001/sec1o2o5/\","
                          "\"箇所\":\"Direct and reciprocal rhombohedral-axis formulas\"}");
    if (fields==2u) md_write(writer,",\"式比較\":{\"角度\":\"alpha\",\"記号\":[\"a\",\"t\",\"h\",\"k\",\"l\"],\"正値\":[\"a\"],"
                    "\"正値式\":[\"1-t\",\"1+2*t\",\"1+t\",\"1-t^2\",\"1+t-2*t^2\","
                    "\"1-3*t^2+2*t^3\",\"(1+t)*(h^2+k^2+l^2)-2*t*(h*k+h*l+k*l)\","
                    "\"(1-t^2)*(h^2+k^2+l^2)+2*(t^2-t)*(h*k+h*l+k*l)\"],"
                    "\"成分\":[{\"変数\":\"d\",\"主平方根\":true,\"式\":"
                    "\"sqrt(a^2*(1-t)*(1+2*t)/((1+t)*(h^2+k^2+l^2)-2*t*(h*k+h*l+k*l)))\"}]}");
    return writer->ok && model->proof->ok;
}

static unsigned field_premises(ScienceSpan question,const char *const *terms,size_t count)
{
    unsigned flags=0;
    for (size_t i=0;i<count;++i) flags|=premise_presence(question,terms[i],NULL);
    return flags;
}

static bool sphere_exterior_question(ScienceSpan question)
{
    static const char *const spherical[]={"conducting sphere","spherical conductor","conductor sphere","導体球","球形導体"};
    static const char *const grounded[]={"grounded","earthed","接地され","接地した"};
    static const char *const external[]={"external charges","external charge","external point charge","applied field","applied electric field",
                                        "uniform external field","外来電荷","印加電場"};
    bool exterior=choice_phrase(question,"outside") || choice_phrase(question,"exterior") ||
                  choice_phrase(question,"球外") || choice_phrase(question,"外部");
    bool field=choice_phrase(question,"electric field") || choice_phrase(question,"電場") ||
               choice_phrase(question,"電界");
    bool cavity=choice_phrase(question,"cavity") || choice_phrase(question,"hollow") ||
                choice_phrase(question,"空洞") || choice_phrase(question,"中空");
    if (!field || !exterior || !cavity ||
        field_premises(question,spherical,sizeof spherical/sizeof *spherical)!=PREMISE_AFFIRMED ||
        (field_premises(question,grounded,sizeof grounded/sizeof *grounded)&PREMISE_AFFIRMED)) return false;
    unsigned outside_sources=field_premises(question,external,sizeof external/sizeof *external);
    if (outside_sources&PREMISE_AFFIRMED) return false;
    bool empty_boundary=(outside_sources==PREMISE_DENIED) ||
                        choice_phrase(question,"no external field") ||
                        choice_phrase(question,"without an external field") ||
                        choice_phrase(question,"外来電荷も印加電場もない");
    bool net_charge=choice_phrase(question,"total charge") || choice_phrase(question,"net charge") ||
                    choice_phrase(question,"総電荷");
    bool neutral_shell=choice_phrase(question,"neutral conducting sphere") ||
                       choice_phrase(question,"neutral conductor") ||
                       choice_phrase(question,"neutral hollow") ||
                       choice_phrase(question,"uncharged spherical conductor") ||
                       choice_phrase(question,"uncharged conducting sphere") ||
                       choice_phrase(question,"帯電していない導体") ||
                       choice_phrase(question,"中性の導体");
    bool inner_charge=choice_phrase(question,"point charge") || choice_phrase(question,"点電荷");
    bool isolated=choice_phrase(question,"isolated") || choice_phrase(question,"孤立");
    return (net_charge || (neutral_shell && inner_charge)) && (empty_boundary || isolated);
}

static bool read_miller_indices(ScienceSpan span,Scalar index[3])
{
    span=choice_trim(span);
    if (span.end-span.begin==3 && choice_digit(span.begin[0]) && choice_digit(span.begin[1]) &&
        choice_digit(span.begin[2])) {
        for (size_t i=0;i<3u;++i) index[i]=(Scalar){{span.begin[i],'\0'}};
        return true;
    }
    for (size_t i=0;i<3u;++i) {
        long integer;
        if (!choice_scalar(&span,&index[i]) || !bounded_integer(&index[i],&integer)) return false;
        if (i+1u<3u) {
            const char *after=span.begin;
            if (!choice_token(&span,",") && span.begin==after) return false;
        }
    }
    return choice_trim(span).begin==span.end;
}

static bool bind_rhombohedral_spacing(ScienceSpan question,MdWriter *data,ChoiceNumber *observed)
{
    size_t count=choice_observations(question,observed);
    const ChoiceNumber *edge=NULL,*angle=NULL;
    for (size_t i=0;i<count;++i) {
        const ChoiceNumber *q=&observed[i];
        if (q->dimension!=CHOICE_LENGTH && q->dimension!=CHOICE_ANGLE) continue;
        const ChoiceNumber **slot=q->dimension==CHOICE_LENGTH ? &edge : &angle;
        if (*slot) return false;
        *slot=q;
    }
    if (!edge || !angle) return false;
    Scalar indices[3];
    bool found=false;
    for (const char *at=question.begin;at!=question.end;++at) {
        if (*at!='(') continue;
        const char *end=formula_close(at,question.end);
        Scalar tuple[3];
        if (!end || !read_miller_indices((ScienceSpan){at+1,end},tuple)) continue;
        if (found && (!scalar_equal(&indices[0],&tuple[0]) || !scalar_equal(&indices[1],&tuple[1]) ||
                      !scalar_equal(&indices[2],&tuple[2]))) return false;
        memcpy(indices,tuple,sizeof indices);
        found=true;
        at=end;
    }
    if (!found) return false;
    md_write(data,",\"稜長\":");
    write_quantity(data,&edge->value,edge->unit);
    md_write(data,",\"共通角\":");
    write_quantity(data,&angle->value,angle->unit);
    md_write(data,",\"ミラー指数\":[");
    for (size_t i=0;i<3u;++i) {
        if (i) md_write(data,",");
        write_scalar(data,&indices[i]);
    }
    md_write(data,"]");
    return true;
}

static const char *choice_field_formula(ScienceSpan question,MdWriter *data,ChoiceMeasure *measure,
                                        ChoiceNumber *observed)
{
    static const char *const crystal[]={"rhombohedral crystal","rhombohedral lattice","菱面体晶","菱面体格子"};
    bool wants_spacing=choice_phrase(question,"interplanar distance") || choice_phrase(question,"interplanar spacing") ||
                       choice_phrase(question,"面間隔") || choice_phrase(question,"面間距離");
    bool spacing=wants_spacing && field_premises(question,crystal,sizeof crystal/sizeof *crystal)==PREMISE_AFFIRMED &&
                 !choice_phrase(question,"hexagonal axes") && !choice_phrase(question,"六方軸");
    bool sphere=sphere_exterior_question(question);
    if (spacing==sphere) return NULL;
    if (spacing) {
        md_write(data,"{\"モデル\":\"菱面体晶の面間隔\",\"原始菱面体格子\":true");
        bool numeric=bind_rhombohedral_spacing(question,data,observed);
        md_write(data,"}");
        if (numeric) {
            *measure=COMPARE_LENGTH;
            return "面間隔";
        }
    } else md_write(data,"{\"モデル\":\"中空導体球の外部電場\",\"球面等電位境界\":true,"
                         "\"外来電荷と印加電場なし\":true}");
    *measure=COMPARE_FORMULA;
    return "式比較";
}

static bool magnetic_source_maxwell(Model *model,int data,MdWriter *writer)
{
    const MdJson *json=model->input;
    if (!model_shape(model,data,MD_JSON_OBJECT,3u)) return false;
    const char *fields=string_at(json,md_json_get(json,data,"場の時間依存"));
    const char *current=string_at(json,md_json_get(json,data,"磁気電流"));
    if (!fields || !current) return model_stop(model,"SCIENCE_INPUT_INVALID");
    bool static_fields=!strcmp(fields,"静的"),zero_current=!strcmp(current,"ゼロ");
    if ((!static_fields && strcmp(fields,"一般")) || (!zero_current && strcmp(current,"許容")))
        return model_stop(model,"SCIENCE_INPUT_INVALID");

    const char *faraday=static_fields ? (zero_current ? "∇×E=0" : "∇×E=−μ₀J_m") :
                                       (zero_current ? "∇×E=−∂B/∂t" : "∇×E=−∂B/∂t−μ₀J_m");
    const char *ampere=static_fields ? "∇×B=μ₀J_e" : "∇×B=μ₀J_e+μ₀ε₀∂E/∂t";
    const char *continuity=static_fields ? (zero_current ? "J_m=0、∂ρ_m/∂t=0" : "∇·J_m=0") :
                                          (zero_current ? "∂ρ_m/∂t=0" : "∂ρ_m/∂t+∇·J_m=0");
    md_write(model->proof,"{\"出所\":\"https://users.physics.ox.ac.uk/~palmerc/2emfiles/2em_lectures.pdf#page=13\","
                          "\"箇所\":\"Maxwell’s Equations — Duality\"}");
    md_write(writer,",\"仮定\":\"真空の微分形、SIで磁荷の単位をA·mとする規約。磁気単極子は仮定。"
                    "ρe,Jeは電荷密度と電流密度、ρm,Jmは磁荷密度と磁気電流密度。\","
                    "\"比較基準\":\"同じ時間条件で磁気源を含まない式との比較。"
                    "磁気電流を許容する場合は、特定の領域でJmが非ゼロであるとは限らない。\","
                    "\"場の時間依存\":");
    md_quote_n(writer,fields,strlen(fields));
    md_write(writer,",\"磁気電流\":");
    md_quote_n(writer,current,strlen(current));
    md_write(writer,",\"方程式\":{\"電場のガウス則\":\"∇·E=ρ_e/ε₀\","
                    "\"磁場のガウス則\":\"∇·B=μ₀ρ_m\",\"ファラデー則\":");
    md_quote_n(writer,faraday,strlen(faraday));
    md_write(writer,",\"アンペール・マクスウェル則\":");
    md_quote_n(writer,ampere,strlen(ampere));
    md_write(writer,"},\"磁荷の連続条件\":");
    md_quote_n(writer,continuity,strlen(continuity));
    md_write(writer,",\"変更式ID集合\":");
    const char *changes=zero_current ? "divB" : "divB,curlE";
    md_quote_n(writer,changes,strlen(changes));
    md_write(writer,",\"式比較\":{\"記号\":[\"mu0\",\"rho_m\",\"dBdt\",\"J_m\"],"
                    "\"正値\":[],\"成分\":[{\"変数\":\"div*B\",\"式\":\"mu0*rho_m\"}");
    if (!zero_current) {
        md_write(writer,",{\"変数\":\"curl*E\",\"式\":\"");
        md_write(writer,static_fields ? "-mu0*J_m\"}" : "-dBdt-mu0*J_m\"}");
    }
    md_write(writer,"]}");
    return writer->ok && model->proof->ok;
}

static const char *choice_magnetic_source(ScienceSpan question,MdWriter *data,ChoiceMeasure *measure)
{
    static const char *const poles[]={"magnetic monopoles","magnetic monopole","magnetic charge density",
                                       "magnetic charges","isolated north pole","isolated south pole",
                                       "isolated magnetic pole","isolated magnetic poles","磁気単極子","磁荷"};
    static const char *const no_current[]={"no magnetic current","without magnetic current","zero magnetic current",
                                       "磁気電流なし","磁気電流はゼロ"};
    static const char *const resting[]={"stationary magnetic monopoles","stationary magnetic monopole",
                                       "monopoles at rest","monopole at rest","magnetic charges at rest",
                                       "静止した磁荷","静止した磁気単極子"};
    static const char *const moving[]={"moving magnetic monopoles","moving magnetic monopole",
                                        "moving magnetic charges","nonzero magnetic current",
                                        "磁荷の移動","磁気単極子が移動","磁気電流が流れる"};
    static const char *const static_fields[]={"static fields","static electromagnetic fields","the static limit",
                                               "time-independent fields","場が静的","静的な場","時間に依存しない場"};
    static const char *const changing_fields[]={"time-dependent fields","time-varying fields",
                                                 "時間に依存する場","時間変化する場"};
    bool maxwell=choice_phrase(question,"Maxwell") || choice_phrase(question,"マクスウェル");
    bool asks_roles=choice_phrase(question,"which") || choice_phrase(question,"どの") ||
                    choice_phrase(question,"どれ");
    bool altered=choice_phrase(question,"change") || choice_phrase(question,"changes") ||
                 choice_phrase(question,"changed") || choice_phrase(question,"rewritten") ||
                 choice_phrase(question,"modified") || choice_phrase(question,"affected") ||
                 choice_phrase(question,"altered") || choice_phrase(question,"修正") ||
                 choice_phrase(question,"変更") || choice_phrase(question,"変化") || choice_phrase(question,"変わる");
    if (!maxwell || !asks_roles || !altered ||
        field_premises(question,poles,sizeof poles/sizeof *poles)!=PREMISE_AFFIRMED ||
        choice_phrase(question,"Gaussian units") || choice_phrase(question,"ガウス単位系")) return NULL;

    unsigned rests=field_premises(question,resting,sizeof resting/sizeof *resting);
    bool at_rest=(rests==PREMISE_AFFIRMED);
    for (size_t i=0;i<sizeof no_current/sizeof *no_current;++i)
        if (choice_phrase(question,no_current[i])) at_rest=true;
    unsigned moves=field_premises(question,moving,sizeof moving/sizeof *moving);
    unsigned statics=field_premises(question,static_fields,sizeof static_fields/sizeof *static_fields);
    unsigned dynamics=field_premises(question,changing_fields,sizeof changing_fields/sizeof *changing_fields);
    if (rests==(PREMISE_AFFIRMED|PREMISE_DENIED) || (at_rest && (moves&PREMISE_AFFIRMED)) ||
        ((statics&PREMISE_AFFIRMED) && ((statics&PREMISE_DENIED) || (dynamics&PREMISE_AFFIRMED)))) return NULL;
    const char *field_mode=statics==PREMISE_AFFIRMED ? "静的" : "一般";
    const char *flow_mode=at_rest ? "ゼロ" : "許容";
    md_write(data,"{\"モデル\":\"磁気電荷を含むマクスウェル方程式\",\"場の時間依存\":");
    md_quote_n(data,field_mode,strlen(field_mode));
    md_write(data,",\"磁気電流\":");
    md_quote_n(data,flow_mode,strlen(flow_mode));
    md_write(data,"}");
    *measure=COMPARE_RELATION_FORMULA;
    return "式比較";
}

enum { MAXWELL_DIVERGENCE=1u, MAXWELL_CURL=2u, MAXWELL_ELECTRIC=4u, MAXWELL_MAGNETIC=8u };

static bool maxwell_complete_role(unsigned term)
{
    unsigned operation=term&(MAXWELL_DIVERGENCE|MAXWELL_CURL);
    unsigned field=term&(MAXWELL_ELECTRIC|MAXWELL_MAGNETIC);
    return (operation==MAXWELL_DIVERGENCE || operation==MAXWELL_CURL) &&
           (field==MAXWELL_ELECTRIC || field==MAXWELL_MAGNETIC);
}

/* A changed equation is an operation paired with exactly one field. */
static bool maxwell_role_set(ScienceSpan text,unsigned *set)
{
    static const struct { const char *word; unsigned role; } vocabulary[]={
        {"divE",MAXWELL_DIVERGENCE|MAXWELL_ELECTRIC},{"divB",MAXWELL_DIVERGENCE|MAXWELL_MAGNETIC},
        {"curlE",MAXWELL_CURL|MAXWELL_ELECTRIC},{"curlB",MAXWELL_CURL|MAXWELL_MAGNETIC},
        {"Faraday's",MAXWELL_CURL|MAXWELL_ELECTRIC},{"Faraday’s",MAXWELL_CURL|MAXWELL_ELECTRIC},
        {"Faraday",MAXWELL_CURL|MAXWELL_ELECTRIC},{"ファラデー則",MAXWELL_CURL|MAXWELL_ELECTRIC},
        {"Ampère–Maxwell",MAXWELL_CURL|MAXWELL_MAGNETIC},{"Ampere-Maxwell",MAXWELL_CURL|MAXWELL_MAGNETIC},
        {"Ampère's",MAXWELL_CURL|MAXWELL_MAGNETIC},{"Ampère’s",MAXWELL_CURL|MAXWELL_MAGNETIC},
        {"Ampere's",MAXWELL_CURL|MAXWELL_MAGNETIC},{"Ampere’s",MAXWELL_CURL|MAXWELL_MAGNETIC},
        {"Ampère",MAXWELL_CURL|MAXWELL_MAGNETIC},{"Ampere",MAXWELL_CURL|MAXWELL_MAGNETIC},
        {"アンペール・マクスウェル則",MAXWELL_CURL|MAXWELL_MAGNETIC},
        {"Gauss's",MAXWELL_DIVERGENCE},{"Gauss’s",MAXWELL_DIVERGENCE},
        {"Gauss’",MAXWELL_DIVERGENCE},{"Gauss",MAXWELL_DIVERGENCE},
        {"ガウス則",MAXWELL_DIVERGENCE},{"ガウスの法則",MAXWELL_DIVERGENCE},
        {"divergence",MAXWELL_DIVERGENCE},{"flux",MAXWELL_DIVERGENCE},{"div",MAXWELL_DIVERGENCE},
        {"\\cdot",MAXWELL_DIVERGENCE},{"·",MAXWELL_DIVERGENCE},{"⋅",MAXWELL_DIVERGENCE},
        {"発散",MAXWELL_DIVERGENCE},{"流束",MAXWELL_DIVERGENCE},
        {"circulation",MAXWELL_CURL},{"curl",MAXWELL_CURL},{"rot",MAXWELL_CURL},
        {"\\times",MAXWELL_CURL},{"×",MAXWELL_CURL},{"循環",MAXWELL_CURL},{"回転",MAXWELL_CURL},
        {"electricity",MAXWELL_ELECTRIC},{"electric",MAXWELL_ELECTRIC},{"電場",MAXWELL_ELECTRIC},
        {"電界",MAXWELL_ELECTRIC},{"E",MAXWELL_ELECTRIC},
        {"magnetism",MAXWELL_MAGNETIC},{"magnetic",MAXWELL_MAGNETIC},{"磁束密度",MAXWELL_MAGNETIC},
        {"磁場",MAXWELL_MAGNETIC},{"B",MAXWELL_MAGNETIC},
        {"of",0u},{"the",0u},{"for",0u},{"law",0u},{"field",0u},{"equation",0u},{"only",0u},{"both",0u},
        {"through",0u},{"a",0u},{"closed",0u},{"surface",0u},{"induction",0u},
        {"\\nabla",0u},{"∇",0u},{"\\vec",0u},{"\\mathbf",0u},{"のみ",0u},{"だけ",0u},{"の",0u}
    };
    static const char *const none[]={"no changes","no change","none of the equations","変更なし","変更はない"};
    unsigned term=0,roles=0;
    char close[16];
    size_t depth=0;
    bool after_separator=false;
    text=choice_trim(text);
    for (size_t i=0;i<sizeof none/sizeof *none;++i) {
        ScienceSpan tail=text;
        if (!choice_token(&tail,none[i])) continue;
        tail=choice_trim(tail);
        if (tail.begin==tail.end || (tail.end-tail.begin==1 && *tail.begin=='.')) {
            *set=0u;
            return true;
        }
    }
    while (text.begin!=text.end) {
        const char *at=text.begin;
        char ch=*at;
        if (ch=='(' || ch=='{') {
            if (depth==sizeof close) return false;
            close[depth++]=ch=='(' ? ')' : '}';
            ++text.begin;
            continue;
        }
        if (ch==')' || ch=='}') {
            if (!depth || close[--depth]!=ch) return false;
            ++text.begin;
            continue;
        }
        if (ch=='$' || ch=='.') { ++text.begin; continue; }
        ScienceSpan following=text;
        bool conjunction=choice_token(&following,"and") &&
                         (following.begin==following.end || !choice_word(*following.begin));
        following=text;
        bool japanese=choice_token(&following,"および") || choice_token(&following,"及び") ||
                      choice_token(&following,"と") || choice_token(&following,"、");
        bool punctuation=ch==',' || ch==';' || ch=='&' || ch=='+';
        bool end=!depth && (conjunction || japanese || punctuation);
        if (end) {
            if (after_separator && !term && conjunction) {
                text.begin=at+3;
                text=choice_trim(text);
                continue;
            }
            if (!maxwell_complete_role(term)) return false;
            unsigned bit=1u<<term;
            if (roles&bit) return false;
            roles|=bit;
            term=0;
            after_separator=true;
            text.begin=conjunction ? at+3 : japanese ? following.begin : at+1;
        } else {
            bool recognized=false;
            for (size_t i=0;i<sizeof vocabulary/sizeof *vocabulary;++i) {
                ScienceSpan word=text;
                if (!choice_token(&word,vocabulary[i].word) ||
                    (choice_word(word.begin[-1]) && word.begin!=word.end && choice_word(*word.begin))) continue;
                if (term&vocabulary[i].role) return false;
                term|=vocabulary[i].role;
                recognized=true;
                text=word;
                if (vocabulary[i].role) after_separator=false;
                break;
            }
            if (!recognized) return false;
        }
        text=choice_trim(text);
    }
    if (depth || after_separator || !maxwell_complete_role(term)) return false;
    unsigned bit=1u<<term;
    if (roles&bit) return false;
    *set=roles|bit;
    return true;
}

static bool magnetic_source_choice_relation(ScienceSpan option,const char *expected,bool *same)
{
    unsigned actual,wanted;
    if (!maxwell_role_set(option,&actual) ||
        !maxwell_role_set((ScienceSpan){expected,expected+strlen(expected)},&wanted)) return false;
    *same=actual==wanted;
    return true;
}

#endif
