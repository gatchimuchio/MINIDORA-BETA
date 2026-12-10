#ifndef MD_SCIENCE_FORMULA_ROOTS_H
#define MD_SCIENCE_FORMULA_ROOTS_H

/* The model establishes that each registered symbol is the positive root on its domain. */
static bool formula_substitute_roots(const ScienceFormula *formula,ScienceSpan *source,
                                     char *out,size_t capacity)
{
    if (!formula->root_count) return true;
    const char *symbols[2u*FORMULA_SYMBOL_LIMIT];
    size_t count=0;
    for (size_t i=0;i<formula->symbol_count;++i) symbols[count++]=formula->symbols[i];
    for (size_t i=0;i<formula->positive_count;++i) symbols[count++]=formula->positive[i];
    const char *segment=source->begin;
    MdWriter result={out,0,capacity,true};
    for (const char *at=segment;source->end-at>=5;) {
        if ((at!=source->begin && choice_word(at[-1])) || memcmp(at,"sqrt(",5u)) {
            ++at;
            continue;
        }
        const char *start=at+5;
        const char *close=formula_close(at+4,source->end);
        if (!close || start==close) return false;
        const char *replacement=NULL;
        for (size_t i=0;i<formula->root_count;++i) {
            const char *registered=formula->roots[i].radicand;
            bool same;
            if (!md_math_equivalent_rational_expressions(start,(size_t)(close-start),
                    registered,strlen(registered),symbols,count,formula->positive,formula->positive_count,
                    formula->positive_factors,formula->factor_count,&same) || !same) continue;
            if (replacement) return false;
            replacement=formula->roots[i].name;
        }
        if (!replacement) return false;
        md_write_n(&result,segment,(size_t)(at-segment));
        md_write(&result,replacement);
        if (!result.ok) return false;
        at=segment=close+1;
    }
    if (segment!=source->begin) {
        md_write_n(&result,segment,(size_t)(source->end-segment));
        if (!result.ok) return false;
        *source=(ScienceSpan){out,out+result.len};
    }
    return true;
}

#endif
