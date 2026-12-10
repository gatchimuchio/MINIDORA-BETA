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

static const char *choice_stellar_observation(ScienceSpan question,MdWriter *data,ChoiceMeasure *measure,
                                             ChoiceNumber *numbers)
{
    const char *result=choice_parallax_distribution(question,data,measure);
    return result ? result : choice_starspot(question,data,measure,numbers);
}

#endif
