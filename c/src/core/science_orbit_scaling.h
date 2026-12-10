#ifndef MD_SCIENCE_ORBIT_SCALING_H
#define MD_SCIENCE_ORBIT_SCALING_H

typedef enum {
    ORBIT_PERIOD,ORBIT_TEMPERATURE,ORBIT_VELOCITY,ORBIT_SHIFT,ORBIT_MASS,ORBIT_INCLINATION,ORBIT_UNKNOWN
} OrbitRole;
enum { ORBIT_BINARY_ROLE_MASK=(1u<<ORBIT_PERIOD)|(1u<<ORBIT_VELOCITY) };

static const struct { const char *english,*japanese,*english_alias,*japanese_alias; } orbit_roles[]={
    {"orbital period","軌道周期",NULL,NULL},{"equilibrium temperature","平衡温度",NULL,NULL},
    {"radial velocity semi-amplitude","視線速度半振幅","radial velocity amplitude","視線速度振幅"},
    {"wavelength shift semi-amplitude","波長ずれ半振幅",NULL,NULL},
    {"planet mass","惑星質量",NULL,NULL},{"inclination sine","傾斜角の正弦",NULL,NULL}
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

static const char *orbit_observed_ratio(const Quantity pair[2],bool mass,Scalar *ratio,bool *nominal)
{
    Scalar values[2];
    bool basis[2]={false,false};
    for (size_t i=0;i<2u;++i) {
        Scalar scale;
        if (!scalar_positive(&pair[i].value)) return "SCIENCE_MODEL_CONDITION_UNPROVED";
        if (!pair[i].unit || !(mass ? orbital_mass_scale(pair[i].unit,&scale,&basis[i]) :
                                      orbital_radius_scale(pair[i].unit,&scale)))
            return "SCIENCE_UNIT_UNSUPPORTED";
        if (!scalar_op(&values[i],&pair[i].value,&scale,MD_MATH_MULTIPLY))
            return "SCIENCE_RESOURCE_LIMIT";
        if (!mass) basis[i]=!length_scale(pair[i].unit,&scale);
    }
    if (mass && basis[0]!=basis[1]) return "SCIENCE_UNIT_UNSUPPORTED";
    if (nominal) *nominal=basis[0] || basis[1];
    return scalar_op(ratio,&values[0],&values[1],MD_MATH_DIVIDE) ? NULL : "SCIENCE_RESOURCE_LIMIT";
}

static bool orbit_model_observed_ratio(Model *model,int direct,int first,int second,bool mass,
                                       Scalar *ratio,bool *nominal)
{
    if (first<0 && second<0)
        return model_number(model,direct,ratio) && model_domain(model,scalar_positive(ratio));
    Quantity pair[2];
    if (!model_quantity(model,first,&pair[0]) || !model_quantity(model,second,&pair[1])) return false;
    const char *error=orbit_observed_ratio(pair,mass,ratio,nominal);
    if (error) return model_stop(model,error);
    if (direct<0) return true;
    Scalar supplied;
    return model_number(model,direct,&supplied) && model_domain(model,scalar_equal(ratio,&supplied));
}

static void orbit_nominal_evidence(MdWriter *proof)
{
    md_write(proof,",{\"出所\":\"https://www.iau.org/common/Uploaded%20files/IAUGA2015-Resolution-B3-recommended-nominal-conversion.pdf\","
                   "\"箇所\":\"IAU 2015 Resolution B3, nominal conversion constants\"}");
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
    bool nominal=false;
    if (!orbit_ratio_input(model,data,source,&ratio)) return false;
    if (velocity) {
        int observations=model->orbital_quantities ? md_json_get(json,data,"惑星質量") : -1;
        int first=-1,second=-1;
        if (observations>=0) {
            if (!model_shape(model,observations,MD_JSON_ARRAY,2u)) return false;
            first=json->nodes[observations].child;
            second=json->nodes[first].next;
        }
        int direct=md_json_get(json,data,"惑星質量比");
        if (!(model->orbital_quantities ?
              orbit_model_observed_ratio(model,direct,first,second,true,&mass,&nominal) :
              model_number(model,direct,&mass)) ||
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
    if (nominal) orbit_nominal_evidence(model->proof);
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

static bool orbit_name(ScienceSpan *text,ScienceSpan *label)
{
    ScienceSpan next=choice_trim(*text);
    const char *begin=next.begin;
    while (next.begin<next.end && choice_word(*next.begin)) ++next.begin;
    if (next.begin==begin) return false;
    *label=(ScienceSpan){begin,next.begin};
    *text=next;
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
    if (!orbit_name(&next,label)) return false;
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

static bool orbit_read_number(ScienceSpan *text,ChoiceNumber *value,bool orbital_quantities)
{
    return orbital_quantities ? choice_orbital_number(text,value) : choice_number(text,value,false);
}

static bool orbit_ratio_order(ScienceSpan *text)
{
    return choice_token(text,"/") || orbit_word(text,"to") || orbit_word(text,"over") ||
           orbit_word(text,"relative to") || choice_token(text,"対");
}

static bool orbit_quantity_join(ScienceSpan *text,bool japanese)
{
    return orbit_word(text,"and") || choice_token(text,",") ||
           (japanese && (choice_token(text,"と") || choice_token(text,"、")));
}

static bool orbit_pair(ScienceSpan text,OrbitPair *pair,bool query,bool linked,bool orbital_quantities)
{
    if (orbital_quantities) (void)choice_token(&text,"の比");
    (void)orbit_word(&text,"ratio");
    (void)orbit_word(&text,"of");
    if (!orbit_planet(&text,&pair->names[0])) return false;
    bool directed=orbit_ratio_order(&text);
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
    pair->has_values=orbit_read_number(&text,&pair->values[0],orbital_quantities) &&
        orbit_quantity_join(&text,orbital_quantities) &&
        orbit_read_number(&text,&pair->values[1],orbital_quantities) &&
        (orbit_clause_end(text,linked) ||
         (orbit_word(&text,"respectively") && (!linked || orbit_clause_end(text,linked))));
    return pair->has_values;
}

static const char *orbit_next_role(ScienceSpan text,OrbitRole role,size_t *width)
{
    *width=0;
    const char *terms[]={orbit_roles[role].english,orbit_roles[role].japanese,
                         orbit_roles[role].english_alias,orbit_roles[role].japanese_alias};
    const char *found=NULL;
    size_t found_width=0;
    for (size_t i=0;i<sizeof terms/sizeof *terms;++i) {
        const char *term=terms[i];
        if (!term) continue;
        const char *match=choice_phrase(text,term);
        size_t match_width=strlen(term);
        if (i%2u==0u) {
            char plural[80];
            int bytes=snprintf(plural,sizeof plural,"%ss",term);
            const char *many=bytes>0 && (size_t)bytes<sizeof plural ? choice_phrase(text,plural) : NULL;
            if (many && (!match || many<match)) {
                match=many;
                match_width=(size_t)bytes;
            }
        }
        if (match && (!found || match<found)) {
            found=match;
            found_width=match_width;
        }
    }
    if (found) *width=found_width;
    return found;
}

static bool orbit_role_at(ScienceSpan *text,OrbitRole *role,unsigned allowed)
{
    const char *found=NULL;
    size_t width=0;
    OrbitRole selected=ORBIT_UNKNOWN;
    for (OrbitRole candidate=ORBIT_PERIOD;candidate<ORBIT_UNKNOWN;candidate=(OrbitRole)(candidate+1)) {
        if (!(allowed&(1u<<(unsigned)candidate))) continue;
        size_t candidate_width=0;
        const char *match=orbit_next_role(*text,candidate,&candidate_width);
        if (match && (!found || match<found)) {
            found=match;
            width=candidate_width;
            selected=candidate;
        }
    }
    if (!found) return false;
    text->begin=found+width;
    *role=selected;
    return true;
}

static void orbit_reverse_pair(OrbitPair *pair)
{
    ChoiceNumber first=pair->values[0];
    pair->values[0]=pair->values[1];
    pair->values[1]=first;
}

static bool orbit_choice_ratio(const ChoiceNumber values[2],bool mass,Scalar *ratio)
{
    Quantity pair[2]={{values[0].value,values[0].unit},{values[1].value,values[1].unit}};
    return orbit_observed_ratio(pair,mass,ratio,NULL)==NULL;
}

typedef enum { ORBIT_MISSING,ORBIT_OBSERVED,ORBIT_INCONSISTENT } OrbitObservation;

static bool orbit_possessor(ScienceSpan stem,const char *at,ScienceSpan *name)
{
    static const char owner_prefix[]="惑星",possessive[]="の";
    const size_t prefix_size=sizeof owner_prefix-1u,post_size=sizeof possessive-1u;
    if ((size_t)(at-stem.begin)<post_size || memcmp(at-post_size,possessive,post_size)) return false;
    const char *end=at-post_size,*begin=end;
    while (begin>stem.begin && choice_word(begin[-1])) --begin;
    if (begin==end || (size_t)(begin-stem.begin)<prefix_size ||
        memcmp(begin-prefix_size,owner_prefix,prefix_size)) return false;
    *name=(ScienceSpan){begin,end};
    return true;
}

static OrbitObservation orbit_named_value(ScienceSpan stem,const char *english,const char *japanese,
                                           const char *owned_role,const ScienceSpan *want,
                                           ScienceSpan *name,ChoiceNumber *value,bool orbital_quantities)
{
    ScienceSpan remaining=stem;
    bool found=false;
    for (;;) {
        const char *head=choice_phrase(remaining,english),*ja=choice_phrase(remaining,japanese);
        size_t width=strlen(english);
        if (ja && (!head || ja<head)) { head=ja; width=strlen(japanese); }
        const char *owned=orbital_quantities && owned_role ? choice_phrase(remaining,owned_role) : NULL;
        ScienceSpan owner={0};
        bool bound_owner=owned && (want || name) && orbit_possessor(stem,owned,&owner);
        bool possessive=owned && (!head || owned<head || (owned==head && bound_owner));
        if (possessive) { head=owned; width=strlen(owned_role); }
        if (!head) return found ? ORBIT_OBSERVED : ORBIT_MISSING;
        remaining.begin=head+width;
        ScienceSpan rest=remaining,label={0};
        if (possessive && (want || name)) {
            if (!bound_owner) continue;
            label=owner;
        } else if (want || name) {
            (void)orbit_word(&rest,"of");
            if (orbital_quantities) (void)choice_token(&rest,"の");
            if (!orbit_planet(&rest,&label)) continue;
        }
        if ((want && !blackbody_same_entity(*want,label)) ||
            (orbital_quantities ? !orbit_relation_value(&rest) :
                                 (!choice_token(&rest,"=") && !orbit_word(&rest,"is")))) continue;
        ChoiceNumber observation={0};
        if (!orbit_read_number(&rest,&observation,orbital_quantities) ||
            !orbit_clause_end(rest,orbital_quantities)) {
            OrbitPair pair={0};
            if (orbital_quantities && !(orbit_pair(remaining,&pair,false,true,true) && pair.has_ratio))
                return ORBIT_INCONSISTENT;
            continue;
        }
        if (found) return ORBIT_INCONSISTENT;
        if (name) *name=label;
        *value=observation;
        found=true;
    }
}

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
                                          OrbitPair *value,bool linked,bool orbital_quantities)
{
    OrbitRatioGraph graph;
    graph.count=0;
    ScienceSpan stem=text;
    const bool observed_mass=orbital_quantities && role==ORBIT_MASS;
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
        if (!orbit_pair(text,&row,false,linked,orbital_quantities)) continue;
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
    if (observed_mass) {
        ChoiceNumber values[2];
        OrbitObservation positions[2];
        for (size_t i=0;i<2u;++i) {
            positions[i]=orbit_named_value(stem,orbit_roles[role].english,orbit_roles[role].japanese,
                                           "質量",&request[i],NULL,&values[i],true);
            if (positions[i]==ORBIT_INCONSISTENT) return ORBIT_INCONSISTENT;
        }
        if (positions[0]!=positions[1] || (positions[0]==ORBIT_OBSERVED && measured))
            return ORBIT_INCONSISTENT;
        if (positions[0]==ORBIT_OBSERVED) {
            *value=(OrbitPair){.values={values[0],values[1]},.has_values=true};
            measured=true;
        }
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
        bool comparable=observed_mass ? orbit_choice_ratio(value->values,true,&direct) :
            value->values[0].unit && value->values[1].unit &&
            !strcmp(value->values[0].unit,value->values[1].unit) &&
            scalar_op(&direct,&value->values[0].value,&value->values[1].value,MD_MATH_DIVIDE);
        if (!comparable || !scalar_equal(&direct,&ratio)) return ORBIT_INCONSISTENT;
    }
    if (!measured || observed_mass) {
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
                                         bool linked,bool orbital_quantities)
{
    ScienceSpan request=choice_trim(question);
    if (request.begin!=request.end && request.end[-1]=='.') --request.end;
    for (const char *at=request.begin;at<request.end;++at) {
        if ((*at=='.' && (at+1==question.end || !choice_digit(at[1]))) || *at==';') request.begin=at+1;
        else if (orbital_quantities && (choice_prefix((ScienceSpan){at,request.end},"。") ||
                                        choice_prefix((ScienceSpan){at,request.end},"；")) &&
                 choice_trim((ScienceSpan){at+strlen("。"),request.end}).begin!=request.end) {
            request.begin=at+strlen("。");
        }
    }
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
        if (!orbit_pair((ScienceSpan){at+width,request.end},&row,true,linked,orbital_quantities)) continue;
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
                                                    role,wanted.names,&row,linked,orbital_quantities);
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
    OrbitPair mass_observations={0};
    bool approximate=given.approximate;
    if (velocity) {
        bool same_mass=orbit_condition(question,"equal planet masses","same planet mass","惑星質量が等しい");
        bool same_inclination=orbit_condition(question,"same inclination","equal orbital inclinations","傾斜角が等しい");
        const OrbitRole roles[]={ORBIT_MASS,ORBIT_INCLINATION};
        const bool equal[]={same_mass,same_inclination};
        Scalar *ratios[]={&mass,&sine};
        for (size_t i=0;i<sizeof roles/sizeof *roles;++i) {
            OrbitPair row={0};
            OrbitObservation observed=orbit_measurement(question,roles[i],wanted.names,&row,linked,orbital_quantities);
            if (observed==ORBIT_INCONSISTENT) return NULL;
            if (orbital_quantities && roles[i]==ORBIT_MASS && row.has_values) {
                if (!orbit_choice_ratio(row.values,true,&mass) ||
                    (equal[i] && !scalar_equal(&mass,&one))) return NULL;
                mass_observations=row;
            } else if (observed==ORBIT_OBSERVED && row.has_ratio) {
                if (linked && equal[i] && !scalar_equal(&row.ratio,&one)) return NULL;
                *ratios[i]=row.ratio;
            } else if (!equal[i] || (linked && observed==ORBIT_OBSERVED)) return NULL;
            if (observed==ORBIT_OBSERVED)
                approximate=approximate || row.approximate;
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
        if (!mass_observations.has_values || mass_observations.has_ratio) {
            md_write(data,",");
            write_named_scalar(data,"惑星質量比",&mass);
        }
        if (mass_observations.has_values) {
            md_write(data,",\"惑星質量\":[");
            write_quantity(data,&mass_observations.values[0].value,mass_observations.values[0].unit);
            md_write(data,",");
            write_quantity(data,&mass_observations.values[1].value,mass_observations.values[1].unit);
            md_write(data,"]");
        }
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
    bool nominal=false;
    int direct=md_json_get(json,data,"惑星対恒星半径比");
    Scalar period,impact,size,boundary,scale,root,limit;
    if (!model_domain(model,condition && (full || !strcmp(condition,"かすめを含む")) &&
        true_member(json,data,"同じ主星") && true_member(json,data,"共面円軌道") &&
        true_member(json,data,"惑星質量は主星より十分小さい")) ||
        !lifetime_seconds(model,md_json_get(json,data,"基準周期"),&period) ||
        !model_number(model,md_json_get(json,data,"基準インパクトパラメータ"),&impact) ||
        !(model->orbital_quantities ?
          orbit_model_observed_ratio(model,direct,md_json_get(json,data,"惑星半径"),
                                    md_json_get(json,data,"主星半径"),false,&size,&nominal) :
          model_number(model,direct,&size)) ||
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
    if (nominal) orbit_nominal_evidence(model->proof);
    md_write(writer,",\"式\":\"P上限=P基準(b境界/b基準)^(3/2)\","
                    "\"境界の意味\":\"接触の極限。正の完全通過時間または遮蔽面積は上限より短い周期で成立。\",");
    write_named_scalar(writer,"境界インパクトパラメータ",&boundary);
    md_write(writer,",\"周期上限\":");
    write_quantity(writer,&limit,"unit.second");
    if (!exact) write_approximation(model,writer);
    return writer->ok && model->proof->ok;
}

static const char *choice_orbit_transit(ScienceSpan question,MdWriter *data,ChoiceMeasure *measure,
                                        bool orbital_quantities)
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
    if (!orbit_word(&request,"of") && orbital_quantities) (void)choice_token(&request,"の");
    ScienceSpan target,reference;
    ChoiceNumber impact,period,radius,sizes[2];
    if (!orbit_planet(&request,&target) ||
        orbit_named_value(question,"impact parameter","インパクトパラメータ","インパクトパラメータ",
                         NULL,&reference,&impact,orbital_quantities)!=ORBIT_OBSERVED ||
        blackbody_same_entity(target,reference) ||
        orbit_named_value(question,"orbital period","軌道周期","軌道周期",
                         &reference,NULL,&period,orbital_quantities)!=ORBIT_OBSERVED ||
        impact.dimension!=CHOICE_NUMBER || period.dimension!=CHOICE_TIME)
        return NULL;
    OrbitObservation ratio=orbit_named_value(question,"planet-to-star radius ratio","惑星対恒星半径比",
                                            "惑星対恒星半径比",&target,NULL,&radius,orbital_quantities);
    if (ratio==ORBIT_INCONSISTENT || (ratio==ORBIT_OBSERVED && radius.dimension!=CHOICE_NUMBER))
        return NULL;
    bool have_sizes=false;
    if (orbital_quantities) {
        OrbitObservation planet=orbit_named_value(question,"planet radius","惑星半径","半径",
                                                 &target,NULL,&sizes[0],true);
        OrbitObservation star=orbit_named_value(question,"stellar radius","主星半径","主星の半径",
                                               NULL,NULL,&sizes[1],true);
        if (star!=planet || planet==ORBIT_INCONSISTENT) return NULL;
        have_sizes=planet==ORBIT_OBSERVED;
        if (have_sizes) {
            Scalar measured;
            if (!orbit_choice_ratio(sizes,false,&measured) ||
                (ratio==ORBIT_OBSERVED && !scalar_equal(&radius.value,&measured))) return NULL;
        }
    }
    if (ratio==ORBIT_MISSING && !have_sizes) return NULL;
    md_write(data,"{\"モデル\":\"共面円軌道のトランジット上限\",\"同じ主星\":true,"
                  "\"共面円軌道\":true,\"惑星質量は主星より十分小さい\":true,\"通過条件\":");
    const char *condition=full ? "完全" : "かすめを含む";
    md_quote_n(data,condition,strlen(condition));
    md_write(data,",\"基準周期\":");
    write_quantity(data,&period.value,period.unit);
    md_write(data,",");
    write_named_scalar(data,"基準インパクトパラメータ",&impact.value);
    if (ratio==ORBIT_OBSERVED) {
        md_write(data,",");
        write_named_scalar(data,"惑星対恒星半径比",&radius.value);
    }
    if (have_sizes) {
        md_write(data,",\"惑星半径\":");
        write_quantity(data,&sizes[0].value,sizes[0].unit);
        md_write(data,",\"主星半径\":");
        write_quantity(data,&sizes[1].value,sizes[1].unit);
    }
    md_write(data,"}");
    if (!data->ok) return NULL;
    *measure=COMPARE_TIME;
    return "周期上限";
}

static bool orbit_binary_label(ScienceSpan *text,ScienceSpan *name,bool require_kind)
{
    ScienceSpan tail=*text;
    bool binary=orbit_word(&tail,"binary");
    bool named=binary || orbit_word(&tail,"system") ||
        choice_token(&tail,"連星系") || choice_token(&tail,"連星") || choice_token(&tail,"系");
    if (binary) (void)orbit_word(&tail,"system");
    if ((require_kind && !named) || !orbit_name(&tail,name)) return false;
    *text=tail;
    return true;
}

static OrbitObservation orbit_binary_order_at(ScienceSpan before,ScienceSpan tail,bool japanese,
                                             ScienceSpan names[2])
{
    (void)orbit_word(&tail,"of");
    ScienceSpan first=tail;
    if (orbit_binary_label(&tail,&names[0],false)) {
        bool directed=orbit_ratio_order(&tail);
        if (directed || orbit_quantity_join(&tail,true) || orbit_binary_label(&first,&names[0],true)) {
            return directed && orbit_binary_label(&tail,&names[1],false) &&
                   !blackbody_same_entity(names[0],names[1]) &&
                   (orbit_clause_end(tail,true) || choice_token(&tail,"を")) ?
                   ORBIT_OBSERVED : ORBIT_INCONSISTENT;
        }
    } else if (orbit_ratio_order(&first)) return ORBIT_INCONSISTENT;
    if (!japanese) return ORBIT_MISSING;
    for (const char *at=before.begin;at<before.end;++at) {
        if (at!=before.begin && choice_word(at[-1])) continue;
        ScienceSpan left={at,before.end};
        if (!orbit_binary_label(&left,&names[0],false)) continue;
        bool directed=orbit_ratio_order(&left);
        if ((!directed && !orbit_quantity_join(&left,true)) ||
            !orbit_binary_label(&left,&names[1],false) || !choice_token(&left,"の")) continue;
        (void)choice_token(&left,"総");
        (void)choice_token(&left,"全");
        if (choice_trim(left).begin==left.end)
            return directed && !blackbody_same_entity(names[0],names[1]) ? ORBIT_OBSERVED : ORBIT_INCONSISTENT;
    }
    return ORBIT_MISSING;
}

static bool orbit_binary_request(ScienceSpan question,ScienceSpan names[2],bool *claimed)
{
    bool found=false,unspecified=false;
    const char *start=question.begin;
    for (const char *at=question.begin;at<question.end;++at) {
        if (at!=question.begin && choice_word(at[-1])) continue;
        ScienceSpan tail={at,question.end};
        bool japanese=choice_prefix(tail,"質量比");
        if (!japanese && !choice_prefix(tail,"mass ratio")) continue;
        tail.begin+=strlen(japanese ? "質量比" : "mass ratio");
        if (tail.begin!=tail.end && choice_word(*tail.begin)) continue;
        ScienceSpan next[2];
        OrbitObservation request=orbit_binary_order_at((ScienceSpan){start,at},tail,japanese,next);
        start=tail.begin;
        at=start-1;
        if (request==ORBIT_MISSING && !found && !unspecified) {
            unspecified=true;
            continue;
        }
        *claimed=true;
        if (request!=ORBIT_OBSERVED || unspecified ||
            (found && (!blackbody_same_entity(names[0],next[0]) || !blackbody_same_entity(names[1],next[1]))))
            return false;
        names[0]=next[0];
        names[1]=next[1];
        found=true;
    }
    return found;
}

static bool orbit_binary_value_link(ScienceSpan *text)
{
    return orbit_relation_value(text) || choice_token(text,":") || choice_token(text,"：");
}

static bool orbit_binary_scope(ScienceSpan *text,ScienceSpan *label,
                               const ScienceSpan names[2],bool directed)
{
    ScienceSpan rest=*text,entity={0};
    if (!orbit_binary_label(&rest,&entity,true)) {
        rest=*text;
        if (!directed || !orbit_name(&rest,&entity) ||
            (!blackbody_same_entity(entity,names[0]) && !blackbody_same_entity(entity,names[1]))) return false;
    }
    if (!(choice_token(&rest,":") || choice_token(&rest,"：") || orbit_word(&rest,"has") ||
          choice_token(&rest,"'s") || choice_token(&rest,"’s") || choice_token(&rest,"の") ||
          choice_token(&rest,"は") || choice_token(&rest,",") || choice_token(&rest,";") ||
          choice_token(&rest,"；"))) return false;
    *text=rest;
    *label=entity;
    return true;
}

static bool orbit_binary_values(ScienceSpan *text,OrbitRole role,ChoiceNumber value[2],
                                const ScienceSpan names[2],bool directed)
{
    if (role!=ORBIT_PERIOD && role!=ORBIT_VELOCITY) return false;
    if (!choice_binary_number(text,&value[0])) return false;
    if (role==ORBIT_PERIOD) {
        if (value[0].dimension!=CHOICE_TIME) return false;
    } else {
        if (!orbit_quantity_join(text,true) || !choice_binary_number(text,&value[1]) ||
            value[1].dimension!=CHOICE_SPEED) return false;
        /* A unit at the end of a two-value list also applies to an unqualified first value. */
        if (value[0].dimension==CHOICE_NUMBER) {
            value[0].unit=value[1].unit;
            value[0].dimension=value[1].dimension;
        }
        if (value[0].dimension!=CHOICE_SPEED) return false;
    }
    ScienceSpan following=*text;
    for (const char *space=following.begin;space<following.end && choice_space(*space);++space)
        if (*space=='\n') return true;
    ScienceSpan next=following,unused;
    OrbitRole next_role=ORBIT_UNKNOWN;
    bool next_field=orbit_quantity_join(&next,true) &&
        (orbit_role_at(&next,&next_role,ORBIT_BINARY_ROLE_MASK) ||
         orbit_binary_scope(&next,&unused,names,directed));
    return orbit_clause_end(following,true) || choice_token(&following,"；") ||
           next_field;
}

static bool choice_binary_observations(ScienceSpan question,ChoiceNumber ordered[6],bool *claimed)
{
    *claimed=false;
    ScienceSpan names[2],scope={0};
    const bool directed=orbit_binary_request(question,names,claimed);
    unsigned seen=0;
    bool invalid=false;
    for (const char *at=question.begin;at<question.end;++at) {
        ScienceSpan tail={at,question.end},label;
        if ((*at=='.' && (at+1==question.end || !choice_digit(at[1]))) ||
            *at=='?' || *at=='!' || choice_prefix(tail,"。")) scope=(ScienceSpan){0};
        if (at!=question.begin && choice_word(at[-1])) continue;
        if (orbit_binary_scope(&tail,&label,names,directed)) {
            scope=label;
            *claimed=true;
            at=tail.begin-1;
            continue;
        }
        tail=(ScienceSpan){at,question.end};
        OrbitRole role=ORBIT_UNKNOWN;
        if (!orbit_role_at(&tail,&role,ORBIT_BINARY_ROLE_MASK)) {
            if (choice_digit(*at) || *at=='+' || *at=='-' || *at=='.') {
                ChoiceNumber unbound={0};
                if (choice_binary_number(&tail,&unbound) &&
                    (unbound.dimension==CHOICE_TIME || unbound.dimension==CHOICE_SPEED)) invalid=true;
            }
            continue;
        }
        label=scope;
        if (orbit_word(&tail,"of")) {
            ScienceSpan owned=tail,owner;
            if (orbit_binary_label(&owned,&owner,false) && orbit_binary_value_link(&owned)) {
                if (label.begin && !blackbody_same_entity(label,owner)) invalid=true;
                label=owner;
                tail=owned;
                *claimed=true;
            }
        }
        (void)orbit_binary_value_link(&tail);
        ChoiceNumber value[2]={{0}};
        if (!orbit_binary_values(&tail,role,value,names,directed) || !label.begin || !directed) {
            invalid=true;
            continue;
        }
        at=tail.begin-1;
        size_t group=blackbody_same_entity(label,names[0]) ? 0u : 1u;
        if (!blackbody_same_entity(label,names[group])) {
            invalid=true;
            continue;
        }
        unsigned field=role==ORBIT_PERIOD ? 0u : 1u;
        unsigned member=1u << (2u*group+field);
        if (seen&member) invalid=true;
        seen|=member;
        if (role==ORBIT_PERIOD) ordered[group]=value[0];
        else {
            ordered[2u+2u*group]=value[0];
            ordered[3u+2u*group]=value[1];
        }
    }
    return directed && !invalid && seen==15u;
}

#endif
