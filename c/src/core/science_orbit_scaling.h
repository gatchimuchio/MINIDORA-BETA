#ifndef MD_SCIENCE_ORBIT_SCALING_H
#define MD_SCIENCE_ORBIT_SCALING_H

typedef enum {
    ORBIT_PERIOD,ORBIT_TEMPERATURE,ORBIT_VELOCITY,ORBIT_SHIFT,ORBIT_MASS,ORBIT_INCLINATION,ORBIT_UNKNOWN
} OrbitRole;

static const struct { const char *english,*japanese; } orbit_roles[]={
    {"orbital period","軌道周期"},{"equilibrium temperature","平衡温度"},
    {"radial velocity semi-amplitude","視線速度半振幅"},{"wavelength shift semi-amplitude","波長ずれ半振幅"},
    {"planet mass","惑星質量"},{"inclination sine","傾斜角の正弦"}
};

static OrbitRole orbit_role_id(const char *name)
{
    if (name) for (size_t i=0;i<sizeof orbit_roles/sizeof *orbit_roles;++i)
        if (!strcmp(orbit_roles[i].japanese,name)) return (OrbitRole)i;
    return ORBIT_UNKNOWN;
}

static bool orbit_quantity(Model *model,OrbitRole role,int node,Scalar *value)
{
    if (role==ORBIT_PERIOD) return lifetime_seconds(model,node,value);
    if (role==ORBIT_VELOCITY) return velocity_in_metres_per_second(model,node,value);
    if (role==ORBIT_SHIFT) return read_length_metres(model,node,value);
    return quantity_in(model,node,"unit.kelvin",value);
}

static bool orbit_ratio_input(Model *model,int data,OrbitRole role,Scalar *ratio)
{
    const MdJson *json=model->input;
    int direct=md_json_get(json,data,"入力比"),pair=md_json_get(json,data,"入力値");
    if ((direct>=0)==(pair>=0)) return model_stop(model,"SCIENCE_INPUT_INVALID");
    if (direct>=0) return model_number(model,direct,ratio) && model_domain(model,scalar_positive(ratio));
    if (!model_shape(model,pair,MD_JSON_ARRAY,2u)) return false;
    Scalar values[2];
    int item=json->nodes[pair].child;
    for (size_t i=0;i<2u;++i,item=json->nodes[item].next)
        if (!orbit_quantity(model,role,item,&values[i]) ||
            !model_domain(model,scalar_positive(&values[i]))) return false;
    return scalar_op(ratio,&values[0],&values[1],MD_MATH_DIVIDE) ||
           model_stop(model,"SCIENCE_RESOURCE_LIMIT");
}

static bool orbit_cube_root(const Scalar *value,Scalar *root,bool *approximate)
{
    char *end;
    double numerator=strtod(value->text,&end);
    double denominator=*end=='/' ? strtod(end+1,NULL) : 1.0;
    Scalar a,b,candidate,cubed;
    if (scalar_from_double(round(cbrt(numerator)),&a) &&
        scalar_from_double(round(cbrt(denominator)),&b) &&
        scalar_op(&candidate,&a,&b,MD_MATH_DIVIDE) &&
        scalar_power(&cubed,&candidate,3) && scalar_equal(&cubed,value)) {
        *root=candidate;
        return true;
    }
    double number;
    *approximate=true;
    return scalar_to_double(value,&number) && number>0.0 && scalar_from_double(cbrt(number),root);
}

static bool orbit_scaling_ratio(Model *model,int data,MdWriter *writer)
{
    const MdJson *json=model->input;
    OrbitRole source=orbit_role_id(string_at(json,md_json_get(json,data,"入力物理量")));
    OrbitRole target=orbit_role_id(string_at(json,md_json_get(json,data,"出力物理量")));
    if (!model_domain(model,source<=ORBIT_SHIFT && target<=ORBIT_VELOCITY && source!=target &&
        (source!=ORBIT_SHIFT || target!=ORBIT_VELOCITY) &&
        true_member(json,data,"同じ主星") && true_member(json,data,"円軌道") &&
        true_member(json,data,"惑星質量は主星より十分小さい"))) return false;

    bool temperature=source==ORBIT_TEMPERATURE || target==ORBIT_TEMPERATURE;
    bool velocity=source==ORBIT_VELOCITY || source==ORBIT_SHIFT || target==ORBIT_VELOCITY;
    if (!model_domain(model,(!temperature || true_member(json,data,"ボンドアルベドと熱再分配が等しい")) &&
        (source!=ORBIT_SHIFT || (true_member(json,data,"同じ静止波長") &&
                                true_member(json,data,"低速ドップラー近似"))))) return false;

    Scalar ratio,mass=one,sine=one,projection=one,scale,result;
    if (!orbit_ratio_input(model,data,source,&ratio)) return false;
    if (velocity) {
        if (!model_number(model,md_json_get(json,data,"惑星質量比"),&mass) ||
            !model_number(model,md_json_get(json,data,"傾斜角の正弦比"),&sine) ||
            !model_domain(model,scalar_positive(&mass) && scalar_positive(&sine))) return false;
        if (!scalar_op(&projection,&mass,&sine,MD_MATH_MULTIPLY))
            return model_stop(model,"SCIENCE_RESOURCE_LIMIT");
    }
    bool approximate=false;
    if (source==ORBIT_PERIOD) {
        Scalar inverse;
        if (!scalar_op(&inverse,&one,&ratio,MD_MATH_DIVIDE) ||
            !orbit_cube_root(&inverse,&scale,&approximate)) return model_stop(model,"SCIENCE_RESOURCE_LIMIT");
    } else if (source==ORBIT_TEMPERATURE) scale=ratio;
    else if (!scalar_op(&scale,&ratio,&projection,MD_MATH_DIVIDE)) {
        return model_stop(model,"SCIENCE_RESOURCE_LIMIT");
    }
    result=scale;
    if ((target==ORBIT_PERIOD && !scalar_power(&result,&scale,-3)) ||
        (target==ORBIT_VELOCITY && !scalar_op(&result,&scale,&projection,MD_MATH_MULTIPLY)))
        return model_stop(model,"SCIENCE_RESOURCE_LIMIT");

    if (model->conversion_count) md_write(model->proof,",");
    md_write(model->proof,"{\"出所\":\"https://exoplanetarchive.ipac.caltech.edu/docs/poet_calculations.html\","
                          "\"箇所\":\"Orbital Period, Radial Velocity Semi-amplitude\"}");
    if (temperature) md_write(model->proof,",{\"出所\":\"https://www.pnas.org/content/pnas/112/44/13461.full.pdf\","
                                          "\"箇所\":\"SI, (S1)\"}");
    if (source==ORBIT_SHIFT) md_write(model->proof,",{\"出所\":\"https://openstax.org/books/university-physics-volume-3/pages/5-7-doppler-effect-for-light\","
                                                  "\"箇所\":\"Red Shifts and Blue Shifts\"}");
    md_write(writer,",\"比の順序\":\"入力の第1惑星／第2惑星\","
                    "\"共通尺度\":\"h=(P1/P2)^(-1/3)\"");
    if (temperature) md_write(writer,",\"温度の関係\":\"T1/T2=h\"");
    if (velocity) md_write(writer,",\"視線速度の関係\":\"K1/K2=h*(m1/m2)*(sin(i1)/sin(i2))\"");
    if (source==ORBIT_SHIFT) md_write(writer,",\"波長ずれの関係\":\"K1/K2≈Δλ1/Δλ2\"");
    md_write(writer,",");
    write_named_scalar(writer,"比",&result);
    if (approximate) write_approximation(model,writer);
    if (true_member(json,data,"入力比に概算を含む")) {
        model->approximate=true;
        md_write(writer,",\"入力精度\":\"記載された概算比から算出\"");
    }
    return writer->ok && model->proof->ok;
}

static bool orbit_word(ScienceSpan *text,const char *word)
{
    ScienceSpan next=choice_trim(*text);
    size_t size=strlen(word);
    if (!choice_prefix(next,word) ||
        ((size_t)(next.end-next.begin)>size && choice_word(next.begin[size]))) return false;
    text->begin=next.begin+size;
    return true;
}

static bool orbit_planet(ScienceSpan *text,ScienceSpan *label)
{
    ScienceSpan next=choice_trim(*text);
    if (choice_prefix(next,"planet") && next.end-next.begin>6 &&
        (choice_space(next.begin[6]) || choice_digit(next.begin[6]) || next.begin[6]=='_')) {
        next.begin+=6;
        (void)choice_token(&next,"_");
    } else (void)choice_token(&next,"惑星");
    next=choice_trim(next);
    const char *begin=next.begin;
    while (next.begin<next.end && choice_word(*next.begin)) ++next.begin;
    if (next.begin==begin) return false;
    *label=(ScienceSpan){begin,next.begin};
    *text=next;
    return true;
}

typedef struct {
    ScienceSpan names[2];
    Scalar ratio;
    ChoiceNumber values[2];
    bool has_ratio,has_values,approximate;
} OrbitPair;

static bool orbit_relation_value(ScienceSpan *text)
{
    return choice_token(text,"=") || orbit_word(text,"is") || orbit_word(text,"are") ||
           choice_token(text,"は");
}

static bool orbit_ratio_value(ScienceSpan *text,Scalar *value,bool *approximate)
{
    bool qualifier=orbit_word(text,"approximately") || orbit_word(text,"about") ||
                   choice_token(text,"約");
    *approximate=*approximate || qualifier;
    return choice_scalar(text,value) && scalar_positive(value);
}

static bool orbit_clause_end(ScienceSpan text,bool linked)
{
    text=choice_trim(text);
    return text.begin==text.end || strchr(".,;?!",*text.begin) ||
           (linked && (choice_prefix(text,"。") || choice_prefix(text,"、")));
}

static bool orbit_pair(ScienceSpan text,OrbitPair *pair,bool query,bool linked)
{
    (void)orbit_word(&text,"ratio");
    (void)orbit_word(&text,"of");
    if (!orbit_planet(&text,&pair->names[0])) return false;
    bool directed=choice_token(&text,"/") || orbit_word(&text,"to") || orbit_word(&text,"over") ||
        orbit_word(&text,"relative to") || choice_token(&text,"対");
    if (!directed && !orbit_word(&text,"and") && !choice_token(&text,"と")) {
        pair->has_ratio=linked && !query && orbit_relation_value(&text) &&
            orbit_ratio_value(&text,&pair->ratio,&pair->approximate) &&
            orbit_word(&text,"times") && orbit_word(&text,"that of") &&
            orbit_planet(&text,&pair->names[1]) && orbit_clause_end(text,linked);
        return pair->has_ratio;
    }
    if (!orbit_planet(&text,&pair->names[1]) ||
        blackbody_same_entity(pair->names[0],pair->names[1])) return false;
    if (query) return directed && !choice_token(&text,"=");

    if (linked ? !orbit_relation_value(&text) :
        !choice_token(&text,"=") && !orbit_word(&text,"is") && !orbit_word(&text,"are")) return false;
    if (directed) {
        bool ratio=linked ? orbit_ratio_value(&text,&pair->ratio,&pair->approximate) :
                             choice_scalar(&text,&pair->ratio) && scalar_positive(&pair->ratio);
        pair->has_ratio=ratio && orbit_clause_end(text,linked);
        return pair->has_ratio;
    }
    pair->has_values=choice_number(&text,&pair->values[0],false) &&
        (orbit_word(&text,"and") || choice_token(&text,",")) &&
        choice_number(&text,&pair->values[1],false) &&
        (orbit_clause_end(text,linked) ||
         (orbit_word(&text,"respectively") && (!linked || orbit_clause_end(text,linked))));
    return pair->has_values;
}

static const char *orbit_next_role(ScienceSpan text,OrbitRole role,size_t *width)
{
    const char *english=choice_phrase(text,orbit_roles[role].english);
    const char *japanese=choice_phrase(text,orbit_roles[role].japanese);
    char plural[40];
    int bytes=snprintf(plural,sizeof plural,"%ss",orbit_roles[role].english);
    const char *many=bytes>0 && (size_t)bytes<sizeof plural ? choice_phrase(text,plural) : NULL;
    if (many && (!english || many<english)) {
        english=many;
        *width=(size_t)bytes;
    } else *width=strlen(orbit_roles[role].english);
    if (japanese && (!english || japanese<english)) {
        *width=strlen(orbit_roles[role].japanese);
        return japanese;
    }
    return english;
}

static void orbit_reverse_pair(OrbitPair *pair)
{
    ChoiceNumber first=pair->values[0];
    pair->values[0]=pair->values[1];
    pair->values[1]=first;
}

typedef enum { ORBIT_MISSING,ORBIT_OBSERVED,ORBIT_INCONSISTENT } OrbitObservation;

typedef struct {
    ScienceSpan name;
    Scalar ratio_to_parent;
    size_t parent;
    bool approximate,conflict;
} OrbitVertex;

typedef struct {
    OrbitVertex nodes[SCIENCE_CHOICE_NUMBERS];
    size_t count;
} OrbitRatioGraph;

static size_t orbit_graph_index(OrbitRatioGraph *graph,ScienceSpan name,bool insert)
{
    for (size_t i=0;i<graph->count;++i)
        if (blackbody_same_entity(name,graph->nodes[i].name)) return i;
    if (!insert || graph->count==SCIENCE_CHOICE_NUMBERS) return SCIENCE_CHOICE_NUMBERS;
    size_t index=graph->count++;
    graph->nodes[index]=(OrbitVertex){.name=name,.parent=index};
    return index;
}

static bool orbit_graph_root(const OrbitRatioGraph *graph,size_t *index,Scalar *relative,bool *approximate)
{
    *relative=one;
    while (*index!=graph->nodes[*index].parent) {
        const OrbitVertex *node=&graph->nodes[*index];
        if (!scalar_op(relative,relative,&node->ratio_to_parent,MD_MATH_MULTIPLY)) return false;
        *approximate=*approximate || node->approximate;
        *index=node->parent;
    }
    return true;
}

/* An edge records numerator/denominator. Joining rooted components cannot create a cycle. */
static bool orbit_graph_link(OrbitRatioGraph *graph,ScienceSpan numerator,ScienceSpan denominator,
                             const Scalar *ratio,bool approximate)
{
    size_t left=orbit_graph_index(graph,numerator,true),right=orbit_graph_index(graph,denominator,true);
    Scalar left_relative,right_relative;
    if (left==SCIENCE_CHOICE_NUMBERS || right==SCIENCE_CHOICE_NUMBERS ||
        !orbit_graph_root(graph,&left,&left_relative,&approximate) ||
        !orbit_graph_root(graph,&right,&right_relative,&approximate)) return false;
    if (left==right) {
        Scalar implied;
        if (!scalar_op(&implied,&left_relative,&right_relative,MD_MATH_DIVIDE)) return false;
        if (!scalar_equal(&implied,ratio)) graph->nodes[left].conflict=true;
        return true;
    }
    OrbitVertex *joined=&graph->nodes[left];
    if (!scalar_op(&joined->ratio_to_parent,ratio,&right_relative,MD_MATH_MULTIPLY) ||
        !scalar_op(&joined->ratio_to_parent,&joined->ratio_to_parent,&left_relative,MD_MATH_DIVIDE))
        return false;
    graph->nodes[right].conflict=graph->nodes[right].conflict || joined->conflict;
    joined->parent=right;
    joined->approximate=approximate;
    return true;
}

static OrbitObservation orbit_ratio_series(ScienceSpan text,OrbitRatioGraph *graph)
{
    bool ratio_prefix=orbit_word(&text,"ratio");
    (void)orbit_word(&text,"of");
    (void)orbit_word(&text,"the");
    (void)orbit_word(&text,"planets");
    ScienceSpan ids[SCIENCE_CHOICE_NUMBERS];
    size_t count=0;
    for (;;) {
        if (count==SCIENCE_CHOICE_NUMBERS || !orbit_planet(&text,&ids[count])) return ORBIT_MISSING;
        ++count;
        bool comma=choice_token(&text,",") || choice_token(&text,"、");
        bool join=orbit_word(&text,"and") || choice_token(&text,"と");
        if (!comma && !join) break;
    }
    if (count<2u) return ORBIT_MISSING;
    bool ratio_suffix=choice_token(&text,"の比は");
    if (!ratio_suffix) {
        if (!orbit_relation_value(&text) && !(ratio_prefix && choice_token(&text,":")))
            return ORBIT_MISSING;
        (void)orbit_word(&text,"in");
        (void)(orbit_word(&text,"a") || orbit_word(&text,"the"));
        ratio_suffix=orbit_word(&text,"ratio");
    }
    if (!ratio_prefix && !ratio_suffix) return ORBIT_MISSING;
    (void)orbit_word(&text,"of");
    bool approximate=false;
    Scalar reference;
    if (!orbit_ratio_value(&text,&reference,&approximate) || !choice_token(&text,":"))
        return ORBIT_INCONSISTENT;
    for (size_t i=1u;i<count;++i) {
        for (size_t j=0;j<i;++j) if (blackbody_same_entity(ids[i],ids[j])) return ORBIT_INCONSISTENT;
        Scalar value,ratio;
        bool estimated=approximate;
        if (!orbit_ratio_value(&text,&value,&estimated) ||
            !scalar_op(&ratio,&value,&reference,MD_MATH_DIVIDE) ||
            !orbit_graph_link(graph,ids[i],ids[0],&ratio,estimated)) return ORBIT_INCONSISTENT;
        if (i+1u<count && !choice_token(&text,":")) return ORBIT_INCONSISTENT;
    }
    if (!orbit_clause_end(text,true) && !(orbit_word(&text,"respectively") && orbit_clause_end(text,true)))
        return ORBIT_INCONSISTENT;
    return ORBIT_OBSERVED;
}

static OrbitObservation orbit_measurement(ScienceSpan text,OrbitRole role,const ScienceSpan request[2],
                                          OrbitPair *value,bool linked)
{
    OrbitRatioGraph graph;
    graph.count=0;
    size_t width;
    const char *head;
    bool measured=false;
    while ((head=orbit_next_role(text,role,&width))!=NULL) {
        text.begin=head+width;
        if (linked) {
            OrbitObservation series=orbit_ratio_series(text,&graph);
            if (series==ORBIT_INCONSISTENT) return series;
            if (series==ORBIT_OBSERVED) continue;
        }
        OrbitPair row={0};
        if (!orbit_pair(text,&row,false,linked)) continue;
        if (row.has_ratio && linked) {
            if (!orbit_graph_link(&graph,row.names[0],row.names[1],&row.ratio,row.approximate))
                return ORBIT_INCONSISTENT;
            continue;
        }
        bool reverse;
        if (!blackbody_order(request,row.names,&reverse)) continue;
        if (reverse && row.has_ratio &&
            !scalar_op(&row.ratio,&one,&row.ratio,MD_MATH_DIVIDE)) return ORBIT_MISSING;
        if (reverse && row.has_values) orbit_reverse_pair(&row);
        if (measured) return linked ? ORBIT_INCONSISTENT : ORBIT_MISSING;
        *value=row;
        measured=true;
    }
    size_t left=orbit_graph_index(&graph,request[0],false),right=orbit_graph_index(&graph,request[1],false);
    if (left==SCIENCE_CHOICE_NUMBERS || right==SCIENCE_CHOICE_NUMBERS)
        return measured ? ORBIT_OBSERVED : ORBIT_MISSING;
    Scalar left_relative,right_relative,ratio;
    bool approximate=false;
    if (!orbit_graph_root(&graph,&left,&left_relative,&approximate) ||
        !orbit_graph_root(&graph,&right,&right_relative,&approximate) ||
        graph.nodes[left].conflict || graph.nodes[right].conflict) return ORBIT_INCONSISTENT;
    if (left!=right) return measured ? ORBIT_OBSERVED : ORBIT_MISSING;
    if (!scalar_op(&ratio,&left_relative,&right_relative,MD_MATH_DIVIDE)) return ORBIT_INCONSISTENT;
    if (measured) {
        Scalar direct;
        if (!value->values[0].unit || !value->values[1].unit ||
            strcmp(value->values[0].unit,value->values[1].unit) ||
            !scalar_op(&direct,&value->values[0].value,&value->values[1].value,MD_MATH_DIVIDE) ||
            !scalar_equal(&direct,&ratio)) return ORBIT_INCONSISTENT;
    } else {
        value->ratio=ratio;
        value->has_ratio=true;
        value->approximate=approximate;
    }
    return ORBIT_OBSERVED;
}

static bool orbit_condition(ScienceSpan text,const char *first,const char *second,const char *japanese)
{
    unsigned flags=premise_presence(text,first,NULL) | premise_presence(text,second,NULL) |
                   premise_presence(text,japanese,NULL);
    return flags==PREMISE_AFFIRMED;
}

static const char *choice_orbit_scaling(ScienceSpan question,MdWriter *data,ChoiceMeasure *measure,
                                         bool linked)
{
    ScienceSpan request=choice_trim(question);
    if (request.begin!=request.end && request.end[-1]=='.') --request.end;
    for (const char *at=request.begin;at<request.end;++at)
        if ((*at=='.' && (at+1==question.end || !choice_digit(at[1]))) || *at==';') request.begin=at+1;
    if (!choice_character(request,'?') && !choice_phrase(request,"what") &&
        !choice_phrase(request,"find") && !choice_phrase(request,"determine") &&
        !choice_phrase(request,"calculate") && !choice_phrase(request,"求め")) return NULL;
    if (!orbit_condition(question,"same star","same host star","同じ主星") ||
        !orbit_condition(question,"circular orbits","circular orbital motion","円軌道") ||
        !orbit_condition(question,"planetary masses are negligible","planet masses are negligible",
                         "惑星質量は主星より十分小さい"))
        return NULL;

    OrbitRole target=ORBIT_UNKNOWN,source=ORBIT_UNKNOWN;
    OrbitPair wanted={0},given={0};
    for (size_t i=0;i<=ORBIT_VELOCITY;++i) {
        size_t width;
        const char *at=orbit_next_role(request,(OrbitRole)i,&width);
        if (!at) continue;
        OrbitPair row={0};
        if (!orbit_pair((ScienceSpan){at+width,request.end},&row,true,linked)) continue;
        if (target!=ORBIT_UNKNOWN) return NULL;
        target=(OrbitRole)i;
        wanted=row;
    }
    if (target==ORBIT_UNKNOWN) return NULL;
    for (size_t i=0;i<=ORBIT_SHIFT;++i) {
        OrbitRole role=(OrbitRole)i;
        if (role==target || (role==ORBIT_SHIFT && target==ORBIT_VELOCITY)) continue;
        OrbitPair row={0};
        OrbitObservation observed=orbit_measurement((ScienceSpan){question.begin,request.begin},
                                                    role,wanted.names,&row,linked);
        if (observed==ORBIT_INCONSISTENT) return NULL;
        if (observed==ORBIT_MISSING) continue;
        if (source!=ORBIT_UNKNOWN) return NULL;
        source=role;
        given=row;
    }
    if (source==ORBIT_UNKNOWN) return NULL;
    bool temperature=source==ORBIT_TEMPERATURE || target==ORBIT_TEMPERATURE;
    bool velocity=source==ORBIT_VELOCITY || source==ORBIT_SHIFT || target==ORBIT_VELOCITY;
    if (temperature && !orbit_condition(question,"same Bond albedo and heat redistribution",
        "equal Bond albedo and heat redistribution","ボンドアルベドと熱再分配が等しい"))
        return NULL;
    if (source==ORBIT_SHIFT &&
        (!orbit_condition(question,"same rest wavelength","same spectral line","同じ静止波長") ||
         !orbit_condition(question,"nonrelativistic Doppler","low-speed Doppler","低速ドップラー近似")))
        return NULL;

    Scalar mass=one,sine=one;
    bool approximate=given.approximate;
    if (velocity) {
        OrbitPair row={0};
        bool same_mass=orbit_condition(question,"equal planet masses","same planet mass","惑星質量が等しい");
        bool same_inclination=orbit_condition(question,"same inclination","equal orbital inclinations","傾斜角が等しい");
        const OrbitRole roles[]={ORBIT_MASS,ORBIT_INCLINATION};
        const bool equal[]={same_mass,same_inclination};
        Scalar *ratios[]={&mass,&sine};
        for (size_t i=0;i<sizeof roles/sizeof *roles;++i) {
            OrbitObservation observed=orbit_measurement(question,roles[i],wanted.names,&row,linked);
            if (observed==ORBIT_INCONSISTENT) return NULL;
            if (observed==ORBIT_OBSERVED && row.has_ratio) {
                if (linked && equal[i] && !scalar_equal(&row.ratio,&one)) return NULL;
                *ratios[i]=row.ratio;
                approximate=approximate || row.approximate;
            } else if (!equal[i] || (linked && observed==ORBIT_OBSERVED)) return NULL;
        }
    }
    if (given.has_values) {
        static const ChoiceDimension dimensions[]={CHOICE_TIME,CHOICE_TEMPERATURE,CHOICE_SPEED,CHOICE_LENGTH};
        for (size_t i=0;i<2u;++i)
            if (given.values[i].dimension!=dimensions[source] ||
                (source==ORBIT_TEMPERATURE && strcmp(given.values[i].unit,"unit.kelvin"))) return NULL;
    }
    md_write(data,"{\"モデル\":\"軌道周期・平衡温度・視線速度の比\",\"同じ主星\":true,"
                  "\"円軌道\":true,\"惑星質量は主星より十分小さい\":true,\"入力物理量\":");
    const char *name=orbit_roles[source].japanese;
    md_quote_n(data,name,strlen(name));
    md_write(data,",\"出力物理量\":");
    name=orbit_roles[target].japanese;
    md_quote_n(data,name,strlen(name));
    if (given.has_ratio) {
        md_write(data,",");
        write_named_scalar(data,"入力比",&given.ratio);
    } else {
        md_write(data,",\"入力値\":[");
        write_quantity(data,&given.values[0].value,given.values[0].unit);
        md_write(data,",");
        write_quantity(data,&given.values[1].value,given.values[1].unit);
        md_write(data,"]");
    }
    if (approximate) md_write(data,",\"入力比に概算を含む\":true");
    if (temperature) md_write(data,",\"ボンドアルベドと熱再分配が等しい\":true");
    if (source==ORBIT_SHIFT) md_write(data,",\"同じ静止波長\":true,\"低速ドップラー近似\":true");
    if (velocity) {
        md_write(data,",");
        write_named_scalar(data,"惑星質量比",&mass);
        md_write(data,",");
        write_named_scalar(data,"傾斜角の正弦比",&sine);
    }
    md_write(data,"}");
    if (!data->ok) return NULL;
    *measure=COMPARE_SCALAR;
    return "比";
}

static bool orbit_transit_limit(Model *model,int data,MdWriter *writer)
{
    const MdJson *json=model->input;
    const char *condition=string_at(json,md_json_get(json,data,"通過条件"));
    bool full=condition && !strcmp(condition,"完全");
    Scalar period,impact,size,boundary,scale,root,limit;
    if (!model_domain(model,condition && (full || !strcmp(condition,"かすめを含む")) &&
        true_member(json,data,"同じ主星") && true_member(json,data,"共面円軌道") &&
        true_member(json,data,"惑星質量は主星より十分小さい")) ||
        !lifetime_seconds(model,md_json_get(json,data,"基準周期"),&period) ||
        !model_number(model,md_json_get(json,data,"基準インパクトパラメータ"),&impact) ||
        !model_number(model,md_json_get(json,data,"惑星対恒星半径比"),&size) ||
        !model_domain(model,scalar_positive(&period) && impact.text[0]!='-' && scalar_positive(&size)))
        return false;
    if (!scalar_op(&boundary,&one,&size,full ? MD_MATH_SUBTRACT : MD_MATH_ADD))
        return model_stop(model,"SCIENCE_RESOURCE_LIMIT");
    if (!model_domain(model,scalar_positive(&boundary))) return false;
    if (scalar_equal(&impact,&zero)) return model_stop(model,"SCIENCE_NO_FINITE_BOUND");
    if (!scalar_op(&scale,&boundary,&impact,MD_MATH_DIVIDE))
        return model_stop(model,"SCIENCE_RESOURCE_LIMIT");
    bool exact=wave_exact_root(&scale,&root);
    if (!exact) {
        double number;
        if (!scalar_to_double(&scale,&number) || number<=0.0 || !scalar_from_double(sqrt(number),&root))
            return model_stop(model,"SCIENCE_RESOURCE_LIMIT");
    }
    if (!scalar_op(&limit,&period,&scale,MD_MATH_MULTIPLY) ||
        !scalar_op(&limit,&limit,&root,MD_MATH_MULTIPLY))
        return model_stop(model,"SCIENCE_RESOURCE_LIMIT");
    if (model->conversion_count) md_write(model->proof,",");
    md_write(model->proof,"{\"出所\":\"https://arxiv.org/abs/1001.2010\","
                          "\"箇所\":\"Winn, Transits and Occultations, §2.1\"}");
    md_write(writer,",\"式\":\"P上限=P基準(b境界/b基準)^(3/2)\","
                    "\"境界の意味\":\"接触の極限。正の完全通過時間または遮蔽面積は上限より短い周期で成立。\",");
    write_named_scalar(writer,"境界インパクトパラメータ",&boundary);
    md_write(writer,",\"周期上限\":");
    write_quantity(writer,&limit,"unit.second");
    if (!exact) write_approximation(model,writer);
    return writer->ok && model->proof->ok;
}

static bool orbit_named_value(ScienceSpan stem,const char *english,const char *japanese,
                              const ScienceSpan *want,ScienceSpan *name,ChoiceNumber *value)
{
    bool found=false;
    for (;;) {
        const char *en=choice_phrase(stem,english),*ja=choice_phrase(stem,japanese);
        if (!en && !ja) return found;
        bool english_first=en && (!ja || en<ja);
        stem.begin=english_first ? en+strlen(english) : ja+strlen(japanese);
        ScienceSpan rest=stem,label;
        (void)orbit_word(&rest,"of");
        ChoiceNumber observation={0};
        if (!orbit_planet(&rest,&label) || (want && !blackbody_same_entity(*want,label)) ||
            (!choice_token(&rest,"=") && !orbit_word(&rest,"is")) ||
            !choice_number(&rest,&observation,false)) continue;
        rest=choice_trim(rest);
        if (rest.begin!=rest.end && !strchr(".,;?!",*rest.begin)) continue;
        if (found) return false;
        *name=label;
        *value=observation;
        found=true;
    }
}

static const char *choice_orbit_transit(ScienceSpan question,MdWriter *data,ChoiceMeasure *measure)
{
    ScienceSpan request=blackbody_named_clause(question,"maximum orbital period","最大軌道周期");
    if (request.begin==request.end ||
        !orbit_condition(question,"same star","same host star","同じ主星") ||
        !orbit_condition(question,"circular orbits","circular orbital motion","円軌道") ||
        !orbit_condition(question,"coplanar orbits","coplanar","共面") ||
        choice_phrase(question,"non-coplanar") || choice_phrase(question,"非共面") ||
        !orbit_condition(question,"planetary masses are negligible","planet masses are negligible",
                         "惑星質量は主星より十分小さい")) return NULL;
    bool full=orbit_condition(question,"full transit","non-grazing transit","完全トランジット");
    bool partial=orbit_condition(question,"any transit","grazing allowed","かすめも含む");
    if (full==partial) return NULL;
    (void)orbit_word(&request,"of");
    ScienceSpan target,reference,matched;
    ChoiceNumber impact,period,radius;
    if (!orbit_planet(&request,&target) ||
        !orbit_named_value(question,"impact parameter","インパクトパラメータ",NULL,&reference,&impact) ||
        blackbody_same_entity(target,reference) ||
        !orbit_named_value(question,"orbital period","軌道周期",&reference,&matched,&period) ||
        !orbit_named_value(question,"planet-to-star radius ratio","惑星対恒星半径比",&target,&matched,&radius) ||
        impact.dimension!=CHOICE_NUMBER || period.dimension!=CHOICE_TIME || radius.dimension!=CHOICE_NUMBER)
        return NULL;
    md_write(data,"{\"モデル\":\"共面円軌道のトランジット上限\",\"同じ主星\":true,"
                  "\"共面円軌道\":true,\"惑星質量は主星より十分小さい\":true,\"通過条件\":");
    const char *condition=full ? "完全" : "かすめを含む";
    md_quote_n(data,condition,strlen(condition));
    md_write(data,",\"基準周期\":");
    write_quantity(data,&period.value,period.unit);
    md_write(data,",");
    write_named_scalar(data,"基準インパクトパラメータ",&impact.value);
    md_write(data,",");
    write_named_scalar(data,"惑星対恒星半径比",&radius.value);
    md_write(data,"}");
    if (!data->ok) return NULL;
    *measure=COMPARE_TIME;
    return "周期上限";
}

#endif
