#include "special_int.h"

#include <stdlib.h>
#include <string.h>

static size_t integer_words(const MdCodeInteger *value)
{
    if (value->extra_words) return MD_CODE_INTEGER_WORDS+value->extra_words;
    for (size_t i=MD_CODE_INTEGER_WORDS; i>0; --i)
        if (value->words[i-1]) return i;
    return 0;
}

static uint32_t integer_word(const MdCodeInteger *value, size_t index)
{
    return index<MD_CODE_INTEGER_WORDS ? value->words[index] :
           value->extra[index-MD_CODE_INTEGER_WORDS];
}

static void set_word(MdCodeInteger *value, size_t index, uint32_t word)
{
    if (index<MD_CODE_INTEGER_WORDS) value->words[index]=word;
    else value->extra[index-MD_CODE_INTEGER_WORDS]=word;
}

static bool arena_take(MdCodeIntegerArena *arena, size_t count, uint32_t **out)
{
    if (!count) {
        *out=NULL;
        return true;
    }
    if (!arena || count>MD_CODE_INTEGER_ARENA_WORDS-arena->used) {
        if (arena) arena->limited=true;
        return false;
    }
    *out=arena->words+arena->used;
    memset(*out,0,count*sizeof **out);
    arena->used+=count;
    return true;
}

static bool arena_charge(MdCodeIntegerArena *arena, size_t work)
{
    if (!arena) return true;
    if (work>MD_CODE_INTEGER_WORK_LIMIT-arena->work) {
        arena->limited=true;
        return false;
    }
    arena->work+=work;
    return true;
}

MdCodeInteger md_int_small(uint64_t value)
{
    MdCodeInteger out={0};
    out.words[0]=(uint32_t)value;
    out.words[1]=(uint32_t)(value>>32);
    return out;
}

bool md_int_is_zero(const MdCodeInteger *value)
{
    if (value->extra_words) return false;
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
    size_t a_words=integer_words(left), b_words=integer_words(right);
    if (a_words!=b_words) return a_words<b_words ? -1 : 1;
    for (size_t i=a_words; i>0; --i) {
        uint32_t a=integer_word(left,i-1), b=integer_word(right,i-1);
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
    if (value->extra_words) return false;
    for (size_t i=2; i<MD_CODE_INTEGER_WORDS; ++i)
        if (value->words[i]) return false;
    uint64_t magnitude=((uint64_t)value->words[1]<<32)|value->words[0];
    if (value->negative) return magnitude<=((uint64_t)INT64_MAX+1u);
    return magnitude<=(uint64_t)INT64_MAX;
}

bool md_int_accumulate(MdCodeIntegerArena *arena, MdCodeInteger *value,
                       uint32_t base, uint32_t digit)
{
    size_t count=integer_words(value);
    if (value->extra_words) {
        if (!arena || value->extra_words>arena->used ||
            value->extra!=arena->words+arena->used-value->extra_words) {
            uint32_t *copy=NULL;
            if (!arena_take(arena,value->extra_words,&copy)) return false;
            memcpy(copy,value->extra,value->extra_words*sizeof *copy);
            value->extra=copy;
        }
    }

    uint64_t carry=digit;
    for (size_t i=0; i<count; ++i) {
        uint64_t word=(uint64_t)integer_word(value,i)*base+carry;
        set_word(value,i,(uint32_t)word);
        carry=word>>32;
    }
    if (carry) {
        if (count<MD_CODE_INTEGER_WORDS) {
            value->words[count]=(uint32_t)carry;
            return true;
        }
        uint32_t *next=NULL;
        if (!arena || !arena_take(arena,1,&next)) return false;
        if (!value->extra) value->extra=next;
        value->extra[count-MD_CODE_INTEGER_WORDS]=(uint32_t)carry;
        ++value->extra_words;
    }
    return true;
}

static bool finish_result(MdCodeIntegerArena *arena, size_t start,
                          MdCodeInteger value, size_t words, bool negative,
                          MdCodeInteger *out)
{
    while (words && integer_word(&value,words-1)==0) --words;
    size_t extra=words>MD_CODE_INTEGER_WORDS ? words-MD_CODE_INTEGER_WORDS : 0;
    if (extra && !arena) return false;
    if (arena) arena->used=start+extra;
    value.extra_words=(uint16_t)extra;
    if (!extra) value.extra=NULL;
    value.negative=negative && words!=0;
    *out=value;
    return true;
}

bool md_int_add(MdCodeIntegerArena *arena, const MdCodeInteger *left,
                const MdCodeInteger *right, MdCodeInteger *out)
{
    MdCodeInteger a=*left, b=*right;
    if (md_int_is_zero(&a)) { *out=b; return true; }
    if (md_int_is_zero(&b)) { *out=a; return true; }
    size_t a_words=integer_words(&a), b_words=integer_words(&b);
    size_t words=a_words>b_words ? a_words : b_words;
    size_t start=arena ? arena->used : 0;
    if (!arena_charge(arena,words)) return false;

    MdCodeInteger sum={0};
    uint32_t *extra=NULL;
    size_t extra_words=words>MD_CODE_INTEGER_WORDS ? words-MD_CODE_INTEGER_WORDS : 0;
    if (a.negative!=b.negative) {
        int order=compare_magnitude(&a,&b);
        if (!order) {
            *out=md_int_small(0);
            return true;
        }
        const MdCodeInteger *large=order<0 ? &b : &a;
        const MdCodeInteger *small=order<0 ? &a : &b;
        if (!arena_take(arena,extra_words,&extra)) return false;
        sum.extra=extra;
        sum.extra_words=(uint16_t)extra_words;
        uint64_t borrow=0;
        for (size_t i=0; i<words; ++i) {
            uint64_t x=integer_word(large,i);
            uint64_t y=(uint64_t)integer_word(small,i)+borrow;
            set_word(&sum,i,(uint32_t)(x-y));
            borrow=x<y ? 1u : 0u;
        }
        return finish_result(arena,start,sum,words,large->negative,out);
    }

    if (!arena_take(arena,extra_words,&extra)) return false;
    sum.extra=extra;
    sum.extra_words=(uint16_t)extra_words;
    uint64_t carry=0;
    for (size_t i=0; i<words; ++i) {
        uint64_t value=(uint64_t)integer_word(&a,i)+integer_word(&b,i)+carry;
        set_word(&sum,i,(uint32_t)value);
        carry=value>>32;
    }
    if (carry) {
        if (words<MD_CODE_INTEGER_WORDS) sum.words[words]=(uint32_t)carry;
        else {
            uint32_t *next=NULL;
            if (!arena_take(arena,1,&next)) { if (arena) arena->used=start; return false; }
            if (!sum.extra) sum.extra=next;
            sum.extra[words-MD_CODE_INTEGER_WORDS]=(uint32_t)carry;
        }
        ++words;
    }
    return finish_result(arena,start,sum,words,a.negative,out);
}

static bool magnitude_is_one(const MdCodeInteger *value)
{
    if (integer_word(value,0)!=1) return false;
    for (size_t i=1; i<integer_words(value); ++i)
        if (integer_word(value,i)) return false;
    return true;
}

bool md_int_multiply(MdCodeIntegerArena *arena, const MdCodeInteger *left,
                     const MdCodeInteger *right, MdCodeInteger *out)
{
    MdCodeInteger a=*left, b=*right;
    if (md_int_is_zero(&a) || md_int_is_zero(&b)) {
        *out=md_int_small(0);
        return true;
    }
    if (magnitude_is_one(&a)) {
        *out=b;
        out->negative=a.negative!=b.negative;
        return true;
    }
    if (magnitude_is_one(&b)) {
        *out=a;
        out->negative=a.negative!=b.negative;
        return true;
    }

    size_t a_words=integer_words(&a), b_words=integer_words(&b);
    size_t minimum=a_words+b_words-1;
    size_t maximum=a_words+b_words;
    size_t available=MD_CODE_INTEGER_MAX_WORDS;
    if (arena) available=MD_CODE_INTEGER_WORDS+MD_CODE_INTEGER_ARENA_WORDS-arena->used;
    else if (MD_CODE_INTEGER_WORDS<available) available=MD_CODE_INTEGER_WORDS;
    if (minimum>available) {
        if (arena) arena->limited=true;
        return false;
    }
    size_t words=maximum<available ? maximum : available;
    size_t start=arena ? arena->used : 0;
    size_t extra_words=words>MD_CODE_INTEGER_WORDS ? words-MD_CODE_INTEGER_WORDS : 0;
    uint32_t *extra=NULL;
    if (!arena_take(arena,extra_words,&extra)) return false;
    MdCodeInteger product={0};
    product.extra=extra;
    product.extra_words=(uint16_t)extra_words;
    if (!arena_charge(arena,a_words*b_words)) { if (arena) arena->used=start; return false; }

    for (size_t i=0; i<a_words; ++i) {
        uint64_t carry=0;
        for (size_t j=0; j<b_words; ++j) {
            size_t at=i+j;
            uint64_t value=(uint64_t)integer_word(&a,i)*integer_word(&b,j)+
                           (at<words ? integer_word(&product,at) : 0u)+carry;
            if (at>=words && value) { if (arena) { arena->used=start; arena->limited=true; } return false; }
            if (at<words) set_word(&product,at,(uint32_t)value);
            carry=value>>32;
        }
        size_t at=i+b_words;
        while (carry) {
            uint64_t value=(at<words ? integer_word(&product,at) : 0u)+carry;
            if (at>=words && value) { if (arena) { arena->used=start; arena->limited=true; } return false; }
            if (at<words) set_word(&product,at,(uint32_t)value);
            carry=value>>32;
            ++at;
        }
    }
    return finish_result(arena,start,product,words,a.negative!=b.negative,out);
}

bool md_int_power(MdCodeIntegerArena *arena, const MdCodeInteger *base,
                  const MdCodeInteger *exponent, MdCodeInteger *out)
{
    if (exponent->negative) return false;
    size_t start=arena ? arena->used : 0;
    MdCodeInteger one=md_int_small(1), magnitude=*base;
    magnitude.negative=false;
    if (md_int_is_zero(exponent)) {
        *out=one;
        return true;
    }
    if (md_int_is_zero(base)) {
        *out=md_int_small(0);
        return true;
    }
    if (compare_magnitude(&magnitude,&one)==0) {
        *out=one;
        out->negative=base->negative && (integer_word(exponent,0)&1u)!=0;
        return true;
    }

    size_t exponent_words=integer_words(exponent), bits=0;
    for (size_t word=exponent_words; word>0; --word) {
        uint32_t remaining=integer_word(exponent,word-1);
        if (!remaining) continue;
        unsigned width=0;
        while (remaining) { ++width; remaining>>=1; }
        bits=(word-1)*32u+width;
        break;
    }
    MdCodeInteger result=one, factor=*base;
    factor.negative=false;
    for (size_t bit=0; bit<bits; ++bit) {
        if ((integer_word(exponent,bit/32u)>>(bit%32u))&1u) {
            MdCodeInteger product;
            if (!md_int_multiply(arena,&result,&factor,&product)) {
                if (arena) arena->used=start;
                return false;
            }
            result=product;
        }
        if (bit+1<bits) {
            MdCodeInteger square;
            if (!md_int_multiply(arena,&factor,&factor,&square)) {
                if (arena) arena->used=start;
                return false;
            }
            factor=square;
        }
    }
    result.negative=base->negative && (integer_word(exponent,0)&1u)!=0 &&
                    !md_int_is_zero(&result);
    *out=result;
    return true;
}

static size_t words_length(const uint32_t *words, size_t count)
{
    while (count && !words[count-1]) --count;
    return count;
}

static int compare_words(const uint32_t *left, size_t left_words,
                         const MdCodeInteger *right, size_t right_words)
{
    if (left_words!=right_words) return left_words<right_words ? -1 : 1;
    for (size_t i=left_words; i>0; --i) {
        uint32_t a=left[i-1], b=integer_word(right,i-1);
        if (a!=b) return a<b ? -1 : 1;
    }
    return 0;
}

bool md_int_floor_divmod(MdCodeIntegerArena *arena, const MdCodeInteger *left,
                         const MdCodeInteger *right, MdCodeInteger *quotient,
                         MdCodeInteger *remainder)
{
    if (md_int_is_zero(right)) return false;
    if (md_int_is_zero(left)) {
        *quotient=md_int_small(0);
        *remainder=md_int_small(0);
        return true;
    }
    MdCodeInteger numerator=*left, denominator=*right;
    numerator.negative=false;
    denominator.negative=false;
    int order=compare_magnitude(&numerator,&denominator);
    bool opposite=left->negative!=right->negative;
    if (magnitude_is_one(&denominator)) {
        *quotient=*left;
        quotient->negative=opposite;
        *remainder=md_int_small(0);
        return true;
    }
    if (!order) {
        *quotient=md_int_small(1);
        quotient->negative=opposite;
        *remainder=md_int_small(0);
        return true;
    }
    if (order<0 && !opposite) {
        *quotient=md_int_small(0);
        *remainder=*left;
        remainder->negative=right->negative;
        return true;
    }
    uint32_t q[MD_CODE_INTEGER_MAX_WORDS+1]={0};
    uint32_t r[MD_CODE_INTEGER_MAX_WORDS+1]={0};
    size_t left_words=integer_words(left), right_words=integer_words(right);
    size_t left_bits=0;
    if (left_words) {
        uint32_t top=integer_word(left,left_words-1);
        unsigned width=0;
        while (top) { ++width; top>>=1; }
        left_bits=(left_words-1)*32u+width;
    }
    size_t r_words=0;
    for (size_t pos=left_bits; pos>0; --pos) {
        if (!arena_charge(arena,r_words+right_words+1u)) return false;
        uint32_t carry=(integer_word(left,(pos-1)/32u)>>((pos-1)%32u))&1u;
        for (size_t i=0; i<r_words; ++i) {
            uint32_t next=r[i]>>31;
            r[i]=(r[i]<<1)|carry;
            carry=next;
        }
        if (carry) r[r_words++]=carry;
        if (compare_words(r,r_words,right,right_words)>=0) {
            if (!arena_charge(arena,right_words)) return false;
            uint64_t borrow=0;
            for (size_t i=0; i<r_words; ++i) {
                uint64_t a=r[i];
                uint64_t b=(uint64_t)(i<right_words ? integer_word(right,i) : 0u)+borrow;
                r[i]=(uint32_t)(a-b);
                borrow=a<b ? 1u : 0u;
            }
            r_words=words_length(r,r_words);
            q[(pos-1)/32u]|=UINT32_C(1)<<((pos-1)%32u);
        }
    }

    size_t q_words=words_length(q,MD_CODE_INTEGER_MAX_WORDS+1u);
    if (opposite && r_words) {
        uint64_t borrow=0;
        for (size_t i=0; i<right_words; ++i) {
            uint64_t a=integer_word(right,i);
            uint64_t b=(uint64_t)(i<r_words ? r[i] : 0u)+borrow;
            r[i]=(uint32_t)(a-b);
            borrow=a<b ? 1u : 0u;
        }
        r_words=words_length(r,right_words);
        size_t i=0;
        uint64_t carry=1;
        while (carry && i<MD_CODE_INTEGER_MAX_WORDS+1u) {
            uint64_t word=(uint64_t)q[i]+carry;
            q[i]=(uint32_t)word;
            carry=word>>32;
            ++i;
        }
        if (carry) { if (arena) arena->limited=true; return false; }
        q_words=words_length(q,MD_CODE_INTEGER_MAX_WORDS+1u);
    }

    size_t q_extra=q_words>MD_CODE_INTEGER_WORDS ? q_words-MD_CODE_INTEGER_WORDS : 0;
    size_t r_extra=r_words>MD_CODE_INTEGER_WORDS ? r_words-MD_CODE_INTEGER_WORDS : 0;
    if (q_extra+r_extra>MD_CODE_INTEGER_ARENA_WORDS-(arena ? arena->used : 0u)) {
        if (arena) arena->limited=true;
        return false;
    }
    size_t start=arena ? arena->used : 0;
    uint32_t *storage=NULL;
    if (!arena_take(arena,q_extra+r_extra,&storage)) return false;
    MdCodeInteger qvalue={0}, rvalue={0};
    for (size_t i=0; i<q_words && i<MD_CODE_INTEGER_WORDS; ++i) qvalue.words[i]=q[i];
    for (size_t i=0; i<r_words && i<MD_CODE_INTEGER_WORDS; ++i) rvalue.words[i]=r[i];
    if (q_extra) {
        qvalue.extra=storage;
        qvalue.extra_words=(uint16_t)q_extra;
        memcpy(storage,q+MD_CODE_INTEGER_WORDS,q_extra*sizeof *storage);
    }
    if (r_extra) {
        rvalue.extra=storage+q_extra;
        rvalue.extra_words=(uint16_t)r_extra;
        memcpy(storage+q_extra,r+MD_CODE_INTEGER_WORDS,r_extra*sizeof *storage);
    }
    qvalue.negative=opposite && q_words!=0;
    rvalue.negative=right->negative && r_words!=0;
    if (arena) arena->used=start+q_extra+r_extra;
    *quotient=qvalue;
    *remainder=rvalue;
    return true;
}

char *md_int_decimal(const MdCodeInteger *value)
{
    size_t source_words=integer_words(value);
    size_t count=source_words ? source_words : 1u;
    size_t word_bytes=count*sizeof(uint32_t);
    size_t capacity=count*10u+2u;
    char *storage=malloc(word_bytes+capacity+1u);
    if (!storage) return NULL;
    uint32_t *words=(uint32_t *)(void *)storage;
    char *digits=(char *)(void *)(words+count);
    memset(words,0,word_bytes);
    for (size_t i=0; i<source_words; ++i) words[i]=integer_word(value,i);
    size_t active=count, used=0;
    do {
        uint64_t carry=0;
        for (size_t i=active; i>0; --i) {
            uint64_t word=(carry<<32)|words[i-1];
            words[i-1]=(uint32_t)(word/10u);
            carry=word%10u;
        }
        digits[used++]=(char)('0'+carry);
        active=words_length(words,active);
        if (!active) active=1;
    } while (active>1 || words[0]);

    size_t start=value->negative ? 1u : 0u;
    if (start) {
        memmove(digits+1,digits,used);
        digits[0]='-';
    }
    for (size_t i=0; i<used/2u; ++i) {
        char swap=digits[start+i];
        digits[start+i]=digits[start+used-1u-i];
        digits[start+used-1u-i]=swap;
    }
    digits[start+used]='\0';
    memmove(storage,digits,start+used+1u);
    return storage;
}
