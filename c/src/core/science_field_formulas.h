#ifndef MD_SCIENCE_FIELD_FORMULAS_H
#define MD_SCIENCE_FIELD_FORMULAS_H

static bool sphere_exterior_formula(Model *model,int data,MdWriter *writer)
{
    if (!model_shape(model,data,MD_JSON_OBJECT,3u) ||
        !model_domain(model,true_member(model->input,data,"球面等電位境界") &&
                      true_member(model->input,data,"外来電荷と印加電場なし"))) return false;
    md_write(model->proof,"{\"出所\":\"https://openstax.org/books/university-physics-volume-2/pages/"
                          "7-5-equipotential-surfaces-and-conductors\",\"箇所\":\"7.5 Conductors\"}");
    md_write(writer,",\"記号の意味\":\"q は空洞の電荷と導体の電荷を合わせた総電荷、L は球の中心から観測点までの距離、"
                    "k=1/(4π eps0) は真空のクーロン定数。E は外向き半径方向の符号付き成分。\"," 
                    "\"式比較\":{\"記号\":[\"q\",\"pi\",\"eps0\",\"L\"],\"正値\":[\"pi\",\"eps0\",\"L\"],"
                    "\"略記\":{\"k\":\"1/(4*pi*eps0)\"},"
                    "\"成分\":[{\"変数\":\"E\",\"式\":\"q/(4*pi*eps0*L^2)\"}]}");
    return writer->ok && model->proof->ok;
}

static bool rhombohedral_spacing(Model *model,int data,MdWriter *writer)
{
    const MdJson *json=model->input;
    int indices=md_json_get(json,data,"ミラー指数");
    Scalar edge;
    double angle;
    if (!model_shape(model,indices,MD_JSON_ARRAY,3u) ||
        !read_length_metres(model,md_json_get(json,data,"稜長"),&edge) ||
        !read_angle_radians(model,md_json_get(json,data,"共通角"),&angle)) return false;
    if (!model_domain(model,scalar_positive(&edge) && angle>0.0 && angle<2.0*acos(-1.0)/3.0))
        return false;
    double length;
    if (!scalar_to_double(&edge,&length) || length<=0.0)
        return model_stop(model,"SCIENCE_RESOURCE_LIMIT");

    double index[3];
    size_t at=0;
    for (int item=json->nodes[indices].child;item>=0;item=json->nodes[item].next,++at) {
        Scalar value;
        long integer;
        if (!model_number(model,item,&value) || !model_domain(model,bounded_integer(&value,&integer)))
            return false;
        index[at]=(double)integer;
    }
    double h=index[0],k=index[1],l=index[2];
    if (!model_domain(model,h!=0.0 || k!=0.0 || l!=0.0)) return false;
    /* Project onto (1,1,1) and its orthogonal complement in the inverse metric. */
    double half_sine=sin(angle/2.0);
    double transverse=2.0*half_sine*half_sine, axial=1.0+2.0*cos(angle);
    double sum=h+k+l, hk=h-k, kl=k-l, lh=l-h;
    if (transverse<=0.0 || axial<=0.0) return model_stop(model,"SCIENCE_RESOURCE_LIMIT");
    double reciprocal=(sum*sum/axial+(hk*hk+kl*kl+lh*lh)/transverse)/3.0;
    double spacing=length/sqrt(reciprocal);
    Scalar result;
    if (spacing<=0.0 || !scalar_from_double(spacing,&result))
        return model_stop(model,"SCIENCE_RESOURCE_LIMIT");
    md_write(writer,",\"面間隔\":");
    write_quantity(writer,&result,"unit.metre");
    write_approximation(model,writer);
    return writer->ok && model->proof->ok;
}

static bool rhombohedral_metric_formula(Model *model,int data,MdWriter *writer)
{
    if (!node_kind(model->input,data,MD_JSON_OBJECT)) return model_stop(model,"SCIENCE_INPUT_INVALID");
    size_t fields=size_of(model->input,data);
    if (!model_shape(model,data,MD_JSON_OBJECT,fields==5u ? 5u : 2u) ||
        !model_domain(model,true_member(model->input,data,"原始菱面体格子"))) return false;
    md_write(writer,",\"記号の意味\":\"a>0 は稜長、t=cos α、−1/2<t<1、h,k,l は同時にゼロでないミラー指数。\","
                    "\"導出\":\"G=a²[(1−t)I+tJ]（Jは全成分1）。1/d²=(h,k,l)G⁻¹(h,k,l)ᵀ。\"");
    if (fields==5u && !rhombohedral_spacing(model,data,writer)) return false;
    if (model->conversion_count) md_write(model->proof,",");
    md_write(model->proof,"{\"出所\":\"https://onlinelibrary.wiley.com/iucr/itc/Cb/ch1o2v0001/sec1o2o5/\","
                          "\"箇所\":\"Direct and reciprocal rhombohedral-axis formulas\"}");
    if (fields==2u) md_write(writer,",\"式比較\":{\"角度\":\"alpha\",\"記号\":[\"a\",\"t\",\"h\",\"k\",\"l\"],\"正値\":[\"a\"],"
                    "\"正値式\":[\"1-t\",\"1+2*t\",\"1+t\",\"1-t^2\",\"1+t-2*t^2\","
                    "\"1-3*t^2+2*t^3\",\"(1+t)*(h^2+k^2+l^2)-2*t*(h*k+h*l+k*l)\","
                    "\"(1-t^2)*(h^2+k^2+l^2)+2*(t^2-t)*(h*k+h*l+k*l)\"],"
                    "\"成分\":[{\"変数\":\"d\",\"主平方根\":true,\"式\":"
                    "\"sqrt(a^2*(1-t)*(1+2*t)/((1+t)*(h^2+k^2+l^2)-2*t*(h*k+h*l+k*l)))\"}]}");
    return writer->ok && model->proof->ok;
}

static unsigned field_premises(ScienceSpan question,const char *const *terms,size_t count)
{
    unsigned flags=0;
    for (size_t i=0;i<count;++i) flags|=premise_presence(question,terms[i],NULL);
    return flags;
}

static bool sphere_exterior_question(ScienceSpan question)
{
    static const char *const spherical[]={"conducting sphere","spherical conductor","conductor sphere","導体球","球形導体"};
    static const char *const grounded[]={"grounded","earthed","接地され","接地した"};
    static const char *const external[]={"external charges","external charge","external point charge","applied field","applied electric field",
                                        "uniform external field","外来電荷","印加電場"};
    bool exterior=choice_phrase(question,"outside") || choice_phrase(question,"exterior") ||
                  choice_phrase(question,"球外") || choice_phrase(question,"外部");
    bool field=choice_phrase(question,"electric field") || choice_phrase(question,"電場") ||
               choice_phrase(question,"電界");
    bool cavity=choice_phrase(question,"cavity") || choice_phrase(question,"hollow") ||
                choice_phrase(question,"空洞") || choice_phrase(question,"中空");
    if (!field || !exterior || !cavity ||
        field_premises(question,spherical,sizeof spherical/sizeof *spherical)!=PREMISE_AFFIRMED ||
        (field_premises(question,grounded,sizeof grounded/sizeof *grounded)&PREMISE_AFFIRMED)) return false;
    unsigned outside_sources=field_premises(question,external,sizeof external/sizeof *external);
    if (outside_sources&PREMISE_AFFIRMED) return false;
    bool empty_boundary=(outside_sources==PREMISE_DENIED) ||
                        choice_phrase(question,"no external field") ||
                        choice_phrase(question,"without an external field") ||
                        choice_phrase(question,"外来電荷も印加電場もない");
    bool net_charge=choice_phrase(question,"total charge") || choice_phrase(question,"net charge") ||
                    choice_phrase(question,"総電荷");
    bool neutral_shell=choice_phrase(question,"neutral conducting sphere") ||
                       choice_phrase(question,"neutral conductor") ||
                       choice_phrase(question,"neutral hollow") ||
                       choice_phrase(question,"uncharged spherical conductor") ||
                       choice_phrase(question,"uncharged conducting sphere") ||
                       choice_phrase(question,"帯電していない導体") ||
                       choice_phrase(question,"中性の導体");
    bool inner_charge=choice_phrase(question,"point charge") || choice_phrase(question,"点電荷");
    bool isolated=choice_phrase(question,"isolated") || choice_phrase(question,"孤立");
    return (net_charge || (neutral_shell && inner_charge)) && (empty_boundary || isolated);
}

static bool read_miller_indices(ScienceSpan span,Scalar index[3])
{
    span=choice_trim(span);
    if (span.end-span.begin==3 && choice_digit(span.begin[0]) && choice_digit(span.begin[1]) &&
        choice_digit(span.begin[2])) {
        for (size_t i=0;i<3u;++i) index[i]=(Scalar){{span.begin[i],'\0'}};
        return true;
    }
    for (size_t i=0;i<3u;++i) {
        long integer;
        if (!choice_scalar(&span,&index[i]) || !bounded_integer(&index[i],&integer)) return false;
        if (i+1u<3u) {
            const char *after=span.begin;
            if (!choice_token(&span,",") && span.begin==after) return false;
        }
    }
    return choice_trim(span).begin==span.end;
}

static bool bind_rhombohedral_spacing(ScienceSpan question,MdWriter *data,ChoiceNumber *observed)
{
    size_t count=choice_observations(question,observed);
    const ChoiceNumber *edge=NULL,*angle=NULL;
    for (size_t i=0;i<count;++i) {
        const ChoiceNumber *q=&observed[i];
        if (q->dimension!=CHOICE_LENGTH && q->dimension!=CHOICE_ANGLE) continue;
        const ChoiceNumber **slot=q->dimension==CHOICE_LENGTH ? &edge : &angle;
        if (*slot) return false;
        *slot=q;
    }
    if (!edge || !angle) return false;
    Scalar indices[3];
    bool found=false;
    for (const char *at=question.begin;at!=question.end;++at) {
        if (*at!='(') continue;
        const char *end=formula_close(at,question.end);
        Scalar tuple[3];
        if (!end || !read_miller_indices((ScienceSpan){at+1,end},tuple)) continue;
        if (found && (!scalar_equal(&indices[0],&tuple[0]) || !scalar_equal(&indices[1],&tuple[1]) ||
                      !scalar_equal(&indices[2],&tuple[2]))) return false;
        memcpy(indices,tuple,sizeof indices);
        found=true;
        at=end;
    }
    if (!found) return false;
    md_write(data,",\"稜長\":");
    write_quantity(data,&edge->value,edge->unit);
    md_write(data,",\"共通角\":");
    write_quantity(data,&angle->value,angle->unit);
    md_write(data,",\"ミラー指数\":[");
    for (size_t i=0;i<3u;++i) {
        if (i) md_write(data,",");
        write_scalar(data,&indices[i]);
    }
    md_write(data,"]");
    return true;
}

static const char *choice_field_formula(ScienceSpan question,MdWriter *data,ChoiceMeasure *measure,
                                        ChoiceNumber *observed)
{
    static const char *const crystal[]={"rhombohedral crystal","rhombohedral lattice","菱面体晶","菱面体格子"};
    bool wants_spacing=choice_phrase(question,"interplanar distance") || choice_phrase(question,"interplanar spacing") ||
                       choice_phrase(question,"面間隔") || choice_phrase(question,"面間距離");
    bool spacing=wants_spacing && field_premises(question,crystal,sizeof crystal/sizeof *crystal)==PREMISE_AFFIRMED &&
                 !choice_phrase(question,"hexagonal axes") && !choice_phrase(question,"六方軸");
    bool sphere=sphere_exterior_question(question);
    if (spacing==sphere) return NULL;
    if (spacing) {
        md_write(data,"{\"モデル\":\"菱面体晶の面間隔\",\"原始菱面体格子\":true");
        bool numeric=bind_rhombohedral_spacing(question,data,observed);
        md_write(data,"}");
        if (numeric) {
            *measure=COMPARE_LENGTH;
            return "面間隔";
        }
    } else md_write(data,"{\"モデル\":\"中空導体球の外部電場\",\"球面等電位境界\":true,"
                         "\"外来電荷と印加電場なし\":true}");
    *measure=COMPARE_FORMULA;
    return "式比較";
}

#endif
