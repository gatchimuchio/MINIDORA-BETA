#ifndef MD_SCIENCE_BLACKBODY_H
#define MD_SCIENCE_BLACKBODY_H

static bool blackbody_luminosity_ratio(Model *model,int data,MdWriter *writer)
{
    const MdJson *json=model->input;
    int motion=md_json_get(json,data,"視線速度");
    int wavelengths=md_json_get(json,data,"観測ピーク波長");
    bool same=true_member(json,data,"観測ピーク波長が同じ");
    if (!model_shape(model,data,MD_JSON_OBJECT,8u) ||
        !model_shape(model,motion,MD_JSON_ARRAY,2u) || (same==(wavelengths>=0)))
        return model_stop(model,"SCIENCE_INPUT_INVALID");
    if (!model_domain(model,true_member(json,data,"同一観測者") &&
                            true_member(json,data,"視線方向の共線運動") &&
                            true_member(json,data,"後退が正") &&
                            true_member(json,data,"静止系の全波長光度"))) return false;

    static const Scalar light_speed={"299792458"};
    Scalar radius_ratio, wavelength_ratio=one, redshift_squared[2];
    if (!model_number(model,md_json_get(json,data,"半径比"),&radius_ratio) ||
        !model_domain(model,scalar_positive(&radius_ratio))) return false;
    if (!same) {
        if (!model_shape(model,wavelengths,MD_JSON_ARRAY,2u)) return false;
        Scalar wavelength[2];
        int node=json->nodes[wavelengths].child;
        for (size_t i=0;i<2u;++i,node=json->nodes[node].next) {
            if (!read_length_metres(model,node,&wavelength[i]) ||
                !model_domain(model,scalar_positive(&wavelength[i]))) return false;
        }
        if (!scalar_op(&wavelength_ratio,&wavelength[1],&wavelength[0],MD_MATH_DIVIDE)) return false;
    }
    int node=json->nodes[motion].child;
    for (size_t i=0;i<2u;++i,node=json->nodes[node].next) {
        Scalar speed,beta,approaching,receding;
        if (!velocity_in_metres_per_second(model,node,&speed) ||
            !scalar_op(&beta,&speed,&light_speed,MD_MATH_DIVIDE) ||
            !scalar_op(&receding,&one,&beta,MD_MATH_ADD) ||
            !scalar_op(&approaching,&one,&beta,MD_MATH_SUBTRACT) ||
            !model_domain(model,scalar_positive(&receding) && scalar_positive(&approaching)) ||
            !scalar_op(&redshift_squared[i],&receding,&approaching,MD_MATH_DIVIDE)) return false;
    }
    Scalar scale,temperature_squared,luminosity;
    if (!scalar_op(&scale,&redshift_squared[0],&redshift_squared[1],MD_MATH_DIVIDE) ||
        !scalar_power(&temperature_squared,&wavelength_ratio,2) ||
        !scalar_op(&temperature_squared,&temperature_squared,&scale,MD_MATH_MULTIPLY) ||
        !scalar_op(&luminosity,&radius_ratio,&temperature_squared,MD_MATH_MULTIPLY) ||
        !scalar_power(&luminosity,&luminosity,2)) return false;
    if (model->conversion_count) md_write(model->proof,",");
    md_write(model->proof,"{\"出所\":\"https://openstax.org/books/university-physics-volume-3/pages/6-1-blackbody-radiation\","
                          "\"箇所\":\"式6.1、式6.4および例6.2\"},"
                          "{\"出所\":\"https://openstax.org/books/university-physics-volume-3/pages/5-7-doppler-effect-for-light\","
                          "\"箇所\":\"Red Shifts and Blue Shifts\"}");
    md_write(writer,",\"式\":\"L1/L2=(R1/R2)^2(λobs,2/λobs,1)^4[(1+β1)(1−β2)/((1−β1)(1+β2))]^2\","
                    "\"比の順序\":\"入力の第1天体／第2天体\",");
    write_named_scalar(writer,"光度比",&luminosity);
    return writer->ok && model->proof->ok;
}

static ScienceSpan blackbody_clause(ScienceSpan text,const char *label)
{
    const char *at=choice_phrase(text,label);
    if (!at) return (ScienceSpan){text.end,text.end};
    text.begin=at+strlen(label);
    for (const char *end=text.begin;end<text.end;++end) {
        if (*end==';' || *end=='\n' || *end=='?' || (*end=='.' &&
            (end+1==text.end || !choice_digit(end[1])))) {
            text.end=end;
            break;
        }
    }
    return choice_trim(text);
}

/* Compare explicit participant labels without depending on their mention order. */
static bool blackbody_entity(ScienceSpan *text,ScienceSpan *name)
{
    (void)(choice_token(text,"star ") || choice_token(text,"object ") || choice_token(text,"天体"));
    text->begin=choice_trim(*text).begin;
    const char *start=text->begin;
    while (text->begin<text->end && choice_word(*text->begin)) ++text->begin;
    *name=(ScienceSpan){start,text->begin};
    return start!=text->begin;
}

static bool blackbody_same_entity(ScienceSpan left,ScienceSpan right)
{
    return left.end-left.begin==right.end-right.begin &&
           !memcmp(left.begin,right.begin,(size_t)(left.end-left.begin));
}

static bool blackbody_entity_pair(ScienceSpan *text,ScienceSpan names[2],bool ratio)
{
    (void)choice_token(text,"of ");
    bool grouped=choice_token(text,"(");
    if (!blackbody_entity(text,&names[0])) return false;
    if (ratio ? (!choice_token(text,"/") && !choice_token(text,"to")) :
                (!choice_token(text,"and") && !choice_token(text,"と") && !choice_token(text,",")))
        return false;
    if (!blackbody_entity(text,&names[1]) || blackbody_same_entity(names[0],names[1])) return false;
    return !grouped || choice_token(text,")");
}

static bool blackbody_order(const ScienceSpan want[2],const ScienceSpan found[2],bool *reverse)
{
    *reverse=blackbody_same_entity(want[0],found[1]);
    return blackbody_same_entity(want[0],found[*reverse ? 1 : 0]) &&
           blackbody_same_entity(want[1],found[*reverse ? 0 : 1]);
}

static ScienceSpan blackbody_named_clause(ScienceSpan question,const char *english,const char *japanese)
{
    ScienceSpan clause=blackbody_clause(question,english);
    return clause.begin!=clause.end ? clause : blackbody_clause(question,japanese);
}

static bool blackbody_radius(ScienceSpan question,const ScienceSpan want[2],Scalar *ratio)
{
    ScienceSpan text=blackbody_named_clause(question,"radius ratio","半径比");
    ScienceSpan found[2];
    Scalar radius;
    bool reverse;
    if (blackbody_entity_pair(&text,found,true) &&
        (choice_token(&text,"=") || choice_token(&text,"is")) &&
        choice_scalar(&text,&radius) && scalar_positive(&radius) &&
        blackbody_order(want,found,&reverse)) {
        if (!reverse) {
            *ratio=radius;
            return true;
        }
        return scalar_op(ratio,&one,&radius,MD_MATH_DIVIDE);
    }
    text=blackbody_clause(question,"radius of");
    if (!blackbody_entity(&text,&found[0]) || !choice_token(&text,"is") ||
        !choice_scalar(&text,&radius) || !scalar_positive(&radius) ||
        !choice_token(&text,"times") || !choice_token(&text,"that of") ||
        !blackbody_entity(&text,&found[1]) || !blackbody_order(want,found,&reverse)) return false;
    if (reverse) return scalar_op(ratio,&one,&radius,MD_MATH_DIVIDE);
    *ratio=radius;
    return true;
}

static bool blackbody_quantities(ScienceSpan text,const ScienceSpan want[2],ChoiceDimension dimension,
                                 ChoiceNumber values[2])
{
    ScienceSpan names[2];
    ChoiceNumber pair[2];
    bool reverse;
    if (!blackbody_entity_pair(&text,names,false) || !blackbody_order(want,names,&reverse) ||
        (!choice_token(&text,"are") && !choice_token(&text,"=") && !choice_token(&text,"は") &&
         !choice_token(&text,":"))) return false;
    bool respective=choice_token(&text,"それぞれ");
    bool grouped=choice_token(&text,"(");
    if (!choice_number(&text,&pair[0],false) ||
        (!choice_token(&text,"and") && !choice_token(&text,"と") && !choice_token(&text,",") &&
         !choice_token(&text,"、")) ||
        !choice_number(&text,&pair[1],false) || pair[1].dimension!=dimension) return false;
    if (grouped && !choice_token(&text,")")) return false;
    (void)choice_token(&text,",");
    if (!respective && !choice_token(&text,"respectively") && !choice_token(&text,"それぞれ")) return false;
    if (pair[0].dimension==CHOICE_NUMBER && !pair[0].unit) pair[0].unit=pair[1].unit;
    else if (pair[0].dimension!=dimension) return false;
    values[0]=pair[reverse ? 1 : 0];
    values[1]=pair[reverse ? 0 : 1];
    return true;
}

static bool blackbody_premise(ScienceSpan question,const char *english,const char *japanese)
{
    return (premise_presence(question,english,NULL)|premise_presence(question,japanese,NULL))==PREMISE_AFFIRMED;
}

static const char *choice_blackbody(ScienceSpan question,MdWriter *data,ChoiceMeasure *measure)
{
    unsigned blackbodies=premise_presence(question,"blackbody",NULL) |
                         premise_presence(question,"blackbodies",NULL) |
                         premise_presence(question,"black body",NULL) |
                         premise_presence(question,"black bodies",NULL) |
                         premise_presence(question,"黒体",NULL);
    if (blackbodies!=PREMISE_AFFIRMED || !blackbody_premise(question,"spherical","球形") ||
        !blackbody_premise(question,"same observer","同じ観測者") ||
        (!blackbody_premise(question,"along the line of sight","視線方向") &&
         !blackbody_premise(question,"collinear","共線")) ||
        (!blackbody_premise(question,"positive for recession","後退を正") &&
         !blackbody_premise(question,"receding is positive","遠ざかる向きを正"))) return NULL;

    ScienceSpan request=blackbody_named_clause(question,"intrinsic luminosity ratio","固有光度比");
    if (request.begin==request.end)
        request=blackbody_named_clause(question,"rest-frame luminosity ratio","静止系の光度比");
    ScienceSpan names[2];
    if (!blackbody_entity_pair(&request,names,true)) return NULL;

    Scalar radius_ratio;
    ChoiceNumber speed[2],peak[2];
    ScienceSpan velocities=blackbody_named_clause(question,"radial velocities","視線速度");
    if (!blackbody_radius(question,names,&radius_ratio) ||
        !blackbody_quantities(velocities,names,CHOICE_SPEED,speed)) return NULL;
    unsigned shared_peak=premise_presence(question,"same observed peak wavelength",NULL) |
                         premise_presence(question,"観測ピーク波長が同じ",NULL);
    if (shared_peak==(PREMISE_AFFIRMED|PREMISE_DENIED)) return NULL;
    bool same=shared_peak==PREMISE_AFFIRMED;
    ScienceSpan waves=blackbody_named_clause(question,"observed peak wavelengths","観測ピーク波長");
    const bool have_peaks=blackbody_quantities(waves,names,CHOICE_LENGTH,peak);
    if (!have_peaks && (!same || (waves.begin!=waves.end && !choice_prefix(waves,"が同じ"))))
        return NULL;
    if (same && have_peaks) {
        Scalar scale, metres[2];
        for (size_t i=0;i<2u;++i)
            if (!length_scale(peak[i].unit,&scale) || !scalar_positive(&peak[i].value) ||
                !scalar_op(&metres[i],&peak[i].value,&scale,MD_MATH_MULTIPLY)) return NULL;
        if (!scalar_equal(&metres[0],&metres[1])) return NULL;
    }

    md_write(data,"{\"モデル\":\"黒体の光度比\",\"同一観測者\":true,\"視線方向の共線運動\":true,"
                  "\"後退が正\":true,\"静止系の全波長光度\":true,\"半径比\":");
    write_scalar(data,&radius_ratio);
    md_write(data,",\"視線速度\":[");
    write_quantity(data,&speed[0].value,speed[0].unit);
    md_write(data,",");
    write_quantity(data,&speed[1].value,speed[1].unit);
    md_write(data,"]");
    if (same) md_write(data,",\"観測ピーク波長が同じ\":true");
    else {
        md_write(data,",\"観測ピーク波長\":[");
        write_quantity(data,&peak[0].value,peak[0].unit);
        md_write(data,",");
        write_quantity(data,&peak[1].value,peak[1].unit);
        md_write(data,"]");
    }
    md_write(data,"}");
    *measure=COMPARE_DISPLAYED_SCALAR;
    return "光度比";
}

#endif
