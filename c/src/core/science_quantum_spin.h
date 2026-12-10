#ifndef MD_SCIENCE_QUANTUM_SPIN_H
#define MD_SCIENCE_QUANTUM_SPIN_H

static const Scalar spin_two = {"2"};

static bool pauli_direction_spectrum(Model *model,int data,MdWriter *writer)
{
    if (!model_shape(model,data,MD_JSON_OBJECT,2u) ||
        !model_domain(model,true_member(model->input,data,"単位方向"))) return false;
    md_write(model->proof,"{\"出所\":\"https://qiskit.qotlabs.org/learning/courses/general-formulation-of-quantum-information/density-matrices/bloch-sphere\","
                          "\"箇所\":\"Pauli matrices\"}");
    md_write(writer,",\"導出\":\"パウリ行列の反交換関係により (σ·n)²=I。σ·n のトレースは0なので固有値は−1と+1。\","
                    "\"式比較\":{\"記号\":[\"eps\"],\"正値\":[],\"略記\":{\"epsilon\":\"eps\",\"varepsilon\":\"eps\"},"
                    "\"成分\":[{\"変数\":\"E1\",\"式\":\"-eps\"},{\"変数\":\"E2\",\"式\":\"eps\"}]}");
    return writer->ok && model->proof->ok;
}

/* The lower off-diagonal element is (r_x+i r_y)/2. */
static bool bloch_coordinates(Scalar out[3],const Complex *lower,const Scalar *a,const Scalar *b)
{
    return scalar_op(&out[0],&spin_two,&lower->real,MD_MATH_MULTIPLY) &&
           scalar_op(&out[1],&spin_two,&lower->imaginary,MD_MATH_MULTIPLY) &&
           scalar_op(&out[2],a,b,MD_MATH_SUBTRACT);
}

static void quantum_tuple(MdWriter *writer,const Scalar *values,size_t count,const char *last_unit)
{
    md_write(writer,"[");
    for (size_t i=0;i<count;++i) {
        if (i) md_write(writer,",");
        write_quantity(writer,&values[i],i+1u==count ? last_unit : "unit.one");
    }
    md_write(writer,"]");
}

static bool qubit_bloch_model(Model *model,int data,MdWriter *writer)
{
    const MdJson *json=model->input;
    int density=md_json_get(json,data,"密度行列");
    if (!model_shape(model,data,MD_JSON_OBJECT,2u) ||
        !model_shape(model,density,MD_JSON_ARRAY,2u)) return false;
    Matrix *matrix=malloc(sizeof *matrix);
    if (!matrix) return model_stop(model,"SCIENCE_MEMORY_UNAVAILABLE");
    ReadStatus status=parse_matrix(json,density,matrix);
    MatrixProperty property={0};
    Scalar vector[3];
    bool ok=status==READ_OK && matrix_property(matrix,&property) &&
            model_domain(model,property.density) &&
            bloch_coordinates(vector,entry(matrix,1,0),&entry(matrix,0,0)->real,&entry(matrix,1,1)->real);
    free(matrix);
    if (status==READ_INVALID) return model_stop(model,"SCIENCE_INPUT_INVALID");
    if (!ok) return false;
    md_write(model->proof,"{\"出所\":\"https://qiskit.qotlabs.org/learning/courses/general-formulation-of-quantum-information/density-matrices/bloch-sphere\","
                          "\"箇所\":\"The Bloch sphere\"}");
    md_write(writer,",\"ブロッホベクトル\":");
    quantum_tuple(writer,vector,3u,"unit.one");
    return writer->ok && model->proof->ok;
}

static bool spin_component_model(Model *model,int data,MdWriter *writer)
{
    const MdJson *json=model->input;
    int state=md_json_get(json,data,"状態");
    const char *axis=string_at(json,md_json_get(json,data,"成分"));
    if (!model_shape(model,data,MD_JSON_OBJECT,3u)) return false;
    if (!axis || strlen(axis)!=1u || !strchr("xyz",axis[0]))
        return model_stop(model,"SCIENCE_INPUT_INVALID");
    /* Validate and normalize through the same inner product as projective measurement. */
    Complex vector[2], norm, lower;
    ReadStatus status=parse_vector(json,state,2u,vector);
    if (status==READ_INVALID) return model_stop(model,"SCIENCE_INPUT_INVALID");
    if (status!=READ_OK || !inner_product(vector,vector,2u,&norm)) return false;
    if (scalar_equal(&norm.real,&zero)) return model_stop(model,"SCIENCE_NONZERO_STATE_REQUIRED");
    Complex adjoint=vector[0];
    scalar_negative(&adjoint.imaginary);
    Complex diagonal[2];
    Scalar bloch[3], coordinate, outcomes[3];
    if (!complex_product(&lower,&vector[1],&adjoint) ||
        !inner_product(vector,vector,1u,&diagonal[0]) ||
        !inner_product(vector+1,vector+1,1u,&diagonal[1]) ||
        !bloch_coordinates(bloch,&lower,&diagonal[0].real,&diagonal[1].real)) return false;
    size_t component=(size_t)(axis[0]-'x');
    if (!scalar_op(&coordinate,&bloch[component],&norm.real,MD_MATH_DIVIDE) ||
        !scalar_op(&outcomes[2],&coordinate,&spin_two,MD_MATH_DIVIDE) ||
        !scalar_op(&outcomes[0],&one,&coordinate,MD_MATH_ADD) ||
        !scalar_op(&outcomes[1],&one,&coordinate,MD_MATH_SUBTRACT) ||
        !scalar_op(&outcomes[0],&outcomes[0],&spin_two,MD_MATH_DIVIDE) ||
        !scalar_op(&outcomes[1],&outcomes[1],&spin_two,MD_MATH_DIVIDE)) return false;
    md_write(model->proof,"{\"根拠\":\"ボルン則を射影 (I±σ_axis)/2 に適用する。S_axis=(ℏ/2)σ_axis。\"}");
    md_write(writer,",\"測定順序\":[\"+ℏ/2の確率\",\"−ℏ/2の確率\",\"期待値\"],\"測定結果\":");
    quantum_tuple(writer,outcomes,3u,"unit.reduced-planck-constant");
    md_write(writer,",\"測定確率\":");
    quantum_tuple(writer,outcomes,2u,"unit.one");
    md_write(writer,",");
    write_named_scalar(writer,"期待値のℏ係数",&outcomes[2]);
    return writer->ok && model->proof->ok;
}

static bool angular_quantum_numbers(Model *model,int node,size_t count,long *twice)
{
    if (!model_shape(model,node,MD_JSON_ARRAY,count)) return false;
    const MdJson *json=model->input;
    for (int item=json->nodes[node].child;item>=0;item=json->nodes[item].next) {
        Scalar number, doubled;
        if (!model_number(model,item,&number)) return false;
        if (!scalar_op(&doubled,&number,&spin_two,MD_MATH_MULTIPLY) ||
            !bounded_integer(&doubled,twice++))
            return model_stop(model,"SCIENCE_ANGULAR_QUANTUM_NUMBER_RANGE");
    }
    return true;
}

static bool projection_allowed(long spin,long projection)
{
    return labs(projection)<=spin && (spin-projection)%2==0;
}

enum { ANGULAR_COUPLING_LIMIT=64, ANGULAR_FACTORIAL_LIMIT=97, ANGULAR_FACTORIAL_BYTES=192 };

static bool angular_factorials(char factorials[ANGULAR_FACTORIAL_LIMIT+1][ANGULAR_FACTORIAL_BYTES],
                               unsigned maximum)
{
    if (maximum>ANGULAR_FACTORIAL_LIMIT) return false;
    memcpy(factorials[0],"1",2u);
    for (unsigned i=1;i<=maximum;++i) {
        Scalar previous, multiplier, current;
        int a=snprintf(previous.text,sizeof previous.text,"%s",factorials[i-1u]);
        int b=snprintf(multiplier.text,sizeof multiplier.text,"%u",i);
        if (a<0 || (size_t)a>=sizeof previous.text || b<0 ||
            (size_t)b>=sizeof multiplier.text ||
            !scalar_op(&current,&previous,&multiplier,MD_MATH_MULTIPLY)) return false;
        size_t bytes=strlen(current.text)+1u;
        if (bytes>ANGULAR_FACTORIAL_BYTES) return false;
        memcpy(factorials[i],current.text,bytes);
    }
    return true;
}

static bool angular_factorial(char factorials[ANGULAR_FACTORIAL_LIMIT+1][ANGULAR_FACTORIAL_BYTES],
                              long twice_argument,Scalar *value)
{
    if (twice_argument<0 || twice_argument%2L || twice_argument/2L>ANGULAR_FACTORIAL_LIMIT)
        return false;
    size_t bytes=strlen(factorials[twice_argument/2L])+1u;
    if (bytes>sizeof value->text) return false;
    memcpy(value->text,factorials[twice_argument/2L],bytes);
    return true;
}

static bool angular_factorial_product(
    char factorials[ANGULAR_FACTORIAL_LIMIT+1][ANGULAR_FACTORIAL_BYTES],
    const long *twice_arguments,size_t count,Scalar *product)
{
    *product=one;
    for (size_t i=0;i<count;++i) {
        Scalar factor;
        if (!angular_factorial(factorials,twice_arguments[i],&factor) ||
            !scalar_op(product,product,&factor,MD_MATH_MULTIPLY)) return false;
    }
    return true;
}

/* The product-basis probability is the squared Clebsch-Gordan coefficient.
   Keep the finite 3j sum exact; factorial bounds match the shared rational core. */
static bool angular_coupling_probability(long j1,long j2,long j,long m,
                                        long m1,long m2,Scalar *probability)
{
    if (j1>ANGULAR_COUPLING_LIMIT || j2>ANGULAR_COUPLING_LIMIT ||
        j>ANGULAR_COUPLING_LIMIT) return false;
    long maximum_twice=j1+j2+j+2L;
    if (maximum_twice<0 || maximum_twice%2L) return false;
    unsigned maximum=(unsigned)(maximum_twice/2L);
    char factorials[ANGULAR_FACTORIAL_LIMIT+1][ANGULAR_FACTORIAL_BYTES]={{0}};
    if (!angular_factorials(factorials,maximum)) return false;

    const long numerator_arguments[]={
        j+j1-j2,j-j1+j2,j1+j2-j,j+m,j-m,j1-m1,j1+m1,j2-m2,j2+m2
    };
    const long denominator_argument[]={j1+j2+j+2L};
    Scalar numerator,denominator,prefactor,multiplier;
    if (!angular_factorial_product(factorials,numerator_arguments,
                                    sizeof numerator_arguments/sizeof *numerator_arguments,&numerator) ||
        !angular_factorial_product(factorials,denominator_argument,1u,&denominator) ||
        !scalar_op(&prefactor,&numerator,&denominator,MD_MATH_DIVIDE)) return false;
    int count=snprintf(multiplier.text,sizeof multiplier.text,"%ld",j+1L);
    if (count<0 || (size_t)count>=sizeof multiplier.text ||
        !scalar_op(&prefactor,&prefactor,&multiplier,MD_MATH_MULTIPLY)) return false;

    long lower=0;
    long bounds[]={j2-j-m1,j1-j+m2};
    for (size_t i=0;i<sizeof bounds/sizeof *bounds;++i) {
        if (bounds[i]%2L) return false;
        long bound=bounds[i]/2L;
        if (bound>lower) lower=bound;
    }
    long sum_twice=j1+j2-j;
    long upper_twice=sum_twice;
    if (j1-m1<upper_twice) upper_twice=j1-m1;
    if (j2+m2<upper_twice) upper_twice=j2+m2;
    if (sum_twice%2L || upper_twice%2L) return false;
    long upper=upper_twice/2L;
    Scalar sum=zero;
    for (long k=lower;k<=upper;++k) {
        long twice_k=2L*k;
        const long term_arguments[]={twice_k,sum_twice-twice_k,j1-m1-twice_k,
            j2+m2-twice_k,j-j2+m1+twice_k,j-j1-m2+twice_k};
        Scalar divisor,term,next;
        if (!angular_factorial_product(factorials,term_arguments,
                                       sizeof term_arguments/sizeof *term_arguments,&divisor) ||
            !scalar_op(&term,&one,&divisor,MD_MATH_DIVIDE) ||
            !scalar_op(&next,&sum,&term,(k%2L) ? MD_MATH_SUBTRACT : MD_MATH_ADD)) return false;
        sum=next;
    }
    Scalar squared;
    return scalar_op(&squared,&sum,&sum,MD_MATH_MULTIPLY) &&
           scalar_op(probability,&prefactor,&squared,MD_MATH_MULTIPLY);
}

static bool angular_projection_model(Model *model,int data,MdWriter *writer)
{
    const MdJson *json=model->input;
    long coupled[4], projections[2];
    if (!model_shape(model,data,MD_JSON_OBJECT,3u) ||
        !angular_quantum_numbers(model,md_json_get(json,data,"量子数"),4u,coupled) ||
        !angular_quantum_numbers(model,md_json_get(json,data,"個別射影"),2u,projections)) return false;
    long j1=coupled[0],j2=coupled[1],j=coupled[2],m=coupled[3];
    if (!model_domain(model,j1>=0 && j2>=0 && j>=labs(j1-j2) && j<=j1+j2 &&
                      (j1+j2-j)%2==0 && projection_allowed(j,m))) return false;
    Scalar computed=zero;
    const Scalar *probability=&zero;
    if (projection_allowed(j1,projections[0]) && projection_allowed(j2,projections[1]) &&
        projections[0]+projections[1]==m) {
        long first=-j1>m-j2 ? -j1 : m-j2;
        long last=j1<m+j2 ? j1 : m+j2;
        if (first==last) probability=&one;
        else {
            if (!angular_coupling_probability(j1,j2,j,m,projections[0],projections[1],&computed))
                return model_stop(model,"SCIENCE_RESOURCE_LIMIT");
            probability=&computed;
        }
    }
    md_write(model->proof,"{\"出所\":\"https://dlmf.nist.gov/34.2.E4\","
                          "\"根拠\":\"同時確率はClebsch–Gordan係数の二乗。可能な組が一つなら1、複数なら有限3j和の二乗を厳密有理数で計算する。\"}");
    md_write(writer,",");
    write_named_scalar(writer,"同時確率",probability);
    return writer->ok && model->proof->ok;
}


/* Strip only presentation delimiters at equation token boundaries. */
static void spin_math_space(ScienceSpan *text)
{
    while (choice_token(text,"$") || choice_token(text,"\\(") || choice_token(text,"\\)") ||
           choice_token(text,"\\[") || choice_token(text,"\\]") || choice_token(text,"\\left") ||
           choice_token(text,"\\right") || choice_token(text,"\\,") || choice_token(text,"\\!")) {}
}

static bool spin_suffix(ScienceSpan text)
{
    spin_math_space(&text);
    if (text.begin==text.end) return true;
    if (*text.begin=='.')
        return text.end-text.begin==1 || choice_space(text.begin[1]);
    return *text.begin==',' || *text.begin==';' || *text.begin=='?' ||
           choice_prefix(text,"where ") || choice_prefix(text,"で");
}

static bool direction_symbol(ScienceSpan *text)
{
    spin_math_space(text);
    bool decorated=choice_token(text,"\\hat") || choice_token(text,"\\vec") ||
                   choice_token(text,"\\mathbf") || choice_token(text,"\\boldsymbol");
    bool braces=decorated && choice_token(text,"{");
    return choice_token(text,"n") && (!braces || choice_token(text,"}")) &&
           (text->begin==text->end || !choice_word(*text->begin));
}

static bool pauli_unit_direction(ScienceSpan question)
{
    const char *unit=choice_phrase(question,"unit vector");
    if (!unit) unit=choice_phrase(question,"単位ベクトル");
    if (!unit) return false;
    const char *label=choice_prefix((ScienceSpan){unit,question.end},"unit vector")
                      ? "unit vector" : "単位ベクトル";
    if (premise_presence(question,label,NULL)!=PREMISE_AFFIRMED) return false;
    ScienceSpan noun={unit+strlen(label),question.end};
    if (direction_symbol(&noun)) return true;
    for (const char *at=question.begin;at<unit;++at) {
        if (at!=question.begin && choice_word(at[-1])) continue;
        ScienceSpan subject={at,unit};
        if (!direction_symbol(&subject)) continue;
        spin_math_space(&subject);
        if (!choice_token(&subject,"is") && !choice_token(&subject,"being") &&
            !choice_token(&subject,"は") && !choice_token(&subject,"が")) continue;
        (void)(choice_token(&subject,"an arbitrary") || choice_token(&subject,"a real") ||
               choice_token(&subject,"a") || choice_token(&subject,"the"));
        if (choice_trim(subject).begin==unit) return true;
    }
    return false;
}

static bool pauli_direction_equation(ScienceSpan question)
{
    const char *h=choice_phrase(question,"H");
    if (!h) return false;
    ScienceSpan equation={h+1,question.end};
    spin_math_space(&equation);
    if (!choice_token(&equation,"=")) return false;
    spin_math_space(&equation);
    (void)choice_token(&equation,"\\");
    if (!choice_token(&equation,"varepsilon") && !choice_token(&equation,"epsilon") &&
        !choice_token(&equation,"eps") && !choice_token(&equation,"ε") &&
        !choice_token(&equation,"ϵ")) return false;
    (void)choice_token(&equation,"*");
    spin_math_space(&equation);
    bool grouped=choice_token(&equation,"(");
    bool vector=choice_token(&equation,"\\boldsymbol") || choice_token(&equation,"\\vec") ||
                choice_token(&equation,"\\mathbf");
    bool braces=vector && choice_token(&equation,"{");
    if ((!choice_token(&equation,"\\sigma") && !choice_token(&equation,"sigma") &&
         !choice_token(&equation,"σ")) || (braces && !choice_token(&equation,"}"))) return false;
    spin_math_space(&equation);
    if (!choice_token(&equation,"\\cdot") && !choice_token(&equation,"dot") &&
        !choice_token(&equation,"·") && !choice_token(&equation,"⋅") &&
        !choice_token(&equation,".")) return false;
    if (!direction_symbol(&equation)) return false;
    return (!grouped || choice_token(&equation,")")) && spin_suffix(equation);
}

static void spin_write_scalars(MdWriter *writer,const Scalar *values,size_t count)
{
    md_write(writer,"[");
    for (size_t i=0;i<count;++i) {
        if (i) md_write(writer,",");
        write_scalar(writer,values+i);
    }
    md_write(writer,"]");
}

static bool spin_ket_end(ScienceSpan *text)
{
    spin_math_space(text);
    return choice_token(text,">") || choice_token(text,"⟩") || choice_token(text,"\\rangle");
}

static bool bloch_weight(ScienceSpan *text,Scalar *weight)
{
    if (choice_token(text,"\\frac")) {
        Scalar numerator,denominator;
        return choice_token(text,"{") && choice_scalar(text,&numerator) && choice_token(text,"}") &&
               choice_token(text,"{") && choice_scalar(text,&denominator) && choice_token(text,"}") &&
               scalar_op(weight,&numerator,&denominator,MD_MATH_DIVIDE);
    }
    return choice_scalar(text,weight);
}

static bool bloch_basis_weight(ScienceSpan *text,Scalar *weight,int *index)
{
    spin_math_space(text);
    bool grouped=choice_token(text,"(");
    if (!bloch_weight(text,weight) || (grouped && !choice_token(text,")"))) return false;
    (void)choice_token(text,"*");
    if (!choice_token(text,"|")) return false;
    if (choice_token(text,"0")) *index=0;
    else if (choice_token(text,"1")) *index=1;
    else return false;
    if (!spin_ket_end(text) || (!choice_token(text,"<") && !choice_token(text,"⟨") &&
                               !choice_token(text,"\\langle"))) return false;
    return choice_token(text,*index==0 ? "0" : "1") && choice_token(text,"|");
}

static const char *choice_bloch(ScienceSpan question,MdWriter *data,ChoiceMeasure *measure)
{
    if (!choice_phrase(question,"Bloch vector") && !choice_phrase(question,"ブロッホベクトル")) return NULL;
    const char *source=NULL;
    const char *const labels[]={"density matrix","density operator","密度行列","ρ","\\rho","rho"};
    for (size_t i=0;i<sizeof labels/sizeof *labels && !source;++i) {
        const char *label=choice_phrase(question,labels[i]);
        if (!label) continue;
        ScienceSpan right={label+strlen(labels[i]),question.end};
        spin_math_space(&right);
        if (choice_token(&right,"=") || choice_token(&right,"is") || choice_token(&right,":")) {
            spin_math_space(&right);
            source=right.begin;
        }
    }
    if (!source) {
        if (premise_presence(question,"maximally mixed qubit",NULL)!=PREMISE_AFFIRMED &&
            premise_presence(question,"maximally mixed state","qubit")!=PREMISE_AFFIRMED &&
            premise_presence(question,"最大混合の量子ビット",NULL)!=PREMISE_AFFIRMED) return NULL;
        md_write(data,"{\"モデル\":\"量子ビットのブロッホベクトル\",\"密度行列\":["
                      "[{\"種別\":\"有理数\",\"分子\":\"1\",\"分母\":\"2\"},0],"
                      "[0,{\"種別\":\"有理数\",\"分子\":\"1\",\"分母\":\"2\"}]]}");
    } else {
        Matrix *matrix=malloc(sizeof *matrix);
        if (!matrix) return NULL;
        ScienceSpan value={source,question.end};
        bool bound=choice_matrix_values(&value,matrix) && matrix->order==2u && spin_suffix(value);
        if (!bound) {
            int first=0,second=1;
            Scalar weights[2];
            value=(ScienceSpan){source,question.end};
            bound=bloch_basis_weight(&value,&weights[0],&first) && choice_token(&value,"+") &&
                  bloch_basis_weight(&value,&weights[1],&second) && first!=second && spin_suffix(value);
            if (!bound) {
                value=(ScienceSpan){source,question.end};
                Scalar divisor;
                bound=choice_token(&value,"I") && choice_token(&value,"/") &&
                      choice_scalar(&value,&divisor) && scalar_equal(&divisor,&spin_two) &&
                      spin_suffix(value) && scalar_op(&weights[0],&one,&divisor,MD_MATH_DIVIDE);
                if (bound) {
                    weights[1]=weights[0];
                    first=0;
                    second=1;
                }
            }
            if (bound) {
                for (size_t i=0;i<4u;++i) matrix->values[i]=(Complex){zero,zero};
                matrix->values[first*3].real=weights[0];
                matrix->values[second*3].real=weights[1];
            }
        }
        if (bound) {
            md_write(data,"{\"モデル\":\"量子ビットのブロッホベクトル\",\"密度行列\":[[");
            write_complex(data,&matrix->values[0]);
            md_write(data,",");
            write_complex(data,&matrix->values[1]);
            md_write(data,"],[");
            write_complex(data,&matrix->values[2]);
            md_write(data,",");
            write_complex(data,&matrix->values[3]);
            md_write(data,"]]}");
        }
        free(matrix);
        if (!bound) return NULL;
    }
    *measure=COMPARE_TUPLE;
    return "ブロッホベクトル";
}

static bool spin_state_ket(ScienceSpan *text,Complex *state,bool first)
{
    spin_math_space(text);
    bool grouped=choice_token(text,"(");
    if (!choice_matrix_entry(text,state) || (grouped && !choice_token(text,")"))) return false;
    spin_math_space(text);
    if (!choice_token(text,"|")) return false;
    (void)choice_token(text,"\\");
    if (first) {
        if (!choice_token(text,"uparrow") && !choice_token(text,"up") &&
            !choice_token(text,"↑") && !choice_token(text,"0")) return false;
    } else if (!choice_token(text,"downarrow") && !choice_token(text,"down") &&
               !choice_token(text,"↓") && !choice_token(text,"1")) return false;
    return spin_ket_end(text);
}

static bool bind_spin_state(ScienceSpan question,Complex state[2])
{
    const char *source=choice_phrase(question,"proportional to");
    const char *label="proportional to";
    if (!source) {
        label="spin state";
        source=choice_phrase(question,label);
    }
    if (!source) return false;
    ScienceSpan vector={source+strlen(label),question.end};
    spin_math_space(&vector);
    ScienceSpan tuple=vector;
    if (choice_token(&tuple,"(") && choice_matrix_entry(&tuple,&state[0]) &&
        choice_token(&tuple,",") && choice_matrix_entry(&tuple,&state[1]) &&
        choice_token(&tuple,")") && spin_suffix(tuple)) return true;
    if (!spin_state_ket(&vector,&state[0],true)) return false;
    bool negative=choice_token(&vector,"-");
    if ((!negative && !choice_token(&vector,"+")) ||
        !spin_state_ket(&vector,&state[1],false) || !spin_suffix(vector)) return false;
    if (negative) {
        scalar_negative(&state[1].real);
        scalar_negative(&state[1].imaginary);
    }
    return choice_phrase(question,"z projection") || choice_phrase(question,"z-spin") ||
           choice_phrase(question,"z basis") || choice_phrase(question,"z-basis") ||
           choice_phrase(question,"z-射影") || choice_phrase(question,"z基底");
}

static const char *choice_spin_component(ScienceSpan question,MdWriter *data,ChoiceMeasure *measure)
{
    static const char *const axes[][4]={
        {"S_x","S_{x}","x-spin","x component"},
        {"S_y","S_{y}","y-spin","y component"},
        {"S_z","S_{z}","z-spin","z component"}
    };
    bool probability=choice_phrase(question,"probability") || choice_phrase(question,"probabilities") ||
                     choice_phrase(question,"確率");
    bool expectation=choice_phrase(question,"expectation") || choice_phrase(question,"expectation value") ||
                     choice_phrase(question,"期待値");
    if (!probability && !expectation) return NULL;
    int axis=-1;
    for (int i=0;i<3;++i) {
        bool mentioned=false;
        for (size_t j=0;j<sizeof axes[i]/sizeof axes[i][0];++j)
            if (choice_phrase(question,axes[i][j])) mentioned=true;
        if (!mentioned || (i==2 && axis>=0 &&
            !choice_phrase(question,"S_z") && !choice_phrase(question,"S_{z}"))) continue;
        if (axis>=0) return NULL;
        axis=i;
    }
    Complex state[2];
    if (axis<0 || !bind_spin_state(question,state)) return NULL;
    md_write(data,"{\"モデル\":\"スピン成分測定\",\"成分\":");
    const char component=(char)('x'+axis);
    md_quote_n(data,&component,1u);
    md_write(data,",\"状態\":[");
    write_complex(data,&state[0]);
    md_write(data,",");
    write_complex(data,&state[1]);
    md_write(data,"]}");
    if (probability) {
        *measure=COMPARE_TUPLE;
        return expectation ? "測定結果" : "測定確率";
    }
    *measure=COMPARE_HBAR;
    return "期待値のℏ係数";
}

static bool angular_projection_quantity(ScienceSpan text,Scalar *value)
{
    spin_math_space(&text);
    if (!choice_token(&text,"=") && !choice_token(&text,"as") &&
        !choice_token(&text,"is") && !choice_token(&text,"を")) return false;
    spin_math_space(&text);
    ChoiceNumber number;
    if (!choice_number(&text,&number,true) ||
        (number.dimension!=CHOICE_HBAR &&
         (number.dimension!=CHOICE_NUMBER || !scalar_equal(&number.value,&zero)))) return false;
    *value=number.value;
    return true;
}

static const char *choice_angular_projection(ScienceSpan question,MdWriter *data,ChoiceMeasure *measure)
{
    if (!choice_phrase(question,"joint probability") && !choice_phrase(question,"同時確率")) return NULL;
    static const char *const names[]={"L_{1z}","L_{2z}"};
    const char *projection[2]={choice_phrase(question,names[0]),choice_phrase(question,names[1])};
    if (!projection[0] || !projection[1]) return NULL;
    Scalar individual[2];
    for (size_t i=0;i<2u;++i) {
        const char *end=projection[i]<projection[1u-i] ? projection[1u-i] : question.end;
        if (!angular_projection_quantity((ScienceSpan){projection[i]+strlen(names[i]),end},&individual[i])) return NULL;
    }
    Scalar coupled[4];
    bool found=false;
    for (const char *at=question.begin;at!=question.end;++at) {
        if (*at!='|') continue;
        ScienceSpan ket={at+1,question.end};
        size_t n=0;
        for (;n<4u;++n) {
            if (n && !choice_token(&ket,",")) break;
            if (!choice_scalar(&ket,&coupled[n])) break;
        }
        if (n==4u && spin_ket_end(&ket)) {
            found=true;
            break;
        }
    }
    if (!found) return NULL;
    md_write(data,"{\"モデル\":\"合成角運動量の射影\",\"量子数\":");
    spin_write_scalars(data,coupled,4u);
    md_write(data,",\"個別射影\":");
    spin_write_scalars(data,individual,2u);
    md_write(data,"}");
    *measure=COMPARE_PROBABILITY;
    return "同時確率";
}


static bool spin_direction_eigenstate(Model *model,int data,MdWriter *writer)
{
    const MdJson *json=model->input;
    int matrix_node=md_json_get(json,data,"演算子");
    if (matrix_node>=0) {
        if (!model_shape(model,data,MD_JSON_OBJECT,4u)) return false;
        Matrix *matrix=malloc(sizeof *matrix);
        if (!matrix) return model_stop(model,"SCIENCE_MEMORY_UNAVAILABLE");
        Complex vector[SCIENCE_ORDER_LIMIT],norm;
        Scalar lambda;
        ReadStatus status=parse_matrix(json,matrix_node,matrix);
        if (status==READ_OK)
            status=parse_vector(json,md_json_get(json,data,"状態"),matrix->order,vector);
        bool ok=status==READ_OK &&
                model_number(model,md_json_get(json,data,"固有値"),&lambda) &&
                model_domain(model,adjoint_relation(matrix,false)) &&
                inner_product(vector,vector,matrix->order,&norm);
        if (ok && scalar_equal(&norm.real,&zero))
            ok=model_stop(model,"SCIENCE_NONZERO_STATE_REQUIRED");
        if (ok && !verify_eigenvector(matrix,vector,&lambda))
            ok=model_stop(model,"SCIENCE_EIGENSTATE_UNPROVED");
        free(matrix);
        if (status==READ_INVALID) return model_stop(model,"SCIENCE_INPUT_INVALID");
        if (!ok) return false;
        md_write(model->proof,"{\"根拠\":\"エルミート演算子と非零状態に対して Aψ=λψ を厳密比較\"}");
        md_write(writer,",\"固有状態\":true");
        return writer->ok && model->proof->ok;
    }
    const Scalar half={"1/2"}, minus_half={"-1/2"};
    Scalar lambda;
    if (!model_shape(model,data,MD_JSON_OBJECT,3u) ||
        !model_domain(model,true_member(json,data,"正のzから正のxへの有向角")) ||
        !model_number(model,md_json_get(json,data,"固有値のℏ係数"),&lambda)) return false;
    bool positive=scalar_equal(&lambda,&half);
    if (!model_domain(model,positive || scalar_equal(&lambda,&minus_half))) return false;
    md_write(model->proof,"{\"出所\":\"https://ocw.mit.edu/courses/8-05-quantum-physics-ii-fall-2013/"
                          "a56c316e4ec548d8bd0a554fac9a74e8_MIT8_05F13_Chap_02.pdf#page=16\","
                          "\"箇所\":\"4 Spin states in arbitrary direction\","
                          "\"根拠\":\"(σ_z cos θ+σ_x sin θ)ψ=±ψ。半角成分が cos²(θ/2)+sin²(θ/2)=1 を満たす。\"}");
    md_write(writer,",\"基底\":\"σ_z の正・負の固有状態の順\","
                    "\"記号\":\"c=cos(θ/2)、s=sin(θ/2)。実数θの全域を扱う。\",");
    write_named_scalar(writer,"固有値のℏ係数",&lambda);
    md_write(writer,positive ? ",\"固有状態比較\":\"(c,s)\"" : ",\"固有状態比較\":\"(-s,c)\"");
    return writer->ok && model->proof->ok;
}

static bool spin_theta(ScienceSpan *span)
{
    return choice_token(span,"\\theta") || choice_token(span,"theta") || choice_token(span,"θ");
}

static bool spin_theta_argument(ScienceSpan *span,bool *half)
{
    spin_math_space(span);
    bool paren=choice_token(span,"(");
    bool brace=!paren && choice_token(span,"{");
    bool fraction=choice_token(span,"\\frac") || choice_token(span,"\\tfrac") ||
                  choice_token(span,"\\dfrac");
    *half=fraction;
    if (fraction) {
        if (!choice_token(span,"{") || !spin_theta(span) || !choice_token(span,"}") ||
            !choice_token(span,"{") || !choice_token(span,"2") || !choice_token(span,"}")) return false;
    } else {
        if (!spin_theta(span)) return false;
        *half=(paren || brace) && choice_token(span,"/");
        if (*half && !choice_token(span,"2")) return false;
    }
    spin_math_space(span);
    return (!paren || choice_token(span,")")) && (!brace || choice_token(span,"}"));
}

static bool spin_component_expression(ScienceSpan input,char *out,size_t capacity)
{
    char buffer[FORMULA_TEXT_LIMIT]={0};
    MdWriter rewritten={buffer,0,sizeof buffer,true};
    while (input.begin!=input.end) {
        ScienceSpan trig=input;
        bool cosine=choice_token(&trig,"\\cos") || choice_token(&trig,"cos");
        bool sine=!cosine && (choice_token(&trig,"\\sin") || choice_token(&trig,"sin"));
        if (cosine || sine) {
            bool half;
            if (!spin_theta_argument(&trig,&half)) return false;
            md_write(&rewritten,half ? (cosine ? "(c)" : "(s)") :
                           (cosine ? "(c^2-s^2)" : "(2*c*s)"));
            input=trig;
        } else {
            md_write_n(&rewritten,input.begin,1u);
            ++input.begin;
        }
    }
    return rewritten.ok && formula_normalize(buffer,rewritten.len,NULL,true,out,capacity);
}

static bool spin_braced(ScienceSpan *text,ScienceSpan *body)
{
    if (!choice_token(text,"{")) return false;
    const char *begin=text->begin;
    unsigned depth=1;
    for (const char *at=begin;at<text->end;++at) {
        if (*at=='{') ++depth;
        else if (*at=='}' && --depth==0u) {
            *body=(ScienceSpan){begin,at};
            text->begin=at+1;
            return true;
        }
    }
    return false;
}

static bool spin_option_pair(ScienceSpan text,ScienceSpan components[2])
{
    spin_math_space(&text);
    if (choice_token(&text,"\\binom"))
        return spin_braced(&text,&components[0]) && spin_braced(&text,&components[1]) &&
               spin_suffix(text);
    const char *outer=choice_token(&text,"(") ? ")" : choice_token(&text,"[") ? "]" : NULL;
    const char *ending=NULL;
    if (choice_token(&text,"\\begin{pmatrix}")) ending="\\end{pmatrix}";
    else if (choice_token(&text,"\\begin{bmatrix}")) ending="\\end{bmatrix}";
    else if (choice_token(&text,"\\begin{matrix}")) ending="\\end{matrix}";
    else if (choice_token(&text,"\\begin{array}")) {
        ScienceSpan layout;
        if (!spin_braced(&text,&layout) || layout.end-layout.begin!=1 ||
            !strchr("clr",*layout.begin)) return false;
        ending="\\end{array}";
    } else {
        ending=outer;
        outer=NULL;
    }
    if (!ending) return false;

    const char *begin=text.begin;
    unsigned depth=0;
    bool split=false;
    for (const char *at=begin;at<text.end;++at) {
        ScienceSpan token={at,text.end};
        if (!depth && (choice_prefix(token,ending) || choice_prefix(token,"\\right"))) {
            if (!split) return false;
            components[1]=(ScienceSpan){begin,at};
            spin_math_space(&token);
            if (!choice_token(&token,ending)) return false;
            spin_math_space(&token);
            return (!outer || choice_token(&token,outer)) && spin_suffix(token);
        }
        if (strchr("([{",*at)) ++depth;
        else if (strchr(")]}",*at)) {
            if (!depth) return false;
            --depth;
        } else if (!depth && (*at==',' || *at==';' || choice_prefix(token,"\\\\"))) {
            if (split) return false;
            components[0]=(ScienceSpan){begin,at};
            if (*at=='\\') ++at;
            begin=at+1;
            split=true;
        }
    }
    return false;
}

static bool spin_exterior_scale(ScienceSpan *text,bool *nonzero)
{
    spin_math_space(text);
    ScienceSpan prefactor=*text, exponent;
    Complex scale;
    bool sign=choice_token(&prefactor,"-") || choice_token(&prefactor,"−") ||
              choice_token(&prefactor,"+");
    ScienceSpan phase=prefactor;
    if (choice_token(&phase,"e^") && spin_braced(&phase,&exponent)) {
        if (!choice_token(&exponent,"i") ||
            (!choice_token(&exponent,"\\phi") && !choice_token(&exponent,"\\alpha") &&
             !choice_token(&exponent,"φ") && !choice_token(&exponent,"α") &&
             !spin_theta(&exponent) && !choice_scalar(&exponent,&scale.real)) ||
            choice_trim(exponent).begin!=exponent.end) return false;
        *nonzero=true;
        *text=phase;
    } else {
        bool paren=choice_token(&prefactor,"(");
        if (choice_matrix_entry(&prefactor,&scale) && (!paren || choice_token(&prefactor,")"))) {
            *nonzero=!complex_is_zero(&scale);
            *text=prefactor;
        } else if (sign) {
            (void)(choice_token(text,"-") || choice_token(text,"−") || choice_token(text,"+"));
            *nonzero=true;
        } else return false;
    }
    (void)(choice_token(text,"*") || choice_token(text,"\\cdot") || choice_token(text,"·"));
    return true;
}

static bool spin_eval_symbolic(const char *expr,const char *bindings,Scalar *out)
{
    MdMathResult result;
    return md_math_algebra(MD_ALGEBRA_EVALUATE,expr,strlen(expr),bindings,strlen(bindings),
                           &result)==MD_OK && result.adopted && read_canonical_wire(result.value,out);
}

static bool spin_identity(const char *a,const char *b,bool *same)
{
    static const char *const symbols[]={"c","s","i"};
    return md_math_equivalent_rational_expressions(a,strlen(a),b,strlen(b),symbols,
                           sizeof symbols/sizeof *symbols,NULL,0u,NULL,0u,same);
}

static bool spin_eigenstate_candidate(ScienceSpan option,const char *expected,bool *same)
{
    *same=false;
    if (choice_phrase(option,"hbar") || choice_phrase(option,"ℏ") || choice_phrase(option,"ħ")) return true;
    ScienceSpan components[2],candidate=option;
    bool nonzero=true;
    if (!spin_option_pair(candidate,components)) {
        if (!spin_exterior_scale(&candidate,&nonzero) || !spin_option_pair(candidate,components)) return false;
        if (!nonzero) return true;
    }
    bool positive=!strcmp(expected,"(c,s)");
    if (!positive && strcmp(expected,"(-s,c)")) return false;
    const char *x=positive ? "c" : "(-s)",*y=positive ? "s" : "c";
    char a[FORMULA_TEXT_LIMIT],b[FORMULA_TEXT_LIMIT],lhs[FORMULA_TEXT_LIMIT*2u],
         rhs[FORMULA_TEXT_LIMIT*2u];
    if (!spin_component_expression(components[0],a,sizeof a) ||
        !spin_component_expression(components[1],b,sizeof b)) return false;
    int m=snprintf(lhs,sizeof lhs,"(%s)*%s",a,y);
    int n=snprintf(rhs,sizeof rhs,"(%s)*%s",b,x);
    bool proportional;
    if (m<0 || (size_t)m>=sizeof lhs || n<0 || (size_t)n>=sizeof rhs ||
        !spin_identity(lhs,rhs,&proportional)) return false;
    if (!proportional) return true;
    bool zero_a,zero_b;
    if (!spin_identity(a,"0",&zero_a) || !spin_identity(b,"0",&zero_b)) return false;
    if (zero_a && zero_b) return true;

    /* Identify a possible constant complex multiplier, then prove it identically.
       Both trig components cannot vanish, even at θ=π where tan(θ/2) has a pole. */
    Scalar plus_i,minus_i,re,im;
    if (!spin_eval_symbolic(a,positive ? "c=1,s=0,i=1" : "c=0,s=-1,i=1",&plus_i) ||
        !spin_eval_symbolic(a,positive ? "c=1,s=0,i=-1" : "c=0,s=-1,i=-1",&minus_i) ||
        !scalar_op(&re,&plus_i,&minus_i,MD_MATH_ADD) ||
        !scalar_op(&im,&plus_i,&minus_i,MD_MATH_SUBTRACT) ||
        !scalar_op(&re,&re,&spin_two,MD_MATH_DIVIDE) ||
        !scalar_op(&im,&im,&spin_two,MD_MATH_DIVIDE)) return false;
    if (scalar_equal(&re,&zero) && scalar_equal(&im,&zero)) return false;
    n=snprintf(rhs,sizeof rhs,"((%s)+(%s)*i)*%s",re.text,im.text,x);
    if (n<0 || (size_t)n>=sizeof rhs || !spin_identity(a,rhs,same)) return false;
    return *same;
}

static bool spin_direction_terms(ScienceSpan question)
{
    for (const char *at=question.begin;at<question.end;++at) {
        if (at!=question.begin && choice_word(at[-1])) continue;
        ScienceSpan equation={at,question.end};
        bool half;
        Scalar y;
        if (direction_symbol(&equation) && choice_token(&equation,"=") &&
            choice_token(&equation,"(") &&
            (choice_token(&equation,"\\sin") || choice_token(&equation,"sin")) &&
            spin_theta_argument(&equation,&half) && !half &&
            choice_token(&equation,",") && choice_scalar(&equation,&y) && scalar_equal(&y,&zero) &&
            choice_token(&equation,",") &&
            (choice_token(&equation,"\\cos") || choice_token(&equation,"cos")) &&
            spin_theta_argument(&equation,&half) && !half && choice_token(&equation,")")) return true;
    }
    return false;
}

static bool spin_hbar_eigenvalue(ScienceSpan target,Scalar *value)
{
    spin_math_space(&target);
    bool negative=choice_token(&target,"-") || choice_token(&target,"−");
    if (!negative) (void)choice_token(&target,"+");
    ChoiceNumber lambda;
    if (choice_token(&target,"\\frac") || choice_token(&target,"\\tfrac") ||
        choice_token(&target,"\\dfrac")) {
        ScienceSpan numerator,denominator;
        Scalar divisor;
        if (!spin_braced(&target,&numerator) || !spin_braced(&target,&denominator) ||
            !choice_number(&numerator,&lambda,true) || lambda.dimension!=CHOICE_HBAR ||
            choice_trim(numerator).begin!=numerator.end ||
            !choice_scalar(&denominator,&divisor) || !scalar_positive(&divisor) ||
            choice_trim(denominator).begin!=denominator.end ||
            !scalar_op(value,&lambda.value,&divisor,MD_MATH_DIVIDE)) return false;
    } else {
        if (!choice_number(&target,&lambda,true) || lambda.dimension!=CHOICE_HBAR) return false;
        *value=lambda.value;
    }
    if (negative) scalar_negative(value);
    return spin_suffix(target) || choice_prefix(target,"of ") || choice_prefix(target,"for ");
}

static const char *choice_spin_direction_eigenstate(ScienceSpan question,MdWriter *data,ChoiceMeasure *measure)
{
    if ((!choice_phrase(question,"eigenvector") && !choice_phrase(question,"eigenstate") &&
         !choice_phrase(question,"固有状態") && !choice_phrase(question,"固有ベクトル")) ||
        (!choice_phrase(question,"spin-1/2") && !choice_phrase(question,"spin 1/2") &&
         !choice_phrase(question,"spinor") && !choice_phrase(question,"spin-half") &&
         !choice_phrase(question,"spin-½") && !choice_phrase(question,"スピン1/2"))) return NULL;
    if (!spin_direction_terms(question)) {
        bool plane=choice_phrase(question,"x-z plane") || choice_phrase(question,"x–z plane") ||
                   choice_phrase(question,"xz plane") ||
                   choice_phrase(question,"xz平面");
        bool from=choice_phrase(question,"from +z") || choice_phrase(question,"from the positive z") ||
                  choice_phrase(question,"from the z-axis") || choice_phrase(question,"from the z axis") ||
                  choice_phrase(question,"正のz軸から");
        bool toward=choice_phrase(question,"toward +x") || choice_phrase(question,"towards +x") ||
                    choice_phrase(question,"toward the positive x") ||
                    choice_phrase(question,"towards the positive x") || choice_phrase(question,"正のx軸方向");
        if (!plane || !from || !toward ||
            (!choice_phrase(question,"theta") && !choice_phrase(question,"θ"))) return NULL;
    }
    const char *label="eigenvalue";
    const char *at=choice_phrase(question,label);
    if (!at) {
        label="固有値";
        at=choice_phrase(question,label);
    }
    if (!at) return NULL;
    ScienceSpan target={at+strlen(label),question.end};
    (void)(choice_token(&target,"of") || choice_token(&target,"is") ||
           choice_token(&target,"=") || choice_token(&target,"が"));
    Scalar lambda;
    const Scalar half={"1/2"},minus_half={"-1/2"};
    if (!spin_hbar_eigenvalue(target,&lambda) ||
        (!scalar_equal(&lambda,&half) && !scalar_equal(&lambda,&minus_half))) return NULL;
    md_write(data,"{\"モデル\":\"スピン方向の固有状態\",\"正のzから正のxへの有向角\":true,\"固有値のℏ係数\":");
    write_scalar(data,&lambda);
    md_write(data,"}");
    *measure=COMPARE_EIGENSTATE;
    return "固有状態比較";
}


static const char *choice_quantum_spin(ScienceSpan question,MdWriter *data,ChoiceMeasure *measure)
{
    const char *result=choice_bloch(question,data,measure);
    if (!result) result=choice_angular_projection(question,data,measure);
    if (!result) result=choice_spin_component(question,data,measure);
    if (!result) result=choice_spin_direction_eigenstate(question,data,measure);
    if (result) return result;
    if (!pauli_unit_direction(question) || !pauli_direction_equation(question) ||
        (!choice_phrase(question,"eigenvalues") && !choice_phrase(question,"eigenvalue") &&
         !choice_phrase(question,"固有値"))) return NULL;
    md_write(data,"{\"モデル\":\"パウリ方向ハミルトニアン\",\"単位方向\":true}");
    *measure=COMPARE_FORMULA;
    return "式比較";
}

#endif
