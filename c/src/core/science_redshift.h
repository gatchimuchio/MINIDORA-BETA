#ifndef MD_SCIENCE_REDSHIFT_H
#define MD_SCIENCE_REDSHIFT_H

static bool spectral_redshift(Model *model,int data,MdWriter *writer)
{
    const MdJson *json=model->input;
    int rest_node=md_json_get(json,data,"静止波長");
    const char *line=string_at(json,md_json_get(json,data,"基準線"));
    const char *mode=string_at(json,md_json_get(json,data,"波長の役割"));
    if (!model_shape(model,data,MD_JSON_OBJECT,4u) ||
        ((rest_node>=0)==(line!=NULL)) || !mode ||
        (strcmp(mode,"観測") && strcmp(mode,"短波長境界")) ||
        (line && strcmp(line,"ライマンα"))) return model_stop(model,"SCIENCE_INPUT_INVALID");

    Scalar wave,rest,result;
    if (!read_length_metres(model,md_json_get(json,data,"波長"),&wave)) return false;
    if (line) rest=(Scalar){"121567/1000000000000"};
    else if (!read_length_metres(model,rest_node,&rest)) return false;
    if (!model_domain(model,scalar_positive(&wave) && scalar_positive(&rest))) return false;
    if (!scalar_op(&result,&wave,&rest,MD_MATH_DIVIDE) ||
        !scalar_op(&result,&result,&one,MD_MATH_SUBTRACT)) return model_stop(model,"SCIENCE_RESOURCE_LIMIT");

    if (model->conversion_count) md_write(model->proof,",");
    md_write(model->proof,"{\"出所\":\"https://www.jpl.nasa.gov/edu/resources/lesson-plan/math-of-the-expanding-universe/\","
                          "\"箇所\":\"Calculating redshift\"}");
    if (line) {
        md_write(model->proof,",{\"出所\":\"https://physics.nist.gov/Pubs/AtSpec/AtSpec.PDF#page=25\","
                              "\"箇所\":\"Hydrogen Lyman alpha, 1215.67 Å\"}");
        md_write(writer,",\"参照波長の精度\":\"中性水素ライマンαの代表真空波長121.567 nmを使用。\"");
    }
    md_write(writer,",\"式\":\"1+z=λ/λ₀\",\"静止波長\":");
    write_quantity(writer,&rest,"unit.metre");
    md_write(writer,",");
    if (!strcmp(mode,"観測")) write_named_scalar(writer,"赤方偏移",&result);
    else write_named_scalar(writer,"短波長境界の赤方偏移",&result);
    return writer->ok && model->proof->ok;
}

static bool redshift_bound_order(ScienceSpan *text,bool *greater)
{
    if (choice_token(text,">=") || choice_token(text,"≥") ||
        choice_token(text,"\\geq") || choice_token(text,">")) {
        *greater=true;
        return true;
    }
    if (choice_token(text,"<=") || choice_token(text,"≤") ||
        choice_token(text,"\\leq") || choice_token(text,"<")) {
        *greater=false;
        return true;
    }
    return false;
}

static bool choice_redshift_lower_bound(ScienceSpan candidate,const Scalar *answer,bool *same)
{
    ScienceSpan text=candidate;
    bool variable_first=choice_token(&text,"z");
    bool greater=false;
    if (variable_first && !redshift_bound_order(&text,&greater)) return false;
    const char *begin=choice_trim(text).begin;
    Scalar endpoint;
    if (!choice_scalar(&text,&endpoint)) return false;
    const char *end=text.begin;
    if (!variable_first && !redshift_bound_order(&text,&greater))
        return choice_candidate(candidate,COMPARE_DISPLAYED_SCALAR,NULL,answer,false,same);
    if (!variable_first && !choice_token(&text,"z")) return false;
    text=choice_trim(text);
    if (text.begin!=text.end) return false;
    if (greater!=variable_first) {
        *same=false;
        return true;
    }
    return choice_values_match(answer,&endpoint,&one,(ScienceSpan){begin,end},true,same);
}

static const char *choice_spectral_redshift(ScienceSpan question,MdWriter *data,ChoiceMeasure *measure,
                                            ChoiceNumber *numbers,bool observation_quantities)
{
    bool ly_alpha=choice_phrase(question,"Lyman alpha") || choice_phrase(question,"Lyman-alpha") ||
                  choice_phrase(question,"Lyman-α") || choice_phrase(question,"ライマンα") ||
                  choice_phrase(question,"Gunn-Peterson") || choice_phrase(question,"Gunn–Peterson");
    if (!choice_phrase(question,"redshift") && !choice_phrase(question,"赤方偏移")) return NULL;
    bool boundary=choice_phrase(question,"minimum redshift") || choice_phrase(question,"lower redshift limit") ||
                  choice_phrase(question,"赤方偏移の下限");
    size_t count=choice_observations(question,numbers);
    const ChoiceNumber *rest=NULL,*wave=NULL;
    for (size_t i=0;i<count;++i) {
        const ChoiceNumber *number=&numbers[i];
        if (number->dimension!=CHOICE_LENGTH) continue;
        ScienceSpan prefix={i ? numbers[i-1u].end : question.begin,number->begin};
        bool rest_role=choice_phrase(prefix,"rest wavelength") || choice_phrase(prefix,"rest-frame wavelength") ||
                       choice_phrase(prefix,"静止波長");
        bool wave_role=boundary ? (choice_phrase(prefix,"short-wavelength cutoff") ||
                                    choice_phrase(prefix,"minimum observable wavelength") ||
                                    choice_phrase(prefix,"観測帯域の短波長境界")) :
                                   (choice_phrase(prefix,"observed wavelength") || choice_phrase(prefix,"observed at") ||
                                    (ly_alpha && (choice_phrase(prefix,"break at") ||
                                                  choice_phrase(prefix,"peak at"))) ||
                                    choice_phrase(prefix,"観測波長"));
        if (rest_role==wave_role) return NULL;
        const ChoiceNumber **slot=rest_role ? &rest : &wave;
        if (*slot) return NULL;
        *slot=number;
    }
    if (!wave || (!rest && !ly_alpha)) return NULL;
    md_write(data,"{\"モデル\":\"スペクトル線の赤方偏移\",\"波長の役割\":");
    const char *mode=boundary ? "短波長境界" : "観測";
    md_quote_n(data,mode,strlen(mode));
    md_write(data,",\"波長\":");
    write_quantity(data,&wave->value,wave->unit);
    if (rest) {
        md_write(data,",\"静止波長\":");
        write_quantity(data,&rest->value,rest->unit);
    } else md_write(data,",\"基準線\":\"ライマンα\"");
    md_write(data,"}");
    *measure=boundary && observation_quantities ? COMPARE_LOWER_BOUND : COMPARE_DISPLAYED_SCALAR;
    return boundary ? "短波長境界の赤方偏移" : "赤方偏移";
}

#endif
