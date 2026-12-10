#ifndef MD_SCIENCE_OSCILLATOR_H
#define MD_SCIENCE_OSCILLATOR_H

static bool anisotropic_oscillator_spectrum(Model *model,int data,MdWriter *writer)
{
    static const char *const quantum[]={"n_x","n_y","n_z"};
    static const char *const frequency[]={"omega_x","omega_y","omega_z"};
    const MdJson *json=model->input;
    int curvatures=md_json_get(json,data,"曲率比");
    Scalar dimension,curvature[3],ratio[3];
    long directions=0;
    if (!model_shape(model,data,MD_JSON_OBJECT,curvatures<0 ? 3u : 4u) ||
        !model_number(model,md_json_get(json,data,"方向数"),&dimension) ||
        !model_domain(model,true_member(json,data,"独立方向") &&
            bounded_integer(&dimension,&directions) && directions>=1 && directions<=3))
        return false;

    size_t count=(size_t)directions;
    bool exact[3]={false};
    size_t axis[3]={0u,1u,2u};
    if (curvatures>=0) {
        if (!model_shape(model,curvatures,MD_JSON_ARRAY,count)) return false;
        int item=json->nodes[curvatures].child;
        for (size_t i=0;i<count;++i,item=json->nodes[item].next) {
            if (!model_number(model,item,&curvature[i]) ||
                !model_domain(model,scalar_positive(&curvature[i]))) return false;
            for (size_t j=0;j<i;++j) {
                if (scalar_equal(&curvature[i],&curvature[j])) {
                    axis[i]=j;
                    break;
                }
            }
            if (axis[i]==i) exact[i]=wave_exact_root(&curvature[i],&ratio[i]);
            else if ((exact[i]=exact[axis[i]])) ratio[i]=ratio[axis[i]];
        }
    }

    char text[FORMULA_TEXT_LIMIT];
    MdWriter expression={text,0,sizeof text,true};
    md_write(&expression,"hbar*(");
    for (size_t i=0;i<count;++i) {
        if (i) md_write(&expression,"+");
        if (exact[i]) {
            md_write(&expression,"omega*(");
            md_write(&expression,ratio[i].text);
            md_write(&expression,")");
        } else md_write(&expression,frequency[axis[i]]);
        md_write(&expression,"*(");
        md_write(&expression,quantum[i]);
        md_write(&expression,"+1/2)");
    }
    md_write(&expression,")");
    if (!expression.ok) return model_stop(model,"SCIENCE_RESOURCE_LIMIT");
    md_write(model->proof,"{\"出所\":\"https://web.phys.ntnu.no/~stovneng/TFY4215_2022/kvante/til5eng.pdf\","
                          "\"箇所\":\"5.1, (T5.1)–(T5.4)\"}");
    md_write(writer,",\"条件\":\"独立な直交モード。各量子数は非負整数。\"");
    if (curvatures>=0) {
        md_write(writer,",\"基準角振動数\":\"omega=sqrt(k/m)、k>0、m>0\",\"基準角振動数に対する各方向の比\":[");
        for (size_t i=0;i<count;++i) {
            if (i) md_write(writer,",");
            if (exact[i]) write_scalar(writer,&ratio[i]);
            else {
                char root[SCALAR_WIRE_CAP+8u];
                int bytes=snprintf(root,sizeof root,"sqrt(%s)",curvature[i].text);
                if (bytes<0 || (size_t)bytes>=sizeof root)
                    return model_stop(model,"SCIENCE_RESOURCE_LIMIT");
                md_quote_n(writer,root,(size_t)bytes);
            }
        }
        md_write(writer,"]");
    }
    md_write(writer,",\"式比較\":{\"記号\":[\"hbar\"");
    if (curvatures>=0) md_write(writer,",\"omega\"");
    for (size_t i=0;i<count;++i) {
        if (exact[i] || axis[i]!=i) continue;
        md_write(writer,",");
        md_quote_n(writer,frequency[i],strlen(frequency[i]));
    }
    for (size_t i=0;i<count;++i) {
        md_write(writer,",");
        md_quote_n(writer,quantum[i],strlen(quantum[i]));
    }
    md_write(writer,"],\"正値\":[\"hbar\"");
    if (curvatures>=0) md_write(writer,",\"omega\",\"k\",\"m\"");
    for (size_t i=0;i<count;++i) {
        md_write(writer,",");
        md_quote_n(writer,frequency[i],strlen(frequency[i]));
    }
    md_write(writer,"]");
    if (curvatures>=0) {
        md_write(writer,",\"正根\":{\"omega\":\"k/m\"");
        for (size_t i=0;i<count;++i) {
            if (axis[i]!=i || scalar_equal(&curvature[i],&one)) continue;
            md_write(writer,",");
            md_quote_n(writer,frequency[i],strlen(frequency[i]));
            md_write(writer,":\"(");
            md_write(writer,curvature[i].text);
            md_write(writer,")*k/m\"");
        }
        md_write(writer,"}");
        bool aliases=false;
        for (size_t i=0;i<count;++i) {
            if (!exact[i] && axis[i]==i) continue;
            md_write(writer,aliases ? "," : ",\"略記\":{");
            aliases=true;
            md_quote_n(writer,frequency[i],strlen(frequency[i]));
            md_write(writer,":");
            if (exact[i]) {
                md_write(writer,"\"omega*(");
                md_write(writer,ratio[i].text);
                md_write(writer,")\"");
            } else {
                const char *base=frequency[axis[i]];
                md_quote_n(writer,base,strlen(base));
            }
        }
        if (aliases) md_write(writer,"}");
    }
    md_write(writer,",\"成分\":[{\"変数\":\"E\",\"式\":");
    md_quote_n(writer,text,expression.len);
    md_write(writer,"}]}");
    return writer->ok && model->proof->ok;
}

static size_t oscillator_dimensions(ScienceSpan text)
{
    static const char *const names[][7]={
        {"one-dimensional","one dimensional","one dimension","1D","1-dimensional","一次元",NULL},
        {"two-dimensional","two dimensional","two dimensions","2D","2-dimensional","二次元","xy plane"},
        {"three-dimensional","three dimensional","three dimensions","3D","3-dimensional","三次元",NULL}
    };
    size_t count=0;
    for (size_t i=0;i<sizeof names/sizeof *names;++i) {
        for (size_t j=0;j<sizeof names[i]/sizeof *names[i] && names[i][j];++j) {
            if (premise_presence(text,names[i][j],NULL)!=PREMISE_AFFIRMED) continue;
            if (count && count!=i+1u) return 0;
            count=i+1u;
        }
    }
    return count;
}

static ScienceSpan oscillator_potential(ScienceSpan text,const char *role)
{
    ScienceSpan clause={role,text.end};
    const char *start=choice_character(clause,'=');
    if (start && !memchr(role,'?',(size_t)(start-role)) &&
        !memchr(role,'.',(size_t)(start-role))) ++start;
    else {
        start=choice_phrase(clause,"given by");
        if (start) start+=strlen("given by");
        else {
            start=choice_phrase(clause,"defined by");
            if (!start) return (ScienceSpan){text.end,text.end};
            start+=strlen("defined by");
        }
    }
    ScienceSpan formula=choice_trim((ScienceSpan){start,text.end});
    if (!choice_token(&formula,"$$") && !choice_token(&formula,"$") &&
        !choice_token(&formula,"\\(")) (void)choice_token(&formula,"\\[");
    start=formula.begin;
    const char *end=start;
    size_t depth=0;
    for (;end<text.end;++end) {
        ScienceSpan tail={end,text.end};
        if (!depth && (strchr(",;?!$",*end) ||
            (*end=='.' && (end+1==text.end || !choice_digit(end[1]))) ||
            choice_prefix(tail,"\\)") || choice_prefix(tail,"\\]") ||
            (end>start && choice_space(end[-1]) &&
             ((choice_prefix(tail,"where") && choice_phrase(tail,"where")==end) ||
              (choice_prefix(tail,"with") && choice_phrase(tail,"with")==end))))) break;
        if (strchr("([{",*end)) ++depth;
        if (strchr(")]}",*end) && depth) --depth;
    }
    return choice_trim((ScienceSpan){start,end});
}

static bool oscillator_curvature(const char *expression,const char *bindings,Scalar *value)
{
    static const Scalar two={"2"};
    MdMathResult evaluated;
    return md_math_algebra(MD_ALGEBRA_EVALUATE,expression,strlen(expression),bindings,strlen(bindings),
                           &evaluated)==MD_OK && evaluated.adopted &&
           read_canonical_wire(evaluated.value,value) &&
           scalar_op(value,value,&two,MD_MATH_MULTIPLY) && scalar_positive(value);
}

static bool oscillator_polar_curvatures(ScienceSpan potential,Scalar axes[2])
{
    const char *const symbols[]={"k","r","t"};
    const char *const positive[]={"k"};
    char expression[FORMULA_TEXT_LIMIT],expected[FORMULA_TEXT_LIMIT];
    Scalar anisotropy;
    if (!formula_normalize(potential.begin,(size_t)(potential.end-potential.begin),
                           "theta",true,expression,sizeof expression) ||
        !oscillator_curvature(expression,"k=1,r=1,t=1",&axes[0]) ||
        !oscillator_curvature(expression,"k=1,r=1,t=0",&axes[1]) ||
        !scalar_op(&anisotropy,&axes[0],&axes[1],MD_MATH_SUBTRACT)) return false;
    int length=snprintf(expected,sizeof expected,"k*r^2*((%s)+(%s)*t^2)/2",axes[1].text,anisotropy.text);
    bool same;
    return length>0 && (size_t)length<sizeof expected &&
        md_math_equivalent_rational_expressions(expression,strlen(expression),expected,(size_t)length,
            symbols,3u,positive,1u,NULL,0u,&same) && same;
}

static const char *choice_anisotropic_oscillator(ScienceSpan question,MdWriter *data,ChoiceMeasure *measure)
{
    if ((!choice_phrase(question,"energy spectrum") && !choice_phrase(question,"energy levels") &&
         !choice_phrase(question,"energy eigenvalues") && !choice_phrase(question,"エネルギー準位") &&
        !choice_phrase(question,"エネルギースペクトル")) ||
        (premise_presence(question,"relativistic",NULL)==PREMISE_AFFIRMED &&
         !choice_phrase(question,"non-relativistic")) ||
        (choice_phrase(question,"相対論的") && !choice_phrase(question,"非相対論的"))) return NULL;

    size_t dimensions=oscillator_dimensions(question);
    if (!dimensions) return NULL;
    const char *potential=choice_phrase(question,"potential");
    if (!potential) potential=choice_phrase(question,"ポテンシャル");
    Scalar curvatures[2];
    bool polar=potential && dimensions==2u &&
        oscillator_polar_curvatures(oscillator_potential(question,potential),curvatures);
    if (!polar) {
        if ((potential && choice_character((ScienceSpan){potential,question.end},'=')) ||
            (!choice_phrase(question,"harmonic oscillator") && !choice_phrase(question,"調和振動子")) ||
            (premise_presence(question,"independent",NULL)!=PREMISE_AFFIRMED &&
             premise_presence(question,"uncoupled",NULL)!=PREMISE_AFFIRMED &&
             premise_presence(question,"separable",NULL)!=PREMISE_AFFIRMED &&
             premise_presence(question,"独立",NULL)!=PREMISE_AFFIRMED)) return NULL;
    }
    char count[2]={(char)('0'+dimensions),'\0'};
    md_write(data,"{\"モデル\":\"異方的調和振動子の準位\",\"独立方向\":true,\"方向数\":");
    md_write(data,count);
    if (polar) {
        md_write(data,",\"曲率比\":[");
        write_scalar(data,&curvatures[0]);
        md_write(data,",");
        write_scalar(data,&curvatures[1]);
        md_write(data,"]");
    }
    md_write(data,"}");
    if (!data->ok) return NULL;
    *measure=COMPARE_FORMULA;
    return "式比較";
}

#endif
