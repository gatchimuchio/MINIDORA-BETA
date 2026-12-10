#ifndef MD_SCIENCE_ENTROPY_H
#define MD_SCIENCE_ENTROPY_H

static const struct {
    const char *kind,*english;
    bool diameter,shadow;
} black_hole_angles[]={
    {"地平面の角半径","horizon angular radius",false,false},
    {"地平面の角直径","horizon angular diameter",true,false},
    {"シャドウの角半径","shadow angular radius",false,true},
    {"シャドウの角直径","shadow angular diameter",true,true}
};

static size_t black_hole_angle_index(const char *kind)
{
    size_t i=0;
    if (!kind) return sizeof black_hole_angles/sizeof *black_hole_angles;
    while (i<sizeof black_hole_angles/sizeof *black_hole_angles &&
           strcmp(kind,black_hole_angles[i].kind)) ++i;
    return i;
}

static double black_hole_shadow_scale(size_t index)
{
    return black_hole_angles[index].shadow ? 1.5*sqrt(3.0) : 1.0;
}

static void write_shadow_evidence(Model *model)
{
    md_write(model->proof,",{\"出所\":\"https://arxiv.org/abs/2205.07787\","
                         "\"箇所\":\"Schwarzschild shadow radius in the distant-observer limit\"}");
}

static bool black_hole_entropy(Model *model,int data,MdWriter *writer)
{
    const MdJson *json=model->input;
    const char *kind=string_at(json,md_json_get(json,data,"角度の対象"));
    size_t at=black_hole_angle_index(kind);
    if (!model_shape(model,data,MD_JSON_OBJECT,4u) ||
        at==sizeof black_hole_angles/sizeof *black_hole_angles)
        return model_stop(model,"SCIENCE_INPUT_INVALID");
    Scalar distance;
    double angle,length;
    if (!read_length_metres(model,md_json_get(json,data,"角径距離"),&distance) ||
        !read_angle_radians(model,md_json_get(json,data,"角度"),&angle)) return false;
    if (black_hole_angles[at].diameter) angle/=2.0;
    /* A far-field angular radius of at most 0.01 rad keeps the small-angle expansion controlled. */
    if (!model_domain(model,scalar_positive(&distance) && angle>0.0 && angle<=0.01)) return false;
    if (!scalar_to_double(&distance,&length) || length<=0.0)
        return model_stop(model,"SCIENCE_RESOURCE_LIMIT");
    const double planck_length=1.616255e-35;
    double horizon=(angle/black_hole_shadow_scale(at))*length;
    double ratio=horizon/planck_length;
    Scalar dimensionless,entropy;
    if (ratio<=0.0 || !scalar_from_double(acos(-1.0)*ratio*ratio,&dimensionless) ||
        !scalar_positive(&dimensionless) ||
        !scalar_op(&entropy,&dimensionless,&si_boltzmann,MD_MATH_MULTIPLY))
        return model_stop(model,"SCIENCE_RESOURCE_LIMIT");

    if (model->conversion_count) md_write(model->proof,",");
    md_write(model->proof,"{\"出所\":\"https://indico.cern.ch/event/113717/contributions/1320987/attachments/"
                          "44135/63553/ZimSchool_2010.pdf#page=46\",\"箇所\":\"Black hole entropy\"},"
                          "{\"出所\":\"https://physics.nist.gov/cuu/pdf/JPCRD2022CODATA.pdf#page=45\","
                          "\"箇所\":\"CODATA 2022 Planck length and Boltzmann constant\"}");
    if (black_hole_angles[at].shadow) write_shadow_evidence(model);
    md_write(writer,",\"角度の対象\":");
    md_quote_n(writer,kind,strlen(kind));
    md_write(writer,",\"式\":\"S/k_B=π(R/l_P)^2\",\"エントロピー\":");
    write_quantity(writer,&entropy,"unit.joule-per-kelvin");
    md_write(writer,",\"ボルツマン定数比\":");
    write_quantity(writer,&dimensionless,"unit.boltzmann-constant");
    md_write(writer,",\"精度\":\"遠方小角近似とCODATAのプランク長の推奨値。角半径0.01 radまで。\"");
    model->approximate=true;
    return writer->ok && model->proof->ok;
}

static bool black_hole_angular_size(Model *model,int data,MdWriter *writer)
{
    const MdJson *json=model->input;
    const char *kind=string_at(json,md_json_get(json,data,"角度の対象"));
    size_t at=black_hole_angle_index(kind);
    if (!model_shape(model,data,MD_JSON_OBJECT,4u) ||
        at==sizeof black_hole_angles/sizeof *black_hole_angles)
        return model_stop(model,"SCIENCE_INPUT_INVALID");
    Scalar mass,distance;
    double solar_masses,length;
    if (!model_number(model,md_json_get(json,data,"公称太陽質量比"),&mass) ||
        !read_length_metres(model,md_json_get(json,data,"角径距離"),&distance) ||
        !model_domain(model,scalar_positive(&mass) && scalar_positive(&distance))) return false;
    if (!scalar_to_double(&mass,&solar_masses) || !scalar_to_double(&distance,&length) || length<=0.0)
        return model_stop(model,"SCIENCE_RESOURCE_LIMIT");
    const double nominal_solar_gm=1.3271244e20;
    double radius=(2.0*nominal_solar_gm/(si_light_speed*si_light_speed))*solar_masses;
    double angle=radius/length*black_hole_shadow_scale(at);
    if (!model_domain(model,angle>0.0 && angle<=0.01)) return false;
    if (black_hole_angles[at].diameter) angle*=2.0;
    Scalar degrees;
    if (!scalar_from_double(angle*180.0/acos(-1.0),&degrees))
        return model_stop(model,"SCIENCE_RESOURCE_LIMIT");
    if (model->conversion_count) md_write(model->proof,",");
    md_write(model->proof,"{\"出所\":\"https://arxiv.org/abs/1605.09788\","
                          "\"箇所\":\"IAU B3の公称太陽GM換算定数\"},"
                          "{\"出所\":\"https://arxiv.org/abs/2205.07787\","
                          "\"箇所\":\"Schwarzschild radius and distant-observer angle\"}");
    md_write(writer,",\"角度の対象\":");
    md_quote_n(writer,kind,strlen(kind));
    md_write(writer,",\"式\":\"R_H=2GM/c²。角半径は対象半径÷角径距離、角直径はその2倍。\","
                    "\"精度\":\"遠方小角近似、角半径0.01 radまで。\",\"角度\":");
    write_quantity(writer,&degrees,"unit.degree");
    md_write(writer,",");
    write_named_scalar(writer,"角度の度数",&degrees);
    model->approximate=true;
    return writer->ok && model->proof->ok;
}

static const char *choice_black_hole(ScienceSpan question,MdWriter *data,ChoiceMeasure *measure,
                                    ChoiceNumber *observed)
{
    unsigned schwarzschild=premise_presence(question,"Schwarzschild",NULL) |
                           premise_presence(question,"シュワルツシルト",NULL);
    if (schwarzschild!=PREMISE_AFFIRMED) return NULL;
    bool entropy=choice_phrase(question,"entropy") || choice_phrase(question,"エントロピー");
    const char *kind=NULL;
    for (size_t i=0;i<sizeof black_hole_angles/sizeof *black_hole_angles;++i) {
        unsigned seen=premise_presence(question,black_hole_angles[i].kind,NULL) |
                      premise_presence(question,black_hole_angles[i].english,NULL);
        if (seen!=PREMISE_AFFIRMED) continue;
        if (kind) return NULL;
        kind=black_hole_angles[i].kind;
    }
    if (!kind) {
        bool horizon=choice_phrase(question,"event horizon") || choice_phrase(question,"事象の地平面");
        bool shadow=choice_phrase(question,"shadow") || choice_phrase(question,"シャドウ");
        bool radius=choice_phrase(question,"angular radius") || choice_phrase(question,"角半径");
        bool diameter=choice_phrase(question,"angular diameter") || choice_phrase(question,"角直径");
        if (horizon==shadow || radius==diameter) return NULL;
        kind=black_hole_angles[(shadow ? 2u : 0u)+(diameter ? 1u : 0u)].kind;
    }
    size_t count=choice_observations(question,observed);
    const ChoiceNumber *distance=NULL,*source=NULL;
    for (size_t i=0;i<count;++i) {
        bool input=entropy ? observed[i].dimension==CHOICE_ANGLE :
                   observed[i].dimension==CHOICE_MASS && !strcmp(observed[i].unit,"unit.nominal-solar-mass");
        if (observed[i].dimension!=CHOICE_LENGTH && !input) continue;
        const ChoiceNumber **slot=observed[i].dimension==CHOICE_LENGTH ? &distance : &source;
        if (*slot) return NULL;
        *slot=&observed[i];
    }
    if (!distance || !source) return NULL;
    md_write(data,entropy ?
             "{\"モデル\":\"ブラックホールの面積エントロピー\",\"角度の対象\":" :
             "{\"モデル\":\"ブラックホールの角度\",\"角度の対象\":");
    md_quote_n(data,kind,strlen(kind));
    md_write(data,",\"角径距離\":");
    write_quantity(data,&distance->value,distance->unit);
    if (entropy) {
        md_write(data,",\"角度\":");
        write_quantity(data,&source->value,source->unit);
    } else {
        md_write(data,",\"公称太陽質量比\":");
        write_scalar(data,&source->value);
    }
    md_write(data,"}");
    bool magnitude=choice_phrase(question,"order of magnitude") || choice_phrase(question,"桁");
    if (!entropy) {
        if (!magnitude && (choice_phrase(question,"in degrees") || choice_phrase(question,"度で"))) {
            *measure=COMPARE_SCALAR;
            return "角度の度数";
        }
        *measure=magnitude ? COMPARE_MAGNITUDE : COMPARE_ANGLE;
        return "角度";
    }
    bool coefficient=choice_phrase(question,"S/k_B") || choice_phrase(question,"in units of k_B") ||
                     choice_phrase(question,"ボルツマン定数を単位");
    *measure=magnitude ? COMPARE_MAGNITUDE : COMPARE_ENTROPY;
    return coefficient ? "ボルツマン定数比" : "エントロピー";
}

#endif
