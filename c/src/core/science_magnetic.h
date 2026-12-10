#ifndef MD_SCIENCE_MAGNETIC_H
#define MD_SCIENCE_MAGNETIC_H

static bool magnetic_quantity(Model *model,int node,const char *base,Scalar *out)
{
    static const struct { const char *unit,*base,*factor; } prefixes[]={
        {"unit.millitesla","unit.tesla","1/1000"},
        {"unit.kilovolt","unit.volt","1000"},
        {"unit.megavolt","unit.volt","1000000"}
    };
    Quantity quantity;
    if (!model_quantity(model,node,&quantity)) return false;
    *out=quantity.value;
    if (!strcmp(quantity.unit,base)) return true;
    for (size_t i=0;i<sizeof prefixes/sizeof *prefixes;++i) {
        if (strcmp(prefixes[i].base,base) || strcmp(prefixes[i].unit,quantity.unit)) continue;
        Scalar scale;
        memcpy(scale.text,prefixes[i].factor,strlen(prefixes[i].factor)+1u);
        return prefix_factor(model,out,quantity.unit,base,&scale);
    }
    return model_stop(model,"SCIENCE_UNIT_UNSUPPORTED");
}

static bool zeeman_energy_scale(Model *model,int data,MdWriter *writer)
{
    /* CODATA 2022 central μB (eV/T); exact SI h*c/e (eV·m). */
    static const Scalar magneton={"57883817982/1000000000000000"};
    static const Scalar hc={"6621486190496429/5340588780000000000000"};
    const MdJson *json=model->input;
    Quantity wavelength;
    Scalar field,scale,metres,zeeman,photon,ratio;
    if (!model_shape(model,data,MD_JSON_OBJECT,3u) ||
        !magnetic_quantity(model,md_json_get(json,data,"磁束密度"),"unit.tesla",&field) ||
        !model_quantity(model,md_json_get(json,data,"遷移波長"),&wavelength) ||
        !model_domain(model,field.text[0]!='-' && scalar_positive(&wavelength.value)))
        return false;
    if (!length_scale(wavelength.unit,&scale)) return model_stop(model,"SCIENCE_UNIT_UNSUPPORTED");
    metres=wavelength.value;
    if ((strcmp(wavelength.unit,"unit.metre") &&
         !prefix_factor(model,&metres,wavelength.unit,"unit.metre",&scale)) ||
        !scalar_op(&zeeman,&magneton,&field,MD_MATH_MULTIPLY) ||
        !scalar_op(&photon,&hc,&metres,MD_MATH_DIVIDE) ||
        !scalar_op(&ratio,&zeeman,&photon,MD_MATH_DIVIDE)) return false;
    int low,high;
    if (!md_math_compare_literals(ratio.text,strlen(ratio.text),"1/10",4u,&low) ||
        !md_math_compare_literals(ratio.text,strlen(ratio.text),"10",2u,&high))
        return model_stop(model,"SCIENCE_RESOURCE_LIMIT");
    if (model->conversion_count) md_write(model->proof,",");
    md_write(model->proof,"{\"出所\":\"https://physics.nist.gov/cgi-bin/cuu/Value?mubev\","
                          "\"箇所\":\"CODATA 2022 Bohr magneton in eV/T\"},"
                          "{\"出所\":\"https://physics.nist.gov/cuu/pdf/JPCRD2022CODATA.pdf#page=52\","
                          "\"箇所\":\"表 XXXIX の光子エネルギー換算\"}");
    md_write(writer,low<0 ? ",\"関係\":\"E_Z<<E_photon\"" :
                    high>0 ? ",\"関係\":\"E_Z>>E_photon\"" : ",\"関係\":\"E_Z~E_photon\"");
    md_write(writer,",\"ゼーマン尺度\":");
    write_quantity(writer,&zeeman,"unit.electronvolt");
    md_write(writer,",\"光子エネルギー\":");
    write_quantity(writer,&photon,"unit.electronvolt");
    md_write(writer,",\"エネルギー比\":");
    write_scalar(writer,&ratio);
    md_write(writer,",\"式\":\"E_Z=μ_B B, E_photon=hc/λ\","
                    "\"比較条件\":\"CODATAの中心値で、比が0.1未満なら≪、10超なら≫、0.1以上10以下なら同程度。"
                    "μ_Bの標準不確かさは1.8×10⁻¹⁴ eV/T。\"");
    return writer->ok && model->proof->ok;
}

static bool synchrocyclotron_turns(Model *model,int data,MdWriter *writer)
{
    /* 1 eV in joules is exact by the definition of e. */
    static const Scalar electronvolt={"801088317/5000000000000000000000000000"};
    const MdJson *json=model->input;
    const char *energy_base=NULL;
    Scalar gain,voltage,charge,passages,per_turn,turns;
    double phase,turns_at_crest;
    long count;
    if (!model_shape(model,data,MD_JSON_OBJECT,6u) ||
        !read_energy(model,md_json_get(json,data,"増加運動エネルギー"),&energy_base,&gain) ||
        !magnetic_quantity(model,md_json_get(json,data,"間隙電圧"),"unit.volt",&voltage) ||
        !read_angle_radians(model,md_json_get(json,data,"同期位相"),&phase) ||
        !model_number(model,md_json_get(json,data,"電荷素量比"),&charge) ||
        !model_number(model,md_json_get(json,data,"周回当たりの加速通過数"),&passages) ||
        !model_domain(model,gain.text[0]!='-' && scalar_positive(&voltage) && scalar_positive(&charge) &&
                      bounded_integer(&passages,&count) && count>0 && fabs(phase)<acos(-1.0)/2.0))
        return false;
    if ((!strcmp(energy_base,"unit.joule") && !scalar_op(&gain,&gain,&electronvolt,MD_MATH_DIVIDE)) ||
        !scalar_op(&per_turn,&voltage,&charge,MD_MATH_MULTIPLY) ||
        !scalar_op(&per_turn,&per_turn,&passages,MD_MATH_MULTIPLY) ||
        !scalar_op(&turns,&gain,&per_turn,MD_MATH_DIVIDE) ||
        !scalar_to_double(&turns,&turns_at_crest) ||
        !scalar_from_double(turns_at_crest/cos(phase),&turns) ||
        (scalar_positive(&gain) && !scalar_positive(&turns)))
        return model_stop(model,"SCIENCE_RESOURCE_LIMIT");
    if (model->conversion_count) md_write(model->proof,",");
    md_write(model->proof,"{\"出所\":\"https://cds.cern.ch/record/2928172/files/document.pdf#page=28\","
                          "\"箇所\":\"CERN 2024-003 (I.13.59)–(I.13.60)\"}");
    md_write(writer,",\"周回数\":");
    write_scalar(writer,&turns);
    md_write(writer,",\"式\":\"N=ΔE/(n|q|U cos φ)\","
                    "\"近似条件\":\"単一間隙の実効電圧U、同期位相φ、1周当たりの加速通過数nを一定とした連続値。\"");
    write_approximation(model,writer);
    return writer->ok && model->proof->ok;
}

static bool magnetic_has(ScienceSpan text,const char *const *names,size_t count)
{
    for (size_t i=0;i<count;++i) if (choice_phrase(text,names[i])) return true;
    return false;
}

static bool magnetic_affirms(ScienceSpan text,const char *const *names,size_t count)
{
    unsigned support=0;
    for (size_t i=0;i<count;++i) support|=premise_presence(text,names[i],NULL);
    return support==PREMISE_AFFIRMED;
}

static const char *bind_zeeman_scale(ScienceSpan question,MdWriter *data,ChoiceMeasure *measure,
                                    ChoiceNumber *numbers)
{
    if (!(choice_phrase(question,"wavelength") || choice_phrase(question,"波長")) ||
        choice_observations(question,numbers)!=2u) return NULL;
    const ChoiceNumber *field=&numbers[0],*wavelength=&numbers[1];
    if (wavelength->dimension==CHOICE_MAGNETIC_FIELD) {
        field=&numbers[1];
        wavelength=&numbers[0];
    }
    if (field->dimension!=CHOICE_MAGNETIC_FIELD || wavelength->dimension!=CHOICE_LENGTH) return NULL;
    md_write(data,"{\"モデル\":\"ゼーマンエネルギー比較\",\"磁束密度\":");
    write_quantity(data,&field->value,field->unit);
    md_write(data,",\"遷移波長\":");
    write_quantity(data,&wavelength->value,wavelength->unit);
    md_write(data,"}");
    *measure=COMPARE_RELATION;
    return "関係";
}

static bool magnetic_pi_phase(ScienceSpan question,ScienceSpan *expression,Scalar *value)
{
    static const char *const names[]={"phase","phi","\\phi","φ","Φ","位相"};
    bool found=false;
    for (const char *at=question.begin;at<question.end;++at) {
        if (at>question.begin && (choice_word(at[-1]) || at[-1]=='\\')) continue;
        for (size_t i=0;i<sizeof names/sizeof *names;++i) {
            if (!choice_prefix((ScienceSpan){at,question.end},names[i])) continue;
            ScienceSpan span={at+strlen(names[i]),question.end};
            if (choice_token(&span,"_")) {
                bool braced=choice_token(&span,"{");
                if (!choice_token(&span,"0") || (braced && !choice_token(&span,"}"))) continue;
            }
            (void)(choice_token(&span,"=") || choice_token(&span,"of") || choice_token(&span,"is") ||
                   choice_token(&span,"は"));
            (void)(choice_token(&span,"$") || choice_token(&span,"\\("));
            const char *begin=choice_trim(span).begin;
            bool fraction=choice_token(&span,"\\frac");
            if (fraction && !choice_token(&span,"{")) continue;
            if (!choice_token(&span,"\\pi") && !choice_token(&span,"pi") && !choice_token(&span,"π"))
                continue;
            Scalar multiple=one,divisor;
            if (fraction || choice_token(&span,"/")) {
                if ((fraction && (!choice_token(&span,"}") || !choice_token(&span,"{"))) ||
                    !choice_scalar(&span,&divisor) || !scalar_positive(&divisor) ||
                    (fraction && !choice_token(&span,"}")) ||
                    !scalar_op(&multiple,&one,&divisor,MD_MATH_DIVIDE)) continue;
            }
            if (span.begin<span.end && !choice_space(*span.begin) && !premise_boundary(*span.begin) &&
                *span.begin!='$' && *span.begin!=')' && *span.begin!='\\') continue;
            if (found) return false;
            *expression=(ScienceSpan){begin,span.begin};
            *value=multiple;
            found=true;
            at=span.begin-1;
            break;
        }
    }
    return found;
}

static bool magnetic_turn_scope(ScienceSpan text)
{
    static const char *const scope[]={"per turn","per revolution","each turn","each revolution",
                                     "1周当たり","1周あたり","一周当たり","一周あたり","周回当たり"};
    return magnetic_has(text,scope,sizeof scope/sizeof *scope);
}

static bool magnetic_gap_prefix(ScienceSpan text)
{
    static const char *const nouns[]={"gap","gaps","accelerating gap","accelerating gaps",
                                     "crossing","crossings","passage","passages","加速間隙","加速通過","回"};
    for (size_t i=0;i<sizeof nouns/sizeof *nouns;++i) {
        ScienceSpan rest=text;
        if (choice_token(&rest,nouns[i]) && (rest.begin==rest.end || !choice_word(*rest.begin)))
            return true;
    }
    return false;
}

static bool magnetic_passage_words(ScienceSpan source,long *count)
{
    static const struct { const char *name; long value; bool implicit_gap; } words[]={
        {"once",1,true},{"twice",2,true},{"one",1,false},{"two",2,false}
    };
    static const char *const crossing_roles[]={"accelerated","acceleration","crosses","crossing","加速","通過"};
    *count=0;
    for (const char *at=source.begin;at<source.end;) {
        const char *end=at;
        while (end<source.end && !premise_boundary(*end)) ++end;
        ScienceSpan clause={at,end};
        if (magnetic_turn_scope(clause)) {
            for (size_t i=0;i<sizeof words/sizeof *words;++i) {
                const char *word=choice_phrase(clause,words[i].name);
                if (!word || (words[i].implicit_gap ?
                    !magnetic_has(clause,crossing_roles,sizeof crossing_roles/sizeof *crossing_roles) :
                    !magnetic_gap_prefix((ScienceSpan){word+strlen(words[i].name),end}))) continue;
                if (negated_premise(clause,word) || (*count && *count!=words[i].value)) return false;
                *count=words[i].value;
            }
        }
        at=end<source.end ? end+1 : end;
    }
    return true;
}

static const char *bind_synchrocyclotron_turns(ScienceSpan question,MdWriter *data,ChoiceMeasure *measure,
                                             ChoiceNumber *numbers)
{
    static const char *const charge_roles[]={"singly charged","single elementary charge","proton","protons",
                                             "electron","electrons","陽子","電子","一価"};
    static const char *const gain_roles[]={"energy gain","increase in kinetic energy","運動エネルギーの増加",
                                           "from rest","starts at rest","starting at rest","initially at rest",
                                           "初め静止","静止から","初速ゼロ"};
    static const char *const phase_roles[]={"phase","phi","φ","Φ","位相"};
    static const char *const voltage_roles[]={"gap voltage","voltage per gap","voltage across the gap",
                                              "voltage across each gap","間隙電圧","電極間電圧"};
    long passages;
    if (!magnetic_affirms(question,charge_roles,sizeof charge_roles/sizeof *charge_roles) ||
        !magnetic_affirms(question,gain_roles,sizeof gain_roles/sizeof *gain_roles) ||
        !magnetic_affirms(question,voltage_roles,sizeof voltage_roles/sizeof *voltage_roles) ||
        !magnetic_passage_words(question,&passages)) return NULL;
    const ChoiceNumber *energy=NULL,*voltage=NULL,*angle=NULL;
    ScienceSpan expression={0};
    Scalar pi_multiple;
    bool pi_phase=magnetic_pi_phase(question,&expression,&pi_multiple);
    size_t count=choice_observations(question,numbers);
    for (size_t i=0;i<count;++i) {
        const ChoiceNumber *number=&numbers[i];
        if (pi_phase && number->begin>=expression.begin && number->end<=expression.end) continue;
        if (number->dimension==CHOICE_ENERGY && !energy) energy=number;
        else if (number->dimension==CHOICE_VOLTAGE && !voltage) voltage=number;
        else if (number->dimension==CHOICE_ANGLE && !angle && !pi_phase) angle=number;
        else if (number->dimension==CHOICE_NUMBER) {
            const char *left=number->begin,*right=number->end;
            while (left>question.begin && !premise_boundary(left[-1])) --left;
            while (right<question.end && !premise_boundary(*right)) ++right;
            ScienceSpan clause={left,right},after={number->end,right};
            long bound;
            if (magnetic_turn_scope(clause) && magnetic_gap_prefix(after) &&
                bounded_integer(&number->value,&bound) && bound>0 &&
                (!passages || passages==bound) && !negated_premise(clause,number->begin))
                passages=bound;
            else if (!scalar_equal(&number->value,&one) || !choice_prefix(after,"周")) return NULL;
        } else return NULL;
    }
    if (!energy || !voltage || !passages || (!angle && !pi_phase) ||
        (angle && !magnetic_has(question,phase_roles,sizeof phase_roles/sizeof *phase_roles))) return NULL;
    char passage_text[32];
    int written=snprintf(passage_text,sizeof passage_text,"%ld",passages);
    if (written<=0 || (size_t)written>=sizeof passage_text) return NULL;
    md_write(data,"{\"モデル\":\"シンクロサイクロトロン周回数\",\"電荷素量比\":1,\"周回当たりの加速通過数\":");
    md_write(data,passage_text);
    md_write(data,",\"増加運動エネルギー\":");
    write_quantity(data,&energy->value,energy->unit);
    md_write(data,",\"間隙電圧\":");
    write_quantity(data,&voltage->value,voltage->unit);
    md_write(data,",\"同期位相\":");
    if (pi_phase) write_quantity(data,&pi_multiple,"unit.pi-radian");
    else write_quantity(data,&angle->value,angle->unit);
    md_write(data,"}");
    *measure=COMPARE_SCALAR;
    return "周回数";
}

static const char *choice_magnetic_model(ScienceSpan question,MdWriter *data,ChoiceMeasure *measure,
                                         ChoiceNumber *numbers)
{
    unsigned zeeman=premise_presence(question,"zeeman",NULL) |
                    premise_presence(question,"paramagnetic coupling",NULL) |
                    premise_presence(question,"ゼーマン",NULL);
    unsigned synchro=premise_presence(question,"synchrocyclotron",NULL) |
                     premise_presence(question,"シンクロサイクロトロン",NULL);
    static const char *const count_roles[]={"revolutions","turns","周回数","何周"};
    if (zeeman==PREMISE_AFFIRMED && !synchro)
        return bind_zeeman_scale(question,data,measure,numbers);
    if (synchro==PREMISE_AFFIRMED && !zeeman &&
        magnetic_has(question,count_roles,sizeof count_roles/sizeof *count_roles))
        return bind_synchrocyclotron_turns(question,data,measure,numbers);
    return NULL;
}

#endif
