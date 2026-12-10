#ifndef MD_SCIENCE_ACID_BASE_H
#define MD_SCIENCE_ACID_BASE_H

enum { ACID_STAGES=3 };

typedef struct {
    double log_cumulative[ACID_STAGES+1];
    size_t stages;
} AcidSeries;

static bool acid_series(Model *model,int node,AcidSeries *series)
{
    const MdJson *json=model->input;
    if (!node_kind(json,node,MD_JSON_ARRAY)) return model_stop(model,"SCIENCE_INPUT_INVALID");
    series->stages=size_of(json,node);
    if (!series->stages || series->stages>ACID_STAGES) return model_stop(model,"SCIENCE_INPUT_INVALID");
    series->log_cumulative[0]=0.0;
    size_t i=1u;
    for (int item=json->nodes[node].child;item>=0;item=json->nodes[item].next,++i) {
        Scalar constant;
        double value;
        if (!model_number(model,item,&constant) || !model_domain(model,scalar_positive(&constant)))
            return false;
        if (!scalar_to_double(&constant,&value) || value<=0.0) return model_stop(model,"SCIENCE_RESOURCE_LIMIT");
        series->log_cumulative[i]=series->log_cumulative[i-1u]+log10(value);
    }
    return true;
}

static double acid_charge(const AcidSeries *series,double pH,double total,double counter,double *fractions)
{
    double exponent[ACID_STAGES+1],maximum=0.0;
    for (size_t i=0;i<=series->stages;++i) {
        exponent[i]=series->log_cumulative[i]+(double)i*pH;
        if (exponent[i]>maximum) maximum=exponent[i];
    }
    double sum=0.0,weighted=0.0;
    for (size_t i=0;i<=series->stages;++i) {
        double weight=pow(10.0,exponent[i]-maximum);
        sum+=weight;
        weighted+=weight*(counter-total*(double)i);
        if (fractions) fractions[i]=weight;
    }
    if (fractions)
        for (size_t i=0;i<=series->stages;++i) fractions[i]/=sum;
    return pow(10.0,-pH)-pow(10.0,pH-14.0)+weighted/sum;
}

static bool acid_balance(const AcidSeries *series,double total,double counter,double *pH,double *fractions)
{
    /* Charge decreases monotonically with pH; the endpoint range is numerical. */
    double lo=-150.0,hi=164.0;
    if (!isfinite(total) || !isfinite(counter) || total<=0.0 ||
        !(acid_charge(series,lo,total,counter,NULL)>0.0) ||
        !(acid_charge(series,hi,total,counter,NULL)<0.0)) return false;
    for (unsigned i=0;i<80u;++i) {
        double middle=lo+(hi-lo)/2.0;
        if (middle==lo || middle==hi) break;
        if (acid_charge(series,middle,total,counter,NULL)>0.0) lo=middle;
        else hi=middle;
    }
    *pH=lo+(hi-lo)/2.0;
    (void)acid_charge(series,*pH,total,counter,fractions);
    return true;
}

static void write_acid_balance(Model *model,MdWriter *writer,const char *path)
{
    if (model->conversion_count) md_write(model->proof,",");
    md_write(model->proof,"{\"関係\":\"段階酸解離・物質収支・電荷収支、水のイオン積を併用。\",\"出所\":");
    md_quote_n(model->proof,path,strlen(path));
    md_write(model->proof,"}");
    md_write(writer,",\"式\":\"[H⁺]+C強イオン=[OH⁻]+C酸Σ(jαⱼ)、25℃で[H⁺][OH⁻]=10⁻¹⁴\","
                    "\"pHの規約\":\"濃度で活量を近似し、pH=−log10([H⁺]/(1 mol/L))\"");
    write_approximation(model,writer);
}

static bool weak_acid_titration(Model *model,int data,MdWriter *writer)
{
    const MdJson *json=model->input;
    AcidSeries series={0};
    Scalar acid_volume,water,acid,base,fraction;
    if (!model_shape(model,data,MD_JSON_OBJECT,7u) ||
        !acid_series(model,md_json_get(json,data,"酸解離定数"),&series) ||
        !model_domain(model,series.stages==1u) ||
        !quantity_in(model,md_json_get(json,data,"酸の体積"),"unit.litre",&acid_volume) ||
        !quantity_in(model,md_json_get(json,data,"希釈水の体積"),"unit.litre",&water) ||
        !read_concentration_moles_per_litre(model,md_json_get(json,data,"酸の濃度"),&acid) ||
        !read_concentration_moles_per_litre(model,md_json_get(json,data,"塩基の濃度"),&base) ||
        !model_number(model,md_json_get(json,data,"当量点に対する比"),&fraction) ||
        !model_domain(model,scalar_positive(&acid_volume) && scalar_positive(&acid) &&
                            scalar_positive(&base) && water.text[0]!='-' && fraction.text[0]!='-'))
        return false;
    double va,vw,ca,cb,f;
    if (!scalar_to_double(&acid_volume,&va) || !scalar_to_double(&water,&vw) ||
        !scalar_to_double(&acid,&ca) || !scalar_to_double(&base,&cb) ||
        !scalar_to_double(&fraction,&f) || cb<=0.0)
        return model_stop(model,"SCIENCE_RESOURCE_LIMIT");
    const double n=va*ca,ratios[]={f,1.0};
    Scalar ph[2];
    for (size_t i=0;i<2u;++i) {
        double added=ratios[i]*n,volume=va+vw+added/cb,result;
        if (!isfinite(volume) || volume<=0.0 ||
            !acid_balance(&series,n/volume,added/volume,&result,NULL) || !scalar_from_double(result,&ph[i]))
            return model_stop(model,"SCIENCE_RESOURCE_LIMIT");
    }
    md_write(writer,",");
    write_named_scalar(writer,"指定点のpH",&ph[0]);
    md_write(writer,",");
    write_named_scalar(writer,"当量点のpH",&ph[1]);
    md_write(writer,",\"pH対\":[");
    write_quantity(writer,&ph[0],"unit.one");
    md_write(writer,",");
    write_quantity(writer,&ph[1],"unit.one");
    md_write(writer,"]");
    write_acid_balance(model,writer,"https://openstax.org/books/chemistry-2e/pages/14-7-acid-base-titrations");
    return writer->ok && model->proof->ok;
}

static bool polyprotic_speciation(Model *model,int data,MdWriter *writer)
{
    const MdJson *json=model->input;
    int ingredients=md_json_get(json,data,"投入量");
    AcidSeries series={0};
    Scalar volume,stage;
    long selected=0;
    if (!model_shape(model,data,MD_JSON_OBJECT,5u) ||
        !acid_series(model,md_json_get(json,data,"酸解離定数"),&series) ||
        !quantity_in(model,md_json_get(json,data,"液量"),"unit.litre",&volume) ||
        !model_number(model,md_json_get(json,data,"対象解離段階"),&stage) ||
        !model_domain(model,scalar_positive(&volume) && bounded_integer(&stage,&selected) &&
                            selected>=0 && (size_t)selected<=series.stages)) return false;
    if (!node_kind(json,ingredients,MD_JSON_ARRAY) || !size_of(json,ingredients) ||
        size_of(json,ingredients)>series.stages+1u) return model_stop(model,"SCIENCE_INPUT_INVALID");
    Scalar total=zero,counter=zero;
    unsigned seen=0u;
    for (int item=json->nodes[ingredients].child;item>=0;item=json->nodes[item].next) {
        Scalar form,moles,ions;
        long index=0;
        if (!model_shape(model,item,MD_JSON_OBJECT,2u) ||
            !model_number(model,md_json_get(json,item,"段階"),&form) ||
            !quantity_in(model,md_json_get(json,item,"物質量"),"unit.mole",&moles) ||
            !model_domain(model,bounded_integer(&form,&index) && index>=0 &&
                                (size_t)index<=series.stages && moles.text[0]!='-')) return false;
        unsigned bit=1u<<(unsigned)index;
        if (seen&bit) return model_stop(model,"SCIENCE_INPUT_INVALID");
        seen|=bit;
        if (!scalar_op(&ions,&moles,&form,MD_MATH_MULTIPLY) ||
            !scalar_op(&total,&total,&moles,MD_MATH_ADD) ||
            !scalar_op(&counter,&counter,&ions,MD_MATH_ADD)) return model_stop(model,"SCIENCE_RESOURCE_LIMIT");
    }
    double ct,cs,v,pH,fractions[ACID_STAGES+1];
    if (!scalar_to_double(&total,&ct) || !scalar_to_double(&counter,&cs) ||
        !scalar_to_double(&volume,&v) || v<=0.0 ||
        !acid_balance(&series,ct/v,cs/v,&pH,fractions)) return model_stop(model,"SCIENCE_RESOURCE_LIMIT");
    Scalar ph,concentration;
    if (!scalar_from_double(pH,&ph) ||
        !scalar_from_double((ct/v)*fractions[selected],&concentration))
        return model_stop(model,"SCIENCE_RESOURCE_LIMIT");
    md_write(writer,",");
    write_named_scalar(writer,"pH",&ph);
    md_write(writer,",\"指定種濃度\":");
    write_quantity(writer,&concentration,"unit.mole-per-litre");
    write_acid_balance(model,writer,"https://openstax.org/books/chemistry-atoms-first-2e/pages/14-5-polyprotic-acids");
    return writer->ok && model->proof->ok;
}

static bool acid_constant(ScienceSpan question,size_t stage,Scalar *value)
{
    static const char *const names[][4]={
        {"Ka","K_a","K_{a}",NULL},{"Ka1","Ka_1","K_a1","K_{a1}"},
        {"Ka2","Ka_2","K_a2","K_{a2}"},{"Ka3","Ka_3","K_a3","K_{a3}"}
    };
    bool found=false;
    for (size_t i=0;i<4u && names[stage][i];++i) {
        const char *name=names[stage][i];
        ScienceSpan remaining=question;
        const char *at;
        while ((at=choice_phrase(remaining,name))!=NULL) {
            remaining.begin=at+strlen(name);
            ScienceSpan assignment=remaining;
            Scalar next;
            if ((!choice_token(&assignment,"=") && !choice_token(&assignment,"is")) ||
                !choice_scalar(&assignment,&next) || !scalar_positive(&next)) continue;
            if (found && !scalar_equal(value,&next)) return false;
            *value=next;
            found=true;
        }
    }
    return found;
}

static bool acid_reference_temperature(const ChoiceNumber *numbers,size_t count)
{
    for (size_t i=0;i<count;++i) {
        if (numbers[i].dimension!=CHOICE_TEMPERATURE) continue;
        const Scalar *standard=!strcmp(numbers[i].unit,"unit.kelvin") ?
                               &(Scalar){"5963/20"} : &(Scalar){"25"};
        if (!scalar_equal(&numbers[i].value,standard)) return false;
    }
    return true;
}

static const char *choice_acid_titration(ScienceSpan question,MdWriter *data,ChoiceMeasure *measure,
                                         ChoiceNumber *numbers)
{
    if ((!choice_phrase(question,"titrate") && !choice_phrase(question,"titrated") &&
         !choice_phrase(question,"titration") &&
         !choice_phrase(question,"滴定")) || !choice_phrase(question,"pH") ||
        (!(choice_phrase(question,"monoprotic") && choice_phrase(question,"weak") && choice_phrase(question,"acid")) &&
         !choice_phrase(question,"acetic acid") &&
         !choice_phrase(question,"一価弱酸") && !choice_phrase(question,"酢酸"))) return NULL;
    Scalar ka,fraction;
    if (!acid_constant(question,0u,&ka)) return NULL;
    size_t count=choice_observations(question,numbers);
    if (!acid_reference_temperature(numbers,count)) return NULL;
    const ChoiceNumber *volume=NULL,*water=NULL,*acid=NULL,*base=NULL,*position=NULL;
    for (size_t i=0;i<count;++i) {
        const ChoiceNumber *item=&numbers[i];
        ScienceSpan suffix={item->end,i+1u<count ? numbers[i+1u].begin : question.end};
        if (item->dimension==CHOICE_VOLUME &&
            (choice_phrase(suffix,"water") || choice_phrase(suffix,"水"))) {
            if (water) return NULL;
            water=item;
        } else if (item->dimension==CHOICE_PERCENT &&
                   (choice_phrase(suffix,"titration") || choice_phrase(suffix,"equivalence") ||
                    choice_phrase(suffix,"当量点"))) {
            if (position) return NULL;
            position=item;
        } else if (item->dimension==CHOICE_CONCENTRATION) {
            if (choice_phrase(suffix,"NaOH") || choice_phrase(suffix,"KOH") ||
                choice_phrase(suffix,"monovalent strong base") || choice_phrase(suffix,"一価強塩基")) {
                if (base) return NULL;
                base=item;
            } else if (i && numbers[i-1u].dimension==CHOICE_VOLUME &&
                       (choice_phrase(suffix,"acid") || choice_phrase(suffix,"酢酸") ||
                        choice_phrase(suffix,"一価弱酸"))) {
                if (acid) return NULL;
                acid=item;
                volume=&numbers[i-1u];
            }
        }
    }
    if (!volume || !acid || !base || !position || water==volume ||
        !scalar_op(&fraction,&position->value,&(Scalar){"100"},MD_MATH_DIVIDE)) return NULL;
    md_write(data,"{\"モデル\":\"一価弱酸の滴定\",\"酸解離定数\":[");
    write_scalar(data,&ka);
    md_write(data,"],\"酸の体積\":");
    write_quantity(data,&volume->value,volume->unit);
    md_write(data,",\"酸の濃度\":");
    write_quantity(data,&acid->value,acid->unit);
    md_write(data,",\"塩基の濃度\":");
    write_quantity(data,&base->value,base->unit);
    md_write(data,",\"希釈水の体積\":");
    write_quantity(data,water ? &water->value : &zero,water ? water->unit : "unit.litre");
    md_write(data,",");
    write_named_scalar(data,"当量点に対する比",&fraction);
    md_write(data,"}");
    *measure=choice_phrase(question,"at the equivalence point") || choice_phrase(question,"当量点のpH") ?
             COMPARE_TUPLE : COMPARE_SCALAR;
    return *measure==COMPARE_TUPLE ? "pH対" : "指定点のpH";
}

static const char *choice_phosphate_speciation(ScienceSpan question,MdWriter *data,ChoiceMeasure *measure,
                                                ChoiceNumber *numbers)
{
    if ((!choice_phrase(question,"PO4") && !choice_phrase(question,"PO_4") &&
         !choice_phrase(question,"リン酸イオンの濃度")) ||
        (choice_phrase(question,"total phosphate concentration") || choice_phrase(question,"全リン酸濃度")))
        return NULL;
    Scalar ka[3],moles[2];
    for (size_t i=0;i<3u;++i) if (!acid_constant(question,i+1u,&ka[i])) return NULL;
    size_t count=choice_observations(question,numbers);
    if (!acid_reference_temperature(numbers,count)) return NULL;
    const ChoiceNumber *volume=NULL;
    unsigned seen=0u;
    for (size_t i=0;i<count;++i) {
        const ChoiceNumber *item=&numbers[i];
        if (item->dimension==CHOICE_VOLUME) {
            if (volume) return NULL;
            volume=item;
        }
        if (item->dimension!=CHOICE_MOLAR_MASS || !i || numbers[i-1u].dimension!=CHOICE_MASS) continue;
        const ChoiceNumber *mass=&numbers[i-1u];
        ScienceSpan salt={mass->end,item->begin};
        bool spectator=choice_phrase(salt,"sodium") || choice_phrase(salt,"potassium") ||
                       choice_phrase(salt,"ナトリウム") || choice_phrase(salt,"カリウム");
        bool acid=(spectator && (choice_phrase(salt,"dihydrogen phosphate") ||
                                 choice_phrase(salt,"リン酸二水素"))) ||
                  choice_phrase(salt,"NaH2PO4") || choice_phrase(salt,"KH2PO4");
        bool base=(spectator && (choice_phrase(salt,"hydrogen phosphate") || choice_phrase(salt,"リン酸水素"))) ||
                  choice_phrase(salt,"Na2HPO4") || choice_phrase(salt,"K2HPO4");
        if (acid==base) return NULL;
        size_t index=base ? 1u : 0u;
        unsigned bit=1u<<(unsigned)index;
        if ((seen&bit) || !scalar_positive(&mass->value) || !scalar_positive(&item->value) ||
            !scalar_op(&moles[index],&mass->value,&item->value,MD_MATH_DIVIDE)) return NULL;
        seen|=bit;
    }
    if (seen!=3u || !volume) return NULL;
    md_write(data,"{\"モデル\":\"多価酸の化学種分布\",\"酸解離定数\":[");
    for (size_t i=0;i<3u;++i) {
        if (i) md_write(data,",");
        write_scalar(data,&ka[i]);
    }
    md_write(data,"],\"液量\":");
    write_quantity(data,&volume->value,volume->unit);
    md_write(data,",\"対象解離段階\":3,\"投入量\":[{\"段階\":1,\"物質量\":");
    write_quantity(data,&moles[0],"unit.mole");
    md_write(data,"},{\"段階\":2,\"物質量\":");
    write_quantity(data,&moles[1],"unit.mole");
    md_write(data,"}]}");
    *measure=COMPARE_CONCENTRATION;
    return "指定種濃度";
}

static const char *choice_acid_base(ScienceSpan question,MdWriter *data,ChoiceMeasure *measure,
                                    ChoiceNumber *numbers)
{
    const char *answer=choice_acid_titration(question,data,measure,numbers);
    return answer ? answer : choice_phosphate_speciation(question,data,measure,numbers);
}

#endif
