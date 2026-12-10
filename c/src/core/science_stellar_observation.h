#ifndef MD_SCIENCE_STELLAR_OBSERVATION_H
#define MD_SCIENCE_STELLAR_OBSERVATION_H

static bool parallax_distribution_model(Model *model,int data,MdWriter *writer)
{
    const MdJson *json=model->input;
    const char *direction=string_at(json,md_json_get(json,data,"変換"));
    int power_node=md_json_get(json,data,"入力指数");
    bool forward=direction && !strcmp(direction,"距離から視差");
    if (!direction || (!forward && strcmp(direction,"視差から距離")) ||
        !model_shape(model,data,MD_JSON_OBJECT,power_node>=0 ? 3u : 5u))
        return model_stop(model,"SCIENCE_INPUT_INVALID");
    Scalar power;
    long exponent;
    if (power_node>=0) {
        if (!model_number(model,power_node,&power)) return false;
    } else {
        if (!model_domain(model,forward && true_member(json,data,"空間密度が一様") &&
            true_member(json,data,"距離によらず一定の立体角") &&
            true_member(json,data,"距離による選択なし"))) return false;
        power=(Scalar){"2"};
    }
    if (!model_domain(model,bounded_integer(&power,&exponent))) return false;
    Scalar mapped;
    (void)snprintf(mapped.text,sizeof mapped.text,"%ld",-exponent-2);
    const char *var=forward ? "p" : "r";
    char formula[48];
    (void)snprintf(formula,sizeof formula,"%s^(%ld)",var,-exponent-2);
    md_write(model->proof,"{\"出所\":\"https://arxiv.org/abs/1507.02105\","
                          "\"箇所\":\"幾何学視差と一定の体積密度。第6節および脚注3\","
                          "\"根拠\":\"p=a/r。確率密度の変数変換は絶対値付きヤコビアンを掛ける。\"}");
    md_write(writer,",\"適用範囲\":\"正の真の幾何学視差と距離、元のべき則が成立する範囲。"
                    "観測誤差を含む距離推定や全域の正規化は含まない。\",");
    write_named_scalar(writer,"指数",&mapped);
    md_write(writer,forward ? ",\"出力変数\":\"視差\",\"ヤコビアン\":\"|dr/dp|=a/p²\"" :
                               ",\"出力変数\":\"距離\",\"ヤコビアン\":\"|dp/dr|=a/r²\"");
    md_write(writer,",\"式比較\":{\"記号\":[");
    md_quote_n(writer,var,strlen(var));
    md_write(writer,"],\"正値\":[");
    md_quote_n(writer,var,strlen(var));
    md_write(writer,forward ? "],\"略記\":{\"plx\":\"p\",\"parallax\":\"p\"}," :
                               "],\"略記\":{\"distance\":\"r\"},");
    md_write(writer,"\"成分\":[{\"変数\":");
    md_quote_n(writer,var,strlen(var));
    md_write(writer,",\"式\":");
    md_quote_n(writer,formula,strlen(formula));
    md_write(writer,"}]}");
    return writer->ok && model->proof->ok;
}

static bool starspot_dimming_model(Model *model,int data,MdWriter *writer)
{
    const MdJson *json=model->input;
    int spot=md_json_get(json,data,"黒点温度K");
    int cooler=md_json_get(json,data,"黒点の温度低下K");
    const char *request=string_at(json,md_json_get(json,data,"求める量"));
    bool radius=request && !strcmp(request,"等価半径比");
    if (!model_shape(model,data,MD_JSON_OBJECT,6u) || (spot>=0)==(cooler>=0) ||
        !request || (!radius && strcmp(request,"減光深さ")))
        return model_stop(model,"SCIENCE_INPUT_INVALID");
    if (!model_domain(model,true_member(json,data,"一様黒体の全波長光束"))) return false;
    Scalar unspotted,spotted,fraction,ratio,fourth,depth;
    if (!model_number(model,md_json_get(json,data,"非黒点温度K"),&unspotted) ||
        !model_number(model,md_json_get(json,data,"投影充填率"),&fraction) ||
        !model_number(model,spot>=0 ? spot : cooler,&spotted)) return false;
    if (cooler>=0 && (!model_domain(model,spotted.text[0]!='-') ||
        !scalar_op(&spotted,&unspotted,&spotted,MD_MATH_SUBTRACT))) return false;
    if (!model_domain(model,scalar_positive(&unspotted) && scalar_positive(&spotted) &&
                           fraction.text[0]!='-') ||
        !scalar_op(&ratio,&spotted,&unspotted,MD_MATH_DIVIDE) ||
        !scalar_power(&fourth,&ratio,4) ||
        !scalar_op(&fourth,&one,&fourth,MD_MATH_SUBTRACT) ||
        !scalar_op(&depth,&one,&fraction,MD_MATH_SUBTRACT) ||
        !model_domain(model,fourth.text[0]!='-' && depth.text[0]!='-') ||
        !scalar_op(&depth,&fraction,&fourth,MD_MATH_MULTIPLY)) return false;
    md_write(model->proof,"{\"出所\":\"https://openstax.org/books/university-physics-volume-3/pages/6-1-blackbody-radiation\","
                          "\"箇所\":\"6.1 Stefan–Boltzmann law\"},"
                          "{\"出所\":\"https://astro.unl.edu/newRTs/Transits/background/Transit1.html\","
                          "\"箇所\":\"Transit Depths and Light Curves\"}");
    md_write(writer,",\"基準\":\"黒点なしの同じ恒星。黒点と非黒点部は各々一様な黒体面輝度。\","
                    "\"式\":\"δ=f投影[1−(T黒点/T非黒点)^4]。等価半径比は√δ。\",");
    write_named_scalar(writer,"減光深さ",&depth);
    if (radius) {
        double decimal;
        Scalar approximate;
        if (!scalar_to_double(&depth,&decimal) || (!decimal && !scalar_equal(&depth,&zero)) ||
            !scalar_from_double(sqrt(decimal),&approximate)) return false;
        md_write(writer,",");
        write_named_scalar(writer,"等価半径比",&approximate);
        write_approximation(model,writer);
    }
    return writer->ok && model->proof->ok;
}

static bool parallax_variable(ScienceSpan *span,bool distance)
{
    return distance ? (choice_token(span,"distance") || choice_token(span,"r")) :
           (choice_token(span,"parallax") || choice_token(span,"plx") || choice_token(span,"p"));
}

/* Parse the single power supplied for the input density. */
static bool parallax_monomial(ScienceSpan span,bool distance,Scalar *power)
{
    spin_math_space(&span);
    bool fraction=choice_token(&span,"\\frac") || choice_token(&span,"\\tfrac") ||
                  choice_token(&span,"\\dfrac");
    if (fraction && (!choice_token(&span,"{") || !choice_token(&span,"1") ||
                     !choice_token(&span,"}") || !choice_token(&span,"{"))) return false;
    bool reciprocal=fraction || (choice_token(&span,"1") && choice_token(&span,"/"));
    bool group=choice_token(&span,"(");
    if (!parallax_variable(&span,distance)) return false;
    if (choice_token(&span,"^")) {
        bool braces=choice_token(&span,"{");
        bool parens=!braces && choice_token(&span,"(");
        bool negative=choice_token(&span,"−");
        long integral;
        if (!choice_scalar(&span,power) || !bounded_integer(power,&integral) ||
            (braces && !choice_token(&span,"}")) || (parens && !choice_token(&span,")"))) return false;
        if (negative) {
            if (integral<0) return false;
            scalar_negative(power);
        }
    } else *power=one;
    if ((group && !choice_token(&span,")")) || (fraction && !choice_token(&span,"}"))) return false;
    if (!spin_suffix(span) && !choice_prefix(span,"に比例") && !choice_prefix(span,"とする"))
        return false;
    if (reciprocal) scalar_negative(power);
    return true;
}

static bool parallax_input_power(ScienceSpan question,bool distance,Scalar *power,bool *found)
{
    static const char *const names[][4]={
        {"parallax distribution","parallax density","varies with parallax as","視差分布"},
        {"distance distribution","distance density","varies with distance as","距離分布"}
    };
    const char *const *aliases=names[distance ? 1u : 0u];
    *found=false;
    for (size_t i=0;i<sizeof names[0]/sizeof *names[0];++i) {
        const char *at=choice_phrase(question,aliases[i]);
        if (!at) continue;
        ScienceSpan value={at+strlen(aliases[i]),question.end};
        if (i<2u && !choice_token(&value,"is proportional to") && !choice_token(&value,"proportional to") &&
            !choice_token(&value,"scales as") && !choice_token(&value,"∝") && !choice_token(&value,"=")) continue;
        bool nominal=i==3u && (choice_token(&value,"が") || choice_token(&value,"は"));
        if (i==3u && !nominal && !choice_token(&value,"∝") && !choice_token(&value,"=")) continue;
        Scalar exponent;
        if (!parallax_monomial(value,distance,&exponent)) {
            if (nominal && (choice_prefix(value,"どれ") || choice_prefix(value,"どう") ||
                            choice_prefix(value,"どの") || choice_prefix(value,"何"))) continue;
            return false;
        }
        if (*found && !scalar_equal(power,&exponent)) return false;
        *power=exponent;
        *found=true;
    }
    const char *label=distance ? "uniform in distance" : "uniform in parallax";
    if (premise_presence(question,label,NULL)==PREMISE_AFFIRMED) {
        if (*found && !scalar_equal(power,&zero)) return false;
        *power=zero;
        *found=true;
    }
    return true;
}

static const char *choice_parallax_distribution(ScienceSpan question,MdWriter *data,ChoiceMeasure *measure)
{
    if ((!choice_phrase(question,"parallax") && !choice_phrase(question,"plx") &&
         !choice_phrase(question,"視差")) ||
        (!choice_phrase(question,"distribution") && !choice_phrase(question,"density") &&
         !choice_phrase(question,"分布"))) return NULL;
    bool forward=choice_phrase(question,"distance to parallax") || choice_phrase(question,"距離から視差") ||
                 choice_phrase(question,"distribution of parallax") ||
                 choice_phrase(question,"find the parallax distribution");
    bool reverse=choice_phrase(question,"parallax to distance") || choice_phrase(question,"視差から距離") ||
                 choice_phrase(question,"distribution of distance") ||
                 choice_phrase(question,"find the distance distribution");
    Scalar distance,parallax;
    bool has_distance,has_parallax;
    if (!parallax_input_power(question,true,&distance,&has_distance) ||
        !parallax_input_power(question,false,&parallax,&has_parallax) ||
        (has_distance && has_parallax)) return NULL;
    if (!forward && !reverse) {
        if (has_parallax) reverse=choice_phrase(question,"distance") || choice_phrase(question,"距離");
        else if (choice_phrase(question,"parallax distribution") || choice_phrase(question,"視差分布")) forward=true;
    }
    if (forward==reverse || (forward && has_parallax) || (reverse && !has_parallax)) return NULL;
    bool given=reverse || has_distance;
    if (!given) {
        bool uniform=(premise_presence(question,"uniform space density",NULL) |
                      premise_presence(question,"uniform spatial density",NULL) |
                      premise_presence(question,"一様な空間密度",NULL))==PREMISE_AFFIRMED;
        bool geometry=(premise_presence(question,"fixed solid angle",NULL) |
                       premise_presence(question,"固定立体角",NULL) |
                       premise_presence(question,"all directions",NULL))==PREMISE_AFFIRMED;
        bool complete=(premise_presence(question,"complete sample",NULL) |
                       premise_presence(question,"no selection effects",NULL) |
                       premise_presence(question,"距離による選択なし",NULL))==PREMISE_AFFIRMED;
        if (!uniform || !geometry || !complete) return NULL;
    }
    md_write(data,"{\"モデル\":\"視差距離分布変換\",\"変換\":");
    const char *kind=forward ? "距離から視差" : "視差から距離";
    md_quote_n(data,kind,strlen(kind));
    if (given) {
        md_write(data,",");
        write_named_scalar(data,"入力指数",forward ? &distance : &parallax);
    } else md_write(data,",\"空間密度が一様\":true,\"距離によらず一定の立体角\":true,\"距離による選択なし\":true");
    md_write(data,"}");
    if (choice_phrase(question,"exponent") || choice_phrase(question,"指数")) {
        *measure=COMPARE_SCALAR;
        return "指数";
    }
    *measure=COMPARE_FORMULA;
    return "式比較";
}

static const ChoiceNumber *stellar_labeled_value(ScienceSpan question,const ChoiceNumber *numbers,size_t count,
                                               const char *const *labels,size_t labels_count,ChoiceDimension dimension)
{
    const ChoiceNumber *found=NULL;
    for (size_t i=0;i<count;++i) {
        const ChoiceNumber *value=&numbers[i];
        ScienceSpan prefix={i ? numbers[i-1u].end : question.begin,value->begin};
        unsigned claims=0;
        for (size_t j=0;j<labels_count;++j) claims|=premise_presence(prefix,labels[j],NULL);
        if (claims!=PREMISE_AFFIRMED) continue;
        if (found || (value->dimension!=dimension &&
            (dimension!=CHOICE_PERCENT || value->dimension!=CHOICE_NUMBER))) return NULL;
        found=value;
    }
    return found;
}

static const char *choice_starspot(ScienceSpan question,MdWriter *data,ChoiceMeasure *measure,ChoiceNumber *numbers)
{
    if ((!choice_phrase(question,"starspot") && !choice_phrase(question,"star spot") &&
         !choice_phrase(question,"spot") && !choice_phrase(question,"黒点")) ||
        (premise_presence(question,"bolometric",NULL) |
         premise_presence(question,"all wavelengths",NULL) |
         premise_presence(question,"全波長",NULL))!=PREMISE_AFFIRMED ||
        (premise_presence(question,"blackbody",NULL) |
         premise_presence(question,"blackbodies",NULL) |
         premise_presence(question,"black body",NULL) |
         premise_presence(question,"黒体",NULL))!=PREMISE_AFFIRMED ||
        premise_presence(question,"include limb darkening",NULL)==PREMISE_AFFIRMED ||
        premise_presence(question,"周縁減光を含める",NULL)==PREMISE_AFFIRMED) return NULL;
    bool radius=choice_phrase(question,"radius ratio") || choice_phrase(question,"半径比");
    if (!radius && !choice_phrase(question,"transit depth") && !choice_phrase(question,"flux deficit") &&
        !choice_phrase(question,"減光深さ")) return NULL;
    const size_t count=choice_observations(question,numbers);
    static const char *const filling[]={"projected filling factor","projected disk fraction",
                                        "fraction of the projected disk","投影充填率"};
    static const char *const ambient[]={"unspotted temperature","unspotted photosphere temperature",
                                       "temperature of the unspotted photosphere","非黒点温度"};
    static const char *const spot[]={"spot temperature","temperature of the spot","黒点温度"};
    static const char *const cooler[]={"temperature decrease of the spot","spot is cooler by",
                                      "黒点の温度低下"};
    const ChoiceNumber *coverage=stellar_labeled_value(question,numbers,count,filling,
                                sizeof filling/sizeof *filling,CHOICE_PERCENT);
    const ChoiceNumber *unspotted=stellar_labeled_value(question,numbers,count,ambient,
                                 sizeof ambient/sizeof *ambient,CHOICE_TEMPERATURE);
    const ChoiceNumber *spotted=stellar_labeled_value(question,numbers,count,spot,
                                sizeof spot/sizeof *spot,CHOICE_TEMPERATURE);
    const ChoiceNumber *difference=stellar_labeled_value(question,numbers,count,cooler,
                                   sizeof cooler/sizeof *cooler,CHOICE_TEMPERATURE);
    if (!coverage || !unspotted || (spotted!=NULL)==(difference!=NULL)) return NULL;
    const ChoiceNumber *cool=spotted ? spotted : difference;
    if (!unspotted->unit || strcmp(unspotted->unit,"unit.kelvin") ||
        !cool->unit || strcmp(cool->unit,"unit.kelvin")) return NULL;
    Scalar fraction=coverage->value;
    if (coverage->dimension==CHOICE_PERCENT) {
        const Scalar hundred={"100"};
        if (!scalar_op(&fraction,&fraction,&hundred,MD_MATH_DIVIDE)) return NULL;
    }
    md_write(data,"{\"モデル\":\"黒点による減光\",\"一様黒体の全波長光束\":true,\"求める量\":");
    const char *mode=radius ? "等価半径比" : "減光深さ";
    md_quote_n(data,mode,strlen(mode));
    md_write(data,",");
    write_named_scalar(data,"非黒点温度K",&unspotted->value);
    md_write(data,",");
    write_named_scalar(data,spotted ? "黒点温度K" : "黒点の温度低下K",&cool->value);
    md_write(data,",");
    write_named_scalar(data,"投影充填率",&fraction);
    md_write(data,"}");
    *measure=COMPARE_DISPLAYED_PROBABILITY;
    return mode;
}


enum { ABUNDANCE_EDGE_LIMIT=16, ABUNDANCE_ELEMENT_LIMIT=2*ABUNDANCE_EDGE_LIMIT+2 };
typedef enum { ABUNDANCE_TARGET,ABUNDANCE_REFERENCE,ABUNDANCE_DELTA,ABUNDANCE_FRAME_COUNT } AbundanceFrame;

static const char *const abundance_frames[]={"対象","参照","差"};

typedef struct {
    size_t numerator,denominator;
    AbundanceFrame frame;
    Scalar value;
} AbundanceEdge;

typedef struct {
    const char *names[ABUNDANCE_ELEMENT_LIMIT];
    size_t count;
    AbundanceEdge edges[ABUNDANCE_EDGE_LIMIT];
    size_t used;
    Scalar potential[ABUNDANCE_ELEMENT_LIMIT];
} AbundanceSystem;

static bool abundance_atom(const char *name,size_t length)
{
    return name && (length==1u || length==2u) && name[0]>='A' && name[0]<='Z' &&
           (length==1u || (name[1]>='a' && name[1]<='z'));
}

static bool abundance_index(Model *model,AbundanceSystem *system,int data,const char *key,size_t *index)
{
    const char *name=string_at(model->input,md_json_get(model->input,data,key));
    if (!name || !abundance_atom(name,strlen(name))) return model_stop(model,"SCIENCE_INPUT_INVALID");
    size_t at=0;
    while (at<system->count && strcmp(name,system->names[at])) ++at;
    if (at==system->count) {
        if (at==ABUNDANCE_ELEMENT_LIMIT) return model_stop(model,"SCIENCE_RESOURCE_LIMIT");
        system->names[system->count++]=name;
    }
    *index=at;
    return true;
}

static bool abundance_observation(Model *model,AbundanceSystem *system,int data)
{
    const MdJson *json=model->input;
    const char *frame=string_at(json,md_json_get(json,data,"枠"));
    const char *unit=string_at(json,md_json_get(json,data,"尺度"));
    if (!model_shape(model,data,MD_JSON_OBJECT,5u) || !frame || !unit)
        return model_stop(model,"SCIENCE_INPUT_INVALID");
    size_t role=0;
    while (role<ABUNDANCE_FRAME_COUNT && strcmp(frame,abundance_frames[role])) ++role;
    if (role==ABUNDANCE_FRAME_COUNT || strcmp(unit,role==ABUNDANCE_DELTA ? "dex" : "常用対数"))
        return model_stop(model,"SCIENCE_ABUNDANCE_SCALE_MISMATCH");
    AbundanceEdge *edge=&system->edges[system->used++];
    edge->frame=(AbundanceFrame)role;
    return abundance_index(model,system,data,"分子",&edge->numerator) &&
           abundance_index(model,system,data,"分母",&edge->denominator) &&
           model_number(model,md_json_get(json,data,"値"),&edge->value);
}

/* Recover relative potentials from a common denominator and verify every
   encountered redundant relation. A missing path remains unresolved. */
static bool abundance_offset(Model *model,AbundanceSystem *system,AbundanceFrame frame,
                             size_t numerator,size_t denominator,Scalar *offset,bool *known)
{
    bool seen[ABUNDANCE_ELEMENT_LIMIT]={0};
    size_t queue[ABUNDANCE_ELEMENT_LIMIT],size=1u;
    queue[0]=denominator;
    system->potential[denominator]=zero;
    seen[denominator]=true;
    for (size_t at=0;at<size;++at) {
        size_t source=queue[at];
        for (size_t i=0;i<system->used;++i) {
            const AbundanceEdge *edge=&system->edges[i];
            if (edge->frame!=frame || (edge->numerator!=source && edge->denominator!=source)) continue;
            bool forward=edge->denominator==source;
            size_t adjacent=forward ? edge->numerator : edge->denominator;
            Scalar projected;
            if (!scalar_op(&projected,&system->potential[source],&edge->value,
                           forward ? MD_MATH_ADD : MD_MATH_SUBTRACT)) return false;
            if (seen[adjacent]) {
                if (!scalar_equal(&projected,&system->potential[adjacent]))
                    return model_stop(model,"SCIENCE_ABUNDANCE_CONFLICTING");
            } else {
                system->potential[adjacent]=projected;
                seen[adjacent]=true;
                queue[size++]=adjacent;
            }
        }
    }
    *known=seen[numerator];
    if (*known) *offset=system->potential[numerator];
    return true;
}

static bool abundance_complete(Model *model,Scalar results[ABUNDANCE_FRAME_COUNT],
                               bool found[ABUNDANCE_FRAME_COUNT],AbundanceFrame required)
{
    const size_t known=(size_t)found[0]+(size_t)found[1]+(size_t)found[2];
    if (known<2u) return found[required] || model_stop(model,"SCIENCE_ABUNDANCE_PATH_UNRESOLVED");
    Scalar answer;
    if (found[ABUNDANCE_TARGET] && found[ABUNDANCE_REFERENCE]) {
        if (!scalar_op(&answer,&results[ABUNDANCE_TARGET],&results[ABUNDANCE_REFERENCE],MD_MATH_SUBTRACT))
            return false;
        if (found[ABUNDANCE_DELTA] && !scalar_equal(&answer,&results[ABUNDANCE_DELTA]))
            return model_stop(model,"SCIENCE_ABUNDANCE_CONFLICTING");
        results[ABUNDANCE_DELTA]=answer;
    } else if (found[ABUNDANCE_TARGET]) {
        if (!scalar_op(&results[ABUNDANCE_REFERENCE],&results[ABUNDANCE_TARGET],&results[ABUNDANCE_DELTA],
                       MD_MATH_SUBTRACT)) return false;
    } else if (!scalar_op(&results[ABUNDANCE_TARGET],&results[ABUNDANCE_REFERENCE],&results[ABUNDANCE_DELTA],
                          MD_MATH_ADD)) return false;
    return true;
}

static bool stellar_abundance_ratio(Model *model,int data,MdWriter *writer)
{
    const MdJson *json=model->input;
    const char *target=string_at(json,md_json_get(json,data,"対象系"));
    const char *reference=string_at(json,md_json_get(json,data,"参照系"));
    const char *frame=string_at(json,md_json_get(json,data,"出力枠"));
    const char *scale=string_at(json,md_json_get(json,data,"出力尺度"));
    int observations=md_json_get(json,data,"観測");
    if (!model_shape(model,data,MD_JSON_OBJECT,8u) || !target || !reference || !frame || !scale ||
        !node_kind(json,observations,MD_JSON_ARRAY) || !size_of(json,observations))
        return model_stop(model,"SCIENCE_INPUT_INVALID");
    if (!strcmp(target,reference)) return model_stop(model,"SCIENCE_ABUNDANCE_FRAME_MISMATCH");
    size_t required=0;
    while (required<ABUNDANCE_FRAME_COUNT && strcmp(frame,abundance_frames[required])) ++required;
    bool linear=!strcmp(scale,"個数比");
    if (required==ABUNDANCE_FRAME_COUNT ||
        (!linear && strcmp(scale,required==ABUNDANCE_DELTA ? "dex" : "常用対数")))
        return model_stop(model,"SCIENCE_ABUNDANCE_SCALE_MISMATCH");
    if (size_of(json,observations)>ABUNDANCE_EDGE_LIMIT) return model_stop(model,"SCIENCE_RESOURCE_LIMIT");
    AbundanceSystem *system=calloc(1,sizeof *system);
    if (!system) return model_stop(model,"SCIENCE_MEMORY_UNAVAILABLE");
    size_t numerator=0,denominator=0;
    bool ok=abundance_index(model,system,data,"分子",&numerator) &&
            abundance_index(model,system,data,"分母",&denominator);
    for (int row=json->nodes[observations].child;row>=0 && ok;row=json->nodes[row].next)
        ok=abundance_observation(model,system,row);
    bool found[ABUNDANCE_FRAME_COUNT];
    Scalar results[ABUNDANCE_FRAME_COUNT];
    for (size_t i=0;i<ABUNDANCE_FRAME_COUNT && ok;++i)
        ok=abundance_offset(model,system,(AbundanceFrame)i,numerator,denominator,&results[i],&found[i]);
    free(system);
    if (!ok || !abundance_complete(model,results,found,(AbundanceFrame)required)) return false;

    md_write(model->proof,"{\"出所\":\"https://www.sdss4.org/dr15/irspec/aspcap/\","
                          "\"箇所\":\"The APOGEE abundance scale\","
                          "\"根拠\":\"dex差は対象系の常用対数比から同じ参照系の常用対数比を引いた量。"
                          "同じ枠では比の対数を連結する。\"}");
    md_write(writer,",\"出力枠\":");
    md_quote_n(writer,frame,strlen(frame));
    md_write(writer,",\"出力尺度\":");
    md_quote_n(writer,scale,strlen(scale));
    const char *num=string_at(json,md_json_get(json,data,"分子"));
    const char *den=string_at(json,md_json_get(json,data,"分母"));
    md_write(writer,",\"分子\":");
    md_quote_n(writer,num,strlen(num));
    md_write(writer,",\"分母\":");
    md_quote_n(writer,den,strlen(den));
    md_write(writer,",\"系の順序\":[");
    md_quote_n(writer,target,strlen(target));
    md_write(writer,",");
    md_quote_n(writer,reference,strlen(reference));
    md_write(writer,"],");
    write_named_scalar(writer,"対数比",&results[required]);
    if (linear) {
        const Scalar ten={"10"};
        Scalar ratio;
        long integral;
        if (bounded_integer(&results[required],&integral)) {
            if (!scalar_power(&ratio,&ten,integral)) return false;
        } else {
            double exponent;
            if (!scalar_to_double(&results[required],&exponent) ||
                !scalar_from_double(pow(10.0,exponent),&ratio) || !scalar_positive(&ratio)) return false;
            write_approximation(model,writer);
        }
        md_write(writer,",");
        write_named_scalar(writer,"個数比",&ratio);
    }
    return writer->ok && model->proof->ok;
}

typedef enum { ABUNDANCE_RAW, ABUNDANCE_LOG, ABUNDANCE_BRACKET } AbundanceNotation;

typedef struct {
    ScienceSpan numerator,denominator;
    AbundanceNotation notation;
} AbundanceRatio;

static bool abundance_element(ScienceSpan *text,bool counts,ScienceSpan *symbol)
{
    *text=choice_trim(*text);
    bool wrapper=choice_token(text,"\\mathrm");
    bool braces=choice_token(text,"{");
    if (wrapper && !braces) return false;
    *text=choice_trim(*text);
    bool index=false;
    if (counts && text->end-text->begin>1 && (*text->begin=='N' || *text->begin=='n') &&
        (text->begin[1]=='_' || (text->begin[1]>='A' && text->begin[1]<='Z'))) {
        ++text->begin;
        if (choice_token(text,"_")) index=choice_token(text,"{");
    }
    bool nested=choice_token(text,"\\mathrm");
    if (nested && !choice_token(text,"{")) return false;
    const char *start=choice_trim(*text).begin,*end=start;
    if (end!=text->end && *end>='A' && *end<='Z') ++end;
    if (end!=start && end!=text->end && *end>='a' && *end<='z') ++end;
    if (!abundance_atom(start,(size_t)(end-start)) || (end!=text->end && choice_word(*end))) return false;
    *symbol=(ScienceSpan){start,end};
    text->begin=end;
    return (!nested || choice_token(text,"}")) && (!index || choice_token(text,"}")) &&
           (!braces || choice_token(text,"}"));
}

static bool abundance_ratio(ScienceSpan *text,AbundanceRatio *ratio)
{
    spin_math_space(text);
    bool bracket=choice_token(text,"[");
    bool log10=!bracket && (choice_token(text,"\\log_{10}") || choice_token(text,"log_{10}") ||
                           choice_token(text,"\\log10") || choice_token(text,"log10"));
    if (log10) {
        spin_math_space(text);
        if (!choice_token(text,"(")) return false;
    }
    if (!abundance_element(text,!bracket,&ratio->numerator) || !choice_token(text,"/") ||
        !abundance_element(text,!bracket,&ratio->denominator)) return false;
    spin_math_space(text);
    ratio->notation=bracket ? ABUNDANCE_BRACKET : log10 ? ABUNDANCE_LOG : ABUNDANCE_RAW;
    return (!bracket || choice_token(text,"]")) && (!log10 || choice_token(text,")"));
}

static int abundance_clause_frame(ScienceSpan span,int fallback)
{
    static const char *const target[]={"target star","for the star","in the star","対象星","恒星の"};
    static const char *const reference[]={"the Sun","solar","太陽"};
    unsigned first=0,second=0;
    for (size_t i=0;i<sizeof target/sizeof *target;++i) first|=premise_presence(span,target[i],NULL);
    for (size_t i=0;i<sizeof reference/sizeof *reference;++i)
        second|=premise_presence(span,reference[i],NULL);
    if (first==PREMISE_AFFIRMED && !second) return ABUNDANCE_TARGET;
    if (second==PREMISE_AFFIRMED && !first) return ABUNDANCE_REFERENCE;
    return (first || second) ? -1 : fallback;
}

static const char *abundance_sentence_start(ScienceSpan source)
{
    const char *start=source.begin;
    for (const char *at=source.begin;at<source.end;++at) {
        if ((*at=='.' && (at+1==source.end || !choice_digit(at[1]))) || *at==';' || *at=='\n')
            start=at+1;
        else if (choice_prefix((ScienceSpan){at,source.end},"。") ||
                 choice_prefix((ScienceSpan){at,source.end},"；")) {
            at+=strlen("。")-1u;
            start=at+1;
        }
    }
    return start;
}

static void abundance_write_pair(MdWriter *data,const AbundanceRatio *ratio)
{
    md_write(data,",\"分子\":");
    md_quote_n(data,ratio->numerator.begin,(size_t)(ratio->numerator.end-ratio->numerator.begin));
    md_write(data,",\"分母\":");
    md_quote_n(data,ratio->denominator.begin,(size_t)(ratio->denominator.end-ratio->denominator.begin));
}

static bool abundance_natural_observations(ScienceSpan source,MdWriter *writer)
{
    int inherited=-1;
    const char *previous=source.begin;
    size_t count=0;
    for (const char *at=source.begin;at<source.end;++at) {
        if (at!=source.begin && choice_word(at[-1])) continue;
        ScienceSpan input={at,source.end};
        AbundanceRatio ratio;
        if (!abundance_ratio(&input,&ratio) || ratio.notation==ABUNDANCE_RAW ||
            !choice_token(&input,"=")) continue;
        bool negative=choice_token(&input,"−");
        Scalar value;
        if (!choice_scalar(&input,&value) || (negative && value.text[0]=='-') ||
            count==ABUNDANCE_EDGE_LIMIT) return false;
        if (negative) scalar_negative(&value);
        const char *scope=abundance_sentence_start((ScienceSpan){previous,at});
        if (scope!=previous) inherited=-1;
        ScienceSpan prefix={scope,at};
        int frame=abundance_clause_frame(prefix,inherited);
        if (ratio.notation==ABUNDANCE_BRACKET) {
            if (choice_token(&input,"dex")) {
                if (input.begin!=input.end && choice_word(*input.begin)) return false;
            } else if (input.begin!=input.end && choice_word(*input.begin) &&
                       !choice_prefix(input,"and")) return false;
            if (choice_phrase(prefix,"in the Sun") || choice_phrase(prefix,"for the Sun") ||
                choice_phrase(prefix,"太陽では")) return false;
            frame=ABUNDANCE_DELTA;
        } else {
            ScienceSpan suffix=choice_trim(input);
            if (choice_token(&suffix,"in the Sun") || choice_token(&suffix,"for the Sun") ||
                choice_token(&suffix,"は太陽")) {
                if (frame==ABUNDANCE_TARGET) return false;
                frame=ABUNDANCE_REFERENCE;
                input=suffix;
            } else if (choice_token(&suffix,"in the target star") ||
                       choice_token(&suffix,"for the target star") || choice_token(&suffix,"は対象星")) {
                if (frame==ABUNDANCE_REFERENCE) return false;
                frame=ABUNDANCE_TARGET;
                input=suffix;
            }
            if (frame<0) return false;
            inherited=frame;
        }
        if (count++) md_write(writer,",");
        md_write(writer,"{\"枠\":");
        md_quote_n(writer,abundance_frames[frame],strlen(abundance_frames[frame]));
        md_write(writer,frame==ABUNDANCE_DELTA ? ",\"尺度\":\"dex\"" : ",\"尺度\":\"常用対数\"");
        abundance_write_pair(writer,&ratio);
        md_write(writer,",");
        write_named_scalar(writer,"値",&value);
        md_write(writer,"}");
        previous=input.begin;
        at=input.begin-1;
    }
    return count && writer->ok;
}

static const char *choice_stellar_abundance(ScienceSpan question,MdWriter *data,ChoiceMeasure *measure)
{
    if ((!choice_phrase(question,"elemental abundances") && !choice_phrase(question,"elemental abundance") &&
         !choice_phrase(question,"元素存在量")) ||
        (!choice_phrase(question,"solar reference") && !choice_phrase(question,"the Sun") &&
         !choice_phrase(question,"solar abundances") && !choice_phrase(question,"太陽")) ||
        choice_phrase(question,"reference star") || choice_phrase(question,"別の参照") ||
        choice_phrase(question,"natural logarithm") || choice_phrase(question,"ln") ||
        choice_phrase(question,"自然対数")) return NULL;
    ScienceSpan sentence=choice_trim(question);
    if (sentence.begin!=sentence.end &&
        (sentence.end[-1]=='.' || sentence.end[-1]=='?' || sentence.end[-1]=='!')) --sentence.end;
    if ((size_t)(sentence.end-sentence.begin)>=strlen("。") &&
        (!memcmp(sentence.end-strlen("。"),"。",strlen("。")) ||
         !memcmp(sentence.end-strlen("？"),"？",strlen("？")))) sentence.end-=strlen("。");
    ScienceSpan request={abundance_sentence_start(sentence),sentence.end};
    const char *ask=choice_phrase(request,"what");
    if (!ask) ask=choice_phrase(request,"find");
    if (!ask) ask=choice_phrase(request,"calculate");
    if (ask) request.begin=ask;
    if (request.begin==request.end) return NULL;
    AbundanceRatio ratio={0};
    bool seen=false;
    for (const char *at=request.begin;at<request.end;++at) {
        if (at!=request.begin && choice_word(at[-1])) continue;
        ScienceSpan pending={at,request.end};
        if (!abundance_ratio(&pending,&ratio)) continue;
        if (!choice_token(&pending,"=")) seen=true;
        if (seen) break;
    }
    if (!seen) return NULL;
    bool linear=ratio.notation==ABUNDANCE_RAW;
    int frame=ratio.notation==ABUNDANCE_BRACKET ? ABUNDANCE_DELTA : abundance_clause_frame(request,-1);
    if (linear) {
        if (!choice_phrase(request,"number ratio") && !choice_phrase(request,"個数比")) return NULL;
        if (choice_phrase(request,"relative to the Sun") || choice_phrase(request,"太陽に対する"))
            frame=ABUNDANCE_DELTA;
    }
    if (frame<0) return NULL;
    MdWriter draft=*data;
    md_write(&draft,"{\"モデル\":\"元素存在量の対数比\",\"対象系\":\"対象星\",\"参照系\":\"太陽\",\"出力枠\":");
    md_quote_n(&draft,abundance_frames[frame],strlen(abundance_frames[frame]));
    const char *scale=linear ? "個数比" : frame==ABUNDANCE_DELTA ? "dex" : "常用対数";
    md_write(&draft,",\"出力尺度\":");
    md_quote_n(&draft,scale,strlen(scale));
    abundance_write_pair(&draft,&ratio);
    md_write(&draft,",\"観測\":[");
    if (!abundance_natural_observations((ScienceSpan){question.begin,request.begin},&draft)) return NULL;
    md_write(&draft,"]}");
    if (!draft.ok) return NULL;
    *data=draft;
    *measure=linear ? COMPARE_DISPLAYED_SCALAR : frame==ABUNDANCE_DELTA ? COMPARE_DEX : COMPARE_SCALAR;
    return linear ? "個数比" : "対数比";
}


static const char *choice_stellar_observation(ScienceSpan question,MdWriter *data,ChoiceMeasure *measure,
                                             ChoiceNumber *numbers,bool linked_observations)
{
    const char *result=choice_parallax_distribution(question,data,measure);
    if (!result) result=choice_starspot(question,data,measure,numbers);
    return result || !linked_observations ? result : choice_stellar_abundance(question,data,measure);
}

#endif
