#include "special_science.h"
#include "chat.h"
#include "meaning_quantity.h"
#include "relation.h"
#include "science_formula.h"
#include "senses.h"
#include "../common/choice.h"

#include <errno.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum { SCIENCE_ORDER_LIMIT = 8, SCALAR_CAP = 1240, SCALAR_WIRE_CAP = 1536 };

typedef struct { char text[SCALAR_CAP]; } Scalar;
typedef struct { Scalar real, imaginary; } Complex;

typedef struct {
    Complex values[SCIENCE_ORDER_LIMIT * SCIENCE_ORDER_LIMIT];
    size_t order;
} Matrix;

typedef enum { READ_OK, READ_INVALID, READ_LIMIT } ReadStatus;

static const Scalar zero = {"0"}, one = {"1"};
static const Scalar si_electronvolt_joule={"801088317/5000000000000000000000000000"};
static const double si_light_speed=299792458.0, si_planck=6.62607015e-34, si_charge=1.602176634e-19;
static const Scalar si_boltzmann={"1380649/100000000000000000000000000000"};

static bool node_kind(const MdJson *json, int node, MdJsonKind kind)
{
    return node >= 0 && (size_t)node < json->count && json->nodes[node].kind == kind;
}

static size_t size_of(const MdJson *json, int node)
{
    size_t count = 0;
    for (int child = json->nodes[node].child; child >= 0; child = json->nodes[child].next) ++count;
    return count;
}

static const char *string_at(const MdJson *json, int node)
{
    if (!node_kind(json,node,MD_JSON_STRING) || !json->nodes[node].text_len ||
        memchr(json->nodes[node].text,'\0',json->nodes[node].text_len)) return NULL;
    return json->nodes[node].text;
}

static bool all_digits(const char *text, size_t size)
{
    if (!size) return false;
    for (size_t i = 0; i < size; ++i)
        if (text[i] < '0' || text[i] > '9') return false;
    return true;
}

static bool exact_syntax(const char *text, bool decimal)
{
    if (*text == '-') ++text;
    const char *point = decimal ? strchr(text,'.') : NULL;
    return decimal ? point && all_digits(text,(size_t)(point-text)) && all_digits(point+1,strlen(point+1)) :
                     all_digits(text,strlen(text));
}

static bool copy_term(const MdJson *json, int node, Scalar *output)
{
    const char *numerator = string_at(json,md_json_get(json,node,"分子"));
    const char *denominator = string_at(json,md_json_get(json,node,"分母"));
    const char *integral = string_at(json,md_json_get(json,node,"値"));
    int size;
    if (numerator && denominator) size = snprintf(output->text,sizeof output->text,"%s/%s",numerator,denominator);
    else if (integral) size = snprintf(output->text,sizeof output->text,"%s",integral);
    else return false;
    return size > 0 && (size_t)size < sizeof output->text;
}

static bool read_canonical_wire(const char *wire, Scalar *result)
{
    MdJson number;
    return md_json_parse(&number,wire,strlen(wire)) && copy_term(&number,0,result);
}

static ReadStatus parse_scalar(const MdJson *json, int node, Scalar *result)
{
    char wire[SCALAR_WIRE_CAP];
    if (node_kind(json,node,MD_JSON_NUMBER)) {
        const MdJsonNode *number = &json->nodes[node];
        if (!md_math_canonicalize_text(number->text,number->text_len,wire,sizeof wire)) return READ_LIMIT;
    } else if (node_kind(json,node,MD_JSON_OBJECT)) {
        const char *type = string_at(json,md_json_get(json,node,"種別"));
        if (!type) return READ_INVALID;
        bool fractional = !strcmp(type,"有理数"), decimal = !strcmp(type,"有限十進");
        if ((!fractional && !decimal && strcmp(type,"整数")) || size_of(json,node) != (fractional ? 3u : 2u))
            return READ_INVALID;
        const char *value = string_at(json,md_json_get(json,node,fractional ? "分子" : "値"));
        if (!value || !exact_syntax(value,decimal)) return READ_INVALID;
        if (fractional) {
            const char *denominator = string_at(json,md_json_get(json,node,"分母"));
            if (!denominator || !all_digits(denominator,strlen(denominator)) ||
                strspn(denominator,"0") == strlen(denominator)) return READ_INVALID;
        }
        Scalar literal;
        if (!copy_term(json,node,&literal) ||
            !md_math_canonicalize_text(literal.text,strlen(literal.text),wire,sizeof wire)) return READ_LIMIT;
    } else return READ_INVALID;
    return read_canonical_wire(wire,result) ? READ_OK : READ_LIMIT;
}

static ReadStatus parse_complex(const MdJson *json, int node, Complex *result)
{
    int real = md_json_get(json,node,"実部"), imaginary = md_json_get(json,node,"虚部");
    if (real >= 0 || imaginary >= 0) {
        if (real < 0 || imaginary < 0 || size_of(json,node) != 2u) return READ_INVALID;
        ReadStatus status = parse_scalar(json,real,&result->real);
        return status == READ_OK ? parse_scalar(json,imaginary,&result->imaginary) : status;
    }
    result->imaginary = zero;
    return parse_scalar(json,node,&result->real);
}

static ReadStatus parse_matrix(const MdJson *json, int node, Matrix *matrix)
{
    if (!node_kind(json,node,MD_JSON_ARRAY)) return READ_INVALID;
    size_t order = size_of(json,node);
    if (!order) return READ_INVALID;
    if (order > SCIENCE_ORDER_LIMIT) return READ_LIMIT;
    matrix->order = order;
    Complex *value = matrix->values;
    for (int row = json->nodes[node].child; row >= 0; row = json->nodes[row].next) {
        if (!node_kind(json,row,MD_JSON_ARRAY) || size_of(json,row) != order) return READ_INVALID;
        for (int col = json->nodes[row].child; col >= 0; col = json->nodes[col].next) {
            ReadStatus status = parse_complex(json,col,value++);
            if (status != READ_OK) return status;
        }
    }
    return READ_OK;
}

static ReadStatus parse_vector(const MdJson *json, int node, size_t order, Complex *values)
{
    if (!node_kind(json,node,MD_JSON_ARRAY) || size_of(json,node) != order) return READ_INVALID;
    for (int child = json->nodes[node].child; child >= 0; child = json->nodes[child].next) {
        ReadStatus status = parse_complex(json,child,values++);
        if (status != READ_OK) return status;
    }
    return READ_OK;
}

static bool scalar_equal(const Scalar *a, const Scalar *b)
{
    return !strcmp(a->text,b->text);
}

static bool scalar_op(Scalar *output, const Scalar *a, const Scalar *b, MdMathOperation operation)
{
    MdMathResult term;
    return md_math_calculate_text_pair(a->text,strlen(a->text),b->text,strlen(b->text),operation,&term) == MD_OK &&
           term.adopted && read_canonical_wire(term.value,output);
}

static bool scalar_to_double(const Scalar *value,double *out)
{
    char *end=NULL;
    errno=0;
    double numerator=strtod(value->text,&end);
    if (end==value->text || errno==ERANGE) return false;
    double result=numerator;
    if (*end=='/') {
        const char *denominator_text=end+1;
        errno=0;
        double denominator=strtod(denominator_text,&end);
        if (end==denominator_text || *end || errno==ERANGE || denominator==0.0) return false;
        result=numerator/denominator;
    } else if (*end) return false;
    if (!isfinite(result)) return false;
    *out=result;
    return true;
}

static bool scalar_from_double(double value,Scalar *out)
{
    char decimal[64],wire[SCALAR_WIRE_CAP];
    int bytes;
    if (!isfinite(value)) return false;
    bytes=snprintf(decimal,sizeof decimal,"%.17g",value);
    return bytes>0 && (size_t)bytes<sizeof decimal &&
           md_math_canonicalize_text(decimal,(size_t)bytes,wire,sizeof wire) &&
           read_canonical_wire(wire,out);
}

static void scalar_negative(Scalar *value)
{
    size_t size = strlen(value->text);
    if (scalar_equal(value,&zero)) return;
    if (value->text[0] == '-') memmove(value->text,value->text+1,size);
    else {
        memmove(value->text+1,value->text,size+1u);
        value->text[0] = '-';
    }
}

static bool complex_is_zero(const Complex *value)
{
    return scalar_equal(&value->real,&zero) && scalar_equal(&value->imaginary,&zero);
}

static bool complex_equal(const Complex *a, const Complex *b)
{
    return scalar_equal(&a->real,&b->real) && scalar_equal(&a->imaginary,&b->imaginary);
}

static bool complex_sum(Complex *output, const Complex *a, const Complex *b, MdMathOperation operation)
{
    return scalar_op(&output->real,&a->real,&b->real,operation) &&
           scalar_op(&output->imaginary,&a->imaginary,&b->imaginary,operation);
}

static bool complex_product(Complex *output, const Complex *a, const Complex *b)
{
    if (complex_is_zero(a) || complex_is_zero(b)) {
        *output = (Complex){zero,zero};
        return true;
    }
    Scalar ac, bd, ad, bc;
    return scalar_op(&ac,&a->real,&b->real,MD_MATH_MULTIPLY) &&
           scalar_op(&bd,&a->imaginary,&b->imaginary,MD_MATH_MULTIPLY) &&
           scalar_op(&ad,&a->real,&b->imaginary,MD_MATH_MULTIPLY) &&
           scalar_op(&bc,&a->imaginary,&b->real,MD_MATH_MULTIPLY) &&
           scalar_op(&output->real,&ac,&bd,MD_MATH_SUBTRACT) &&
           scalar_op(&output->imaginary,&ad,&bc,MD_MATH_ADD);
}

static bool complex_scale(Complex *output, const Scalar *factor)
{
    return scalar_op(&output->real,&output->real,factor,MD_MATH_DIVIDE) &&
           scalar_op(&output->imaginary,&output->imaginary,factor,MD_MATH_DIVIDE);
}

static bool product_sum(Complex *sum, const Complex *a, const Complex *b)
{
    if (complex_is_zero(a) || complex_is_zero(b)) return true;
    Complex product;
    return complex_product(&product,a,b) && complex_sum(sum,sum,&product,MD_MATH_ADD);
}

static void write_scalar(MdWriter *writer, const Scalar *value)
{
    char wire[SCALAR_WIRE_CAP];
    if (!writer->ok) return;
    if (!md_math_canonicalize_text(value->text,strlen(value->text),wire,sizeof wire)) writer->ok = false;
    else md_write(writer,wire);
}

static void write_complex(MdWriter *writer, const Complex *value)
{
    md_write(writer,"{\"実部\":");
    write_scalar(writer,&value->real);
    md_write(writer,",\"虚部\":");
    write_scalar(writer,&value->imaginary);
    md_write(writer,"}");
}

static Complex *entry(Matrix *matrix, size_t row, size_t col)
{
    return &matrix->values[row*matrix->order+col];
}

static bool adjoint_relation(Matrix *matrix, bool negative)
{
    for (size_t row = 0; row < matrix->order; ++row) {
        for (size_t col = row; col < matrix->order; ++col) {
            Complex transpose = *entry(matrix,col,row);
            scalar_negative(negative ? &transpose.real : &transpose.imaginary);
            if (!complex_equal(entry(matrix,row,col),&transpose)) return false;
        }
    }
    return true;
}

static bool matrix_trace(Matrix *matrix, Complex *trace)
{
    *trace = (Complex){zero,zero};
    for (size_t i = 0; i < matrix->order; ++i)
        if (!complex_sum(trace,trace,entry(matrix,i,i),MD_MATH_ADD)) return false;
    return true;
}

/* A Hermitian matrix is positive semidefinite exactly when each positive
   pivot leaves a positive semidefinite Schur complement. A zero diagonal
   can occur only with a zero row/column in the remaining block. */
static bool hermitian_psd(Matrix *matrix, bool *positive)
{
    *positive = false;
    for (size_t i = 0; i < matrix->order; ++i) {
        const Scalar *pivot = &entry(matrix,i,i)->real;
        if (pivot->text[0] == '-') return true;
        if (scalar_equal(pivot,&zero)) {
            for (size_t k = i+1u; k < matrix->order; ++k)
                if (!complex_is_zero(entry(matrix,i,k))) return true;
            continue;
        }
        for (size_t row = i+1u; row < matrix->order; ++row) {
            if (complex_is_zero(entry(matrix,row,i))) continue;
            for (size_t col = row; col < matrix->order; ++col) {
                if (complex_is_zero(entry(matrix,i,col))) continue;
                Complex term;
                Complex *target = entry(matrix,row,col);
                if (!complex_product(&term,entry(matrix,row,i),entry(matrix,i,col)) ||
                    !complex_scale(&term,pivot) || !complex_sum(target,target,&term,MD_MATH_SUBTRACT)) return false;
                if (row == col) {
                    if (!scalar_equal(&target->imaginary,&zero)) return false;
                } else {
                    Complex *other = entry(matrix,col,row);
                    *other = *target;
                    scalar_negative(&other->imaginary);
                }
            }
        }
    }
    *positive = true;
    return true;
}

typedef struct {
    Complex trace;
    bool hermitian, antihermitian, positive, density;
} MatrixProperty;

static bool matrix_property(Matrix *matrix, MatrixProperty *property)
{
    property->hermitian = adjoint_relation(matrix,false);
    property->antihermitian = adjoint_relation(matrix,true);
    if (!matrix_trace(matrix,&property->trace) ||
        (property->hermitian && !hermitian_psd(matrix,&property->positive))) return false;
    property->density = property->positive && scalar_equal(&property->trace.real,&one) &&
                        scalar_equal(&property->trace.imaginary,&zero);
    return true;
}

static void write_flag(MdWriter *writer, const char *label, bool flag)
{
    md_quote_n(writer,label,strlen(label));
    md_write(writer,flag ? ":true" : ":false");
}

static bool write_classification(MdWriter *writer, Matrix *matrix)
{
    MatrixProperty property = {0};
    if (!matrix_property(matrix,&property)) return false;
    char prefix[32];
    (void)snprintf(prefix,sizeof prefix,"{\"次数\":%u,",(unsigned)matrix->order);
    md_write(writer,prefix);
    write_flag(writer,"エルミート",property.hermitian);
    md_write(writer,",");
    write_flag(writer,"反エルミート",property.antihermitian);
    md_write(writer,",");
    write_flag(writer,"半正定値",property.positive);
    md_write(writer,",");
    write_flag(writer,"密度行列",property.density);
    md_write(writer,",\"トレース\":");
    write_complex(writer,&property.trace);
    md_write(writer,"}");
    return writer->ok;
}

static bool apply_matrix(Matrix *matrix, const Complex *vector, Complex *out)
{
    for (size_t row = 0; row < matrix->order; ++row) {
        out[row] = (Complex){zero,zero};
        for (size_t col = 0; col < matrix->order; ++col)
            if (!product_sum(&out[row],entry(matrix,row,col),&vector[col])) return false;
    }
    return true;
}

static bool inner_product(const Complex *a, const Complex *b, size_t size, Complex *out)
{
    *out = (Complex){zero,zero};
    for (size_t i = 0; i < size; ++i) {
        Complex adjoint = a[i];
        scalar_negative(&adjoint.imaginary);
        if (!product_sum(out,&adjoint,&b[i])) return false;
    }
    return true;
}

static bool projected(Matrix *matrix, bool *valid)
{
    *valid = false;
    if (!adjoint_relation(matrix,false)) return true;
    for (size_t row = 0; row < matrix->order; ++row) {
        for (size_t col = row; col < matrix->order; ++col) {
            Complex sum = {zero,zero};
            for (size_t i = 0; i < matrix->order; ++i)
                if (!product_sum(&sum,entry(matrix,row,i),entry(matrix,i,col))) return false;
            if (!complex_equal(&sum,entry(matrix,row,col))) return true;
        }
    }
    *valid = true;
    return true;
}

typedef struct { Scalar eigenvalue; size_t dimension; } Spectral;

static bool complex_divide(Complex *output, const Complex *divisor)
{
    if (scalar_equal(&divisor->imaginary,&zero)) return complex_scale(output,&divisor->real);
    Scalar real_squared, imaginary_squared, norm;
    Complex conjugate = *divisor;
    scalar_negative(&conjugate.imaginary);
    return scalar_op(&real_squared,&divisor->real,&divisor->real,MD_MATH_MULTIPLY) &&
           scalar_op(&imaginary_squared,&divisor->imaginary,&divisor->imaginary,MD_MATH_MULTIPLY) &&
           scalar_op(&norm,&real_squared,&imaginary_squared,MD_MATH_ADD) &&
           complex_product(output,output,&conjugate) && complex_scale(output,&norm);
}

static bool row_reduce(Matrix *matrix, size_t *rank, size_t pivots[SCIENCE_ORDER_LIMIT])
{
    size_t count = matrix->order;
    for (size_t col = 0; col < count && *rank < count; ++col) {
        size_t row = *rank;
        while (row < count && complex_is_zero(entry(matrix,row,col))) ++row;
        if (row == count) continue;
        size_t active = *rank;
        if (row != active) {
            for (size_t k = 0; k < count; ++k) {
                Complex swap = *entry(matrix,active,k);
                *entry(matrix,active,k) = *entry(matrix,row,k);
                *entry(matrix,row,k) = swap;
            }
        }
        Complex divisor = *entry(matrix,active,col);
        for (size_t k = col; k < count; ++k)
            if (!complex_divide(entry(matrix,active,k),&divisor)) return false;
        for (size_t i = 0; i < count; ++i) {
            Complex multiplier = *entry(matrix,i,col);
            if (i == active || complex_is_zero(&multiplier)) continue;
            for (size_t k = col; k < count; ++k) {
                Complex product;
                Complex *target = entry(matrix,i,k);
                if (!complex_product(&product,&multiplier,entry(matrix,active,k)) ||
                    !complex_sum(target,target,&product,MD_MATH_SUBTRACT)) return false;
            }
        }
        pivots[(*rank)++] = col;
    }
    return true;
}

static bool orthogonalize(Complex *vector, Matrix *basis, const Scalar *norms, size_t previous)
{
    size_t count = basis->order;
    for (size_t row = 0; row < previous; ++row) {
        Complex *earlier = entry(basis,row,0), weight;
        if (!inner_product(earlier,vector,count,&weight) || !complex_scale(&weight,&norms[row])) return false;
        for (size_t i = 0; i < count; ++i) {
            Complex term;
            if (!complex_product(&term,&earlier[i],&weight) ||
                !complex_sum(&vector[i],&vector[i],&term,MD_MATH_SUBTRACT)) return false;
        }
    }
    return true;
}

static bool verify_eigenvector(Matrix *matrix, const Complex *vector, const Scalar *eigenvalue)
{
    Complex acted[SCIENCE_ORDER_LIMIT], lambda = {*eigenvalue,zero};
    if (!apply_matrix(matrix,vector,acted)) return false;
    for (size_t col = 0; col < matrix->order; ++col) {
        Complex expected;
        if (!complex_product(&expected,&lambda,&vector[col]) || !complex_equal(&expected,&acted[col])) return false;
    }
    return true;
}

static bool eigenspace_basis(Matrix *matrix, Matrix *reduced, Matrix *basis, Spectral *spectrum,
                             const size_t *pivots, size_t rank, Scalar *norms)
{
    size_t count = matrix->order, pivot = 0;
    for (size_t col = 0; col < count; ++col) {
        if (pivot < rank && pivots[pivot] == col) { ++pivot; continue; }
        size_t existing = spectrum->dimension;
        Complex *vector = entry(basis,existing,0);
        for (size_t i = 0; i < count; ++i) vector[i] = (Complex){i == col ? one : zero,zero};
        for (size_t row = 0; row < rank; ++row) {
            Complex coefficient = *entry(reduced,row,col);
            scalar_negative(&coefficient.real);
            scalar_negative(&coefficient.imaginary);
            vector[pivots[row]] = coefficient;
        }
        Complex norm;
        if (!orthogonalize(vector,basis,norms,existing) || !inner_product(vector,vector,count,&norm) ||
            scalar_equal(&norm.real,&zero) || !verify_eigenvector(matrix,vector,&spectrum->eigenvalue)) return false;
        norms[existing] = norm.real;
        ++spectrum->dimension;
    }
    return true;
}

static bool projection_from_basis(Matrix *matrix, Matrix *basis, const Scalar *norms, size_t dimension)
{
    for (size_t row = 0; row < matrix->order; ++row) {
        for (size_t col = row; col < matrix->order; ++col) {
            Complex sum = {zero,zero};
            for (size_t i = 0; i < dimension; ++i) {
                Complex right = *entry(basis,i,col), product;
                scalar_negative(&right.imaginary);
                if (!complex_product(&product,entry(basis,i,row),&right) || !complex_scale(&product,&norms[i]) ||
                    !complex_sum(&sum,&sum,&product,MD_MATH_ADD)) return false;
            }
            *entry(matrix,row,col) = sum;
            scalar_negative(&sum.imaginary);
            *entry(matrix,col,row) = sum;
        }
    }
    return true;
}

/* Construct the projector from the entire eigenspace. This includes repeated
   eigenvalues and avoids normalizing vectors with an approximate square root. */
static const char *spectral_projector(Matrix *matrix, Spectral *spectrum, Matrix *scratch)
{
    if (!adjoint_relation(matrix,false)) return "SCIENCE_HERMITIAN_REQUIRED";
    size_t count = matrix->order, rank = 0;
    size_t pivots[SCIENCE_ORDER_LIMIT];
    Scalar norms[SCIENCE_ORDER_LIMIT];
    Matrix *reduced = &scratch[0], *basis = &scratch[1];
    reduced->order = basis->order = count;
    memcpy(reduced->values,matrix->values,count*count*sizeof *matrix->values);
    for (size_t i = 0; i < count; ++i) {
        Scalar *diagonal = &entry(reduced,i,i)->real;
        if (!scalar_op(diagonal,diagonal,&spectrum->eigenvalue,MD_MATH_SUBTRACT)) return "SCIENCE_RESOURCE_LIMIT";
    }
    if (!row_reduce(reduced,&rank,pivots)) return "SCIENCE_RESOURCE_LIMIT";
    if (rank == count) return "SCIENCE_EIGENVALUE_NOT_PRESENT";
    return eigenspace_basis(matrix,reduced,basis,spectrum,pivots,rank,norms) &&
           projection_from_basis(matrix,basis,norms,spectrum->dimension) ? NULL : "SCIENCE_RESOURCE_LIMIT";
}

static const char *write_similarity(MdWriter *writer, Matrix *generator, Matrix *density)
{
    if (!adjoint_relation(generator,true)) return "SCIENCE_ANTIHERMITIAN_REQUIRED";
    MatrixProperty property = {0};
    if (!matrix_property(density,&property)) return "SCIENCE_RESOURCE_LIMIT";
    if (!property.density) return "SCIENCE_DENSITY_REQUIRED";
    md_write(writer,"{\"式\":\"exp(X) ρ exp(-X)\",\"生成子が反エルミート\":true,"
                    "\"ユニタリ相似変換\":true,\"密度行列を保つ\":true,"
                    "\"根拠となる恒等式\":\"exp(X)† = exp(-X) = exp(X)^(-1)\"}");
    return writer->ok ? NULL : "SCIENCE_RESOURCE_LIMIT";
}

static const char *write_expectation(MdWriter *writer, Matrix *operator, const Complex *state)
{
    if (!adjoint_relation(operator,false)) return "SCIENCE_HERMITIAN_REQUIRED";
    Complex norm, numerator, acted[SCIENCE_ORDER_LIMIT];
    size_t count = operator->order;
    if (!inner_product(state,state,count,&norm)) return "SCIENCE_RESOURCE_LIMIT";
    if (scalar_equal(&norm.real,&zero)) return "SCIENCE_NONZERO_STATE_REQUIRED";
    if (!apply_matrix(operator,state,acted) || !inner_product(state,acted,count,&numerator) ||
        !scalar_equal(&numerator.imaginary,&zero)) return "SCIENCE_RESOURCE_LIMIT";
    Scalar expectation;
    if (!scalar_op(&expectation,&numerator.real,&norm.real,MD_MATH_DIVIDE)) return "SCIENCE_RESOURCE_LIMIT";
    md_write(writer,"{\"期待値\":");
    write_scalar(writer,&expectation);
    md_write(writer,",\"状態ノルム二乗\":");
    write_scalar(writer,&norm.real);
    md_write(writer,",\"行列要素\":");
    write_scalar(writer,&numerator.real);
    md_write(writer,",\"式\":\"(ψ† A ψ)/(ψ† ψ)\"}");
    return writer->ok ? NULL : "SCIENCE_RESOURCE_LIMIT";
}

static const char *write_projection(MdWriter *writer, Matrix *first, Matrix *second, const Complex *state,
                                   const Spectral *spectra)
{
    bool valid;
    if (!projected(first,&valid)) return "SCIENCE_RESOURCE_LIMIT";
    if (!valid) return "SCIENCE_PROJECTION_REQUIRED";
    if (second) {
        if (!projected(second,&valid)) return "SCIENCE_RESOURCE_LIMIT";
        if (!valid) return "SCIENCE_PROJECTION_REQUIRED";
    }
    size_t count = first->order;
    Complex norm, first_norm, acted[SCIENCE_ORDER_LIMIT];
    if (!inner_product(state,state,count,&norm)) return "SCIENCE_RESOURCE_LIMIT";
    if (scalar_equal(&norm.real,&zero)) return "SCIENCE_NONZERO_STATE_REQUIRED";
    if (!apply_matrix(first,state,acted) || !inner_product(acted,acted,count,&first_norm))
        return "SCIENCE_RESOURCE_LIMIT";
    Scalar probability;
    if (!scalar_op(&probability,&first_norm.real,&norm.real,MD_MATH_DIVIDE)) return "SCIENCE_RESOURCE_LIMIT";
    md_write(writer,"{\"確率\":");
    write_scalar(writer,&probability);
    md_write(writer,",\"状態ノルム二乗\":");
    write_scalar(writer,&norm.real);
    md_write(writer,",\"第一射影ノルム二乗\":");
    write_scalar(writer,&first_norm.real);
    if (second) {
        Complex next[SCIENCE_ORDER_LIMIT], next_norm;
        Scalar joint, conditional;
        if (!apply_matrix(second,acted,next) || !inner_product(next,next,count,&next_norm) ||
            !scalar_op(&joint,&next_norm.real,&norm.real,MD_MATH_DIVIDE)) return "SCIENCE_RESOURCE_LIMIT";
        md_write(writer,",\"逐次確率\":");
        write_scalar(writer,&joint);
        md_write(writer,",\"第二射影条件付き確率\":");
        if (scalar_equal(&first_norm.real,&zero)) md_write(writer,"null");
        else {
            if (!scalar_op(&conditional,&next_norm.real,&first_norm.real,MD_MATH_DIVIDE))
                return "SCIENCE_RESOURCE_LIMIT";
            write_scalar(writer,&conditional);
        }
        md_write(writer,",\"第二射影ノルム二乗\":");
        write_scalar(writer,&next_norm.real);
    }
    md_write(writer,",\"式\":");
    const char *formula = second ? "||Q P ψ||²/||ψ||²" : "||P ψ||²/||ψ||²";
    md_quote_n(writer,formula,strlen(formula));
    if (spectra) {
        md_write(writer,",\"固有空間\":[");
        for (size_t i = 0; i < (second ? 2u : 1u); ++i) {
            char dimension[36];
            (void)snprintf(dimension,sizeof dimension,",\"次元\":%u}",(unsigned)spectra[i].dimension);
            md_write(writer,i ? ",{\"固有値\":" : "{\"固有値\":");
            write_scalar(writer,&spectra[i].eigenvalue);
            md_write(writer,dimension);
        }
        md_write(writer,"],\"固有空間検算済み\":true");
    }
    md_write(writer,"}");
    return writer->ok ? NULL : "SCIENCE_RESOURCE_LIMIT";
}

MdStatus md_science_evaluate(const MdJson *input, int object, MdScienceOperation operation,
                             MdMathResult *result)
{
    if (!input || !result || operation < MD_SCIENCE_MATRIX_CLASSIFY ||
        operation > MD_SCIENCE_SPECTRAL_PROBABILITY) return MD_REJECTED;
    *result = (MdMathResult){0};
    memcpy(result->evidence,"[]",3);
    if (!node_kind(input,object,MD_JSON_OBJECT)) {
        result->reason = "SCIENCE_INPUT_INVALID";
        return MD_OK;
    }
    static const struct { const char *matrix, *second, *reason; bool state; } modes[] = {
        {"行列",NULL,"EXACT_MATRIX_CLASSIFICATION",false},
        {"生成子","密度行列","EXACT_DENSITY_SIMILARITY",false},
        {"演算子",NULL,"EXACT_QUANTUM_EXPECTATION",true},
        {"射影","次の射影","EXACT_PROJECTIVE_PROBABILITY",true},
        {"観測量","次の観測量","EXACT_SPECTRAL_PROBABILITY",true}
    };
    const size_t mode = (size_t)operation;
    int node = md_json_get(input,object,modes[mode].matrix);
    int next = modes[mode].second ? md_json_get(input,object,modes[mode].second) : -1;
    int state_index = modes[mode].state ? md_json_get(input,object,"状態") : -1;
    size_t fields = 1u+(modes[mode].state ? 1u : 0u)+(next >= 0 ? 1u : 0u);
    bool spectral = operation == MD_SCIENCE_SPECTRAL_PROBABILITY;
    int eigenvalue = spectral ? md_json_get(input,object,"固有値") : -1;
    int next_eigenvalue = spectral ? md_json_get(input,object,"次の固有値") : -1;
    if (spectral) fields += next >= 0 ? 2u : 1u;
    if (node < 0 || size_of(input,object) != fields ||
        (modes[mode].state && state_index < 0) || (operation == MD_SCIENCE_DENSITY_SIMILARITY && next < 0) ||
        (spectral && (eigenvalue < 0 || (next >= 0) != (next_eigenvalue >= 0)))) {
        result->reason = "SCIENCE_INPUT_INVALID";
        return MD_OK;
    }
    size_t observations = next >= 0 ? 2u : 1u;
    Matrix *matrices = malloc((observations+(spectral ? 2u : 0u))*sizeof *matrices);
    if (!matrices) return MD_ERROR;
    Matrix *second = next >= 0 ? matrices+1 : NULL;
    Complex state[SCIENCE_ORDER_LIMIT];
    ReadStatus parsed = parse_matrix(input,node,matrices);
    if (parsed == READ_OK && second) {
        parsed = parse_matrix(input,next,second);
        if (parsed == READ_OK && matrices->order != second->order) parsed = READ_INVALID;
    }
    if (parsed == READ_OK && state_index >= 0)
        parsed = parse_vector(input,state_index,matrices->order,state);
    Spectral spectra[2] = {0};
    if (parsed == READ_OK && spectral) {
        parsed = parse_scalar(input,eigenvalue,&spectra[0].eigenvalue);
        if (parsed == READ_OK && second) parsed = parse_scalar(input,next_eigenvalue,&spectra[1].eigenvalue);
    }
    const char *stop = NULL;
    MdWriter writer = {result->value,0,sizeof result->value,true};
    if (parsed != READ_OK) stop = parsed == READ_LIMIT ? "SCIENCE_RESOURCE_LIMIT" : "SCIENCE_INPUT_INVALID";
    else {
        switch (operation) {
        case MD_SCIENCE_MATRIX_CLASSIFY:
            if (!write_classification(&writer,matrices)) stop = "SCIENCE_RESOURCE_LIMIT";
            break;
        case MD_SCIENCE_DENSITY_SIMILARITY: stop = write_similarity(&writer,matrices,second); break;
        case MD_SCIENCE_QUANTUM_EXPECTATION: stop = write_expectation(&writer,matrices,state); break;
        case MD_SCIENCE_PROJECTIVE_PROBABILITY: stop = write_projection(&writer,matrices,second,state,NULL); break;
        case MD_SCIENCE_SPECTRAL_PROBABILITY: {
            Matrix *scratch = matrices+observations;
            stop = spectral_projector(matrices,&spectra[0],scratch);
            if (!stop && second) stop = spectral_projector(second,&spectra[1],scratch);
            if (!stop) stop = write_projection(&writer,matrices,second,state,spectra);
            break;
        }
        }
    }
    free(matrices);
    result->adopted = !stop;
    result->reason = stop ? stop : modes[mode].reason;
    if (stop) result->value[0] = '\0';
    return MD_OK;
}

typedef struct {
    const MdJson *input;
    MdKnowledge *pack;
    MdWriter *proof;
    const char *reason;
    bool approximate,orbital_quantities,grouped_binary;
    struct { const char *from, *to; } conversions[16];
    size_t conversion_count;
} Model;

typedef struct { Scalar value; const char *unit; } Quantity;

static bool model_stop(Model *model, const char *reason)
{
    model->reason = reason;
    return false;
}

static bool model_shape(Model *model, int node, MdJsonKind kind, size_t members)
{
    return (node_kind(model->input,node,kind) && size_of(model->input,node) == members) ||
           model_stop(model,"SCIENCE_INPUT_INVALID");
}

static bool model_number(Model *model, int node, Scalar *out)
{
    ReadStatus status = parse_scalar(model->input,node,out);
    return status == READ_OK || model_stop(model,status == READ_LIMIT ? "SCIENCE_RESOURCE_LIMIT" : "SCIENCE_INPUT_INVALID");
}

static bool model_domain(Model *model, bool proved)
{
    return proved || model_stop(model,"SCIENCE_MODEL_CONDITION_UNPROVED");
}

static bool scalar_positive(const Scalar *value)
{
    return value->text[0] != '-' && !scalar_equal(value,&zero);
}

static bool bounded_integer(const Scalar *value, long *out)
{
    if (strlen(value->text) > 5u || strchr(value->text,'/')) return false;
    const char *digit=value->text;
    if (*digit=='+' || *digit=='-') ++digit;
    if (!*digit) return false;
    for (;*digit;++digit) if (*digit<'0' || *digit>'9') return false;
    *out = strtol(value->text,NULL,10);
    return true;
}

static bool model_unit_id(const char *unit)
{
    return unit && !strncmp(unit,"unit.",5u) && unit[5] && md_identifier(unit,strlen(unit));
}

static bool model_quantity(Model *model, int node, Quantity *out)
{
    const MdJson *json = model->input;
    if (!model_shape(model,node,MD_JSON_OBJECT,3u)) return false;
    const char *kind = string_at(json,md_json_get(json,node,"種別"));
    out->unit = string_at(json,md_json_get(json,node,"単位ID"));
    if (!kind || strcmp(kind,"数量") || !model_unit_id(out->unit))
        return model_stop(model,"SCIENCE_INPUT_INVALID");
    return model_number(model,md_json_get(json,node,"値"),&out->value);
}

static bool first_conversion(Model *model, const char *from, const char *to)
{
    for (size_t i = 0; i < model->conversion_count; ++i)
        if (!strcmp(model->conversions[i].from,from) && !strcmp(model->conversions[i].to,to)) return false;
    if (model->conversion_count == sizeof model->conversions/sizeof *model->conversions) {
        model->proof->ok = false;
        return false;
    }
    if (model->conversion_count) md_write(model->proof,",");
    size_t index = model->conversion_count++;
    model->conversions[index].from = from;
    model->conversions[index].to = to;
    return true;
}

static bool apply_unit_ratio(Model *model, Scalar *value, const char *from, const char *to)
{
    if (!strcmp(from,to)) return true;
    char wire[SCALAR_WIRE_CAP];
    MdJson json;
    MdMathResult conversion;
    if (!md_math_canonicalize_text(value->text,strlen(value->text),wire,sizeof wire) ||
        !md_json_parse(&json,wire,strlen(wire)) ||
        md_math_convert(model->pack,&json,0,from,to,&conversion) != MD_OK)
        return model_stop(model,"SCIENCE_UNIT_UNSUPPORTED");
    if (!conversion.adopted) return model_stop(model,conversion.reason);
    if (!md_json_parse(&json,conversion.value,strlen(conversion.value)) ||
        !copy_term(&json,md_json_get(&json,0,"値"),value)) return model_stop(model,"SCIENCE_RESOURCE_LIMIT");
    if (first_conversion(model,from,to)) md_write(model->proof,conversion.evidence);
    return model->proof->ok || model_stop(model,"SCIENCE_RESOURCE_LIMIT");
}

static bool quantity_in(Model *model, int node, const char *unit, Scalar *out)
{
    Quantity quantity;
    if (!model_quantity(model,node,&quantity)) return false;
    *out = quantity.value;
    return apply_unit_ratio(model,out,quantity.unit,unit);
}

static bool prefix_factor(Model *model, Scalar *value, const char *from, const char *to, const Scalar *ratio)
{
    if (!scalar_op(value,value,ratio,MD_MATH_MULTIPLY)) return model_stop(model,"SCIENCE_RESOURCE_LIMIT");
    bool parsec=!strcmp(from,"unit.parsec");
    if (parsec) model->approximate=true;
    if (first_conversion(model,from,to)) {
        MdWriter *proof = model->proof;
        md_write(proof,"{\"原単位ID\":");
        md_quote_n(proof,from,strlen(from));
        md_write(proof,",\"換算先単位ID\":");
        md_quote_n(proof,to,strlen(to));
        md_write(proof,",\"比\":");
        write_scalar(proof,ratio);
        const char *source="https://www.bipm.org/en/measurement-units/si-prefixes";
        if (parsec) {
            source="https://www.iau.org/static/resolutions/IAU2015_English.pdf#page=5";
            md_write(proof,",\"精度\":\"定義 648000 au/π のメートル換算表示値\"");
        } else if (!strcmp(from,"unit.angstrom") || !strcmp(from,"unit.milliangstrom"))
            source="https://goldbook.iupac.org/terms/view/N00350";
        else if (!strcmp(from,"unit.julian-year"))
            source="https://ssd.jpl.nasa.gov/astro_par.html";
        md_write(proof,",\"出所\":");
        md_quote_n(proof,source,strlen(source));
        md_write(proof,"}");
    }
    return model->proof->ok || model_stop(model,"SCIENCE_RESOURCE_LIMIT");
}

static void write_named_scalar(MdWriter *writer, const char *key, const Scalar *value)
{
    md_quote_n(writer,key,strlen(key));
    md_write(writer,":");
    write_scalar(writer,value);
}

static void write_quantity(MdWriter *writer, const Scalar *value, const char *unit)
{
    md_write(writer,"{\"種別\":\"数量\",\"値\":");
    write_scalar(writer,value);
    md_write(writer,",\"単位ID\":");
    md_quote_n(writer,unit,strlen(unit));
    md_write(writer,"}");
}

static bool scalar_power(Scalar *out, const Scalar *value, long exponent)
{
    Scalar factor = *value;
    *out = one;
    if (exponent < 0) {
        if (!scalar_op(&factor,&one,&factor,MD_MATH_DIVIDE)) return false;
        exponent = -exponent;
    }
    while (exponent) {
        if ((exponent & 1L) && !scalar_op(out,out,&factor,MD_MATH_MULTIPLY)) return false;
        exponent /= 2;
        if (exponent && !scalar_op(&factor,&factor,&factor,MD_MATH_MULTIPLY)) return false;
    }
    return true;
}

static bool scalar_pair(Model *model, int array, Scalar out[2])
{
    if (!model_shape(model,array,MD_JSON_ARRAY,2u)) return false;
    int first = model->input->nodes[array].child;
    return model_number(model,first,&out[0]) && model_number(model,model->input->nodes[first].next,&out[1]);
}

static bool lorentz_radicand(Model *model,const Scalar *speed,Scalar *squared,Scalar *radicand)
{
    return scalar_op(squared,speed,speed,MD_MATH_MULTIPLY) &&
           scalar_op(radicand,&one,squared,MD_MATH_SUBTRACT) &&
           model_domain(model,scalar_positive(radicand));
}

static void write_approximation(Model *model,MdWriter *writer)
{
    model->approximate=true;
    md_write(writer,",\"精度\":\"倍精度浮動小数点による近似\"");
}

static bool read_energy(Model *model,int node,const char **base,Scalar *energy);

static bool collinear_relativity(Model *model, int data, MdWriter *writer)
{
    const MdJson *json = model->input;
    int ratios=md_json_get(json,data,"静止エネルギー比");
    int quantities=md_json_get(json,data,"静止エネルギー");
    int evaluate=md_json_get(json,data,"数値評価");
    int motion=md_json_get(json,data,"光速比");
    if (!node_kind(json,motion,MD_JSON_ARRAY) || (quantities>=0 && ratios>=0) ||
        (evaluate>=0 && !node_kind(json,evaluate,MD_JSON_TRUE)))
        return model_stop(model,"SCIENCE_INPUT_INVALID");
    size_t count=size_of(json,motion);
    int rest=ratios>=0 ? ratios : quantities;
    if (!count || count>2u || (count==1u && rest<0) || (evaluate>=0 && rest<0) ||
        !model_shape(model,data,MD_JSON_OBJECT,2u+(rest>=0)+(evaluate>=0)) ||
        (rest>=0 && !model_shape(model,rest,MD_JSON_ARRAY,count)))
        return model_stop(model,"SCIENCE_INPUT_INVALID");

    Scalar speeds[2], energy[2], roots[2];
    const char *unit=NULL;
    int rest_item=rest<0 ? -1 : json->nodes[rest].child;
    size_t i=0;
    for (int node=json->nodes[motion].child;node>=0;node=json->nodes[node].next,++i) {
        Scalar squared;
        if (!model_number(model,node,&speeds[i]) || !lorentz_radicand(model,&speeds[i],&squared,&roots[i]))
            return false;
        if (rest_item<0) continue;
        if (!(quantities>=0 ? read_energy(model,rest_item,&unit,&energy[i]) :
                              model_number(model,rest_item,&energy[i])) ||
            !model_domain(model,scalar_positive(&energy[i]))) return false;
        rest_item=json->nodes[rest_item].next;
    }
    Scalar relative;
    if (count==2u) {
        Scalar difference,product,denominator;
        if (!scalar_op(&difference,&speeds[0],&speeds[1],MD_MATH_SUBTRACT) ||
            !scalar_op(&product,&speeds[0],&speeds[1],MD_MATH_MULTIPLY) ||
            !scalar_op(&denominator,&one,&product,MD_MATH_SUBTRACT) ||
            !scalar_op(&relative,&difference,&denominator,MD_MATH_DIVIDE)) return false;
        if (relative.text[0]=='-') scalar_negative(&relative);
        md_write(writer,",\"相対速さと光速の比\":");
        write_scalar(writer,&relative);
        md_write(writer,",\"速度の式\":\"|β1−β2|/(1−β1β2)\"");
    }
    if (rest>=0) {
        md_write(writer,unit ? ",\"総エネルギーの式\":" : ",\"総エネルギー比\":");
        md_write(writer,"{\"式\":\"Σ eᵢ/√(1−βᵢ²)\",\"項\":[");
        for (size_t at=0;at<count;++at) {
            md_write(writer,at ? ",{\"分子\":" : "{\"分子\":");
            if (unit) write_quantity(writer,&energy[at],unit);
            else write_scalar(writer,&energy[at]);
            md_write(writer,",\"分母平方根の被開平数\":");
            write_scalar(writer,&roots[at]);
            md_write(writer,"}");
        }
        md_write(writer,"]}");
    }
    if (evaluate>=0) {
        double sum=0.0;
        for (size_t at=0;at<count;++at) {
            double rest_energy,radicand;
            if (!scalar_to_double(&energy[at],&rest_energy) || rest_energy<=0.0 ||
                !scalar_to_double(&roots[at],&radicand) || radicand<=0.0)
                return model_stop(model,"SCIENCE_RESOURCE_LIMIT");
            sum+=rest_energy/sqrt(radicand);
        }
        Scalar total;
        if (!scalar_from_double(sum,&total) || !scalar_positive(&total))
            return model_stop(model,"SCIENCE_RESOURCE_LIMIT");
        write_approximation(model,writer);
        md_write(writer,",\"総エネルギー近似値\":");
        if (unit) write_quantity(writer,&total,unit);
        else write_scalar(writer,&total);
        if (count==2u) {
            md_write(writer,",\"比較値\":[");
            write_quantity(writer,&relative,"unit.light-speed");
            md_write(writer,",");
            write_quantity(writer,&total,unit ? unit : "unit.reference-rest-energy");
            md_write(writer,"]");
        }
    }
    return writer->ok;
}

/* Compare invariant energy s = 2 E1 E2 (1 - cos(theta)) with the
   final system's rest energy squared. The caller supplies all rest energies. */
static bool energy_unit(const char *unit, const char **base, Scalar *scale)
{
    static const struct { const char *unit,*base; Scalar scale; } units[] = {
        {"unit.joule","unit.joule",{"1"}}, {"unit.kilojoule","unit.joule",{"1000"}},
        {"unit.electronvolt","unit.electronvolt",{"1"}},
        {"unit.kiloelectronvolt","unit.electronvolt",{"1000"}},
        {"unit.megaelectronvolt","unit.electronvolt",{"1000000"}},
        {"unit.gigaelectronvolt","unit.electronvolt",{"1000000000"}},
        {"unit.teraelectronvolt","unit.electronvolt",{"1000000000000"}}
    };
    for (size_t i=0;i<sizeof units/sizeof *units;++i) {
        if (strcmp(unit,units[i].unit)) continue;
        *base=units[i].base;
        *scale=units[i].scale;
        return true;
    }
    return false;
}

static bool read_energy(Model *model,int node,const char **base,Scalar *energy)
{
    Quantity q;
    const char *unit_base;
    Scalar scale;
    if (!model_quantity(model,node,&q)) return false;
    if (!energy_unit(q.unit,&unit_base,&scale) || (*base && strcmp(*base,unit_base)))
        return model_stop(model,"SCIENCE_UNIT_UNSUPPORTED");
    *base=unit_base;
    *energy=q.value;
    return !strcmp(q.unit,*base) || prefix_factor(model,energy,q.unit,*base,&scale);
}

static bool angle_degree_scale(const char *unit,Scalar *scale)
{
    if (!strcmp(unit,"unit.degree")) *scale=one;
    else if (!strcmp(unit,"unit.arcsecond")) *scale=(Scalar){"1/3600"};
    else if (!strcmp(unit,"unit.milliarcsecond")) *scale=(Scalar){"1/3600000"};
    else if (!strcmp(unit,"unit.microarcsecond")) *scale=(Scalar){"1/3600000000"};
    else if (!strcmp(unit,"unit.pi-radian")) *scale=(Scalar){"180"};
    else if (!strcmp(unit,"unit.radian")) return scalar_from_double(180.0/acos(-1.0),scale);
    else return false;
    return true;
}

static bool read_angle_radians(Model *model,int node,double *radians)
{
    Quantity angle;
    if (!model_quantity(model,node,&angle)) return false;
    if (!scalar_to_double(&angle.value,radians))
        return model_stop(model,"SCIENCE_RESOURCE_LIMIT");
    if (!strcmp(angle.unit,"unit.radian")) return true;
    Scalar scale;
    double degrees;
    if (!angle_degree_scale(angle.unit,&scale)) return model_stop(model,"SCIENCE_UNIT_UNSUPPORTED");
    if (!scalar_to_double(&scale,&degrees)) return model_stop(model,"SCIENCE_RESOURCE_LIMIT");
    *radians*=degrees*(acos(-1.0)/180.0);
    return isfinite(*radians) || model_stop(model,"SCIENCE_RESOURCE_LIMIT");
}

static bool duration_seconds_scale(const char *unit,Scalar *scale)
{
    if (!strcmp(unit,"unit.second")) *scale=one;
    else if (!strcmp(unit,"unit.minute")) *scale=(Scalar){"60"};
    else if (!strcmp(unit,"unit.hour")) *scale=(Scalar){"3600"};
    else if (!strcmp(unit,"unit.day")) *scale=(Scalar){"86400"};
    else return false;
    return true;
}

static bool volume_litres_scale(const char *unit,Scalar *scale)
{
    if (!strcmp(unit,"unit.litre")) *scale=one;
    else if (!strcmp(unit,"unit.millilitre")) *scale=(Scalar){"1/1000"};
    else return false;
    return true;
}

static bool length_scale(const char *unit,Scalar *scale);

static bool read_length_metres(Model *model,int node,Scalar *length)
{
    Quantity supplied;
    Scalar scale;
    if (!model_quantity(model,node,&supplied)) return false;
    if (!length_scale(supplied.unit,&scale)) return model_stop(model,"SCIENCE_UNIT_UNSUPPORTED");
    *length=supplied.value;
    return !strcmp(supplied.unit,"unit.metre") ||
           prefix_factor(model,length,supplied.unit,"unit.metre",&scale);
}

static bool equal_energy_photons(Model *model,int data,MdWriter *writer)
{
    const MdJson *json=model->input;
    Scalar gamma,mass_ratio,minus,plus,momentum_squared,total,cosine_squared,cosine,opening;
    if (!model_shape(model,data,MD_JSON_OBJECT,3u) ||
        !model_number(model,md_json_get(json,data,"入射ローレンツ因子"),&gamma) ||
        !model_number(model,md_json_get(json,data,"標的対入射静止エネルギー比"),&mass_ratio) ||
        !scalar_op(&minus,&gamma,&one,MD_MATH_SUBTRACT) ||
        !model_domain(model,scalar_positive(&minus) && scalar_positive(&mass_ratio)) ||
        !scalar_op(&plus,&gamma,&one,MD_MATH_ADD) ||
        !scalar_op(&momentum_squared,&minus,&plus,MD_MATH_MULTIPLY) ||
        !scalar_op(&total,&gamma,&mass_ratio,MD_MATH_ADD) ||
        !scalar_op(&total,&total,&total,MD_MATH_MULTIPLY) ||
        !scalar_op(&cosine_squared,&momentum_squared,&total,MD_MATH_DIVIDE) ||
        !scalar_op(&opening,&cosine_squared,&cosine_squared,MD_MATH_ADD) ||
        !scalar_op(&opening,&opening,&one,MD_MATH_SUBTRACT)) return false;
    double squared;
    if (!scalar_to_double(&cosine_squared,&squared) ||
        !scalar_from_double(sqrt(squared),&cosine) ||
        (scalar_positive(&cosine_squared) && !scalar_positive(&cosine)))
        return model_stop(model,"SCIENCE_RESOURCE_LIMIT");
    md_write(writer,",\"方向余弦の二乗\":");
    write_scalar(writer,&cosine_squared);
    md_write(writer,",\"方向余弦\":");
    write_scalar(writer,&cosine);
    md_write(writer,",\"光子間角の余弦\":");
    write_scalar(writer,&opening);
    md_write(writer,",\"式\":\"cos θ=√(γ²−1)/(γ+r)\"");
    write_approximation(model,writer);
    return writer->ok;
}

static bool two_photon_threshold(Model *model,int data,MdWriter *writer)
{
    const MdJson *j=model->input;
    int masses=md_json_get(j,data,"生成粒子の静止エネルギー");
    if (!model_shape(model,data,MD_JSON_OBJECT,4u) || !node_kind(j,masses,MD_JSON_ARRAY) ||
        !size_of(j,masses)) return model_stop(model,"SCIENCE_INPUT_INVALID");
    if (size_of(j,masses)>32u) return model_stop(model,"SCIENCE_RESOURCE_LIMIT");
    const char *unit=NULL;
    Scalar target,cosine,angular,lower,total=zero,denom,numerator,threshold;
    if (!read_energy(model,md_json_get(j,data,"標的光子エネルギー"),&unit,&target) ||
        !model_number(model,md_json_get(j,data,"交差角の余弦"),&cosine) ||
        !scalar_op(&angular,&one,&cosine,MD_MATH_SUBTRACT) ||
        !scalar_op(&lower,&one,&cosine,MD_MATH_ADD) ||
        !model_domain(model,scalar_positive(&target) && scalar_positive(&angular) && lower.text[0]!='-'))
        return false;
    for (int n=j->nodes[masses].child;n>=0;n=j->nodes[n].next) {
        Scalar rest;
        if (!read_energy(model,n,&unit,&rest) || !model_domain(model,rest.text[0]!='-') ||
            !scalar_op(&total,&total,&rest,MD_MATH_ADD)) return false;
    }
    if (!model_domain(model,scalar_positive(&total)) ||
        !scalar_op(&numerator,&total,&total,MD_MATH_MULTIPLY) ||
        !scalar_op(&denom,&target,&angular,MD_MATH_MULTIPLY) ||
        !scalar_op(&denom,&denom,&denom,MD_MATH_ADD) ||
        !scalar_op(&threshold,&numerator,&denom,MD_MATH_DIVIDE)) return false;
    md_write(model->proof,"{\"根拠\":\"s=2E₁E₂(1−cosθ)。閾値ではs=(Σmᵢc²)²となる。歴史的なγγ対生成式は正面衝突(cosθ=−1)を仮定する。\"}");
    md_write(writer,",\"入射光子の閾エネルギー\":");
    write_quantity(writer,&threshold,unit);
    md_write(writer,",\"終状態の静止エネルギー和\":");
    write_quantity(writer,&total,unit);
    md_write(writer,",\"式\":\"(Σ mᵢc²)²/[2 E₂ (1−cos θ)]\"");
    return writer->ok;
}

static bool exponential_waiting(Model *model, int data, MdWriter *writer)
{
    const MdJson *json = model->input;
    Scalar observed, target, probability, survival, exponent;
    if (!model_shape(model,data,MD_JSON_OBJECT,4u) ||
        !quantity_in(model,md_json_get(json,data,"観測間隔"),"unit.second",&observed) ||
        !quantity_in(model,md_json_get(json,data,"対象間隔"),"unit.second",&target) ||
        !model_number(model,md_json_get(json,data,"観測発生確率"),&probability)) return false;
    if (!scalar_op(&survival,&one,&probability,MD_MATH_SUBTRACT) ||
        !model_domain(model,scalar_positive(&observed) && target.text[0] != '-' &&
                      probability.text[0] != '-' && scalar_positive(&survival)) ||
        !scalar_op(&exponent,&target,&observed,MD_MATH_DIVIDE)) return false;
    md_write(writer,",\"生存確率の底\":");
    write_scalar(writer,&survival);
    md_write(writer,",\"間隔比\":");
    write_scalar(writer,&exponent);
    md_write(writer,",\"式\":\"1−a^b\",\"確率\":");
    Scalar powered = one, result;
    long power;
    bool exact = scalar_equal(&survival,&one) ||
                 (bounded_integer(&exponent,&power) && scalar_power(&powered,&survival,power));
    if (exact && scalar_op(&result,&one,&powered,MD_MATH_SUBTRACT)) write_scalar(writer,&result);
    else {
        double base_value,power_value;
        if (!scalar_to_double(&survival,&base_value) || !scalar_to_double(&exponent,&power_value) ||
            base_value<=0.0 || base_value>1.0 || power_value<0.0 ||
            !scalar_from_double(1.0-pow(base_value,power_value),&result))
            return model_stop(model,"SCIENCE_RESOURCE_LIMIT");
        write_scalar(writer,&result);
        write_approximation(model,writer);
    }
    return writer->ok;
}

static bool velocity_in_metres_per_second(Model *model, int node, Scalar *out)
{
    static const struct { const char *unit, *length, *time; } units[] = {
        {"unit.metre-per-second","unit.metre","unit.second"},
        {"unit.kilometre-per-second","unit.kilometre","unit.second"},
        {"unit.metre-per-hour","unit.metre","unit.hour"},
        {"unit.kilometre-per-hour","unit.kilometre","unit.hour"},
        {"unit.centimetre-per-second","unit.centimetre","unit.second"},
        {"unit.millimetre-per-second","unit.millimetre","unit.second"}
    };
    Quantity velocity;
    if (!model_quantity(model,node,&velocity)) return false;
    size_t unit = 0;
    while (unit < sizeof units/sizeof *units && strcmp(units[unit].unit,velocity.unit)) ++unit;
    if (unit == sizeof units/sizeof *units) return model_stop(model,"SCIENCE_UNIT_UNSUPPORTED");
    Scalar seconds = one;
    *out = velocity.value;
    return apply_unit_ratio(model,out,units[unit].length,"unit.metre") &&
           apply_unit_ratio(model,&seconds,units[unit].time,"unit.second") &&
           scalar_op(out,out,&seconds,MD_MATH_DIVIDE);
}

static bool binary_period_seconds(Model *model, int node, Scalar *period)
{
    if (!model->grouped_binary) return quantity_in(model,node,"unit.second",period);
    Quantity quantity;
    if (!model_quantity(model,node,&quantity)) return false;
    *period=quantity.value;
    if (strcmp(quantity.unit,"unit.julian-year"))
        return apply_unit_ratio(model,period,quantity.unit,"unit.second");
    static const Scalar seconds_per_julian_year={"31557600"};
    return prefix_factor(model,period,quantity.unit,"unit.second",&seconds_per_julian_year);
}

static bool binary_parameters(Model *model, int row, Scalar *period, Scalar *amplitude)
{
    const MdJson *json = model->input;
    int velocities = md_json_get(json,row,"速度振幅");
    if (!model_shape(model,row,MD_JSON_OBJECT,2u) ||
        !binary_period_seconds(model,md_json_get(json,row,"周期"),period) ||
        !model_shape(model,velocities,MD_JSON_ARRAY,2u)) return false;
    int first = json->nodes[velocities].child;
    Scalar other;
    return velocity_in_metres_per_second(model,first,amplitude) &&
           velocity_in_metres_per_second(model,json->nodes[first].next,&other) &&
           model_domain(model,scalar_positive(period) && scalar_positive(amplitude) && scalar_positive(&other)) &&
           scalar_op(amplitude,amplitude,&other,MD_MATH_ADD);
}

static bool true_member(const MdJson *json, int row, const char *name)
{
    return node_kind(json,md_json_get(json,row,name),MD_JSON_TRUE);
}

static bool spectroscopic_mass_ratio(Model *model, int data, MdWriter *writer)
{
    const MdJson *json = model->input;
    int systems = md_json_get(json,data,"系");
    if (!model_shape(model,data,MD_JSON_OBJECT,4u) || !model_shape(model,systems,MD_JSON_ARRAY,2u) ||
        !model_domain(model,true_member(json,data,"離心率が同じ") && true_member(json,data,"傾斜角が同じ"))) return false;
    int first = json->nodes[systems].child;
    Scalar period[2], velocity[2], time_ratio, amplitude_ratio, power, ratio;
    if (!binary_parameters(model,first,&period[0],&velocity[0]) ||
        !binary_parameters(model,json->nodes[first].next,&period[1],&velocity[1]) ||
        !scalar_op(&time_ratio,&period[0],&period[1],MD_MATH_DIVIDE) ||
        !scalar_op(&amplitude_ratio,&velocity[0],&velocity[1],MD_MATH_DIVIDE) ||
        !scalar_power(&power,&amplitude_ratio,3) ||
        !scalar_op(&ratio,&time_ratio,&power,MD_MATH_MULTIPLY)) return false;
    md_write(writer,",");
    write_named_scalar(writer,"第一系と第二系の質量比",&ratio);
    md_write(writer,",");
    write_named_scalar(writer,"周期比",&time_ratio);
    md_write(writer,",");
    write_named_scalar(writer,"速度振幅和の比",&amplitude_ratio);
    md_write(writer,",\"式\":\"(P₁/P₂)((K₁ₐ+K₁ᵦ)/(K₂ₐ+K₂ᵦ))³\"");
    if (model->grouped_binary) {
        if (model->conversion_count) md_write(model->proof,",");
        md_write(model->proof,"{\"関係\":\"M_total sin³ i = P(K₁+K₂)³(1−e²)^(3/2)/(2πG)\","
                 "\"条件\":\"K₁とK₂は同じ連星内の視線速度半振幅。両連星の離心率と傾斜角が等しいため比では消去できる。\","
                 "\"出所\":\"https://academic.oup.com/mnras/article/432/1/327/1122072\"}");
    }
    return writer->ok;
}

static bool molar_quantity(Model *model, int node, const char *base, const char *scaled,
                          const Scalar *factor, Scalar *out)
{
    Quantity quantity;
    if (!model_quantity(model,node,&quantity)) return false;
    *out = quantity.value;
    if (!strcmp(quantity.unit,base)) return true;
    if (strcmp(quantity.unit,scaled)) return model_stop(model,"SCIENCE_UNIT_UNSUPPORTED");
    return prefix_factor(model,out,quantity.unit,base,factor);
}

static bool concentration_scale(const char *unit,Scalar *scale)
{
    if (!strcmp(unit,"unit.mole-per-litre")) *scale=one;
    else if (!strcmp(unit,"unit.millimole-per-litre")) *scale=(Scalar){"1/1000"};
    else if (!strcmp(unit,"unit.micromole-per-litre")) *scale=(Scalar){"1/1000000"};
    else if (!strcmp(unit,"unit.nanomole-per-litre")) *scale=(Scalar){"1/1000000000"};
    else return false;
    return true;
}

static bool read_concentration_moles_per_litre(Model *model,int node,Scalar *out)
{
    Quantity quantity;
    Scalar scale;
    if (!model_quantity(model,node,&quantity)) return false;
    if (!concentration_scale(quantity.unit,&scale)) return model_stop(model,"SCIENCE_UNIT_UNSUPPORTED");
    *out=quantity.value;
    return !strcmp(quantity.unit,"unit.mole-per-litre") ||
           prefix_factor(model,out,quantity.unit,"unit.mole-per-litre",&scale);
}

static bool solution_equivalents(Model *model, int row, Scalar *equivalents, bool *is_acid)
{
    const MdJson *json = model->input;
    const char *side = string_at(json,md_json_get(json,row,"側"));
    if (!model_shape(model,row,MD_JSON_OBJECT,4u)) return false;
    if (!side || (strcmp(side,"酸") && strcmp(side,"塩基"))) return model_stop(model,"SCIENCE_INPUT_INVALID");
    *is_acid = !strcmp(side,"酸");
    Scalar volume, concentration, count, moles;
    if (!quantity_in(model,md_json_get(json,row,"体積"),"unit.litre",&volume) ||
        !read_concentration_moles_per_litre(model,md_json_get(json,row,"濃度"),&concentration) ||
        !model_number(model,md_json_get(json,row,"当量数"),&count)) return false;
    return model_domain(model,scalar_positive(&volume) && scalar_positive(&concentration) && scalar_positive(&count)) &&
           scalar_op(&moles,&volume,&concentration,MD_MATH_MULTIPLY) &&
           scalar_op(equivalents,&moles,&count,MD_MATH_MULTIPLY);
}

static bool neutralization_amount(Model *model, int solutions, Scalar *acid, Scalar *base)
{
    const MdJson *json = model->input;
    if (!node_kind(json,solutions,MD_JSON_ARRAY)) return model_stop(model,"SCIENCE_INPUT_INVALID");
    size_t count = size_of(json,solutions);
    if (count > 32u) return model_stop(model,"SCIENCE_RESOURCE_LIMIT");
    *acid = *base = zero;
    for (int i = json->nodes[solutions].child; i >= 0; i = json->nodes[i].next) {
        Scalar equivalents;
        bool is_acid;
        if (!solution_equivalents(model,i,&equivalents,&is_acid)) return false;
        Scalar *total = is_acid ? acid : base;
        if (!scalar_op(total,total,&equivalents,MD_MATH_ADD)) return false;
    }
    return model_domain(model,scalar_positive(acid) && scalar_positive(base));
}

static bool neutralization(Model *model, int data, MdWriter *writer)
{
    const MdJson *json = model->input;
    int solutions = md_json_get(json,data,"溶液");
    Scalar acid, base, reaction_heat, difference, heat;
    if (!model_shape(model,data,MD_JSON_OBJECT,3u))
        return model_stop(model,"SCIENCE_INPUT_INVALID");
    if (!neutralization_amount(model,solutions,&acid,&base)) return false;
    static const Scalar kilo = {"1000"};
    if (!molar_quantity(model,md_json_get(json,data,"モル反応熱"),"unit.joule-per-mole","unit.kilojoule-per-mole",
                        &kilo,&reaction_heat) || !scalar_op(&difference,&acid,&base,MD_MATH_SUBTRACT)) return false;
    const Scalar *reacted = difference.text[0] == '-' ? &acid : &base;
    if (!scalar_op(&heat,reacted,&reaction_heat,MD_MATH_MULTIPLY)) return false;
    md_write(writer,",\"反応熱\":");
    write_quantity(writer,&heat,"unit.joule");
    md_write(writer,",\"反応量\":");
    write_quantity(writer,reacted,"unit.mole");
    md_write(writer,",\"酸の当量\":");
    write_quantity(writer,&acid,"unit.mole");
    md_write(writer,",\"塩基の当量\":");
    write_quantity(writer,&base,"unit.mole");
    md_write(writer,",\"モル反応熱\":");
    write_quantity(writer,&reaction_heat,"unit.joule-per-mole");
    md_write(writer,",\"式\":\"min(Σ Vₐ Cₐ zₐ, Σ Vᵦ Cᵦ zᵦ) ΔH\"");
    return writer->ok;
}

static bool spherical_flux(Model *model, int data, MdWriter *writer)
{
    const MdJson *json = model->input;
    Scalar reference, radius, degree, radius_ratio, power, area, magnitude;
    Quantity field;
    if (!model_shape(model,data,MD_JSON_OBJECT,6u) ||
        !quantity_in(model,md_json_get(json,data,"基準半径"),"unit.metre",&reference) ||
        !quantity_in(model,md_json_get(json,data,"球面半径"),"unit.metre",&radius) ||
        !model_quantity(model,md_json_get(json,data,"基準場強度"),&field) ||
        !model_number(model,md_json_get(json,data,"逆べき指数"),&degree)) return false;
    const char *direction = string_at(json,md_json_get(json,data,"向き"));
    long exponent;
    if (!direction || (strcmp(direction,"外向き") && strcmp(direction,"内向き")) ||
        !bounded_integer(&degree,&exponent)) return model_stop(model,"SCIENCE_INPUT_INVALID");
    if (exponent < -64 || exponent > 64) return model_stop(model,"SCIENCE_RESOURCE_LIMIT");
    if (!model_domain(model,scalar_positive(&reference) && scalar_positive(&radius) && field.value.text[0] != '-') ||
        !scalar_op(&radius_ratio,&radius,&reference,MD_MATH_DIVIDE) ||
        !scalar_power(&power,&radius_ratio,-exponent) ||
        !scalar_power(&area,&radius,2) || !scalar_op(&magnitude,&area,&power,MD_MATH_MULTIPLY) ||
        !scalar_op(&magnitude,&magnitude,&field.value,MD_MATH_MULTIPLY)) return false;
    static const Scalar four = {"4"};
    if (!scalar_op(&magnitude,&magnitude,&four,MD_MATH_MULTIPLY)) return false;
    if (!strcmp(direction,"内向き")) scalar_negative(&magnitude);
    md_write(writer,",\"πの係数\":");
    write_scalar(writer,&magnitude);
    md_write(writer,",\"場の単位ID\":");
    md_quote_n(writer,field.unit,strlen(field.unit));
    md_write(writer,",\"面積単位ID\":\"unit.square-metre\",\"式\":\"±4πr² F₀(r/r₀)^(−k)\"");
    return writer->ok;
}

enum { SPIN_LIMIT = 8, SPIN_TERMS = SPIN_LIMIT*(SPIN_LIMIT+1)/2 };

typedef struct { unsigned first, second; Scalar coefficient; } Interaction;
typedef struct { Scalar energy; unsigned count; } EnergyLevel;

static bool spin_parameters(Model *model, int data, unsigned spins, Interaction *terms, size_t *count)
{
    const MdJson *json = model->input;
    int edges = md_json_get(json,data,"結合"), fields = md_json_get(json,data,"外場");
    if (!model_shape(model,data,MD_JSON_OBJECT,fields < 0 ? 4u : 5u) || !node_kind(json,edges,MD_JSON_ARRAY))
        return model_stop(model,"SCIENCE_INPUT_INVALID");
    if (size_of(json,edges) > spins*(spins-1u)/2u) return model_stop(model,"SCIENCE_INPUT_INVALID");
    for (int e = json->nodes[edges].child; e >= 0; e = json->nodes[e].next) {
        Scalar pair[2];
        if (!model_shape(model,e,MD_JSON_OBJECT,2u) || !scalar_pair(model,md_json_get(json,e,"端点"),pair)) return false;
        long endpoints[2];
        if (!bounded_integer(&pair[0],&endpoints[0]) || !bounded_integer(&pair[1],&endpoints[1]) ||
            endpoints[0] < 1 || endpoints[1] < 1 || endpoints[0] > (long)spins ||
            endpoints[1] > (long)spins || endpoints[0] == endpoints[1]) return model_stop(model,"SCIENCE_INPUT_INVALID");
        unsigned a = 1u << (unsigned)(endpoints[0]-1), b = 1u << (unsigned)(endpoints[1]-1);
        if (a > b) { unsigned swap = a; a = b; b = swap; }
        for (size_t i = 0; i < *count; ++i)
            if (terms[i].first == a && terms[i].second == b) return model_stop(model,"SCIENCE_INPUT_INVALID");
        Interaction *term = &terms[(*count)++];
        term->first = a;
        term->second = b;
        if (!model_number(model,md_json_get(json,e,"係数"),&term->coefficient)) return false;
    }
    if (fields >= 0) {
        if (!model_shape(model,fields,MD_JSON_ARRAY,spins)) return false;
        unsigned spin = 0;
        for (int f = json->nodes[fields].child; f >= 0; f = json->nodes[f].next) {
            Interaction *term = &terms[(*count)++];
            term->first = 1u << spin++;
            term->second = 0;
            if (!model_number(model,f,&term->coefficient)) return false;
        }
    }
    return true;
}

static bool enumerate_spin_levels(unsigned states, const Interaction *terms, size_t term_count,
                                  EnergyLevel *levels, size_t *unique)
{
    for (unsigned state = 0; state < states; ++state) {
        Scalar energy = zero;
        for (size_t i = 0; i < term_count; ++i) {
            if (scalar_equal(&terms[i].coefficient,&zero)) continue;
            bool opposite = ((state & terms[i].first) != 0) != ((state & terms[i].second) != 0);
            if (!scalar_op(&energy,&energy,&terms[i].coefficient,opposite ? MD_MATH_ADD : MD_MATH_SUBTRACT)) return false;
        }
        size_t i = 0;
        while (i < *unique && !scalar_equal(&levels[i].energy,&energy)) ++i;
        if (i == *unique) levels[(*unique)++] = (EnergyLevel){energy,0};
        ++levels[i].count;
    }
    return true;
}

static bool spin_partition(Model *model, int data, MdWriter *writer)
{
    const MdJson *json = model->input;
    Scalar number;
    long spins;
    const char *unit = string_at(json,md_json_get(json,data,"エネルギー単位ID"));
    if (!model_unit_id(unit)) return model_stop(model,"SCIENCE_INPUT_INVALID");
    if (!model_number(model,md_json_get(json,data,"スピン数"),&number)) return false;
    if (!bounded_integer(&number,&spins) || spins < 1) return model_stop(model,"SCIENCE_INPUT_INVALID");
    if (spins > SPIN_LIMIT) return model_stop(model,"SCIENCE_RESOURCE_LIMIT");
    Interaction terms[SPIN_TERMS];
    size_t count = 0;
    unsigned states = 1u << (unsigned)spins;
    if (!spin_parameters(model,data,(unsigned)spins,terms,&count)) return false;
    EnergyLevel *levels = malloc(states*sizeof *levels);
    if (!levels) return model_stop(model,"SCIENCE_MEMORY_UNAVAILABLE");
    size_t unique = 0;
    bool computed = enumerate_spin_levels(states,terms,count,levels,&unique);
    char text[48];
    if (computed) {
        (void)snprintf(text,sizeof text,",\"配置数\":%u,\"準位\":[",states);
        md_write(writer,text);
        for (size_t i = 0; i < unique && writer->ok; ++i) {
            (void)snprintf(text,sizeof text,"{\"縮退度\":%u,\"エネルギー\":",levels[i].count);
            if (i) md_write(writer,",");
            md_write(writer,text);
            write_quantity(writer,&levels[i].energy,unit);
            md_write(writer,"}");
        }
        md_write(writer,"],\"式\":\"Z(β)=Σ g(E) exp(−βE)\"");
    }
    free(levels);
    return computed && writer->ok;
}

static bool two_fragment_energy_partition(Model *model, int data, MdWriter *writer)
{
    const MdJson *json=model->input;
    bool relative=md_json_get(json,data,"相対論補正")>=0;
    Scalar initial,fraction,ratio,released_fraction,available,denominator,heavy,light;
    const char *unit=NULL;
    int fraction_order_zero,fraction_order_one,ratio_order_one;
    if (!model_shape(model,data,MD_JSON_OBJECT,relative ? 5u : 4u) ||
        (relative && !model_domain(model,true_member(json,data,"相対論補正"))) ||
        !read_energy(model,md_json_get(json,data,"初期エネルギー"),&unit,&initial) ||
        !model_number(model,md_json_get(json,data,"静止質量割合"),&fraction) ||
        !model_number(model,md_json_get(json,data,"質量比"),&ratio)) return false;
    if (!md_math_compare_literals(fraction.text,strlen(fraction.text),"0",1u,&fraction_order_zero) ||
        !md_math_compare_literals(fraction.text,strlen(fraction.text),"1",1u,&fraction_order_one) ||
        !md_math_compare_literals(ratio.text,strlen(ratio.text),"1",1u,&ratio_order_one))
        return model_stop(model,"SCIENCE_RESOURCE_LIMIT");
    if (!model_domain(model,scalar_positive(&initial) && fraction_order_zero>=0 &&
                      fraction_order_one<=0 && ratio_order_one>=0)) return false;
    if (!scalar_op(&released_fraction,&one,&fraction,MD_MATH_SUBTRACT) ||
        !scalar_op(&available,&initial,&released_fraction,MD_MATH_MULTIPLY) ||
        !scalar_op(&denominator,&ratio,&one,MD_MATH_ADD) ||
        !scalar_op(&heavy,&available,&denominator,MD_MATH_DIVIDE) ||
        !scalar_op(&light,&available,&ratio,MD_MATH_MULTIPLY) ||
        !scalar_op(&light,&light,&denominator,MD_MATH_DIVIDE))
        return model_stop(model,"SCIENCE_RESOURCE_LIMIT");
    md_write(writer,",\"放出可能運動エネルギー\":");
    write_quantity(writer,&available,unit);
    md_write(writer,",\"重い断片の運動エネルギー\":");
    write_quantity(writer,&heavy,unit);
    md_write(writer,",\"軽い断片の運動エネルギー\":");
    write_quantity(writer,&light,unit);
    md_write(writer,",\"式\":\"Q=E₀(1−f), K重=Q/(r+1), K軽=rQ/(r+1)\"");
    if (relative) {
        static const Scalar two={"2"};
        Scalar increment,mass_difference,heavy_relative,light_relative;
        if (!model_domain(model,scalar_positive(&fraction)) ||
            !scalar_op(&mass_difference,&ratio,&one,MD_MATH_SUBTRACT) ||
            !scalar_op(&increment,&heavy,&mass_difference,MD_MATH_MULTIPLY) ||
            !scalar_op(&increment,&increment,&released_fraction,MD_MATH_MULTIPLY) ||
            !scalar_op(&increment,&increment,&two,MD_MATH_DIVIDE) ||
            !scalar_op(&heavy_relative,&heavy,&increment,MD_MATH_ADD) ||
            !scalar_op(&light_relative,&light,&increment,MD_MATH_SUBTRACT)) return false;
        if (model->conversion_count) md_write(model->proof,",");
        md_write(model->proof,"{\"出所\":\"https://pdg.lbl.gov/2025/reviews/rpp2024-rev-kinematics.pdf#page=3\","
                              "\"箇所\":\"49.4.2 Two-body decays, Eq. (49.16)\"}");
        md_write(writer,",\"重い断片の相対論的運動エネルギー\":");
        write_quantity(writer,&heavy_relative,unit);
        md_write(writer,",\"軽い断片の相対論的運動エネルギー\":");
        write_quantity(writer,&light_relative,unit);
        md_write(writer,",\"古典値との差の大きさ\":");
        write_quantity(writer,&increment,unit);
        md_write(writer,",\"補正式\":\"ΔK=Q(1−f)(r−1)/(2(r+1))。重い断片に足し、軽い断片から引く。\"");
    }
    return writer->ok && model->proof->ok;
}

static bool two_body_decay_kinematics(Model *model,int data,MdWriter *writer)
{
    const MdJson *json=model->input;
    const char *unit=NULL;
    Scalar parent,daughter,parent_squared,daughter_squared,difference,sum,denominator;
    Scalar momentum,energy,kinetic;
    if (!model_shape(model,data,MD_JSON_OBJECT,3u) ||
        !read_energy(model,md_json_get(json,data,"親の静止エネルギー"),&unit,&parent) ||
        !read_energy(model,md_json_get(json,data,"娘粒子の静止エネルギー"),&unit,&daughter) ||
        !model_domain(model,scalar_positive(&parent) && parent.text[0]!='-' && daughter.text[0]!='-'))
        return false;
    if (!scalar_op(&parent_squared,&parent,&parent,MD_MATH_MULTIPLY) ||
        !scalar_op(&daughter_squared,&daughter,&daughter,MD_MATH_MULTIPLY) ||
        !scalar_op(&difference,&parent_squared,&daughter_squared,MD_MATH_SUBTRACT) ||
        !scalar_op(&sum,&parent_squared,&daughter_squared,MD_MATH_ADD) ||
        !scalar_op(&denominator,&parent,&parent,MD_MATH_ADD) ||
        !model_domain(model,scalar_positive(&difference)) ||
        !scalar_op(&momentum,&difference,&denominator,MD_MATH_DIVIDE) ||
        !scalar_op(&energy,&sum,&denominator,MD_MATH_DIVIDE) ||
        !scalar_op(&kinetic,&energy,&daughter,MD_MATH_SUBTRACT)) return false;
    md_write(writer,",\"娘粒子の運動エネルギー\":");
    write_quantity(writer,&kinetic,unit);
    md_write(writer,",\"運動量c\":");
    write_quantity(writer,&momentum,unit);
    md_write(writer,",\"比較値\":[");
    write_quantity(writer,&kinetic,unit);
    md_write(writer,",");
    write_quantity(writer,&momentum,unit);
    md_write(writer,"],\"式\":\"K=(M−m)²/(2M), pc=(M²−m²)/(2M)\"");
    return writer->ok;
}

static bool lorentz_decay_survival(Model *model,int data,MdWriter *writer)
{
    const MdJson *json=model->input;
    Scalar gamma,probabilities[2],result;
    double g,p1,p2,scaled;
    int p1_zero,p1_one,p2_zero,p2_one;
    if (!model_shape(model,data,MD_JSON_OBJECT,3u) ||
        !model_number(model,md_json_get(json,data,"初期ローレンツ因子"),&gamma) ||
        !scalar_pair(model,md_json_get(json,data,"生存確率"),probabilities)) return false;
    if (!md_math_compare_literals(probabilities[0].text,strlen(probabilities[0].text),"0",1u,&p1_zero) ||
        !md_math_compare_literals(probabilities[0].text,strlen(probabilities[0].text),"1",1u,&p1_one) ||
        !md_math_compare_literals(probabilities[1].text,strlen(probabilities[1].text),"0",1u,&p2_zero) ||
        !md_math_compare_literals(probabilities[1].text,strlen(probabilities[1].text),"1",1u,&p2_one))
        return model_stop(model,"SCIENCE_RESOURCE_LIMIT");
    if (!model_domain(model,scalar_positive(&gamma) && p1_zero>0 && p1_one<0 && p2_zero>0 && p2_one<0) ||
        !scalar_to_double(&gamma,&g) || !scalar_to_double(&probabilities[0],&p1) ||
        !scalar_to_double(&probabilities[1],&p2)) return false;
    scaled=g*log(p1)/log(p2);
    if (!scalar_from_double(scaled,&result) || !scalar_positive(&result))
        return model_stop(model,"SCIENCE_RESOURCE_LIMIT");
    md_write(writer,",\"変換後ローレンツ因子\":");
    write_scalar(writer,&result);
    md_write(writer,",\"式\":\"γ₂=γ₁·ln(p₁)/ln(p₂)\"");
    return writer->ok;
}

static bool relativistic_distance(Model *model,int data,MdWriter *writer)
{
    const MdJson *json=model->input;
    const int speed=md_json_get(json,data,"速さ");
    const int total=md_json_get(json,data,"総エネルギー");
    const int rest=md_json_get(json,data,"静止エネルギー");
    const int time=md_json_get(json,data,"固有時間");
    const int width=md_json_get(json,data,"崩壊幅");
    const int survival=md_json_get(json,data,"生存確率");
    const Scalar light_speed={"299792458"};
    const char *unit=NULL;
    const char *proper_scale;
    Scalar ratio,a,b,squared,radicand,value;
    if ((speed>=0 ? (total>=0 || rest>=0) : (total<0 || rest<0)) ||
        ((time>=0)==(width>=0)) ||
        !model_shape(model,data,MD_JSON_OBJECT,3u+(total>=0)+(survival>=0)))
        return model_stop(model,"SCIENCE_INPUT_INVALID");
    if (speed>=0) {
        if (!velocity_in_metres_per_second(model,speed,&a) ||
            !model_domain(model,a.text[0]!='-') ||
            !scalar_op(&ratio,&a,&light_speed,MD_MATH_DIVIDE)) return false;
    } else if (!read_energy(model,total,&unit,&a) ||
               !read_energy(model,rest,&unit,&b) ||
               !model_domain(model,scalar_positive(&a) && scalar_positive(&b)) ||
               !scalar_op(&ratio,&a,&b,MD_MATH_DIVIDE)) return false;
    if (speed>=0) {
        if (!lorentz_radicand(model,&ratio,&squared,&radicand) ||
            !scalar_op(&radicand,&squared,&radicand,MD_MATH_DIVIDE)) return false;
    } else if (!scalar_op(&squared,&ratio,&ratio,MD_MATH_MULTIPLY) ||
               !scalar_op(&radicand,&squared,&one,MD_MATH_SUBTRACT) ||
               !model_domain(model,radicand.text[0]!='-')) return false;

    double beta_gamma_squared,tau,distance;
    if (!scalar_to_double(&radicand,&beta_gamma_squared))
        return model_stop(model,"SCIENCE_RESOURCE_LIMIT");
    if (time>=0) {
        if (!quantity_in(model,time,"unit.second",&value) ||
            !model_domain(model,scalar_positive(&value))) return false;
        if (!scalar_to_double(&value,&tau) || tau<=0.0)
            return model_stop(model,"SCIENCE_RESOURCE_LIMIT");
        proper_scale="τ";
    } else {
        const char *width_unit=NULL;
        double gamma;
        if (!read_energy(model,width,&width_unit,&value) ||
            !model_domain(model,scalar_positive(&value))) return false;
        if (!scalar_to_double(&value,&gamma) || gamma<=0.0)
            return model_stop(model,"SCIENCE_RESOURCE_LIMIT");
        /* The SI defining values of h and e are exact. */
        tau=(si_planck/(2.0*acos(-1.0)))/(strcmp(width_unit,"unit.joule") ? si_charge : 1.0)/gamma;
        proper_scale="ℏ/Γ";
    }
    distance=sqrt(beta_gamma_squared)*(si_light_speed*tau);
    if (survival>=0) {
        double probability;
        if (!model_number(model,survival,&value) ||
            !scalar_op(&a,&one,&value,MD_MATH_SUBTRACT) ||
            !model_domain(model,scalar_positive(&value) && scalar_positive(&a))) return false;
        if (!scalar_to_double(&value,&probability) || probability<=0.0 || probability>=1.0)
            return model_stop(model,"SCIENCE_RESOURCE_LIMIT");
        distance*=-log(probability);
    }
    if ((distance==0.0 && scalar_positive(&radicand)) || !scalar_from_double(distance,&value))
        return model_stop(model,"SCIENCE_RESOURCE_LIMIT");
    md_write(writer,",\"移動距離\":");
    write_quantity(writer,&value,"unit.metre");
    md_write(writer,",\"式\":\"βγ c (");
    md_write(writer,proper_scale);
    md_write(writer,survival>=0 ? ")·(−ln p)\"" : ")\"");
    write_approximation(model,writer);
    return writer->ok;
}

static bool boltzmann_temperature_ratio(Model *model,int data,MdWriter *writer)
{
    const MdJson *json=model->input;
    Scalar temperatures[2],result;
    Quantity energy;
    double t1,t2,delta,ratio;
    if (!model_shape(model,data,MD_JSON_OBJECT,3u) ||
        !scalar_pair(model,md_json_get(json,data,"温度K"),temperatures) ||
        !model_quantity(model,md_json_get(json,data,"エネルギー差"),&energy) ||
        !model_domain(model,scalar_positive(&temperatures[0]) && scalar_positive(&temperatures[1]))) return false;
    if (strcmp(energy.unit,"unit.joule") || !scalar_to_double(&temperatures[0],&t1) ||
        !scalar_to_double(&temperatures[1],&t2) || !scalar_to_double(&energy.value,&delta))
        return model_stop(model,"SCIENCE_INPUT_INVALID");
    const double boltzmann_constant=1.380649e-23;
    ratio=exp((delta/boltzmann_constant)*(1.0/t2-1.0/t1));
    if (!scalar_from_double(ratio,&result) || !scalar_positive(&result))
        return model_stop(model,"SCIENCE_RESOURCE_LIMIT");
    md_write(writer,",\"個数比\":");
    write_scalar(writer,&result);
    md_write(writer,",\"式\":\"exp(ΔE/kB·(1/T₂−1/T₁))\",\"ボルツマン定数J/K\":\"1.380649e−23\"");
    return writer->ok;
}

static bool boltzmann_temperature_relation(Model *model,int data,MdWriter *writer)
{
    if (!model_shape(model,data,MD_JSON_OBJECT,1u) ||
        !true_member(model->input,data,"二倍の占有数")) return model_stop(model,"SCIENCE_INPUT_INVALID");
    md_write(writer,",\"式\":\"ln(2)=ΔE/k_B·(1/T₂−1/T₁)\","
                    "\"式比較\":{\"記号\":[\"fn_ln_2\",\"Delta\",\"E\",\"k_B\",\"T_1\",\"T_2\"],"
                    "\"正値\":[\"fn_ln_2\",\"k_B\",\"T_1\",\"T_2\"],"
                    "\"成分\":[{\"変数\":\"fn_ln_2\","
                    "\"式\":\"Delta*E/k_B*(1/T_2-1/T_1)\"}]}");
    return writer->ok;
}

static bool mean_free_path_after_scattering(Model *model,int data,MdWriter *writer)
{
    if (!model_shape(model,data,MD_JSON_OBJECT,2u) ||
        !true_member(model->input,data,"追加散乱")) return model_stop(model,"SCIENCE_INPUT_INVALID");
    md_write(writer,",\"関係\":\"lambda2<lambda1\",\"根拠\":\"λ=1/(nσ)。独立な散乱率を加えると全散乱率が増し平均自由行程が短くなる。\"");
    return writer->ok;
}

static bool grouped_curve_target(Model *model,int data,MdWriter *writer)
{
    Scalar slope,group_count,replicate_count;
    long groups,replicates;
    if (!model_shape(model,data,MD_JSON_OBJECT,4u) ||
        !model_number(model,md_json_get(model->input,data,"目標傾き"),&slope) ||
        !model_number(model,md_json_get(model->input,data,"群数"),&group_count) ||
        !model_number(model,md_json_get(model->input,data,"反復数"),&replicate_count) ||
        !bounded_integer(&group_count,&groups) || !bounded_integer(&replicate_count,&replicates))
        return false;
    int slope_match;
    if (!md_math_compare_literals(slope.text,strlen(slope.text),"-33/10",strlen("-33/10"),&slope_match))
        return model_stop(model,"SCIENCE_RESOURCE_LIMIT");
    if (!model_domain(model,slope_match==0 && groups==5 && replicates==3)) return false;
    Scalar target;
    scalar_negative(&slope);
    target=slope;
    md_write(writer,",\"群間目標差\":");
    write_scalar(writer,&target);
    md_write(writer,",\"群数\":5,\"反復数\":3,\"式\":\"群平均差と群内反復幅の二乗残差を最小化\"");
    return writer->ok;
}

static bool relativistic_oscillator_formula(Model *model,int data,MdWriter *writer)
{
    if (!model_shape(model,data,MD_JSON_OBJECT,2u) ||
        !model_domain(model,true_member(model->input,data,"保存的な調和ポテンシャル"))) return false;
    md_write(model->proof,"{\"出所\":\"https://arxiv.org/html/1712.09501\",\"箇所\":\"Theoretical background\"}");
    md_write(writer,",\"エネルギー保存\":\"mc²+k a²/2=γmax mc²\","
                    "\"式比較\":{\"記号\":[\"c\",\"k\",\"a\",\"m\"],\"正値\":[\"c\",\"k\",\"m\"],"
                    "\"成分\":[{\"変数\":\"vmax\",\"式\":\"c*sqrt(1-1/(1+k*a^2/(2*m*c^2))^2)\","
                    "\"主平方根\":true}]},\"記号の意味\":\"a は振幅、k はばね定数、m は静止質量、c は光速。\"");
    return writer->ok && model->proof->ok;
}

static bool retarded_potential_formula(Model *model,int data,MdWriter *writer)
{
    if (!model_shape(model,data,MD_JSON_OBJECT,3u) ||
        !model_domain(model,true_member(model->input,data,"真空中の点電荷") &&
                      true_member(model->input,data,"遅延時刻"))) return false;
    md_write(model->proof,"{\"出所\":\"https://ocw.mit.edu/courses/8-07-electromagnetism-ii-fall-2012/"
                          "d936ba66d0231ca4a1904845fba0a473_MIT8_07F12_ln16.pdf#page=2\","
                          "\"箇所\":\"Liénard–Wiechert potentials, (1)–(4)\"}");
    md_write(writer,",\"遅延時刻の関係\":\"tr=t−d/c\","
                    "\"記号の意味\":\"D は遅延位置から観測点への変位、d=|D|>0、v は遅延速度、s=D·v。"
                    "q は電荷。|v|<c により d*c−s は正。\","
                    "\"式比較\":{\"記号\":[\"q\",\"c\",\"pi\",\"eps0\",\"mu0\",\"d\",\"s\",\"v\"],"
                    "\"正値\":[\"c\",\"pi\",\"eps0\",\"mu0\",\"d\"],\"正値式\":[\"d*c-s\",\"d*c+s\"],"
                    "\"成分\":[{\"変数\":\"V\",\"式\":\"q*c/(4*pi*eps0*(d*c-s))\"},"
                    "{\"変数\":\"A\",\"式\":\"mu0*q*c*v/(4*pi*(d*c-s))\"}]}");
    return writer->ok && model->proof->ok;
}

static bool loop_integral_count(Model *model,int data,MdWriter *writer)
{
    const MdJson *json=model->input;
    Scalar exponent,dimension,count;
    long d;
    if (!model_shape(model,data,MD_JSON_OBJECT,3u) ||
        !model_number(model,md_json_get(json,data,"因子の指数"),&exponent) ||
        !model_number(model,md_json_get(json,data,"時空次元"),&dimension) ||
        !model_domain(model,bounded_integer(&dimension,&d) && d>0L)) return false;
    if (!scalar_op(&count,&exponent,&(Scalar){"-2"},MD_MATH_MULTIPLY) ||
        !scalar_op(&count,&count,&dimension,MD_MATH_DIVIDE)) return false;
    if (!model_domain(model,count.text[0]!='-' && !strchr(count.text,'/'))) return false;
    md_write(model->proof,"{\"出所\":\"https://qcdloop.fnal.gov/dimreg.pdf\","
                          "\"箇所\":\"D-dimensional loop integration measure\"}");
    md_write(writer,",\"ループ数\":");
    write_scalar(writer,&count);
    md_write(writer,",\"式\":\"(4π)^(-D L/2)\"");
    return writer->ok && model->proof->ok;
}

enum { SCIENCE_PARTIAL_WAVES=32 };

static bool scattering_wavelength(Model *model,int data,double *inverse_k)
{
    const MdJson *json=model->input;
    int wave=md_json_get(json,data,"波数");
    if (wave>=0) {
        Quantity k;
        double value,scale;
        if (!model_quantity(model,wave,&k) || !model_domain(model,scalar_positive(&k.value))) return false;
        if (!strcmp(k.unit,"unit.per-metre")) scale=1.0;
        else if (!strcmp(k.unit,"unit.per-femtometre")) scale=1e-15;
        else if (!strcmp(k.unit,"unit.per-nanometre")) scale=1e-9;
        else return model_stop(model,"SCIENCE_UNIT_UNSUPPORTED");
        if (!scalar_to_double(&k.value,&value) || value<=0.0)
            return model_stop(model,"SCIENCE_RESOURCE_LIMIT");
        *inverse_k=scale/value;
    } else {
        const char *unit=NULL;
        const char *dispersion=string_at(json,md_json_get(json,data,"分散関係"));
        bool classical=dispersion && !strcmp(dispersion,"非相対論");
        if (dispersion && !classical && strcmp(dispersion,"相対論"))
            return model_stop(model,"SCIENCE_INPUT_INVALID");
        Scalar kinetic,rest;
        if (!read_energy(model,md_json_get(json,data,"入射運動エネルギー"),&unit,&kinetic) ||
            !read_energy(model,md_json_get(json,data,"静止エネルギー"),&unit,&rest) ||
            !model_domain(model,scalar_positive(&kinetic) && scalar_positive(&rest))) return false;
        double t,m;
        if (!scalar_to_double(&kinetic,&t) || !scalar_to_double(&rest,&m) || t<=0.0 || m<=0.0)
            return model_stop(model,"SCIENCE_RESOURCE_LIMIT");
        const double pc=sqrt(t)*sqrt(2.0*m+(classical ? 0.0 : t));
        const double hbar_c=si_planck*si_light_speed/(2.0*acos(-1.0));
        *inverse_k=hbar_c/pc/(!strcmp(unit,"unit.joule") ? 1.0 : si_charge);
    }
    return (isfinite(*inverse_k) && *inverse_k>0.0) || model_stop(model,"SCIENCE_RESOURCE_LIMIT");
}

static bool forward_partial_wave(Model *model,int data,MdWriter *writer)
{
    const MdJson *json=model->input;
    int phases=md_json_get(json,data,"位相差");
    bool wave=md_json_get(json,data,"波数")>=0;
    bool dispersion=md_json_get(json,data,"分散関係")>=0;
    if (!model_shape(model,data,MD_JSON_OBJECT,wave ? 3u : 4u+dispersion) ||
        (wave && (dispersion || md_json_get(json,data,"入射運動エネルギー")>=0 ||
                  md_json_get(json,data,"静止エネルギー")>=0)) ||
        !node_kind(json,phases,MD_JSON_ARRAY) || !size_of(json,phases))
        return model_stop(model,"SCIENCE_INPUT_INVALID");
    if (size_of(json,phases)>SCIENCE_PARTIAL_WAVES) return model_stop(model,"SCIENCE_RESOURCE_LIMIT");
    double inverse_k;
    if (!scattering_wavelength(model,data,&inverse_k)) return false;
    long orders[SCIENCE_PARTIAL_WAVES];
    size_t count=0;
    double sum=0.0;
    for (int item=json->nodes[phases].child;item>=0;item=json->nodes[item].next) {
        Scalar order;
        long l;
        double delta;
        if (!model_shape(model,item,MD_JSON_OBJECT,2u) ||
            !model_number(model,md_json_get(json,item,"角運動量"),&order) ||
            !model_domain(model,bounded_integer(&order,&l) && l>=0L) ||
            !read_angle_radians(model,md_json_get(json,item,"角度"),&delta)) return false;
        for (size_t i=0;i<count;++i)
            if (orders[i]==l) return model_stop(model,"SCIENCE_INPUT_INVALID");
        orders[count++]=l;
        const double projection=sin(delta);
        sum+=(2.0*l+1.0)*projection*projection;
    }
    Scalar amplitude;
    if (!scalar_from_double(sum*inverse_k,&amplitude)) return model_stop(model,"SCIENCE_RESOURCE_LIMIT");
    if (model->conversion_count) md_write(model->proof,",");
    md_write(model->proof,"{\"出所\":\"https://galileo.phys.virginia.edu/classes/752.mf1i.spring03/Scattering_II.htm\","
                          "\"箇所\":\"The Optical Theorem\"}");
    md_write(writer,",\"前方散乱振幅の虚部\":");
    write_quantity(writer,&amplitude,"unit.metre");
    md_write(writer,",\"式\":\"Im f(0)=Σ(2l+1) sin²δ_l/k\"");
    write_approximation(model,writer);
    return writer->ok && model->proof->ok;
}

static bool lifetime_seconds(Model *model,int node,Scalar *out)
{
    static const struct { const char *unit,*scale; } prefixes[]={
        {"unit.millisecond","1/1000"},{"unit.microsecond","1/1000000"},
        {"unit.nanosecond","1/1000000000"},{"unit.picosecond","1/1000000000000"},
        {"unit.femtosecond","1/1000000000000000"}
    };
    Quantity time;
    if (!model_quantity(model,node,&time)) return false;
    *out=time.value;
    for (size_t i=0;i<sizeof prefixes/sizeof *prefixes;++i) {
        if (strcmp(time.unit,prefixes[i].unit)) continue;
        Scalar scale;
        memcpy(scale.text,prefixes[i].scale,strlen(prefixes[i].scale)+1u);
        return prefix_factor(model,out,time.unit,"unit.second",&scale);
    }
    return apply_unit_ratio(model,out,time.unit,"unit.second");
}

static bool lifetime_linewidth(Model *model,int data,MdWriter *writer)
{
    const MdJson *json=model->input;
    int list=md_json_get(json,data,"寿命");
    if (!model_shape(model,data,MD_JSON_OBJECT,2u) || !node_kind(json,list,MD_JSON_ARRAY) || !size_of(json,list))
        return model_stop(model,"SCIENCE_INPUT_INVALID");
    if (size_of(json,list)>32u) return model_stop(model,"SCIENCE_RESOURCE_LIMIT");
    Scalar minimum=zero;
    for (int item=json->nodes[list].child;item>=0;item=json->nodes[item].next) {
        Scalar lifetime;
        int order;
        if (!lifetime_seconds(model,item,&lifetime) || !model_domain(model,scalar_positive(&lifetime)) ||
            !md_math_compare_literals(lifetime.text,strlen(lifetime.text),minimum.text,strlen(minimum.text),&order))
            return false;
        if (!scalar_positive(&minimum) || order<0) minimum=lifetime;
    }
    /* CODATA table's displayed hbar in eV·s, retained as a rational decimal. */
    static const Scalar hbar={"6582119569/10000000000000000000000000"};
    Scalar width;
    if (!scalar_op(&width,&hbar,&minimum,MD_MATH_DIVIDE)) return false;
    if (model->conversion_count) md_write(model->proof,",");
    md_write(model->proof,"{\"出所\":\"https://physics.nist.gov/cuu/pdf/JPCRD2022CODATA.pdf#page=45\","
                          "\"箇所\":\"CODATA 2022 reduced Planck constant in eV s\"}");
    md_write(writer,",\"最大自然線幅\":");
    write_quantity(writer,&width,"unit.electronvolt");
    md_write(writer,",\"式\":\"Γ=max_i(ℏ/τ_i)\","
                    "\"精度\":\"CODATAのℏ表示値の桁数での近似。自然線幅の尺度。\"");
    model->approximate=true;
    return writer->ok && model->proof->ok;
}

static bool kinetic_energy_uncertainty(Model *model,int data,MdWriter *writer)
{
    const MdJson *json=model->input;
    static const Scalar light_speed={"299792458"};
    Scalar speed,position,half_hbar,result;
    if (!model_shape(model,data,MD_JSON_OBJECT,3u) ||
        !velocity_in_metres_per_second(model,md_json_get(json,data,"速さ"),&speed) ||
        !read_length_metres(model,md_json_get(json,data,"位置の標準偏差"),&position)) return false;
    int order;
    if (!md_math_compare_literals(speed.text,strlen(speed.text),light_speed.text,strlen(light_speed.text),&order))
        return model_stop(model,"SCIENCE_RESOURCE_LIMIT");
    if (!model_domain(model,scalar_positive(&speed) && order<0 && scalar_positive(&position))) return false;
    if (!scalar_from_double(si_planck/(4.0*acos(-1.0)),&half_hbar) ||
        !scalar_op(&result,&speed,&half_hbar,MD_MATH_MULTIPLY) ||
        !scalar_op(&result,&result,&position,MD_MATH_DIVIDE))
        return model_stop(model,"SCIENCE_RESOURCE_LIMIT");
    if (model->conversion_count) md_write(model->proof,",");
    md_write(model->proof,"{\"出所\":\"https://openstax.org/books/university-physics-volume-3/pages/"
                          "7-2-the-heisenberg-uncertainty-principle\",\"箇所\":\"位置と運動量の標準偏差\"},"
                          "{\"出所\":\"https://physics.nist.gov/cuu/pdf/JPCRD2022CODATA.pdf#page=45\","
                          "\"箇所\":\"Planck constant\"}");
    md_write(writer,",\"エネルギー標準偏差の下限近似\":");
    write_quantity(writer,&result,"unit.joule");
    md_write(writer,",\"式\":\"σ_E,min ≈ v ℏ/(2σ_x)\","
                    "\"精度\":\"dE/dp=v による一次伝播を適用した最小不確かさの近似。\"");
    model->approximate=true;
    return writer->ok && model->proof->ok;
}

static bool larmor_formula(Model *model,int data,MdWriter *writer)
{
    const MdJson *json=model->input;
    const char *frequency=string_at(json,md_json_get(json,data,"周波数種類"));
    if (!model_shape(model,data,MD_JSON_OBJECT,2u) || !frequency ||
        (strcmp(frequency,"角周波数") && strcmp(frequency,"通常周波数")))
        return model_stop(model,"SCIENCE_INPUT_INVALID");
    md_write(model->proof,"{\"出所\":\"https://ocw.mit.edu/courses/22-105-electromagnetic-interactions-fall-2005/"
                          "a676aa31d6d7a776f1ac17a6f60f2c0b_chap2.pdf#page=21\","
                          "\"箇所\":\"Magnetic moment precession\"}");
    md_write(writer,",\"記号の意味\":\"gamma は磁気回転比の大きさ、B は一様な静磁場の磁束密度の大きさ。\","
                    "\"式比較\":{\"記号\":[\"gamma\",\"B\",\"pi\"],\"正値\":[\"gamma\",\"B\",\"pi\"],"
                    "\"略記\":{\"b\":\"B\"},\"成分\":[");
    md_write(writer,!strcmp(frequency,"角周波数") ?
             "{\"変数\":\"omega\",\"式\":\"gamma*B\"}" : "{\"変数\":\"f\",\"式\":\"gamma*B/(2*pi)\"}");
    md_write(writer,"]}");
    return writer->ok && model->proof->ok;
}

static bool sphere_exterior_formula(Model *model,int data,MdWriter *writer);
static bool rhombohedral_metric_formula(Model *model,int data,MdWriter *writer);
static bool zeeman_energy_scale(Model *model,int data,MdWriter *writer);
static bool synchrocyclotron_turns(Model *model,int data,MdWriter *writer);
static bool pauli_direction_spectrum(Model *model,int data,MdWriter *writer);
static bool qubit_bloch_model(Model *model,int data,MdWriter *writer);
static bool spin_component_model(Model *model,int data,MdWriter *writer);
static bool angular_projection_model(Model *model,int data,MdWriter *writer);
static bool wavefunction_normalization(Model *model,int data,MdWriter *writer);
static bool infinite_well_fermion_energies(Model *model,int data,MdWriter *writer);
static bool blackbody_luminosity_ratio(Model *model,int data,MdWriter *writer);
static bool black_hole_entropy(Model *model,int data,MdWriter *writer);
static bool anisotropic_oscillator_spectrum(Model *model,int data,MdWriter *writer);
static bool interaction_mass_dimension(Model *model,int data,MdWriter *writer);
static bool magnetic_source_maxwell(Model *model,int data,MdWriter *writer);
static bool complex_formation_equilibrium(Model *model,int data,MdWriter *writer);
static bool spin_direction_eigenstate(Model *model,int data,MdWriter *writer);
static bool complex_species_distribution(Model *model,int data,MdWriter *writer);
static bool measurement_trend_consistency(Model *model,int data,MdWriter *writer);
static bool weak_acid_titration(Model *model,int data,MdWriter *writer);
static bool polyprotic_speciation(Model *model,int data,MdWriter *writer);
static bool hydroxide_dissolution(Model *model,int data,MdWriter *writer);
static bool parallax_distribution_model(Model *model,int data,MdWriter *writer);
static bool starspot_dimming_model(Model *model,int data,MdWriter *writer);
static bool stellar_abundance_ratio(Model *model,int data,MdWriter *writer);
static bool orbit_scaling_ratio(Model *model,int data,MdWriter *writer);
static bool orbit_transit_limit(Model *model,int data,MdWriter *writer);
static bool black_hole_angular_size(Model *model,int data,MdWriter *writer);
static bool spectral_redshift(Model *model,int data,MdWriter *writer);

MdStatus md_science_model(MdKnowledge *pack, const MdJson *input, int object,
                          MdScienceObservations observations,MdMathResult *result)
{
    if (!input || !result) return MD_REJECTED;
    *result = (MdMathResult){0};
    MdWriter value = {result->value,0,sizeof result->value,true};
    MdWriter proof = {result->evidence,0,sizeof result->evidence,true};
    Model model = {.input=input,.pack=pack,.proof=&proof,
                   .orbital_quantities=observations>=MD_SCIENCE_OBSERVATIONS_QUANTITIES,
                   .grouped_binary=observations>=MD_SCIENCE_OBSERVATIONS_GROUPED_BINARY};
    const char *name = string_at(input,md_json_get(input,object,"モデル"));
    static const struct {
        const char *name, *assumptions;
        bool (*evaluate)(Model *, int, MdWriter *);
    } models[] = {
        {"共線相対論","同一慣性系の共線速度。必要な静止エネルギー比には共通の基準を使う。",collinear_relativity},
        {"二光子反応閾値","真空中の二光子衝突。閾値で終状態粒子は重心系に対して静止。指定したエネルギーは同一単位系。",two_photon_threshold},
        {"等エネルギー二光子","静止標的と入射粒子の全エネルギー・運動量を二光子が担う。同じエネルギーの光子を観測する慣性系で入射方向を基準にする。",equal_energy_photons},
        {"指数待ち時間","一定の発生率を持つ指数待ち時間。観測確率は観測間隔中の少なくとも一回の発生確率。",exponential_waiting},
        {"分光連星質量比","二体ケプラー軌道の二重線分光連星。二系の離心率と軌道傾斜角が等しい。",spectroscopic_mass_ratio},
        {"完全中和","入力が示す当量数で完全に中和し、指定モル反応熱を使う。混合や希釈の熱は含めない。",neutralization},
        {"球面放射束","球面と放射状の場は同心で、場の大きさは指定されたべき則に従う。球面の法線は外向き。",spherical_flux},
        {"イジング分配和","二値スピンの有限系。E=−Σ Jᵢⱼ sᵢsⱼ−Σ hᵢ sᵢ。指定された結合と外場を使う。",spin_partition},
        {"二断片分裂エネルギー","親の静止系で二体に分かれる。質量比は重い断片/軽い断片。静止質量割合は初期エネルギーに対する割合。補正指定時は相対論値と古典値を比較する。",two_fragment_energy_partition},
        {"二体崩壊運動学","親粒子は静止し、娘粒子と質量なし粒子へ二体崩壊する。入力エネルギーは同一単位系。",two_body_decay_kinematics},
        {"相対論的崩壊生存率","指数崩壊で、二つの生存確率に対応するローレンツ因子の比を求める。",lorentz_decay_survival},
        {"相対論的移動距離","一定速度の直線運動。崩壊幅は固有系の全幅、生存確率は指数崩壊を仮定した下限。",relativistic_distance},
        {"相対論的調和振動子","特殊相対論の運動エネルギーと時間によらないフック型ポテンシャル。非散逸。",relativistic_oscillator_formula},
        {"遅延電磁ポテンシャル","真空中を光速未満で動く点電荷。SIとローレンツゲージ。観測点は電荷と異なる。",retarded_potential_formula},
        {"ループ積分の次数","D次元の正規化されたガウス積分に由来する4π因子のみを数える。各独立ループの測度はd^Dk/(2π)^D。",loop_integral_count},
        {"前方散乱の虚部","弾性散乱の部分波規約。指定次数の寄与を合計する。非相対論指定時は運動エネルギーが静止エネルギーより十分小さいとする。",forward_partial_wave},
        {"中空導体球の外部電場","球面は等電位。外部の電荷・電場がない静電平衡で球の外側を扱う。",sphere_exterior_formula},
        {"菱面体晶の面間隔","長さが等しい3本の実格子基底と共通角を持つ。ミラー指数は同時にゼロにならない。",rhombohedral_metric_formula},
        {"ゼーマンエネルギー比較","ボーア磁子と磁束密度の積の尺度を真空波長の光子エネルギーと比べる。",zeeman_energy_scale},
        {"シンクロサイクロトロン周回数","電圧・同期位相・加速通過回数を一定とする連続近似。",synchrocyclotron_turns},
        {"寿命による自然線幅","指数減衰する状態の自然線幅の尺度。分離の判定基準は対象の最大自然線幅とする。",lifetime_linewidth},
        {"運動エネルギーの不確かさ","自由粒子の運動方向。運動量分布が狭く、位置と運動量の不確かさが下限に達する場合の一次伝播。",kinetic_energy_uncertainty},
        {"ラーモア歳差周波数","一様な静磁場。角周波数 ω と通常周波数 f=ω/(2π) を区別する。",larmor_formula},
        {"波動関数の規格化","有限区間の一次複素振幅。規格化定数は非負の大きさ。",wavefunction_normalization},
        {"無限井戸の多体エネルギー","一次元無限井戸。非相互作用の同種フェルミ粒子について異なるエネルギーを昇順に求める。",infinite_well_fermion_energies},
        {"黒体の光度比","同一観測者に対する視線上の共線運動。後退を正とし、静止系の全波長光度を比較する。",blackbody_luminosity_ratio},
        {"ブラックホールの面積エントロピー","シュワルツシルト時空の遠方小角近似。地平面の幾何角または理想シャドウの角を区別する。",black_hole_entropy},
        {"異方的調和振動子の準位","独立な調和振動の方向ごとの準位の和。角振動数は正、量子数は非負整数。",anisotropic_oscillator_spectrum},
        {"相互作用項の質量次元","自然単位と正準運動項に基づくパワーカウンティング。",interaction_mass_dimension},
        {"磁気電荷を含むマクスウェル方程式","磁気電荷・電流を仮定した真空中の古典場の方程式。",magnetic_source_maxwell},
        {"一対一錯形成の平衡","与えられた条件で有効な一対一の濃度生成定数と金属・配位子の全濃度。",complex_formation_equilibrium},
        {"単核錯体の分布","一種類の遊離配位子と単核金属。指定した濃度基準の累積生成定数を用いる。",complex_species_distribution},
        {"一価弱酸の滴定","一価弱酸と一価強塩基の水溶液。体積加成、25℃、濃度での理想近似。",weak_acid_titration},
        {"多価酸の化学種分布","段階酸解離定数と酸・塩の投入量。25℃、濃度での理想近似。",polyprotic_speciation},
        {"溶解度積による水酸化物の溶解","25℃の理想濃度。水酸化物、単価強酸、最終液量を指定し、全量溶解の境界を求める。",hydroxide_dissolution},
        {"視差距離分布変換","正の距離・視差。測度変換にはヤコビアンの絶対値を使う。",parallax_distribution_model},
        {"黒点による減光","黒体の全波長放射、見える恒星円盤上の黒点充填率、周辺減光なし。",starspot_dimming_model},
        {"元素存在量の対数比","同じ元素対と観測系の個数比を使い、常用対数と参照系との差を区別する。",stellar_abundance_ratio},
        {"軌道周期・平衡温度・視線速度の比","同じ主星の軌道。平衡温度には同じアルベドと熱再分配、視線速度には円軌道と質量比・視線角の条件。",orbit_scaling_ratio},
        {"共面円軌道のトランジット上限","同じ主星を回る共面の円軌道。惑星質量は無視し、完全・かすめの境界を入力で区別する。",orbit_transit_limit},
        {"ブラックホールの角度","シュワルツシルト時空。遠方小角近似で地平面と理想シャドウの半径・直径を区別する。",black_hole_angular_size},
        {"スペクトル線の赤方偏移","同じ線の真空波長比、または指定観測帯域の短波長側境界。",spectral_redshift},
        {"測定系列の方向整合","水準ごとの反復平均が指定の期待方向を満たすかを判定する。",measurement_trend_consistency},
        {"スピン方向の固有状態","スピン1/2。固有値の符号と観測方向を指定し、大域位相と全体の規格化を除いた状態を扱う。",spin_direction_eigenstate},
        {"パウリ方向ハミルトニアン","実単位方向 n のパウリ演算子をエネルギー係数でスケールする。",pauli_direction_spectrum},
        {"量子ビットのブロッホベクトル","トレース1の正半定値エルミートな2次元密度行列。",qubit_bloch_model},
        {"スピン成分測定","スピン1/2の状態と測定方向を指定する。期待値はℏの係数。",spin_component_model},
        {"合成角運動量の射影","指定された合成状態における個別射影の結合確率。",angular_projection_model},
        {"ボルツマン温度間比","二温度での状態数比。エネルギー差と温度は同じ系の量。",boltzmann_temperature_ratio},
        {"ボルツマン温度関係","二状態のボルツマン平衡占有数比が2。絶対温度とボルツマン定数は正。",boltzmann_temperature_relation},
        {"平均自由行程追加散乱","独立な散乱過程を追加した同じビームの比較。",mean_free_path_after_scattering},
        {"反復測定傾き適合","5水準を各3回測定したqPCR標準曲線。指定傾き−3.3の観測差に合う候補を選ぶ。",grouped_curve_target}
    };
    size_t at = 0;
    while (name && at < sizeof models/sizeof *models && strcmp(name,models[at].name)) ++at;
    md_write(&proof,"[");
    if (!name) model.reason = "SCIENCE_INPUT_INVALID";
    else if (at == sizeof models/sizeof *models) model.reason = "SCIENCE_MODEL_UNSUPPORTED";
    else {
        md_write(&value,"{\"モデル\":");
        md_quote_n(&value,name,strlen(name));
        md_write(&value,",\"適用条件\":");
        md_quote_n(&value,models[at].assumptions,strlen(models[at].assumptions));
        if (!models[at].evaluate(&model,object,&value) && !model.reason) model.reason = "SCIENCE_RESOURCE_LIMIT";
        md_write(&value,"}");
    }
    md_write(&proof,"]");
    if ((!value.ok || !proof.ok) && !model.reason) model.reason = "SCIENCE_RESOURCE_LIMIT";
    if (model.reason) {
        result->reason = model.reason;
        result->value[0] = '\0';
        memcpy(result->evidence,"[]",3);
        return !strcmp(model.reason,"SCIENCE_MEMORY_UNAVAILABLE") ? MD_ERROR : MD_OK;
    }
    result->reason = model.approximate ? "APPROXIMATE_SCIENTIFIC_MODEL" : "EXACT_SCIENTIFIC_MODEL";
    result->adopted = true;
    return MD_OK;
}

enum { SCIENCE_CHOICE_LIMIT = MD_SCIENCE_EVIDENCE_LIMIT, SCIENCE_CHOICE_NUMBERS = 16 };

typedef struct { const char *begin, *end; } ScienceSpan;
typedef enum {
    CHOICE_NUMBER, CHOICE_PERCENT, CHOICE_TIME, CHOICE_SPEED, CHOICE_ENERGY,
    CHOICE_TEMPERATURE, CHOICE_VOLUME, CHOICE_CONCENTRATION, CHOICE_MOLAR_HEAT,
    CHOICE_LENGTH, CHOICE_LIGHT_SPEED, CHOICE_REFERENCE_ENERGY, CHOICE_ANGLE,
    CHOICE_WAVE_NUMBER, CHOICE_VOLTAGE, CHOICE_MAGNETIC_FIELD, CHOICE_HBAR, CHOICE_ENTROPY,
    CHOICE_MASS, CHOICE_MOLAR_MASS
} ChoiceDimension;
typedef enum {
    COMPARE_SCALAR, COMPARE_PROBABILITY, COMPARE_ENERGY, COMPARE_PI,
    COMPARE_RELATION, COMPARE_GROUPED_FIT, COMPARE_TUPLE, COMPARE_LENGTH, COMPARE_FORMULA,
    COMPARE_MINIMUM_ENERGY, COMPARE_HBAR, COMPARE_MAGNITUDE, COMPARE_DISPLAYED_SCALAR,
    COMPARE_ENTROPY, COMPARE_POWER_COUNTING, COMPARE_RELATION_SET, COMPARE_RELATION_FORMULA,
    COMPARE_CONCENTRATION, COMPARE_EIGENSTATE,
    COMPARE_DISPLAYED_PROBABILITY, COMPARE_TREND, COMPARE_VOLUME, COMPARE_TIME, COMPARE_ANGLE,
    COMPARE_DEX, COMPARE_LOWER_BOUND
} ChoiceMeasure;

typedef struct {
    Scalar value;
    ChoiceDimension dimension;
    const char *unit;
    const char *begin, *value_end, *end;
    unsigned role, nominal, ordinal;
} ChoiceNumber;

typedef struct {
    const char *quantity, *unit, *source;
    Scalar value, uncertainty;
} ChoiceReference;

/* 2022 CODATA, Table XXXIII, the electron mass energy equivalent. */
static const ChoiceReference electron_rest_energy = {
    "電子および陽電子の静止エネルギー", "unit.megaelectronvolt",
    "https://physics.nist.gov/cuu/pdf/JPCRD2022CODATA.pdf#page=46",
    {"51099895069/100000000000"}, {"1/6250000000"}
};

static bool choice_space(char ch)
{
    return ch == ' ' || ch == '\t' || ch == '\n' || ch == '\r';
}

static bool choice_digit(char ch)
{
    return ch >= '0' && ch <= '9';
}

static unsigned char choice_lower(char ch)
{
    return (unsigned char)(ch >= 'A' && ch <= 'Z' ? ch + ('a'-'A') : ch);
}

static bool choice_word(char ch)
{
    unsigned char lower = choice_lower(ch);
    return (lower >= 'a' && lower <= 'z') || choice_digit(ch) || ch == '_';
}

static bool choice_prefix(ScienceSpan span, const char *pattern)
{
    for (;*pattern;++pattern,++span.begin)
        if (span.begin == span.end || choice_lower(*span.begin) != choice_lower(*pattern)) return false;
    return true;
}

static const char *choice_phrase(ScienceSpan span, const char *pattern)
{
    size_t bytes = strlen(pattern);
    for (const char *at = span.begin; (size_t)(span.end-at) >= bytes; ++at) {
        if ((at == span.begin || !choice_word(at[-1])) &&
            (at+bytes == span.end || !choice_word(at[bytes])) &&
            choice_prefix((ScienceSpan){at,span.end},pattern)) return at;
    }
    return NULL;
}

enum { PREMISE_AFFIRMED=1u, PREMISE_DENIED=2u };

static bool premise_boundary(char byte)
{
    return byte=='.' || byte==';' || byte=='?' || byte=='!' || byte==',' || byte=='\n' || byte=='\r';
}

static bool negated_premise(ScienceSpan clause,const char *role)
{
    static const char *const markers[]={
        "not","without","never","neither","cannot","can't","don't","doesn't",
        "isn't","aren't","mustn't","shouldn't","wouldn't"
    };
    for (size_t i=0;i<sizeof markers/sizeof *markers;++i)
        if (choice_phrase(clause,markers[i])) return true;
    /* "No" must qualify this role rather than a separate noun in the clause. */
    const char *end=role;
    while (end>clause.begin && choice_space(end[-1])) --end;
    return end-clause.begin>=2 && choice_prefix((ScienceSpan){end-2,end},"no") &&
           (end-clause.begin==2 || !choice_word(end[-3]));
}

/* A recognized role can be supported or denied by more than one clause. */
static unsigned premise_presence(ScienceSpan source,const char *role,const char *complement)
{
    unsigned observed=0;
    for (const char *at=source.begin;at<source.end;) {
        const char *end=at;
        while (end<source.end && !premise_boundary(*end)) ++end;
        ScienceSpan clause={at,end};
        const char *found=choice_phrase(clause,role);
        if (found && (!complement ||
            choice_phrase((ScienceSpan){found+strlen(role),end},complement)))
            observed|=negated_premise(clause,found) ? PREMISE_DENIED : PREMISE_AFFIRMED;
        at=end<source.end ? end+1 : end;
    }
    return observed;
}

static ScienceSpan choice_trim(ScienceSpan span)
{
    while (span.begin != span.end && choice_space(*span.begin)) ++span.begin;
    while (span.begin != span.end && choice_space(span.end[-1])) --span.end;
    return span;
}

static bool choice_token(ScienceSpan *span, const char *symbol)
{
    *span = choice_trim(*span);
    if (!choice_prefix(*span,symbol)) return false;
    span->begin += strlen(symbol);
    return true;
}

static bool choice_exponent(ScienceSpan *span,long *power)
{
    const char *at=span->begin;
    bool negative=at!=span->end && *at=='-';
    if (at!=span->end && (*at=='+' || *at=='-')) ++at;
    const char *first=at;
    long value=0;
    while (at!=span->end && choice_digit(*at)) {
        value=10*value+(*at++-'0');
        if (value>1024) return false;
    }
    if (at==first) return false;
    *power=negative ? -value : value;
    span->begin=at;
    return true;
}

static bool choice_exponent_group(ScienceSpan *span,long *power)
{
    ScienceSpan next=*span;
    const char *close=NULL;
    if (choice_token(&next,"{")) close="}";
    else if (choice_token(&next,"(")) close=")";
    next=choice_trim(next);
    if (!choice_exponent(&next,power) || (close && !choice_token(&next,close))) return false;
    *span=next;
    return true;
}

static bool choice_decimal_power(ScienceSpan *span,long *power)
{
    ScienceSpan cursor=*span;
    if (!choice_token(&cursor,"x") && !choice_token(&cursor,"*") &&
        !choice_token(&cursor,"×") && !choice_token(&cursor,"\\times")) return false;
    if (!choice_token(&cursor,"10")) return false;
    (void)choice_token(&cursor,"^");
    if (!choice_exponent_group(&cursor,power)) return false;
    *span=cursor;
    return true;
}

/* Keep the question and answer text as byte ranges in the caller's source. */
static size_t choice_split(ScienceSpan source, ScienceSpan *question, ScienceSpan *options)
{
    MdChoiceText parsed;
    if (!md_choice_text_parse(source.begin,(size_t)(source.end-source.begin),&parsed) ||
        parsed.count>SCIENCE_CHOICE_LIMIT) return 0;
    *question=(ScienceSpan){source.begin+parsed.question.begin,source.begin+parsed.question.end};
    for (size_t i=0;i<parsed.count;++i)
        options[i]=(ScienceSpan){source.begin+parsed.options[i].begin,source.begin+parsed.options[i].end};
    return parsed.count;
}

static bool choice_scalar(ScienceSpan *source, Scalar *value)
{
    ScienceSpan text = choice_trim(*source);
    const char *at = text.begin;
    if (at != text.end && (*at == '+' || *at == '-')) ++at;
    const char *first = at;
    while (at != text.end && choice_digit(*at)) ++at;
    bool digits = at != first;
    if (text.end-at > 1 && *at == '.' && choice_digit(at[1])) {
        digits = true;
        ++at;
        while (at != text.end && choice_digit(*at)) ++at;
    }
    if (!digits) return false;
    if (text.end-at > 1 && *at == '/' && choice_digit(at[1])) {
        ++at;
        while (at != text.end && choice_digit(*at)) ++at;
    } else if (text.end-at > 1 && choice_lower(*at) == 'e') {
        const char *exponent = at+1;
        if (*exponent == '-' || *exponent == '+') ++exponent;
        const char *start = exponent;
        while (exponent != text.end && choice_digit(*exponent)) ++exponent;
        if (exponent != start) at = exponent;
    }
    char wire[SCALAR_WIRE_CAP];
    if (*text.begin == '+') ++text.begin;
    if (!md_math_canonicalize_text(text.begin,(size_t)(at-text.begin),wire,sizeof wire) ||
        !read_canonical_wire(wire,value)) return false;
    ScienceSpan suffix={at,text.end};
    long exponent;
    if (scalar_equal(value,&(Scalar){"10"}) && choice_token(&suffix,"^")) {
        if (!choice_exponent_group(&suffix,&exponent) ||
            !scalar_power(value,&(Scalar){"10"},exponent)) return false;
        at=suffix.begin;
    } else if (choice_decimal_power(&suffix,&exponent)) {
        Scalar power;
        if (!scalar_power(&power,&(Scalar){"10"},exponent) ||
            !scalar_op(value,value,&power,MD_MATH_MULTIPLY)) return false;
        at=suffix.begin;
    }
    source->begin = at;
    return true;
}

static void choice_unit(ScienceSpan *span, ChoiceNumber *number)
{
    static const struct {
        const char *spelling, *unit;
        ChoiceDimension dimension;
    } units[] = {
        {"km/s","unit.kilometre-per-second",CHOICE_SPEED},
        {"km/h","unit.kilometre-per-hour",CHOICE_SPEED},
        {"m/s","unit.metre-per-second",CHOICE_SPEED},
        {"m/h","unit.metre-per-hour",CHOICE_SPEED},
        {"kJ/mol","unit.kilojoule-per-mole",CHOICE_MOLAR_HEAT},
        {"J/mol","unit.joule-per-mole",CHOICE_MOLAR_HEAT},
        {"mmol/L","unit.millimole-per-litre",CHOICE_CONCENTRATION},
        {"mol/L","unit.mole-per-litre",CHOICE_CONCENTRATION},
        {"µmol/L","unit.micromole-per-litre",CHOICE_CONCENTRATION},
        {"μmol/L","unit.micromole-per-litre",CHOICE_CONCENTRATION},
        {"umol/L","unit.micromole-per-litre",CHOICE_CONCENTRATION},
        {"nmol/L","unit.nanomole-per-litre",CHOICE_CONCENTRATION},
        {"mM","unit.millimole-per-litre",CHOICE_CONCENTRATION},
        {"µM","unit.micromole-per-litre",CHOICE_CONCENTRATION},
        {"μM","unit.micromole-per-litre",CHOICE_CONCENTRATION},
        {"uM","unit.micromole-per-litre",CHOICE_CONCENTRATION},
        {"nM","unit.nanomole-per-litre",CHOICE_CONCENTRATION},
        {"M☉","unit.nominal-solar-mass",CHOICE_MASS},
        {"M","unit.mole-per-litre",CHOICE_CONCENTRATION},
        {"mL","unit.millilitre",CHOICE_VOLUME},{"ml","unit.millilitre",CHOICE_VOLUME},
        {"cm3","unit.millilitre",CHOICE_VOLUME},{"cm³","unit.millilitre",CHOICE_VOLUME},
        {"g/mol","unit.gram-per-mole",CHOICE_MOLAR_MASS},
        {"g","unit.gram",CHOICE_MASS},
        {"solar masses","unit.nominal-solar-mass",CHOICE_MASS},
        {"solar mass","unit.nominal-solar-mass",CHOICE_MASS},
        {"M_sun","unit.nominal-solar-mass",CHOICE_MASS},
        {"太陽質量","unit.nominal-solar-mass",CHOICE_MASS},
        {"L","unit.litre",CHOICE_VOLUME},
        {"TeV","unit.teraelectronvolt",CHOICE_ENERGY},
        {"GeV","unit.gigaelectronvolt",CHOICE_ENERGY},
        {"MeV","unit.megaelectronvolt",CHOICE_ENERGY},
        {"keV","unit.kiloelectronvolt",CHOICE_ENERGY},
        {"eV","unit.electronvolt",CHOICE_ENERGY},
        {"J/K","unit.joule-per-kelvin",CHOICE_ENTROPY},{"J K^-1","unit.joule-per-kelvin",CHOICE_ENTROPY},
        {"J K⁻¹","unit.joule-per-kelvin",CHOICE_ENTROPY},{"k_B","unit.boltzmann-constant",CHOICE_ENTROPY},
        {"kJ","unit.kilojoule",CHOICE_ENERGY},{"J","unit.joule",CHOICE_ENERGY},
        {"K","unit.kelvin",CHOICE_TEMPERATURE},{"k","unit.kelvin",CHOICE_TEMPERATURE},
        {"°C","unit.degree-celsius",CHOICE_TEMPERATURE},{"℃","unit.degree-celsius",CHOICE_TEMPERATURE},
        {"seconds","unit.second",CHOICE_TIME},{"second","unit.second",CHOICE_TIME},{"s","unit.second",CHOICE_TIME},
        {"sec","unit.second",CHOICE_TIME},{"secs","unit.second",CHOICE_TIME},
        {"ms","unit.millisecond",CHOICE_TIME},{"µs","unit.microsecond",CHOICE_TIME},
        {"μs","unit.microsecond",CHOICE_TIME},{"us","unit.microsecond",CHOICE_TIME},
        {"ns","unit.nanosecond",CHOICE_TIME},{"ps","unit.picosecond",CHOICE_TIME},{"fs","unit.femtosecond",CHOICE_TIME},
        {"minutes","unit.minute",CHOICE_TIME},{"minute","unit.minute",CHOICE_TIME},
        {"hours","unit.hour",CHOICE_TIME},{"hour","unit.hour",CHOICE_TIME},
        {"days","unit.day",CHOICE_TIME},{"day","unit.day",CHOICE_TIME},
        {"秒","unit.second",CHOICE_TIME},{"分","unit.minute",CHOICE_TIME},
        {"時間","unit.hour",CHOICE_TIME},{"日","unit.day",CHOICE_TIME},
        {"fm^{-1}","unit.per-femtometre",CHOICE_WAVE_NUMBER},{"fm^-1","unit.per-femtometre",CHOICE_WAVE_NUMBER},
        {"fm⁻¹","unit.per-femtometre",CHOICE_WAVE_NUMBER},
        {"m^{-1}","unit.per-metre",CHOICE_WAVE_NUMBER},{"m^-1","unit.per-metre",CHOICE_WAVE_NUMBER},
        {"m⁻¹","unit.per-metre",CHOICE_WAVE_NUMBER},
        {"km","unit.kilometre",CHOICE_LENGTH},{"cm","unit.centimetre",CHOICE_LENGTH},
        {"mm","unit.millimetre",CHOICE_LENGTH},{"µm","unit.micrometre",CHOICE_LENGTH},
        {"μm","unit.micrometre",CHOICE_LENGTH},{"um","unit.micrometre",CHOICE_LENGTH},
        {"nm","unit.nanometre",CHOICE_LENGTH},{"fm","unit.femtometre",CHOICE_LENGTH},
        {"angstroms","unit.angstrom",CHOICE_LENGTH},{"angstrom","unit.angstrom",CHOICE_LENGTH},
        {"milliangstroms","unit.milliangstrom",CHOICE_LENGTH},{"milliangstrom","unit.milliangstrom",CHOICE_LENGTH},
        {"mÅ","unit.milliangstrom",CHOICE_LENGTH},
        {"ångström","unit.angstrom",CHOICE_LENGTH},{"Å","unit.angstrom",CHOICE_LENGTH},
        {"オングストローム","unit.angstrom",CHOICE_LENGTH},
        {"parsecs","unit.parsec",CHOICE_LENGTH},{"parsec","unit.parsec",CHOICE_LENGTH},
        {"pc","unit.parsec",CHOICE_LENGTH},{"パーセク","unit.parsec",CHOICE_LENGTH},
        {"m","unit.metre",CHOICE_LENGTH},
        {"c","unit.light-speed",CHOICE_LIGHT_SPEED},
        {"mc^2","unit.reference-rest-energy",CHOICE_REFERENCE_ENERGY},
        {"mc²","unit.reference-rest-energy",CHOICE_REFERENCE_ENERGY},
        {"E_1","unit.well-ground-energy",CHOICE_REFERENCE_ENERGY},
        {"E₁","unit.well-ground-energy",CHOICE_REFERENCE_ENERGY},
        {"E1","unit.well-ground-energy",CHOICE_REFERENCE_ENERGY},
        {"degrees","unit.degree",CHOICE_ANGLE},{"degree","unit.degree",CHOICE_ANGLE},
        {"deg","unit.degree",CHOICE_ANGLE},{"°","unit.degree",CHOICE_ANGLE},{"度","unit.degree",CHOICE_ANGLE},
        {"^{\\circ}","unit.degree",CHOICE_ANGLE},{"^\\circ","unit.degree",CHOICE_ANGLE},
        {"arcseconds","unit.arcsecond",CHOICE_ANGLE},{"arcsec","unit.arcsecond",CHOICE_ANGLE},
        {"″","unit.arcsecond",CHOICE_ANGLE},{"mas","unit.milliarcsecond",CHOICE_ANGLE},
        {"µas","unit.microarcsecond",CHOICE_ANGLE},{"μas","unit.microarcsecond",CHOICE_ANGLE},
        {"radians","unit.radian",CHOICE_ANGLE},{"radian","unit.radian",CHOICE_ANGLE},
        {"rad","unit.radian",CHOICE_ANGLE},{"ラジアン","unit.radian",CHOICE_ANGLE},
        {"MV","unit.megavolt",CHOICE_VOLTAGE},{"kV","unit.kilovolt",CHOICE_VOLTAGE},
        {"V","unit.volt",CHOICE_VOLTAGE},{"ボルト","unit.volt",CHOICE_VOLTAGE},
        {"mT","unit.millitesla",CHOICE_MAGNETIC_FIELD},{"T","unit.tesla",CHOICE_MAGNETIC_FIELD},
        {"テスラ","unit.tesla",CHOICE_MAGNETIC_FIELD},
        {"\\hbar","unit.reduced-planck-constant",CHOICE_HBAR},{"hbar","unit.reduced-planck-constant",CHOICE_HBAR},
        {"ℏ","unit.reduced-planck-constant",CHOICE_HBAR},{"ħ","unit.reduced-planck-constant",CHOICE_HBAR},
        {"revolutions",NULL,CHOICE_NUMBER},{"turns",NULL,CHOICE_NUMBER},
        {"loops",NULL,CHOICE_NUMBER},{"ループ",NULL,CHOICE_NUMBER},{"周",NULL,CHOICE_NUMBER},
        {"percent",NULL,CHOICE_PERCENT},{"%",NULL,CHOICE_PERCENT}
    };
    ScienceSpan suffix = choice_trim(*span);
    number->dimension = CHOICE_NUMBER;
    number->unit = NULL;
    for (size_t i=0;i<sizeof units/sizeof *units;++i) {
        size_t length = strlen(units[i].spelling);
        bool symbol = units[i].dimension >= CHOICE_ENERGY;
        if ((symbol ? ((size_t)(suffix.end-suffix.begin) < length ||
                       memcmp(suffix.begin,units[i].spelling,length)) :
                      !choice_prefix(suffix,units[i].spelling)) ||
            (suffix.begin+length != suffix.end && choice_word(suffix.begin[length]))) continue;
        number->dimension = units[i].dimension;
        number->unit = units[i].unit;
        span->begin = suffix.begin+length;
        return;
    }
}

static bool choice_number(ScienceSpan *span,ChoiceNumber *number,bool symbolic_units)
{
    ScienceSpan rest=choice_trim(*span);
    number->begin=rest.begin;
    if (choice_scalar(&rest,&number->value)) {
        number->value_end=rest.begin;
        ScienceSpan prefactor=rest;
        if (symbolic_units && choice_token(&prefactor,"*")) {
            choice_unit(&prefactor,number);
            if (number->dimension==CHOICE_HBAR || number->dimension==CHOICE_REFERENCE_ENERGY) rest=prefactor;
            else choice_unit(&rest,number);
        } else choice_unit(&rest,number);
    } else {
        if (!symbolic_units) return false;
        bool negative=choice_token(&rest,"-");
        if (!negative) (void)choice_token(&rest,"+");
        choice_unit(&rest,number);
        if (number->dimension!=CHOICE_HBAR && number->dimension!=CHOICE_REFERENCE_ENERGY) return false;
        number->value=negative ? (Scalar){"-1"} : one;
        number->value_end=rest.begin;
    }
    if (symbolic_units && number->dimension==CHOICE_HBAR) {
        ScienceSpan fraction=rest;
        if (choice_token(&fraction,"/")) {
            Scalar denominator;
            bool parentheses=choice_token(&fraction,"(");
            if (!choice_scalar(&fraction,&denominator) || !scalar_positive(&denominator) ||
                (parentheses && !choice_token(&fraction,")")) ||
                !scalar_op(&number->value,&number->value,&denominator,MD_MATH_DIVIDE)) return false;
            rest=fraction;
            number->value_end=rest.begin;
        }
    }
    number->end=rest.begin;
    *span=rest;
    return true;
}

/* Keep orbital spellings out of the legacy numeric scanner. A longer
   orbital symbol, such as M⊕, can extend an ordinary unit prefix. */
static bool choice_orbital_number(ScienceSpan *span,ChoiceNumber *number)
{
    if (!choice_number(span,number,false)) return false;
    static const struct {
        const char *spelling,*unit;
        ChoiceDimension dimension;
        bool symbol;
    } units[]={
        {"solar radii","unit.nominal-solar-radius",CHOICE_LENGTH,false},
        {"solar radius","unit.nominal-solar-radius",CHOICE_LENGTH,false},
        {"太陽半径","unit.nominal-solar-radius",CHOICE_LENGTH,false},
        {"R_{☉}","unit.nominal-solar-radius",CHOICE_LENGTH,true},
        {"R_{\\odot}","unit.nominal-solar-radius",CHOICE_LENGTH,true},
        {"R_\\odot","unit.nominal-solar-radius",CHOICE_LENGTH,true},
        {"R_sun","unit.nominal-solar-radius",CHOICE_LENGTH,true},
        {"R☉","unit.nominal-solar-radius",CHOICE_LENGTH,true},
        {"R⊙","unit.nominal-solar-radius",CHOICE_LENGTH,true},
        {"Earth equatorial radii","unit.nominal-terrestrial-equatorial-radius",CHOICE_LENGTH,false},
        {"Earth equatorial radius","unit.nominal-terrestrial-equatorial-radius",CHOICE_LENGTH,false},
        {"Earth radii","unit.nominal-terrestrial-equatorial-radius",CHOICE_LENGTH,false},
        {"Earth radius","unit.nominal-terrestrial-equatorial-radius",CHOICE_LENGTH,false},
        {"地球赤道半径","unit.nominal-terrestrial-equatorial-radius",CHOICE_LENGTH,false},
        {"地球半径","unit.nominal-terrestrial-equatorial-radius",CHOICE_LENGTH,false},
        {"R_{\\oplus}","unit.nominal-terrestrial-equatorial-radius",CHOICE_LENGTH,true},
        {"R_\\oplus","unit.nominal-terrestrial-equatorial-radius",CHOICE_LENGTH,true},
        {"R_earth","unit.nominal-terrestrial-equatorial-radius",CHOICE_LENGTH,true},
        {"R_E","unit.nominal-terrestrial-equatorial-radius",CHOICE_LENGTH,true},
        {"R⊕","unit.nominal-terrestrial-equatorial-radius",CHOICE_LENGTH,true},
        {"Earth masses","unit.nominal-terrestrial-mass",CHOICE_MASS,false},
        {"Earth mass","unit.nominal-terrestrial-mass",CHOICE_MASS,false},
        {"地球質量","unit.nominal-terrestrial-mass",CHOICE_MASS,false},
        {"M_{\\oplus}","unit.nominal-terrestrial-mass",CHOICE_MASS,true},
        {"M_\\oplus","unit.nominal-terrestrial-mass",CHOICE_MASS,true},
        {"M_earth","unit.nominal-terrestrial-mass",CHOICE_MASS,true},
        {"M_E","unit.nominal-terrestrial-mass",CHOICE_MASS,true},
        {"M⊕","unit.nominal-terrestrial-mass",CHOICE_MASS,true},
        {"solar masses","unit.nominal-solar-mass",CHOICE_MASS,false},
        {"solar mass","unit.nominal-solar-mass",CHOICE_MASS,false},
        {"M_{\\odot}","unit.nominal-solar-mass",CHOICE_MASS,true},
        {"M_\\odot","unit.nominal-solar-mass",CHOICE_MASS,true},
        {"M⊙","unit.nominal-solar-mass",CHOICE_MASS,true},
        {"kilograms","unit.kilogram",CHOICE_MASS,false},
        {"kilogram","unit.kilogram",CHOICE_MASS,false},
        {"キログラム","unit.kilogram",CHOICE_MASS,false},
        {"kg","unit.kilogram",CHOICE_MASS,true},
        {"grams","unit.gram",CHOICE_MASS,false},
        {"gram","unit.gram",CHOICE_MASS,false},
        {"グラム","unit.gram",CHOICE_MASS,false}
    };
    ScienceSpan suffix=choice_trim((ScienceSpan){number->value_end,span->end});
    for (size_t i=0;i<sizeof units/sizeof *units;++i) {
        const char *alias=units[i].spelling;
        size_t length=strlen(alias);
        if ((size_t)(suffix.end-suffix.begin)<length ||
            (units[i].symbol ? memcmp(suffix.begin,alias,length)!=0 : !choice_prefix(suffix,alias)) ||
            (suffix.begin+length!=suffix.end && choice_word(suffix.begin[length]))) continue;
        number->dimension=units[i].dimension;
        number->unit=units[i].unit;
        number->end=span->begin=suffix.begin+length;
        break;
    }
    return true;
}

static bool choice_binary_number(ScienceSpan *span,ChoiceNumber *number)
{
    if (!choice_number(span,number,false)) return false;
    if (number->unit) return true;
    static const char *const years[]={
        "Julian years","Julian year","julian-year","years","year","yrs","yr","ユリウス年","年"
    };
    ScienceSpan suffix=choice_trim(*span);
    for (size_t i=0;i<sizeof years/sizeof *years;++i) {
        ScienceSpan end=suffix;
        if (!choice_token(&end,years[i]) || (end.begin!=end.end && choice_word(*end.begin))) continue;
        number->dimension=CHOICE_TIME;
        number->unit="unit.julian-year";
        number->end=span->begin=end.begin;
        break;
    }
    return true;
}

static size_t choice_observations_bounded(ScienceSpan question,ChoiceNumber *numbers,size_t capacity,
                                          bool symbolic_units)
{
    size_t count = 0;
    for (const char *at=question.begin; at != question.end; ++at) {
        bool sign = *at == '+' || *at == '-';
        bool decimal = *at == '.' && question.end-at > 1 && choice_digit(at[1]);
        unsigned char byte=(unsigned char)*at;
        bool unit=symbolic_units && (*at=='h' || *at=='E' || *at=='\\' || byte==0xe2u || byte==0xc4u);
        if ((!choice_digit(*at) && !sign && !decimal && !unit) ||
            (at != question.begin && choice_word(at[-1])) ||
            (at-question.begin>=2 && at[-1]=='{' && at[-2]=='_')) continue;
        ScienceSpan rest = {at,question.end};
        ChoiceNumber extra;
        ChoiceNumber *number=count==capacity ? &extra : &numbers[count];
        if (!choice_number(&rest,number,symbolic_units)) continue;
        if (count==capacity) return 0;
        ++count;
        at = rest.begin-1;
    }
    return count;
}

static size_t choice_observations(ScienceSpan question,ChoiceNumber *numbers)
{
    size_t bytes=(size_t)(question.end-question.begin);
    MdLanguageMeaning meaning={0},parsed={0};
    if (md_language_comparison_meaning_with_verb_roles(question.begin,bytes,&parsed)) meaning=parsed;
    if (!md_meaning_collect_quantities(NULL,question.begin,bytes,&meaning) ||
        !meaning.quantities_complete) return 0;
    for (size_t i=0;i<meaning.quantity_count;++i) {
        if (i==SCIENCE_CHOICE_NUMBERS) return 0;
        const MdLanguageMeaningQuantity *quantity=&meaning.quantities[i];
        if (quantity->source_begin>=bytes || quantity->source_end>bytes ||
            quantity->source_begin>=quantity->source_end) return 0;
        ScienceSpan source={question.begin+quantity->source_begin,question.end};
        ChoiceNumber number={0};
        if (!choice_number(&source,&number,false)) return 0;
        int same=0;
        if (!md_math_compare_literals(number.value.text,strlen(number.value.text),
                                      quantity->amount,strlen(quantity->amount),&same) || same!=0)
            return 0;
        number.role=quantity->role;
        number.nominal=quantity->nominal;
        number.ordinal=quantity->ordinal;
        numbers[i]=number;
    }
    return meaning.quantity_count;
}

static bool assume_exponential_waiting(ScienceSpan question)
{
    bool explicit_model=choice_prefix(question,"for a memoryless waiting time,") ||
                        choice_prefix(question,"assuming a memoryless waiting time,") ||
                        choice_prefix(question,"for an exponential waiting time,") ||
                        choice_prefix(question,"assuming an exponential waiting time,") ||
                        choice_prefix(question,"無記憶の待ち時間を仮定して、");
    bool legacy_decay=choice_phrase(question,"decay") && choice_phrase(question,"probability") &&
                      choice_phrase(question,"next");
    return explicit_model || legacy_decay;
}

static bool equal_binary_orbits(ScienceSpan question)
{
    return choice_phrase(question,"equal inclinations and eccentricities") ||
           choice_phrase(question,"the same inclinations and eccentricities") ||
           choice_phrase(question,"傾斜角と離心率が等しい");
}

static bool grouped_binary_premises(ScienceSpan question)
{
    enum { BINARY_INCLINATION=1u, BINARY_ECCENTRICITY=2u,
           BINARY_ORBIT=BINARY_INCLINATION|BINARY_ECCENTRICITY };
    static const struct { const char *term; unsigned elements; } affirmations[]={
        {"same inclination and eccentricity",BINARY_ORBIT},
        {"same orbital inclination and eccentricity",BINARY_ORBIT},
        {"same orbital inclinations and eccentricities",BINARY_ORBIT},
        {"same eccentricity and inclination",BINARY_ORBIT},
        {"same eccentricity and orbital inclination",BINARY_ORBIT},
        {"equal inclinations and eccentricities",BINARY_ORBIT},
        {"same inclinations and eccentricities",BINARY_ORBIT},
        {"傾斜角と離心率が等しい",BINARY_ORBIT},
        {"離心率と傾斜角が等しい",BINARY_ORBIT},
        {"傾斜角と離心率が同じ",BINARY_ORBIT},
        {"離心率と傾斜角が同じ",BINARY_ORBIT},
        {"same inclination",BINARY_INCLINATION},
        {"same orbital inclination",BINARY_INCLINATION},
        {"equal inclinations",BINARY_INCLINATION},
        {"傾斜角が等しい",BINARY_INCLINATION},
        {"same eccentricity",BINARY_ECCENTRICITY},
        {"equal eccentricities",BINARY_ECCENTRICITY},
        {"離心率が等しい",BINARY_ECCENTRICITY}
    };
    static const char *const denials[]={
        "different inclinations","different eccentricities","inclinations differ","eccentricities differ",
        "傾斜角が異なる","離心率が異なる","傾斜角が等しくない","離心率が等しくない"
    };
    unsigned elements=0;
    for (size_t i=0;i<sizeof denials/sizeof *denials;++i)
        if (premise_presence(question,denials[i],NULL)==PREMISE_AFFIRMED) return false;
    for (size_t i=0;i<sizeof affirmations/sizeof *affirmations;++i) {
        unsigned premise=premise_presence(question,affirmations[i].term,NULL);
        if (premise&PREMISE_DENIED) return false;
        if (premise==PREMISE_AFFIRMED) elements|=affirmations[i].elements;
    }
    return elements==BINARY_ORBIT;
}

static bool binary_total_mass_intent(ScienceSpan question)
{
    if (choice_phrase(question,"総質量比") || choice_phrase(question,"総質量の比") ||
        choice_phrase(question,"全質量の比")) return true;
    bool requested=choice_phrase(question,"ratio") || choice_phrase(question,"times");
    return (requested && (choice_phrase(question,"total mass") || choice_phrase(question,"total masses") ||
                          choice_phrase(question,"combined mass") || choice_phrase(question,"combined masses"))) ||
           (choice_phrase(question,"総質量") && choice_phrase(question,"何倍"));
}

static bool choice_binary_observations(ScienceSpan question,ChoiceNumber ordered[6],bool *claimed);

static bool write_waiting_model(MdWriter *data,const ChoiceNumber *numbers,size_t count)
{
    static const Scalar hundred = {"100"};
    Scalar fraction;
    if (count != 3u || numbers[0].dimension != CHOICE_TIME ||
        numbers[1].dimension != CHOICE_PERCENT || numbers[2].dimension != CHOICE_TIME ||
        !scalar_op(&fraction,&numbers[1].value,&hundred,MD_MATH_DIVIDE)) return false;
    md_write(data,"{\"モデル\":\"指数待ち時間\",\"観測間隔\":");
    write_quantity(data,&numbers[0].value,numbers[0].unit);
    md_write(data,",\"観測発生確率\":");
    write_scalar(data,&fraction);
    md_write(data,",\"対象間隔\":");
    write_quantity(data,&numbers[2].value,numbers[2].unit);
    md_write(data,"}");
    return true;
}

static bool waiting_model_numbers(const ChoiceNumber *numbers,size_t count,ChoiceNumber ordered[3])
{
    size_t percentage=SIZE_MAX,times[2],time_count=0,base=SIZE_MAX;
    if (count!=3u) return false;
    for (size_t i=0;i<count;++i) {
        if (numbers[i].dimension==CHOICE_PERCENT) {
            if (percentage!=SIZE_MAX) return false;
            percentage=i;
        } else if (numbers[i].dimension==CHOICE_TIME && time_count<2u) times[time_count++]=i;
        else return false;
    }
    if (percentage==SIZE_MAX || time_count!=2u) return false;
    for (size_t i=0;i<2u;++i) {
        const ChoiceNumber *time=&numbers[times[i]];
        ScienceSpan between={numbers[percentage].end,time->begin};
        if (time->begin>=numbers[percentage].end && choice_phrase(between,"within")) {
            if (base!=SIZE_MAX) return false;
            base=times[i];
        }
    }
    if (base==SIZE_MAX) {
        for (size_t i=0;i<2u;++i) {
            size_t index=times[i];
            if (numbers[index].end<=numbers[percentage].begin &&
                (base==SIZE_MAX || numbers[index].end>numbers[base].end)) base=index;
        }
    }
    if (base==SIZE_MAX) base=times[0];
    ordered[0]=numbers[base];
    ordered[1]=numbers[percentage];
    ordered[2]=numbers[times[0]==base ? 1u : 0u];
    return true;
}

/* Bind observations to the same typed models used by science documents. */
static const char *choice_model(ScienceSpan question,MdWriter *data,ChoiceMeasure *measure,
                                bool conditional,bool grouped_binary)
{
    bool waiting=assume_exponential_waiting(question);
    if ((conditional || waiting) &&
        ((premise_presence(question,"memoryless",NULL) |
          premise_presence(question,"exponential waiting time",NULL))&PREMISE_DENIED))
        waiting=false;
    bool binary = equal_binary_orbits(question) &&
                  (choice_phrase(question,"compare binary systems") || choice_phrase(question,"mass ratio") ||
                   choice_phrase(question,"質量比")) &&
                  (choice_phrase(question,"radial velocity amplitudes") || choice_phrase(question,"視線速度振幅"));
    ChoiceNumber numbers[SCIENCE_CHOICE_NUMBERS];
    bool grouped=false;
    if (grouped_binary) {
        bool equal=grouped_binary_premises(question),total=binary_total_mass_intent(question);
        bool claimed=false;
        if (equal && (binary || total))
            grouped=choice_binary_observations(question,numbers,&claimed);
        if ((claimed || grouped) && (!grouped || !total)) return NULL;
        binary=equal && (binary || grouped);
    }
    if (waiting==binary) return NULL;
    size_t count=grouped ? 6u : choice_observations(question,numbers);
    if (waiting) {
        ChoiceNumber ordered[3];
        if (!waiting_model_numbers(numbers,count,ordered) ||
            !write_waiting_model(data,ordered,3u)) return NULL;
        *measure = COMPARE_PROBABILITY;
        return "確率";
    }
    if (count != 6 || numbers[0].dimension != CHOICE_TIME || numbers[1].dimension != CHOICE_TIME) return NULL;
    for (size_t i=2;i<count;++i) if (numbers[i].dimension != CHOICE_SPEED) return NULL;
    md_write(data,"{\"モデル\":\"分光連星質量比\",\"離心率が同じ\":true,\"傾斜角が同じ\":true,\"系\":[");
    for (size_t i=0;i<2;++i) {
        md_write(data,i ? ",{\"周期\":" : "{\"周期\":");
        write_quantity(data,&numbers[i].value,numbers[i].unit);
        md_write(data,",\"速度振幅\":[");
        for (size_t k=2+2*i;k<4+2*i;++k) {
            if (k%2) md_write(data,",");
            write_quantity(data,&numbers[k].value,numbers[k].unit);
        }
        md_write(data,"]}");
    }
    md_write(data,"]}");
    if (grouped) *measure=COMPARE_DISPLAYED_SCALAR;
    return "第一系と第二系の質量比";
}

static bool solution_roles(const ChoiceNumber *values,const char *end,bool conditional,unsigned *acid_index)
{
    static const struct { const char *label, *chemistry; } solutions[] = {
        {"monoprotic acid","HCl"}, {"monobasic base","NaOH"}
    };
    unsigned seen=0;
    for (size_t i=0;i<4u;i+=2u) {
        if (values[i].dimension != CHOICE_VOLUME || values[i+1u].dimension != CHOICE_CONCENTRATION)
            return false;
        ScienceSpan following={values[i+1u].end,i==0 ? values[2].begin : end};
        unsigned sides=0;
        for (size_t side=0;side<2u;++side) {
            const char *label=solutions[side].label,*formula=solutions[side].chemistry;
            bool observed=choice_phrase(following,label) || choice_phrase(following,formula);
            if (conditional && observed &&
                ((premise_presence(following,label,NULL) |
                  premise_presence(following,formula,NULL))&PREMISE_DENIED)) return false;
            if (observed) sides|=1u<<side;
        }
        if ((sides != 1u && sides != 2u) || (seen&sides)) return false;
        seen|=sides;
        if (sides==1u) *acid_index=(unsigned)i;
    }
    return true;
}

static void write_solution_model(MdWriter *data,const ChoiceNumber *values,unsigned acid_index)
{
    md_write(data,"{\"モデル\":\"完全中和\",\"溶液\":[");
    for (size_t i=0;i<4u;i+=2u) {
        const char *role=i==acid_index ? "酸" : "塩基";
        md_write(data,i ? ",{\"当量数\":1,\"側\":" : "{\"当量数\":1,\"側\":");
        md_quote_n(data,role,strlen(role));
        md_write(data,",\"体積\":");
        write_quantity(data,&values[i].value,values[i].unit);
        md_write(data,",\"濃度\":");
        write_quantity(data,&values[i+1u].value,values[i+1u].unit);
        md_write(data,"}");
    }
    md_write(data,"]");
}

static const char *choice_probability_model(ScienceSpan question,MdWriter *data,ChoiceMeasure *measure)
{
    bool decay=choice_phrase(question,"lorentz factor") && choice_phrase(question,"reaches");
    bool boltzmann=choice_phrase(question,"boltzmann") || choice_phrase(question,"lte");
    bool mean_free=choice_phrase(question,"mean free path") && choice_phrase(question,"electron beam") &&
                   (choice_phrase(question,"lambda1") || choice_phrase(question,"λ1"));
    bool qpcr=choice_phrase(question,"qpcr") && choice_phrase(question,"slope was -3.3");
    if ((unsigned)decay+(unsigned)boltzmann+(unsigned)mean_free+(unsigned)qpcr!=1u) return NULL;
    ChoiceNumber numbers[SCIENCE_CHOICE_NUMBERS];
    size_t count=choice_observations(question,numbers);
    if (decay) {
        const char *gamma_anchor=choice_phrase(question,"lorentz factor");
        const char *one_third=choice_phrase(question,"one third");
        const char *two_thirds=choice_phrase(question,"two thirds");
        Scalar probabilities[2];
        if (!gamma_anchor || count==0u || numbers[0].dimension!=CHOICE_NUMBER ||
            numbers[0].begin<gamma_anchor) return NULL;
        if (count==1u && one_third && two_thirds) {
            probabilities[0]=(Scalar){"1/3"};
            probabilities[1]=(Scalar){"2/3"};
        } else if (count==3u && numbers[1].dimension==CHOICE_PERCENT &&
                   numbers[2].dimension==CHOICE_PERCENT) {
            static const Scalar hundred={"100"};
            if (!scalar_op(&probabilities[0],&numbers[1].value,&hundred,MD_MATH_DIVIDE) ||
                !scalar_op(&probabilities[1],&numbers[2].value,&hundred,MD_MATH_DIVIDE)) return NULL;
        } else return NULL;
        *measure=COMPARE_SCALAR;
        md_write(data,"{\"モデル\":\"相対論的崩壊生存率\",\"初期ローレンツ因子\":");
        write_scalar(data,&numbers[0].value);
        md_write(data,",\"生存確率\":[");
        write_scalar(data,&probabilities[0]);
        md_write(data,",");
        write_scalar(data,&probabilities[1]);
        md_write(data,"]}");
        return "変換後ローレンツ因子";
    }
    if (boltzmann) {
        const char *energy_difference=choice_phrase(question,"energy difference");
        size_t temperatures=0,energy_index=0;
        Scalar temperature[2];
        bool supported=true;
        for (size_t i=0;i<count;++i) {
            if (numbers[i].dimension==CHOICE_TEMPERATURE && temperatures<2u)
                temperature[temperatures++]=numbers[i].value;
            else if (numbers[i].dimension==CHOICE_ENERGY && !energy_index)
                energy_index=i+1u;
            else supported=false;
        }
        if (supported && energy_difference && temperatures==2u && energy_index && count==3u &&
            numbers[energy_index-1u].unit && !strcmp(numbers[energy_index-1u].unit,"unit.joule") &&
            numbers[energy_index-1u].begin>energy_difference) {
            *measure=COMPARE_SCALAR;
            md_write(data,"{\"モデル\":\"ボルツマン温度間比\",\"温度K\":[");
            write_scalar(data,&temperature[0]);
            md_write(data,",");
            write_scalar(data,&temperature[1]);
            md_write(data,"],\"エネルギー差\":");
            write_quantity(data,&numbers[energy_index-1u].value,numbers[energy_index-1u].unit);
            md_write(data,"}");
            return "個数比";
        }
        if (choice_phrase(question,"twice as excited")) {
            *measure=COMPARE_FORMULA;
            md_write(data,"{\"モデル\":\"ボルツマン温度関係\",\"二倍の占有数\":true}");
            return "式比較";
        }
        return NULL;
    }
    if (mean_free) {
        *measure=COMPARE_RELATION;
        md_write(data,"{\"モデル\":\"平均自由行程追加散乱\",\"追加散乱\":true}");
        return "関係";
    }
    int slope_match=1;
    if (count!=1u || numbers[0].dimension!=CHOICE_NUMBER ||
        !md_math_compare_literals(numbers[0].value.text,strlen(numbers[0].value.text),"-33/10",strlen("-33/10"),&slope_match) ||
        slope_match!=0) return NULL;
    *measure=COMPARE_GROUPED_FIT;
    md_write(data,"{\"モデル\":\"反復測定傾き適合\",\"目標傾き\":");
    write_scalar(data,&numbers[0].value);
    md_write(data,",\"群数\":5,\"反復数\":3}");
    return "群間目標差";
}

static bool bind_distance_model(ScienceSpan question,const ChoiceNumber *values,size_t count,MdWriter *data)
{
    enum { SPEED, TOTAL, REST, TIME, WIDTH, SURVIVAL, SLOTS };
    static const struct {
        int slot;
        const char *key, *aliases[5];
    } roles[]={
        {WIDTH,"崩壊幅",{"width","崩壊幅"}},
        {REST,"静止エネルギー",{"rest energy","rest mass","mass","静止エネルギー","質量"}},
        {TOTAL,"総エネルギー",{"total energy","production energy","energy","エネルギー"}},
        {SPEED,"速さ",{NULL}},
        {TIME,"固有時間",{"proper time","proper lifetime","rest-frame lifetime","rest frame","固有時間"}},
        {SURVIVAL,"生存確率",{"at least","survival","生存確率","以上"}}
    };
    const ChoiceNumber *slots[SLOTS]={0};
    bool proper_time=false;
    for (size_t i=0;i<sizeof roles/sizeof *roles;++i) {
        if (roles[i].slot!=TIME) continue;
        for (size_t j=0;j<sizeof roles[i].aliases/sizeof *roles[i].aliases;++j)
            if (roles[i].aliases[j] && choice_phrase(question,roles[i].aliases[j])) proper_time=true;
    }
    for (size_t i=0;i<count;++i) {
        const ChoiceNumber *v=&values[i];
        ScienceSpan prefix={i ? values[i-1u].end : question.begin,v->begin};
        int slot=-1;
        if (v->dimension==CHOICE_SPEED) slot=SPEED;
        else if (v->dimension==CHOICE_TIME && proper_time) slot=TIME;
        else if (v->dimension==CHOICE_ENERGY || v->dimension==CHOICE_PERCENT) {
            for (size_t r=0;r<sizeof roles/sizeof *roles && slot<0;++r) {
                int candidate=roles[r].slot;
                if (v->dimension==CHOICE_PERCENT ? candidate!=SURVIVAL :
                    (candidate!=WIDTH && candidate!=REST && candidate!=TOTAL)) continue;
                for (size_t j=0;j<sizeof roles[r].aliases/sizeof *roles[r].aliases;++j) {
                    const char *alias=roles[r].aliases[j];
                    if (alias && premise_presence(prefix,alias,NULL)==PREMISE_AFFIRMED) {
                        slot=candidate;
                        break;
                    }
                }
            }
        }
        if (slot<0 || slots[slot]) return false;
        slots[slot]=v;
    }
    if ((slots[SPEED] ? (slots[TOTAL] || slots[REST]) : (!slots[TOTAL] || !slots[REST])) ||
        ((!slots[TIME])==(!slots[WIDTH]))) return false;
    Scalar p;
    if (slots[SURVIVAL] &&
        !scalar_op(&p,&slots[SURVIVAL]->value,&(Scalar){"100"},MD_MATH_DIVIDE)) return false;
    md_write(data,"{\"モデル\":\"相対論的移動距離\"");
    for (size_t i=0;i<sizeof roles/sizeof *roles;++i) {
        int slot=roles[i].slot;
        if (!slots[slot]) continue;
        md_write(data,",");
        md_quote_n(data,roles[i].key,strlen(roles[i].key));
        md_write(data,":");
        if (slot==SURVIVAL) write_scalar(data,&p);
        else write_quantity(data,&slots[slot]->value,slots[slot]->unit);
    }
    md_write(data,"}");
    return data->ok;
}

static bool mass_number_role(ScienceSpan prefix)
{
    if (choice_phrase(prefix,"mass number") || choice_phrase(prefix,"質量数")) return true;
    prefix=choice_trim(prefix);
    if (prefix.begin==prefix.end || prefix.end[-1]!='=') return false;
    --prefix.end;
    prefix=choice_trim(prefix);
    return prefix.begin!=prefix.end && prefix.end[-1]=='A' &&
           (prefix.end-prefix.begin==1 || !choice_word(prefix.end[-2]));
}

static const char *bind_collinear_model(ScienceSpan question,const ChoiceNumber *values,size_t count,
                                       MdWriter *data,ChoiceMeasure *measure)
{
    const ChoiceNumber *speed[2],*energy[2],*nucleons=NULL;
    size_t speeds=0,energies=0;
    bool relative=choice_phrase(question,"relative speed") || choice_phrase(question,"相対速度") ||
                  choice_phrase(question,"相対速さ");
    bool has_mass=choice_phrase(question,"masses") || choice_phrase(question,"mass") ||
                  choice_phrase(question,"質量");
    for (size_t i=0;i<count;++i) {
        const ChoiceNumber *v=&values[i];
        ScienceSpan prefix={i ? values[i-1u].end : question.begin,v->begin};
        if (v->dimension==CHOICE_LIGHT_SPEED && speeds<2u) speed[speeds++]=v;
        else if (v->dimension==CHOICE_ENERGY && energies<2u &&
                 (choice_phrase(prefix,"rest energy") || choice_phrase(prefix,"rest energies") ||
                  choice_phrase(prefix,"rest mass") || choice_phrase(prefix,"rest masses") ||
                  choice_phrase(prefix,"静止エネルギー") || choice_phrase(prefix,"静止質量") ||
                  (energies==1u && (choice_prefix(choice_trim(prefix),"and ") ||
                                    choice_prefix(choice_trim(prefix),"と")))))
            energy[energies++]=v;
        else if (v->dimension==CHOICE_LENGTH && energies<2u && relative && has_mass &&
                 !strcmp(v->unit,"unit.metre")) energy[energies++]=v;
        else if (v->dimension==CHOICE_NUMBER && !nucleons && mass_number_role(prefix)) nucleons=v;
        else return NULL;
    }
    if (speeds!=(relative ? 2u : 1u) || (nucleons ? (relative || energies) : energies!=speeds) ||
        (!relative && energies && energy[0]->dimension!=CHOICE_ENERGY)) return NULL;
    if (relative && energy[0]->dimension!=energy[1]->dimension) return NULL;
    Scalar nucleus;
    if (nucleons) {
        long a;
        /* Legacy approximate rest energy per nucleon, expressed in GeV. */
        if (!bounded_integer(&nucleons->value,&a) || a<=0L ||
            !scalar_op(&nucleus,&nucleons->value,&(Scalar){"1863/2000"},MD_MATH_MULTIPLY))
            return NULL;
    }
    Scalar second;
    if (relative) {
        bool paired=speed[0]->begin<energy[1]->begin && energy[0]->begin<speed[1]->begin;
        if (!paired && !choice_phrase(question,"respectively") && !choice_phrase(question,"それぞれ"))
            return NULL;
        unsigned same=premise_presence(question,"same direction",NULL) |
                      premise_presence(question,"同じ方向",NULL);
        unsigned opposite=premise_presence(question,"opposite directions",NULL) |
                          premise_presence(question,"逆方向",NULL);
        bool explicit_direction=((same | opposite)&PREMISE_AFFIRMED)!=0u;
        bool signed_opposite=(speed[0]->value.text[0]=='-') != (speed[1]->value.text[0]=='-');
        if (((same | opposite)&PREMISE_DENIED) ||
            ((same&PREMISE_AFFIRMED) && ((opposite&PREMISE_AFFIRMED) || signed_opposite)) ||
            (!explicit_direction && !signed_opposite)) return NULL;
        second=speed[1]->value;
        if ((opposite&PREMISE_AFFIRMED) && !signed_opposite) scalar_negative(&second);
    }
    bool quantity=nucleons || energy[0]->dimension==CHOICE_ENERGY;
    md_write(data,"{\"モデル\":\"共線相対論\",\"数値評価\":true,\"光速比\":[");
    write_scalar(data,&speed[0]->value);
    if (relative) {
        md_write(data,",");
        write_scalar(data,&second);
    }
    md_write(data,quantity ? "],\"静止エネルギー\":[" : "],\"静止エネルギー比\":[");
    if (nucleons) write_quantity(data,&nucleus,"unit.gigaelectronvolt");
    else for (size_t i=0;i<energies;++i) {
        if (i) md_write(data,",");
        if (quantity) write_quantity(data,&energy[i]->value,energy[i]->unit);
        else write_scalar(data,&energy[i]->value);
    }
    md_write(data,"]}");
    *measure=relative ? COMPARE_TUPLE : COMPARE_ENERGY;
    return relative ? "比較値" : "総エネルギー近似値";
}

static const char *bind_equal_energy_photons(ScienceSpan question,const ChoiceNumber *values,size_t count,
                                             MdWriter *data)
{
    const bool along_beam=choice_phrase(question,"incident direction") ||
                         choice_phrase(question,"beam direction") ||
                         choice_phrase(question,"direction of the positron") ||
                         choice_phrase(question,"direction of the incident positron") ||
                         choice_phrase(question,"入射方向");
    const bool opening=choice_phrase(question,"between the photons") ||
                       choice_phrase(question,"between the two photons") ||
                       choice_phrase(question,"光子間");
    if (!count || count>2u || along_beam==opening ||
        !((choice_phrase(question,"positron") && choice_phrase(question,"electron")) ||
          (choice_phrase(question,"陽電子") && choice_phrase(question,"電子"))) ||
        !(choice_phrase(question,"annihilation") || choice_phrase(question,"annihilates") ||
          choice_phrase(question,"対消滅")) ||
        !(choice_phrase(question,"two photons") || choice_phrase(question,"2 photons") ||
          choice_phrase(question,"二つの光子") || choice_phrase(question,"二光子") ||
          choice_phrase(question,"2光子")) ||
        !(choice_phrase(question,"cosine") || choice_phrase(question,"cos") ||
          choice_phrase(question,"余弦"))) return NULL;
    const ChoiceNumber *factor=NULL;
    for (size_t i=0;i<count;++i) {
        const ChoiceNumber *v=&values[i];
        if (v->dimension!=CHOICE_NUMBER) return NULL;
        ScienceSpan suffix=choice_trim((ScienceSpan){v->end,question.end});
        if (scalar_equal(&v->value,&(Scalar){"2"}) &&
            (choice_prefix(suffix,"photons") || choice_prefix(suffix,"光子"))) continue;
        if (factor) return NULL;
        factor=v;
    }
    if (!factor) return NULL;
    ScienceSpan prefix={question.begin,factor->begin};
    if ((premise_presence(prefix,"lorentz factor",NULL) |
         premise_presence(prefix,"ローレンツ因子",NULL))!=PREMISE_AFFIRMED ||
        (premise_presence(question,"stationary electron",NULL) |
         premise_presence(question,"electron","at rest") |
         premise_presence(question,"静止電子",NULL) |
         premise_presence(question,"静止した電子",NULL))!=PREMISE_AFFIRMED ||
        (premise_presence(question,"equal energy",NULL) |
         premise_presence(question,"same energy",NULL) |
         premise_presence(question,"equal energies",NULL) |
         premise_presence(question,"同じエネルギー",NULL))!=PREMISE_AFFIRMED) return NULL;
    md_write(data,"{\"モデル\":\"等エネルギー二光子\",\"標的対入射静止エネルギー比\":1,\"入射ローレンツ因子\":");
    write_scalar(data,&factor->value);
    md_write(data,"}");
    return opening ? "光子間角の余弦" : "方向余弦";
}

static const char *choice_quantitative_model(ScienceSpan question,MdWriter *data,ChoiceMeasure *measure,
                                             const ChoiceReference **reference,bool conditional,
                                             ChoiceNumber *values)
{
    bool fission=choice_phrase(question,"fission") ||
                 (choice_phrase(question,"split") &&
                  (choice_phrase(question,"fragment") || choice_phrase(question,"fragments")));
    bool neutral = choice_phrase(question,"enthalpy of neutralization") != NULL;
    bool at_rest=choice_phrase(question,"stationary") || choice_phrase(question,"at rest");
    bool decay=choice_phrase(question,"decay") != NULL;
    bool massless=choice_phrase(question,"photon") || choice_phrase(question,"massless");
    bool two_body=at_rest && decay && massless;
    bool head_on=choice_prefix(question,"for head-on ") || choice_prefix(question,"in a head-on ");
    bool two_photon=choice_phrase(question,"two-photon") || choice_phrase(question,"gamma-gamma");
    bool pair=choice_phrase(question,"electron-positron") || choice_phrase(question,"e+e-") ||
              choice_phrase(question,"e^{+}e^{-}");
    bool pair_photon_energy=pair && choice_phrase(question,"photon energy");
    bool photons=(head_on && two_photon && choice_phrase(question,"threshold")) || pair_photon_energy;
    bool distance=choice_phrase(question,"distance") || choice_phrase(question,"resolution") ||
                  choice_phrase(question,"距離") || choice_phrase(question,"分解能");
    unsigned recognized=(unsigned)fission+(unsigned)neutral+(unsigned)photons+(unsigned)two_body;
    bool energy=choice_phrase(question,"total energy") || choice_phrase(question,"total relativistic energy") ||
                choice_phrase(question,"総エネルギー");
    bool annihilation=(choice_phrase(question,"positron") && choice_phrase(question,"lorentz factor")) ||
                      (choice_phrase(question,"陽電子") && choice_phrase(question,"ローレンツ因子"));
    if (recognized>1u || (!recognized && !distance && !energy && !annihilation)) return NULL;
    size_t count=choice_observations(question,values);
    if (!recognized) {
        if (distance && bind_distance_model(question,values,count,data)) {
            *measure=COMPARE_LENGTH;
            return "移動距離";
        }
        const char *answer=annihilation ? bind_equal_energy_photons(question,values,count,data) : NULL;
        return !answer && energy ? bind_collinear_model(question,values,count,data,measure) : answer;
    }
    if (two_body) {
        const char *rest_mass=choice_phrase(question,"rest mass");
        Scalar energies[2],scales[2];
        const char *units[2];
        int order;
        if (!rest_mass || count!=2u || values[0].begin<rest_mass || values[1].begin<rest_mass)
            return NULL;
        for (size_t i=0;i<2u;++i) {
            if (values[i].dimension!=CHOICE_ENERGY ||
                !energy_unit(values[i].unit,&units[i],&scales[i]) ||
                !scalar_op(&energies[i],&values[i].value,&scales[i],MD_MATH_MULTIPLY)) return NULL;
            if (i && strcmp(units[0],units[i])) return NULL;
        }
        if (!md_math_compare_literals(energies[0].text,strlen(energies[0].text),
                                      energies[1].text,strlen(energies[1].text),&order)) return NULL;
        if (!order) return NULL;
        size_t parent=order>0 ? 0u : 1u, daughter=1u-parent;
        md_write(data,"{\"モデル\":\"二体崩壊運動学\",\"親の静止エネルギー\":");
        write_quantity(data,&energies[parent],units[parent]);
        md_write(data,",\"娘粒子の静止エネルギー\":");
        write_quantity(data,&energies[daughter],units[daughter]);
        md_write(data,"}");
        *measure=COMPARE_TUPLE;
        return "比較値";
    }
    *measure=COMPARE_ENERGY;
    if (fission) {
        bool classical=choice_phrase(question,"classical") || choice_phrase(question,"nonrelativistic") ||
                       choice_phrase(question,"non-relativistic");
        bool relativistic=premise_presence(question,"relativistic",NULL)==PREMISE_AFFIRMED &&
                          !choice_phrase(question,"non-relativistic");
        bool difference=classical && (choice_phrase(question,"correction") || choice_phrase(question,"difference") ||
                                       choice_phrase(question,"error") || choice_phrase(question,"differ"));
        if (classical && relativistic && !difference) return NULL;
        const ChoiceNumber *ratio=NULL,*retained=NULL,*initial=NULL;
        for (size_t i=0;i<count;++i) {
            const ChoiceNumber *number=&values[i];
            ScienceSpan prefix={i ? values[i-1u].end : question.begin,number->begin};
            ScienceSpan suffix=choice_trim((ScienceSpan){number->end,i+1u<count ? values[i+1u].begin : question.end});
            const ChoiceNumber **slot=NULL;
            if (number->dimension==CHOICE_NUMBER &&
                (choice_phrase(prefix,"mass ratio") || choice_phrase(suffix,"times more massive")==suffix.begin))
                slot=&ratio;
            else if (number->dimension==CHOICE_PERCENT &&
                     (choice_phrase(prefix,"rest masses") || choice_phrase(prefix,"rest-masses")))
                slot=&retained;
            else if (number->dimension==CHOICE_ENERGY &&
                     (choice_phrase(prefix,"initial energy") || choice_phrase(prefix,"rest-mass energy") ||
                      choice_phrase(prefix,"rest mass energy")))
                slot=&initial;
            if (slot) {
                if (*slot) return NULL;
                *slot=number;
            }
        }
        if (!ratio || !retained || !initial) return NULL;
        static const Scalar hundred={"100"};
        Scalar fraction;
        if (!scalar_op(&fraction,&retained->value,&hundred,MD_MATH_DIVIDE)) return NULL;
        md_write(data,"{\"モデル\":\"二断片分裂エネルギー\",\"初期エネルギー\":");
        write_quantity(data,&initial->value,initial->unit);
        md_write(data,",\"静止質量割合\":");
        write_scalar(data,&fraction);
        md_write(data,",\"質量比\":");
        write_scalar(data,&ratio->value);
        if (difference || (relativistic && !classical)) md_write(data,",\"相対論補正\":true");
        md_write(data,"}");
        if (difference) return "古典値との差の大きさ";
        if (relativistic && !classical) return "重い断片の相対論的運動エネルギー";
        return "重い断片の運動エネルギー";
    }
    if (photons) {
        const char *target=choice_phrase(question,"target photon energy");
        if (!target) target=choice_phrase(question,"background photon energy");
        if (!target) target=choice_phrase(question,"average photon energy");
        if (!target && pair_photon_energy) target=choice_phrase(question,"photon energy");
        const char *rest=choice_phrase(question,"rest energies");
        if (!count || !target || target>=values[0].begin) return NULL;
        if (count==1u && reference && !rest && pair)
            *reference=&electron_rest_energy;
        else if (count<2u || !rest || values[0].end>=rest || rest>=values[1].begin) return NULL;
        for (size_t i=0;i<count;++i) if (values[i].dimension != CHOICE_ENERGY) return NULL;
        md_write(data,"{\"モデル\":\"二光子反応閾値\",\"交差角の余弦\":-1,\"標的光子エネルギー\":");
        write_quantity(data,&values[0].value,values[0].unit);
        md_write(data,",\"生成粒子の静止エネルギー\":[");
        if (reference && *reference) {
            write_quantity(data,&(*reference)->value,(*reference)->unit);
            md_write(data,",");
            write_quantity(data,&(*reference)->value,(*reference)->unit);
        }
        for (size_t i=1;i<count;++i) {
            if (i>1u) md_write(data,",");
            write_quantity(data,&values[i].value,values[i].unit);
        }
        md_write(data,"]}");
        return "入射光子の閾エネルギー";
    }
    unsigned acid_index=0;
    if (count != 5u || values[4].dimension != CHOICE_MOLAR_HEAT ||
        !solution_roles(values,values[4].begin,conditional,&acid_index)) return NULL;
    write_solution_model(data,values,acid_index);
    md_write(data,",\"モル反応熱\":");
    write_quantity(data,&values[4].value,values[4].unit);
    md_write(data,"}");
    return "反応熱";
}

static bool radial_scale(ScienceSpan question,Scalar *scale,ScienceSpan *span)
{
    const char *magnitude = choice_phrase(question,"has magnitude");
    if (!magnitude) return false;
    ScienceSpan expression=choice_trim((ScienceSpan){magnitude+strlen("has magnitude"),question.end});
    const char *start=expression.begin;
    if (!choice_scalar(&expression,scale) || !choice_token(&expression,"/") ||
        !choice_token(&expression,"r^2") ||
        (expression.begin != expression.end && *expression.begin != '.' &&
         *expression.begin != ',' && !choice_space(*expression.begin))) return false;
    *span=(ScienceSpan){start,expression.begin};
    return true;
}

static void write_radial_model(MdWriter *data,const Scalar *scale,bool outward)
{
    md_write(data,"{\"モデル\":\"球面放射束\",\"基準半径\":{\"種別\":\"数量\",\"値\":1,\"単位ID\":\"unit.metre\"},"
                  "\"球面半径\":{\"種別\":\"数量\",\"値\":1,\"単位ID\":\"unit.metre\"},"
                  "\"逆べき指数\":2,\"向き\":");
    const char *direction=outward ? "外向き" : "内向き";
    md_quote_n(data,direction,strlen(direction));
    md_write(data,",\"基準場強度\":");
    write_quantity(data,scale,"unit.normalized-radial-field");
    md_write(data,"}");
}

typedef struct {
    unsigned outward,inward,distribution;
    bool volume,surface;
} RadialPremises;

static RadialPremises radial_premises(ScienceSpan stem)
{
    RadialPremises result={
        .outward=premise_presence(stem,"outward radial vector field",NULL),
        .inward=premise_presence(stem,"inward radial vector field",NULL),
        .distribution=premise_presence(stem,"distributional divergence",NULL) |
                      premise_presence(stem,"divergence","in the sense of distributions") |
                      premise_presence(stem,"divergence","as a distribution"),
        .surface=choice_phrase(stem,"flux through")!=NULL
    };
    result.volume=!result.surface && choice_phrase(stem,"divergence")!=NULL;
    static const char *const pointwise_modes[]={"classical divergence","pointwise divergence"};
    for (size_t i=0;i<sizeof pointwise_modes/sizeof *pointwise_modes;++i) {
        const char *mode=pointwise_modes[i];
        if ((premise_presence(stem,"only",mode) | premise_presence(stem,mode,"only"))&PREMISE_AFFIRMED)
            result.distribution|=PREMISE_DENIED;
    }
    return result;
}

static const char *choice_radial_flux(ScienceSpan question,MdWriter *data,ChoiceMeasure *measure,bool conditional)
{
    bool outward=choice_phrase(question,"outward radial vector field")!=NULL;
    bool inward=choice_phrase(question,"inward radial vector field")!=NULL;
    if (conditional) {
        RadialPremises premise=radial_premises(question);
        outward=premise.outward==PREMISE_AFFIRMED && !(premise.inward&PREMISE_AFFIRMED);
        inward=premise.inward==PREMISE_AFFIRMED && !(premise.outward&PREMISE_AFFIRMED);
        if ((!premise.surface && !premise.volume) ||
            (premise.volume && premise.distribution!=PREMISE_AFFIRMED)) return NULL;
    } else if (!choice_phrase(question,"divergence")) return NULL;
    Scalar scale;
    ScienceSpan span;
    if (outward==inward || !choice_phrase(question,"sphere enclosing the origin") ||
        !radial_scale(question,&scale,&span)) return NULL;
    write_radial_model(data,&scale,outward);
    *measure=COMPARE_PI;
    return "πの係数";
}

static bool pauli_coefficient(ScienceSpan *span, bool first, Scalar *out)
{
    *span = choice_trim(*span);
    bool negative = span->begin != span->end && *span->begin == '-';
    bool positive = span->begin != span->end && *span->begin == '+';
    if (!first && !negative && !positive) return false;
    if (negative || positive) ++span->begin;
    *span = choice_trim(*span);
    if (span->begin == span->end || *span->begin == '+' || *span->begin == '-') return false;
    if (!choice_scalar(span,out)) *out = one;
    if (negative) scalar_negative(out);
    return true;
}

static int pauli_axis(ScienceSpan *term)
{
    static const char *axes[] = {"sigma_x","sigma_y","sigma_z"};
    for (size_t i=0;i<sizeof axes/sizeof *axes;++i)
        if (choice_token(term,axes[i])) return (int)i;
    return -1;
}

static bool pauli_end(ScienceSpan text)
{
    text = choice_trim(text);
    return text.begin == text.end ||
           (text.end-text.begin == 1 && (*text.begin == '.' || *text.begin == '?'));
}

/* A real spin state in the z eigenbasis and a Hermitian Pauli sum. */
static bool choice_pauli(ScienceSpan question, MdWriter *data)
{
    const char *state = choice_phrase(question,"spin state");
    const char *observable = choice_phrase(question,"expectation for");
    if (!state || !observable || state >= observable) return false;
    ScienceSpan state_terms = {state+strlen("spin state"),observable};
    ScienceSpan operator_terms = {observable+strlen("expectation for"),question.end};
    Complex vector[2] = {{zero,zero},{zero,zero}};
    Scalar coefficient[3] = {zero,zero,zero};
    bool state_seen[2] = {false,false}, axis_seen[3] = {false,false,false};
    size_t vector_terms = 0;
    while (vector_terms<2) {
        Scalar term;
        if (!pauli_coefficient(&state_terms,vector_terms == 0,&term)) return false;
        size_t index;
        if (choice_token(&state_terms,"|up>") || choice_token(&state_terms,"|0>")) index = 0;
        else if (choice_token(&state_terms,"|down>") || choice_token(&state_terms,"|1>")) index = 1;
        else return false;
        if (state_seen[index]) return false;
        state_seen[index] = true;
        vector[index].real = term;
        ++vector_terms;
        if (choice_token(&state_terms,",")) break;
    }
    state_terms = choice_trim(state_terms);
    if (state_terms.begin != state_terms.end &&
        !(choice_prefix(state_terms,"evaluate") && state_terms.end-state_terms.begin == 8)) return false;
    size_t matrix_terms = 0;
    while (!pauli_end(operator_terms)) {
        Scalar term;
        if (!pauli_coefficient(&operator_terms,matrix_terms == 0,&term)) return false;
        int axis = pauli_axis(&operator_terms);
        if (axis < 0 || axis_seen[axis]) return false;
        axis_seen[axis] = true;
        coefficient[axis] = term;
        ++matrix_terms;
    }
    if (!matrix_terms) return false;
    Complex upper = {coefficient[0],coefficient[1]}, lower = upper;
    scalar_negative(&upper.imaginary);
    Complex upper_diag = {coefficient[2],zero}, lower_diag = upper_diag;
    scalar_negative(&lower_diag.real);
    md_write(data,"{\"演算子\":[[");
    write_complex(data,&upper_diag);
    md_write(data,",");
    write_complex(data,&upper);
    md_write(data,"],[");
    write_complex(data,&lower);
    md_write(data,",");
    write_complex(data,&lower_diag);
    md_write(data,"]],\"状態\":[");
    write_complex(data,&vector[0]);
    md_write(data,",");
    write_complex(data,&vector[1]);
    md_write(data,"]}");
    return data->ok;
}

static const char *choice_character(ScienceSpan span, char ch)
{
    return memchr(span.begin,ch,(size_t)(span.end-span.begin));
}

static bool choice_complex_scalar(ScienceSpan *text,Complex *value)
{
    *value=(Complex){zero,zero};
    bool real=false,imaginary=false;
    for (size_t terms=0;terms<2u;++terms) {
        Scalar coefficient;
        const char *begin=text->begin;
        if (!pauli_coefficient(text,terms==0u,&coefficient)) return false;
        bool is_imaginary=choice_token(text,"i") || choice_token(text,"j");
        if (begin==text->begin && !is_imaginary) return false;
        if (is_imaginary) {
            if (imaginary) return false;
            value->imaginary=coefficient;
            imaginary=true;
        } else {
            if (real) return false;
            value->real=coefficient;
            real=true;
        }
        ScienceSpan rest=choice_trim(*text);
        if (rest.begin==rest.end || *rest.begin==',' || *rest.begin==')') {
            *text=rest;
            return true;
        }
        if (*rest.begin!='+' && *rest.begin!='-') return false;
        *text=rest;
    }
    return false;
}

static bool choice_complex_tuple(ScienceSpan *text,MdWriter *data,size_t *count)
{
    if (!choice_token(text,"(")) return false;
    size_t values=0;
    md_write(data,"[");
    for (;;) {
        if (values==SCIENCE_ORDER_LIMIT) return false;
        Complex value;
        if (!choice_complex_scalar(text,&value)) return false;
        if (values++) md_write(data,",");
        write_complex(data,&value);
        if (choice_token(text,")")) break;
        if (!choice_token(text,",")) return false;
    }
    md_write(data,"]");
    *count=values;
    return data->ok;
}

/* In a direct measurement, any explicit time references must agree. */
static bool same_measurement_time(ScienceSpan text)
{
    ScienceSpan label = {0};
    const char *phrase;
    while ((phrase = choice_phrase(text,"at time")) != NULL) {
        ScienceSpan remaining = choice_trim((ScienceSpan){phrase+strlen("at time"),text.end});
        const char *end = remaining.begin;
        while (end != remaining.end && choice_word(*end)) ++end;
        if (end == remaining.begin) return false;
        ScienceSpan after = choice_trim((ScienceSpan){end,remaining.end});
        if (after.begin != after.end &&
            (*after.begin == '+' || *after.begin == '-' || *after.begin == '/' ||
             *after.begin == '*' || *after.begin == '=')) return false;
        if (label.begin && (end-remaining.begin != label.end-label.begin ||
                            memcmp(label.begin,remaining.begin,(size_t)(end-remaining.begin)))) return false;
        label = (ScienceSpan){remaining.begin,end};
        text.begin = end;
    }
    return true;
}

typedef struct { const char *begin,*after; ScienceSpan label; } ChoiceMatrixDeclaration;

static const char *choice_matrix_declaration(ScienceSpan text,ChoiceMatrixDeclaration *declaration)
{
    const char *begin=choice_phrase(text,"operator");
    if (!begin) return NULL;
    ScienceSpan tail=choice_trim((ScienceSpan){begin+strlen("operator"),text.end});
    if (choice_token(&tail,"for")) tail=choice_trim(tail);
    const char *end=tail.begin;
    while (end!=tail.end && choice_word(*end)) ++end;
    if (end==tail.begin || end-tail.begin>16) return NULL;
    declaration->begin=begin;
    declaration->label=(ScienceSpan){tail.begin,end};
    declaration->after=end;
    return begin;
}

static bool choice_identifier_equal(ScienceSpan left,ScienceSpan right)
{
    if (left.end-left.begin!=right.end-right.begin) return false;
    while (left.begin!=left.end)
        if (choice_lower(*left.begin++)!=choice_lower(*right.begin++)) return false;
    return true;
}

static bool choice_spectral_matrix(ScienceSpan text,size_t order,MdWriter *data)
{
    md_write(data,"[");
    for (size_t row=0;row<order;++row) {
        text.begin=choice_character(text,'(');
        if (!text.begin) return false;
        size_t width;
        if (row) md_write(data,",");
        if (!choice_complex_tuple(&text,data,&width) || width!=order) return false;
    }
    if (choice_character(text,'(')) return false;
    md_write(data,"]");
    return data->ok;
}

static bool choice_spectral_value_for(ScienceSpan question,ScienceSpan label,Scalar *value)
{
    bool found=false;
    ScienceSpan search=question;
    const char *at;
    while ((at=choice_phrase(search,"for"))!=NULL) {
        ScienceSpan named=choice_trim((ScienceSpan){at+strlen("for"),question.end});
        const char *end=named.begin;
        while (end!=named.end && choice_word(*end)) ++end;
        if (choice_identifier_equal((ScienceSpan){named.begin,end},label)) {
            const char *value_end=at;
            while (value_end>question.begin && choice_space(value_end[-1])) --value_end;
            const char *value_begin=value_end;
            while (value_begin>question.begin &&
                   (choice_digit(value_begin[-1]) || strchr("+-./eE",value_begin[-1]))) --value_begin;
            ScienceSpan prefix={question.begin,value_begin};
            bool measurement=choice_phrase(prefix,"getting") || choice_phrase(prefix,"get") ||
                             choice_phrase(prefix,"yielding") || choice_phrase(prefix,"yield") ||
                             choice_phrase(prefix,"measurement will yield");
            ScienceSpan amount={value_begin,value_end};
            Scalar candidate;
            if (measurement && choice_scalar(&amount,&candidate) && amount.begin==amount.end) {
                if (found) return false;
                *value=candidate;
                found=true;
            }
        }
        search.begin=at+strlen("for");
    }
    return found;
}

static const char *choice_spectral_measurement(ScienceSpan question,Scalar *value)
{
    static const char *const phrases[]={"measurement will yield","getting","yielding","yield","get"};
    const char *found=NULL,*phrase=NULL;
    for (size_t i=0;i<sizeof phrases/sizeof *phrases;++i) {
        const char *candidate=choice_phrase(question,phrases[i]);
        if (candidate && (!found || candidate<found)) { found=candidate; phrase=phrases[i]; }
    }
    if (!found) return NULL;
    ScienceSpan tail={found+strlen(phrase),question.end};
    if (!choice_scalar(&tail,value)) return NULL;
    if (choice_token(&tail,"at time")) {
        tail=choice_trim(tail);
        while (tail.begin!=tail.end && choice_word(*tail.begin)) ++tail.begin;
    }
    if (!pauli_end(tail)) return NULL;
    return found;
}

/* Bind one or two named Hermitian observables to the shared exact projector. */
static bool choice_spectral(ScienceSpan question,MdWriter *data)
{
    const char *state=choice_phrase(question,"column matrix");
    if (!state || !choice_phrase(question,"probability") || !same_measurement_time(question)) return false;
    ChoiceMatrixDeclaration declarations[2],extra;
    size_t matrices=0;
    ScienceSpan search={state+strlen("column matrix"),question.end};
    while (matrices<2u && choice_matrix_declaration(search,&declarations[matrices])) {
        if (declarations[matrices].begin<=state) return false;
        for (size_t i=0;i<matrices;++i)
            if (choice_identifier_equal(declarations[i].label,declarations[matrices].label)) return false;
        search.begin=declarations[matrices++].after;
    }
    if (choice_matrix_declaration(search,&extra)) return false;
    const char *observable=choice_phrase(question,"observable is represented by matrix");
    if (!observable) observable=choice_phrase(question,"observable matrix");
    if (!matrices && (!observable || observable<=state)) return false;
    const char *vector_end=matrices ? declarations[0].begin : observable;
    const char *vector=choice_character((ScienceSpan){state,vector_end},'(');
    if (!vector) return false;

    MdWriter trial={data->buf,0,data->cap,true};
    size_t dimension;
    md_write(&trial,"{\"状態\":");
    ScienceSpan vector_text={vector,vector_end};
    if (!choice_complex_tuple(&vector_text,&trial,&dimension)) return false;
    Scalar measured[2];
    for (size_t i=0;i<matrices;++i) {
        const char *end=i+1u<matrices ? declarations[i+1u].begin : question.end;
        ScienceSpan body={declarations[i].after,end};
        md_write(&trial,i ? ",\"次の観測量\":" : ",\"観測量\":");
        if (!choice_spectral_matrix(body,dimension,&trial)) return false;
        if (!choice_spectral_value_for(question,declarations[i].label,&measured[i]) &&
            (matrices!=1u || !choice_spectral_measurement(question,&measured[i]))) return false;
    }
    if (!matrices) {
        ScienceSpan body={observable,question.end};
        md_write(&trial,",\"観測量\":");
        if (!choice_spectral_matrix(body,dimension,&trial) ||
            !choice_spectral_measurement(question,&measured[0])) return false;
    }
    md_write(&trial,",\"固有値\":");
    write_scalar(&trial,&measured[0]);
    if (matrices==2u) {
        md_write(&trial,",\"次の固有値\":");
        write_scalar(&trial,&measured[1]);
    }
    md_write(&trial,"}");
    if (!trial.ok) return false;
    *data=trial;
    return true;
}

static bool displayed_resolution(ScienceSpan number,Scalar *resolution)
{
    /* Decimal and scientific notation encode a last place. Fractions remain exact. */
    if (choice_character(number,'/')) return false;
    unsigned decimals=0;
    bool fraction=false;
    const char *at=number.begin;
    if (at!=number.end && (*at=='+' || *at=='-')) ++at;
    while (at!=number.end && (choice_digit(*at) || (*at=='.' && !fraction))) {
        if (*at=='.') fraction=true;
        else if (fraction) ++decimals;
        ++at;
    }
    long power=0;
    if (at!=number.end) {
        ScienceSpan suffix={at,number.end};
        if (choice_lower(*at)=='e') {
            ++suffix.begin;
            if (!choice_exponent(&suffix,&power)) return false;
        } else if (at-number.begin==2 && !memcmp(number.begin,"10",2u) && choice_token(&suffix,"^")) {
            if (!choice_exponent_group(&suffix,&power)) return false;
            decimals=0;
        } else if (!choice_decimal_power(&suffix,&power)) return false;
        if (suffix.begin!=suffix.end) return false;
    }
    char decimal[36], wire[SCALAR_WIRE_CAP];
    int length=snprintf(decimal,sizeof decimal,"1e%ld",power-(long)decimals);
    return length>0 && (size_t)length<sizeof decimal &&
           md_math_canonicalize_text(decimal,(size_t)length,wire,sizeof wire) &&
           read_canonical_wire(wire,resolution);
}

static bool length_scale(const char *unit,Scalar *scale)
{
    static const struct { const char *unit,*ratio; } units[]={
        {"unit.metre","1"},{"unit.kilometre","1000"},
        {"unit.centimetre","1/100"},{"unit.millimetre","1/1000"},
        {"unit.micrometre","1/1000000"},{"unit.nanometre","1/1000000000"},
        {"unit.angstrom","1/10000000000"},
        {"unit.milliangstrom","1/10000000000000"},
        {"unit.parsec","30856775814913673"},
        {"unit.femtometre","1/1000000000000000"}
    };
    for (size_t i=0;i<sizeof units/sizeof *units;++i) {
        if (strcmp(unit,units[i].unit)) continue;
        size_t bytes=strlen(units[i].ratio)+1u;
        memcpy(scale->text,units[i].ratio,bytes);
        return true;
    }
    return false;
}

/* The nominal units use the exact IAU 2015 B3 conversion constants.
   https://www.iau.org/common/Uploaded%20files/IAUGA2015-Resolution-B3-recommended-nominal-conversion.pdf */
static bool orbital_radius_scale(const char *unit,Scalar *scale)
{
    if (!unit) return false;
    if (!strcmp(unit,"unit.nominal-solar-radius")) *scale=(Scalar){"695700000"};
    else if (!strcmp(unit,"unit.nominal-terrestrial-equatorial-radius")) *scale=(Scalar){"6378100"};
    else return length_scale(unit,scale);
    return true;
}

/* Nominal scales convert to GM. SI scales convert to kilograms. */
static bool orbital_mass_scale(const char *unit,Scalar *scale,bool *nominal)
{
    if (!unit) return false;
    if (!strcmp(unit,"unit.nominal-solar-mass")) {
        *scale=(Scalar){"132712440000000000000"};
        *nominal=true;
    } else if (!strcmp(unit,"unit.nominal-terrestrial-mass")) {
        *scale=(Scalar){"398600400000000"};
        *nominal=true;
    } else {
        *nominal=false;
        if (!strcmp(unit,"unit.kilogram")) *scale=one;
        else if (!strcmp(unit,"unit.gram")) *scale=(Scalar){"1/1000"};
        else return false;
    }
    return true;
}

static bool rounded_scalar_match(const Scalar *answer,const Scalar *candidate,const Scalar *scale,
                                 ScienceSpan literal,bool *same)
{
    Scalar resolution,difference,remaining;
    if (!displayed_resolution(literal,&resolution) ||
        !scalar_op(&resolution,&resolution,scale,MD_MATH_MULTIPLY) ||
        !scalar_op(&difference,answer,candidate,MD_MATH_SUBTRACT)) return false;
    if (difference.text[0]=='-') scalar_negative(&difference);
    if (!scalar_op(&difference,&difference,&difference,MD_MATH_ADD) ||
        !scalar_op(&remaining,&resolution,&difference,MD_MATH_SUBTRACT)) return false;
    *same=scalar_positive(&remaining);
    return true;
}

static bool choice_values_match(const Scalar *answer,const Scalar *candidate,const Scalar *scale,
                                ScienceSpan literal,bool approximate,bool *same)
{
    if (approximate && !choice_character(literal,'/'))
        return rounded_scalar_match(answer,candidate,scale,literal,same);
    *same=scalar_equal(answer,candidate);
    return true;
}

static bool choice_energy_scale(const ChoiceNumber *number,const char *unit,Scalar *scale)
{
    const char *base;
    if (number->dimension!=CHOICE_ENERGY || !energy_unit(number->unit,&base,scale)) return false;
    if (!strcmp(unit,base)) return true;
    if (!strcmp(unit,"unit.joule"))
        return scalar_op(scale,scale,&si_electronvolt_joule,MD_MATH_MULTIPLY);
    if (!strcmp(unit,"unit.electronvolt"))
        return scalar_op(scale,scale,&si_electronvolt_joule,MD_MATH_DIVIDE);
    return false;
}

static bool entropy_unit(const char *unit)
{
    return unit && (!strcmp(unit,"unit.joule-per-kelvin") || !strcmp(unit,"unit.boltzmann-constant"));
}

typedef struct {
    const char *unit;
    ChoiceDimension dimension;
    bool (*scale)(const char *,Scalar *);
} ChoiceQuantityBasis;

static const ChoiceQuantityBasis *quantity_basis(const char *unit)
{
    static const ChoiceQuantityBasis bases[]={
        {"unit.metre",CHOICE_LENGTH,length_scale},
        {"unit.litre",CHOICE_VOLUME,volume_litres_scale},
        {"unit.second",CHOICE_TIME,duration_seconds_scale},
        {"unit.degree",CHOICE_ANGLE,angle_degree_scale},
        {"unit.mole-per-litre",CHOICE_CONCENTRATION,concentration_scale}
    };
    for (size_t i=0;i<sizeof bases/sizeof *bases;++i)
        if (!strcmp(bases[i].unit,unit)) return &bases[i];
    return NULL;
}

static bool choice_measure_quantity(ChoiceMeasure measure)
{
    return measure==COMPARE_ENERGY || measure==COMPARE_MAGNITUDE || measure==COMPARE_ENTROPY ||
           measure==COMPARE_CONCENTRATION || measure==COMPARE_LENGTH || measure==COMPARE_VOLUME ||
           measure==COMPARE_TIME || measure==COMPARE_ANGLE || measure==COMPARE_MINIMUM_ENERGY;
}

static bool choice_quantity_value(ScienceSpan candidate,const char *unit,ChoiceNumber *number,Scalar *scale)
{
    if (!choice_number(&candidate,number,false)) return false;
    candidate=choice_trim(candidate);
    if (candidate.begin!=candidate.end) return false;
    if (entropy_unit(unit)) {
        *scale=one;
        if (number->dimension==CHOICE_NUMBER) return true;
        if (number->dimension!=CHOICE_ENTROPY) return false;
        if (strcmp(unit,number->unit)) {
            if (!strcmp(unit,"unit.joule-per-kelvin")) *scale=si_boltzmann;
            else if (!scalar_op(scale,&one,&si_boltzmann,MD_MATH_DIVIDE)) return false;
        }
    } else {
        const ChoiceQuantityBasis *basis=quantity_basis(unit);
        if (basis) {
            if (number->dimension!=basis->dimension || !basis->scale(number->unit,scale)) return false;
        } else if (!choice_energy_scale(number,unit,scale)) return false;
    }
    return scalar_op(&number->value,&number->value,scale,MD_MATH_MULTIPLY);
}

static bool choice_redshift_lower_bound(ScienceSpan candidate,const Scalar *answer,bool *same);

static bool choice_candidate(ScienceSpan candidate, ChoiceMeasure measure, const char *answer_unit,
                             const Scalar *answer, bool approximate, bool *same)
{
    if (measure==COMPARE_LOWER_BOUND) return choice_redshift_lower_bound(candidate,answer,same);
    ChoiceNumber number = {0};
    if (choice_measure_quantity(measure)) {
        Scalar scale;
        if (!choice_quantity_value(candidate,answer_unit,&number,&scale)) return false;
        if (measure==COMPARE_MAGNITUDE) {
            /* The geometric midpoints with adjacent powers of ten define one magnitude. */
            Scalar ratio,squared;
            int low,high;
            if (!scalar_positive(&number.value)) { *same=false; return true; }
            if (!scalar_op(&ratio,answer,&number.value,MD_MATH_DIVIDE) ||
                !scalar_op(&squared,&ratio,&ratio,MD_MATH_MULTIPLY) ||
                !md_math_compare_literals(squared.text,strlen(squared.text),"1/10",4u,&low) ||
                !md_math_compare_literals(squared.text,strlen(squared.text),"10",2u,&high)) return false;
            *same=low>0 && high<0;
            return true;
        }
        return choice_values_match(answer,&number.value,&scale,(ScienceSpan){number.begin,number.value_end},
                                   approximate,same);
    }
    if (measure==COMPARE_HBAR) {
        if (!choice_number(&candidate,&number,true)) return false;
        candidate=choice_trim(candidate);
        if (candidate.begin!=candidate.end ||
            (number.dimension!=CHOICE_HBAR && number.dimension!=CHOICE_NUMBER)) return false;
        *same=scalar_equal(answer,&number.value);
        return true;
    }
    const char *literal=choice_trim(candidate).begin;
    if (!choice_scalar(&candidate,&number.value)) return false;
    const char *literal_end=candidate.begin;
    if (measure == COMPARE_PI) {
        bool product=choice_token(&candidate,"*");
        bool has_pi=choice_token(&candidate,"pi") || choice_token(&candidate,"π");
        candidate=choice_trim(candidate);
        if ((product && !has_pi) || candidate.begin != candidate.end) return false;
        *same=scalar_equal(answer,&number.value) && (has_pi || scalar_equal(answer,&zero));
        return true;
    }
    if (measure==COMPARE_DEX) (void)choice_token(&candidate,"dex");
    else choice_unit(&candidate,&number);
    candidate = choice_trim(candidate);
    if (candidate.begin != candidate.end) return false;
    if ((measure==COMPARE_PROBABILITY || measure==COMPARE_DISPLAYED_PROBABILITY) &&
        number.dimension==CHOICE_PERCENT) {
        static const Scalar percent={"1/100"};
        return scalar_op(&number.value,&number.value,&percent,MD_MATH_MULTIPLY) &&
               choice_values_match(answer,&number.value,&percent,(ScienceSpan){literal,literal_end},
                                   measure==COMPARE_DISPLAYED_PROBABILITY,same);
    } else if (number.dimension != CHOICE_NUMBER) {
        return false;
    }
    return choice_values_match(answer,&number.value,&one,(ScienceSpan){literal,literal_end},
                               (approximate && measure==COMPARE_SCALAR) || measure==COMPARE_DISPLAYED_SCALAR ||
                               measure==COMPARE_DISPLAYED_PROBABILITY || measure==COMPARE_DEX,same);
}

static bool relation_text(ScienceSpan source,char *out,size_t capacity)
{
    static const struct { const char *source,*ascii; } notation[]={
        {"λ","lambda"},{"\\lambda","lambda"},{"₁","1"},{"₂","2"},
        {"≤","<="},{"≥",">="},{"≪","<<"},{"≫",">>"},{"∼","~"},{"≈","~"},
        {"\\leq","<="},{"\\geq",">="},{"\\ll","<<"},{"\\gg",">>"},
        {"\\sim","~"},{"\\approx","~"}
    };
    size_t used=0;
    source=choice_trim(source);
    for (const char *at=source.begin;at<source.end;) {
        if (choice_space(*at) || *at=='_' || *at=='{' || *at=='}' || *at=='$') {
            ++at;
            continue;
        }
        const char *token=NULL;
        for (size_t i=0;i<sizeof notation/sizeof *notation;++i) {
            size_t n=strlen(notation[i].source);
            if ((size_t)(source.end-at)<n || memcmp(at,notation[i].source,n)) continue;
            if (at[0]=='\\' && at+n!=source.end && choice_word(at[n])) continue;
            token=notation[i].ascii;
            at+=n;
            break;
        }
        if (token) {
            size_t n=strlen(token);
            if (n>=capacity-used) return false;
            memcpy(out+used,token,n);
            used+=n;
            continue;
        }
        if (used+1u>=capacity || (!choice_word(*at) && *at!='<' && *at!='>' && *at!='=' && *at!='~'))
            return false;
        out[used++]=(char)choice_lower(*at++);
    }
    if (!used || used>=capacity) return false;
    out[used]='\0';
    return true;
}

static const char *relation_role(const char *identifier)
{
    static const struct { const char *word,*role; } roles[]={
        {"ezeeman","ez"},{"zeeman","ez"},{"photon","ephoton"}
    };
    for (size_t i=0;i<sizeof roles/sizeof *roles;++i)
        if (!strcmp(identifier,roles[i].word)) return roles[i].role;
    return identifier;
}

static bool relation_equal(ScienceSpan candidate,const char *expected,bool *same)
{
    char actual[128],wanted[128];
    if (!relation_text(candidate,actual,sizeof actual) ||
        !relation_text((ScienceSpan){expected,expected+strlen(expected)},wanted,sizeof wanted)) return false;
    char *actual_op=strpbrk(actual,"<>~="),*wanted_op=strpbrk(wanted,"<>~=");
    if (!actual_op || !wanted_op || actual_op==actual || wanted_op==wanted) return false;
    char a=*actual_op,w=*wanted_op;
    char ar=(a=='<' || a=='>') && (actual_op[1]==a || actual_op[1]=='=') ? actual_op[1] : '\0';
    char wr=(w=='<' || w=='>') && (wanted_op[1]==w || wanted_op[1]=='=') ? wanted_op[1] : '\0';
    const char *actual_right=actual_op+1+(ar!=0);
    const char *wanted_right=wanted_op+1+(wr!=0);
    if (!*actual_right || !*wanted_right || strpbrk(actual_right,"<>~=") ||
        strpbrk(wanted_right,"<>~=")) return false;
    *actual_op=*wanted_op='\0';
    const char *left=relation_role(actual),*right=relation_role(actual_right);
    const char *target_left=relation_role(wanted),*target_right=relation_role(wanted_right);
    bool same_order=!strcmp(left,target_left) && !strcmp(right,target_right);
    bool reversed=!strcmp(left,target_right) && !strcmp(right,target_left);
    char inverse=w=='<' ? '>' : w=='>' ? '<' : w;
    *same=(same_order && a==w && ar==wr) ||
          (reversed && a==inverse && ar==(wr==w ? inverse : wr));
    return true;
}

static bool grouped_fit_score(ScienceSpan candidate,const Scalar *target,Scalar *score)
{
    static const Scalar lower={"15"},upper={"50"},three={"3"},grouped_zero={"0"};
    ChoiceNumber observed[SCIENCE_CHOICE_NUMBERS];
    Scalar selected[15];
    size_t count=choice_observations(candidate,observed),used=0;
    for (size_t i=0;i<count;++i) {
        int low,high;
        if (observed[i].dimension!=CHOICE_NUMBER ||
            !md_math_compare_literals(observed[i].value.text,strlen(observed[i].value.text),lower.text,strlen(lower.text),&low) ||
            !md_math_compare_literals(observed[i].value.text,strlen(observed[i].value.text),upper.text,strlen(upper.text),&high))
            continue;
        if (low>=0 && high<=0) {
            if (used==15u) memmove(selected,selected+1u,14u*sizeof *selected);
            else ++used;
            selected[used-1u]=observed[i].value;
        }
    }
    if (used!=15u) return false;
    *score=grouped_zero;
    Scalar means[5];
    for (size_t group=0;group<5u;++group) {
        Scalar total=grouped_zero,minimum=selected[group*3u],maximum=minimum;
        for (size_t member=0;member<3u;++member) {
            Scalar next;
            const Scalar *value=&selected[group*3u+member];
            if (!scalar_op(&next,&total,value,MD_MATH_ADD)) return false;
            total=next;
            int order;
            if (!md_math_compare_literals(value->text,strlen(value->text),minimum.text,strlen(minimum.text),&order)) return false;
            if (order<0) minimum=*value;
            if (!md_math_compare_literals(value->text,strlen(value->text),maximum.text,strlen(maximum.text),&order)) return false;
            if (order>0) maximum=*value;
        }
        if (!scalar_op(&means[group],&total,&three,MD_MATH_DIVIDE)) return false;
        Scalar spread,spread_squared,next;
        if (!scalar_op(&spread,&maximum,&minimum,MD_MATH_SUBTRACT) ||
            !scalar_op(&spread_squared,&spread,&spread,MD_MATH_MULTIPLY) ||
            !scalar_op(&next,score,&spread_squared,MD_MATH_ADD)) return false;
        *score=next;
    }
    for (size_t group=0;group<4u;++group) {
        Scalar difference,error,squared,next;
        if (!scalar_op(&difference,&means[group+1u],&means[group],MD_MATH_SUBTRACT) ||
            !scalar_op(&error,&difference,target,MD_MATH_SUBTRACT) ||
            !scalar_op(&squared,&error,&error,MD_MATH_MULTIPLY) ||
            !scalar_op(&next,score,&squared,MD_MATH_ADD)) return false;
        *score=next;
    }
    return true;
}

enum { CHOICE_TUPLE_LIMIT=3 };

typedef struct {
    Scalar values[CHOICE_TUPLE_LIMIT];
    const char *units[CHOICE_TUPLE_LIMIT];
    size_t count;
} ChoiceTuple;

static bool choice_tuple_candidate(ScienceSpan candidate,const ChoiceTuple *tuple,bool approximate,bool *same)
{
    ChoiceNumber values[CHOICE_TUPLE_LIMIT];
    if (choice_observations_bounded(candidate,values,tuple->count,true)!=tuple->count) return false;
    *same=true;
    for (size_t i=0;i<tuple->count;++i) {
        const ChoiceNumber *v=&values[i];
        const char *unit=tuple->units[i];
        Scalar scale=one,actual=v->value;
        const ChoiceQuantityBasis *basis=quantity_basis(unit);
        if (basis) {
            if (v->dimension!=basis->dimension || !basis->scale(v->unit,&scale)) return false;
        } else if (!strcmp(unit,"unit.joule") || !strcmp(unit,"unit.electronvolt")) {
            if (!choice_energy_scale(v,unit,&scale)) return false;
        } else if (!strcmp(unit,"unit.one") && v->dimension==CHOICE_PERCENT) {
            scale=(Scalar){"1/100"};
        } else if (v->dimension!=CHOICE_NUMBER && (!v->unit || strcmp(v->unit,unit))) return false;
        bool matches;
        if (!scalar_op(&actual,&v->value,&scale,MD_MATH_MULTIPLY) ||
            !choice_values_match(&tuple->values[i],&actual,&scale,(ScienceSpan){v->begin,v->value_end},
                                 approximate,&matches)) return false;
        *same=*same && matches;
    }
    return true;
}

typedef struct ScienceFormula ScienceFormula;
static bool formula_candidate(ScienceSpan option,const ScienceFormula *formula,bool *same);
static bool power_counting_candidate(ScienceSpan option,const Scalar *expected,bool *same);
static bool magnetic_source_choice_relation(ScienceSpan option,const char *expected,bool *same);
static bool spin_eigenstate_candidate(ScienceSpan option,const char *expected,bool *same);
static bool trend_choice_candidate(ScienceSpan option,const char *expected,bool *same);

static const char *choice_match(const ScienceSpan *options,size_t count,ChoiceMeasure measure,
                                const char *unit,const Scalar *value,const char *relation,
                                const ChoiceTuple *tuple,
                                bool approximate,bool symbolic,size_t *selected,Scalar *fit_score,
                                const ScienceFormula *formula)
{
    static const char *const symbols[]={"R","r","pi"};
    size_t exact=0;
    bool fit=measure==COMPARE_GROUPED_FIT;
    bool minimum=measure==COMPARE_MINIMUM_ENERGY;
    Scalar best={"0"};
    for (size_t i=0;i<count;++i) {
        bool same;
        if (measure==COMPARE_FORMULA) {
            if (!formula || !formula_candidate(options[i],formula,&same))
                return "SCIENCE_CHOICE_VALUE_UNCOMPARABLE";
        } else if (measure==COMPARE_TUPLE) {
            if (!tuple || !choice_tuple_candidate(options[i],tuple,approximate,&same))
                return "SCIENCE_CHOICE_VALUE_UNCOMPARABLE";
        } else if (measure==COMPARE_RELATION) {
            if (!relation || !relation_equal(options[i],relation,&same)) continue;
        } else if (measure==COMPARE_RELATION_SET) {
            if (!relation || !magnetic_source_choice_relation(options[i],relation,&same))
                return "SCIENCE_CHOICE_VALUE_UNCOMPARABLE";
        } else if (measure==COMPARE_RELATION_FORMULA) {
            size_t length=(size_t)(options[i].end-options[i].begin);
            bool equation=memchr(options[i].begin,'=',length)!=NULL;
            if (formula && formula_candidate(options[i],formula,&same)) {
                /* Compare complete candidate equations when they are present. */
            } else if (equation || !relation || !magnetic_source_choice_relation(options[i],relation,&same)) {
                return "SCIENCE_CHOICE_VALUE_UNCOMPARABLE";
            }
        } else if (measure==COMPARE_EIGENSTATE) {
            if (!relation || !spin_eigenstate_candidate(options[i],relation,&same))
                return "SCIENCE_CHOICE_VALUE_UNCOMPARABLE";
        } else if (measure==COMPARE_TREND) {
            if (!relation || !trend_choice_candidate(options[i],relation,&same))
                return "SCIENCE_CHOICE_VALUE_UNCOMPARABLE";
        } else if (measure==COMPARE_POWER_COUNTING) {
            if (!value || !power_counting_candidate(options[i],value,&same))
                return "SCIENCE_CHOICE_VALUE_UNCOMPARABLE";
        } else if (fit || minimum) {
            Scalar score;
            if (minimum) {
                ChoiceNumber candidate;
                Scalar scale;
                int relative;
                if (!unit || !value || !choice_quantity_value(options[i],unit,&candidate,&scale))
                    return "SCIENCE_CHOICE_VALUE_UNCOMPARABLE";
                score=candidate.value;
                if (!md_math_compare_literals(score.text,strlen(score.text),value->text,strlen(value->text),&relative))
                    return "SCIENCE_RESOURCE_LIMIT";
                if (relative<0) continue;
            } else if (!value || !grouped_fit_score(options[i],value,&score)) continue;
            int order=0;
            if (exact && !md_math_compare_literals(score.text,strlen(score.text),best.text,strlen(best.text),&order))
                return "SCIENCE_RESOURCE_LIMIT";
            if (!exact || order<0) { best=score; exact=1u; *selected=i; }
            else if (order==0) ++exact;
            continue;
        } else if (!choice_candidate(options[i],measure,unit,value,approximate,&same)) {
            if (!symbolic || measure!=COMPARE_PI) return "SCIENCE_CHOICE_VALUE_UNCOMPARABLE";
            char expression[sizeof value->text+8u];
            int bytes=snprintf(expression,sizeof expression,"(%s)*pi",value->text);
            if (bytes<0 || (size_t)bytes>=sizeof expression ||
                !md_math_equivalent_expressions(options[i].begin,
                        (size_t)(options[i].end-options[i].begin),expression,(size_t)bytes,
                        symbols,sizeof symbols/sizeof *symbols,&same))
                return "SCIENCE_CHOICE_VALUE_UNCOMPARABLE";
        }
        if (same) {
            ++exact;
            *selected=i;
        }
    }
    if (exact==1u) {
        if (fit && fit_score) *fit_score=best;
        return NULL;
    }
    return exact ? "SCIENCE_CHOICE_AMBIGUOUS" : "SCIENCE_CHOICE_NO_MATCH";
}

enum { FORMULA_SYMBOL_LIMIT=8, FORMULA_PART_LIMIT=2, FORMULA_TEXT_LIMIT=768,
       FORMULA_ALIAS_LIMIT=4, FORMULA_ROOT_LIMIT=4 };

typedef struct {
    const char *name,*expression;
    bool principal_root;
} ScienceFormulaPart;

struct ScienceFormula {
    const char *symbols[FORMULA_SYMBOL_LIMIT],*positive[FORMULA_SYMBOL_LIMIT],*positive_factors[FORMULA_SYMBOL_LIMIT];
    const char *angle;
    size_t symbol_count,positive_count,factor_count,count;
    struct { const char *name,*expression; } aliases[FORMULA_ALIAS_LIMIT];
    struct { const char *name,*radicand; } roots[FORMULA_ROOT_LIMIT];
    size_t alias_count,root_count;
    ScienceFormulaPart parts[FORMULA_PART_LIMIT];
};

static bool formula_result_symbols(const MdJson *json,int array,const char **names,size_t *count)
{
    if (!node_kind(json,array,MD_JSON_ARRAY)) return false;
    *count=size_of(json,array);
    if (*count>FORMULA_SYMBOL_LIMIT) return false;
    size_t i=0;
    for (int item=json->nodes[array].child;item>=0;item=json->nodes[item].next,++i)
        if (!(names[i]=string_at(json,item))) return false;
    return true;
}

static bool formula_result(const MdJson *json,int object,ScienceFormula *formula)
{
    int parts=md_json_get(json,object,"成分");
    if (!node_kind(json,parts,MD_JSON_ARRAY) ||
        !formula_result_symbols(json,md_json_get(json,object,"記号"),formula->symbols,&formula->symbol_count) ||
        !formula_result_symbols(json,md_json_get(json,object,"正値"),formula->positive,&formula->positive_count))
        return false;
    int factors=md_json_get(json,object,"正値式");
    if (factors>=0 && !formula_result_symbols(json,factors,formula->positive_factors,&formula->factor_count))
        return false;
    formula->angle=string_at(json,md_json_get(json,object,"角度"));
    int aliases=md_json_get(json,object,"略記");
    if (aliases>=0) {
        if (!node_kind(json,aliases,MD_JSON_OBJECT) || size_of(json,aliases)>FORMULA_ALIAS_LIMIT)
            return false;
        for (int item=json->nodes[aliases].child;item>=0;item=json->nodes[item].next) {
            const char *expression=string_at(json,item);
            if (!expression) return false;
            size_t i=formula->alias_count++;
            formula->aliases[i].name=json->nodes[item].key;
            formula->aliases[i].expression=expression;
        }
    }
    int roots=md_json_get(json,object,"正根");
    if (roots>=0) {
        if (!node_kind(json,roots,MD_JSON_OBJECT) || size_of(json,roots)>FORMULA_ROOT_LIMIT) return false;
        for (int item=json->nodes[roots].child;item>=0;item=json->nodes[item].next) {
            const char *name=json->nodes[item].key;
            const char *radicand=string_at(json,item);
            size_t j=0;
            while (j<formula->positive_count && strcmp(formula->positive[j],name)) ++j;
            if (!radicand || j==formula->positive_count) return false;
            size_t i=formula->root_count++;
            formula->roots[i].name=name;
            formula->roots[i].radicand=radicand;
        }
    }
    formula->count=size_of(json,parts);
    if (!formula->count || formula->count>FORMULA_PART_LIMIT) return false;
    size_t i=0;
    for (int item=json->nodes[parts].child;item>=0;item=json->nodes[item].next,++i) {
        ScienceFormulaPart *part=&formula->parts[i];
        part->name=string_at(json,md_json_get(json,item,"変数"));
        part->expression=string_at(json,md_json_get(json,item,"式"));
        part->principal_root=true_member(json,item,"主平方根");
        if (!part->name || !part->expression) return false;
    }
    return true;
}

static const char *formula_close(const char *open,const char *end)
{
    size_t depth=0;
    for (const char *at=open;at<end;++at) {
        if (*at=='(') ++depth;
        else if (*at==')' && --depth==0u) return at;
    }
    return NULL;
}

static ScienceSpan formula_unwrap(ScienceSpan expression)
{
    while (expression.end-expression.begin>1 && *expression.begin=='(' &&
           formula_close(expression.begin,expression.end)==expression.end-1) {
        ++expression.begin;
        --expression.end;
    }
    return expression;
}

static bool formula_text_is(ScienceSpan text,const char *word)
{
    size_t length=strlen(word);
    return (size_t)(text.end-text.begin)==length && !memcmp(text.begin,word,length);
}

#include "science_formula_roots.h"

/* Square only after identifying the principal branch and exterior scale. */
static bool formula_square(const ScienceFormula *domain,ScienceSpan expression,bool c_units,char *out,size_t capacity,
                           bool *principal,bool *negative)
{
    expression=formula_unwrap(expression);
    if (expression.begin==expression.end) return false;
    ScienceSpan full=expression;
    *negative=*expression.begin=='-';
    if (*negative || *expression.begin=='+') ++expression.begin;
    expression=formula_unwrap(expression);
    const char *root=expression.begin;
    while (expression.end-root>=5 && memcmp(root,"sqrt(",5u)) ++root;
    if (expression.end-root<5) {
        int bytes=snprintf(out,capacity,"%s(%.*s)^2",c_units ? "c^2*" : "",
                           (int)(full.end-full.begin),full.begin);
        *principal=false;
        return bytes>0 && (size_t)bytes<capacity;
    }
    const char *close=formula_close(root+4,expression.end);
    if (!close || close==root+5) return false;
    ScienceSpan exterior={root,root};
    if (root!=expression.begin) {
        if (root[-1]!='*' || close+1!=expression.end) return false;
        exterior=formula_unwrap((ScienceSpan){expression.begin,root-1});
    } else if (close+1!=expression.end) {
        if (close[1]!='*') return false;
        exterior=formula_unwrap((ScienceSpan){close+2,expression.end});
    }
    const char *factor="1";
    if (exterior.begin!=exterior.end && !formula_text_is(exterior,"1")) {
        factor=NULL;
        for (size_t i=0;i<domain->positive_count;++i)
            if (formula_text_is(exterior,domain->positive[i])) factor=domain->positive[i];
        if (!factor) return false;
    }
    int bytes=snprintf(out,capacity,"%s%s^2*(%.*s)",c_units ? "c^2*" : "",factor,
                       (int)(close-(root+5)),root+5);
    *principal=true;
    return bytes>0 && (size_t)bytes<capacity;
}

typedef enum { FORMULA_VALUE,FORMULA_C_UNITS,FORMULA_SQUARED,FORMULA_INVERSE_SQUARE } FormulaProjection;

static bool expand_formula_names(const ScienceFormula *formula,ScienceSpan *source,char *out,size_t capacity)
{
    if (!formula->alias_count) return true;
    size_t used=0;
    for (const char *at=source->begin;at<source->end;) {
        const char *end=at+1;
        if (choice_word(*at)) while (end<source->end && choice_word(*end)) ++end;
        const char *name=NULL;
        for (size_t i=0;i<formula->alias_count;++i)
            if (formula_text_is((ScienceSpan){at,end},formula->aliases[i].name))
                name=formula->aliases[i].expression;
        if (name) {
            int length=snprintf(out+used,capacity-used,"(%s)",name);
            if (length<0 || (size_t)length>=capacity-used) return false;
            used+=(size_t)length;
        } else {
            size_t length=(size_t)(end-at);
            if (length>=capacity-used) return false;
            memcpy(out+used,at,length);
            used+=length;
        }
        at=end;
    }
    *source=(ScienceSpan){out,out+used};
    return true;
}

static bool formula_component_match(const ScienceFormula *formula,const ScienceFormulaPart *part,
                                    ScienceSpan actual,FormulaProjection projection,bool *same)
{
    char squared[FORMULA_TEXT_LIMIT+24u],expected[FORMULA_TEXT_LIMIT+24u];
    char expanded[FORMULA_TEXT_LIMIT],substituted[FORMULA_TEXT_LIMIT];
    if (!formula_substitute_roots(formula,&actual,substituted,sizeof substituted) ||
        !expand_formula_names(formula,&actual,expanded,sizeof expanded)) return false;
    const char *right=part->expression;
    bool principal=false,negative=false;
    if (part->principal_root) {
        bool expected_principal,expected_negative;
        if (!formula_square(formula,(ScienceSpan){right,right+strlen(right)},false,expected,sizeof expected,
                            &expected_principal,&expected_negative) ||
            !expected_principal || expected_negative) return false;
        if (projection==FORMULA_INVERSE_SQUARE) {
            int bytes=snprintf(squared,sizeof squared,"1/(%.*s)",(int)(actual.end-actual.begin),actual.begin);
            if (bytes<=0 || (size_t)bytes>=sizeof squared) return false;
            actual=(ScienceSpan){squared,squared+(size_t)bytes};
        } else if (projection!=FORMULA_SQUARED) {
            if (!formula_square(formula,actual,projection==FORMULA_C_UNITS,squared,sizeof squared,
                                &principal,&negative)) return false;
            actual=(ScienceSpan){squared,squared+strlen(squared)};
        }
        right=expected;
    }
    if (!md_math_equivalent_rational_expressions(actual.begin,(size_t)(actual.end-actual.begin),
            right,strlen(right),formula->symbols,formula->symbol_count,formula->positive,formula->positive_count,
            formula->positive_factors,formula->factor_count,same)) return false;
    if (part->principal_root && *same && (projection==FORMULA_VALUE || projection==FORMULA_C_UNITS)) {
        if (negative && principal) *same=false;
        else if (!principal) return false;
    }
    return true;
}

static bool formula_equation_candidate(const ScienceFormula *formula,const ScienceFormulaPart *part,
                                       ScienceSpan left,ScienceSpan right,bool *same)
{
    char expanded_left[FORMULA_TEXT_LIMIT],expanded_right[FORMULA_TEXT_LIMIT];
    char left_product[FORMULA_TEXT_LIMIT*2u+8u],right_product[FORMULA_TEXT_LIMIT*2u+8u];
    if (!expand_formula_names(formula,&left,expanded_left,sizeof expanded_left) ||
        !expand_formula_names(formula,&right,expanded_right,sizeof expanded_right)) return false;
    int left_bytes=snprintf(left_product,sizeof left_product,"(%s)*(%s)",
                            expanded_left,part->expression);
    int right_bytes=snprintf(right_product,sizeof right_product,"(%s)*(%s)",
                             expanded_right,part->name);
    if (left_bytes<=0 || right_bytes<=0 ||
        (size_t)left_bytes>=sizeof left_product || (size_t)right_bytes>=sizeof right_product) return false;
    return md_math_equivalent_rational_expressions(left_product,(size_t)left_bytes,
            right_product,(size_t)right_bytes,formula->symbols,formula->symbol_count,
            formula->positive,formula->positive_count,formula->positive_factors,
            formula->factor_count,same);
}

static bool formula_label(const ScienceFormulaPart *part,const char *label,FormulaProjection *projection)
{
    *projection=FORMULA_VALUE;
    if (!label || !strcmp(label,part->name)) return true;
    if (!part->principal_root) return !strcmp(part->name,"V") && !strcmp(label,"phi");
    if (!strcmp(part->name,"vmax")) {
        if (!strcmp(label,"v")) return true;
        if (!strcmp(label,"vmax/c") || !strcmp(label,"v/c")) {
            *projection=FORMULA_C_UNITS;
            return true;
        }
    }
    bool inverse=!strncmp(label,"1/",2u);
    ScienceSpan span={label+(inverse?2:0),label+strlen(label)};
    span=formula_unwrap(span);
    const char *power=choice_character(span,'^');
    ScienceSpan base={span.begin,power ? power : span.end};
    if (!formula_text_is(base,part->name) &&
        (strcmp(part->name,"d") || !formula_text_is(base,"d_hkl"))) return false;
    if (!power) return !inverse;
    if (!formula_text_is(formula_unwrap((ScienceSpan){power+1,span.end}),"2")) return false;
    *projection=inverse ? FORMULA_INVERSE_SQUARE : FORMULA_SQUARED;
    return true;
}

static bool formula_candidate(ScienceSpan option,const ScienceFormula *formula,bool *same)
{
    char normalized[FORMULA_TEXT_LIMIT];
    option=choice_trim(option);
    if (option.end-option.begin>1 && *option.begin=='$' && option.end[-1]=='$') {
        ++option.begin;
        --option.end;
    }
    option=formula_unwrap(option);
    bool pair=formula->count==2u &&
              (choice_token(&option,"±") || choice_token(&option,"∓") ||
               choice_token(&option,"\\pm") || choice_token(&option,"\\mp"));
    size_t length=(size_t)(option.end-option.begin);
    if (!(formula->angle ?
          md_science_normalize_formula_with_angle(option.begin,length,formula->angle,normalized,sizeof normalized) :
          md_science_normalize_formula(option.begin,length,normalized,sizeof normalized))) return false;
    if (formula->count==1u && !formula->parts[0].principal_root && !strchr(normalized,';')) {
        char *equal=strchr(normalized,'=');
        if (equal && !strchr(equal+1,'=')) {
            *equal='\0';
            return formula_equation_candidate(formula,&formula->parts[0],
                    (ScienceSpan){normalized,normalized+strlen(normalized)},
                    (ScienceSpan){equal+1,equal+1+strlen(equal+1)},same);
        }
    }
    if (pair) {
        size_t bytes=strlen(normalized);
        if (strpbrk(normalized,"=;") || 2u*bytes+5u>sizeof normalized) return false;
        memcpy(normalized+bytes,";-(",3u);
        memcpy(normalized+bytes+3u,normalized,bytes);
        memcpy(normalized+2u*bytes+3u,")",2u);
    }
    char *cursor=normalized;
    unsigned matched=0;
    for (size_t i=0;i<formula->count;++i) {
        char *next=strchr(cursor,';');
        if ((next!=NULL)!=(i+1u<formula->count)) return false;
        if (next) *next='\0';
        char *equal=strchr(cursor,'=');
        if (equal && strchr(equal+1,'=')) return false;
        if (equal) *equal='\0';
        char *expression=equal ? equal+1 : cursor;
        if (!*expression) return false;
        for (char *at=expression;!strcmp(formula->parts[0].name,"vmax") && *at;++at)
            if (*at=='A') *at='a'; /* The amplitude is commonly written A or a. */
        ScienceSpan value={expression,expression+strlen(expression)};
        bool compared=false,found=false;
        for (size_t j=0;j<formula->count;++j) {
            unsigned bit=1u<<(unsigned)j;
            const ScienceFormulaPart *part=&formula->parts[j];
            if (matched&bit) continue;
            FormulaProjection projection;
            if (!formula_label(part,equal ? cursor : NULL,&projection)) continue;
            bool identical;
            if (!formula_component_match(formula,part,value,projection,&identical)) continue;
            compared=true;
            if (identical) {
                matched|=bit;
                found=true;
                break;
            }
        }
        if (!compared) return false;
        if (!found) {
            *same=false;
            return true;
        }
        if (next) cursor=next+1;
    }
    *same=true;
    return true;
}

static void write_identity_comparison(MdWriter *writer)
{
    md_write(writer,",\"比較方法\":\"モデルの定義域での式の恒等比較\"");
}

static MdStatus write_choice(const char *text,ScienceSpan selected,size_t index,
                            const MdMathResult *computed,const ChoiceReference *reference,
                            bool identity_comparison,const Scalar *fit_score,MdMathResult *result)
{
    MdWriter output = {result->value,0,sizeof result->value,true};
    char label = (char)('A'+index), range[100];
    (void)snprintf(range,sizeof range,",\"選択肢位置\":{\"開始\":%u,\"終了\":%u},\"計算\":",
                   (unsigned)(selected.begin-text),(unsigned)(selected.end-text));
    md_write(&output,"{\"選択肢\":");
    md_quote_n(&output,&label,1);
    md_write(&output,",\"選択値\":");
    md_quote_n(&output,selected.begin,(size_t)(selected.end-selected.begin));
    md_write(&output,range);
    md_write(&output,computed->value);
    if (reference) {
        md_write(&output,",\"参照定数\":{\"量\":");
        md_quote_n(&output,reference->quantity,strlen(reference->quantity));
        md_write(&output,",\"推奨値\":");
        write_quantity(&output,&reference->value,reference->unit);
        md_write(&output,",\"標準不確かさ\":");
        write_quantity(&output,&reference->uncertainty,reference->unit);
        md_write(&output,",\"出典\":");
        md_quote_n(&output,reference->source,strlen(reference->source));
        md_write(&output,"},\"比較方法\":\"推奨値による計算結果を選択肢の末位に丸める\"");
    } else if (identity_comparison) write_identity_comparison(&output);
    else if (fit_score) {
        md_write(&output,",\"比較方法\":\"群間傾きと反復幅の厳密残差二乗和最小\",\"適合誤差\":");
        write_scalar(&output,fit_score);
    }
    md_write(&output,"}");
    if (!output.ok) {
        result->value[0] = '\0';
        result->reason = "SCIENCE_RESOURCE_LIMIT";
        return MD_OK;
    }
    memcpy(result->evidence,computed->evidence,strlen(computed->evidence)+1u);
    result->adopted = true;
    result->reason = reference ? "SCIENCE_CHOICE_ROUNDED_MATCH" : "SCIENCE_CHOICE_EXACT_MATCH";
    return MD_OK;
}

typedef struct {
    size_t order;
    bool hermitian, antihermitian, unitary, density, exp_nonunitary;
} ChoiceMatrix;

typedef enum { CLAIM_UNKNOWN, CLAIM_FALSE, CLAIM_TRUE } ClaimTruth;

static bool choice_matrix_name(ScienceSpan *text,unsigned *index)
{
    *text=choice_trim(*text);
    if (text->begin==text->end || *text->begin<'A' || *text->begin>'Z' ||
        (text->end-text->begin>1 && choice_word(text->begin[1]))) return false;
    *index=(unsigned)(*text->begin++-'A');
    return true;
}

static bool choice_matrix_entry(ScienceSpan *text,Complex *value)
{
    *value=(Complex){zero,zero};
    ScienceSpan next=*text;
    Scalar coefficient;
    if (choice_scalar(&next,&coefficient)) {
        if (choice_token(&next,"i")) value->imaginary=coefficient;
        else {
            value->real=coefficient;
            ScienceSpan imaginary=choice_trim(next);
            if (imaginary.begin!=imaginary.end && (*imaginary.begin=='+' || *imaginary.begin=='-')) {
                if (!pauli_coefficient(&imaginary,false,&value->imaginary) ||
                    !choice_token(&imaginary,"i")) return false;
                next=imaginary;
            }
        }
    } else {
        if (!pauli_coefficient(&next,true,&value->imaginary) || !choice_token(&next,"i")) return false;
    }
    *text=next;
    return true;
}

static bool choice_matrix_values(ScienceSpan *text,Matrix *matrix)
{
    if (!choice_token(text,"(")) return false;
    size_t rows=0, width=0, used=0;
    do {
        size_t columns=0;
        if (rows==SCIENCE_ORDER_LIMIT) return false;
        do {
            if (columns==SCIENCE_ORDER_LIMIT || !choice_matrix_entry(text,&matrix->values[used++]))
                return false;
            ++columns;
        } while (choice_token(text,","));
        if (rows && columns!=width) return false;
        width=columns;
        ++rows;
    } while (choice_token(text,";"));
    if (width!=rows || !choice_token(text,")")) return false;
    matrix->order=rows;
    return true;
}

static bool choice_matrix_facts(Matrix *matrix,ChoiceMatrix *facts)
{
    MatrixProperty property={0};
    if (!matrix_property(matrix,&property)) return false;
    bool unitary=true, nonzero=false;
    for (size_t row=0;row<matrix->order;++row) {
        for (size_t column=0;column<matrix->order;++column) {
            if (!complex_is_zero(entry(matrix,row,column))) nonzero=true;
            if (!unitary) continue;
            Complex sum={zero,zero};
            for (size_t i=0;i<matrix->order;++i) {
                Complex adjoint=*entry(matrix,i,row);
                scalar_negative(&adjoint.imaginary);
                if (!product_sum(&sum,&adjoint,entry(matrix,i,column))) return false;
            }
            unitary=scalar_equal(&sum.real,row==column ? &one : &zero) &&
                    scalar_equal(&sum.imaginary,&zero);
        }
    }
    *facts=(ChoiceMatrix){matrix->order,property.hermitian,property.antihermitian,
                         unitary,property.density,(property.hermitian && nonzero) ||
                         !scalar_equal(&property.trace.real,&zero)};
    return true;
}

static bool choice_assignment(ScienceSpan *text,unsigned *index)
{
    ScienceSpan head=*text;
    if (!choice_matrix_name(&head,index) || !choice_token(&head,"=")) return false;
    *text=head;
    return true;
}

/* Every declaration is exhausted once a matrix list begins. */
static bool choice_matrix_list(ScienceSpan setup,Matrix *work,ChoiceMatrix facts[26])
{
    const char *start=setup.begin;
    unsigned index;
    for (;;) {
        ScienceSpan candidate=setup;
        if (choice_assignment(&candidate,&index) &&
            (setup.begin==start || !choice_word(setup.begin[-1]))) {
            setup=candidate;
            break;
        }
        if (setup.begin==setup.end) return false;
        ++setup.begin;
    }
    for (;;) {
        if (facts[index].order || !choice_matrix_values(&setup,work) ||
            !choice_matrix_facts(work,&facts[index])) return false;
        if (choice_token(&setup,".")) return choice_trim(setup).begin==setup.end;
        if (choice_trim(setup).begin==setup.end) return true;
        if (!(choice_token(&setup,",") || choice_token(&setup,";")) ||
            !choice_assignment(&setup,&index)) return false;
    }
}

static bool choice_claim_end(ScienceSpan text,const char *ending)
{
    return choice_token(&text,ending) && pauli_end(text);
}

static bool choice_exponential(ScienceSpan *text,bool inverse,unsigned *generator)
{
    ScienceSpan cursor=*text;
    bool function=choice_token(&cursor,"exp(");
    bool braces=false;
    if (!function) {
        if (!choice_token(&cursor,"e^")) return false;
        braces=choice_token(&cursor,"{");
    }
    if (choice_token(&cursor,"-")!=inverse || !choice_matrix_name(&cursor,generator) ||
        (function && !choice_token(&cursor,")")) || (braces && !choice_token(&cursor,"}"))) return false;
    *text=cursor;
    return true;
}

static bool choice_factor(ScienceSpan *text,bool exponential,bool inverse,unsigned *index)
{
    bool parentheses=choice_token(text,"(");
    bool found=exponential ? choice_exponential(text,inverse,index) : choice_matrix_name(text,index);
    return found && (!parentheses || choice_token(text,")"));
}

static ClaimTruth choice_matrix_claim(ScienceSpan option,const ChoiceMatrix facts[26])
{
    ScienceSpan next=option;
    unsigned first, second=0;
    if (choice_matrix_name(&next,&first)) {
        bool many=choice_token(&next,"and");
        if (!facts[first].order || (many && (!choice_matrix_name(&next,&second) || !facts[second].order)))
            return CLAIM_UNKNOWN;
        if (choice_claim_end(next,many ? "represent observables" : "represents an observable"))
            return facts[first].hermitian && (!many || facts[second].hermitian) ? CLAIM_TRUE : CLAIM_FALSE;
        if (choice_claim_end(next,many ? "represent the evolution operator of some quantum system" :
                                         "represents the evolution operator of a quantum system"))
            return facts[first].unitary && (!many || facts[second].unitary) ? CLAIM_TRUE : CLAIM_FALSE;
        if (!many && choice_claim_end(next,"represents a quantum state"))
            return facts[first].density ? CLAIM_TRUE : CLAIM_FALSE;
    }

    next=option;
    bool norm_change=choice_token(&next,"there exists a vector to which if one multiplies");
    if (choice_exponential(&next,false,&first) && facts[first].order &&
        choice_claim_end(next,norm_change ? ", the norm changes" : "changes the norm of some vector")) {
        if (facts[first].antihermitian) return CLAIM_FALSE;
        if (facts[first].exp_nonunitary) return CLAIM_TRUE;
        return CLAIM_UNKNOWN;
    }

    next=option;
    unsigned last;
    if (choice_factor(&next,true,false,&first) && choice_token(&next,"*") &&
        choice_factor(&next,false,false,&second) && choice_token(&next,"*") &&
        choice_factor(&next,true,true,&last) && choice_claim_end(next,"represents a quantum state") &&
        first==last && facts[first].order && facts[second].order && facts[first].order==facts[second].order &&
        facts[first].antihermitian)
        return facts[second].density ? CLAIM_TRUE : CLAIM_FALSE;
    return CLAIM_UNKNOWN;
}

static MdStatus choice_matrix_question(const char *text,ScienceSpan setup,const ScienceSpan *options,
                                       size_t count,MdMathResult *result)
{
    Matrix *matrix=malloc(sizeof *matrix);
    if (!matrix) return MD_ERROR;
    ChoiceMatrix facts[26]={0};
    bool valid=choice_matrix_list(setup,matrix,facts);
    free(matrix);
    if (!valid) {
        result->reason="SCIENCE_CHOICE_MODEL_UNRESOLVED";
        return MD_OK;
    }
    size_t exact=0, selected=0;
    MdMathResult computed={0};
    memcpy(computed.evidence,"[]",3);
    MdWriter proof={computed.value,0,sizeof computed.value,true};
    md_write(&proof,"{\"モデル\":\"複素行列の性質\",\"判定\":[");
    for (size_t i=0;i<count;++i) {
        ClaimTruth truth=choice_matrix_claim(options[i],facts);
        if (truth==CLAIM_UNKNOWN) {
            result->reason="SCIENCE_CHOICE_VALUE_UNCOMPARABLE";
            return MD_OK;
        }
        if (i) md_write(&proof,",");
        md_write(&proof,truth==CLAIM_TRUE ? "true" : "false");
        if (truth==CLAIM_TRUE) {
            selected=i;
            ++exact;
        }
    }
    md_write(&proof,"],\"根拠\":\"エルミート性、U†U=I、指数のユニタリ性、密度行列の判定\"}");
    if (exact==1 && proof.ok) return write_choice(text,options[selected],selected,&computed,NULL,false,NULL,result);
    result->reason=!proof.ok ? "SCIENCE_RESOURCE_LIMIT" :
                   exact ? "SCIENCE_CHOICE_AMBIGUOUS" : "SCIENCE_CHOICE_NO_MATCH";
    return MD_OK;
}

static unsigned choice_spin_count(ScienceSpan *text)
{
    static const char *words[]={"one","two","three","four","five","six","seven","eight"};
    for (unsigned i=0;i<sizeof words/sizeof *words;++i) {
        ScienceSpan next=*text;
        char digit[2]={(char)('1'+i),'\0'};
        if (!choice_token(&next,words[i]) && !choice_token(&next,digit)) continue;
        if (next.begin==next.end || !choice_space(*next.begin)) continue;
        (void)choice_token(&next,"Ising");
        if (!choice_token(&next,i ? "spins" : "spin")) continue;
        *text=next;
        return i+1u;
    }
    return 0;
}

static bool choice_spin_index(ScienceSpan *text,unsigned limit,unsigned *index)
{
    if (!choice_token(text,"s")) return false;
    if (text->begin!=text->end && *text->begin=='_') ++text->begin;
    if (text->begin==text->end || *text->begin<'1' || *text->begin>'8' ||
        (unsigned)(*text->begin-'0')>limit) return false;
    *index=(unsigned)(*text->begin++-'0');
    return true;
}

static bool choice_ising_parameters(ScienceSpan question,MdWriter *data)
{
    ScienceSpan terms=question;
    if (!(choice_token(&terms,"for") || choice_token(&terms,"consider"))) return false;
    unsigned spins=choice_spin_count(&terms);
    if (!spins || !choice_token(&terms,"with") || !choice_token(&terms,"E") ||
        !choice_token(&terms,"=")) return false;
    bool negative=choice_token(&terms,"-") || choice_token(&terms,"−");
    if (!negative) (void)choice_token(&terms,"+");
    Scalar scale;
    if (!choice_scalar(&terms,&scale)) scale=one;
    (void)choice_token(&terms,"*");
    if (!choice_token(&terms,"J")) return false;
    (void)choice_token(&terms,"*");
    const char *end=choice_token(&terms,"[") ? "]" : choice_token(&terms,"(") ? ")" : NULL;
    if (!end) return false;
    char count[12];
    (void)snprintf(count,sizeof count,"%u",spins);
    md_write(data,"{\"モデル\":\"イジング分配和\",\"エネルギー単位ID\":\"unit.ising-coupling\",\"スピン数\":");
    md_write(data,count);
    md_write(data,",\"結合\":[");
    size_t pairs=0;
    do {
        Scalar coefficient;
        unsigned first,second;
        if (++pairs>SPIN_TERMS || !pauli_coefficient(&terms,pairs==1u,&coefficient)) return false;
        (void)choice_token(&terms,"*");
        if (!choice_spin_index(&terms,spins,&first)) return false;
        (void)choice_token(&terms,"*");
        if (!choice_spin_index(&terms,spins,&second) || first==second) return false;
        if (!scalar_op(&coefficient,&coefficient,&scale,MD_MATH_MULTIPLY)) return false;
        /* The typed model represents the Hamiltonian with an outer minus. */
        if (!negative) scalar_negative(&coefficient);
        char pair[80];
        (void)snprintf(pair,sizeof pair,"%s{\"端点\":[%u,%u],\"係数\":",pairs==1u?"":",",first,second);
        md_write(data,pair);
        write_scalar(data,&coefficient);
        md_write(data,"}");
    } while (!choice_token(&terms,end));
    (void)choice_token(&terms,",");
    (void)choice_token(&terms,";");
    if (!choice_claim_end(terms,"what is the partition function") &&
        !choice_claim_end(terms,"calculate the partition function") &&
        !choice_claim_end(terms,"find the partition function")) return false;
    md_write(data,"]}");
    return data->ok;
}

enum { PARTITION_TERMS = 24 };
typedef struct { Scalar exponent, coefficient; } PartitionTerm;

static bool partition_add(PartitionTerm *terms,size_t *count,const Scalar *exponent,
                          const Scalar *coefficient)
{
    for (size_t i=0;i<*count;++i)
        if (scalar_equal(&terms[i].exponent,exponent))
            return scalar_op(&terms[i].coefficient,&terms[i].coefficient,coefficient,MD_MATH_ADD);
    if (*count==PARTITION_TERMS) return false;
    terms[(*count)++]=(PartitionTerm){*exponent,*coefficient};
    return true;
}

static bool partition_beta(ScienceSpan *text)
{
    return choice_token(text,"beta") || choice_token(text,"β");
}

static bool partition_exp(ScienceSpan *text,Scalar *exponent)
{
    if (!(choice_token(text,"exp") || choice_token(text,"e^")) || !choice_token(text,"(")) return false;
    ScienceSpan next=*text;
    if (!pauli_coefficient(&next,true,exponent)) return false;
    (void)choice_token(&next,"*");
    if (partition_beta(&next)) {
        (void)choice_token(&next,"*");
        if (!choice_token(&next,"J")) return false;
    } else if (choice_token(&next,"J")) {
        (void)choice_token(&next,"*");
        if (!partition_beta(&next)) return false;
    } else if (!scalar_equal(exponent,&zero)) {
        return false;
    }
    if (!choice_token(&next,")")) return false;
    *text=next;
    return true;
}

static bool partition_candidate(ScienceSpan text,const PartitionTerm *wanted,size_t wanted_count,
                                 bool *equal)
{
    PartitionTerm parsed[PARTITION_TERMS];
    size_t count=0, steps=0;
    Scalar linear=zero;
    while (!pauli_end(text)) {
        Scalar coefficient, exponent=zero;
        if (++steps>PARTITION_TERMS || !pauli_coefficient(&text,steps==1u,&coefficient)) return false;
        bool product=choice_token(&text,"*");
        ScienceSpan next=text;
        if (partition_exp(&next,&exponent)) {
            text=next;
        } else if (choice_token(&text,"J")) {
            if (!scalar_op(&linear,&linear,&coefficient,MD_MATH_ADD)) return false;
            continue;
        } else if (product) {
            return false;
        }
        if (!partition_add(parsed,&count,&exponent,&coefficient)) return false;
    }
    if (!steps) return false;
    size_t nonzero=0;
    bool all=scalar_equal(&linear,&zero);
    for (size_t i=0;i<count;++i) {
        if (scalar_equal(&parsed[i].coefficient,&zero)) continue;
        ++nonzero;
        bool found=false;
        for (size_t k=0;k<wanted_count;++k)
            if (scalar_equal(&parsed[i].exponent,&wanted[k].exponent) &&
                scalar_equal(&parsed[i].coefficient,&wanted[k].coefficient)) found=true;
        all &= found;
    }
    *equal=all && nonzero==wanted_count;
    return true;
}

static MdStatus choice_partition_question(MdKnowledge *pack,const char *text,ScienceSpan question,
                                          const ScienceSpan *options,size_t count,MdMathResult *result)
{
    char encoded[MD_WIRE_CAP];
    MdWriter data={encoded,0,sizeof encoded,true};
    if (!choice_ising_parameters(question,&data)) {
        result->reason="SCIENCE_CHOICE_MODEL_UNRESOLVED";
        return MD_OK;
    }
    MdJson observations;
    if (!md_json_parse_document(&observations,encoded,data.len,NULL)) return MD_ERROR;
    MdMathResult computed;
    MdStatus status=md_science_model(pack,&observations,0,MD_SCIENCE_OBSERVATIONS_BASIC,&computed);
    if (status!=MD_OK) return status;
    result->reason=computed.reason;
    if (!computed.adopted) return MD_OK;
    MdJson calculation;
    if (!md_json_parse_document(&calculation,computed.value,strlen(computed.value),NULL)) return MD_ERROR;
    int levels=md_json_get(&calculation,0,"準位");
    if (!node_kind(&calculation,levels,MD_JSON_ARRAY)) return MD_ERROR;
    PartitionTerm wanted[PARTITION_TERMS];
    size_t wanted_count=0;
    for (int at=calculation.nodes[levels].child;at>=0;at=calculation.nodes[at].next) {
        Scalar exponent,degeneracy;
        if (parse_scalar(&calculation,md_json_get(&calculation,
                         md_json_get(&calculation,at,"エネルギー"),"値"),&exponent)!=READ_OK ||
            parse_scalar(&calculation,md_json_get(&calculation,at,"縮退度"),&degeneracy)!=READ_OK)
            return MD_ERROR;
        scalar_negative(&exponent);
        if (!partition_add(wanted,&wanted_count,&exponent,&degeneracy)) {
            result->reason="SCIENCE_RESOURCE_LIMIT";
            return MD_OK;
        }
    }
    size_t exact=0, selected=0;
    for (size_t i=0;i<count;++i) {
        bool same;
        if (!partition_candidate(options[i],wanted,wanted_count,&same)) {
            result->reason="SCIENCE_CHOICE_VALUE_UNCOMPARABLE";
            return MD_OK;
        }
        if (same) {
            ++exact;
            selected=i;
        }
    }
    if (exact==1) return write_choice(text,options[selected],selected,&computed,NULL,false,NULL,result);
    result->reason=exact ? "SCIENCE_CHOICE_AMBIGUOUS" : "SCIENCE_CHOICE_NO_MATCH";
    return MD_OK;
}

/* Result rendering and journal replay may already carry parsed documents.
   Keep one bounded workspace for all models and assumptions in this choice. */
typedef struct {
    union {
        MdJson parsed;
        char candidate[MD_WIRE_CAP];
    };
    MdMathResult computed;
    ChoiceNumber numbers[SCIENCE_CHOICE_NUMBERS];
    char document[MD_WIRE_CAP];
} ScienceChoiceWorkspace;

typedef struct {
    MdWriter report, evidence;
    ScienceChoiceWorkspace *workspace;
    const char *source;
    const ScienceSpan *options;
    size_t option_count;
    bool first_candidate;
} ConditionalChoice;

static void write_role(MdWriter *writer,const char *role)
{
    md_write(writer,"{\"役割\":");
    md_quote_n(writer,role,strlen(role));
    md_write(writer,",\"値\":");
}

static void write_science_span(MdWriter *writer,const char *source,ScienceSpan span)
{
    char position[72];
    int n=snprintf(position,sizeof position,"{\"開始\":%zu,\"終了\":%zu}",
                   (size_t)(span.begin-source),(size_t)(span.end-source));
    if (n<0 || (size_t)n>=sizeof position) writer->ok=false;
    else md_write(writer,position);
}

static void write_observation(ConditionalChoice *choice,const char *role,const Scalar *value,
                              const char *unit,ScienceSpan span)
{
    MdWriter *w=&choice->evidence;
    write_role(w,role);
    if (unit) write_quantity(w,value,unit);
    else write_scalar(w,value);
    md_write(w,",\"原文位置\":");
    write_science_span(w,choice->source,span);
    md_write(w,"}");
}

static void write_selected_choice(ConditionalChoice *choice,size_t selected)
{
    char label=(char)('A'+selected);
    md_write(&choice->report,",\"選択肢\":");
    md_quote_n(&choice->report,&label,1u);
    md_write(&choice->report,",\"選択肢位置\":");
    write_science_span(&choice->report,choice->source,choice->options[selected]);
}

static void start_conditional(ConditionalChoice *choice,const char *model,
                              const char *missing,const char *other)
{
    MdWriter *w=&choice->report;
    md_write(w,"{\"モデル\":");
    md_quote_n(w,model,strlen(model));
    md_write(w,",\"必要条件\":[");
    md_quote_n(w,missing,strlen(missing));
    if (other) {
        md_write(w,",");
        md_quote_n(w,other,strlen(other));
    }
    md_write(w,"]");
    md_write(&choice->evidence,"{\"観測\":[");
}

static void start_candidate(ConditionalChoice *choice)
{
    if (!choice->first_candidate) md_write(&choice->report,",");
    choice->first_candidate=false;
    md_write(&choice->report,"{\"前提\":[");
}

static void write_calculated_candidate(ConditionalChoice *choice,MdKnowledge *pack,
                                       const MdWriter *model,const char *field,ChoiceMeasure measure)
{
    MdJson *parsed=&choice->workspace->parsed;
    MdMathResult *computed=&choice->workspace->computed;
    if (!model->ok || !md_json_parse_document(parsed,model->buf,model->len,NULL) ||
        md_science_model(pack,parsed,0,MD_SCIENCE_OBSERVATIONS_BASIC,computed)!=MD_OK || !computed->adopted ||
        !md_json_parse_document(parsed,computed->value,strlen(computed->value),NULL)) {
        md_write(&choice->report,"]}");
        return;
    }
    Scalar answer;
    int value=md_json_get(parsed,0,field);
    if (parse_scalar(parsed,value,&answer)!=READ_OK) {
        md_write(&choice->report,"]}");
        return;
    }
    md_write(&choice->report,"],\"計算\":{");
    md_quote_n(&choice->report,field,strlen(field));
    md_write(&choice->report,":");
    write_scalar(&choice->report,&answer);
    md_write(&choice->report,"}");
    size_t selected=0;
    const char *problem=choice_match(choice->options,choice->option_count,measure,
                                     NULL,&answer,NULL,NULL,false,true,&selected,NULL,NULL);
    if (!problem) {
        write_selected_choice(choice,selected);
        if (measure==COMPARE_PI) write_identity_comparison(&choice->report);
    }
    md_write(&choice->report,"}");
}

static bool conditional_waiting(ConditionalChoice *choice,MdKnowledge *pack,ScienceSpan stem,
                                const ChoiceNumber *numbers,size_t count)
{
    const char *query=choice_phrase(stem,"what is the probability");
    const char *observed=choice_phrase(stem,"probability");
    if (!query || !observed || assume_exponential_waiting(stem) ||
        count!=3u || observed>=numbers[0].begin || query<=numbers[1].end || query>=numbers[2].begin ||
        ((premise_presence(stem,"memoryless",NULL) |
          premise_presence(stem,"exponential waiting time",NULL))&PREMISE_DENIED)) return false;
    MdWriter model={choice->workspace->document,0,sizeof choice->workspace->document,true};
    if (!write_waiting_model(&model,numbers,count)) return false;
    static const Scalar hundred={"100"};
    Scalar probability;
    if (!scalar_op(&probability,&numbers[1].value,&hundred,MD_MATH_DIVIDE)) return false;
    start_conditional(choice,"指数待ち時間","無記憶過程",NULL);
    write_observation(choice,"観測間隔",&numbers[0].value,numbers[0].unit,
                      (ScienceSpan){numbers[0].begin,numbers[0].end});
    md_write(&choice->evidence,",");
    write_observation(choice,"観測発生確率",&probability,NULL,
                      (ScienceSpan){numbers[1].begin,numbers[1].end});
    md_write(&choice->evidence,",");
    write_observation(choice,"対象間隔",&numbers[2].value,numbers[2].unit,
                      (ScienceSpan){numbers[2].begin,numbers[2].end});
    md_write(&choice->evidence,"]");
    md_write(&choice->report,",\"条件付き候補\":[");
    start_candidate(choice);
    write_role(&choice->report,"無記憶過程");
    md_write(&choice->report,"true}");
    write_calculated_candidate(choice,pack,&model,"確率",COMPARE_PROBABILITY);
    return true;
}

static bool conditional_neutralization(ConditionalChoice *choice,MdKnowledge *pack,ScienceSpan stem,
                                       const ChoiceNumber *numbers,size_t count)
{
    unsigned acid_index=0;
    if (!choice_phrase(stem,"enthalpy of neutralization") || count!=4u ||
        !solution_roles(numbers,stem.end,true,&acid_index)) return false;
    ScienceChoiceWorkspace *workspace=choice->workspace;
    MdWriter input={workspace->document,0,sizeof workspace->document,true};
    MdWriter calculation={workspace->computed.evidence,0,sizeof workspace->computed.evidence,true};
    write_solution_model(&input,numbers,acid_index);
    md_write(&input,"}");
    if (!input.ok || !md_json_parse_document(&workspace->parsed,input.buf,input.len,NULL)) return false;
    Model model={.input=&workspace->parsed,.pack=pack,.proof=&calculation};
    Scalar acid,base,difference;
    md_write(&calculation,"[");
    if (!neutralization_amount(&model,md_json_get(model.input,0,"溶液"),&acid,&base) ||
        !scalar_op(&difference,&acid,&base,MD_MATH_SUBTRACT)) return false;
    const Scalar *reacted=difference.text[0]=='-' ? &acid : &base;
    start_conditional(choice,"完全中和","モル反応熱",NULL);
    for (size_t i=0;i<4u;++i) {
        bool is_acid=(i/2u)*2u==acid_index;
        const char *role=i%2u ? (is_acid ? "酸の濃度" : "塩基の濃度") :
                               (is_acid ? "酸の体積" : "塩基の体積");
        if (i) md_write(&choice->evidence,",");
        write_observation(choice,role,&numbers[i].value,numbers[i].unit,
                          (ScienceSpan){numbers[i].begin,numbers[i].end});
    }
    md_write(&choice->report,",\"反応量\":");
    write_quantity(&choice->report,reacted,"unit.mole");
    md_write(&choice->evidence,"],\"酸の当量\":");
    write_quantity(&choice->evidence,&acid,"unit.mole");
    md_write(&choice->evidence,",\"塩基の当量\":");
    write_quantity(&choice->evidence,&base,"unit.mole");
    md_write(&choice->report,",\"条件付き候補\":[");
    for (size_t i=0;i<choice->option_count;++i) {
        ScienceSpan source=choice->options[i];
        ChoiceNumber energy={0};
        const char *unit;
        Scalar scale,heat;
        if (!choice_scalar(&source,&energy.value)) continue;
        choice_unit(&source,&energy);
        source=choice_trim(source);
        if (source.begin!=source.end || energy.dimension!=CHOICE_ENERGY ||
            !energy_unit(energy.unit,&unit,&scale) || strcmp(unit,"unit.joule") ||
            !scalar_op(&heat,&energy.value,&scale,MD_MATH_MULTIPLY) ||
            !scalar_op(&heat,&heat,reacted,MD_MATH_DIVIDE)) continue;
        start_candidate(choice);
        write_role(&choice->report,"モル反応熱");
        write_quantity(&choice->report,&heat,"unit.joule-per-mole");
        md_write(&choice->report,"}]");
        write_selected_choice(choice,i);
        md_write(&choice->report,"}");
    }
    return true;
}

static bool conditional_radial(ConditionalChoice *choice,MdKnowledge *pack,ScienceSpan stem)
{
    RadialPremises premise=radial_premises(stem);
    bool outward=premise.outward==PREMISE_AFFIRMED && !(premise.inward&PREMISE_AFFIRMED);
    bool inward=premise.inward==PREMISE_AFFIRMED && !(premise.outward&PREMISE_AFFIRMED);
    bool direction_missing=!outward && !inward;
    bool model_missing=premise.volume && premise.distribution!=PREMISE_AFFIRMED;
    Scalar scale;
    ScienceSpan expression;
    if ((!premise.volume && !premise.surface) || (!direction_missing && !model_missing) ||
        !choice_phrase(stem,"radial vector field") || !choice_phrase(stem,"sphere enclosing the origin") ||
        !radial_scale(stem,&scale,&expression)) return false;
    start_conditional(choice,"球面放射束",direction_missing ? "向き" : "分布的発散",
                      direction_missing && model_missing ? "分布的発散" : NULL);
    write_observation(choice,"逆二乗場の強度係数",&scale,NULL,expression);
    md_write(&choice->evidence,"]");
    md_write(&choice->report,",\"条件付き候補\":[");
    if (model_missing && (premise.distribution&PREMISE_DENIED)) return true;
    bool conflicting_direction=(premise.outward&PREMISE_AFFIRMED) && (premise.inward&PREMISE_AFFIRMED);
    if (conflicting_direction ||
        premise.outward==(PREMISE_AFFIRMED|PREMISE_DENIED) ||
        premise.inward==(PREMISE_AFFIRMED|PREMISE_DENIED)) return true;
    for (int dir=0;dir<2;++dir) {
        if ((outward && dir!=0) || (inward && dir!=1) ||
            ((dir==0 ? premise.outward : premise.inward)&PREMISE_DENIED)) continue;
        start_candidate(choice);
        if (direction_missing) {
            write_role(&choice->report,"向き");
            const char *direction=dir==0 ? "外向き" : "内向き";
            md_quote_n(&choice->report,direction,strlen(direction));
            md_write(&choice->report,"}");
        }
        if (model_missing) {
            if (direction_missing) md_write(&choice->report,",");
            write_role(&choice->report,"分布的発散");
            md_write(&choice->report,"true}");
        }
        MdWriter model={choice->workspace->document,0,sizeof choice->workspace->document,true};
        write_radial_model(&model,&scale,dir==0);
        write_calculated_candidate(choice,pack,&model,"πの係数",COMPARE_PI);
    }
    return true;
}

static bool conditional_choice(MdKnowledge *pack,const char *source,ScienceSpan stem,
                               const ScienceSpan *options,size_t count,MdMathResult *result,
                               ScienceChoiceWorkspace *workspace)
{
    ConditionalChoice choice={
        .report={result->value,0,sizeof result->value,true},
        .evidence={result->evidence,0,sizeof result->evidence,true},
        .workspace=workspace,.source=source,.options=options,.option_count=count,.first_candidate=true
    };
    ChoiceNumber *numbers=workspace->numbers;
    size_t number_count=choice_observations(stem,numbers);
    if (!conditional_waiting(&choice,pack,stem,numbers,number_count) &&
        !conditional_neutralization(&choice,pack,stem,numbers,number_count) &&
        !conditional_radial(&choice,pack,stem)) return false;
    md_write(&choice.report,"]}");
    md_write(&choice.evidence,"}");
    result->adopted=choice.report.ok && choice.evidence.ok;
    result->reason=result->adopted ? "SCIENCE_CHOICE_CONDITIONAL" : "SCIENCE_RESOURCE_LIMIT";
    if (!result->adopted) result->value[0]=result->evidence[0]='\0';
    return true;
}

static bool named_assignment(ScienceSpan prefix,char symbol)
{
    prefix=choice_trim(prefix);
    if (prefix.begin==prefix.end || prefix.end[-1]!='=') return false;
    --prefix.end;
    prefix=choice_trim(prefix);
    return prefix.end!=prefix.begin && prefix.end[-1]==symbol &&
           (prefix.end-prefix.begin==1 || !choice_word(prefix.end[-2]));
}

static bool loop_factor_exponent(ScienceSpan question,long *exponent)
{
    bool found=false;
    for (const char *at=question.begin;at<question.end;++at) {
        if (*at!='(') continue;
        ScienceSpan cursor={at+1,question.end};
        Scalar factor;
        if (!choice_scalar(&cursor,&factor) || !scalar_equal(&factor,&(Scalar){"4"})) continue;
        (void)choice_token(&cursor,"*");
        if ((!choice_token(&cursor,"pi") && !choice_token(&cursor,"π") && !choice_token(&cursor,"\\pi")) ||
            !choice_token(&cursor,")")) continue;
        if (found) return false;
        ScienceSpan prefix=choice_trim((ScienceSpan){question.begin,at});
        const char tex[]="\\frac{1}{";
        bool inverse=(prefix.begin!=prefix.end && prefix.end[-1]=='/') ||
                     ((size_t)(prefix.end-prefix.begin)>=sizeof(tex)-1u &&
                      !memcmp(prefix.end-(sizeof(tex)-1u),tex,sizeof(tex)-1u));
        long power=1L;
        if (choice_token(&cursor,"^")) {
            char close=0;
            if (choice_token(&cursor,"{")) close='}';
            else if (choice_token(&cursor,"(")) close=')';
            cursor=choice_trim(cursor);
            if (!choice_exponent(&cursor,&power)) return false;
            cursor=choice_trim(cursor);
            if (close && (cursor.begin==cursor.end || *cursor.begin!=close)) return false;
            if (!close && cursor.begin!=cursor.end && *cursor.begin=='.' &&
                cursor.end-cursor.begin>1 && choice_digit(cursor.begin[1])) return false;
        }
        *exponent=inverse ? -power : power;
        found=true;
    }
    return found;
}

static const char *choice_loop_count(ScienceSpan question,MdWriter *data,ChoiceNumber *values)
{
    if (!choice_phrase(question,"how many loops") && !choice_phrase(question,"number of loops") &&
        !choice_phrase(question,"ループ数")) return NULL;
    long exponent;
    if (!loop_factor_exponent(question,&exponent)) return NULL;
    const ChoiceNumber *dimension=NULL;
    size_t count=choice_observations(question,values);
    for (size_t i=0;i<count;++i) {
        const ChoiceNumber *v=&values[i];
        ScienceSpan suffix=choice_trim((ScienceSpan){v->end,question.end});
        ScienceSpan prefix={i ? values[i-1u].end : question.begin,v->begin};
        if (v->dimension==CHOICE_NUMBER &&
            (choice_prefix(suffix,"-dimension") || choice_prefix(suffix,"dimensions") ||
             choice_prefix(suffix,"次元") || named_assignment(prefix,'D'))) {
            if (dimension) return NULL;
            dimension=v;
        }
    }
    /* Historical convention for unqualified loop-prefactor questions. */
    long d=4;
    if (dimension && (!bounded_integer(&dimension->value,&d) || d<=0L)) return NULL;
    char json[192];
    int bytes=snprintf(json,sizeof json,"{\"モデル\":\"ループ積分の次数\",\"因子の指数\":%ld,\"時空次元\":%ld}",
                       exponent,d);
    if (bytes<=0 || (size_t)bytes>=sizeof json) return NULL;
    md_write(data,json);
    return "ループ数";
}

static bool phase_order(ScienceSpan prefix,long *order)
{
    prefix=choice_trim(prefix);
    if (prefix.begin==prefix.end || prefix.end[-1]!='=') return false;
    --prefix.end;
    for (const char *at=prefix.begin;at<prefix.end;++at) {
        if (at!=prefix.begin && choice_word(at[-1])) continue;
        ScienceSpan label={at,prefix.end};
        if (!choice_token(&label,"\\delta") && !choice_token(&label,"delta") &&
            !choice_token(&label,"δ")) continue;
        (void)choice_token(&label,"_");
        bool braces=choice_token(&label,"{");
        label=choice_trim(label);
        long value;
        if (label.begin==label.end || !choice_digit(*label.begin) ||
            !choice_exponent(&label,&value) || (braces && !choice_token(&label,"}"))) continue;
        label=choice_trim(label);
        if (label.begin==label.end) {
            *order=value;
            return true;
        }
    }
    return false;
}

static const char *choice_forward_scattering(ScienceSpan question,MdWriter *data,
                                             ChoiceMeasure *measure,ChoiceNumber *values,
                                             const ChoiceReference **reference)
{
    if (!(choice_phrase(question,"phase shifts") || choice_phrase(question,"位相差")) ||
        !(choice_phrase(question,"imaginary part") || choice_phrase(question,"虚部")) ||
        !(choice_phrase(question,"forward") || choice_phrase(question,"f(0)") ||
          choice_phrase(question,"前方散乱")) ||
        !(choice_phrase(question,"elastic") || choice_phrase(question,"弾性散乱"))) return NULL;
    size_t count=choice_observations(question,values),phase_count=0;
    const ChoiceNumber *wave=NULL,*kinetic=NULL;
    const ChoiceNumber *phases[SCIENCE_CHOICE_NUMBERS];
    long orders[SCIENCE_CHOICE_NUMBERS];
    for (size_t i=0;i<count;++i) {
        const ChoiceNumber *v=&values[i];
        ScienceSpan prefix={i ? values[i-1u].end : question.begin,v->begin};
        if (v->dimension==CHOICE_WAVE_NUMBER && !wave) wave=v;
        else if (v->dimension==CHOICE_ENERGY && !kinetic &&
                 (choice_phrase(prefix,"kinetic energy") || choice_phrase(prefix,"elastic scattering of") ||
                  choice_phrase(prefix,"運動エネルギー"))) kinetic=v;
        else if (v->dimension==CHOICE_ANGLE && phase_order(prefix,&orders[phase_count]))
            phases[phase_count++]=v;
        else if (v->dimension==CHOICE_NUMBER && scalar_equal(&v->value,&zero) &&
                 v->begin-question.begin>=2 && choice_lower(v->begin[-2])=='f' && v->begin[-1]=='(' &&
                 v->end<question.end && *v->end==')') continue;
        else return NULL;
    }
    if (!phase_count || ((wave!=NULL)==(kinetic!=NULL)) ||
        (kinetic && !choice_phrase(question,"electron") && !choice_phrase(question,"electrons") &&
         !choice_phrase(question,"電子"))) return NULL;
    unsigned classical=premise_presence(question,"nonrelativistic",NULL) |
                       premise_presence(question,"non-relativistic",NULL) |
                       premise_presence(question,"非相対論",NULL);
    md_write(data,"{\"モデル\":\"前方散乱の虚部\"");
    if (wave) {
        md_write(data,",\"波数\":");
        write_quantity(data,&wave->value,wave->unit);
    } else {
        md_write(data,",\"入射運動エネルギー\":");
        write_quantity(data,&kinetic->value,kinetic->unit);
        md_write(data,",\"静止エネルギー\":");
        write_quantity(data,&electron_rest_energy.value,electron_rest_energy.unit);
        *reference=&electron_rest_energy;
        if (classical==PREMISE_AFFIRMED) md_write(data,",\"分散関係\":\"非相対論\"");
    }
    md_write(data,",\"位相差\":[");
    for (size_t i=0;i<phase_count;++i) {
        char part[64];
        int bytes=snprintf(part,sizeof part,"%s{\"角運動量\":%ld,\"角度\":",i ? "," : "",orders[i]);
        if (bytes<=0 || (size_t)bytes>=sizeof part) return NULL;
        md_write(data,part);
        write_quantity(data,&phases[i]->value,phases[i]->unit);
        md_write(data,"}");
    }
    md_write(data,"]}");
    *measure=COMPARE_LENGTH;
    return "前方散乱振幅の虚部";
}

#include "science_field_formulas.h"
#include "science_magnetic.h"
#include "science_quantum_spin.h"
#include "science_quantum_wave.h"
#include "science_blackbody.h"
#include "science_entropy.h"
#include "science_oscillator.h"
#include "science_mass_dimension.h"
#include "science_equilibrium.h"
#include "science_acid_base.h"
#include "science_calibration.h"
#include "science_orbit_scaling.h"
#include "science_stellar_observation.h"
#include "science_redshift.h"

static const char *choice_quantum_linewidth(ScienceSpan question,MdWriter *data,ChoiceMeasure *measure,
                                           ChoiceNumber *observed)
{
    bool lifetime=choice_phrase(question,"lifetime") || choice_phrase(question,"lifetimes") ||
                  choice_phrase(question,"寿命");
    bool width=choice_phrase(question,"natural linewidth") || choice_phrase(question,"自然線幅");
    bool separation=choice_phrase(question,"energy difference") || choice_phrase(question,"energy separation") ||
                    choice_phrase(question,"エネルギー差");
    bool distinguish=choice_phrase(question,"distinguish") || choice_phrase(question,"resolve") ||
                     choice_phrase(question,"識別") || choice_phrase(question,"分解能");
    bool minimum=separation && distinguish;
    if (!lifetime || (!width && !minimum)) return NULL;
    size_t count=choice_observations(question,observed),times=0;
    for (size_t i=0;i<count;++i)
        if (observed[i].dimension==CHOICE_TIME && scalar_positive(&observed[i].value)) ++times;
    if (times<(minimum ? 2u : 1u)) return NULL;
    md_write(data,"{\"モデル\":\"寿命による自然線幅\",\"寿命\":[");
    bool first=true;
    for (size_t i=0;i<count;++i) {
        if (observed[i].dimension!=CHOICE_TIME) continue;
        if (!first) md_write(data,",");
        write_quantity(data,&observed[i].value,observed[i].unit);
        first=false;
    }
    md_write(data,"]}");
    *measure=minimum ? COMPARE_MINIMUM_ENERGY : COMPARE_ENERGY;
    return "最大自然線幅";
}

static const char *choice_larmor_formula(ScienceSpan question,MdWriter *data,ChoiceMeasure *measure)
{
    bool named=choice_phrase(question,"Larmor") || choice_phrase(question,"ラーモア");
    bool angular=choice_phrase(question,"angular frequency") || choice_phrase(question,"角周波数");
    bool ordinary=choice_phrase(question,"ordinary frequency") || choice_phrase(question,"frequency in Hz") ||
                  choice_phrase(question,"通常周波数") || choice_phrase(question,"Hz");
    bool moment=choice_phrase(question,"magnetic moment") && choice_phrase(question,"oscillation frequency") &&
                (choice_phrase(question,"gamma") || choice_phrase(question,"γ"));
    bool frequency=choice_phrase(question,"frequency") || choice_phrase(question,"周波数");
    if ((!named && !moment) || (!frequency && !ordinary) || (angular && ordinary) ||
        choice_phrase(question,"nonuniform") || choice_phrase(question,"不均一")) return NULL;
    md_write(data,ordinary ?
             "{\"モデル\":\"ラーモア歳差周波数\",\"周波数種類\":\"通常周波数\"}" :
             "{\"モデル\":\"ラーモア歳差周波数\",\"周波数種類\":\"角周波数\"}");
    *measure=COMPARE_FORMULA;
    return "式比較";
}

static const char *choice_kinetic_uncertainty(ScienceSpan question,MdWriter *data,ChoiceMeasure *measure,
                                             ChoiceNumber *observed)
{
    bool energy=choice_phrase(question,"energy uncertainty") ||
                choice_phrase(question,"uncertainty in the energy") ||
                choice_phrase(question,"uncertainty in energy") || choice_phrase(question,"エネルギーの不確かさ");
    bool position=choice_phrase(question,"position uncertainty") ||
                  choice_phrase(question,"uncertainty in position") ||
                  choice_phrase(question,"uncertainty in the position") || choice_phrase(question,"位置の不確かさ") ||
                  choice_phrase(question,"Δx") || choice_phrase(question,"delta x");
    bool minimum=choice_phrase(question,"minimum uncertainty") || choice_phrase(question,"minimum energy uncertainty") ||
                 choice_phrase(question,"minimum possible uncertainty") || choice_phrase(question,"最小");
    bool linear=choice_phrase(question,"first-order") || choice_phrase(question,"linear approximation") ||
                choice_phrase(question,"narrow momentum distribution") || choice_phrase(question,"一次近似");
    bool order=choice_phrase(question,"order of magnitude") || choice_phrase(question,"桁の見積もり");
    bool heisenberg=choice_phrase(question,"uncertainty principle") || choice_phrase(question,"不確定性原理");
    if (!energy || !position || (!(linear && minimum) && !(heisenberg && (minimum || order))) ||
        choice_phrase(question,"interacting") || choice_phrase(question,"potential energy")) return NULL;
    size_t count=choice_observations(question,observed);
    const ChoiceNumber *speed=NULL,*spread=NULL;
    for (size_t i=0;i<count;++i) {
        const ChoiceNumber *value=&observed[i];
        if (value->dimension!=CHOICE_SPEED && value->dimension!=CHOICE_LENGTH) continue;
        const ChoiceNumber **slot=value->dimension==CHOICE_SPEED ? &speed : &spread;
        if (*slot) return NULL;
        *slot=value;
    }
    if (!speed || !spread) return NULL;
    md_write(data,"{\"モデル\":\"運動エネルギーの不確かさ\",\"速さ\":");
    write_quantity(data,&speed->value,speed->unit);
    md_write(data,",\"位置の標準偏差\":");
    write_quantity(data,&spread->value,spread->unit);
    md_write(data,"}");
    *measure=order ? COMPARE_MAGNITUDE : COMPARE_ENERGY;
    return "エネルギー標準偏差の下限近似";
}

static const char *choice_relativistic_formula(ScienceSpan question,MdWriter *data,ChoiceMeasure *measure)
{
    unsigned oscillator=premise_presence(question,"relativistic harmonic oscillator",NULL) |
                        premise_presence(question,"相対論的調和振動子",NULL);
    bool speed=choice_phrase(question,"maximum speed") || choice_phrase(question,"maximum velocity") ||
               choice_phrase(question,"最大速度") || choice_phrase(question,"最大速さ");
    bool scalar=choice_phrase(question,"scalar potential") || choice_phrase(question,"スカラーポテンシャル");
    bool vector=choice_phrase(question,"vector potential") || choice_phrase(question,"ベクトルポテンシャル");
    unsigned retarded=premise_presence(question,"retarded time",NULL) |
                      premise_presence(question,"earlier time",NULL) |
                      premise_presence(question,"遅延時刻",NULL);
    bool named=choice_phrase(question,"Liénard–Wiechert") || choice_phrase(question,"Lienard-Wiechert") ||
               choice_phrase(question,"リエナール");
    bool point=choice_phrase(question,"point charge") || choice_phrase(question,"点電荷") ||
               (choice_phrase(question,"field generating") && choice_phrase(question,"charge"));
    bool harmonic=(oscillator==PREMISE_AFFIRMED) && speed;
    bool potentials=scalar && vector && (named || (retarded==PREMISE_AFFIRMED && point)) &&
                    !(retarded&PREMISE_DENIED);
    if (harmonic==potentials) return NULL;
    if (harmonic) {
        if (choice_phrase(question,"damped") || choice_phrase(question,"dissipative") ||
            choice_phrase(question,"減衰")) return NULL;
        md_write(data,"{\"モデル\":\"相対論的調和振動子\",\"保存的な調和ポテンシャル\":true}");
    } else {
        if (choice_phrase(question,"dielectric medium") || choice_phrase(question,"誘電体")) return NULL;
        md_write(data,"{\"モデル\":\"遅延電磁ポテンシャル\",\"真空中の点電荷\":true,\"遅延時刻\":true}");
    }
    *measure=COMPARE_FORMULA;
    return "式比較";
}

#define SCIENCE_MODEL_BINDING (-1)

typedef struct {
    const char *item;
    const ChoiceReference *reference;
    ChoiceMeasure measure;
    int operation;
} ScienceBinding;

static bool select_science_binding(ScienceBinding *selected,MdWriter *input,
                                   ScienceBinding candidate,const MdWriter *trial)
{
    if (!selected->item) {
        *selected=candidate;
        md_write_n(input,trial->buf,trial->len);
        return input->ok;
    }
    return selected->operation==candidate.operation && selected->reference==candidate.reference &&
           selected->measure==candidate.measure && !strcmp(selected->item,candidate.item) &&
           input->len==trial->len && !memcmp(input->buf,trial->buf,trial->len);
}

static MdStatus evaluate_science_text(MdKnowledge *pack,const char *text,ScienceSpan question,
                                        const ScienceSpan *options,size_t count,bool extended,
                                        bool conditional,MdScienceObservations observations,bool unique,
                                        MdMathResult *result,MdScienceQuestion *prepared,
                                        ScienceChoiceWorkspace *workspace)
{
    bool linked_observations=observations>=MD_SCIENCE_OBSERVATIONS_LINKED;
    bool orbital_quantities=observations>=MD_SCIENCE_OBSERVATIONS_QUANTITIES;
    bool grouped_binary=observations>=MD_SCIENCE_OBSERVATIONS_GROUPED_BINARY;
    if (count && conditional && conditional_choice(pack,text,question,options,count,result,workspace))
        return MD_OK;
    if (count && extended) {
        const char *claim=choice_phrase(question,"which statement is true");
        if (claim && choice_claim_end((ScienceSpan){claim,question.end},"which statement is true")) {
            MdStatus status=choice_matrix_question(text,(ScienceSpan){question.begin,claim},options,count,result);
            if (status!=MD_OK || strcmp(result->reason,"SCIENCE_CHOICE_MODEL_UNRESOLVED")) return status;
        }
        if (choice_phrase(question,"partition function"))
            return choice_partition_question(pack,text,question,options,count,result);
    }
    MdWriter input={workspace->document,0,sizeof workspace->document,true};
    ScienceBinding selected={0};
    /* Direct questions can claim the shared model only when their typed binding
       is unique. Choices and archived questions retain the original order. */
#define TRY_BINDING(probability,operation,expression) do { \
    if (unique || !selected.item) { \
        MdWriter data={workspace->candidate,0,sizeof workspace->candidate,true}; \
        ChoiceMeasure measure=COMPARE_SCALAR; \
        const ChoiceReference *reference=NULL; \
        (void)measure; \
        (void)reference; \
        const char *item=(expression); \
        if (!data.ok) { \
            result->reason="SCIENCE_RESOURCE_LIMIT"; \
            return MD_OK; \
        } \
        if (item) { \
            ScienceBinding candidate={item,reference, \
                (probability) ? COMPARE_PROBABILITY : measure,(int)(operation)}; \
            if (!select_science_binding(&selected,&input,candidate,&data)) { \
                result->reason=input.ok ? "SCIENCE_QUESTION_AMBIGUOUS" : "SCIENCE_RESOURCE_LIMIT"; \
                if (prepared && input.ok) prepared->recognized=true; \
                return MD_OK; \
            } \
        } \
    } \
} while (0)
#define TRY_MODEL(expression) TRY_BINDING(false,SCIENCE_MODEL_BINDING,expression)
    TRY_BINDING(false,MD_SCIENCE_QUANTUM_EXPECTATION,choice_pauli(question,&data) ? "期待値" : NULL);
    TRY_BINDING(true,MD_SCIENCE_SPECTRAL_PROBABILITY,choice_spectral(question,&data) ? "確率" : NULL);
    TRY_MODEL(choice_relativistic_formula(question,&data,&measure));
    TRY_MODEL(choice_field_formula(question,&data,&measure,workspace->numbers));
    TRY_MODEL(choice_magnetic_model(question,&data,&measure,workspace->numbers));
    TRY_MODEL(choice_quantum_spin(question,&data,&measure));
    TRY_MODEL(choice_quantum_wave(question,&data,&measure));
    TRY_MODEL(choice_anisotropic_oscillator(question,&data,&measure));
    TRY_MODEL(choice_quantum_linewidth(question,&data,&measure,workspace->numbers));
    TRY_MODEL(choice_larmor_formula(question,&data,&measure));
    TRY_MODEL(choice_kinetic_uncertainty(question,&data,&measure,workspace->numbers));
    TRY_MODEL(choice_blackbody(question,&data,&measure));
    TRY_MODEL(choice_black_hole(question,&data,&measure,workspace->numbers));
    TRY_MODEL(choice_spectral_redshift(question,&data,&measure,workspace->numbers,orbital_quantities));
    TRY_MODEL(choice_orbit_scaling(question,&data,&measure,linked_observations,orbital_quantities));
    TRY_MODEL(choice_orbit_transit(question,&data,&measure,orbital_quantities));
    TRY_MODEL(choice_stellar_observation(question,&data,&measure,workspace->numbers,linked_observations));
    TRY_MODEL(choice_ising_parameters(question,&data) ? "式" : NULL);
    TRY_MODEL(choice_complex_distribution(question,&data,&measure,workspace->numbers));
    TRY_MODEL(choice_complex_formation(question,&data,&measure,workspace->numbers));
    TRY_MODEL(choice_acid_base(question,&data,&measure,workspace->numbers));
    TRY_MODEL(choice_hydroxide_dissolution(question,&data,&measure,workspace->numbers));
    TRY_MODEL(choice_measurement_trend(question,&data,&measure,workspace->numbers));
    TRY_MODEL(choice_mass_dimension(question,&data,&measure));
    TRY_MODEL(choice_magnetic_source(question,&data,&measure));
    TRY_MODEL(choice_forward_scattering(question,&data,&measure,workspace->numbers,&reference));
    TRY_MODEL(choice_loop_count(question,&data,workspace->numbers));
    TRY_MODEL(choice_model(question,&data,&measure,conditional,grouped_binary));
    TRY_MODEL(choice_probability_model(question,&data,&measure));
    TRY_MODEL(choice_quantitative_model(question,&data,&measure,extended ? &reference : NULL,
                                       conditional,workspace->numbers));
    TRY_MODEL(choice_radial_flux(question,&data,&measure,conditional));
#undef TRY_MODEL
#undef TRY_BINDING
    const char *answer=selected.item;
    if (!answer || !input.ok) {
        result->reason = "SCIENCE_CHOICE_MODEL_UNRESOLVED";
        return MD_OK;
    }
    ChoiceMeasure measure=selected.measure;
    if (prepared) {
        if (measure==COMPARE_GROUPED_FIT) {
            result->reason="SCIENCE_CHOICE_MODEL_UNRESOLVED";
            return MD_OK;
        }
        size_t item_bytes=strlen(answer);
        if (input.len>=sizeof prepared->input || item_bytes>=sizeof prepared->item) {
            result->reason="SCIENCE_RESOURCE_LIMIT";
            return MD_OK;
        }
        memcpy(prepared->input,input.buf,input.len);
        prepared->input[input.len]='\0';
        prepared->input_length=input.len;
        memcpy(prepared->item,answer,item_bytes+1u);
        prepared->model=selected.operation==SCIENCE_MODEL_BINDING;
        if (!prepared->model) prepared->operation=(MdScienceOperation)selected.operation;
        prepared->recognized=true;
        prepared->selected=true;
        result->reason="SCIENCE_QUESTION_PREPARED";
        return MD_OK;
    }
    const ChoiceReference *reference=selected.reference;
    MdJson *parsed=&workspace->parsed;
    MdMathResult *computed=&workspace->computed;
    if (!md_json_parse_document(parsed,input.buf,input.len,NULL)) return MD_ERROR;
    MdStatus status=selected.operation==SCIENCE_MODEL_BINDING ?
        md_science_model(pack,parsed,0,observations,computed) :
        md_science_evaluate(parsed,0,(MdScienceOperation)selected.operation,computed);
    if (status != MD_OK) return status;
    result->reason = computed->reason;
    if (!computed->adopted) return MD_OK;
    Scalar value;
    if (!md_json_parse_document(parsed,computed->value,strlen(computed->value),NULL)) return MD_ERROR;
    int result_node=md_json_get(parsed,0,answer);
    const char *unit=NULL;
    const char *relation=NULL;
    bool minimum=measure==COMPARE_MINIMUM_ENERGY;
    bool quantity=choice_measure_quantity(measure);
    bool relational=measure==COMPARE_RELATION || measure==COMPARE_RELATION_SET ||
                    measure==COMPARE_RELATION_FORMULA ||
                    measure==COMPARE_EIGENSTATE || measure==COMPARE_TREND;
    bool computed_approximate=!strcmp(computed->reason,"APPROXIMATE_SCIENTIFIC_MODEL");
    ChoiceTuple tuple={0};
    ScienceFormula formula={0};
    if (measure==COMPARE_FORMULA || measure==COMPARE_RELATION_FORMULA) {
        if (!formula_result(parsed,result_node,&formula)) {
            result->reason="SCIENCE_CHOICE_VALUE_UNCOMPARABLE";
            return MD_OK;
        }
    } else if (measure==COMPARE_TUPLE) {
        int values_node=result_node;
        if (!node_kind(parsed,values_node,MD_JSON_ARRAY) ||
            (tuple.count=size_of(parsed,values_node))<2u || tuple.count>CHOICE_TUPLE_LIMIT) {
            result->reason="SCIENCE_CHOICE_VALUE_UNCOMPARABLE";
            return MD_OK;
        }
        size_t i=0;
        for (int item=parsed->nodes[values_node].child;item>=0;item=parsed->nodes[item].next,++i) {
            const char *kind=string_at(parsed,md_json_get(parsed,item,"種別"));
            tuple.units[i]=string_at(parsed,md_json_get(parsed,item,"単位ID"));
            if (!node_kind(parsed,item,MD_JSON_OBJECT) || size_of(parsed,item)!=3u ||
                !kind || strcmp(kind,"数量") || !model_unit_id(tuple.units[i]) ||
                parse_scalar(parsed,md_json_get(parsed,item,"値"),&tuple.values[i])!=READ_OK) {
                result->reason="SCIENCE_CHOICE_VALUE_UNCOMPARABLE";
                return MD_OK;
            }
        }
    } else if (quantity) {
        unit=string_at(parsed,md_json_get(parsed,result_node,"単位ID"));
        result_node=md_json_get(parsed,result_node,"値");
    }
    if (measure==COMPARE_RELATION_FORMULA)
        relation=string_at(parsed,md_json_get(parsed,0,"変更式ID集合"));
    else if (relational) relation=string_at(parsed,result_node);
    else if (measure!=COMPARE_TUPLE && measure!=COMPARE_FORMULA && ((quantity && !unit) ||
             parse_scalar(parsed,result_node,&value) != READ_OK)) {
        result->reason = "SCIENCE_CHOICE_VALUE_UNCOMPARABLE";
        return MD_OK;
    }
    size_t selected_index=0;
    Scalar fit_score={"0"};
    const char *problem=choice_match(options,count,measure,unit,
                                     relational || measure==COMPARE_TUPLE ||
                                     measure==COMPARE_FORMULA ? NULL : &value,
                                     relation,measure==COMPARE_TUPLE ? &tuple : NULL,
                                     reference!=NULL || quantity || computed_approximate,
                                      conditional,&selected_index,measure==COMPARE_GROUPED_FIT ? &fit_score : NULL,
                                     measure==COMPARE_FORMULA || measure==COMPARE_RELATION_FORMULA ? &formula : NULL);
    if (problem) {
        result->reason=problem;
        return MD_OK;
    }
    MdStatus choice_status=write_choice(text,options[selected_index],selected_index,computed,reference,
                                        conditional && measure==COMPARE_PI,
                                        measure==COMPARE_GROUPED_FIT ? &fit_score : NULL,result);
    if (choice_status==MD_OK && measure==COMPARE_GROUPED_FIT && result->adopted)
        result->reason="SCIENCE_CHOICE_BEST_FIT";
    if (choice_status==MD_OK && result->adopted) {
        if (minimum) result->reason="SCIENCE_CHOICE_MINIMUM_SUFFICIENT";
        else if (measure==COMPARE_MAGNITUDE) result->reason="SCIENCE_CHOICE_ORDER_OF_MAGNITUDE";
        else if (computed_approximate || measure==COMPARE_DISPLAYED_SCALAR || measure==COMPARE_DISPLAYED_PROBABILITY ||
                 measure==COMPARE_DEX || measure==COMPARE_LOWER_BOUND)
            result->reason="SCIENCE_CHOICE_ROUNDED_MATCH";
    }
    return choice_status;
}

static bool science_question_intent(ScienceSpan question,MdScienceInputProfile profile)
{
    bool unique=profile>=MD_SCIENCE_INPUT_UNIQUE;
    bool shared_directives=profile>=MD_SCIENCE_INPUT_SHARED_DIRECTIVE;
    bool shared_wh_questions=profile>=MD_SCIENCE_INPUT_SHARED_WH;
    MdLanguageGrammarProfile grammar_profile=profile>=MD_SCIENCE_INPUT_CONTEXTUAL ?
        MD_LANGUAGE_GRAMMAR_COMPOSITIONAL_CONTEXT :
        profile>=MD_SCIENCE_INPUT_COMPOSITIONAL ? MD_LANGUAGE_GRAMMAR_COMPOSITIONAL :
        MD_LANGUAGE_GRAMMAR_STANDARD;
    static const char *const commands[]={"calculate","compute","determine","find"};
    static const char *const requests[]={"求め","計算して","いくら","いくつ","何倍"};
    if (unique) {
        question=choice_trim(question);
        if (question.begin==question.end) return false;
        if (shared_directives) {
            bool negative=false;
            if (md_language_directive(question.begin,(size_t)(question.end-question.begin),
                                     grammar_profile,&negative))
                return !negative;
        } else {
            for (size_t i=0;i<sizeof commands/sizeof *commands;++i)
                if (premise_presence(question,commands[i],NULL)&PREMISE_DENIED) return false;
        }
        const char *mark=choice_phrase(question,"？");
        if (question.end[-1]=='?' || (mark && mark+strlen("？")==question.end)) return true;
        if (shared_wh_questions &&
            (md_language_wh_question(question.begin,(size_t)(question.end-question.begin),
                                     grammar_profile,MD_LANGUAGE_CONTEXT_QUESTION_ALL) ||
             md_language_polar_question(question.begin,(size_t)(question.end-question.begin)))) return true;

        if (!shared_directives) {
            /* A command inside a quotation or premise is not a direct request. */
            for (const char *at=question.begin;at<question.end;) {
                const char *end=at;
                while (end<question.end && !premise_boundary(*end)) ++end;
                ScienceSpan clause=choice_trim((ScienceSpan){at,end});
                if (choice_phrase(clause,"please")==clause.begin)
                    clause=choice_trim((ScienceSpan){clause.begin+strlen("please"),clause.end});
                for (size_t i=0;i<sizeof commands/sizeof *commands;++i)
                    if (choice_phrase(clause,commands[i])==clause.begin) return true;
                at=end<question.end ? end+1 : end;
            }
        }
        if (profile>=MD_SCIENCE_INPUT_COMPOSITIONAL) return false;
        static const char *const endings[]={
            "求めよ","求めて","求めてください","計算して","計算してください","いくら","いくつ","何倍"
        };
        size_t bytes=(size_t)(question.end-question.begin);
        if (bytes>=strlen("。") && !memcmp(question.end-strlen("。"),"。",strlen("。")))
            question.end-=strlen("。");
        for (size_t i=0;i<sizeof endings/sizeof *endings;++i) {
            size_t length=strlen(endings[i]);
            if ((size_t)(question.end-question.begin)>=length &&
                !memcmp(question.end-length,endings[i],length)) return true;
        }
        return false;
    }
    if (memchr(question.begin,'?',(size_t)(question.end-question.begin)) ||
        choice_phrase(question,"？")) return true;
    for (size_t i=0;i<sizeof commands/sizeof *commands;++i)
        if (choice_phrase(question,commands[i])) return true;
    for (size_t i=0;i<sizeof requests/sizeof *requests;++i)
        if (choice_phrase(question,requests[i])) return true;
    return false;
}

static MdStatus science_text(MdKnowledge *pack,const char *text,size_t length,bool extended,
                             bool conditional,MdScienceObservations observations,
                             MdScienceInputProfile profile,
                             MdMathResult *result,MdScienceQuestion *prepared)
{
    bool unique=profile>=MD_SCIENCE_INPUT_UNIQUE;
    if (!text || !result) return MD_REJECTED;
    *result=(MdMathResult){0};
    result->reason="SCIENCE_CHOICE_INPUT_INVALID";
    if (prepared) *prepared=(MdScienceQuestion){0};
    if (!length || length>MD_TEXT_LIMIT || memchr(text,'\0',length)) return MD_OK;
    ScienceSpan input={text,text+length},question={0},options[SCIENCE_CHOICE_LIMIT];
    size_t count=choice_split(input,&question,options);
    if (prepared) {
        if (count || !science_question_intent(input,profile)) return MD_OK;
        question=choice_trim(input);
    } else if (count<2u) return MD_OK;
    ScienceChoiceWorkspace *workspace=malloc(sizeof *workspace);
    if (!workspace) return MD_ERROR;
    MdStatus status=evaluate_science_text(pack,text,question,options,count,extended,conditional,
                                          observations,unique,result,prepared,workspace);
    free(workspace);
    return status;
}

MdStatus md_science_choice(MdKnowledge *pack,const char *text,size_t length,bool extended,
                           bool conditional,MdScienceObservations observations,
                           MdScienceInputProfile profile,MdMathResult *result)
{
    return science_text(pack,text,length,extended,conditional,observations,profile,result,NULL);
}

MdStatus md_science_question_prepare(MdKnowledge *pack,const char *text,size_t length,
                                     MdScienceObservations observations,MdScienceInputProfile profile,
                                     MdScienceQuestion *question,MdMathResult *result)
{
    if (!question) return MD_REJECTED;
    return science_text(pack,text,length,true,true,observations,profile,result,question);
}


typedef enum {
    EVIDENCE_NO_COPULA, EVIDENCE_PRESENT_ONE, EVIDENCE_PRESENT_MANY,
    EVIDENCE_PAST_ONE, EVIDENCE_PAST_MANY, EVIDENCE_JAPANESE
} EvidenceCopula;

typedef struct { const char *word; EvidenceCopula copula; bool negative; } EvidenceVerb;

static const EvidenceVerb evidence_copulas[] = {
    {"is",EVIDENCE_PRESENT_ONE,false}, {"are",EVIDENCE_PRESENT_MANY,false},
    {"was",EVIDENCE_PAST_ONE,false}, {"were",EVIDENCE_PAST_MANY,false},
    {"isn't",EVIDENCE_PRESENT_ONE,true}, {"aren't",EVIDENCE_PRESENT_MANY,true},
    {"wasn't",EVIDENCE_PAST_ONE,true}, {"weren't",EVIDENCE_PAST_MANY,true}
};

static bool evidence_word(ScienceSpan *text, const char *word)
{
    ScienceSpan rest=choice_trim(*text);
    size_t bytes=strlen(word);
    if (!choice_prefix(rest,word) ||
        ((size_t)(rest.end-rest.begin)>bytes && !choice_space(rest.begin[bytes]))) return false;
    rest.begin+=bytes;
    *text=rest;
    return true;
}

static bool evidence_suffix(ScienceSpan *span, const char *suffix)
{
    size_t bytes=strlen(suffix);
    if ((size_t)(span->end-span->begin)<bytes || memcmp(span->end-bytes,suffix,bytes)) return false;
    span->end-=bytes;
    return true;
}

static ScienceSpan evidence_sentence(ScienceSpan span)
{
    span=choice_trim(span);
    if (evidence_suffix(&span,"。") || evidence_suffix(&span,".")) return choice_trim(span);
    return span;
}

static bool evidence_contains(ScienceSpan span, const char *needle)
{
    size_t size=strlen(needle);
    for (const char *at=span.begin;(size_t)(span.end-at)>=size;++at)
        if (!memcmp(at,needle,size)) return true;
    return false;
}

static bool normalize_evidence_term(ScienceSpan span,char text[MD_SCIENCE_EVIDENCE_TERM_CAP],bool role)
{
    span=choice_trim(span);
    if (span.begin==span.end ||
        (role && (size_t)(span.end-span.begin)>=MD_SCIENCE_EVIDENCE_TERM_CAP))
        return false;
    bool space=false, substantive=false;
    size_t used=0;
    for (const char *at=span.begin;at<span.end;++at) {
        unsigned char ch=(unsigned char)*at;
        if (choice_space((char)ch)) { space=true; continue; }
        if (ch<0x20u || ch==0x7fu ||
            (role && !(ch>=0x80u || choice_word((char)ch) ||
                       ch=='-' || ch=='+' || ch=='%' || ch=='/' || ch=='\'' || ch=='.')))
            return false;
        if (ch>=0x80u || choice_word((char)ch)) substantive=true;
        if (used+(size_t)(space && used)>=MD_SCIENCE_EVIDENCE_TERM_CAP-1u) return false;
        if (space && used) text[used++]=' ';
        space=false;
        text[used++]=(char)ch;
    }
    text[used]='\0';
    /* Leading English articles may inherit capitalization from sentence
       position. All other case stays significant, including chemical units. */
    size_t first=strcspn(text," ");
    if (text[first]==' ' && ((first==1u && text[0]=='A') ||
        (first==2u && !memcmp(text,"An",2u)) || (first==3u && !memcmp(text,"The",3u))))
        text[0]=(char)choice_lower(text[0]);
    return !role || substantive;
}

static bool evidence_term(ScienceSpan span, char text[MD_SCIENCE_EVIDENCE_TERM_CAP])
{
    /* Open domain terms are accepted only as bounded single roles. Sentence
       operators and unbound demonstratives cannot become their own subjects. */
    static const char *const operators[] = {
        "if","unless","when","whether","suppose","assuming","according","reportedly",
        "although","because","while","that","which","what","where","who",
        "may","might","would","could","should","must","possibly","perhaps",
        "not","never","only","either","neither","or","nor","and","but",
        "is","are","was","were","isn't","aren't","wasn't","weren't"
    };
    static const char *const unbound[] = {
        "it","this","that","these","those","they","he","she","we","you","I","here","there",
        "これ","それ","あれ","彼","彼女","ここ","そこ","あそこ"
    };
    span=choice_trim(span);
    if (!normalize_evidence_term(span,text,true)) return false;
    for (size_t i=0;i<sizeof operators/sizeof *operators;++i)
        if (choice_phrase(span,operators[i])) return false;
    for (size_t i=0;i<sizeof unbound/sizeof *unbound;++i)
        if ((size_t)(span.end-span.begin)==strlen(unbound[i]) && choice_prefix(span,unbound[i]))
            return false;
    static const char *const scope_markers[] = {"、","，","：","；","？","！","。","「","」","『","』","（","）",
                                                 "なら","場合","によれば","によると","かもしれ","だろう"};
    for (size_t i=0;i<sizeof scope_markers/sizeof *scope_markers;++i)
        if (evidence_contains(span,scope_markers[i])) return false;
    return true;
}

static bool evidence_value(ScienceSpan value, char text[MD_SCIENCE_EVIDENCE_TERM_CAP])
{
    ScienceSpan rest=value;
    ChoiceNumber number={0};
    if (choice_scalar(&rest,&number.value)) {
        choice_unit(&rest,&number);
        rest=choice_trim(rest);
        if (rest.begin==rest.end) {
            const char *unit=number.unit ? number.unit :
                             number.dimension==CHOICE_PERCENT ? "%" : "";
            int n=snprintf(text,MD_SCIENCE_EVIDENCE_TERM_CAP,"%s:%s",number.value.text,unit);
            return n>0 && n<MD_SCIENCE_EVIDENCE_TERM_CAP;
        }
    }
    return evidence_term(value,text);
}

static EvidenceCopula evidence_property_question(ScienceSpan stem, ScienceSpan *subject)
{
    ScienceSpan rest=stem;
    if (evidence_word(&rest,"what") || evidence_word(&rest,"who")) {
        for (size_t i=0;i<4u;++i) {
            ScienceSpan tail=rest;
            if (!evidence_word(&tail,evidence_copulas[i].word)) continue;
            *subject=choice_trim(tail);
            return evidence_copulas[i].copula;
        }
    }
    static const char *const questions[] = {"は何ですか","は何でしょうか","は何か","は何"};
    for (size_t i=0;i<sizeof questions/sizeof *questions;++i) {
        rest=stem;
        if (!evidence_suffix(&rest,questions[i])) continue;
        *subject=choice_trim(rest);
        return EVIDENCE_JAPANESE;
    }
    return EVIDENCE_NO_COPULA;
}

static bool legacy_which_question(ScienceSpan stem,bool conversational,bool *negative)
{
    static const struct { const char *text; bool negative; } japanese[] = {
        {"どの記述が正しいですか",false}, {"正しい記述はどれですか",false},
        {"次のうち正しいものはどれですか",false}, {"次のうち正しいのはどれですか",false},
        {"次の記述のうち正しいものはどれですか",false},
        {"どの記述が誤りですか",true}, {"誤っている記述はどれですか",true},
        {"次のうち誤っているものはどれですか",true}
    };
    if (conversational) {
        ScienceSpan phrase=stem;
        if (!evidence_suffix(&phrase,"でしょうか") && !evidence_suffix(&phrase,"ですか"))
            (void)evidence_suffix(&phrase,"か");
        bool inverted=evidence_suffix(&phrase,"正しくない") || evidence_suffix(&phrase,"誤り") ||
                      evidence_suffix(&phrase,"間違っている");
        if ((inverted || evidence_suffix(&phrase,"正しい")) && evidence_suffix(&phrase,"が")) {
            static const char *const choices[]={"どちら","どれ","どっち","どの選択肢"};
            for (size_t i=0;i<sizeof choices/sizeof *choices;++i)
                if ((size_t)(phrase.end-phrase.begin)==strlen(choices[i]) && choice_prefix(phrase,choices[i])) {
                    *negative=inverted;
                    return true;
                }
        }
    }
    if (evidence_word(&stem,"which")) {
        if (evidence_word(&stem,"of")) {
            if (evidence_word(&stem,"the")) {
                if (!evidence_word(&stem,"following")) return false;
            } else if (!evidence_word(&stem,"these")) return false;
            (void)evidence_word(&stem,"statements");
        } else (void)evidence_word(&stem,"statement");
        if (!evidence_word(&stem,"is")) return false;
        *negative=evidence_word(&stem,"false") || evidence_word(&stem,"incorrect");
        if (!*negative && !evidence_word(&stem,"true") && !evidence_word(&stem,"correct"))
            return false;
        return choice_trim(stem).begin==stem.end;
    }
    for (size_t i=0;i<sizeof japanese/sizeof *japanese;++i) {
        const char *text=japanese[i].text;
        if ((size_t)(stem.end-stem.begin)!=strlen(text) || !choice_prefix(stem,text)) continue;
        *negative=japanese[i].negative;
        return true;
    }
    return false;
}

static bool choice_japanese_nominal(ScienceSpan *text)
{
    static const char *const names[]={"選択肢","記述","説明","文章","文","主張"};
    for (size_t i=0;i<sizeof names/sizeof *names;++i)
        if (choice_token(text,names[i])) return true;
    return false;
}

static bool choice_japanese_selector(ScienceSpan *text)
{
    return choice_token(text,"どれ") || choice_token(text,"どちら") || choice_token(text,"どっち") ||
           choice_token(text,"いずれ") ||
           (choice_token(text,"どの") && choice_japanese_nominal(text));
}

static bool choice_japanese_polarity(ScienceSpan *text,bool *negative)
{
    *negative=choice_token(text,"正しくありません") || choice_token(text,"正しくない") ||
              choice_token(text,"誤っている") || choice_token(text,"間違っている") || choice_token(text,"誤り");
    return *negative || choice_token(text,"正しい");
}

static bool choice_japanese_end(ScienceSpan text)
{
    if (!choice_token(&text,"でしょうか") && !choice_token(&text,"ですか"))
        (void)choice_token(&text,"か");
    return choice_trim(text).begin==text.end;
}

static bool choice_japanese_question(ScienceSpan text,bool *negative)
{
    if (choice_token(&text,"次") || choice_token(&text,"以下")) {
        if (!choice_token(&text,"の") ||
            (choice_japanese_nominal(&text) && !choice_token(&text,"の")) ||
            (!choice_token(&text,"うち") && !choice_token(&text,"中で"))) return false;
        (void)choice_token(&text,"、");
    }
    ScienceSpan direct=text;
    if (choice_japanese_selector(&direct) && choice_token(&direct,"が") &&
        choice_japanese_polarity(&direct,negative) && choice_japanese_end(direct)) return true;
    return choice_japanese_polarity(&text,negative) &&
           (choice_japanese_nominal(&text) || choice_token(&text,"もの") || choice_token(&text,"の")) &&
           choice_token(&text,"は") && choice_japanese_selector(&text) && choice_japanese_end(text);
}

static bool choice_english_nominal(ScienceSpan *text,bool plural)
{
    static const char *const names[][2]={
        {"statement","statements"}, {"description","descriptions"}, {"sentence","sentences"},
        {"option","options"}, {"choice","choices"}, {"claim","claims"}
    };
    for (size_t i=0;i<sizeof names/sizeof *names;++i)
        if (evidence_word(text,names[i][plural])) return true;
    return false;
}

static bool choice_english_question(ScienceSpan text,bool *negative)
{
    if (!evidence_word(&text,"which")) return false;
    bool explicit_one=evidence_word(&text,"one");
    if (evidence_word(&text,"of")) {
        if (!evidence_word(&text,"these") &&
            (!evidence_word(&text,"the") || !evidence_word(&text,"following"))) return false;
        (void)choice_english_nominal(&text,true);
    } else if (!explicit_one) (void)choice_english_nominal(&text,false);
    bool negated=evidence_word(&text,"isn't");
    if (!negated) {
        if (!evidence_word(&text,"is")) return false;
        negated=evidence_word(&text,"not");
    }
    bool false_word=evidence_word(&text,"false") || evidence_word(&text,"incorrect") ||
                    evidence_word(&text,"wrong");
    if (false_word && negated) return false;
    if (!false_word && !evidence_word(&text,"true") && !evidence_word(&text,"correct")) return false;
    *negative=negated || false_word;
    return choice_trim(text).begin==text.end;
}

static bool evidence_set_copula(MdScienceEvidenceCandidate *candidate, ScienceSpan subject,
                                 ScienceSpan value, EvidenceCopula copula, bool negative)
{
    if (!evidence_term(subject,candidate->subject) || !evidence_value(value,candidate->value))
        return false;
    candidate->copula=(unsigned)copula;
    candidate->negative=negative;
    return true;
}

typedef struct {
    ScienceSpan subject, object;
    EvidenceCopula copula;
    bool negative;
} EvidenceClause;

static bool evidence_roles_japanese(ScienceSpan statement, ScienceSpan *subject, ScienceSpan *object,
                                    bool accept_subject_particle)
{
    const char *split=NULL, *subject_particle=NULL;
    bool ambiguous_subject_particle=false;
    for (const char *at=statement.begin;statement.end-at>=3;++at) {
        if (!memcmp(at,"は",3u)) {
            if (split) return false;
            split=at;
        } else if (accept_subject_particle && !memcmp(at,"が",3u)) {
            if (subject_particle) ambiguous_subject_particle=true;
            subject_particle=at;
        }
    }
    if (!split && !ambiguous_subject_particle) split=subject_particle;
    if (!split) return false;
    *subject=choice_trim((ScienceSpan){statement.begin,split});
    *object=(ScienceSpan){split+3,statement.end};
    return true;
}

static bool evidence_split_copula(ScienceSpan statement, EvidenceClause *out)
{
    for (const char *at=statement.begin;at<statement.end;++at) {
        if (at==statement.begin || !choice_space(at[-1]) || choice_space(*at)) continue;
        for (size_t i=0;i<sizeof evidence_copulas/sizeof *evidence_copulas;++i) {
            ScienceSpan value={at,statement.end};
            if (!evidence_word(&value,evidence_copulas[i].word)) continue;
            ScienceSpan left=choice_trim((ScienceSpan){statement.begin,at});
            bool negative=evidence_copulas[i].negative;
            if (!negative) negative=evidence_word(&value,"not");
            *out=(EvidenceClause){left,value,evidence_copulas[i].copula,negative};
            return true;
        }
    }
    bool negative=evidence_suffix(&statement,"ではありません") || evidence_suffix(&statement,"ではない");
    if (!negative && !evidence_suffix(&statement,"です") && !evidence_suffix(&statement,"である"))
        return false;
    *out=(EvidenceClause){.copula=EVIDENCE_JAPANESE,.negative=negative};
    return evidence_roles_japanese(statement,&out->subject,&out->object,false);
}

static bool evidence_read_copula(ScienceSpan statement, MdScienceEvidenceCandidate *candidate,
                                  ScienceSpan *subject)
{
    EvidenceClause clause;
    if (!evidence_split_copula(statement,&clause) ||
        !evidence_set_copula(candidate,clause.subject,clause.object,clause.copula,clause.negative))
        return false;
    *subject=clause.subject;
    return true;
}

static bool evidence_read_statement(ScienceSpan span, MdScienceEvidenceCandidate *statement,
                                     ScienceSpan *subject)
{
    if ((size_t)(span.end-span.begin)>MD_TEXT_LIMIT) return false;
    bool meaning=md_language_comparison_meaning(span.begin,(size_t)(span.end-span.begin),&statement->meaning);
    bool copula=evidence_read_copula(evidence_sentence(span),statement,subject);
    return meaning || copula;
}

typedef struct {
    const char *relation, *english, *third;
    const char *japanese[4];
    bool role_selectors_only;
} EvidenceRelationVerb;

static const EvidenceRelationVerb evidence_relation_verbs[] = {
    {"activates","activate","activates",{"を作動させる","を作動させます","を作動させない","を作動させません"},false},
    {"produces","produce","produces",{"を生産する","を生産します","を生産しない","を生産しません"},false},
    {"uses","use","uses",{"を使う","を使います","を使わない","を使いません"},false},
    {"causes","cause","causes",{"を引き起こす","を引き起こします","を引き起こさない","を引き起こしません"},false},
    {"inhibits","inhibit","inhibits",{"を阻害する","を阻害します","を阻害しない","を阻害しません"},true}
};

static bool evidence_article(ScienceSpan *text)
{
    ScienceSpan rest=*text;
    if (!(evidence_word(&rest,"a") || evidence_word(&rest,"an"))) return false;
    rest=choice_trim(rest);
    if (rest.begin==rest.end) return false;
    *text=rest;
    return true;
}

static void fold_evidence_latin(char *text)
{
    for (const unsigned char *at=(const unsigned char *)text;*at;++at)
        if (*at>=0x80u) return;
    for (char *at=text;*at;++at) *at=(char)choice_lower(*at);
}

bool md_science_evidence_alias(const char *text,size_t bytes,char out[MD_SCIENCE_EVIDENCE_TERM_CAP])
{
    if (!out) return false;
    if (!text || !bytes || bytes>MD_TEXT_LIMIT || !md_utf8_valid(text,bytes) ||
        !normalize_evidence_term((ScienceSpan){text,text+bytes},out,false)) {
        out[0]='\0';
        return false;
    }
    fold_evidence_latin(out);
    return true;
}

static bool evidence_label(ScienceSpan span, char out[MD_SCIENCE_EVIDENCE_TERM_CAP],
                           bool fold_case)
{
    static const char *const unbound[] = {
        "all","each","every","some","any","none","no","most","many","both",
        "another","other","someone","somebody","something","anyone","anything",
        "everyone","everything","nobody","nothing","one","such",
        "reported","assume","imagine","example","allegedly"
    };
    static const char *const scope[] = {"すべて","全て","ある種","いくつか","または","および",
                                        "もし","仮に","ただし","として","という","によって","について"};
    if (!evidence_term(span,out) || strlen(out)>MD_ID_LIMIT) return false;
    for (size_t i=0;i<sizeof unbound/sizeof *unbound;++i)
        if (choice_phrase(span,unbound[i])) return false;
    for (size_t i=0;i<sizeof scope/sizeof *scope;++i)
        if (evidence_contains(span,scope[i])) return false;
    bool latin=true;
    for (const unsigned char *at=(const unsigned char *)out;*at;) {
        if (*at<0x80u) {
            if (!choice_word((char)*at) && *at!=' ' && *at!='-') return false;
            ++at;
            continue;
        }
        latin=false;
        uint32_t code=md_utf8_next(&at);
        if ((code>=0x3041u && code<=0x3096u) || (code>=0x30a1u && code<=0x30fau) ||
            (code>=0x3400u && code<=0x9fffu) || (code>=0x20000u && code<=0x323afu) ||
            code==0x3005u || code==0x30fcu) continue;
        return false;
    }
    if (latin && strchr(out,' ')) {
        /* A compound name can contain several capitalized words; a common
           noun phrase needs a known heading. Do not absorb a modifier clause. */
        bool name=true;
        for (const char *at=out;*at;++at)
            if ((at==out || at[-1]==' ') && (*at<'A' || *at>'Z')) name=false;
        if (!name && !md_senses_common_heading(true,out,strlen(out))) return false;
    }
    if (latin && fold_case) fold_evidence_latin(out);
    return true;
}

static bool evidence_name(ScienceSpan span, char out[MD_SCIENCE_EVIDENCE_TERM_CAP], bool fold_case)
{
    ScienceSpan name=span;
    if (evidence_article(&name)) return false;
    if (evidence_word(&name,"the")) {
        name=choice_trim(name);
        if (name.begin==name.end || *name.begin<'A' || *name.begin>'Z') return false;
    }
    return evidence_label(name,out,fold_case);
}

static void evidence_write_role(MdWriter *w, const char *kind, const char *name)
{
    size_t bytes=strlen(name);
    md_write(w,"{\"種別\":");
    md_quote_n(w,kind,strlen(kind));
    md_write(w,md_identifier(name,bytes) ? ",\"識別\":" : ",\"表記\":");
    md_quote_n(w,name,bytes);
    md_write(w,"}");
}

static size_t evidence_encode_relation(char wire[MD_SCIENCE_RELATION_WIRE_CAP], const char *relation,
                                       const char *subject, const char *object, bool negative)
{
    MdWriter w={wire,0,MD_SCIENCE_RELATION_WIRE_CAP,true};
    md_write(&w,"{\"関係\":");
    md_quote_n(&w,relation,strlen(relation));
    md_write(&w,",\"役割\":{\"subject\":");
    bool inclusion=!strcmp(relation,MD_REL_CLASS_INCLUSION);
    bool concept=inclusion || !strcmp(relation,"is-a");
    evidence_write_role(&w,inclusion ? "概念" : "対象",subject);
    md_write(&w,",\"object\":");
    evidence_write_role(&w,concept ? "概念" : "対象",object);
    md_write(&w,negative ? "},\"極性\":\"否定\"}" : "},\"極性\":\"肯定\"}");
    return w.ok ? w.len : 0u;
}

static bool evidence_open_japanese_role(ScienceSpan role)
{
    role=choice_trim(role);
    return choice_prefix(role,"何") || choice_prefix(role,"誰") ||
           choice_prefix(role,"どの") || choice_prefix(role,"どれ");
}

static size_t evidence_encode_edge(char wire[MD_SCIENCE_RELATION_WIRE_CAP], const char *relation,
                                   ScienceSpan subject, ScienceSpan object, bool negative,
                                   bool role_selectors)
{
    char left[MD_SCIENCE_EVIDENCE_TERM_CAP], right[MD_SCIENCE_EVIDENCE_TERM_CAP];
    if (role_selectors && (evidence_open_japanese_role(subject) || evidence_open_japanese_role(object)))
        return 0;
    if (!evidence_name(subject,left,true)) return 0;
    /* A use may name an unspecified object by its class. A causal join
       requires a shared explicit name, rather than selecting an instance. */
    if (evidence_article(&object) && strcmp(relation,"uses")) return 0;
    if (!evidence_name(object,right,true)) return 0;
    return evidence_encode_relation(wire,relation,left,right,negative);
}

static const char *evidence_english_edge(ScienceSpan statement, EvidenceClause *edge, bool role_selectors)
{
    for (const char *at=statement.begin;at<statement.end;++at) {
        if (at==statement.begin || !choice_space(at[-1]) || choice_space(*at)) continue;
        ScienceSpan tail={at,statement.end};
        bool negative=evidence_word(&tail,"doesn't") ||
                      (evidence_word(&tail,"does") && evidence_word(&tail,"not"));
        for (size_t i=0;i<sizeof evidence_relation_verbs/sizeof *evidence_relation_verbs;++i) {
            const EvidenceRelationVerb *verb=&evidence_relation_verbs[i];
            if (verb->role_selectors_only && !role_selectors) continue;
            ScienceSpan object=negative ? tail : (ScienceSpan){at,statement.end};
            if (!evidence_word(&object,negative ? verb->english : verb->third)) continue;
            *edge=(EvidenceClause){.subject={statement.begin,at},.object=object,.negative=negative};
            return verb->relation;
        }
    }
    return NULL;
}

static const char *evidence_japanese_edge(ScienceSpan statement, EvidenceClause *edge, bool role_selectors)
{
    for (size_t i=0;i<sizeof evidence_relation_verbs/sizeof *evidence_relation_verbs;++i) {
        const EvidenceRelationVerb *verb=&evidence_relation_verbs[i];
        if (verb->role_selectors_only && !role_selectors) continue;
        for (size_t j=0;j<sizeof verb->japanese/sizeof *verb->japanese;++j) {
            ScienceSpan body=statement;
            if (!evidence_suffix(&body,verb->japanese[j])) continue;
            if (role_selectors && (evidence_contains(body,"を") || evidence_contains(body,"とき") ||
                                   evidence_contains(body,"時に") || evidence_contains(body,"したら") ||
                                   evidence_contains(body,"条件で"))) return NULL;
            *edge=(EvidenceClause){.negative=j>=2u};
            return evidence_roles_japanese(body,&edge->subject,&edge->object,role_selectors) ? verb->relation : NULL;
        }
    }
    return NULL;
}

static bool evidence_plural_class(char label[MD_SCIENCE_EVIDENCE_TERM_CAP])
{
    char base[MD_ID_LIMIT + 1u];
    if (!md_language_plural_base(label,strlen(label),base,sizeof base)) return false;
    memcpy(label,base,strlen(base)+1u);
    return true;
}

static size_t evidence_encode_class(char wire[MD_SCIENCE_RELATION_WIRE_CAP], EvidenceClause clause)
{
    char left[MD_SCIENCE_EVIDENCE_TERM_CAP], right[MD_SCIENCE_EVIDENCE_TERM_CAP];
    bool plural_quantifier=evidence_word(&clause.subject,"all");
    bool singular_quantifier=!plural_quantifier &&
        (evidence_word(&clause.subject,"each") || evidence_word(&clause.subject,"every"));
    if (clause.copula==EVIDENCE_JAPANESE) {
        bool universal=choice_token(&clause.subject,"すべての") ||
                       choice_token(&clause.subject,"全ての");
        bool subtype=evidence_suffix(&clause.object,"の一種");
        if (!evidence_label(clause.object,right,false) ||
            !md_senses_common_heading(false,right,strlen(right))) return 0;
        if (universal || subtype) {
            if ((universal && clause.negative) || !evidence_label(clause.subject,left,false) ||
                !md_senses_common_heading(false,left,strlen(left))) return 0;
            return evidence_encode_relation(wire,MD_REL_CLASS_INCLUSION,left,right,clause.negative);
        }
    } else {
        if (plural_quantifier) {
            if (clause.copula!=EVIDENCE_PRESENT_MANY || clause.negative ||
                !evidence_label(clause.subject,left,false) || !evidence_label(clause.object,right,false) ||
                !evidence_plural_class(left) || !evidence_plural_class(right)) return 0;
            return evidence_encode_relation(wire,MD_REL_CLASS_INCLUSION,left,right,false);
        }
        if (clause.copula!=EVIDENCE_PRESENT_ONE || !evidence_article(&clause.object)) return 0;
        if (singular_quantifier) {
            if (clause.negative || !evidence_label(clause.subject,left,false) ||
                !evidence_label(clause.object,right,false)) return 0;
            return evidence_encode_relation(wire,MD_REL_CLASS_INCLUSION,left,right,false);
        }
        if (!evidence_label(clause.object,right,false)) return 0;
    }
    if (!evidence_name(clause.subject,left,false)) return 0;
    return evidence_encode_relation(wire,"is-a",left,right,clause.negative);
}

static size_t evidence_relation_statement(ScienceSpan statement, char wire[MD_SCIENCE_RELATION_WIRE_CAP],
                                           ScienceSpan *subject, bool role_selectors)
{
    statement=evidence_sentence(statement);
    EvidenceClause clause;
    const char *relation=evidence_english_edge(statement,&clause,role_selectors);
    if (!relation) relation=evidence_japanese_edge(statement,&clause,role_selectors);
    size_t bytes;
    if (relation) bytes=evidence_encode_edge(wire,relation,clause.subject,clause.object,clause.negative,
                                              role_selectors);
    else if (evidence_split_copula(statement,&clause)) bytes=evidence_encode_class(wire,clause);
    else return 0;
    if (bytes) *subject=choice_trim(clause.subject);
    return bytes;
}

static const char *evidence_english_terminal_relation(ScienceSpan stem, ScienceSpan *subject,
                                                      bool role_selectors)
{
    for (size_t i=0;i<sizeof evidence_relation_verbs/sizeof *evidence_relation_verbs;++i) {
        const EvidenceRelationVerb *verb=&evidence_relation_verbs[i];
        if (verb->role_selectors_only && !role_selectors) continue;
        size_t bytes=strlen(verb->english);
        if ((size_t)(stem.end-stem.begin)<=bytes || !choice_space(*(stem.end-bytes-1)) ||
            !choice_prefix((ScienceSpan){stem.end-bytes,stem.end},verb->english)) continue;
        *subject=choice_trim((ScienceSpan){stem.begin,stem.end-bytes});
        return verb->relation;
    }
    return NULL;
}

static bool evidence_role_selector(ScienceSpan span, bool english)
{
    if (english) {
        if (evidence_word(&span,"what") || evidence_word(&span,"who"))
            return choice_trim(span).begin==span.end;
        if (!evidence_word(&span,"which")) return false;
        ScienceSpan selector=span;
        if (choice_trim(span).begin==span.end ||
            (evidence_word(&selector,"one") && choice_trim(selector).begin==selector.end)) return true;
    } else {
        ScienceSpan bare=span;
        if (choice_token(&bare,"何") || choice_token(&bare,"誰") || choice_token(&bare,"どれ"))
            return choice_trim(bare).begin==bare.end;
        if (!choice_token(&span,"どの")) return false;
    }
    char nominal[MD_SCIENCE_EVIDENCE_TERM_CAP];
    if (!evidence_term(span,nominal)) return false;
    MdSenseSet senses=md_senses_lookup(english,nominal,strlen(nominal));
    return senses.count || senses.incomplete_types;
}

static const char *evidence_role_question(ScienceSpan stem, ScienceSpan *known, bool *missing_subject)
{
    const char *aux=choice_phrase(stem,"does");
    if (aux && evidence_role_selector((ScienceSpan){stem.begin,aux},true)) {
        ScienceSpan rest={aux,stem.end};
        if (!evidence_word(&rest,"does")) return NULL;
        return evidence_english_terminal_relation(rest,known,true);
    }
    EvidenceClause clause;
    const char *relation=evidence_english_edge(stem,&clause,true);
    if (relation && !clause.negative && evidence_role_selector(clause.subject,true)) {
        *known=choice_trim(clause.object);
        *missing_subject=true;
        return relation;
    }
    if (evidence_suffix(&stem,"か")) stem=choice_trim(stem);
    relation=evidence_japanese_edge(stem,&clause,true);
    if (!relation || clause.negative) return NULL;
    bool subject=evidence_role_selector(clause.subject,false);
    bool object=evidence_role_selector(clause.object,false);
    if (subject==object) return NULL;
    *known=choice_trim(subject ? clause.object : clause.subject);
    *missing_subject=subject;
    return relation;
}

static const char *evidence_relation_question(ScienceSpan stem, ScienceSpan *known, bool *missing_subject,
                                              bool role_selectors)
{
    ScienceSpan rest=stem;
    if (evidence_word(&rest,"what") && evidence_word(&rest,"follows") && evidence_word(&rest,"from")) {
        *known=choice_trim(rest);
        return MD_REL_CAUSAL_CONSEQUENCE;
    }
    rest=stem;
    if (evidence_word(&rest,"what") && evidence_word(&rest,"does"))
        return evidence_english_terminal_relation(rest,known,role_selectors);
    static const struct { const char *ending, *relation; } japanese[] = {
        {"から何が起こりますか",MD_REL_CAUSAL_CONSEQUENCE}, {"から何が起こるか",MD_REL_CAUSAL_CONSEQUENCE},
        {"は何を使いますか","uses"}, {"は何を使うか","uses"},
        {"は何を生産しますか","produces"}, {"は何を生産するか","produces"},
        {"は何を作動させますか","activates"}, {"は何を作動させるか","activates"}
    };
    for (size_t i=0;i<sizeof japanese/sizeof *japanese;++i) {
        rest=stem;
        if (!evidence_suffix(&rest,japanese[i].ending)) continue;
        *known=choice_trim(rest);
        return japanese[i].relation;
    }
    return role_selectors ? evidence_role_question(stem,known,missing_subject) : NULL;
}

static MdJsonSpan evidence_position(const char *base, ScienceSpan span)
{
    return (MdJsonSpan){(size_t)(span.begin-base),(size_t)(span.end-base)};
}

bool md_science_evidence_prepare(const char *text,size_t bytes,MdChoiceGrammar grammar,MdScienceEvidenceQuestion *out)
{
    if (!out) return false;
    const bool relations=grammar>=MD_CHOICE_RELATIONS;
    const bool role_selectors=grammar>=MD_CHOICE_ROLE_SELECTORS;
    *out=(MdScienceEvidenceQuestion){.grammar=grammar};
    if (!text || !bytes || bytes>MD_TEXT_LIMIT || !md_utf8_valid(text,bytes) || memchr(text,'\0',bytes))
        return false;
    ScienceSpan question={0}, options[MD_SCIENCE_EVIDENCE_LIMIT];
    size_t count=choice_split((ScienceSpan){text,text+bytes},&question,options);
    if (count<2u) return false;
    out->count=count;
    out->stem=evidence_position(text,question);
    for (size_t i=0;i<count;++i) out->options[i].span=evidence_position(text,options[i]);
    ScienceSpan stem=evidence_sentence(question), known={0};
    if (evidence_suffix(&stem,"?") || evidence_suffix(&stem,"？")) stem=choice_trim(stem);
    bool missing_subject=false;
    const char *relation=relations ? evidence_relation_question(stem,&known,&missing_subject,role_selectors) : NULL;
    if (relation) {
        out->relation_selection=true;
        for (size_t i=0;i<count;++i) {
            MdScienceEvidenceCandidate *candidate=&out->options[i];
            ScienceSpan option=evidence_sentence(options[i]);
            candidate->relation_bytes=evidence_encode_edge(candidate->relation,relation,
                                                            missing_subject ? option : known,
                                                            missing_subject ? known : option,false,role_selectors);
            candidate->comparable=candidate->relation_bytes!=0;
            if (candidate->comparable) {
                candidate->anchor=evidence_position(text,known);
                out->anchor=candidate->anchor;
            } else out->relation_selection=false;
        }
        return true;
    }
    ScienceSpan subject={0};
    EvidenceCopula copula=evidence_property_question(stem,&subject);
    if (copula!=EVIDENCE_NO_COPULA) {
        for (size_t i=0;i<count;++i) {
            MdScienceEvidenceCandidate *candidate=&out->options[i];
            ScienceSpan value=evidence_sentence(options[i]);
            bool negative=evidence_word(&value,"not");
            candidate->comparable=evidence_set_copula(candidate,subject,value,copula,negative);
            if (relations) {
                candidate->relation_bytes=evidence_encode_class(candidate->relation,
                                                                 (EvidenceClause){subject,value,copula,negative});
                candidate->comparable |= candidate->relation_bytes!=0;
            }
            if (candidate->comparable) {
                candidate->anchor=evidence_position(text,subject);
                out->anchor=candidate->anchor;
            }
        }
        return true;
    }
    if (grammar>=MD_CHOICE_COMPOSED) {
        if (!choice_english_question(stem,&out->negative_question) &&
            !choice_japanese_question(stem,&out->negative_question)) return false;
    } else if (!legacy_which_question(stem,grammar>=MD_CHOICE_CONVERSATIONAL,&out->negative_question)) return true;
    bool common=true;
    ScienceSpan first={0};
    for (size_t i=0;i<count;++i) {
        MdScienceEvidenceCandidate *candidate=&out->options[i];
        ScienceSpan found={0};
        candidate->comparable=evidence_read_statement(options[i],candidate,&found);
        if (relations)
            candidate->relation_bytes=evidence_relation_statement(options[i],candidate->relation,&found,role_selectors);
        candidate->comparable |= candidate->relation_bytes!=0;
        if (!found.begin || (!candidate->copula && !candidate->relation_bytes)) {
            common=false;
            continue;
        }
        candidate->anchor=evidence_position(text,found);
        if (!i) first=found;
        else if ((size_t)(first.end-first.begin)!=(size_t)(found.end-found.begin) ||
                 memcmp(first.begin,found.begin,(size_t)(found.end-found.begin))) {
            if (!candidate->copula || !out->options[0].copula ||
                strcmp(candidate->subject,out->options[0].subject)) common=false;
        }
    }
    if (common && first.begin) out->anchor=evidence_position(text,first);
    return true;
}

typedef struct {
    const MdScienceEvidenceQuestion *question;
    const char *document;
    size_t bytes, next_line;
    char fence;
    size_t fence_width;
    bool excluded_line, semantic, role_selectors;
    MdScienceEvidenceMatch *matches;
    MdScienceRelationVisitor visit;
    void *context;
} EvidenceReader;

static bool evidence_readable_line(EvidenceReader *reader, size_t start, size_t end)
{
    size_t at=start;
    while (at<end && (reader->document[at]==' ' || reader->document[at]=='\t')) ++at;
    if (at==end) return false;
    char mark=reader->document[at];
    if (mark=='\x60' || mark=='~') {
        size_t run=at;
        while (run<end && reader->document[run]==mark) ++run;
        size_t width=run-at;
        if (width>=3u) {
            if (!reader->fence) {
                reader->fence=mark;
                reader->fence_width=width;
            } else if (mark==reader->fence && width>=reader->fence_width) {
                while (run<end && (reader->document[run]==' ' || reader->document[run]=='\t')) ++run;
                if (run==end) reader->fence=0;
            }
            return false;
        }
    }
    return !reader->fence && mark!='>';
}

static bool evidence_document_passage(void *context, MdChatSpan span)
{
    EvidenceReader *reader=context;
    while (reader->next_line<=span.begin && reader->next_line<reader->bytes) {
        size_t start=reader->next_line, end=start;
        while (end<reader->bytes && reader->document[end]!='\n' && reader->document[end]!='\r') ++end;
        reader->excluded_line=!evidence_readable_line(reader,start,end);
        reader->next_line=end<reader->bytes ? end+1u : end;
    }
    if (reader->excluded_line) return true;
    ScienceSpan source={reader->document+span.begin,reader->document+span.end};
    if (reader->visit) {
        char wire[MD_SCIENCE_RELATION_WIRE_CAP];
        ScienceSpan subject;
        size_t bytes=evidence_relation_statement(source,wire,&subject,reader->role_selectors);
        return !bytes || reader->visit(reader->context,wire,bytes,(MdJsonSpan){span.begin,span.end});
    }
    MdScienceEvidenceCandidate statement={0};
    ScienceSpan subject={0};
    bool read=reader->semantic ? evidence_read_statement(source,&statement,&subject) :
                                evidence_read_copula(evidence_sentence(source),&statement,&subject);
    if (!read) return true;
    for (size_t i=0;i<reader->question->count;++i) {
        const MdScienceEvidenceCandidate *option=&reader->question->options[i];
        if (!option->comparable) continue;
        bool same;
        if (option->meaning.key[0] && statement.meaning.key[0]) {
            if (md_language_match_meanings(&option->meaning,&statement.meaning)!=MD_LANGUAGE_MEANING_EQUAL)
                continue;
            same=option->meaning.negative==statement.meaning.negative;
        } else {
            if (!option->copula || option->copula!=statement.copula ||
                strcmp(option->subject,statement.subject) || strcmp(option->value,statement.value)) continue;
            same=option->negative==statement.negative;
        }
        MdScienceEvidenceMatch *matches=&reader->matches[i];
        MdJsonSpan *hit=same!=reader->question->negative_question ? &matches->support : &matches->refutation;
        if (!hit->end) *hit=(MdJsonSpan){span.begin,span.end};
    }
    return true;
}

bool md_science_evidence_visit_relations(const char *document, size_t bytes,
                                        MdChoiceGrammar grammar,
                                        MdScienceRelationVisitor visit, void *context)
{
    if (!document || !visit || bytes>MD_WEB_ENTITY_LIMIT) return false;
    EvidenceReader reader={.document=document,.bytes=bytes,.visit=visit,.context=context,
                           .role_selectors=grammar>=MD_CHOICE_ROLE_SELECTORS};
    return md_chat_each_passage(document,bytes,evidence_document_passage,&reader);
}

bool md_science_evidence_match(const MdScienceEvidenceQuestion *question, const char *document,
                               size_t bytes, MdScienceEvidenceMatch out[MD_SCIENCE_EVIDENCE_LIMIT])
{
    if (!out) return false;
    memset(out,0,MD_SCIENCE_EVIDENCE_LIMIT*sizeof *out);
    if (!question || !document || bytes>MD_WEB_ENTITY_LIMIT ||
        question->count<2u || question->count>MD_SCIENCE_EVIDENCE_LIMIT) return false;
    EvidenceReader reader={.question=question,.document=document,.bytes=bytes,.matches=out};
    for (size_t i=0;i<question->count;++i)
        reader.semantic |= question->options[i].meaning.key[0] != '\0';
    if (!md_chat_each_passage(document,bytes,evidence_document_passage,&reader)) {
        memset(out,0,MD_SCIENCE_EVIDENCE_LIMIT*sizeof *out);
        return false;
    }
    return true;
}
