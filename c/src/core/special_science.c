#include "special_science.h"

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
    if (first_conversion(model,from,to)) {
        MdWriter *proof = model->proof;
        md_write(proof,"{\"原単位ID\":");
        md_quote_n(proof,from,strlen(from));
        md_write(proof,",\"換算先単位ID\":");
        md_quote_n(proof,to,strlen(to));
        md_write(proof,",\"比\":");
        write_scalar(proof,ratio);
        md_write(proof,",\"出所\":\"https://www.bipm.org/en/measurement-units/si-prefixes\"}");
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

static bool collinear_relativity(Model *model, int data, MdWriter *writer)
{
    const MdJson *json = model->input;
    int optional = md_json_get(json,data,"静止エネルギー比");
    Scalar speeds[2], energy[2], roots[2];
    if (!model_shape(model,data,MD_JSON_OBJECT,optional < 0 ? 2u : 3u) ||
        !scalar_pair(model,md_json_get(json,data,"光速比"),speeds) ||
        (optional >= 0 && !scalar_pair(model,optional,energy))) return false;
    for (size_t i = 0; i < 2u; ++i) {
        Scalar squared;
        if (!scalar_op(&squared,&speeds[i],&speeds[i],MD_MATH_MULTIPLY) ||
            !scalar_op(&roots[i],&one,&squared,MD_MATH_SUBTRACT) ||
            !model_domain(model,scalar_positive(&roots[i]) && (optional < 0 || scalar_positive(&energy[i])))) return false;
    }
    Scalar difference, product, denominator, relative;
    if (!scalar_op(&difference,&speeds[0],&speeds[1],MD_MATH_SUBTRACT) ||
        !scalar_op(&product,&speeds[0],&speeds[1],MD_MATH_MULTIPLY) ||
        !scalar_op(&denominator,&one,&product,MD_MATH_SUBTRACT) ||
        !scalar_op(&relative,&difference,&denominator,MD_MATH_DIVIDE)) return false;
    if (relative.text[0] == '-') scalar_negative(&relative);
    md_write(writer,",\"相対速さと光速の比\":");
    write_scalar(writer,&relative);
    md_write(writer,",\"速度の式\":\"|β1−β2|/(1−β1β2)\"");
    if (optional >= 0) {
        md_write(writer,",\"総エネルギー比\":{\"式\":\"Σ eᵢ/√(1−βᵢ²)\",\"項\":[");
        for (size_t i = 0; i < 2u; ++i) {
            md_write(writer,i ? ",{\"分子\":" : "{\"分子\":");
            write_scalar(writer,&energy[i]);
            md_write(writer,",\"分母平方根の被開平数\":");
            write_scalar(writer,&roots[i]);
            md_write(writer,"}");
        }
        md_write(writer,"]}");
    }
    return writer->ok;
}

/* Compare invariant energy s = 2 E1 E2 (1 - cos(theta)) with the
   final system's rest energy squared. The caller supplies all rest energies. */
static bool photon_energy(Model *model,int node,const char **base,Scalar *energy)
{
    static const struct { const char *unit,*base; Scalar scale; } units[] = {
        {"unit.joule","unit.joule",{"1"}}, {"unit.kilojoule","unit.joule",{"1000"}},
        {"unit.electronvolt","unit.electronvolt",{"1"}},
        {"unit.kiloelectronvolt","unit.electronvolt",{"1000"}},
        {"unit.megaelectronvolt","unit.electronvolt",{"1000000"}},
        {"unit.gigaelectronvolt","unit.electronvolt",{"1000000000"}},
        {"unit.teraelectronvolt","unit.electronvolt",{"1000000000000"}}
    };
    Quantity q;
    if (!model_quantity(model,node,&q)) return false;
    for (size_t i=0;i<sizeof units/sizeof *units;++i) {
        if (strcmp(q.unit,units[i].unit)) continue;
        if (*base && strcmp(*base,units[i].base)) return model_stop(model,"SCIENCE_UNIT_UNSUPPORTED");
        *base=units[i].base;
        *energy=q.value;
        return !strcmp(q.unit,*base) || prefix_factor(model,energy,q.unit,*base,&units[i].scale);
    }
    return model_stop(model,"SCIENCE_UNIT_UNSUPPORTED");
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
    if (!photon_energy(model,md_json_get(j,data,"標的光子エネルギー"),&unit,&target) ||
        !model_number(model,md_json_get(j,data,"交差角の余弦"),&cosine) ||
        !scalar_op(&angular,&one,&cosine,MD_MATH_SUBTRACT) ||
        !scalar_op(&lower,&one,&cosine,MD_MATH_ADD) ||
        !model_domain(model,scalar_positive(&target) && scalar_positive(&angular) && lower.text[0]!='-'))
        return false;
    for (int n=j->nodes[masses].child;n>=0;n=j->nodes[n].next) {
        Scalar rest;
        if (!photon_energy(model,n,&unit,&rest) || !model_domain(model,rest.text[0]!='-') ||
            !scalar_op(&total,&total,&rest,MD_MATH_ADD)) return false;
    }
    if (!model_domain(model,scalar_positive(&total)) ||
        !scalar_op(&numerator,&total,&total,MD_MATH_MULTIPLY) ||
        !scalar_op(&denom,&target,&angular,MD_MATH_MULTIPLY) ||
        !scalar_op(&denom,&denom,&denom,MD_MATH_ADD) ||
        !scalar_op(&threshold,&numerator,&denom,MD_MATH_DIVIDE)) return false;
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
        md_write(writer,"{\"種別\":\"式\",\"演算\":\"1−a^b\",\"底\":");
        write_scalar(writer,&survival);
        md_write(writer,",\"指数\":");
        write_scalar(writer,&exponent);
        md_write(writer,"}");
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

static bool binary_parameters(Model *model, int row, Scalar *period, Scalar *amplitude)
{
    const MdJson *json = model->input;
    int velocities = md_json_get(json,row,"速度振幅");
    if (!model_shape(model,row,MD_JSON_OBJECT,2u) ||
        !quantity_in(model,md_json_get(json,row,"周期"),"unit.second",period) ||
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

static bool solution_equivalents(Model *model, int row, Scalar *equivalents, bool *is_acid)
{
    const MdJson *json = model->input;
    const char *side = string_at(json,md_json_get(json,row,"側"));
    if (!model_shape(model,row,MD_JSON_OBJECT,4u)) return false;
    if (!side || (strcmp(side,"酸") && strcmp(side,"塩基"))) return model_stop(model,"SCIENCE_INPUT_INVALID");
    *is_acid = !strcmp(side,"酸");
    Scalar volume, concentration, count, moles;
    static const Scalar milli = {"1/1000"};
    if (!quantity_in(model,md_json_get(json,row,"体積"),"unit.litre",&volume) ||
        !molar_quantity(model,md_json_get(json,row,"濃度"),"unit.mole-per-litre","unit.millimole-per-litre",
                        &milli,&concentration) || !model_number(model,md_json_get(json,row,"当量数"),&count)) return false;
    return model_domain(model,scalar_positive(&volume) && scalar_positive(&concentration) && scalar_positive(&count)) &&
           scalar_op(&moles,&volume,&concentration,MD_MATH_MULTIPLY) &&
           scalar_op(equivalents,&moles,&count,MD_MATH_MULTIPLY);
}

static bool neutralization(Model *model, int data, MdWriter *writer)
{
    const MdJson *json = model->input;
    int solutions = md_json_get(json,data,"溶液");
    if (!model_shape(model,data,MD_JSON_OBJECT,3u) || !node_kind(json,solutions,MD_JSON_ARRAY))
        return model_stop(model,"SCIENCE_INPUT_INVALID");
    size_t count = size_of(json,solutions);
    if (count > 32u) return model_stop(model,"SCIENCE_RESOURCE_LIMIT");
    Scalar acid = zero, base = zero, reaction_heat, difference, heat;
    for (int i = json->nodes[solutions].child; i >= 0; i = json->nodes[i].next) {
        Scalar equivalents;
        bool is_acid;
        if (!solution_equivalents(model,i,&equivalents,&is_acid)) return false;
        Scalar *total = is_acid ? &acid : &base;
        if (!scalar_op(total,total,&equivalents,MD_MATH_ADD)) return false;
    }
    if (!model_domain(model,scalar_positive(&acid) && scalar_positive(&base))) return false;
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

MdStatus md_science_model(MdKnowledge *pack, const MdJson *input, int object, MdMathResult *result)
{
    if (!input || !result) return MD_REJECTED;
    *result = (MdMathResult){0};
    MdWriter value = {result->value,0,sizeof result->value,true};
    MdWriter proof = {result->evidence,0,sizeof result->evidence,true};
    Model model = {.input=input,.pack=pack,.proof=&proof};
    const char *name = string_at(input,md_json_get(input,object,"モデル"));
    static const struct {
        const char *name, *assumptions;
        bool (*evaluate)(Model *, int, MdWriter *);
    } models[] = {
        {"共線相対論","同一慣性系の共線速度。必要な静止エネルギー比には共通の基準を使う。",collinear_relativity},
        {"二光子反応閾値","真空中の二光子衝突。閾値で終状態粒子は重心系に対して静止。指定したエネルギーは同一単位系。",two_photon_threshold},
        {"指数待ち時間","一定の発生率を持つ指数待ち時間。観測確率は観測間隔中の少なくとも一回の発生確率。",exponential_waiting},
        {"分光連星質量比","二体ケプラー軌道の二重線分光連星。二系の離心率と軌道傾斜角が等しい。",spectroscopic_mass_ratio},
        {"完全中和","入力が示す当量数で完全に中和し、指定モル反応熱を使う。混合や希釈の熱は含めない。",neutralization},
        {"球面放射束","球面と放射状の場は同心で、場の大きさは指定されたべき則に従う。球面の法線は外向き。",spherical_flux},
        {"イジング分配和","二値スピンの有限系。E=−Σ Jᵢⱼ sᵢsⱼ−Σ hᵢ sᵢ。指定された結合と外場を使う。",spin_partition}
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
    result->reason = "EXACT_SCIENTIFIC_MODEL";
    result->adopted = true;
    return MD_OK;
}
