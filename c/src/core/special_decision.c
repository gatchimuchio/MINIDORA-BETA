#include "special_decision.h"
#include "condition.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum { TASKS = 10, STAFF_LIMIT = 8, SEARCH_LIMIT = 40000, OPTIONS = 8,
       FACTS = 12, REQUIREMENTS = 6, PRIORITIES = 4, SCALAR_CAP = 1240 };

static bool kind(const MdJson *j, int n, MdJsonKind k)
{
    return j && n >= 0 && (size_t)n < j->count && j->nodes[n].kind == k;
}

static size_t members(const MdJson *j, int n)
{
    size_t count = 0;
    for (int i = j->nodes[n].child; i >= 0; i = j->nodes[i].next) ++count;
    return count;
}

static bool shape(const MdJson *j, int n, MdJsonKind k, size_t count)
{
    return kind(j,n,k) && members(j,n) == count;
}

static const char *label(const MdJson *j, int n)
{
    if (!kind(j,n,MD_JSON_STRING) || !j->nodes[n].text_len || j->nodes[n].text_len > 96u) return NULL;
    const MdJsonNode *node = &j->nodes[n];
    for (size_t i = 0; i < node->text_len; ++i) {
        unsigned char c = (unsigned char)node->text[i];
        if (c < 32u || c == 127u) return NULL;
    }
    return node->text;
}

static bool unsigned_value(const MdJson *j, int n, unsigned limit, unsigned *out)
{
    if (kind(j,n,MD_JSON_NUMBER)) {
        const MdJsonNode *node = &j->nodes[n];
        uint64_t value = 0;
        if (!node->text_len) return false;
        for (size_t i = 0; i < node->text_len; ++i) {
            unsigned char c = (unsigned char)node->text[i];
            if (c < '0' || c > '9') return false;
            unsigned digit = (unsigned)(c-'0');
            if (value > limit/10u || (value == limit/10u && digit > limit%10u)) return false;
            value = value*10u+digit;
        }
        *out = (unsigned)value;
        return true;
    }
    int64_t value;
    if (!md_integer_term(j,n,&value) || value < 0 || value > (int64_t)limit) return false;
    *out = (unsigned)value;
    return true;
}

static bool unsigned_member(const MdJson *j, int n, unsigned limit, unsigned *out)
{
    return unsigned_value(j,n,limit,out) && *out!=0;
}

static bool flag(const MdJson *j, int n, bool *out)
{
    if (!kind(j,n,MD_JSON_TRUE) && !kind(j,n,MD_JSON_FALSE)) return false;
    *out = kind(j,n,MD_JSON_TRUE);
    return true;
}

static void quoted(MdWriter *w, const char *text)
{
    md_quote_n(w,text,strlen(text));
}

static void natural(MdWriter *w, unsigned value)
{
    char text[16];
    (void)snprintf(text,sizeof text,"%u",value);
    md_write(w,text);
}

static unsigned bit(size_t index)
{
    return 1u << (unsigned)index;
}

typedef struct {
    const char *id;
    unsigned duration, people, predecessors;
} Task;

typedef struct {
    const char *purpose;
    Task tasks[TASKS];
    size_t count, order[TASKS];
    unsigned people, due, changes;
    bool due_known, parallel, global_change, personnel_change, deadline_change, parallel_change;
} Plan;

typedef struct { unsigned start, end; } Slot;

typedef struct {
    Slot slots[TASKS];
    unsigned finish, bound, inspected;
    bool truncated;
} Schedule;

static size_t task_index(const Plan *plan, const char *id)
{
    for (size_t i = 0; id && i < plan->count; ++i)
        if (!strcmp(id,plan->tasks[i].id)) return i;
    return plan->count;
}

static bool prior_tasks(const MdJson *j, int node, const Plan *plan, unsigned *out)
{
    if (!kind(j,node,MD_JSON_ARRAY)) return false;
    *out = 0;
    for (int i = j->nodes[node].child; i >= 0; i = j->nodes[i].next) {
        size_t task = task_index(plan,label(j,i));
        if (task == plan->count || (*out & bit(task))) return false;
        *out |= bit(task);
    }
    return true;
}

static bool read_plan(const MdJson *j, int root, Plan *plan)
{
    int list = md_json_get(j,root,"工程"), due = md_json_get(j,root,"期限分");
    int people = md_json_get(j,root,"人数"), parallel = md_json_get(j,root,"並行可"), purpose = md_json_get(j,root,"目的");
    size_t fields = 1u+(due >= 0 ? 1u : 0u)+(people >= 0 ? 1u : 0u)+
                    (parallel >= 0 ? 1u : 0u)+(purpose >= 0 ? 1u : 0u);
    if (!shape(j,root,MD_JSON_OBJECT,fields) || !kind(j,list,MD_JSON_ARRAY) ||
        (due >= 0 && !unsigned_member(j,due,65535u,&plan->due)) ||
        (people >= 0 && !unsigned_member(j,people,STAFF_LIMIT,&plan->people))) return false;
    plan->due_known=due >= 0;
    plan->parallel = true;
    if (parallel >= 0 && !flag(j,parallel,&plan->parallel)) return false;
    if (purpose >= 0 && !(plan->purpose = label(j,purpose))) return false;
    int predecessors[TASKS];
    for (int i = j->nodes[list].child; i >= 0; i = j->nodes[i].next) {
        const char *id = label(j,md_json_get(j,i,"識別"));
        int duration = md_json_get(j,i,"所要分"), crew = md_json_get(j,i,"人数");
        int prior = md_json_get(j,i,"先行");
        size_t size = 2u+(crew >= 0 ? 1u : 0u)+(prior >= 0 ? 1u : 0u);
        if (!id || plan->count == TASKS || task_index(plan,id) != plan->count || !shape(j,i,MD_JSON_OBJECT,size)) return false;
        Task task = {.id=id,.people=1};
        if (!unsigned_member(j,duration,65535u,&task.duration) ||
            (crew >= 0 && !unsigned_member(j,crew,STAFF_LIMIT,&task.people))) return false;
        predecessors[plan->count] = prior;
        plan->tasks[plan->count++] = task;
    }
    for (size_t i = 0; i < plan->count; ++i)
        if (predecessors[i] >= 0 && !prior_tasks(j,predecessors[i],plan,&plan->tasks[i].predecessors)) return false;
    return plan->count != 0;
}

static bool change_plan(const MdJson *j, int root, Plan *plan)
{
    int people = md_json_get(j,root,"人数"), due = md_json_get(j,root,"期限分");
    int parallel = md_json_get(j,root,"並行可"), tasks = md_json_get(j,root,"工程変更");
    size_t fields = (people >= 0 ? 1u : 0u)+(due >= 0 ? 1u : 0u)+(parallel >= 0 ? 1u : 0u)+(tasks >= 0 ? 1u : 0u);
    if (!fields || !shape(j,root,MD_JSON_OBJECT,fields) ||
        (people >= 0 && !unsigned_member(j,people,STAFF_LIMIT,&plan->people)) ||
        (due >= 0 && !unsigned_member(j,due,65535u,&plan->due)) ||
        (parallel >= 0 && !flag(j,parallel,&plan->parallel))) return false;
    if (due >= 0) plan->due_known=true;
    plan->personnel_change=people>=0;
    plan->deadline_change=due>=0;
    plan->parallel_change=parallel>=0;
    plan->global_change = people >= 0 || due >= 0 || parallel >= 0;
    if (tasks < 0) return true;
    if (!kind(j,tasks,MD_JSON_ARRAY) || !members(j,tasks)) return false;
    for (int i = j->nodes[tasks].child; i >= 0; i = j->nodes[i].next) {
        size_t index = task_index(plan,label(j,md_json_get(j,i,"識別")));
        int duration = md_json_get(j,i,"所要分"), crew = md_json_get(j,i,"人数"), prior = md_json_get(j,i,"先行");
        size_t size = 1u+(duration >= 0 ? 1u : 0u)+(crew >= 0 ? 1u : 0u)+(prior >= 0 ? 1u : 0u);
        if (index == plan->count || (plan->changes & bit(index)) || size == 1u || !shape(j,i,MD_JSON_OBJECT,size)) return false;
        Task *task = &plan->tasks[index];
        if ((duration >= 0 && !unsigned_member(j,duration,65535u,&task->duration)) ||
            (crew >= 0 && !unsigned_member(j,crew,STAFF_LIMIT,&task->people)) ||
            (prior >= 0 && !prior_tasks(j,prior,plan,&task->predecessors))) return false;
        plan->changes |= bit(index);
    }
    return true;
}

static bool order_plan(Plan *plan)
{
    unsigned done = 0;
    for (size_t steps = 0; steps < plan->count; ++steps) {
        size_t i = 0;
        while (i < plan->count && ((done & bit(i)) || (plan->tasks[i].predecessors & ~done))) ++i;
        if (i == plan->count) return false;
        plan->order[steps] = i;
        done |= bit(i);
    }
    return true;
}

static unsigned maximum(unsigned a, unsigned b)
{
    return a > b ? a : b;
}

static unsigned end_bound(const Plan *plan, const Slot *slots, unsigned present)
{
    unsigned ends[TASKS] = {0};
    unsigned total = 0;
    for (size_t step = 0; step < plan->count; ++step) {
        size_t i = plan->order[step];
        unsigned start = 0;
        if (present & bit(i)) ends[i] = slots[i].end;
        else {
            for (size_t j = 0; j < plan->count; ++j)
                if (plan->tasks[i].predecessors & bit(j)) start = maximum(start,ends[j]);
            ends[i] = start+plan->tasks[i].duration;
        }
        total = maximum(total,ends[i]);
    }
    return total;
}

static unsigned load_at(const Plan *plan, const Slot *slots, unsigned present, unsigned time)
{
    unsigned occupied = 0;
    for (size_t i = 0; i < plan->count; ++i)
        if ((present & bit(i)) && slots[i].start <= time && time < slots[i].end)
            occupied += plan->parallel ? plan->tasks[i].people : 1u;
    return occupied;
}

static bool schedule_valid(const Plan *plan,const Slot *slots,unsigned present)
{
    unsigned capacity=plan->parallel ? plan->people : 1u;
    for (size_t i=0;i<plan->count;++i) {
        if (!(present&bit(i))) continue;
        if (slots[i].end<=slots[i].start || slots[i].end-slots[i].start!=plan->tasks[i].duration ||
            (plan->tasks[i].predecessors&present)!=plan->tasks[i].predecessors) return false;
        for (size_t p=0;p<plan->count;++p)
            if ((plan->tasks[i].predecessors&bit(p)) && slots[p].end>slots[i].start) return false;
        if (plan->tasks[i].people>plan->people) return false;
    }
    for (size_t i=0;i<plan->count;++i)
        if ((present&bit(i)) && load_at(plan,slots,present,slots[i].start)>capacity) return false;
    return true;
}

static bool previous_schedule(const MdJson *j,const Plan *plan,Schedule *schedule,unsigned *present)
{
    int body=md_json_get(j,0,"本体"), blocks=md_json_get(j,body,"成果ブロック");
    if (!kind(j,blocks,MD_JSON_ARRAY) || members(j,blocks)!=1u) return false;
    int block=j->nodes[blocks].child, data=md_json_get(j,block,"値");
    int result=md_json_get(j,data,"結果");
    *present=0;
    *schedule=(Schedule){0};
    if (result<0 || !kind(j,result,MD_JSON_OBJECT)) return false;
    int entries=md_json_get(j,result,"工程時刻");
    if (entries<0) return true;
    if (!kind(j,entries,MD_JSON_ARRAY) || members(j,entries)!=plan->count) return false;
    for (int i=j->nodes[entries].child;i>=0;i=j->nodes[i].next) {
        size_t index=task_index(plan,label(j,md_json_get(j,i,"識別")));
        unsigned start,end;
        if (index==plan->count || (*present&bit(index)) || !shape(j,i,MD_JSON_OBJECT,3u) ||
            !unsigned_value(j,md_json_get(j,i,"開始分"),UINT32_MAX,&start) ||
            !unsigned_value(j,md_json_get(j,i,"終了分"),UINT32_MAX,&end) || end<=start ||
            end-start!=plan->tasks[index].duration) return false;
        schedule->slots[index]=(Slot){start,end};
        *present|=bit(index);
        schedule->finish=maximum(schedule->finish,end);
    }
    if (*present!=bit(plan->count)-1u) return false;
    for (size_t i=0;i<plan->count;++i)
        for (size_t p=0;p<plan->count;++p)
            if ((plan->tasks[i].predecessors&bit(p)) && schedule->slots[p].end>schedule->slots[i].start)
                return false;
    unsigned finish,bound;
    int optimal=md_json_get(j,result,"最短確認済み");
    if (!unsigned_value(j,md_json_get(j,result,"全所要分"),UINT32_MAX,&finish) ||
        !finish || finish!=schedule->finish ||
        !unsigned_value(j,md_json_get(j,result,"下限分"),UINT32_MAX,&bound) || !bound || bound>finish ||
        (!kind(j,optimal,MD_JSON_TRUE) && !kind(j,optimal,MD_JSON_FALSE)) ||
        (kind(j,optimal,MD_JSON_TRUE) && bound!=finish)) return false;
    schedule->bound=bound;
    schedule->truncated=kind(j,optimal,MD_JSON_FALSE);
    return true;
}

static bool place(const Plan *plan, const Slot *slots, unsigned present, size_t task, Slot *out)
{
    unsigned release = 0;
    for (size_t i = 0; i < plan->count; ++i)
        if (plan->tasks[task].predecessors & bit(i)) release = maximum(release,slots[i].end);
    unsigned best = UINT32_MAX;
    unsigned cost = plan->parallel ? plan->tasks[task].people : 1u;
    unsigned cap = plan->parallel ? plan->people : 1u;
    for (size_t i = 0; i <= plan->count; ++i) {
        if (i != plan->count && !(present & bit(i))) continue;
        unsigned start = i == plan->count ? release : slots[i].end;
        if (start < release || start >= best || load_at(plan,slots,present,start)+cost > cap) continue;
        unsigned end = start+plan->tasks[task].duration;
        bool fits = true;
        for (size_t p = 0; p < plan->count && fits; ++p)
            if ((present & bit(p)) && start < slots[p].start && slots[p].start < end &&
                load_at(plan,slots,present,slots[p].start)+cost > cap) fits = false;
        if (fits) best = start;
    }
    if (best == UINT32_MAX) return false;
    *out = (Slot){best,best+plan->tasks[task].duration};
    return true;
}

/* Non-preemptive serial schedule generation explores active schedules. Its
   capacity and depth are bounded. Truncation never proves optimality. */
static void search_slots(const Plan *plan, Schedule *best, Slot *slots, unsigned present)
{
    if (best->finish == best->bound || best->truncated) return;
    if (best->inspected == SEARCH_LIMIT) { best->truncated = true; return; }
    ++best->inspected;
    unsigned estimated = end_bound(plan,slots,present);
    if (estimated >= best->finish) return;
    if (present == bit(plan->count)-1u) {
        best->finish = estimated;
        memcpy(best->slots,slots,plan->count*sizeof *slots);
        return;
    }
    for (size_t i = 0; i < plan->count; ++i) {
        unsigned this_task = bit(i);
        if ((present & this_task) || (plan->tasks[i].predecessors & ~present)) continue;
        if (place(plan,slots,present,i,&slots[i]) && slots[i].end < best->finish)
            search_slots(plan,best,slots,present|this_task);
    }
}

static unsigned lower_bound(const Plan *plan, unsigned people)
{
    unsigned work = 0, serial = 0;
    for (size_t i = 0; i < plan->count; ++i) {
        serial += plan->tasks[i].duration;
        work += plan->tasks[i].duration*plan->tasks[i].people;
    }
    return plan->parallel ? maximum(end_bound(plan,NULL,0),(work+people-1u)/people) : serial;
}

/* Fixed slots stay attached to their tasks; the search moves only the rest. */
static bool schedule_plan(const Plan *plan, Schedule *result,const Schedule *prior,unsigned fixed)
{
    unsigned all=bit(plan->count)-1u;
    if (fixed&~all) return false;
    *result=(Schedule){0};
    if (fixed) {
        if (!prior) return false;
        for (size_t i=0;i<plan->count;++i)
            if (fixed&bit(i)) {
                result->slots[i]=prior->slots[i];
                result->finish=maximum(result->finish,result->slots[i].end);
            }
        if (!schedule_valid(plan,result->slots,fixed)) return false;
        if (fixed==all) {
            result->bound=prior->bound;
            result->truncated=prior->truncated;
            return true;
        }
    }
    unsigned present=fixed;
    for (size_t step = 0; step < plan->count; ++step) {
        size_t i = plan->order[step];
        if (present&bit(i)) continue;
        if (!place(plan,result->slots,present,i,&result->slots[i])) return false;
        present |= bit(i);
        result->finish = maximum(result->finish,result->slots[i].end);
    }
    result->bound = lower_bound(plan,plan->people);
    Slot slots[TASKS] = {0};
    for (size_t i=0;i<plan->count;++i)
        if (fixed&bit(i)) slots[i]=prior->slots[i];
    search_slots(plan,result,slots,fixed);
    unsigned observed_finish = 0;
    for (size_t i = 0; i < plan->count; ++i) {
        const Slot slot = result->slots[i];
        if (slot.end-slot.start != plan->tasks[i].duration ||
            load_at(plan,result->slots,present,slot.start) > (plan->parallel ? plan->people : 1u)) return false;
        for (size_t p = 0; p < plan->count; ++p)
            if ((plan->tasks[i].predecessors & bit(p)) && result->slots[p].end > slot.start) return false;
        observed_finish = maximum(observed_finish,slot.end);
    }
    return result->bound <= result->finish && observed_finish == result->finish;
}

static void write_task_names(MdWriter *w, const Plan *plan, unsigned included)
{
    md_write(w,"[");
    bool comma = false;
    for (size_t i = 0; i < plan->count && w->ok; ++i) {
        if (!(included & bit(i))) continue;
        if (comma) md_write(w,",");
        quoted(w,plan->tasks[i].id);
        comma = true;
    }
    md_write(w,"]");
}

static void write_plan_definition(MdWriter *w, const Plan *plan)
{
    md_write(w,"[{\"定義\":{\"工程\":[");
    for (size_t i = 0; i < plan->count && w->ok; ++i) {
        const Task *task = &plan->tasks[i];
        md_write(w,i ? ",{\"識別\":" : "{\"識別\":");
        quoted(w,task->id);
        md_write(w,",\"所要分\":");
        natural(w,task->duration);
        md_write(w,",\"人数\":");
        natural(w,task->people);
        md_write(w,",\"先行\":");
        write_task_names(w,plan,task->predecessors);
        md_write(w,"}");
    }
    md_write(w,"]");
    if (plan->due_known) {
        md_write(w,",\"期限分\":");
        natural(w,plan->due);
    }
    md_write(w,plan->parallel ? ",\"並行可\":true" : ",\"並行可\":false");
    if (plan->people) {
        md_write(w,",\"人数\":");
        natural(w,plan->people);
    }
    if (plan->purpose) {
        md_write(w,",\"目的\":");
        quoted(w,plan->purpose);
    }
    md_write(w,"}");
}

static void write_schedule(MdWriter *w, const Plan *plan, const Schedule *schedule)
{
    md_write(w,",\"全所要分\":");
    natural(w,schedule->finish);
    bool optimal = !schedule->truncated || schedule->finish == schedule->bound;
    md_write(w,optimal ? ",\"最短確認済み\":true" : ",\"最短確認済み\":false");
    md_write(w,",\"下限分\":");
    natural(w,optimal ? schedule->finish : schedule->bound);
    md_write(w,",\"工程時刻\":[");
    for (size_t i = 0; i < plan->count && w->ok; ++i) {
        md_write(w,i ? ",{\"識別\":" : "{\"識別\":");
        quoted(w,plan->tasks[i].id);
        md_write(w,",\"開始分\":");
        natural(w,schedule->slots[i].start);
        md_write(w,",\"終了分\":");
        natural(w,schedule->slots[i].end);
        md_write(w,"}");
    }
    md_write(w,"]");
}

static unsigned task_affected(const Plan *plan,const Plan *prior)
{
    unsigned mask = plan->changes, visited;
    do {
        visited = mask;
        for (size_t i = 0; i < plan->count; ++i)
            if ((plan->tasks[i].predecessors|prior->tasks[i].predecessors) & mask) mask |= bit(i);
    } while (mask != visited);
    return mask;
}

static unsigned affected_tasks(const Plan *plan,const Plan *prior)
{
    return plan->global_change ? bit(plan->count)-1u : task_affected(plan,prior);
}

static const char *evaluate_plan(const MdJson *base, int object, const MdJson *changes, int update,
                                 MdWriter *value, MdWriter *evidence)
{
    Plan plan = {0};
    if (!read_plan(base,object,&plan)) return "WORK_PLAN_INPUT_INVALID";
    if (!order_plan(&plan)) return "WORK_PLAN_DEPENDENCIES";
    Plan original = plan;
    if (changes && (!change_plan(changes,update,&plan) || !order_plan(&plan)))
        return "WORK_PLAN_REVISION_INVALID";
    Schedule previous={0};
    unsigned previous_present=0, fixed=0;
    if (changes) {
        if (!previous_schedule(base,&original,&previous,&previous_present))
            return "WORK_PLAN_PREVIOUS_SCHEDULE_INVALID";
        if (previous_present && !plan.personnel_change && !plan.parallel_change) {
            unsigned all=bit(plan.count)-1u;
            if (plan.changes) fixed=all&~task_affected(&plan,&original);
            else if (plan.deadline_change) fixed=all;
        }
    }
    unsigned required = 0, serial = 0;
    for (size_t i = 0; i < plan.count; ++i) {
        required = maximum(required,plan.tasks[i].people);
        serial += plan.tasks[i].duration;
    }
    unsigned optimistic = lower_bound(&plan,STAFF_LIMIT);
    const char *state;
    Schedule schedule = {0};
    bool conditional = !plan.people && (!plan.parallel || end_bound(&plan,NULL,0) == serial);
    bool short_staffed = plan.people && plan.people < required;
    if (!plan.due_known) {
        if (short_staffed) state="人数不足";
        else {
            Plan available=plan;
            if (!available.people) available.people=required;
            if (!schedule_plan(&available,&schedule,fixed?&previous:NULL,fixed))
                return "WORK_PLAN_SCHEDULE_INVALID";
            state=plan.people ? "期限未指定" : "期限未指定・人数条件付き";
        }
    } else if (!plan.people && !conditional) state = optimistic > plan.due ? "期限不能" : "人数確認";
    else if (short_staffed) state = "人数不足";
    else {
        Plan available = plan;
        if (conditional) available.people = required;
        if (!schedule_plan(&available,&schedule,fixed?&previous:NULL,fixed))
            return "WORK_PLAN_SCHEDULE_INVALID";
        if (conditional) state = schedule.finish <= plan.due ? "人数条件付き" : "期限不能";
        else if (schedule.finish <= plan.due) state = "期限内";
        else state = !schedule.truncated || schedule.bound > plan.due ? "期限不能" : "期限未確定";
    }
    md_write(value,"{\"計画状態\":");
    quoted(value,state);
    if (plan.due_known) {
        md_write(value,",\"期限分\":");
        natural(value,plan.due);
    }
    md_write(value,",\"工程に必要な最低人数\":");
    natural(value,required);
    md_write(value,",\"最良条件での下限分\":");
    natural(value,optimistic);
    if (plan.due_known && !plan.people && optimistic <= plan.due)
        md_write(value,",\"確認項目\":\"人数\"");
    if (plan.people) {
        md_write(value,",\"人数\":");
        natural(value,plan.people);
    }
    if (schedule.finish) write_schedule(value,&plan,&schedule);
    if (short_staffed) {
        Plan alternative = plan;
        Schedule trial = {0};
        alternative.people = required;
        if (!schedule_plan(&alternative,&trial,NULL,0)) return "WORK_PLAN_SCHEDULE_INVALID";
        md_write(value,",\"代案\":{\"人数\":");
        natural(value,required);
        write_schedule(value,&alternative,&trial);
        md_write(value,"}");
    }
    md_write(value,"}");
    write_plan_definition(evidence,&plan);
    md_write(evidence,",\"探索状態数\":");
    natural(evidence,schedule.inspected);
    if (changes) {
        md_write(evidence,",\"変更工程\":");
        write_task_names(evidence,&plan,plan.changes);
        md_write(evidence,",\"依存と人員変更の影響工程\":");
        write_task_names(evidence,&plan,affected_tasks(&plan,&original));
        md_write(evidence,",\"割当て固定工程\":");
        write_task_names(evidence,&plan,fixed);
        md_write(evidence,",\"差替え\":");
        md_write_json(evidence,changes,update);
    }
    md_write(evidence,"}]");
    return NULL;
}

typedef struct { const MdJson *json; int node; } Source;

typedef enum { ABSENT, NUMERIC, FLAG_VALUE } AtomKind;

typedef struct { AtomKind kind; const char *unit; char literal[SCALAR_CAP]; bool present; } Atom;

typedef enum { MET, UNMET, MISSING, CONFLICT, INCOMPATIBLE } Finding;

typedef struct { const char *name; Source value; } Fact;

typedef struct { const char *id; Fact facts[FACTS]; size_t count; } Candidate;

typedef struct { const char *name, *op; Source value; } Requirement;

typedef struct { const char *name; bool maximum; } Preference;

typedef struct {
    Candidate candidates[OPTIONS];
    Requirement requirements[REQUIREMENTS];
    Preference preferences[PRIORITIES];
    size_t count, rules, priorities;
} OptionModel;

static const char *const statuses[] = {"成立","不成立","未確認","競合","型または単位不適合"};

static bool digit_string(const char *s, bool allow_negative, bool decimal)
{
    if (!s) return false;
    if (allow_negative && *s == '-') ++s;
    const size_t whole = strspn(s,"0123456789");
    if (!whole) return false;
    if (!decimal) return !s[whole];
    if (s[whole] != '.' || !s[whole+1u]) return false;
    return strspn(s+whole+1u,"0123456789") == strlen(s+whole+1u);
}

static const char *number_text(const MdJson *j, int n)
{
    return kind(j,n,MD_JSON_STRING) && j->nodes[n].text_len &&
           !memchr(j->nodes[n].text,'\0',j->nodes[n].text_len) ? j->nodes[n].text : NULL;
}

static bool number_literal(const MdJson *j, int n, char dest[SCALAR_CAP])
{
    char plus[1536];
    if (kind(j,n,MD_JSON_NUMBER)) {
        const MdJsonNode *number = &j->nodes[n];
        if (!md_math_canonicalize_text(number->text,number->text_len,plus,sizeof plus)) return false;
    } else {
        const char *type = label(j,md_json_get(j,n,"種別"));
        if (!type) return false;
        bool fraction = !strcmp(type,"有理数"), decimal = !strcmp(type,"有限十進");
        if ((!fraction && !decimal && strcmp(type,"整数")) || !shape(j,n,MD_JSON_OBJECT,fraction ? 3u : 2u))
            return false;
        const char *num = number_text(j,md_json_get(j,n,fraction ? "分子" : "値"));
        if (!digit_string(num,true,decimal)) return false;
        if (fraction) {
            const char *denominator = number_text(j,md_json_get(j,n,"分母"));
            if (!digit_string(denominator,false,false)) return false;
            char literal[SCALAR_CAP];
            int len = snprintf(literal,sizeof literal,"%s/%s",num,denominator);
            if (len <= 0 || (size_t)len >= sizeof literal ||
                !md_math_canonicalize_text(literal,(size_t)len,plus,sizeof plus)) return false;
        } else if (!md_math_canonicalize_text(num,strlen(num),plus,sizeof plus)) return false;
    }
    MdJson parsed;
    if (!md_json_parse(&parsed,plus,strlen(plus))) return false;
    int number = md_json_get(&parsed,0,"値");
    const char *num = number >= 0 ? parsed.nodes[number].text : parsed.nodes[md_json_get(&parsed,0,"分子")].text;
    const char *denom = number >= 0 ? NULL : parsed.nodes[md_json_get(&parsed,0,"分母")].text;
    int len = denom ? snprintf(dest,SCALAR_CAP,"%s/%s",num,denom) : snprintf(dest,SCALAR_CAP,"%s",num);
    return len > 0 && (size_t)len < SCALAR_CAP;
}

static bool decode_atom(Source source, Atom *atom)
{
    const MdJson *j = source.json;
    int n = source.node;
    *atom = (Atom){0};
    if (n < 0 || kind(j,n,MD_JSON_NULL)) return true;
    if (flag(j,n,&atom->present)) {
        atom->kind = FLAG_VALUE;
        return true;
    }
    int quantity = md_json_get(j,n,"単位ID");
    if (quantity >= 0) {
        const char *type = label(j,md_json_get(j,n,"種別"));
        atom->unit = label(j,quantity);
        if (!type || strcmp(type,"数量") || !atom->unit || !md_identifier(atom->unit,strlen(atom->unit)) ||
            strncmp(atom->unit,"unit.",5u) || !atom->unit[5] || !shape(j,n,MD_JSON_OBJECT,3u)) return false;
        n = md_json_get(j,n,"値");
    }
    atom->kind = NUMERIC;
    return number_literal(j,n,atom->literal);
}

static bool valid_observation(Source source)
{
    if (!kind(source.json,source.node,MD_JSON_ARRAY)) {
        Atom atom;
        return decode_atom(source,&atom);
    }
    size_t count = members(source.json,source.node);
    if (!count || count > FACTS) return false;
    for (int n = source.json->nodes[source.node].child; n >= 0; n = source.json->nodes[n].next) {
        Atom atom;
        if (!decode_atom((Source){source.json,n},&atom)) return false;
    }
    return true;
}

static size_t option_index(const OptionModel *model, const char *id)
{
    for (size_t i = 0; id && i < model->count; ++i)
        if (!strcmp(id,model->candidates[i].id)) return i;
    return model->count;
}

static size_t fact_index(const Candidate *candidate, const char *name)
{
    for (size_t i = 0; name && i < candidate->count; ++i)
        if (!strcmp(name,candidate->facts[i].name)) return i;
    return candidate->count;
}

static bool read_requirement(const MdJson *j, int node, Requirement *rule)
{
    if (!shape(j,node,MD_JSON_OBJECT,3u)) return false;
    rule->name = label(j,md_json_get(j,node,"属性"));
    rule->op = label(j,md_json_get(j,node,"比較"));
    rule->value = (Source){j,md_json_get(j,node,"値")};
    Atom required;
    if (!rule->name || !rule->op || !decode_atom(rule->value,&required) || required.kind == ABSENT) return false;
    static const char *const ops[] = {"==","!=","<","<=",">",">="};
    for (size_t i = 0; i < sizeof ops/sizeof *ops; ++i)
        if (!strcmp(ops[i],rule->op)) return required.kind != FLAG_VALUE || i < 2u;
    return false;
}

static bool read_preferences(const MdJson *j, int list, OptionModel *model)
{
    if (!kind(j,list,MD_JSON_ARRAY) || members(j,list) > PRIORITIES) return false;
    model->priorities = 0;
    for (int n = j->nodes[list].child; n >= 0; n = j->nodes[n].next) {
        const char *name = label(j,md_json_get(j,n,"属性")), *direction = label(j,md_json_get(j,n,"方向"));
        if (!shape(j,n,MD_JSON_OBJECT,2u) || !name || !direction || (strcmp(direction,"最小") && strcmp(direction,"最大")))
            return false;
        for (size_t p = 0; p < model->priorities; ++p)
            if (!strcmp(name,model->preferences[p].name)) return false;
        model->preferences[model->priorities++] = (Preference){name,!strcmp(direction,"最大")};
    }
    return true;
}

static bool read_options(const MdJson *j, int root, OptionModel *model)
{
    int candidates = md_json_get(j,root,"候補"), required = md_json_get(j,root,"必須");
    int priority = md_json_get(j,root,"優先");
    if (!shape(j,root,MD_JSON_OBJECT,3u) || !kind(j,candidates,MD_JSON_ARRAY) || members(j,candidates) > OPTIONS ||
        !kind(j,required,MD_JSON_ARRAY) || members(j,required) > REQUIREMENTS || !read_preferences(j,priority,model))
        return false;
    for (int n = j->nodes[required].child; n >= 0; n = j->nodes[n].next)
        if (!read_requirement(j,n,&model->requirements[model->rules++])) return false;
    for (int n = j->nodes[candidates].child; n >= 0; n = j->nodes[n].next) {
        const char *id = label(j,md_json_get(j,n,"識別"));
        int fields = md_json_get(j,n,"属性");
        if (!id || option_index(model,id) != model->count || !shape(j,n,MD_JSON_OBJECT,2u) ||
            !kind(j,fields,MD_JSON_OBJECT) || members(j,fields) > FACTS) return false;
        Candidate *candidate = &model->candidates[model->count++];
        candidate->id = id;
        for (int f = j->nodes[fields].child; f >= 0; f = j->nodes[f].next) {
            Source source = {j,f};
            const MdJsonNode *node = &j->nodes[f];
            if (!node->key_len || node->key_len > 96u || memchr(node->key,'\0',node->key_len) || !valid_observation(source))
                return false;
            candidate->facts[candidate->count++] = (Fact){node->key,source};
        }
    }
    return model->count != 0;
}

static bool update_facts(const MdJson *j, int list, OptionModel *model)
{
    if (!kind(j,list,MD_JSON_ARRAY) || !members(j,list) || members(j,list) > OPTIONS*FACTS) return false;
    unsigned changed[OPTIONS] = {0};
    for (int n = j->nodes[list].child; n >= 0; n = j->nodes[n].next) {
        size_t index = option_index(model,label(j,md_json_get(j,n,"識別")));
        const char *name = label(j,md_json_get(j,n,"属性"));
        Source data = {j,md_json_get(j,n,"値")};
        if (index == model->count || !name || data.node < 0 || !shape(j,n,MD_JSON_OBJECT,3u) || !valid_observation(data))
            return false;
        Candidate *candidate = &model->candidates[index];
        size_t which = fact_index(candidate,name);
        if (which == FACTS || (changed[index] & bit(which))) return false;
        changed[index] |= bit(which);
        candidate->facts[which] = (Fact){name,data};
        if (which == candidate->count) ++candidate->count;
    }
    return true;
}

static bool update_requirements(const MdJson *j, int list, OptionModel *model)
{
    if (!kind(j,list,MD_JSON_ARRAY) || !members(j,list) || members(j,list) > REQUIREMENTS) return false;
    unsigned changed = 0;
    for (int n = j->nodes[list].child; n >= 0; n = j->nodes[n].next) {
        Requirement rule;
        if (!read_requirement(j,n,&rule)) return false;
        size_t same_name = model->rules, exact = model->rules, labels = 0, op_matches = 0;
        for (size_t i = 0; i < model->rules; ++i) {
            if (strcmp(rule.name,model->requirements[i].name)) continue;
            same_name = i;
            ++labels;
            if (!strcmp(rule.op,model->requirements[i].op)) {
                exact = i;
                ++op_matches;
            }
        }
        size_t index = labels == 1 ? same_name : op_matches == 1 ? exact : model->rules;
        if (index == model->rules || (changed & bit(index))) return false;
        model->requirements[index] = rule;
        changed |= bit(index);
    }
    return true;
}

static bool change_options(const MdJson *j, int root, OptionModel *model)
{
    int facts = md_json_get(j,root,"候補更新"), required = md_json_get(j,root,"必須更新");
    int priority = md_json_get(j,root,"優先");
    size_t size = (facts >= 0 ? 1u : 0u)+(required >= 0 ? 1u : 0u)+(priority >= 0 ? 1u : 0u);
    return size && shape(j,root,MD_JSON_OBJECT,size) && (facts < 0 || update_facts(j,facts,model)) &&
           (required < 0 || update_requirements(j,required,model)) && (priority < 0 || read_preferences(j,priority,model));
}

typedef struct {
    MdKnowledge *pack;
    MdWriter *ratios;
    struct { const char *from, *to; } known[16];
    size_t count;
    bool limited;
} Compare;

static void record_ratio(Compare *c, const char *from, const char *to, const char *evidence)
{
    for (size_t i = 0; i < c->count; ++i)
        if (!strcmp(c->known[i].from,from) && !strcmp(c->known[i].to,to)) return;
    if (c->count == sizeof c->known/sizeof *c->known) {
        c->limited = true;
        return;
    }
    if (c->count) md_write(c->ratios,",");
    c->known[c->count].from = from;
    c->known[c->count++].to = to;
    md_write(c->ratios,evidence);
}

static Finding converted_operand(Compare *c, const Atom *right, const char *to, char out[SCALAR_CAP])
{
    char scalar[1536];
    MdJson j;
    MdMathResult result;
    if (!md_math_canonicalize_text(right->literal,strlen(right->literal),scalar,sizeof scalar) ||
        !md_json_parse(&j,scalar,strlen(scalar)) ||
        md_math_convert(c->pack,&j,0,right->unit,to,&result) != MD_OK) return INCOMPATIBLE;
    if (!result.adopted) {
        if (result.reason && !strcmp(result.reason,"KNOWLEDGE_CONFLICT")) return CONFLICT;
        if (result.reason && !strcmp(result.reason,"CONVERSION_RESOURCE_LIMIT")) c->limited = true;
        return INCOMPATIBLE;
    }
    if (!md_json_parse(&j,result.value,strlen(result.value)) || !number_literal(&j,md_json_get(&j,0,"値"),out)) {
        c->limited = true;
        return INCOMPATIBLE;
    }
    record_ratio(c,right->unit,to,result.evidence);
    return MET;
}

static Finding order_atoms(Compare *c, const Atom *left, const Atom *right, int *order)
{
    if (left->kind != right->kind || left->kind == ABSENT) return INCOMPATIBLE;
    if (left->kind == FLAG_VALUE) {
        *order = (int)left->present-(int)right->present;
        return MET;
    }
    if ((left->unit != NULL) != (right->unit != NULL)) return INCOMPATIBLE;
    const char *aligned = right->literal;
    char converted[SCALAR_CAP];
    if (left->unit && strcmp(left->unit,right->unit)) {
        Finding f = converted_operand(c,right,left->unit,converted);
        if (f != MET) return f;
        aligned = converted;
    }
    if (!strcmp(left->literal,aligned)) { *order = 0; return MET; }
    MdMathResult result;
    MdJson j;
    if (md_math_calculate_text_pair(left->literal,strlen(left->literal),aligned,strlen(aligned),MD_MATH_SUBTRACT,&result) != MD_OK ||
        !result.adopted || !md_json_parse(&j,result.value,strlen(result.value))) {
        c->limited = true;
        return INCOMPATIBLE;
    }
    int amount = md_json_get(&j,0,"値");
    if (amount < 0) amount = md_json_get(&j,0,"分子");
    if (amount < 0) { c->limited = true; return INCOMPATIBLE; }
    *order = j.nodes[amount].text[0] == '-' ? -1 : 1;
    return MET;
}

static Finding observed(Compare *c, const Candidate *candidate, const char *name, Atom *out)
{
    size_t which = fact_index(candidate,name);
    if (which == candidate->count) return MISSING;
    Source source = candidate->facts[which].value;
    if (!kind(source.json,source.node,MD_JSON_ARRAY)) {
        if (!decode_atom(source,out)) { c->limited = true; return INCOMPATIBLE; }
        return out->kind == ABSENT ? MISSING : MET;
    }
    out->kind = ABSENT;
    for (int n = source.json->nodes[source.node].child; n >= 0; n = source.json->nodes[n].next) {
        Atom next;
        if (!decode_atom((Source){source.json,n},&next)) { c->limited = true; return INCOMPATIBLE; }
        if (next.kind == ABSENT) continue;
        if (out->kind == ABSENT) *out = next;
        else {
            int order;
            if (order_atoms(c,out,&next,&order) != MET || order) return CONFLICT;
        }
    }
    return out->kind == ABSENT ? MISSING : MET;
}

static Finding check_requirement(Compare *c, const Candidate *candidate, const Requirement *rule)
{
    Atom actual, expected;
    Finding status = observed(c,candidate,rule->name,&actual);
    if (status != MET) return status;
    if (!decode_atom(rule->value,&expected)) { c->limited = true; return INCOMPATIBLE; }
    int order = 0;
    status = order_atoms(c,&actual,&expected,&order);
    if (status != MET) return status;
    const char *op = rule->op;
    bool matched = op[0] == '=' ? !order : op[0] == '!' ? order != 0 :
                   op[0] == '<' ? order < 0 || (!order && op[1] == '=') :
                                  order > 0 || (!order && op[1] == '=');
    return matched ? MET : UNMET;
}

typedef struct {
    size_t left, right, criterion;
    Finding left_reason, right_reason;
    int order;
    bool unresolved;
} Pair;

static Pair preference_order(Compare *c, const OptionModel *model, size_t left, size_t right)
{
    Pair pair = {.left=left,.right=right};
    for (size_t i = 0; i < model->priorities; ++i) {
        pair.criterion = i+1u;
        const Preference *priority = &model->preferences[i];
        Atom a, b;
        pair.left_reason = observed(c,&model->candidates[left],priority->name,&a);
        pair.right_reason = observed(c,&model->candidates[right],priority->name,&b);
        if (pair.left_reason == MET && a.kind != NUMERIC) pair.left_reason = INCOMPATIBLE;
        if (pair.right_reason == MET && b.kind != NUMERIC) pair.right_reason = INCOMPATIBLE;
        if (pair.left_reason == MET && pair.right_reason == MET) {
            Finding status = order_atoms(c,&a,&b,&pair.order);
            if (status != MET) pair.left_reason = pair.right_reason = status;
        }
        pair.unresolved = pair.left_reason != MET || pair.right_reason != MET;
        if (pair.unresolved || pair.order) {
            if (priority->maximum) pair.order = -pair.order;
            return pair;
        }
    }
    return pair;
}

static void write_option_names(MdWriter *w, const OptionModel *model, unsigned included)
{
    md_write(w,"[");
    bool comma = false;
    for (size_t i = 0; i < model->count && w->ok; ++i) {
        if (!(included & bit(i))) continue;
        if (comma) md_write(w,",");
        quoted(w,model->candidates[i].id);
        comma = true;
    }
    md_write(w,"]");
}

static void write_option_definition(MdWriter *w, const OptionModel *model)
{
    md_write(w,"[{\"定義\":{\"候補\":[");
    for (size_t i = 0; i < model->count && w->ok; ++i) {
        const Candidate *candidate = &model->candidates[i];
        md_write(w,i ? ",{\"識別\":" : "{\"識別\":");
        quoted(w,candidate->id);
        md_write(w,",\"属性\":{");
        for (size_t f = 0; f < candidate->count && w->ok; ++f) {
            const Fact *fact = &candidate->facts[f];
            if (f) md_write(w,",");
            quoted(w,fact->name);
            md_write(w,":");
            md_write_json(w,fact->value.json,fact->value.node);
        }
        md_write(w,"}}");
    }
    md_write(w,"],\"必須\":[");
    for (size_t i = 0; i < model->rules && w->ok; ++i) {
        const Requirement *rule = &model->requirements[i];
        md_write(w,i ? ",{\"属性\":" : "{\"属性\":");
        quoted(w,rule->name);
        md_write(w,",\"比較\":");
        quoted(w,rule->op);
        md_write(w,",\"値\":");
        md_write_json(w,rule->value.json,rule->value.node);
        md_write(w,"}");
    }
    md_write(w,"],\"優先\":[");
    for (size_t i = 0; i < model->priorities && w->ok; ++i) {
        md_write(w,i ? ",{\"属性\":" : "{\"属性\":");
        quoted(w,model->preferences[i].name);
        md_write(w,model->preferences[i].maximum ? ",\"方向\":\"最大\"}" : ",\"方向\":\"最小\"}");
    }
    md_write(w,"]}");
}

static void write_assessment(MdWriter *w, const OptionModel *model, Finding results[OPTIONS][REQUIREMENTS])
{
    md_write(w,",\"必須判定\":[");
    for (size_t i = 0; i < model->count && w->ok; ++i) {
        md_write(w,i ? ",[" : "[");
        for (size_t p = 0; p < model->rules && w->ok; ++p) {
            if (p) md_write(w,",");
            quoted(w,statuses[results[i][p]]);
        }
        md_write(w,"]");
    }
    md_write(w,"]");
}

static void write_pair_order(MdWriter *w, const Pair *pairs, size_t count)
{
    md_write(w,",\"優先比較\":[");
    for (size_t i = 0; i < count && w->ok; ++i) {
        const Pair *pair = &pairs[i];
        md_write(w,i ? ",{" : "{");
        md_write(w,"\"候補番号\":[");
        natural(w,(unsigned)pair->left+1u);
        md_write(w,",");
        natural(w,(unsigned)pair->right+1u);
        md_write(w,"],\"確認した優先数\":");
        natural(w,(unsigned)pair->criterion);
        md_write(w,",\"結果\":");
        quoted(w,pair->unresolved ? "保留" : pair->order < 0 ? "左優勢" : pair->order > 0 ? "右優勢" : "同値");
        if (pair->unresolved) {
            md_write(w,",\"左右の根拠状態\":[");
            quoted(w,statuses[pair->left_reason]);
            md_write(w,",");
            quoted(w,statuses[pair->right_reason]);
            md_write(w,"]");
        }
        md_write(w,"}");
    }
    md_write(w,"]");
}

static const char *evaluate_options(MdKnowledge *pack, const MdJson *base, int object,
                                    const MdJson *changes, int update, MdWriter *value, MdWriter *evidence)
{
    OptionModel model = {0};
    if (!read_options(base,object,&model)) return "OPTION_DECISION_INPUT_INVALID";
    if (changes && !change_options(changes,update,&model)) return "OPTION_DECISION_REVISION_INVALID";
    char ratios[4096];
    MdWriter proof = {ratios,0,sizeof ratios,true};
    Compare compare = {.pack=pack,.ratios=&proof};
    md_write(&proof,"[");
    Finding assessments[OPTIONS][REQUIREMENTS];
    unsigned eligible = 0, possible = 0;
    for (size_t i = 0; i < model.count; ++i) {
        bool all = true, uncontradicted = true;
        for (size_t j = 0; j < model.rules; ++j) {
            Finding finding = check_requirement(&compare,&model.candidates[i],&model.requirements[j]);
            assessments[i][j] = finding;
            all &= finding == MET;
            uncontradicted &= finding != UNMET;
        }
        if (all) eligible |= bit(i);
        if (uncontradicted) possible |= bit(i);
    }
    Pair pairs[OPTIONS*(OPTIONS-1u)/2u];
    size_t comparisons = 0;
    unsigned dominated = 0;
    for (size_t left = 0; left < model.count; ++left) {
        if (!(possible & bit(left))) continue;
        for (size_t right = left+1u; right < model.count; ++right) {
            if (!(possible & bit(right))) continue;
            Pair pair = preference_order(&compare,&model,left,right);
            pairs[comparisons++] = pair;
            if (pair.order < 0 && (eligible & bit(left))) dominated |= bit(right);
            if (pair.order > 0 && (eligible & bit(right))) dominated |= bit(left);
        }
    }
    unsigned remaining = possible & ~dominated;
    bool unresolved = (remaining & ~eligible) != 0;
    for (size_t i = 0; i < comparisons && !unresolved; ++i)
        unresolved = pairs[i].unresolved && (remaining & bit(pairs[i].left)) && (remaining & bit(pairs[i].right));
    md_write(&proof,"]");
    if (compare.limited || !proof.ok) return "OPTION_DECISION_RESOURCE_LIMIT";
    const char *judgment = !remaining ? "適格なし" : unresolved ? "保留" :
                           remaining & (remaining-1u) ? "同順位" : "推奨";
    md_write(value,"{\"判断\":");
    quoted(value,judgment);
    md_write(value,",\"対象候補\":");
    write_option_names(value,&model,remaining);
    md_write(value,",\"必須条件が成立した候補\":");
    write_option_names(value,&model,eligible);
    md_write(value,"}");
    write_option_definition(evidence,&model);
    write_assessment(evidence,&model,assessments);
    write_pair_order(evidence,pairs,comparisons);
    if (compare.count) {
        md_write(evidence,",\"換算根拠\":");
        md_write(evidence,ratios);
    }
    if (changes) {
        md_write(evidence,",\"差替え\":");
        md_write_json(evidence,changes,update);
    }
    md_write(evidence,"}]");
    return NULL;
}

static const char *attached_value(MdKnowledge *pack,const char *text,size_t bytes,MdWriter *w)
{
    static const char *const flags[][2]={{"有","true"},{"あり","true"},{"有り","true"},{"対応あり","true"},
        {"無","false"},{"なし","false"},{"無し","false"},{"対応なし","false"},{"true","true"},{"false","false"}};
    for (size_t i=0;i<sizeof flags/sizeof *flags;++i) {
        if (strlen(flags[i][0])==bytes && !memcmp(text,flags[i][0],bytes)) {
            md_write(w,flags[i][1]);
            return NULL;
        }
    }
    size_t number=0;
    while (number<bytes && strchr("0123456789./+-",text[number])) ++number;
    char numeric[1536],unit[64];
    if (!number || !md_math_canonicalize_text(text,number,numeric,sizeof numeric)) return "DECISION_ATTACHMENT_VALUE";
    size_t at=number;
    while (at<bytes && (text[at]==' ' || text[at]=='\t')) ++at;
    if (at<bytes && !md_knowledge_unit(pack,text+at,bytes-at,unit)) return "DECISION_ATTACHMENT_SCALE";
    if (at<bytes) {md_write(w,"{\"種別\":\"数量\",\"単位ID\":");quoted(w,unit);md_write(w,",\"値\":");}
    md_write(w,numeric);
    if (at<bytes) md_write(w,"}");
    return NULL;
}

const char *md_decision_attached_update(MdKnowledge *pack,const MdJson *base,int object,
                                       const char *candidate,const char *property,const char *text,
                                       const MdBoundFieldObservation *facts,MdWriter *update)
{
    OptionModel model={0};
    if (!read_options(base,object,&model)) return "OPTION_DECISION_INPUT_INVALID";
    size_t index=option_index(&model,candidate);
    if (index==model.count) return "DECISION_ATTACHMENT_TARGET";
    const Candidate *selected=&model.candidates[index];
    size_t fact=fact_index(selected,property);
    bool known=fact<selected->count;
    for (size_t i=0;i<model.rules;++i) known|=!strcmp(model.requirements[i].name,property);
    for (size_t i=0;i<model.priorities;++i) known|=!strcmp(model.preferences[i].name,property);
    if (!known) return "DECISION_ATTACHMENT_TARGET";
    char value[1536],first[1536],unit[64],ratios[2048];
    MdWriter ratio={ratios,0,sizeof ratios,true};
    Compare comparison={.pack=pack,.ratios=&ratio};
    Atom stable={0};
    for (size_t i=0;i<facts->count;++i) {
        const MdFieldWitness *hit=&facts->pairs[i].value;
        const char *observed=facts->pairs[i].decoded_bytes ? facts->pairs[i].decoded_value :
                             text+hit->value_begin;
        size_t observed_bytes=facts->pairs[i].decoded_bytes ? facts->pairs[i].decoded_bytes :
                              hit->value_end-hit->value_begin;
        MdWriter buffer={value,0,sizeof value,true};
        const char *failure=attached_value(pack,observed,observed_bytes,&buffer);
        MdJson parsed;
        Atom actual;
        if (failure) return failure;
        if (!buffer.ok || !md_json_parse_document(&parsed,value,buffer.len,NULL) || !decode_atom((Source){&parsed,0},&actual))
            return "DECISION_ATTACHMENT_VALUE";
        if (!i) {
            memcpy(first,value,buffer.len+1u);
            stable=actual;
            if (actual.unit) {memcpy(unit,actual.unit,strlen(actual.unit)+1u);stable.unit=unit;}
        } else {
            int order;
            if (order_atoms(&comparison,&stable,&actual,&order)!=MET || order) return "DECISION_ATTACHMENT_CONFLICT";
        }
    }
    if (stable.kind==ABSENT) return "DECISION_ATTACHMENT_FIELD_MISSING";
    Atom former;
    int order;
    if (observed(&comparison,selected,property,&former)==MET &&
        order_atoms(&comparison,&stable,&former,&order)!=MET) return "DECISION_ATTACHMENT_SCALE";
    for (size_t i=0;i<model.rules;++i) {
        if (strcmp(model.requirements[i].name,property)) continue;
        if (!decode_atom(model.requirements[i].value,&former) ||
            order_atoms(&comparison,&stable,&former,&order)!=MET) return "DECISION_ATTACHMENT_SCALE";
    }
    for (size_t i=0;i<model.priorities;++i)
        if (!strcmp(model.preferences[i].name,property) && stable.kind!=NUMERIC) return "DECISION_ATTACHMENT_SCALE";
    md_write(update,"{\"候補更新\":[{\"識別\":");quoted(update,candidate);
    md_write(update,",\"属性\":");quoted(update,property);
    md_write(update,",\"値\":");md_write(update,first);md_write(update,"}]}");
    return update->ok ? NULL : "OPTION_DECISION_RESOURCE_LIMIT";
}

MdStatus md_decision_evaluate(MdKnowledge *pack, const MdJson *base, int object,
                               MdDecisionOperation operation, const MdJson *changes,
                               int update, MdMathResult *result)
{
    if (!base || !result || (operation != MD_DECISION_WORK_PLAN && operation != MD_DECISION_OPTIONS) ||
        (!changes && update != -1)) return MD_REJECTED;
    *result = (MdMathResult){0};
    MdWriter value = {result->value,0,sizeof result->value,true};
    MdWriter proof = {result->evidence,0,sizeof result->evidence,true};
    bool plan = operation == MD_DECISION_WORK_PLAN;
    const char *stop = plan ? evaluate_plan(base,object,changes,update,&value,&proof) :
                            evaluate_options(pack,base,object,changes,update,&value,&proof);
    if ((!value.ok || !proof.ok) && !stop) stop = plan ? "WORK_PLAN_RESOURCE_LIMIT" : "OPTION_DECISION_RESOURCE_LIMIT";
    if (stop) {
        result->reason = stop;
        result->value[0] = '\0';
        memcpy(result->evidence,"[]",3);
    } else {
        result->reason = plan ? "EXACT_DEPENDENCY_PLAN" : "EXACT_OPTION_DECISION";
        result->adopted = true;
    }
    return MD_OK;
}
