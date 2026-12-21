# SPDX-License-Identifier: Apache-2.0
# End-to-end ordinary actor versus C actor with typed observer/verification callbacks.
import ctypes as C
from dataclasses import replace
from compare_state import cv,lib,VP,normalized,State,Rec,Kind,Memory,Doc,Observation
from minidora.コア.値 import 正規化
from minidora.HDS実行主体 import HDS実行主体 as Actor,HDS関数作用 as Function,HDS作用機会 as Op,HDS作用結果 as Action,HDS作用状態 as Status
from minidora.統合駆動_v2.政策 import HDS運用政策 as Policy,HDS阻害 as Blocker,停止理由 as Reason
from minidora.統合駆動_v2.計画 import HDS作用仕様 as Spec
from minidora.統合駆動_v2.観測 import HDS観測器 as Observer,HDS観測値 as ObsValue
from minidora.統合駆動_v2.検証 import HDS草案 as Draft,HDS検証器 as Verifier
class Owned(C.Structure):_fields_=[('value',VP),('owner',C.c_void_p)]
lib.md_owned_value_free.argtypes=[C.POINTER(Owned)]
Callback=C.CFUNCTYPE(C.c_int,VP,VP,C.c_void_p,C.POINTER(VP))
class NativeAction(C.Structure):
    _fields_=[('id',C.c_char_p),('spec',VP),('opportunity',Callback),('execute',Callback),('context',C.c_void_p)]
lib.md_function_opportunity.argtypes=[VP,VP,VP,C.c_bool,VP,VP,C.POINTER(Owned)]
class NativeObserver(C.Structure):
    _fields_=[('id',C.c_char_p),('version',C.c_char_p),('verification_version',C.c_char_p),('method',C.c_char_p),
        ('cost',C.c_size_t),('permissions',C.POINTER(C.c_char_p)),('permission_count',C.c_size_t),('get',Callback),('verify',Callback),('context',C.c_void_p)]
class NativeVerifier(C.Structure):
    _fields_=[('id',C.c_char_p),('version',C.c_char_p),('verify',Callback),('context',C.c_void_p)]
class Extensions(C.Structure):
    _fields_=[('observers',C.POINTER(NativeObserver)),('observer_count',C.c_size_t),
        ('draft_verifiers',C.POINTER(NativeVerifier)),('draft_verifier_count',C.c_size_t),
        ('final_verifiers',C.POINTER(NativeVerifier)),('final_verifier_count',C.c_size_t)]
lib.md_run_cycle_ex.argtypes=[VP,C.c_void_p,C.c_size_t,C.c_void_p,C.c_size_t,VP,VP,VP,VP,C.c_size_t,C.c_size_t,
    C.c_void_p,C.c_void_p,C.POINTER(Extensions),C.POINTER(Owned)]
lib.md_run_cycle_ex.restype=C.c_int
TIMES=('供給時間ns','機会時間ns','計画時間ns','作用時間ns','射影時間ns')
def compare(initial,observations=(),draft=(),final=(),policy=Policy(自動形成=False),max_actions=32,actions=()):
    retained=[];owners=[];native_actions=[];python_actions=[]
    for spec,key,on_ready,on_missing in actions:
        cs=cv(spec);co=cv(Op(spec.作用ID,'template',入力状態=spec.入力状態,出力状態=spec.追加状態,解消対象=spec.解消残差,資源負荷=spec.資源負荷,
            契約版=spec.版,読取認識=spec.読取認識,読取成果=spec.読取成果,読取ノード=spec.読取ノード,必要権限=spec.必要権限))
        nil=cv(None);cr=cv(on_ready);cm=cv(on_missing)
        def callbacks(cs,co,nil,cr,cm,key):
            @Callback
            def opportunity(s,t,ctx,out):
                o=Owned();rc=lib.md_function_opportunity(s,C.byref(cs),C.byref(co),True,C.byref(nil),C.byref(nil),C.byref(o))
                if rc==0:owners.append(o);out[0]=o.value
                return rc
            @Callback
            def execute(s,t,ctx,out):
                ready=key is None or key in normalized(s)['項目']['成立状態']['集合']
                out[0]=C.pointer(cr if ready else cm);return 0
            return opportunity,execute
        o,e=callbacks(cs,co,nil,cr,cm,key)
        retained.extend((cs,co,nil,cr,cm,o,e))
        native_actions.append(NativeAction(spec.作用ID.encode(),C.pointer(cs),o,e,None))
        python_actions.append(Function(spec.作用ID,lambda s,k=key,r=on_ready,m=on_missing:r if k is None or k in s.成立状態 else m,
             入力状態=spec.入力状態,出力状態=spec.追加状態,解消対象=spec.解消残差,資源負荷=spec.資源負荷,計画仕様=spec))
    native_arr=(NativeAction*len(native_actions))(*native_actions)
    def callback(value):
        cv0=cv(value)
        @Callback
        def call(s,t,ctx,out):out[0]=C.pointer(cv0);return 0
        retained.extend((cv0,call))
        return call
    observers=[];obs_p=[]
    for i,(response,verify) in enumerate(observations):
        name='observer'+str(i)
        observers.append(NativeObserver(name.encode(),b'v1',b'v1','計算'.encode(),1,None,0,callback(response),callback(verify),None))
        obs_p.append(Observer(name,lambda q,s,r=response:r,lambda q,v,ok=verify:ok,手段='計算'))
    def verifiers(specs):
        native=[];py=[]
        for name,ok in specs:
            native.append(NativeVerifier(name.encode(),b'v1',callback(ok),None))
            py.append(Verifier(name,lambda s,d,ok=ok:ok))
        return (NativeVerifier*len(native))(*native),tuple(py)
    draft_n,draft_p=verifiers(draft);final_n,final_p=verifiers(final)
    obs_n=(NativeObserver*len(observers))(*observers)
    ext=Extensions(obs_n,len(obs_n),draft_n,len(draft_n),final_n,len(final_n))
    actor=Actor(python_actions,政策=policy,観測器=tuple(obs_p),検証器=draft_p,最終検証器=final_p,最大作用回数=max_actions)
    expected=actor.実行(initial)
    args=tuple(map(cv,(initial,policy,(),(),())))
    out=Owned()
    rc=lib.md_run_cycle_ex(C.byref(args[0]),native_arr,len(native_arr),None,0,C.byref(args[1]),C.byref(args[2]),C.byref(args[3]),C.byref(args[4]),
        256,max_actions,None,None,C.byref(ext),C.byref(out))
    try:
        assert rc==0,(rc,initial,expected)
        actual=normalized(out.value)
        wanted=正規化((expected,tuple(actor.適応記憶._経験列),tuple(actor.適応記憶._経路経験列)))
        ac=actual['組'][0]['項目'];ex=wanted['組'][0]['項目']
        for k in TIMES:ac['計装']['項目'][k]=ex['計装']['項目'][k]=0
        if ac!=ex:
            diffs={k:(ac.get(k),ex.get(k)) for k in ex if ac.get(k)!=ex.get(k)}
            # Compact counter diff first, then state fields and per-record diff.
            for k in ('状態','計装'):
                if k in diffs:
                    a,b=diffs[k];diffs[k]={key:(a['項目'][key],b['項目'][key]) for key in b['項目'] if a['項目'][key]!=b['項目'][key]}
            if '履歴' in diffs:
                a,b=diffs['履歴']; diffs['履歴']=(len(a['組']),len(b['組']),[{k:(x['項目'][k],y['項目'][k]) for k in y['項目'] if x['項目'][k]!=y['項目'][k]} for x,y in zip(a['組'],b['組'])])
            raise AssertionError(diffs)
        assert actual==wanted,(actual,wanted)
        return len(expected.履歴),expected.終端.value
    finally:
        lib.md_owned_value_free(C.byref(out))
        for o in owners:lib.md_owned_value_free(C.byref(o))
runs=records=0
def run(initial,**kw):
    global runs,records
    r,t=compare(initial,**kw);runs+=1;records+=r
    return t
p=Policy(自動形成=False)
for i in range(12):
    d=Doc('d','v1',f'原文{i}','source',語彙=('装置','電圧'))
    v=ObsValue(i,(d.出典(),),'装置','電圧',資料群=(d,))
    s=State(目的=('電圧',),残差=frozenset({'装置の電圧が不明'}))
    assert run(s,observations=((v,True),))=='COMMIT'
    q=Rec('r','装置','電圧')
    s=State(目的=('電圧',),認識=(q,),要求認識=frozenset({'r'}))
    assert run(s,observations=((v,True),))=='COMMIT'
    assert run(s,observations=((v,False),))=='SUSPEND'
    assert run(s)=='SUSPEND'
    d2=Doc('other','v1',f'異なる原文{i}','source')
    conflict=ObsValue(i+1,(d2.出典(),),'装置','電圧',資料群=(d2,))
    assert run(s,observations=(((v,conflict),True),))=='SUSPEND'
print('P17 observation cycle:',runs,'runs,',records,'records')
for i in range(8):
    draft=Draft('draft',(('answer',i),),('v',),追加状態=frozenset({'done'}))
    s=State(要求状態=frozenset({'done'}),草案=(draft,))
    assert run(s,draft=(('v',True),))=='COMMIT'
    assert run(s,draft=(('v',False),))=='SUSPEND'
    assert run(s)=='SUSPEND'
    assert run(s,draft=(('v',True),),final=(('final',True),))=='COMMIT'
    assert run(s,draft=(('v',True),),final=(('final',False),))=='SUSPEND'
    doc=Doc('large','v1',('条件がある。原文を保持する。'*10)+str(i),'source')
    closed=State(目的=('原文',),記憶=Memory((doc,)))
    assert run(closed,policy=replace(p,圧縮開始文字数=10,圧縮最大文字数=32),final=(('final',True),))=='COMMIT'
# Repairable blocker dynamically adds a required state to the same goal route.
for i in range(6):
    goal=Spec('a-goal',追加状態=frozenset({'done'}),契約完全=True,純粋=True)
    repair=Spec('b-repair',追加状態=frozenset({'repair'}),契約完全=True,純粋=True)
    finish=Action(Status.成立,追加状態=goal.追加状態)
    fail=Action(Status.保留,阻害=Blocker(Reason.依存未閉包,'a-goal','repair needed',True,必要状態=('repair',)))
    fix=Action(Status.成立,追加状態=repair.追加状態)
    s=State(目的=('repair',str(i)),要求状態=frozenset({'done'}))
    assert run(s,actions=((goal,'repair',finish,fail),(repair,None,fix,fix)))=='COMMIT'
# A stale draft is not revalidated and does not create a replacement fact.
s=State(要求状態=frozenset({'done'}),草案=(Draft('stale',(('result',1),),('v',),依存署名=(('状態:old','stale'),),追加状態=frozenset({'done'})),))
assert run(s,draft=(('v',True),))=='SUSPEND'
print('P17 extended native normal cycle:',runs,'runs,',records,'records; full result and experience parity excluding elapsed times')
