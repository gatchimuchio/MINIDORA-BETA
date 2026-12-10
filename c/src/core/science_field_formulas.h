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

static bool rhombohedral_metric_formula(Model *model,int data,MdWriter *writer)
{
    if (!model_shape(model,data,MD_JSON_OBJECT,2u) ||
        !model_domain(model,true_member(model->input,data,"原始菱面体格子"))) return false;
    md_write(model->proof,"{\"出所\":\"https://onlinelibrary.wiley.com/iucr/itc/Cb/ch1o2v0001/sec1o2o5/\","
                          "\"箇所\":\"Direct and reciprocal rhombohedral-axis formulas\"}");
    md_write(writer,",\"記号の意味\":\"a>0 は稜長、t=cos α、−1/2<t<1、h,k,l は同時にゼロでないミラー指数。\","
                    "\"導出\":\"G=a²[(1−t)I+tJ]（Jは全成分1）。1/d²=(h,k,l)G⁻¹(h,k,l)ᵀ。\","
                    "\"式比較\":{\"角度\":\"alpha\",\"記号\":[\"a\",\"t\",\"h\",\"k\",\"l\"],\"正値\":[\"a\"],"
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

static const char *choice_field_formula(ScienceSpan question,MdWriter *data,ChoiceMeasure *measure)
{
    static const char *const crystal[]={"rhombohedral crystal","rhombohedral lattice","菱面体晶","菱面体格子"};
    bool wants_spacing=choice_phrase(question,"interplanar distance") || choice_phrase(question,"interplanar spacing") ||
                       choice_phrase(question,"面間隔") || choice_phrase(question,"面間距離");
    bool spacing=wants_spacing && field_premises(question,crystal,sizeof crystal/sizeof *crystal)==PREMISE_AFFIRMED &&
                 !choice_phrase(question,"hexagonal axes") && !choice_phrase(question,"六方軸");
    bool sphere=sphere_exterior_question(question);
    if (spacing==sphere) return NULL;
    if (spacing) md_write(data,"{\"モデル\":\"菱面体晶の面間隔\",\"原始菱面体格子\":true}");
    else md_write(data,"{\"モデル\":\"中空導体球の外部電場\",\"球面等電位境界\":true,"
                      "\"外来電荷と印加電場なし\":true}");
    *measure=COMPARE_FORMULA;
    return "式比較";
}

#endif
