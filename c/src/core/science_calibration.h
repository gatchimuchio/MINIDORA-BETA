#ifndef MD_SCIENCE_CALIBRATION_H
#define MD_SCIENCE_CALIBRATION_H

enum { TREND_LEVEL_LIMIT=16 };

typedef struct {
    Scalar level,mean;
    size_t count;
} TrendLevel;

typedef enum {
    TREND_INCREASE,TREND_DECREASE,TREND_NONDECREASE,TREND_NONINCREASE,TREND_CONSTANT
} TrendDirection;

static const char *const trend_names[]={"増加","減少","非減少","非増加","一定"};

static bool trend_level_accumulate(Model *model,int item,TrendLevel *levels,size_t *count)
{
    const MdJson *json=model->input;
    int measurements=md_json_get(json,item,"測定値");
    Scalar level;
    if (!model_shape(model,item,MD_JSON_OBJECT,2u) ||
        !node_kind(json,measurements,MD_JSON_ARRAY) || !size_of(json,measurements))
        return model_stop(model,"SCIENCE_INPUT_INVALID");
    if (!model_number(model,md_json_get(json,item,"水準"),&level)) return false;
    size_t i=0;
    int order=1;
    for (;i<*count;++i) {
        const Scalar *known=&levels[i].level;
        if (!md_math_compare_literals(known->text,strlen(known->text),level.text,strlen(level.text),&order))
            return false;
        if (order>=0) break;
    }
    if (i==*count || order!=0) {
        memmove(levels+i+1u,levels+i,(*count-i)*sizeof *levels);
        levels[i]=(TrendLevel){level,zero,0u};
        ++*count;
    }
    for (int sample=json->nodes[measurements].child;sample>=0;sample=json->nodes[sample].next) {
        Scalar reading;
        if (!model_number(model,sample,&reading) ||
            !scalar_op(&levels[i].mean,&levels[i].mean,&reading,MD_MATH_ADD)) return false;
        ++levels[i].count;
    }
    return true;
}

static bool trend_sign_supported(TrendDirection direction,int sign)
{
    switch (direction) {
        case TREND_INCREASE: return sign>0;
        case TREND_DECREASE: return sign<0;
        case TREND_NONDECREASE: return sign>=0;
        case TREND_NONINCREASE: return sign<=0;
        case TREND_CONSTANT: return sign==0;
    }
    return false;
}

static bool measurement_trend_consistency(Model *model,int data,MdWriter *writer)
{
    const MdJson *json=model->input;
    const char *expected=string_at(json,md_json_get(json,data,"期待方向"));
    int series=md_json_get(json,data,"水準");
    if (!model_shape(model,data,MD_JSON_OBJECT,3u) || !expected || !node_kind(json,series,MD_JSON_ARRAY))
        return model_stop(model,"SCIENCE_INPUT_INVALID");
    size_t rows=size_of(json,series);
    if (rows>TREND_LEVEL_LIMIT) return model_stop(model,"SCIENCE_RESOURCE_LIMIT");
    if (rows<2u) return model_stop(model,"SCIENCE_DISTINCT_LEVELS_REQUIRED");
    size_t direction=0;
    while (direction<sizeof trend_names/sizeof *trend_names && strcmp(expected,trend_names[direction]))
        ++direction;
    if (direction==sizeof trend_names/sizeof *trend_names) return model_stop(model,"SCIENCE_INPUT_INVALID");
    TrendLevel *levels=malloc(rows*sizeof *levels);
    if (!levels) return model_stop(model,"SCIENCE_MEMORY_UNAVAILABLE");
    size_t size=0;
    bool ok=true,consistent=true;
    for (int item=json->nodes[series].child;item>=0 && ok;item=json->nodes[item].next)
        ok=trend_level_accumulate(model,item,levels,&size);
    if (ok && size<2u) ok=model_stop(model,"SCIENCE_DISTINCT_LEVELS_REQUIRED");
    for (size_t i=0;i<size && ok;++i) {
        Scalar divisor;
        (void)snprintf(divisor.text,sizeof divisor.text,"%zu",levels[i].count);
        Scalar *current=&levels[i].mean;
        ok=scalar_op(current,current,&divisor,MD_MATH_DIVIDE);
        if (ok && i) {
            const Scalar *previous=&levels[i-1u].mean;
            int sign;
            ok=md_math_compare_literals(current->text,strlen(current->text),
                                        previous->text,strlen(previous->text),&sign);
            if (ok && !trend_sign_supported((TrendDirection)direction,sign)) consistent=false;
        }
    }
    if (ok) {
        md_write(model->proof,"{\"集計\":\"同じ水準の反復をまとめて算術平均を厳密計算\","
                              "\"比較\":\"水準の昇順で隣り合う平均の大小を比較\"}");
        md_write(writer,",");
        md_write(writer,consistent ? "\"方向整合\":\"整合\"" : "\"方向整合\":\"不整合\"");
        md_write(writer,",\"水準別平均\":[");
        for (size_t i=0;i<size;++i) {
            if (i) md_write(writer,",");
            md_write(writer,"{");
            write_named_scalar(writer,"水準",&levels[i].level);
            md_write(writer,",");
            write_named_scalar(writer,"平均",&levels[i].mean);
            md_write(writer,"}");
        }
        md_write(writer,"]");
    }
    free(levels);
    return ok && writer->ok && model->proof->ok;
}

static unsigned trend_claim(ScienceSpan text)
{
    static const char *const agreeing[]={"consistent","in agreement","agree with","agrees with",
                                         "follow the expected trend","整合する","一致する"};
    static const char *const disagreeing[]={"inconsistent","disagree with","disagrees with",
                                            "不整合","合わない","一致しない","整合しない"};
    unsigned positive=0,negative=0;
    for (size_t i=0;i<sizeof agreeing/sizeof *agreeing;++i) positive|=premise_presence(text,agreeing[i],NULL);
    for (size_t i=0;i<sizeof disagreeing/sizeof *disagreeing;++i)
        negative|=premise_presence(text,disagreeing[i],NULL);
    unsigned yes=(positive&PREMISE_AFFIRMED) || (negative&PREMISE_DENIED);
    unsigned no=(negative&PREMISE_AFFIRMED) || (positive&PREMISE_DENIED);
    return (yes ? PREMISE_AFFIRMED : 0u) | (no ? PREMISE_DENIED : 0u);
}

static bool trend_choice_candidate(ScienceSpan option,const char *expected,bool *same)
{
    option=choice_trim(option);
    unsigned claim=trend_claim(option);
    if (!claim && (size_t)(option.end-option.begin)==strlen("整合") &&
        choice_prefix(option,"整合")) claim=PREMISE_AFFIRMED;
    if (claim!=PREMISE_AFFIRMED && claim!=PREMISE_DENIED) return false;
    if (strcmp(expected,"整合") && strcmp(expected,"不整合")) return false;
    *same=(claim==PREMISE_AFFIRMED)==!strcmp(expected,"整合");
    return true;
}

static bool trend_read_direction(ScienceSpan question,TrendDirection *direction)
{
    static const char *const labels[]={"expected direction","expected trend","期待方向"};
    static const char *const alias[][3]={
        {"increasing","strictly increasing","増加"},
        {"decreasing","strictly decreasing","減少"},
        {"nondecreasing","non-decreasing","非減少"},
        {"nonincreasing","non-increasing","非増加"},
        {"constant","unchanged","一定"}
    };
    for (size_t i=0;i<sizeof labels/sizeof *labels;++i) {
        const char *label=choice_phrase(question,labels[i]);
        if (!label) continue;
        ScienceSpan value={label+strlen(labels[i]),question.end};
        (void)(choice_token(&value,":") || choice_token(&value,"：") || choice_token(&value,"is") ||
               choice_token(&value,"は") || choice_token(&value,"="));
        value=choice_trim(value);
        for (size_t j=0;j<sizeof alias/sizeof *alias;++j) {
            for (size_t k=0;k<sizeof alias[j]/sizeof *alias[j];++k) {
                if (choice_phrase(value,alias[j][k])!=value.begin) continue;
                *direction=(TrendDirection)j;
                return true;
            }
        }
    }
    static const char *const slope_labels[]={"expected slope","期待傾き","期待する傾き"};
    for (size_t i=0;i<sizeof slope_labels/sizeof *slope_labels;++i) {
        const char *at=choice_phrase(question,slope_labels[i]);
        if (!at) continue;
        ScienceSpan slope={at+strlen(slope_labels[i]),question.end};
        (void)(choice_token(&slope,":") || choice_token(&slope,"：") || choice_token(&slope,"is") ||
               choice_token(&slope,"は") || choice_token(&slope,"="));
        bool negative=choice_token(&slope,"−");
        Scalar value;
        if (!choice_scalar(&slope,&value) || (negative && value.text[0]=='-')) return false;
        *direction=scalar_equal(&value,&zero) ? TREND_CONSTANT :
                   negative || value.text[0]=='-' ? TREND_DECREASE : TREND_INCREASE;
        return true;
    }
    return false;
}

static bool trend_row(ScienceSpan *text,MdWriter *data,const Scalar *level,size_t rows)
{
    bool bracket=choice_token(text,"[");
    bool paren=!bracket && choice_token(text,"(");
    Scalar sample;
    if (!choice_scalar(text,&sample)) return false;
    if (rows) md_write(data,",");
    md_write(data,"{");
    write_named_scalar(data,"水準",level);
    md_write(data,",\"測定値\":[");
    write_scalar(data,&sample);
    while (choice_token(text,",") || choice_token(text,"、")) {
        if (!choice_scalar(text,&sample)) return false;
        md_write(data,",");
        write_scalar(data,&sample);
    }
    if ((bracket && !choice_token(text,"]")) || (paren && !choice_token(text,")"))) return false;
    md_write(data,"]}");
    return data->ok;
}

static bool trend_table(ScienceSpan question,MdWriter *data)
{
    static const char *const heads[]={"replicates by level","replicate readings by level","水準ごとの反復測定"};
    for (size_t i=0;i<sizeof heads/sizeof *heads;++i) {
        const char *head=choice_phrase(question,heads[i]);
        if (!head) continue;
        ScienceSpan rows={head+strlen(heads[i]),question.end};
        (void)(choice_token(&rows,":") || choice_token(&rows,"："));
        size_t count=0;
        do {
            Scalar level;
            (void)(choice_token(&rows,"level") || choice_token(&rows,"水準"));
            if (count==TREND_LEVEL_LIMIT || !choice_scalar(&rows,&level) ||
                (!choice_token(&rows,":") && !choice_token(&rows,"：") && !choice_token(&rows,"=")) ||
                !trend_row(&rows,data,&level,count)) return false;
            ++count;
        } while (choice_token(&rows,";") || choice_token(&rows,"；"));
        rows=choice_trim(rows);
        return count>=2u && (rows.begin==rows.end || *rows.begin=='.' ||
                           choice_prefix(rows,"。") || *rows.begin=='?');
    }
    return false;
}

static bool trend_named_levels(ScienceSpan question,MdWriter *data)
{
    static const char *const names[]={"concentration of","level","水準"};
    size_t count=0;
    for (;;) {
        const char *name=NULL,*at=NULL;
        for (size_t i=0;i<sizeof names/sizeof *names;++i) {
            const char *p=choice_phrase(question,names[i]);
            if (p && (!at || p<at)) {
                at=p;
                name=names[i];
            }
        }
        if (!name) return count>=2u;
        ScienceSpan row={at+strlen(name),question.end};
        Scalar level;
        if (!choice_scalar(&row,&level)) {
            question.begin=row.begin;
            continue;
        }
        const char *line_end=row.begin;
        while (line_end<row.end && *line_end!='\r' && *line_end!='\n' && *line_end!=';' &&
               (*line_end!='.' || (line_end+1<row.end && choice_digit(line_end[1])))) ++line_end;
        ScienceSpan clause={row.begin,line_end};
        const char *predicate=choice_phrase(clause,"were");
        const char *reading=predicate ? predicate+strlen("were") : NULL;
        if (!reading) {
            predicate=choice_phrase(clause,"測定値");
            if (predicate) reading=predicate+strlen("測定値");
        }
        if (!reading) {
            question.begin=line_end;
            continue;
        }
        ScienceSpan values={reading,line_end};
        (void)(choice_token(&values,"は") || choice_token(&values,":") || choice_token(&values,"："));
        if (count==TREND_LEVEL_LIMIT ||
            !trend_row(&values,data,&level,count)) return false;
        if (choice_trim(values).begin!=values.end) return false;
        ++count;
        question.begin=line_end;
    }
}

static const char *choice_measurement_trend(ScienceSpan question,MdWriter *data,ChoiceMeasure *measure,
                                           ChoiceNumber *numbers)
{
    (void)numbers;
    TrendDirection direction;
    if (!trend_read_direction(question,&direction) ||
        (!trend_claim(question) && !choice_phrase(question,"consistency") &&
         !choice_phrase(question,"方向整合") && !choice_phrase(question,"整合性"))) return NULL;
    MdWriter draft=*data;
    md_write(&draft,"{\"モデル\":\"測定系列の方向整合\",\"期待方向\":");
    md_quote_n(&draft,trend_names[direction],strlen(trend_names[direction]));
    md_write(&draft,",\"水準\":[");
    MdWriter rows=draft;
    if (!trend_table(question,&rows)) {
        rows=draft;
        if (!trend_named_levels(question,&rows)) return NULL;
    }
    md_write(&rows,"]}");
    if (!rows.ok) return NULL;
    *data=rows;
    *measure=COMPARE_TREND;
    return "方向整合";
}

#endif
