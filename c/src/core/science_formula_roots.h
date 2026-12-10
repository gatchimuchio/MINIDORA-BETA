#ifndef MD_SCIENCE_FORMULA_ROOTS_H
#define MD_SCIENCE_FORMULA_ROOTS_H

typedef struct {
    const ScienceFormula *formula;
    const char *symbols[2u*FORMULA_SYMBOL_LIMIT];
    size_t symbol_count;
} FormulaRootDomain;

typedef struct {
    ScienceSpan radicand;
    const char *name,*end;
} FormulaRootTerm;

/* Every registered name is the positive square root throughout the model's domain. */
static bool formula_root_equal(const FormulaRootDomain *domain,ScienceSpan input,const char *expected)
{
    const ScienceFormula *formula=domain->formula;
    bool same;
    return md_math_equivalent_rational_expressions(input.begin,(size_t)(input.end-input.begin),
        expected,strlen(expected),domain->symbols,domain->symbol_count,formula->positive,formula->positive_count,
        formula->positive_factors,formula->factor_count,&same) && same;
}

static const char *formula_root_name(const FormulaRootDomain *domain,ScienceSpan radicand)
{
    const ScienceFormula *formula=domain->formula;
    const char *name=NULL;
    for (size_t i=0;i<formula->root_count;++i) {
        if (!formula_root_equal(domain,radicand,formula->roots[i].radicand)) continue;
        if (name) return NULL;
        name=formula->roots[i].name;
    }
    return name;
}

static bool formula_root_term(const ScienceFormula *formula,ScienceSpan text,FormulaRootTerm *term)
{
    size_t groups=0;
    while (text.begin<text.end && *text.begin=='(') { ++text.begin; ++groups; }
    if (text.end-text.begin>=5 && !memcmp(text.begin,"sqrt(",5u)) {
        const char *close=formula_close(text.begin+4,text.end);
        if (!close || close==text.begin+5) return false;
        term->radicand=(ScienceSpan){text.begin+5,close};
        term->name=NULL;
        text.begin=close+1;
    } else {
        const char *end=text.begin;
        while (end<text.end && choice_word(*end)) ++end;
        term->name=NULL;
        for (size_t i=0;i<formula->root_count;++i) {
            if (!formula_text_is((ScienceSpan){text.begin,end},formula->roots[i].name)) continue;
            const char *radicand=formula->roots[i].radicand;
            term->radicand=(ScienceSpan){radicand,radicand+strlen(radicand)};
            term->name=formula->roots[i].name;
            break;
        }
        if (!term->name) return false;
        text.begin=end;
    }
    for (size_t i=0;i<groups;++i)
        if (text.begin==text.end || *text.begin++!=')') return false;
    term->end=text.begin;
    return true;
}

static bool formula_root_relation(const FormulaRootDomain *domain,ScienceSpan radicand,MdWriter *out)
{
    const ScienceFormula *formula=domain->formula;
    const char *direct=formula_root_name(domain,radicand);
    if (direct) {
        if (out) md_write(out,direct);
        return true;
    }
    for (size_t i=0;i<formula->root_count;++i) {
        for (size_t j=0;j<formula->root_count;++j) {
            for (const char *op="/*";*op;++op) {
                if (*op=='*' && j<i) continue;
                char reduced[FORMULA_TEXT_LIMIT];
                int length=snprintf(reduced,sizeof reduced,"(%s)%c(%s)",
                    formula->roots[i].radicand,*op,formula->roots[j].radicand);
                if (length<=0 || (size_t)length>=sizeof reduced ||
                    !formula_root_equal(domain,radicand,reduced)) continue;
                if (out) {
                    md_write(out,"(");
                    md_write(out,formula->roots[i].name);
                    md_write_n(out,op,1u);
                    md_write(out,formula->roots[j].name);
                    md_write(out,")");
                }
                return true;
            }
        }
    }
    return false;
}

static bool formula_root_positive(const FormulaRootDomain *domain,const FormulaRootTerm *term)
{
    if (term->name) return true;
    ScienceSpan constant=formula_unwrap(term->radicand);
    Scalar scalar;
    if (choice_scalar(&constant,&scalar) && constant.begin==constant.end)
        return scalar_positive(&scalar);
    return formula_root_relation(domain,term->radicand,NULL);
}

static void formula_write_radicand(MdWriter *writer,ScienceSpan radicand)
{
    md_write(writer,"(");
    md_write_n(writer,radicand.begin,(size_t)(radicand.end-radicand.begin));
    md_write(writer,")");
}

/* Combine consecutive positive factors before replacing them with an equivalent declared root. */
static const char *formula_root_chain(const FormulaRootDomain *domain,ScienceSpan source,
                                      char leading,FormulaRootTerm *term)
{
    const char *at=term->end,*name=NULL;
    if (leading=='^' || at==source.end || (*at!='*' && *at!='/') ||
        !formula_root_positive(domain,term)) return NULL;
    char radicand[FORMULA_TEXT_LIMIT];
    MdWriter product={radicand,0,sizeof radicand,true};
    formula_write_radicand(&product,term->radicand);
    while (product.ok && at<source.end && (*at=='*' || *at=='/')) {
        FormulaRootTerm next;
        if (!formula_root_term(domain->formula,(ScienceSpan){at+1,source.end},&next) ||
            (next.end<source.end && *next.end=='^') || !formula_root_positive(domain,&next)) break;
        char operation=(leading=='/') ? (*at=='/' ? '*' : '/') : *at;
        md_write_n(&product,&operation,1u);
        formula_write_radicand(&product,next.radicand);
        if (product.ok) {
            const char *matching=formula_root_name(domain,(ScienceSpan){radicand,radicand+product.len});
            if (matching) {
                name=matching;
                term->end=next.end;
            }
        }
        at=next.end;
    }
    return name;
}

static bool formula_substitute_roots(const ScienceFormula *formula,ScienceSpan *source,
                                     char *out,size_t capacity)
{
    if (!formula->root_count) return true;
    FormulaRootDomain domain={.formula=formula};
    for (size_t i=0;i<formula->symbol_count;++i) domain.symbols[domain.symbol_count++]=formula->symbols[i];
    for (size_t i=0;i<formula->positive_count;++i) domain.symbols[domain.symbol_count++]=formula->positive[i];
    const char *segment=source->begin;
    MdWriter result={out,0,capacity,true};
    for (const char *at=segment;at<source->end;) {
        FormulaRootTerm term;
        if ((at!=source->begin && choice_word(at[-1])) ||
            !formula_root_term(formula,(ScienceSpan){at,source->end},&term)) {
            ++at;
            continue;
        }
        const char *prefix=at;
        while (prefix>source->begin && (prefix[-1]=='+' || prefix[-1]=='-')) --prefix;
        char leading=prefix>source->begin ? prefix[-1] : '\0';
        const char *combined=formula_root_chain(&domain,*source,leading,&term);
        md_write_n(&result,segment,(size_t)(at-segment));
        if (combined || term.name) md_write(&result,combined ? combined : term.name);
        else if (!formula_root_relation(&domain,term.radicand,&result)) return false;
        if (!result.ok) return false;
        at=segment=term.end;
    }
    if (segment!=source->begin) {
        md_write_n(&result,segment,(size_t)(source->end-segment));
        if (!result.ok) return false;
        *source=(ScienceSpan){out,out+result.len};
    }
    return true;
}

#endif
