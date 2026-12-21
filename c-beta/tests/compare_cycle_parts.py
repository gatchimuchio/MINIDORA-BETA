# SPDX-License-Identifier: Apache-2.0
# Fixed Python reference; C code is the product, Python is independent test-only oracle.
import ctypes as C, random
from dataclasses import replace
from types import SimpleNamespace
from compare_state import cv, lib, VP, normalized, State, Action, Status, Rec, Kind, doc, Memory, Edge
from minidora.コア.値 import 正規化,署名
from minidora.HDS実行主体 import HDS作用機会 as Op,HDS関数作用 as Function,HDS実行結果 as Result,HDS終端 as Terminal
from minidora.統合駆動_v2.目的保持 import (
    目的を観測,目的契約署名,目的未充足ノード,作用が目的経路に属する,計画効果を実測,
    進展ノードを取得,目的進展を判定,目的ノード有効,目的ノード署名)
from minidora.統合駆動_v2.状態更新 import 有効認識,ノード有効
from minidora.統合駆動_v2.指示接続 import (
    指示を観測,指示到達ノード,指示開始を検査,指示維持を検査,作用指示を検査,作用対応を取る,
    仕様を指示へ接続,条件の不足元,指示帰還を構成,帰還を読む)
from minidora.コア.指示関係 import (
    HDS指示座標 as Coord,HDS指示関係 as Direction,HDS指示条件 as Condition,
    HDS帰還先 as Dest,HDS作用対応 as Correspondence,座標状態 as CoordState)
from minidora.統合駆動_v2.計画 import HDS作用仕様 as Spec,HDS探索契約 as Exploration
from minidora.コア.効果 import 期待効果 as Effect
from minidora.統合駆動_v2.未来 import HDS未来制約 as Constraint,未来列を構成
from minidora.統合駆動_v2.循環 import _機会仕様,_期待を計画仕様へ反映
from minidora.駆動系.射影 import 作用結果を射影

class Owned(C.Structure):_fields_=[('value',VP),('owner',C.c_void_p)]
lib.md_owned_value_free.argtypes=[C.POINTER(Owned)]
def func(name,types):
    f=getattr(lib,name);f.argtypes=types;f.restype=C.c_int;return f
def check(name,args,oracle):
    # bool is a native parameter only on explicit instruction functions.
    modes={'md_instruction_start':{2},'md_instruction_feedback':{1}}
    ty=[C.c_bool if i in modes.get(name,set()) else C.c_size_t if ((i==1 and name in ('md_experience_record','md_experience_record_run')) or (i==11 and name=='md_action_record') or (i>=7 and name=='md_plan_specs')) else VP for i in range(len(args))]
    f=func(name,ty+[C.POINTER(Owned)])
    vals=[x if t!=VP else cv(x) for t,x in zip(ty,args)];out=Owned()
    params=[x if t!=VP else C.byref(x) for t,x in zip(ty,vals)]
    try:expected=oracle()
    except (ValueError,TypeError):
        assert f(*params,C.byref(out))!=0,(name,args)
        assert not out.owner
        return None
    rc=f(*params,C.byref(out))
    assert rc==0,(name,rc,args,expected)
    try:
        actual=normalized(out.value)
        assert actual==正規化(expected),(name,actual,正規化(expected),args)
    finally:lib.md_owned_value_free(C.byref(out))
    return expected
def check_bool(name,args,expected):
    f=func(name,[VP]*len(args)+[C.POINTER(C.c_bool)])
    vals=list(map(cv,args));out=C.c_bool()
    assert f(*(C.byref(v) for v in vals),C.byref(out))==0 and out.value==expected,(name,args,out.value,expected)

rng=random.Random(20261221)
def subset(xs):return frozenset(x for x in xs if rng.randrange(2))
def rec(value):return Rec('r','対象','関係',value,Kind.確定,(doc.出典(),),検証契約='verified')
def state():
    return State(目的=('goal',),要求状態=subset(('a','b')),成立状態=subset(('a','b')),残差=subset(('r','s')),
        要求認識=subset(('r',)),認識=(rec(rng.randrange(3)),) if rng.randrange(2) else (),記憶=Memory((doc,)),
        成果=(('f',rng.randrange(3)),) if rng.randrange(2) else ())
nodes=('状態:a','残差:r','認識:r','認識座標:r','成果:f','指示条件:done')
def goal(s,contract=None,necessary=()):
    return 目的を観測(s,有効認識,契約署名=contract,必要ノード=necessary)
for i in range(320):
    s=state();ns=subset(nodes);required=subset(('r','missing'));repair_states=subset(('a','b'));repair_rec=subset(('r','missing'))
    before=check('md_purpose_observe',(s,None,ns),lambda:goal(s,necessary=ns))
    h=C.create_string_buffer(65);v=cv(before)
    f=func('md_purpose_unfulfilled_signature',[VP,C.c_char_p])
    assert f(C.byref(v),h)==0 and h.value.decode()==before.未充足署名
    after_state=replace(s,成立状態=subset(('a','b')),残差=subset(('r','s')),成果=(('f',i),) if rng.randrange(2) else ())
    after=goal(after_state,before.契約署名,ns)
    old=subset(('状態:a','認識:r','残差:r','目的:閉包'));best=before.直接尺度
    def progress():
        ledger=set(old);p,b=目的進展を判定(前観測=before,後観測=after,最良直接尺度=best,進展台帳=ledger)
        return p,b,frozenset(進展ノードを取得(before,after)-old),frozenset(ledger)
    check('md_purpose_progress',(before,after,best,old),progress)
    check('md_purpose_unsatisfied',(s,required,repair_states,repair_rec,ns),lambda:目的未充足ノード(s,有効認識,
        必要認識=required,修復状態=repair_states,修復認識=repair_rec,必要ノード=ns))
    op=Op('a','i',出力状態=subset(('a','b')),解消対象=subset(('r','s')),識別対象=('r',),目的依存=('成果:f',))
    spec=Spec('a',追加状態=op.出力状態,解消残差=op.解消対象) if rng.randrange(2) else None
    related=subset(('a','b'))
    check_bool('md_purpose_action_related',(s,op,spec,related,required,repair_states,repair_rec,ns),
        作用が目的経路に属する(s,op,認識有効判定=有効認識,関連作用ID=related,必要認識=required,修復状態=repair_states,修復認識=repair_rec,必要ノード=ns,計画仕様=spec))
check('md_purpose_observe',(State(),'wrong',()),lambda:goal(State(),'wrong'))
print('P06: 320 goal sets x 5 comparisons + contract rejection')

target=Coord('target','対象','実体','x',CoordState.確定値,('原文',))
action_coord=Coord('action','手段','作用','set',CoordState.確定値,('原文',))
conditions=(Condition('start','target','状態:a',段階='開始'),
    Condition('apply','target','成果:f','一致',1,段階='適用'),
    Condition('keep','target','状態:a',段階='維持'),
    Condition('done','action','成果:f','一致',2,段階='達成'))
correspondence=Correspondence('a',('target',),'action',('apply',))
direction=Direction('原文','w',(target,action_coord),条件=conditions,作用対応=(correspondence,),
    帰還先=(Dest('action','成果:f','out'),),要接続座標=('target','action'),検証契約=(('v','v1'),))
for i in range(160):
    s=state();d=direction
    if i%5==0:d=replace(d,条件=tuple(x for x in conditions if x.ID!='done'))
    elif i%5==1:d=replace(d,座標=(replace(target,状態=CoordState.留保),action_coord))
    elif i%5==2:d=replace(d,座標=(*d.座標,Coord('extra','条件','未接続')),要接続座標=(*d.要接続座標,'extra'))
    elif i%5==3:d=replace(d,条件=tuple(x for x in conditions if x.ID!='keep'))
    s=replace(s,指示関係=d if i%7 else None)
    spec=Spec('a',生成成果=('f',),読取ノード=('成果:f',))
    verifiers=(('v','v1'),) if i%3 else ()
    actor=SimpleNamespace(最終検証器=tuple(SimpleNamespace(ID=k,版=v) for k,v in verifiers))
    check('md_instruction_observe',(s,),lambda:指示を観測(s))
    check('md_instruction_targets',(s,),lambda:指示到達ノード(s))
    check('md_instruction_start',(s,verifiers,bool(i%2)),lambda:指示開始を検査(s,actor,開始条件=bool(i%2)))
    check('md_instruction_maintain',(s,),lambda:指示維持を検査(s))
    check('md_instruction_correspondence',(s,'a',spec),lambda:作用対応を取る(s,'a',spec))
    check('md_instruction_action',(s,'a',spec),lambda:作用指示を検査(s,'a',spec))
    check('md_instruction_connect_spec',(s,spec),lambda:仕様を指示へ接続(s,spec))
    check('md_instruction_condition_sources',(s,nodes),lambda:条件の不足元(s,nodes))
    accepted=bool(i%2)
    check('md_instruction_feedback',(s,accepted,('保守',)),lambda:指示帰還を構成(s,採用=accepted,保守待ち=('保守',)))
    # Explicit instruction return requires closed full state, not just condition labels.
    feedback=指示帰還を構成(s)
    result=Result(Terminal.採用 if i%2 else Terminal.保留,s,(),指示帰還=feedback)
    check('md_instruction_read_feedback',(result,),lambda:帰還を読む(result))
closed=State(成立状態=frozenset({'a'}),成果=(('f',2),),指示関係=direction)
ret=指示帰還を構成(closed,採用=True)
result=Result(Terminal.採用,closed,(),指示帰還=ret)
check('md_instruction_read_feedback',(result,),lambda:帰還を読む(result))
print('P07: 160 directive sets x 10 comparisons + accepted return')

def feedback(s,op,a,contract,necessary,best,old):
    reads={'認識:'+k for k in (*op.読取認識,*op.未確定読取)}|{'成果:'+k for k in op.読取成果}|{'状態:'+k for k in op.入力状態}
    reads|={n for n in op.読取ノード if not n.startswith(('残差:','認識座標:','観測要求:','指示条件:'))}
    reads|={n for n in 条件の不足元(s,op.読取ノード) if not n.startswith(('残差:','認識座標:','観測要求:'))}
    products=({'認識:'+x.ID for x in a.認識更新}|{'仮説:'+x.ID for x in a.仮説更新}|{'成果:'+k for k,_ in a.成果}|
        {'状態:'+k for k in a.追加状態}|{'枝:'+x.ID for x in a.枝更新}|{'草案:'+x.ID for x in a.草案更新}|{'形成:'+x.ID for x in a.形成更新})
    p=goal(s,contract,necessary)
    after,delta,result=作用結果を射影(s,a,reads,products)
    if 指示維持を検査(after):raise ValueError('維持')
    q=goal(after,contract,necessary)
    ledger=set(old);advance,scale=目的進展を判定(前観測=p,後観測=q,最良直接尺度=best,進展台帳=ledger)
    return after,delta,result,p,q,(advance,scale,進展ノードを取得(p,q)-old,frozenset(ledger)),frozenset(reads),frozenset(products)

for i in range(250):
    s=state();op=Op('a','i',入力状態=subset(('a','b')),出力状態=subset(('a','b')),読取成果=('f',) if i%2 else (),
        読取認識=('r',) if i%3 else (),読取ノード=('認識座標:r',) if i%2 else ())
    a=Action(Status.成立,追加状態=subset(('a','b')),解消残差=subset(('r','s')),成果=(('f',i),) if i%2 else ())
    if i%13==0:a=replace(a,検証依存=(('状態:a','stale'),))
    if i%10==0:s=replace(s,指示関係=direction)
    read=frozenset({'状態:a'} if i%2 else {'成果:f'})
    prod=frozenset({'成果:f'} if i%3 else {'状態:a'})
    projected=check('md_action_project',(s,a,read,prod),lambda:作用結果を射影(s,a,read,prod))
    necessary=subset(nodes);p=goal(s,necessary=necessary);old=subset(('状態:a','目的:閉包'))
    check('md_action_feedback',(s,op,a,p.契約署名,necessary,p.直接尺度,old),lambda:feedback(s,op,a,p.契約署名,necessary,p.直接尺度,old))
    specs=(Spec('a',入力状態=frozenset({'a'}),追加状態=frozenset({'b'})),Spec('b',解消残差=frozenset({'r'}),削除状態=frozenset({'a'})))
    path=rng.choice([(),('a',),('a','b'),('b','a'),('missing',)])
    constraints=(Constraint('keep',frozenset({'a'})),Constraint('both',同時禁止=(frozenset({'a','b'}),)))
    check('md_future_trace',(s.成立状態,s.残差,path,specs,constraints),lambda:未来列を構成(s.成立状態,s.残差,path,specs,constraints))
    if projected:
        check_bool('md_purpose_effect_observed',(projected[1],specs[0]),計画効果を実測(projected[1],specs[0]))
print('P08: 250 projection/feedback/future sets and observed effect checks')

# The opportunity-preparation branch is nested in the original normal cycle.
# This adapter literally uses its contract fields and original signature operations.
def preparation(s,o,spec,repair,repair_rec,semantic,count):
    rights=tuple(sorted(set(o.必要権限)|(set(spec.必要権限) if spec else set())))
    rr=tuple(sorted(set(o.読取認識)|set(repair_rec)|(set(spec.読取認識) if spec else set())))
    inputs=o.入力状態|frozenset(repair)|(spec.入力状態 if spec else frozenset())
    rf=tuple(sorted(set(o.読取成果)|(set(spec.読取成果) if spec else set())))
    rn=tuple(sorted(set(o.読取ノード)|(set(spec.読取ノード) if spec else set())))
    obs=spec.観測入力 if spec else ()
    if spec and spec.探索:o=replace(o,作用入力署名=署名((o.作用入力署名,spec.探索.ID,count)))
    data=(o.作用入力署名,o.契約版,
        tuple((k,s.ノード署名('認識:'+k)) for k in (*rr,*o.未確定読取)),
        tuple((k,s.ノード署名('成果:'+k)) for k in rf),
        tuple((k,目的ノード署名(s,k)) for k in rn),
        tuple((k,目的ノード署名(s,k)) for k in obs),
        tuple((k,s.ノード署名('状態:'+k)) for k in sorted(inputs)))
    ready=(inputs<=s.成立状態 and all(有効認識(s,k) for k in rr) and all(ノード有効(s,'成果:'+k) for k in rf)
           and all(目的ノード有効(s,k) for k in (*rn,*obs)))
    meaning=o.意味入力署名
    if ready:
        if semantic is not None:meaning=semantic
        if repair or repair_rec:meaning=署名((meaning,tuple(s.ノード署名('認識:'+k) for k in repair_rec),
            tuple(s.ノード署名('状態:'+k) for k in sorted(repair))))
    return replace(o,作用入力署名=署名(data),意味入力署名=meaning,必要権限=rights,読取認識=rr,読取成果=rf,読取ノード=rn,入力状態=inputs),ready

for i in range(320):
    s=state();spec=Spec('a',入力状態=subset(('a','b')),追加状態=subset(('a','b')),解消残差=subset(('r','s')),
        読取認識=('r',) if i%3==0 else (),読取成果=('f',) if i%4==0 else (),読取ノード=('認識座標:r',) if i%5==0 else (),
        生成成果=('f',),観測入力=('残差:r',) if i%8==0 else (),版='spec-v',純粋=True,
        探索=Exploration('x','unknown',('成果:f',),('認識:r',)) if i%5==0 else None)
    op=Op('a','input',入力状態=subset(('a','b')),出力状態=subset(('a','b')),解消対象=subset(('r','s')),
        読取認識=('r',) if i%7==0 else (),識別対象=('r',),期待=Effect(追加状態=subset(('a','b')),解消残差=subset(('r','s'))))
    original=spec if i%3 else None
    merged=check('md_opportunity_spec',(original,op),lambda:_機会仕様(SimpleNamespace(計画仕様=original),op))
    check('md_spec_nodes',(merged,),lambda:(merged.入力ノード集合,merged.出力ノード集合))
    check('md_expected_spec',(merged,op),lambda:_期待を計画仕様へ反映(merged,op))
    repair=tuple(sorted(subset(('a','b'))));rr=tuple(sorted(subset(('r',))));semantic='callback-value' if i%3 else None
    check('md_opportunity_prepare',(s,op,original,repair,rr,semantic,i%3),lambda:preparation(s,op,original,repair,rr,semantic,i%3))
    f=Function('a',lambda s:Action(Status.成立),計画仕様=spec,契約版='f-v',作用定義ID='def',
        意味入力署名=(lambda s:semantic) if semantic is not None else None)
    check('md_function_meaning_signature',(s,f.計画仕様,'def','f-v',semantic,None),lambda:f.意味入力を署名(s))
print('P09: 320 opportunity sets x 5 comparisons (nested preparation adapter explicitly identified)')

from minidora.統合駆動_v2.適応記憶 import HDS適応記憶 as Adaptive
from minidora.HDS実行主体 import HDS作用記録 as Record,HDS状態差 as Delta
local_count=0;path_count=0
for run in range(36):
    capacity=rng.randrange(1,12);memory=Adaptive(capacity)
    for step in range(12):
        s=state();o=Op(rng.choice(('a','b','内的/観測')),str(step),作用定義ID='def',意味入力署名=rng.choice(('x','y')),
            出力状態=subset(('a','b')),解消対象=subset(('r','s')))
        result=Action(rng.choice(list(Status)))
        delta=Delta('a',rng.choice(('a','b')),追加状態=tuple(sorted(subset(('a',)))),削除状態=tuple(sorted(subset(('b',)))),
            解消残差=tuple(sorted(subset(('r',)))),追加残差=tuple(sorted(subset(('s',)))))
        old=tuple(memory._経験列)
        def receive():
            memory.結果を受け取る(o,result,delta,s)
            return tuple(memory._経験列)
        check('md_experience_record',(old,capacity,o,result,delta,s),receive)
        check('md_experience_correct',(tuple(memory._経験列),o),lambda:memory.機会を補正(o))
        local_count+=1
        records=tuple(Record(i+1,id0,'in',rng.choice(list(Status)),rng.choice(('1','2','3')),'end',delta,
            tuple(sorted(subset(('r','s')))),tuple(sorted(subset(('a','b')))),目的進展=bool(rng.randrange(2)),作用定義ID='def')
            for i,id0 in enumerate(('a','内的/観測','b')[:rng.randrange(4)]))
        state0=State(成立状態=frozenset({'a','b'})) if rng.randrange(2) else s
        outcome=Result(rng.choice(list(Terminal)),state0,records)
        old_paths=tuple(memory._経路経験列)
        def receive_run():
            memory.実行結果を受け取る(outcome)
            return tuple(memory._経路経験列)
        check('md_experience_record_run',(old_paths,capacity,outcome),receive_run)
        paths=tuple(memory._経路経験列);values=tuple(memory._経験列);ps,vs,cs,co=map(cv,(paths,values,s,o))
        h=C.create_string_buffer(65)
        f=func('md_experience_signature',[VP,VP,C.c_char_p])
        assert f(C.byref(vs),C.byref(ps),h)==0 and h.value.decode()==memory.状態署名
        f=func('md_experience_path_evaluate',[VP,VP,VP,C.POINTER(C.c_int64),C.POINTER(C.c_ulonglong)])
        score,length=C.c_int64(),C.c_ulonglong()
        assert f(C.byref(cs),C.byref(co),C.byref(ps),C.byref(score),C.byref(length))==0
        assert (score.value,length.value)==memory.作用経路評価(s,o)
        path_count+=1
print('P10:',local_count,'local experience and',path_count,'path experience sets (5 comparisons/set)')

from minidora.統合駆動_v2.計画 import 目的経路を構成,作用列を構成
from minidora.HDS実行主体 import HDS実行主体 as Actor
from minidora.統合駆動_v2.政策 import HDS運用政策 as Policy

for i in range(150):
    states=subset(('a','b'));res=subset(('r','s'));required=subset(('a','b','c'))
    specs=(Spec('a',追加状態=frozenset({'a'}),契約完全=True),
        Spec('b',入力状態=frozenset({'a'}),追加状態=frozenset({'b'}),解消残差=frozenset({'r'})),
        Spec('c',入力状態=frozenset({'b'}),追加状態=frozenset({'c'}),解消残差=frozenset({'s'})),
        Spec('x',追加状態=frozenset({'x'}),契約完全=bool(i%2)))
    roots=frozenset({'状態:'+x for x in required}|{'残差:'+x for x in res})
    explicit=(('x',('状態:c',)),) if i%4==0 else ()
    check('md_route_specs',(roots,specs,explicit),lambda:目的経路を構成(roots,specs,明示依存=explicit))
    constraints=(Constraint('a',frozenset({'a'})),) if i%2 else ()
    check('md_plan_specs',(states,res,required,frozenset(),frozenset(),specs,constraints,12,2048,20),
        lambda:作用列を構成(states,res,required,specs,最大深さ=12,最大状態数=2048,最大資源=20,制約群=constraints))
print('P12: 150 typed route / plan pairs')

# Whole reference actor runs, ordinary API. C contracts are chained on the same
# generated actions in a test harness; this is not a native actor implementation.
cases=0;record_count=0
for length in range(1,5):
    for trial in range(8):
        names=tuple('stage'+str(i) for i in range(length))
        specs=tuple(Spec('op'+str(i),入力状態=frozenset({names[i-1]}) if i else frozenset(),
            追加状態=frozenset({n}),資源負荷=1+i%2,契約完全=True) for i,n in enumerate(names))
        fns=tuple(Function(sp.作用ID,lambda s,sp=sp:Action(Status.成立,追加状態=sp.追加状態),
            入力状態=sp.入力状態,出力状態=sp.追加状態,資源負荷=sp.資源負荷,計画仕様=sp) for sp in specs)
        initial=State(目的=('sequence',str(trial)),要求状態=frozenset({names[-1]}))
        actor=Actor(fns,政策=Policy(自動形成=False))
        expected_run=actor.実行(initial)
        assert expected_run.終端==Terminal.採用 and len(expected_run.履歴)==length,expected_run
        current=initial;current_best=goal(initial).直接尺度;ledger=frozenset();history=()
        for i in range(length):
            roots=frozenset({'状態:'+x for x in current.要求状態})
            route=check('md_route_specs',(roots,tuple(f.計画仕様 for f in fns),()),lambda:目的経路を構成(roots,tuple(f.計画仕様 for f in fns)))
            candidates=[];merged_specs=[];byid={}
            for fn in fns:
                raw=fn.機会(current)
                prepared,ready=check('md_opportunity_prepare',(current,raw,fn.計画仕様,(),(),fn.意味入力を署名(current),0),
                    lambda:preparation(current,raw,fn.計画仕様,(),(),fn.意味入力を署名(current),0))
                if (prepared.作用ID,prepared.作用入力署名) in {(h.作用ID,h.作用入力署名) for h in history}:continue
                merged=check('md_opportunity_spec',(fn.計画仕様,prepared),lambda:_機会仕様(fn,prepared))
                if merged.作用ID in route.関連作用ID:
                    effective=check('md_expected_spec',(merged,prepared),lambda:_期待を計画仕様へ反映(merged,prepared))
                    merged_specs.append(effective)
                    if ready:candidates.append(prepared);byid[prepared.作用ID]=fn
            available=frozenset(n for sp in merged_specs for n in sp.入力ノード集合 if 目的ノード有効(current,n))
            plan=check('md_plan_specs',(current.成立状態,current.残差,current.要求状態,available,frozenset(),tuple(merged_specs),(),12,2048,4096),
                lambda:作用列を構成(current.成立状態,current.残差,current.要求状態,tuple(merged_specs),可用ノード=available))
            # Original cycle selects executable first planned action unless learning evidence dominates; here no experience.
            op=next(o for o in candidates if o.作用ID==plan.作用列[0]);fn=byid[op.作用ID];action=fn.実行(current)
            necessary=route.必要ノード
            future=check('md_future_trace',(current.成立状態,current.残差,plan.作用列,tuple(merged_specs),()),
                lambda:未来列を構成(current.成立状態,current.残差,plan.作用列,tuple(merged_specs)))
            contract=目的契約署名(current);old=current
            reference_feedback=feedback(old,op,action,contract,necessary,current_best,ledger)
            after,delta,result,p,q,prog,reads,products=reference_feedback
            row=expected_run.履歴[i]
            # Record compared in full to actual normal-cycle result, not a synthetic expected record.
            check('md_action_record',(old,op,action,fn.計画仕様,contract,necessary,current_best,ledger,plan.作用列,future,None,i+1),
                lambda:(after,delta,row,prog[1],prog[3],result))
            current,current_best,ledger,history=after,prog[1],prog[3],(*history,row)
            record_count+=1
        assert current==expected_run.状態 and current.閉包済み
        cases+=1
print('P12: ordinary reference actor',cases,'runs,',record_count,'full record comparisons through chained C contracts')
