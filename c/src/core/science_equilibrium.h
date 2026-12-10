#ifndef MD_SCIENCE_EQUILIBRIUM_H
#define MD_SCIENCE_EQUILIBRIUM_H

enum { COMPLEX_METAL, COMPLEX_LIGAND, COMPLEX_BOUND, COMPLEX_SPECIES };

static const char *const complex_total_keys[]={"金属全濃度","配位子全濃度"};
static const char *const complex_result_keys[]={"遊離金属濃度","遊離配位子濃度","錯体濃度"};

static bool complex_formation_equilibrium(Model *model,int data,MdWriter *writer)
{
    const MdJson *json=model->input;
    Scalar totals[2],constant,result[COMPLEX_SPECIES];
    if (!model_shape(model,data,MD_JSON_OBJECT,4u) ||
        !model_number(model,md_json_get(json,data,"生成定数"),&constant) ||
        !model_domain(model,scalar_positive(&constant))) return false;
    for (size_t i=0;i<2u;++i)
        if (!read_concentration_moles_per_litre(model,md_json_get(json,data,complex_total_keys[i]),&totals[i]) ||
            !model_domain(model,totals[i].text[0]!='-')) return false;
    if (scalar_equal(&totals[0],&zero) || scalar_equal(&totals[1],&zero)) {
        result[0]=totals[0];
        result[1]=totals[1];
        result[COMPLEX_BOUND]=zero;
    } else {
        Scalar difference;
        double excess,small,large,k;
        if (!scalar_op(&difference,&totals[0],&totals[1],MD_MATH_SUBTRACT))
            return model_stop(model,"SCIENCE_RESOURCE_LIMIT");
        unsigned limited=difference.text[0]=='-' ? COMPLEX_METAL : COMPLEX_LIGAND;
        unsigned abundant=1u-limited;
        if (!scalar_to_double(&difference,&excess) ||
            !scalar_to_double(&totals[limited],&small) ||
            !scalar_to_double(&totals[abundant],&large) ||
            !scalar_to_double(&constant,&k) || small<=0.0 || k<=0.0)
            return model_stop(model,"SCIENCE_RESOURCE_LIMIT");

        /* u is free limiting species: u²+(|M_T-L_T|+1/K)u-small/K=0.
           Use rationalized roots for both u and [ML] to avoid cancellation. */
        excess=fabs(excess);
        double inverse=1.0/k;
        double half_linear=0.5*excess+0.5*inverse;
        double half_sum=0.5*half_linear+0.5*hypot(half_linear,sqrt(small)*sqrt(inverse));
        double free_small=small*((0.5*inverse)/half_sum);
        double bound=small*((0.5*large)/(0.5*small+half_sum));
        if (free_small<=0.0 || bound<=0.0 ||
            !scalar_from_double(free_small,&result[limited]) ||
            !scalar_from_double(excess+free_small,&result[abundant]) ||
            !scalar_from_double(bound,&result[COMPLEX_BOUND]))
            return model_stop(model,"SCIENCE_RESOURCE_LIMIT");
        write_approximation(model,writer);
    }
    md_write(writer,",\"生成定数の規約\":\"K=[ML]/([M][L])。濃度はmol/L、KはL/mol。条件付き定数の場合、遊離濃度はその定義に従う。\"");
    md_write(writer,",\"物質収支\":\"M_T=[M]+[ML]、L_T=[L]+[ML]。入力は混合後の分析全濃度。\"");
    for (size_t i=0;i<COMPLEX_SPECIES;++i) {
        const char *key=complex_result_keys[i];
        md_write(writer,",");
        md_quote_n(writer,key,strlen(key));
        md_write(writer,":");
        write_quantity(writer,&result[i],"unit.mole-per-litre");
    }
    if (model->conversion_count) md_write(model->proof,",");
    md_write(model->proof,"{\"関係\":\"一核一配位子錯体の濃度生成定数と物質収支\","
                          "\"出所\":\"https://books.rsc.org/books/edited-volume/2137/chapter/7793312/"
                          "Thermodynamic-Measurements-Potentiometry-UV-Vis\"}");
    return true;
}

static const struct { const char *term; unsigned species; } complex_names[]={
    {"ca-edta",COMPLEX_BOUND},{"ca edta",COMPLEX_BOUND},{"caedta",COMPLEX_BOUND},
    {"calcium-edta",COMPLEX_BOUND},{"cay",COMPLEX_BOUND},{"カルシウムedta錯体",COMPLEX_BOUND},
    {"complex",COMPLEX_BOUND},{"錯体",COMPLEX_BOUND},{"ml",COMPLEX_BOUND},
    {"calcium",COMPLEX_METAL},{"カルシウム",COMPLEX_METAL},
    {"ca2+",COMPLEX_METAL},{"ca²⁺",COMPLEX_METAL},{"ca^{2+}",COMPLEX_METAL},
    {"ca^2+",COMPLEX_METAL},{"ca",COMPLEX_METAL},
    {"metal",COMPLEX_METAL},{"金属",COMPLEX_METAL},{"m",COMPLEX_METAL},
    {"edta",COMPLEX_LIGAND},{"ligand",COMPLEX_LIGAND},{"配位子",COMPLEX_LIGAND},{"l",COMPLEX_LIGAND},
    {"scn",COMPLEX_LIGAND},{"thiocyanate",COMPLEX_LIGAND},{"チオシアン酸",COMPLEX_LIGAND}
};

static unsigned complex_species_match(ScienceSpan *text,bool numeric_suffix)
{
    *text=choice_trim(*text);
    for (size_t i=0;i<sizeof complex_names/sizeof *complex_names;++i) {
        const char *name=complex_names[i].term;
        size_t length=strlen(name);
        if (choice_prefix(*text,name) &&
            (text->begin+length==text->end || !choice_word(text->begin[length]) ||
             (numeric_suffix && choice_digit(text->begin[length])))) {
            text->begin+=length;
            return complex_names[i].species;
        }
    }
    return COMPLEX_SPECIES;
}

static unsigned complex_species_at(ScienceSpan *text)
{
    return complex_species_match(text,false);
}

static bool complex_single_ligand(ScienceSpan text)
{
    /* EDTA forms a 1:1 complex in the single-metal model. */
    return choice_phrase(text,"1:1") || choice_phrase(text,"one-to-one") ||
           choice_phrase(text,"edta") || choice_phrase(text,"caedta") ||
           choice_phrase(text,"cay") || choice_phrase(text,"m + l ⇌ ml") ||
           choice_phrase(text,"m+l⇌ml") || choice_phrase(text,"一対一");
}

static const char *complex_first_phrase(ScienceSpan text,const char *const terms[],size_t count)
{
    const char *first=NULL;
    for (size_t i=0;i<count;++i) {
        const char *found=choice_phrase(text,terms[i]);
        if (found && (!first || found<first)) first=found;
    }
    return first;
}

static unsigned complex_target(ScienceSpan text)
{
    static const char *const requests[]={"what","calculate","determine","find","求め","いくら"};
    const char *request=complex_first_phrase(text,requests,sizeof requests/sizeof *requests);
    if (request) text.begin=request;
    for (unsigned i=0;i<COMPLEX_SPECIES;++i)
        if (choice_phrase(text,complex_result_keys[i])) return i;
    const char *at=choice_phrase(text,"concentration of");
    if (at) {
        ScienceSpan qualifier={text.begin,at};
        if (choice_phrase(qualifier,"total") || choice_phrase(qualifier,"analytical") ||
            choice_phrase(qualifier,"formal")) return COMPLEX_SPECIES;
        ScienceSpan role={at+sizeof "concentration of"-1u,text.end};
        (void)choice_token(&role,"free");
        (void)choice_token(&role,"the");
        (void)choice_token(&role,"free");
        (void)choice_token(&role,"[");
        return complex_species_at(&role);
    }
    at=choice_phrase(text,"concentration");
    if (!at) return COMPLEX_SPECIES;
    text.end=at;
    if (choice_phrase(text,"total") || choice_phrase(text,"analytical") ||
        choice_phrase(text,"formal")) return COMPLEX_SPECIES;
    text=choice_trim(text);
    static const char *const qualifiers[]={"ions","ion","species"};
    for (size_t i=0;i<sizeof qualifiers/sizeof *qualifiers;++i) {
        size_t length=strlen(qualifiers[i]);
        if ((size_t)(text.end-text.begin)>length && choice_space(*(text.end-length-1)) &&
            choice_prefix((ScienceSpan){text.end-length,text.end},qualifiers[i])) {
            text.end-=length;
            break;
        }
    }
    unsigned target=COMPLEX_SPECIES;
    for (size_t i=0;i<sizeof complex_names/sizeof *complex_names;++i) {
        size_t length=strlen(complex_names[i].term);
        ScienceSpan before=choice_trim(text);
        if ((size_t)(before.end-before.begin)<length) continue;
        before.begin=before.end-length;
        if (before.begin!=text.begin && choice_word(before.begin[-1])) continue;
        if (complex_species_at(&before)==complex_names[i].species && before.begin==before.end) {
            target=complex_names[i].species;
            break;
        }
    }
    return target;
}

static bool complex_logarithmic_constant(ScienceSpan before)
{
    before=choice_trim(before);
    if (before.begin!=before.end && before.end[-1]=='(') --before.end;
    before=choice_trim(before);
    const char *word=before.end;
    while (word!=before.begin && choice_word(word[-1])) --word;
    ScienceSpan name={word,before.end};
    return choice_phrase(name,"log") || choice_phrase(name,"log10") ||
           choice_phrase(name,"log_10") || choice_phrase(name,"ln");
}

static bool complex_constant_value(ScienceSpan question,Scalar *constant)
{
    static const char *const names[]={
        "formation constant","stability constant","生成定数","形成定数","安定度定数",
        "k_f","kf","k_1","k₁","k"
    };
    bool given=false;
    for (size_t i=0;i<sizeof names/sizeof *names;++i) {
        ScienceSpan search=question;
        const char *at;
        while ((at=choice_phrase(search,names[i]))) {
            search.begin=at+strlen(names[i]);
            if (complex_logarithmic_constant((ScienceSpan){question.begin,at})) return false;
            ScienceSpan rest=search;
            bool generic=!strcmp(names[i],"k");
            if (generic) {
                ScienceSpan species=rest;
                if (complex_species_at(&species)==COMPLEX_BOUND) rest=species;
                else if (choice_phrase(question,"dissociation constant") ||
                         choice_phrase(question,"解離定数")) continue;
            }
            if (!choice_token(&rest,"=") && !choice_token(&rest,"＝") &&
                !choice_token(&rest,":") && !choice_token(&rest,"is") &&
                !choice_token(&rest,"of")) continue;
            Scalar candidate;
            if (!choice_scalar(&rest,&candidate)) continue;
            static const char *const inverse_units[]={
                "L/mol","L mol^-1","L mol^{-1}","L mol⁻¹","M^-1","M^{-1}","M⁻¹"
            };
            ScienceSpan unit=choice_trim(rest);
            bool recognized=false;
            for (size_t j=0;j<sizeof inverse_units/sizeof *inverse_units;++j) {
                size_t length=strlen(inverse_units[j]);
                if ((size_t)(unit.end-unit.begin)>=length && !memcmp(unit.begin,inverse_units[j],length) &&
                    (unit.begin+length==unit.end || !choice_word(unit.begin[length]))) {
                    recognized=true;
                    break;
                }
            }
            if (!recognized && unit.begin!=unit.end && choice_word(*unit.begin) &&
                !choice_prefix(unit,"at ") && !choice_prefix(unit,"for ") &&
                !choice_prefix(unit,"and ")) return false;
            if (given && !scalar_equal(constant,&candidate)) return false;
            *constant=candidate;
            given=true;
        }
    }
    return given;
}

static unsigned complex_input_species(ScienceSpan before,ScienceSpan after)
{
    (void)choice_token(&after,"の");
    (void)choice_token(&after,"of");
    (void)choice_token(&after,"stoichiometric");
    (void)choice_token(&after,"stochiometric");
    (void)choice_token(&after,"solution of");
    (void)choice_token(&after,"the");
    if (choice_prefix(after,"free ") || choice_prefix(after,"unbound ")) return COMPLEX_SPECIES;
    unsigned species=complex_species_at(&after);
    if (species!=COMPLEX_SPECIES) return species;
    static const char *const totals[]={
        "total metal concentration","analytical metal concentration",
        "total ligand concentration","analytical ligand concentration"
    };
    for (size_t i=0;i<sizeof totals/sizeof *totals;++i)
        if (choice_phrase(before,totals[i])) return (unsigned)(i/2u);
    for (unsigned i=0;i<2u;++i)
        if (choice_phrase(before,complex_total_keys[i])) return i;
    return COMPLEX_SPECIES;
}

static const char *choice_complex_formation(ScienceSpan question,MdWriter *data,
                                            ChoiceMeasure *measure,ChoiceNumber *numbers)
{
    if (!complex_single_ligand(question)) return NULL;
    unsigned target=complex_target(question);
    if (target==COMPLEX_SPECIES ||
        (choice_phrase(question,"pH") && !choice_phrase(question,"conditional") &&
         !choice_phrase(question,"条件付き"))) return NULL;
    Scalar constant;
    if (!complex_constant_value(question,&constant)) return NULL;
    size_t count=choice_observations(question,numbers);
    const ChoiceNumber *totals[COMPLEX_SPECIES]={NULL,NULL,NULL};
    const char *previous=question.begin;
    for (size_t i=0;i<count;++i) {
        if (numbers[i].dimension==CHOICE_VOLUME) return NULL;
        if (numbers[i].dimension!=CHOICE_CONCENTRATION) continue;
        unsigned species=complex_input_species((ScienceSpan){previous,numbers[i].begin},
                                               (ScienceSpan){numbers[i].end,question.end});
        if (species==COMPLEX_SPECIES || totals[species]) return NULL;
        totals[species]=&numbers[i];
        previous=numbers[i].end;
    }
    if (totals[COMPLEX_BOUND]) {
        if (totals[COMPLEX_METAL] || totals[COMPLEX_LIGAND]) return NULL;
        totals[COMPLEX_METAL]=totals[COMPLEX_LIGAND]=totals[COMPLEX_BOUND];
    }
    if (!totals[COMPLEX_METAL] || !totals[COMPLEX_LIGAND]) return NULL;
    md_write(data,"{\"モデル\":\"一対一錯形成の平衡\",\"生成定数\":");
    write_scalar(data,&constant);
    for (size_t i=0;i<2u;++i) {
        md_write(data,",");
        md_quote_n(data,complex_total_keys[i],strlen(complex_total_keys[i]));
        md_write(data,":");
        write_quantity(data,&totals[i]->value,totals[i]->unit);
    }
    md_write(data,"}");
    *measure=COMPARE_CONCENTRATION;
    return complex_result_keys[target];
}


enum { COMPLEX_DISTRIBUTION_LIMIT=16 };

static bool complex_species_distribution(Model *model,int data,MdWriter *writer)
{
    const MdJson *json=model->input;
    int list=md_json_get(json,data,"累積生成定数");
    Scalar ligand,index;
    if (!model_shape(model,data,MD_JSON_OBJECT,4u) || !node_kind(json,list,MD_JSON_ARRAY) ||
        !size_of(json,list)) return model_stop(model,"SCIENCE_INPUT_INVALID");
    size_t count=size_of(json,list);
    if (count>COMPLEX_DISTRIBUTION_LIMIT) return model_stop(model,"SCIENCE_RESOURCE_LIMIT");
    if (!read_concentration_moles_per_litre(model,md_json_get(json,data,"遊離配位子濃度"),&ligand) ||
        !model_number(model,md_json_get(json,data,"対象配位数"),&index)) return false;
    long target=-1;
    if (!model_domain(model,ligand.text[0]!='-' && bounded_integer(&index,&target) &&
                      target>=0 && (size_t)target<=count)) return false;

    Scalar power=one,sum=one,weight=target==0L ? one : zero;
    size_t n=1u;
    for (int node=json->nodes[list].child;node>=0;node=json->nodes[node].next,++n) {
        Scalar beta,term;
        if (!model_number(model,node,&beta) || !model_domain(model,scalar_positive(&beta))) return false;
        if (!scalar_op(&power,&power,&ligand,MD_MATH_MULTIPLY) ||
            !scalar_op(&term,&beta,&power,MD_MATH_MULTIPLY) ||
            !scalar_op(&sum,&sum,&term,MD_MATH_ADD))
            return model_stop(model,"SCIENCE_RESOURCE_LIMIT");
        if (n==(size_t)target) weight=term;
    }
    Scalar fraction;
    if (!scalar_op(&fraction,&weight,&sum,MD_MATH_DIVIDE))
        return model_stop(model,"SCIENCE_RESOURCE_LIMIT");

    md_write(writer,",\"対象配位数\":");
    write_scalar(writer,&index);
    md_write(writer,",\"分率\":");
    write_scalar(writer,&fraction);
    md_write(writer,",\"生成定数の規約\":\"βₙ=[MLₙ]/([M][L]ⁿ)。[L]はmol/Lで指定する遊離配位子濃度。"
                    "βₙは累積値で、段階定数K₁…Kₙの積。β₀=1。\"");
    md_write(writer,",\"前提\":\"指定した単核種M、ML₁からMLₙまでで金属の物質収支が閉じる。"
                    "濃度基準の定数を用い、活量係数は定数に含めるか無視できる条件を前提とする。"
                    "遊離配位子濃度を投入全濃度から推定しない。\"");
    if (model->conversion_count) md_write(model->proof,",");
    md_write(model->proof,"{\"関係\":\"累積生成定数と単核錯体の生成分率\","
                          "\"出所\":\"https://books.rsc.org/books/edited-volume/2137/chapter/7793312/"
                          "Thermodynamic-Measurements-Potentiometry-UV-Vis\"}");
    return true;
}

static bool complex_beta_index(ScienceSpan *text,long *index)
{
    ScienceSpan rest=*text;
    (void)choice_token(&rest,"_");
    static const char *const subscripts[]={"₀","₁","₂","₃","₄","₅","₆","₇","₈","₉"};
    for (size_t i=0;i<sizeof subscripts/sizeof *subscripts;++i)
        if (choice_token(&rest,subscripts[i])) {
            *index=(long)i;
            *text=rest;
            return true;
        }
    if (!choice_exponent_group(&rest,index)) return false;
    *text=rest;
    return true;
}

static bool complex_beta_unit(ScienceSpan suffix,long n)
{
    suffix=choice_trim(suffix);
    if (suffix.begin==suffix.end || !choice_word(*suffix.begin) ||
        choice_prefix(suffix,"and ") || choice_prefix(suffix,"at ") ||
        choice_prefix(suffix,"for ") || choice_prefix(suffix,"where ")) return true;
    if (n==1 && (choice_token(&suffix,"L/mol"))) return true;
    if (*suffix.begin!='M') return false;
    ++suffix.begin;
    if (!choice_token(&suffix,"^")) return n==1 && choice_token(&suffix,"⁻¹");
    long power;
    return choice_exponent_group(&suffix,&power) && power==-n;
}

static size_t complex_beta_series(ScienceSpan question,Scalar beta[COMPLEX_DISTRIBUTION_LIMIT])
{
    size_t largest=0;
    for (const char *at=question.begin;at<question.end;++at) {
        if (choice_space(*at) || (at!=question.begin && choice_word(at[-1]))) continue;
        ScienceSpan constant={at,question.end};
        if (!choice_token(&constant,"beta") && !choice_token(&constant,"β")) continue;
        long index;
        if (!complex_beta_index(&constant,&index) || !choice_token(&constant,"=")) continue;
        const char *symbol=at>question.begin && at[-1]=='\\' ? at-1 : at;
        if (index<1L || index>COMPLEX_DISTRIBUTION_LIMIT ||
            complex_logarithmic_constant((ScienceSpan){question.begin,symbol})) return 0;
        Scalar value;
        if (!choice_scalar(&constant,&value) || !scalar_positive(&value) ||
            !complex_beta_unit(constant,index)) return 0;
        size_t slot=(size_t)index-1u;
        if (beta[slot].text[0] && !scalar_equal(&beta[slot],&value)) return 0;
        beta[slot]=value;
        if ((size_t)index>largest) largest=(size_t)index;
        at=constant.begin-1;
    }
    for (size_t i=0;i<largest;++i)
        if (!beta[i].text[0]) return 0;
    return largest;
}

static bool complex_ligand_role(ScienceSpan text)
{
    for (size_t i=0;i<sizeof complex_names/sizeof *complex_names;++i)
        if (complex_names[i].species==COMPLEX_LIGAND && choice_phrase(text,complex_names[i].term))
            return true;
    return false;
}

static const ChoiceNumber *complex_free_ligand(ScienceSpan question,ChoiceNumber *numbers)
{
    size_t count=choice_observations(question,numbers);
    const ChoiceNumber *ligand=NULL;
    for (size_t i=0;i<count;++i) {
        if (numbers[i].dimension!=CHOICE_CONCENTRATION) continue;
        ScienceSpan suffix={numbers[i].end,question.end};
        if (choice_token(&suffix,"^") || choice_token(&suffix,"⁻")) continue;
        const char *start=numbers[i].begin,*end=numbers[i].end;
        while (start>question.begin && !premise_boundary(start[-1])) --start;
        while (end<question.end && !premise_boundary(*end)) ++end;
        ScienceSpan before={start,numbers[i].begin};
        ScienceSpan after={numbers[i].end,end};
        ScienceSpan clause={start,end};
        if (choice_phrase(clause,"total") || choice_phrase(clause,"analytical") ||
            choice_phrase(clause,"initial") || choice_phrase(clause,"stock") ||
            choice_phrase(clause,"全濃度") || choice_phrase(clause,"初濃度")) continue;
        (void)choice_token(&after,"of");
        (void)choice_token(&after,"free");
        (void)choice_token(&after,"遊離");
        if (!complex_ligand_role(before) && complex_species_at(&after)!=COMPLEX_LIGAND) continue;
        if (ligand) return NULL;
        ligand=&numbers[i];
    }
    return ligand;
}

static long complex_asked_stage(ScienceSpan text)
{
    static const char *const quantities[]={"fraction","percentage","分率","割合","百分率"};
    static const char *const boundaries[]={"if","given","when","where"};
    const char *request=complex_first_phrase(text,quantities,sizeof quantities/sizeof *quantities);
    if (!request) return -1;
    text.begin=request;
    const char *bound=complex_first_phrase(text,boundaries,sizeof boundaries/sizeof *boundaries);
    if (bound) text.end=bound;
    long stage=(choice_phrase(text,"uncomplexed metal") || choice_phrase(text,"free metal") ||
                choice_phrase(text,"遊離金属")) ? 0 : -1;
    for (const char *at=text.begin;at<text.end;++at) {
        if (choice_space(*at) || (at!=text.begin && choice_word(at[-1]))) continue;
        ScienceSpan term={at,text.end};
        long found=-1;
        if (choice_token(&term,"ML") || choice_token(&term,"配位数")) {
            if (!complex_beta_index(&term,&found)) continue;
        } else if (choice_exponent(&term,&found)) {
            (void)choice_token(&term,"molecules of");
            (void)choice_token(&term,"ions of");
            if (!choice_token(&term,"ligands") &&
                complex_species_at(&term)!=COMPLEX_LIGAND) continue;
        } else {
            if (complex_species_match(&term,true)!=COMPLEX_LIGAND) continue;
            bool group=choice_token(&term,")");
            if (!complex_beta_index(&term,&found)) continue;
            /* A plain final number followed by + or - can be a charge. */
            if (group && term.begin!=term.end && (*term.begin=='+' || *term.begin=='-')) continue;
        }
        if (found<0L || found>COMPLEX_DISTRIBUTION_LIMIT || (stage>=0L && stage!=found)) return -1;
        stage=found;
        at=term.begin-1;
    }
    return stage;
}

static const char *choice_complex_distribution(ScienceSpan question,MdWriter *data,
                                               ChoiceMeasure *measure,ChoiceNumber *numbers)
{
    long stage=complex_asked_stage(question);
    if (stage<0L || choice_phrase(question,"ligand activity") ||
        choice_phrase(question,"配位子の活量")) return NULL;
    Scalar beta[COMPLEX_DISTRIBUTION_LIMIT]={0};
    size_t count=complex_beta_series(question,beta);
    if (!count || (size_t)stage>count) return NULL;
    const ChoiceNumber *ligand=complex_free_ligand(question,numbers);
    if (!ligand) return NULL;

    char index[24];
    (void)snprintf(index,sizeof index,"%ld",stage);
    md_write(data,"{\"モデル\":\"単核錯体の分布\",\"対象配位数\":");
    md_write(data,index);
    md_write(data,",\"遊離配位子濃度\":");
    write_quantity(data,&ligand->value,ligand->unit);
    md_write(data,",\"累積生成定数\":[");
    for (size_t i=0;i<count;++i) {
        if (i) md_write(data,",");
        write_scalar(data,&beta[i]);
    }
    md_write(data,"]}");
    *measure=COMPARE_DISPLAYED_PROBABILITY;
    return "分率";
}
#endif
