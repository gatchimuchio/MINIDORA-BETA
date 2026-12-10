#ifndef MD_SCIENCE_MASS_DIMENSION_H
#define MD_SCIENCE_MASS_DIMENSION_H

#include <limits.h>

typedef enum {
    MASS_SCALAR_FIELD,MASS_DIRAC_FIELD,MASS_GAUGE_FIELD,MASS_FIELD_STRENGTH,
    MASS_DERIVATIVE,MASS_DIMENSIONLESS,MASS_FACTOR_COUNT
} MassFactor;

static const char *const mass_factor_names[]={
    "スカラー場","ディラック場","ゲージ場","場の強度","微分","無次元行列"
};

static bool interaction_mass_dimension(Model *model,int data,MdWriter *writer)
{
    const MdJson *json=model->input;
    int factors=md_json_get(json,data,"積因子");
    long dimension;
    Scalar spacetime;
    if (!model_shape(model,data,MD_JSON_OBJECT,3u) ||
        !node_kind(json,factors,MD_JSON_ARRAY) || !size_of(json,factors))
        return model_stop(model,"SCIENCE_INPUT_INVALID");
    if (!model_number(model,md_json_get(json,data,"時空次元"),&spacetime) ||
        !model_domain(model,bounded_integer(&spacetime,&dimension) && dimension>=2)) return false;
    /* Twice the canonical dimensions, derived from the kinetic terms. */
    const long factor_dimensions[]={
        dimension-2,dimension-1,dimension-2,dimension,2,0
    };
    long operator_twice=0;
    for (int item=json->nodes[factors].child;item>=0;item=json->nodes[item].next) {
        const char *kind=string_at(json,md_json_get(json,item,"種別"));
        Scalar multiplicity;
        long count;
        if (!kind) return model_stop(model,"SCIENCE_INPUT_INVALID");
        if (!model_shape(model,item,MD_JSON_OBJECT,2u) ||
            !model_number(model,md_json_get(json,item,"個数"),&multiplicity)) return false;
        size_t field=0;
        while (field<MASS_FACTOR_COUNT && strcmp(kind,mass_factor_names[field])) ++field;
        if (field==MASS_FACTOR_COUNT) return model_stop(model,"SCIENCE_INPUT_INVALID");
        if (!model_domain(model,bounded_integer(&multiplicity,&count) && count>0)) return false;
        if (factor_dimensions[field] && count>(LONG_MAX-operator_twice)/factor_dimensions[field])
            return model_stop(model,"SCIENCE_RESOURCE_LIMIT");
        operator_twice+=count*factor_dimensions[field];
    }
    long coefficient_twice=2*dimension-operator_twice;
    Scalar operator_dim,coefficient_dim;
    (void)snprintf(operator_dim.text,sizeof operator_dim.text,"%ld/2",operator_twice);
    (void)snprintf(coefficient_dim.text,sizeof coefficient_dim.text,"%ld/2",coefficient_twice);
    md_write(model->proof,"{\"出所\":\"https://doi.org/10.1140/epjc/s10052-016-4332-1\","
                          "\"箇所\":\"節2、式(1)と(3)の正準質量次元\"},"
                          "{\"出所\":\"https://www.phys.uu.nl/~thooft/lectures/basisqft.pdf#page=49\","
                          "\"箇所\":\"章7のパワーカウンティング条件\"}");
    md_write(writer,",\"次元の規約\":\"自然単位系で正準規格化した運動項による標準質量次元\","
                    "\"演算子の質量次元\":");
    write_scalar(writer,&operator_dim);
    md_write(writer,",");
    write_named_scalar(writer,"係数の質量次元",&coefficient_dim);
    md_write(writer,coefficient_twice<0 ? ",\"パワーカウンティング\":\"負の質量次元（非繰り込み可能）\"" :
                    coefficient_twice>0 ? ",\"パワーカウンティング\":\"正の質量次元（超繰り込み可能）\"" :
                                          ",\"パワーカウンティング\":\"質量次元ゼロ（繰り込み可能）\"");
    return writer->ok && model->proof->ok;
}

static void mass_math_space(ScienceSpan *text)
{
    while (choice_token(text,"\\left") || choice_token(text,"\\right") ||
           choice_token(text,"\\,") || choice_token(text,"\\!")) {}
}

static bool mass_symbol(ScienceSpan *text,const char *first,const char *second,const char *third)
{
    return choice_token(text,first) || (second && choice_token(text,second)) ||
           (third && choice_token(text,third));
}

static int mass_coefficient(ScienceSpan *text)
{
    static const char *const aliases[][3]={
        {"\\kappa","kappa","κ"},{"\\lambda","lambda","λ"},{"g",NULL,NULL},{"y",NULL,NULL}
    };
    mass_math_space(text);
    for (size_t i=0;i<sizeof aliases/sizeof *aliases;++i)
        if (mass_symbol(text,aliases[i][0],aliases[i][1],aliases[i][2])) return (int)i;
    return -1;
}

static bool mass_index(ScienceSpan *text)
{
    ScienceSpan index=*text;
    if (!choice_token(&index,"_") && !choice_token(&index,"^")) return false;
    bool brace=choice_token(&index,"{");
    bool paren=!brace && choice_token(&index,"(");
    index=choice_trim(index);
    if (index.begin==index.end || choice_digit(*index.begin)) return false;
    const char *end=index.begin;
    if (*end=='\\') ++end;
    const char *first=end;
    while (end<index.end && (choice_word(*end) || (unsigned char)*end>=0x80u ||
           ((brace || paren) && (*end=='\\' || choice_space(*end))))) ++end;
    if (end==first) return false;
    index.begin=end;
    if ((brace && !choice_token(&index,"}")) || (paren && !choice_token(&index,")"))) return false;
    *text=index;
    return true;
}

static int mass_factor(ScienceSpan *text)
{
    mass_math_space(text);
    if (mass_symbol(text,"\\overline","\\bar","bar")) {
        bool brace=choice_token(text,"{");
        bool paren=!brace && choice_token(text,"(");
        if (!mass_symbol(text,"\\psi","psi","ψ") || (brace && !choice_token(text,"}")) ||
            (paren && !choice_token(text,")"))) return -1;
        return MASS_DIRAC_FIELD;
    }
    if (mass_symbol(text,"\\psi","psi","ψ")) {
        (void)choice_token(text,"̄");
        return MASS_DIRAC_FIELD;
    }
    if (mass_symbol(text,"\\phi","phi","φ")) return MASS_SCALAR_FIELD;
    if (mass_symbol(text,"\\partial","partial","∂")) {
        (void)mass_index(text);
        return MASS_DERIVATIVE;
    }
    if (mass_symbol(text,"\\sigma","sigma","σ") || mass_symbol(text,"\\gamma","gamma","γ"))
        return mass_index(text) ? MASS_DIMENSIONLESS : -1;
    if (text->begin==text->end || !strchr("FAD",*text->begin)) return -1;
    char symbol=*text->begin++;
    if (!mass_index(text)) return -1;
    return symbol=='F' ? MASS_FIELD_STRENGTH : symbol=='A' ? MASS_GAUGE_FIELD : MASS_DERIVATIVE;
}

static bool mass_power(ScienceSpan *text,long *power)
{
    *power=1;
    mass_math_space(text);
    if (!choice_token(text,"^")) return true;
    bool grouped=choice_token(text,"{");
    Scalar count;
    return choice_scalar(text,&count) && bounded_integer(&count,power) && *power>0 &&
           (!grouped || choice_token(text,"}"));
}

static bool mass_end(ScienceSpan text)
{
    mass_math_space(&text);
    if (text.begin==text.end) return true;
    if (*text.begin=='.' && text.end-text.begin>1 && !choice_space(text.begin[1])) return false;
    return strchr("$,.;:?!\r\n",*text.begin)!=NULL ||
           choice_prefix(text,"\\)") || choice_prefix(text,"\\]") ||
           choice_prefix(text,"where ") || choice_prefix(text,"with ") ||
           choice_prefix(text,"とする") || choice_prefix(text,"である");
}

static bool mass_monomial(ScienceSpan text,long counts[MASS_FACTOR_COUNT])
{
    for (size_t i=0;i<MASS_FACTOR_COUNT;++i) counts[i]=0;
    bool field_seen=false;
    for (;;) {
        long power;
        int field=mass_factor(&text);
        if (field<0 || !mass_power(&text,&power) || power>99999-counts[field]) return false;
        counts[field]+=power;
        field_seen=field_seen || field<=MASS_FIELD_STRENGTH;
        if (mass_end(text)) return field_seen;
        (void)mass_symbol(&text,"*","\\cdot","·");
    }
}

static bool mass_spacetime_dimension(ScienceSpan question,Scalar *dimension)
{
    if (choice_phrase(question,"four-dimensional") || choice_phrase(question,"four dimensions") ||
        choice_phrase(question,"4D") || choice_phrase(question,"3+1") ||
        choice_phrase(question,"4次元") || choice_phrase(question,"四次元")) {
        *dimension=(Scalar){"4"};
        return true;
    }
    const char *label="spacetime dimension";
    const char *at=choice_phrase(question,label);
    if (!at) {
        label="時空次元";
        at=choice_phrase(question,label);
    }
    if (at) {
        ScienceSpan rest={at+strlen(label),question.end};
        (void)mass_symbol(&rest,"=","is","は");
        if (choice_scalar(&rest,dimension)) return true;
    }
    for (at=question.begin;at<question.end;++at) {
        if (!choice_digit(*at) || (at!=question.begin && choice_word(at[-1]))) continue;
        ScienceSpan rest={at,question.end};
        if (choice_scalar(&rest,dimension) &&
            (mass_symbol(&rest,"-dimensional","spacetime dimensions","次元時空") ||
             choice_token(&rest,"dimensional spacetime"))) return true;
    }
    return false;
}

static bool mass_request_coefficient(ScienceSpan question,int *coefficient)
{
    const char *label="mass dimension of";
    const char *at=choice_phrase(question,label);
    if (!at) {
        label="質量次元";
        at=choice_phrase(question,label);
    }
    *coefficient=-1;
    if (!at) return choice_phrase(question,"coupling constant") ||
                    choice_phrase(question,"coefficient") || choice_phrase(question,"係数");
    ScienceSpan variable={at+strlen(label),question.end};
    bool explicit_role=mass_symbol(&variable,"the coupling constant","the coefficient","the coupling");
    if (choice_prefix(variable,"the operator") || choice_prefix(variable,"the field")) return false;
    (void)mass_symbol(&variable,"$","\\(","[");
    *coefficient=mass_coefficient(&variable);
    if (*coefficient>=0) return variable.begin==variable.end || !choice_word(*variable.begin);
    if (explicit_role || choice_phrase(question,"係数の質量次元")) return true;
    if (strcmp(label,"質量次元")) return false;
    for (const char *begin=question.begin;begin<at;++begin) {
        if (begin!=question.begin && choice_word(begin[-1])) continue;
        ScienceSpan subject={begin,at};
        (void)mass_symbol(&subject,"$","\\(",NULL);
        int named=mass_coefficient(&subject);
        if (named<0) continue;
        (void)mass_symbol(&subject,"$","\\)",NULL);
        if (choice_token(&subject,"の") && choice_trim(subject).begin==at) {
            *coefficient=named;
            return true;
        }
    }
    return false;
}

enum { MASS_RENORMALIZABLE=1u, MASS_NONRENORMALIZABLE=2u, MASS_SUPERRENORMALIZABLE=4u };

static unsigned power_counting_claim(ScienceSpan source)
{
    const char *const names[]={"renormalizable","renormalisable","繰り込み可能","くりこみ可能","再正規化可能"};
    unsigned claims=0;
    for (size_t i=0;i<sizeof names/sizeof *names;++i) {
        const size_t length=strlen(names[i]);
        for (const char *at=source.begin;(size_t)(source.end-at)>=length;++at) {
            if (!choice_prefix((ScienceSpan){at,source.end},names[i]) ||
                (at+length<source.end && choice_word(at[length]))) continue;
            const char *begin=at;
            while (begin>source.begin && (choice_word(begin[-1]) || begin[-1]=='-')) --begin;
            ScienceSpan prefix={begin,at};
            bool non=choice_prefix(prefix,"non") && (at-begin==3 ||
                        (at-begin==4 && begin[3]=='-'));
            bool super=choice_prefix(prefix,"super") && (at-begin==5 ||
                         (at-begin==6 && begin[5]=='-'));
            if (begin!=at && !non && !super) continue;
            if ((size_t)(at-source.begin)>=strlen("非") &&
                !memcmp(at-strlen("非"),"非",strlen("非"))) {
                begin=at-strlen("非");
                non=true;
            } else if ((size_t)(at-source.begin)>=strlen("超") &&
                       !memcmp(at-strlen("超"),"超",strlen("超"))) {
                begin=at-strlen("超");
                super=true;
            }
            const char *clause=begin;
            while (clause>source.begin && !premise_boundary(clause[-1])) --clause;
            const char *const joins[]={"and","but","or"};
            for (size_t term=0;term<sizeof joins/sizeof *joins;++term) {
                const char *join=choice_phrase((ScienceSpan){clause,begin},joins[term]);
                if (join) clause=join+strlen(joins[term]);
            }
            bool denied=negated_premise((ScienceSpan){clause,begin},begin);
            ScienceSpan after={at+length,source.end};
            if (choice_prefix(after,"ではない")) denied=true;
            if (denied && super) return 0;
            if (denied!=non) claims|=MASS_NONRENORMALIZABLE;
            else claims|=MASS_RENORMALIZABLE | (super ? MASS_SUPERRENORMALIZABLE : 0u);
        }
    }
    return claims;
}

static bool mass_choice_value(ScienceSpan option,Scalar *dimension)
{
    for (const char *at=option.begin;at<option.end;++at) {
        if (at!=option.begin && choice_word(at[-1])) continue;
        ScienceSpan claim={at,option.end};
        bool math=choice_token(&claim,"$") || choice_token(&claim,"\\(");
        mass_math_space(&claim);
        bool bracket=choice_token(&claim,"[");
        int coefficient=mass_coefficient(&claim);
        if (coefficient>=0) {
            mass_math_space(&claim);
            if ((bracket && !choice_token(&claim,"]")) ||
                (!choice_token(&claim,"=") && !choice_token(&claim,"is") &&
                 !choice_token(&claim,"has mass dimension"))) continue;
        } else {
            if (bracket) continue;
            if (mass_symbol(&claim,"mass dimension","dimension","質量次元"))
                (void)mass_symbol(&claim,"=","is",":");
            else if (at!=choice_trim(option).begin && !math) continue;
        }
        if (choice_token(&claim,"−") || choice_token(&claim,"–")) {
            if (!choice_scalar(&claim,dimension) || dimension->text[0]=='-') return false;
            scalar_negative(dimension);
            return true;
        }
        if (choice_scalar(&claim,dimension)) return true;
    }
    return false;
}

static bool power_counting_candidate(ScienceSpan option,const Scalar *expected,bool *same)
{
    Scalar dimension;
    unsigned claims=power_counting_claim(option);
    if (!mass_choice_value(option,&dimension) || !claims) return false;
    bool negative=expected->text[0]=='-';
    bool super=scalar_positive(expected);
    unsigned classification=negative ? MASS_NONRENORMALIZABLE : MASS_RENORMALIZABLE;
    *same=scalar_equal(&dimension,expected) &&
          (claims&~MASS_SUPERRENORMALIZABLE)==classification &&
          (!(claims&MASS_SUPERRENORMALIZABLE) || super);
    return true;
}

static const char *choice_mass_dimension(ScienceSpan question,MdWriter *data,ChoiceMeasure *measure)
{
    if ((!choice_phrase(question,"mass dimension") && !choice_phrase(question,"質量次元")) ||
        (!choice_phrase(question,"Lagrangian") && !choice_phrase(question,"interaction") &&
         !choice_phrase(question,"ラグランジアン") && !choice_phrase(question,"相互作用")) ||
        choice_phrase(question,"anomalous dimension") || choice_phrase(question,"異常次元")) return NULL;
    Scalar dimension;
    int coefficient;
    if (!mass_spacetime_dimension(question,&dimension) || !mass_request_coefficient(question,&coefficient))
        return NULL;
    long counts[MASS_FACTOR_COUNT];
    bool found=false;
    for (const char *at=question.begin;at<question.end;++at) {
        if (at!=question.begin && choice_word(at[-1])) continue;
        ScienceSpan term={at,question.end};
        int symbol=mass_coefficient(&term);
        if (symbol<0 || (coefficient>=0 && symbol!=coefficient) || !mass_monomial(term,counts)) continue;
        found=true;
        break;
    }
    if (!found) return NULL;
    md_write(data,"{\"モデル\":\"相互作用項の質量次元\",\"時空次元\":");
    write_scalar(data,&dimension);
    md_write(data,",\"積因子\":[");
    bool first=true;
    for (size_t i=0;i<MASS_FACTOR_COUNT;++i) {
        if (!counts[i]) continue;
        if (!first) md_write(data,",");
        first=false;
        md_write(data,"{\"種別\":");
        md_quote_n(data,mass_factor_names[i],strlen(mass_factor_names[i]));
        char count[32];
        (void)snprintf(count,sizeof count,",\"個数\":%ld}",counts[i]);
        md_write(data,count);
    }
    md_write(data,"]}");
    if (power_counting_claim(question) || choice_phrase(question,"renormalizability") ||
        choice_phrase(question,"renormalisability") || choice_phrase(question,"繰り込み可能性"))
        *measure=COMPARE_POWER_COUNTING;
    else *measure=COMPARE_SCALAR;
    return "係数の質量次元";
}

#endif
