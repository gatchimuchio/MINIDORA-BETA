#include "special_int.h"

#include <stddef.h>

MdCodeInteger md_int_small(uint64_t value)
{
    MdCodeInteger out={0};
    out.words[0]=(uint32_t)value;
    out.words[1]=(uint32_t)(value>>32);
    return out;
}

bool md_int_is_zero(const MdCodeInteger *value)
{
    uint32_t bits=0;
    for (size_t i=0; i<MD_CODE_INTEGER_WORDS; ++i) bits|=value->words[i];
    return bits==0;
}

void md_int_negate(MdCodeInteger *value)
{
    value->negative=!value->negative && !md_int_is_zero(value);
}

static int compare_magnitude(const MdCodeInteger *left, const MdCodeInteger *right)
{
    for (size_t i=MD_CODE_INTEGER_WORDS; i>0; --i) {
        uint32_t a=left->words[i-1], b=right->words[i-1];
        if (a!=b) return a<b ? -1 : 1;
    }
    return 0;
}

int md_int_compare(const MdCodeInteger *left, const MdCodeInteger *right)
{
    if (left->negative!=right->negative) return left->negative ? -1 : 1;
    int order=compare_magnitude(left,right);
    return left->negative ? -order : order;
}

bool md_int_fits_i64(const MdCodeInteger *value)
{
    MdCodeInteger limit=md_int_small((uint64_t)INT64_MAX+(value->negative ? 1u : 0u));
    return compare_magnitude(value,&limit)<=0;
}

bool md_int_accumulate(MdCodeInteger *value, uint32_t base, uint32_t digit)
{
    uint64_t carry=digit;
    MdCodeInteger result=*value;
    for (size_t i=0; i<MD_CODE_INTEGER_WORDS; ++i) {
        uint64_t word=(uint64_t)result.words[i]*base+carry;
        result.words[i]=(uint32_t)word;
        carry=word>>32;
    }
    if (carry) return false;
    *value=result;
    return true;
}

/* Also works with one implicit borrow beyond the stored magnitude during division. */
static void subtract_magnitude(MdCodeInteger *left, const MdCodeInteger *right)
{
    uint64_t borrow=0;
    for (size_t i=0; i<MD_CODE_INTEGER_WORDS; ++i) {
        uint64_t a=left->words[i], b=(uint64_t)right->words[i]+borrow;
        left->words[i]=(uint32_t)(a-b);
        borrow=a<b ? 1u : 0u;
    }
}

bool md_int_add(const MdCodeInteger *left, const MdCodeInteger *right, MdCodeInteger *out)
{
    if (left->negative!=right->negative) {
        int order=compare_magnitude(left,right);
        MdCodeInteger diff=order<0 ? *right : *left;
        subtract_magnitude(&diff,order<0 ? left : right);
        if (!order) diff.negative=false;
        *out=diff;
        return true;
    }

    MdCodeInteger sum=*left;
    uint64_t carry=0;
    for (size_t i=0; i<MD_CODE_INTEGER_WORDS; ++i) {
        uint64_t word=(uint64_t)left->words[i]+right->words[i]+carry;
        sum.words[i]=(uint32_t)word;
        carry=word>>32;
    }
    if (carry) return false;
    *out=sum;
    return true;
}

bool md_int_multiply(const MdCodeInteger *left, const MdCodeInteger *right, MdCodeInteger *out)
{
    uint32_t words[MD_CODE_INTEGER_WORDS*2]={0};
    for (size_t i=0; i<MD_CODE_INTEGER_WORDS; ++i) {
        uint64_t carry=0;
        for (size_t j=0; j<MD_CODE_INTEGER_WORDS; ++j) {
            uint64_t word=(uint64_t)left->words[i]*right->words[j]+words[i+j]+carry;
            words[i+j]=(uint32_t)word;
            carry=word>>32;
        }
        words[i+MD_CODE_INTEGER_WORDS]=(uint32_t)carry;
    }
    MdCodeInteger product={0};
    for (size_t i=0; i<MD_CODE_INTEGER_WORDS; ++i) {
        if (words[i+MD_CODE_INTEGER_WORDS]) return false;
        product.words[i]=words[i];
    }
    product.negative=(left->negative!=right->negative) && !md_int_is_zero(&product);
    *out=product;
    return true;
}

bool md_int_power(const MdCodeInteger *base, const MdCodeInteger *exponent, MdCodeInteger *out)
{
    if (exponent->negative) return false;
    MdCodeInteger one=md_int_small(1), magnitude=*base;
    magnitude.negative=false;
    if (md_int_is_zero(exponent)) {
        *out=one;
        return true;
    }
    if (md_int_is_zero(base)) {
        *out=(MdCodeInteger){0};
        return true;
    }
    if (compare_magnitude(&magnitude,&one)==0) {
        *out=one;
        out->negative=base->negative && (exponent->words[0]&1u)!=0;
        return true;
    }

    size_t bits=0;
    for (size_t word=MD_CODE_INTEGER_WORDS; word>0; --word) {
        uint32_t remaining=exponent->words[word-1];
        if (!remaining) continue;
        unsigned width=0;
        while (remaining) {
            ++width;
            remaining>>=1;
        }
        bits=(word-1)*32u+width;
        break;
    }
    MdCodeInteger result=one, factor=*base;
    for (size_t bit=0; bit<bits; ++bit) {
        if ((exponent->words[bit/32u]>>(bit%32u))&1u) {
            MdCodeInteger product;
            if (!md_int_multiply(&result,&factor,&product)) return false;
            result=product;
        }
        if (bit+1<bits) {
            MdCodeInteger square;
            if (!md_int_multiply(&factor,&factor,&square)) return false;
            factor=square;
        }
    }
    *out=result;
    return true;
}

static bool shift_in(MdCodeInteger *value, uint32_t bit)
{
    for (size_t i=0; i<MD_CODE_INTEGER_WORDS; ++i) {
        uint32_t carry=value->words[i]>>31;
        value->words[i]=(value->words[i]<<1)|bit;
        bit=carry;
    }
    return bit!=0;
}

bool md_int_floor_divmod(const MdCodeInteger *left, const MdCodeInteger *right,
                         MdCodeInteger *quotient, MdCodeInteger *remainder)
{
    if (md_int_is_zero(right)) return false;
    MdCodeInteger q={0}, r={0};
    for (size_t pos=MD_CODE_INTEGER_WORDS*32; pos>0; --pos) {
        size_t word=(pos-1)/32, bit=(pos-1)%32;
        bool carry=shift_in(&r,(left->words[word]>>bit)&1u);
        if (carry || compare_magnitude(&r,right)>=0) {
            subtract_magnitude(&r,right);
            q.words[word]|=UINT32_C(1)<<bit;
        }
    }

    bool opposite=left->negative!=right->negative;
    if (opposite && !md_int_is_zero(&r)) {
        MdCodeInteger rest=*right;
        subtract_magnitude(&rest,&r);
        r=rest;
        if (!md_int_accumulate(&q,1,1)) return false;
    }
    q.negative=opposite && !md_int_is_zero(&q);
    r.negative=right->negative && !md_int_is_zero(&r);
    *quotient=q;
    *remainder=r;
    return true;
}

void md_int_decimal(const MdCodeInteger *value, char out[MD_CODE_INTEGER_DECIMAL])
{
    MdCodeInteger rest=*value;
    char digits[MD_CODE_INTEGER_DECIMAL];
    size_t count=0;
    do {
        uint64_t carry=0;
        for (size_t i=MD_CODE_INTEGER_WORDS; i>0; --i) {
            uint64_t word=(carry<<32)|rest.words[i-1];
            rest.words[i-1]=(uint32_t)(word/10u);
            carry=word%10u;
        }
        digits[count++]=(char)('0'+carry);
    } while (!md_int_is_zero(&rest));

    size_t at=0;
    if (value->negative) out[at++]='-';
    while (count) out[at++]=digits[--count];
    out[at]='\0';
}
