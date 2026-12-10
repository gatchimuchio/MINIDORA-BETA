#ifndef MD_SCIENCE_ENTROPY_H
#define MD_SCIENCE_ENTROPY_H

static const struct {
    const char *kind,*english;
    bool diameter,shadow;
} entropy_angles[]={
    {"地平面の角半径","horizon angular radius",false,false},
    {"地平面の角直径","horizon angular diameter",true,false},
    {"シャドウの角半径","shadow angular radius",false,true},
    {"シャドウの角直径","shadow angular diameter",true,true}
};

static bool black_hole_entropy(Model *model,int data,MdWriter *writer)
{
    const MdJson *json=model->input;
    const char *kind=string_at(json,md_json_get(json,data,"角度の対象"));
    size_t at=0;
    if (!model_shape(model,data,MD_JSON_OBJECT,4u) || !kind)
        return model_stop(model,"SCIENCE_INPUT_INVALID");
    while (at<sizeof entropy_angles/sizeof *entropy_angles && strcmp(kind,entropy_angles[at].kind)) ++at;
    if (at==sizeof entropy_angles/sizeof *entropy_angles)
        return model_stop(model,"SCIENCE_INPUT_INVALID");
    Scalar distance;
    double angle,length;
    if (!read_length_metres(model,md_json_get(json,data,"角径距離"),&distance) ||
        !read_angle_radians(model,md_json_get(json,data,"角度"),&angle)) return false;
    if (entropy_angles[at].diameter) angle/=2.0;
    /* A far-field angular radius of at most 0.01 rad keeps the small-angle expansion controlled. */
    if (!model_domain(model,scalar_positive(&distance) && angle>0.0 && angle<=0.01)) return false;
    if (!scalar_to_double(&distance,&length) || length<=0.0)
        return model_stop(model,"SCIENCE_RESOURCE_LIMIT");
    const double planck_length=1.616255e-35;
    double horizon=angle*length;
    if (entropy_angles[at].shadow) horizon*=2.0/(3.0*sqrt(3.0));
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
    if (entropy_angles[at].shadow)
        md_write(model->proof,",{\"出所\":\"https://arxiv.org/abs/2205.07787\","
                             "\"箇所\":\"Schwarzschild shadow radius in the distant-observer limit\"}");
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

static const char *choice_black_hole_entropy(ScienceSpan question,MdWriter *data,ChoiceMeasure *measure,
                                             ChoiceNumber *observed)
{
    unsigned schwarzschild=premise_presence(question,"Schwarzschild",NULL) |
                           premise_presence(question,"シュワルツシルト",NULL);
    if (schwarzschild!=PREMISE_AFFIRMED ||
        (!choice_phrase(question,"entropy") && !choice_phrase(question,"エントロピー"))) return NULL;
    const char *kind=NULL;
    for (size_t i=0;i<sizeof entropy_angles/sizeof *entropy_angles;++i) {
        unsigned seen=premise_presence(question,entropy_angles[i].kind,NULL) |
                      premise_presence(question,entropy_angles[i].english,NULL);
        if (seen!=PREMISE_AFFIRMED) continue;
        if (kind) return NULL;
        kind=entropy_angles[i].kind;
    }
    if (!kind) return NULL;
    size_t count=choice_observations(question,observed);
    const ChoiceNumber *distance=NULL,*angle=NULL;
    for (size_t i=0;i<count;++i) {
        if (observed[i].dimension!=CHOICE_LENGTH && observed[i].dimension!=CHOICE_ANGLE) continue;
        const ChoiceNumber **slot=observed[i].dimension==CHOICE_LENGTH ? &distance : &angle;
        if (*slot) return NULL;
        *slot=&observed[i];
    }
    if (!distance || !angle) return NULL;
    md_write(data,"{\"モデル\":\"ブラックホールの面積エントロピー\",\"角度の対象\":");
    md_quote_n(data,kind,strlen(kind));
    md_write(data,",\"角径距離\":");
    write_quantity(data,&distance->value,distance->unit);
    md_write(data,",\"角度\":");
    write_quantity(data,&angle->value,angle->unit);
    md_write(data,"}");
    bool magnitude=choice_phrase(question,"order of magnitude") || choice_phrase(question,"桁");
    bool coefficient=choice_phrase(question,"S/k_B") || choice_phrase(question,"in units of k_B") ||
                     choice_phrase(question,"ボルツマン定数を単位");
    *measure=magnitude ? COMPARE_MAGNITUDE : COMPARE_ENTROPY;
    return coefficient ? "ボルツマン定数比" : "エントロピー";
}

#endif
