# SPDX-License-Identifier: Apache-2.0
# End-to-end comparison of the implemented native pure-action domain.
# Test callbacks return fixed typed action effects, not benchmark answers.
import ctypes as C
from dataclasses import replace
from compare_state import cv,lib,VP,normalized,State,Action,Status
from minidora.HDS実行主体 import HDS実行主体 as Actor,HDS関数作用 as Function,HDS作用機会 as Op
from minidora.統合駆動_v2.計画 import HDS作用仕様 as Spec
from minidora.統合駆動_v2.政策 import HDS運用政策 as Policy
from minidora.統合駆動_v2.未来 import HDS未来制約 as Constraint
from minidora.コア.値 import 正規化
class Owned(C.Structure):_fields_=[('value',VP),('owner',C.c_void_p)]
lib.md_owned_value_free.argtypes=[C.POINTER(Owned)]
Callback=C.CFUNCTYPE(C.c_int,VP,VP,C.c_void_p,C.POINTER(VP))
Stop=C.CFUNCTYPE(C.c_bool,C.c_void_p)
class Native(C.Structure):
    _fields_=[('id',C.c_char_p),('spec',VP),('opportunity',Callback),('execute',Callback),('context',C.c_void_p)]
lib.md_function_opportunity.argtypes=[VP,VP,VP,C.c_bool,VP,VP,C.POINTER(Owned)]
lib.md_run_cycle.argtypes=[VP,C.POINTER(Native),C.c_size_t,C.c_void_p,C.c_size_t,VP,VP,VP,VP,C.c_size_t,C.c_size_t,Stop,C.c_void_p,C.POINTER(Owned)]
lib.md_run_cycle.restype=C.c_int
TIMES=('供給時間ns','機会時間ns','計画時間ns','作用時間ns','射影時間ns')
def compare(initial,specs,results,policy,*,max_actions=32,constraints=(),stop=False,available=None):
    retained=[];errors=[];owners=[]
    native=[];functions=[]
    nil=cv(None)
    for i,(spec,result) in enumerate(zip(specs,results)):
        c_spec=cv(spec);c_op=cv(Op(spec.作用ID,'template',入力状態=spec.入力状態,出力状態=spec.追加状態,
            解消対象=spec.解消残差,資源負荷=spec.資源負荷,契約版='v1',読取認識=spec.読取認識,読取成果=spec.読取成果,
            読取ノード=spec.読取ノード,必要権限=spec.必要権限));c_result=cv(result)
        enabled=available is None or spec.作用ID in available
        def make_callbacks(cs,co,cr,enabled):
            @Callback
            def opportunity(state,target,context,out):
                owned=Owned()
                try:
                    rc=lib.md_function_opportunity(state,C.byref(cs),C.byref(co),enabled,C.byref(nil),C.byref(nil),C.byref(owned))
                    if rc==0:
                        owners.append(owned);out[0]=owned.value
                    else:errors.append(('opportunity',rc))
                    return rc
                except Exception as exc:errors.append(repr(exc));return 1
            @Callback
            def execute(state,target,context,out):
                out[0]=C.pointer(cr);return 0
            return opportunity,execute
        o,e=make_callbacks(c_spec,c_op,c_result,enabled)
        retained.extend([c_spec,c_op,c_result,o,e])
        native.append(Native(spec.作用ID.encode(),C.pointer(c_spec),o,e,None))
        functions.append(Function(spec.作用ID,lambda s,r=result:r,入力状態=spec.入力状態,出力状態=spec.追加状態,
            解消対象=spec.解消残差,資源負荷=spec.資源負荷,計画仕様=spec,機会判定=lambda s,en=enabled:en))
    actor=Actor(functions,政策=policy,最大作用回数=max_actions,未来制約=constraints,停止要求=lambda:stop)
    expected=actor.実行(initial)
    args=list(map(cv,(initial,policy,constraints,(),())))
    arr=(Native*len(native))(*native);out=Owned()
    cb=Stop(lambda ctx:stop)
    rc=lib.md_run_cycle(C.byref(args[0]),arr,len(arr),None,0,C.byref(args[1]),C.byref(args[2]),
        C.byref(args[3]),C.byref(args[4]),256,max_actions,cb,None,C.byref(out))
    try:
        assert rc==0 and not errors,(rc,errors,initial,specs,expected)
        actual=normalized(out.value);wanted=正規化((expected,tuple(actor.適応記憶._経験列),tuple(actor.適応記憶._経路経験列)))
        ac=actual['組'][0]['項目'];ex=wanted['組'][0]['項目']
        for k in TIMES:ac['計装']['項目'][k]=ex['計装']['項目'][k]=0
        if ac!=ex:
            diffs={k:(ac.get(k),ex.get(k)) for k in ex if ac.get(k)!=ex.get(k)}
            raise AssertionError(diffs)
        assert actual==wanted,(actual,wanted)
        return len(expected.履歴)
    finally:
        lib.md_owned_value_free(C.byref(out))
        for item in owners:lib.md_owned_value_free(C.byref(item))
p=Policy(自動形成=False)
runs=0;records=0
for length in range(1,5):
    for trial in range(8):
        names=tuple('stage'+str(i) for i in range(length))
        specs=tuple(Spec('op'+str(i),入力状態=frozenset({names[i-1]}) if i else frozenset(),
            追加状態=frozenset({n}),資源負荷=1+i%2,契約完全=True,純粋=True) for i,n in enumerate(names))
        results=tuple(Action(Status.成立,追加状態=sp.追加状態) for sp in specs)
        records+=compare(State(目的=('sequence',str(trial)),要求状態=frozenset({names[-1]})),specs,results,p)
        runs+=1
s=State(要求状態=frozenset({'done'}))
sp=Spec('a',追加状態=frozenset({'done'}),純粋=True)
action=Action(Status.成立,追加状態=frozenset({'done'}))
for policy,opts in [(p,{'stop':True}),(replace(p,禁止作用=('a',)),{}),
    (replace(p,最大資源=1),{}),(p,{'available':frozenset()}),
    (p,{'constraints':(Constraint('keep',frozenset({'done'})),)})]:
    records+=compare(s,(sp,),(action,),policy,**opts);runs+=1
# No-progress and no-candidate cases belong to the same normal cycle.
records+=compare(s,(sp,),(Action(Status.成立),),p);runs+=1
records+=compare(s,(),(),p);runs+=1
# Alternative and unrelated actions, explicit rights, residual closure and
# finite operation/opportunity budgets exercise more than a linear chain.
for trial in range(12):
    a=Spec('prepare',追加状態=frozenset({'ready'}),純粋=True,契約完全=bool(trial%2))
    b=Spec('finish',入力状態=frozenset({'ready'}),追加状態=frozenset({'done'}),純粋=True,契約完全=True)
    c=Spec('alternate',追加状態=frozenset({'done'}),純粋=True,資源負荷=3+(trial%3),契約完全=True)
    d=Spec('unrelated',追加状態=frozenset({'elsewhere'}),純粋=True,契約完全=True)
    specs=(a,b,c,d)
    results=tuple(Action(Status.成立,追加状態=sp.追加状態) for sp in specs)
    records+=compare(s,specs,results,p);runs+=1
res=State(残差=frozenset({'remaining'}))
repair=Spec('resolve',解消残差=frozenset({'remaining'}),純粋=True)
records+=compare(res,(repair,),(Action(Status.成立,解消残差=repair.解消残差),),p);runs+=1
rights=replace(sp,必要権限=('compute',))
for pol in (p,replace(p,許可権限=('compute',)),replace(p,最大機会検討=1)):
    records+=compare(s,(rights,),(action,),pol);runs+=1
print('P13 native normal cycle domain:',runs,'runs,',records,'records; full result/experience parity excluding duration counters')
