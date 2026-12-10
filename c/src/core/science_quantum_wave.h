#ifndef MD_SCIENCE_QUANTUM_WAVE_H
#define MD_SCIENCE_QUANTUM_WAVE_H

static bool wave_exact_root(const Scalar *square,Scalar *root)
{
    char *end;
    double numerator=strtod(square->text,&end);
    double denominator=*end=='/' ? strtod(end+1,NULL) : 1.0;
    Scalar a,b,candidate,check;
    if (!scalar_from_double(round(sqrt(numerator)),&a) ||
        !scalar_from_double(round(sqrt(denominator)),&b) ||
        !scalar_op(&candidate,&a,&b,MD_MATH_DIVIDE) ||
        !scalar_op(&check,&candidate,&candidate,MD_MATH_MULTIPLY) ||
        !scalar_equal(&check,square)) return false;
    *root=candidate;
    return true;
}

static bool wavefunction_normalization(Model *model,int data,MdWriter *writer)
{
    const MdJson *json=model->input;
    Scalar constant,slope,imaginary,bounds[2],width,endpoint[2],remaining;
    if (!model_shape(model,data,MD_JSON_OBJECT,5u) ||
        !model_number(model,md_json_get(json,data,"定数項"),&constant) ||
        !model_number(model,md_json_get(json,data,"傾き"),&slope) ||
        !model_number(model,md_json_get(json,data,"虚部"),&imaginary) ||
        !scalar_pair(model,md_json_get(json,data,"区間"),bounds)) return false;
    if (!scalar_op(&width,&bounds[1],&bounds[0],MD_MATH_SUBTRACT) ||
        !scalar_op(&remaining,&imaginary,&imaginary,MD_MATH_MULTIPLY) ||
        !scalar_op(&remaining,&remaining,&width,MD_MATH_MULTIPLY) ||
        !scalar_op(&remaining,&one,&remaining,MD_MATH_SUBTRACT))
        return model_stop(model,"SCIENCE_RESOURCE_LIMIT");
    if (!model_domain(model,scalar_positive(&width) && remaining.text[0]!='-')) return false;
    for (size_t i=0;i<2u;++i) {
        if (!scalar_op(&endpoint[i],&slope,&bounds[i],MD_MATH_MULTIPLY) ||
            !scalar_op(&endpoint[i],&endpoint[i],&constant,MD_MATH_ADD))
            return model_stop(model,"SCIENCE_RESOURCE_LIMIT");
        if (!model_domain(model,scalar_positive(&endpoint[i]))) return false;
    }

    Scalar normalization=zero,square=zero;
    bool exact_square=scalar_equal(&remaining,&zero) || scalar_equal(&slope,&zero);
    bool approximate=false;
    if (!scalar_equal(&remaining,&zero)) {
        if (!scalar_op(&square,&remaining,&endpoint[0],MD_MATH_MULTIPLY) ||
            !scalar_op(&square,&square,&width,MD_MATH_DIVIDE))
            return model_stop(model,"SCIENCE_RESOURCE_LIMIT");
        approximate=!exact_square || !wave_exact_root(&square,&normalization);
    }
    if (approximate) {
        double squared;
        if (!scalar_to_double(&square,&squared) || squared<=0.0)
            return model_stop(model,"SCIENCE_RESOURCE_LIMIT");
        if (!exact_square) {
            Scalar change,relative;
            double delta,adjustment;
            if (!scalar_op(&change,&slope,&width,MD_MATH_MULTIPLY) ||
                !scalar_op(&relative,&change,&endpoint[0],MD_MATH_DIVIDE) ||
                !scalar_to_double(&relative,&delta))
                return model_stop(model,"SCIENCE_RESOURCE_LIMIT");
            if (delta<=-0.5) {
                double start,end;
                if (!scalar_to_double(&endpoint[0],&start) || start<=0.0 ||
                    !scalar_to_double(&endpoint[1],&end) || end<=0.0)
                    return model_stop(model,"SCIENCE_RESOURCE_LIMIT");
                adjustment=delta/(log(end)-log(start));
            } else {
                adjustment=delta==0.0 ? 1.0 : delta/log1p(delta);
            }
            squared*=adjustment;
        }
        if (!isfinite(squared) || squared<=0.0 ||
            !scalar_from_double(sqrt(squared),&normalization))
            return model_stop(model,"SCIENCE_RESOURCE_LIMIT");
    }

    md_write(model->proof,"{\"根拠\":\"積分 ∫|ψ(x)|² dx=1。一次式の逆数の積分を用いる。\"}");
    md_write(writer,",\"区間上の波動関数\":\"N/sqrt(a+b*x)+i*c\",\"選ぶ根\":\"非負の実数\","
                    "\"規格化条件\":\"区間上のノルムの二乗が1\",");
    write_named_scalar(writer,"規格化定数",&normalization);
    if (exact_square) {
        md_write(writer,",");
        write_named_scalar(writer,"規格化定数の二乗",&square);
    }
    if (approximate) write_approximation(model,writer);
    return writer->ok && model->proof->ok;
}

enum { WELL_PARTICLES_LIMIT=10, WELL_ENERGY_COUNT=3 };

static void well_keep_energy(unsigned energies[WELL_ENERGY_COUNT],unsigned energy)
{
    for (size_t i=0;i<WELL_ENERGY_COUNT;++i) {
        if (energy==energies[i]) return;
        if (energy<energies[i]) {
            unsigned previous=energies[i];
            energies[i]=energy;
            energy=previous;
        }
    }
}

static bool infinite_well_fermion_energies(Model *model,int data,MdWriter *writer)
{
    Scalar supplied;
    long count;
    if (!model_shape(model,data,MD_JSON_OBJECT,2u) ||
        !model_number(model,md_json_get(model->input,data,"粒子数"),&supplied)) return false;
    if (!model_domain(model,bounded_integer(&supplied,&count) &&
        count>=1 && count<=WELL_PARTICLES_LIMIT)) return false;

    unsigned particles=(unsigned)count,ground=0;
    for (unsigned i=0;i<particles;++i) {
        unsigned orbital=1u+i/2u;
        ground+=orbital*orbital;
    }
    unsigned highest=(particles+1u)/2u;
    /* Promoting one particle to each of the next two orbitals gives two distinct upper levels. */
    unsigned ceiling=ground-highest*highest+(highest+2u)*(highest+2u);
    unsigned levels[WELL_PARTICLES_LIMIT+1u][WELL_ENERGY_COUNT];
    for (unsigned i=0;i<=particles;++i)
        for (size_t j=0;j<WELL_ENERGY_COUNT;++j) levels[i][j]=ceiling+1u;
    levels[0][0]=0;
    for (unsigned orbital=1u;orbital*orbital<=ceiling;++orbital) {
        unsigned energy=orbital*orbital;
        /* Descending particle counts keep the source rows at the preceding orbital. */
        for (unsigned i=particles;i>0;--i) {
            for (unsigned occupied=1u;occupied<=2u && occupied<=i;++occupied) {
                for (size_t j=0;j<WELL_ENERGY_COUNT;++j) {
                    unsigned sum=levels[i-occupied][j]+occupied*energy;
                    if (sum<=ceiling) well_keep_energy(levels[i],sum);
                }
            }
        }
    }
    md_write(model->proof,"{\"根拠\":\"単粒子準位はn² E1。パウリの排他原理により各準位の占有数は0〜2。\"}");
    md_write(writer,",\"エネルギー基準\":\"一粒子の基底エネルギーE1\",\"エネルギー順位\":[");
    for (size_t i=0;i<WELL_ENERGY_COUNT;++i) {
        Scalar value;
        (void)snprintf(value.text,sizeof value.text,"%u",levels[particles][i]);
        if (i) md_write(writer,",");
        write_quantity(writer,&value,"unit.well-ground-energy");
    }
    md_write(writer,"]");
    return writer->ok && model->proof->ok;
}

static int wave_inequality(ScienceSpan *text)
{
    if (choice_token(text,"≤") || choice_token(text,"<=") || choice_token(text,"<")) return -1;
    if (choice_token(text,"≥") || choice_token(text,">=") || choice_token(text,">")) return 1;
    return 0;
}

static bool wave_bound(Scalar bounds[2],unsigned *known,unsigned index,const Scalar *number)
{
    unsigned bit=1u<<index;
    if ((*known&bit) && !scalar_equal(&bounds[index],number)) return false;
    *known|=bit;
    bounds[index]=*number;
    return true;
}

static bool wave_term_end(ScienceSpan text)
{
    ScienceSpan tail=choice_trim(text);
    return tail.begin==tail.end || (!strchr("+-*/^=\\",*tail.begin) &&
           (tail.begin!=text.begin || !choice_word(*tail.begin)));
}

static bool wave_interval(ScienceSpan text,Scalar bounds[2])
{
    unsigned known=0;
    for (const char *at=text.begin;at<text.end;++at) {
        if (at!=text.begin && (choice_word(at[-1]) || strchr(".+-/",at[-1]))) continue;
        ScienceSpan cursor={at,text.end};
        Scalar number;
        if (choice_prefix(cursor,"x") && (at+1==text.end || !choice_word(at[1]))) {
            ++cursor.begin;
            int direction=wave_inequality(&cursor);
            if (direction && (!choice_scalar(&cursor,&number) || !wave_term_end(cursor) ||
                !wave_bound(bounds,&known,direction<0 ? 1u : 0u,&number))) return false;
        } else if (choice_scalar(&cursor,&number)) {
            int direction=wave_inequality(&cursor);
            if (direction && choice_token(&cursor,"x") &&
                (cursor.begin==cursor.end || !choice_word(*cursor.begin)) &&
                !wave_bound(bounds,&known,direction<0 ? 0u : 1u,&number)) return false;
        }
    }
    return known==3u;
}

static bool wave_symbol(ScienceSpan *text,char *symbol)
{
    ScienceSpan token=choice_trim(*text);
    if (token.begin==token.end) return false;
    char lower=choice_lower(*token.begin);
    if (lower<'a' || lower>'z' || (token.end-token.begin>1 && choice_word(token.begin[1])))
        return false;
    *symbol=*token.begin;
    text->begin=token.begin+1;
    return true;
}

static bool wave_target(ScienceSpan text,char *requested)
{
    static const char *const requests[]={"value of","solve for","what is","determine","calculate","find"};
    *requested=0;
    for (size_t i=0;i<sizeof requests/sizeof *requests;++i) {
        ScienceSpan rest=text;
        const char *role;
        while ((role=choice_phrase(rest,requests[i]))!=NULL) {
            rest.begin=role+strlen(requests[i]);
            ScienceSpan target=rest;
            const char *close=choice_token(&target,"(") ? ")" : choice_token(&target,"$") ? "$" : NULL;
            char name;
            if (!wave_symbol(&target,&name) || (close && !choice_token(&target,close))) continue;
            target=choice_trim(target);
            if (target.begin!=target.end && !strchr(".,;:?!",*target.begin) &&
                choice_phrase(target,"for")!=target.begin &&
                choice_phrase(target,"in")!=target.begin &&
                choice_phrase(target,"when")!=target.begin &&
                choice_phrase(target,"so that")!=target.begin) continue;
            if (*requested && *requested!=name) return false;
            *requested=name;
        }
    }
    return true;
}

static bool wave_expression_start(ScienceSpan text,const char *numerator,size_t *groups)
{
    static const char *const descriptions[]={
        "wave function","wavefunction","wave function is","wavefunction is",
        "given by","defined by","of the form","波動関数"
    };
    *groups=0;
    while (numerator>text.begin && (choice_space(numerator[-1]) || numerator[-1]=='(')) {
        --numerator;
        if (*numerator=='(') ++*groups;
    }
    if (numerator>text.begin && numerator[-1]=='$') --numerator;
    while (numerator>text.begin && choice_space(numerator[-1])) --numerator;
    if (numerator==text.begin) return true;
    if (numerator[-1]=='=' || numerator[-1]==':') {
        return numerator-text.begin<2 || !strchr("<>!=:",numerator[-2]);
    }
    for (size_t i=0;i<sizeof descriptions/sizeof *descriptions;++i) {
        size_t size=strlen(descriptions[i]);
        if ((size_t)(numerator-text.begin)<size) continue;
        const char *start=numerator-size;
        if ((start==text.begin || !choice_word(start[-1])) &&
            choice_prefix((ScienceSpan){start,numerator},descriptions[i])) return true;
    }
    return false;
}

static void wave_close_groups(ScienceSpan *text,size_t *groups)
{
    while (*groups) {
        ScienceSpan next=*text;
        if (!choice_token(&next,")")) break;
        *text=next;
        --*groups;
    }
}

static bool wave_formula(ScienceSpan formula,size_t groups,Scalar *constant,
                         Scalar *slope,Scalar *imaginary)
{
    const char *end=choice_token(&formula,"(") ? ")" : choice_token(&formula,"{") ? "}" : NULL;
    if (!end || !choice_scalar(&formula,constant)) return false;
    *slope=zero;
    if (!choice_token(&formula,end)) {
        bool negative=choice_token(&formula,"-");
        if (!negative && !choice_token(&formula,"+")) return false;
        if (choice_scalar(&formula,slope)) (void)choice_token(&formula,"*");
        else *slope=one;
        if (!choice_token(&formula,"x") || !choice_token(&formula,end)) return false;
        if (negative) scalar_negative(slope);
    }
    wave_close_groups(&formula,&groups);
    *imaginary=zero;
    ScienceSpan imaginary_term=formula;
    bool negative=choice_token(&imaginary_term,"-");
    if (negative || choice_token(&imaginary_term,"+")) {
        if (choice_scalar(&imaginary_term,imaginary)) (void)choice_token(&imaginary_term,"*");
        else *imaginary=one;
        if (!choice_token(&imaginary_term,"i") ||
            (imaginary_term.begin!=imaginary_term.end && choice_word(*imaginary_term.begin))) return false;
        if (negative) scalar_negative(imaginary);
        formula=imaginary_term;
        wave_close_groups(&formula,&groups);
    }
    ScienceSpan tail=choice_trim(formula);
    if (groups) return false;
    (void)choice_token(&tail,"$");
    tail=choice_trim(tail);
    if (tail.begin==tail.end || strchr(",;?!",*tail.begin)) return true;
    if (*tail.begin=='.') return tail.end-tail.begin==1 || !choice_digit(tail.begin[1]);
    return choice_phrase(tail,"for")==tail.begin || choice_phrase(tail,"on")==tail.begin ||
           choice_phrase(tail,"where")==tail.begin || choice_phrase(tail,"when")==tail.begin ||
           choice_phrase(tail,"if")==tail.begin || choice_prefix(tail,"。") || choice_prefix(tail,"、");
}

static bool wave_expression(ScienceSpan text,char target,Scalar *constant,Scalar *slope,Scalar *imaginary)
{
    bool found=false;
    text=choice_trim(text);
    for (const char *at=text.begin;at<text.end;++at) {
        if (choice_space(*at) || (at!=text.begin && choice_word(at[-1]))) continue;
        ScienceSpan formula={at,text.end};
        char name;
        size_t groups;
        if (!wave_symbol(&formula,&name) || (target && name!=target) ||
            !wave_expression_start(text,at,&groups) || !choice_token(&formula,"/") ||
            (!choice_token(&formula,"sqrt") && !choice_token(&formula,"\\sqrt"))) continue;
        if (found || !wave_formula(formula,groups,constant,slope,imaginary)) return false;
        found=true;
    }
    return found;
}

static bool wave_question(ScienceSpan question,MdWriter *data)
{
    if (!choice_phrase(question,"wave function") && !choice_phrase(question,"wavefunction") &&
        !choice_phrase(question,"波動関数")) return false;
    char target;
    if (!wave_target(question,&target)) return false;
    bool normalization=choice_phrase(question,"normalization") || choice_phrase(question,"normalize") ||
        choice_phrase(question,"normalisation") || choice_phrase(question,"normalise") ||
        premise_presence(question,"normalized",NULL)==PREMISE_AFFIRMED ||
        premise_presence(question,"normalised",NULL)==PREMISE_AFFIRMED ||
        choice_phrase(question,"規格化");
    bool finite_support=choice_phrase(question,"zero elsewhere") || choice_phrase(question,"zero otherwise") ||
        choice_phrase(question,"zero outside") || choice_phrase(question,"区間外ではゼロ");
    if (!normalization && !(target && finite_support)) return false;
    Scalar constant,slope,imaginary,bounds[2];
    if (!wave_expression(question,target,&constant,&slope,&imaginary) ||
        !wave_interval(question,bounds)) return false;
    md_write(data,"{\"モデル\":\"波動関数の規格化\",");
    write_named_scalar(data,"定数項",&constant);
    md_write(data,",");
    write_named_scalar(data,"傾き",&slope);
    md_write(data,",");
    write_named_scalar(data,"虚部",&imaginary);
    md_write(data,",\"区間\":[");
    write_scalar(data,&bounds[0]);
    md_write(data,",");
    write_scalar(data,&bounds[1]);
    md_write(data,"]}");
    return data->ok;
}

static bool well_particle_count(ScienceSpan before_spin,Scalar *number)
{
    static const char *const words[]={
        "one","two","three","four","five","six","seven","eight","nine","ten"
    };
    before_spin=choice_trim(before_spin);
    const char *identical=choice_phrase(before_spin,"identical");
    if (identical && choice_trim((ScienceSpan){identical+strlen("identical"),before_spin.end}).begin==before_spin.end)
        before_spin=choice_trim((ScienceSpan){before_spin.begin,identical});
    else return false;
    const char *start=before_spin.end;
    while (start>before_spin.begin && choice_word(start[-1])) --start;
    if (start==before_spin.end) return false;
    ScienceSpan token={start,before_spin.end};
    ScienceSpan numeric=token;
    if (choice_scalar(&numeric,number) && numeric.begin==numeric.end) {
        if (start>before_spin.begin && strchr("+-./",start[-1])) return false;
        return true;
    }
    for (size_t i=0;i<sizeof words/sizeof *words;++i) {
        if (strlen(words[i])==(size_t)(token.end-token.begin) && choice_prefix(token,words[i])) {
            (void)snprintf(number->text,sizeof number->text,"%u",(unsigned)i+1u);
            return true;
        }
    }
    return false;
}

static bool well_question(ScienceSpan question,MdWriter *data)
{
    const char *spin=choice_phrase(question,"spin-1/2 particles");
    if (!spin) spin=choice_phrase(question,"spin-½ particles");
    if (!spin || !(premise_presence(question,"one-dimensional infinite potential well",NULL)==PREMISE_AFFIRMED ||
        premise_presence(question,"one-dimensional infinite square well",NULL)==PREMISE_AFFIRMED) ||
        (!choice_phrase(question,"energy") && !choice_phrase(question,"energies")) ||
        (!choice_phrase(question,"three lowest") && !choice_phrase(question,"lowest three") &&
         !(choice_phrase(question,"ground state") && choice_phrase(question,"first two excited")) &&
         !(choice_phrase(question,"ground state") && choice_phrase(question,"first excited") &&
           choice_phrase(question,"second excited"))) ||
        (!choice_phrase(question,"E1") && !choice_phrase(question,"E_1") &&
         !choice_phrase(question,"E₁") && !choice_phrase(question,"single-particle ground state") &&
         !choice_phrase(question,"one-particle ground state")) ||
        choice_phrase(question,"polarized") || choice_phrase(question,"polarised") ||
        (choice_phrase(question,"interacting") && !choice_phrase(question,"non-interacting")) ||
        premise_presence(question,"interaction",NULL)==PREMISE_AFFIRMED) return false;
    Scalar number;
    if (!well_particle_count((ScienceSpan){question.begin,spin},&number)) return false;
    md_write(data,"{\"モデル\":\"無限井戸の多体エネルギー\",");
    write_named_scalar(data,"粒子数",&number);
    md_write(data,"}");
    return data->ok;
}

static const char *choice_quantum_wave(ScienceSpan question,MdWriter *data,ChoiceMeasure *measure)
{
    if (wave_question(question,data)) {
        *measure=COMPARE_SCALAR;
        return "規格化定数";
    }
    if (well_question(question,data)) {
        *measure=COMPARE_TUPLE;
        return "エネルギー順位";
    }
    return NULL;
}

#endif
