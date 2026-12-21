# SPDX-License-Identifier: Apache-2.0
# Fixed Python source as independent oracle. Python is test-only.
import ctypes as C, random, json
from dataclasses import replace
from compare_values import cv, lib, VP, Value, c_free
from minidora.コア.値 import 正規化, 署名
from minidora.HDS実行主体 import HDS実行状態 as State, HDS作用結果 as Action, HDS作用状態 as Status
from minidora.統合駆動_v2.状態更新 import 状態更新, ノード署名, ノード有効, 閉包可能
from minidora.統合駆動_v2.認識 import HDS認識項目 as Rec, 認識区分 as Kind
from minidora.統合駆動_v2.依存 import HDS依存辺 as Edge
from minidora.統合駆動_v2.記憶 import HDS資料 as Doc, HDS記憶 as Memory
from minidora.統合駆動_v2.仮説 import HDS仮説 as Hyp, HDS予測 as Prediction, HDS作業枝 as Branch
from minidora.統合駆動_v2.検証 import HDS草案 as Draft, HDS検証票 as Ticket
from minidora.統合駆動_v2.形成 import HDS形成関係 as Formation
from minidora.統合駆動_v2.観測 import HDS観測要求 as Observation
class Update(C.Structure): _fields_=[('state',VP),('difference',VP),('owner',C.c_void_p)]
lib.md_state_update.argtypes=[VP,VP,C.POINTER(Update)]
lib.md_state_update_free.argtypes=[C.POINTER(Update)]
lib.md_state_signature.argtypes=[VP,C.c_char_p]
lib.md_state_node_signature.argtypes=[VP,C.c_char_p,C.c_char_p]
lib.md_state_recognition_signature.argtypes=[VP,C.c_char_p]
lib.md_state_node_valid.argtypes=[VP,C.c_char_p,C.POINTER(C.c_bool)]
lib.md_state_closed.argtypes=[VP,C.POINTER(C.c_bool)]
def normalized(p):
    out=C.c_void_p()
    assert lib.md_normalize_value(p,C.byref(out))==0
    try:return json.loads(C.string_at(out))
    finally:c_free(out)
def check_state(s):
    cs=cv(s);h=C.create_string_buffer(65);flag=C.c_bool()
    assert lib.md_state_signature(C.byref(cs),h)==0
    assert h.value.decode()==s.状態署名,(h.value,s.状態署名,s)
    assert lib.md_state_closed(C.byref(cs),C.byref(flag))==0
    assert flag.value==閉包可能(s),(flag.value,閉包可能(s),s)
    nodes={'状態:ready','状態:done','認識:r1','認識:r2','資料:d','成果:f','主体:u','仮説:h','枝:b','草案:g','形成:m','成果:nonexistent'}
    for n in nodes:
        rc=lib.md_state_node_signature(C.byref(cs),n.encode(),h)
        assert rc==0,(rc,n,s)
        assert h.value.decode()==ノード署名(s,n),(n,h.value,ノード署名(s,n))
        assert lib.md_state_node_valid(C.byref(cs),n.encode(),C.byref(flag))==0
        assert flag.value==ノード有効(s,n),(n,flag.value,ノード有効(s,n))
    for r in s.認識:
        rr=cv(r);assert lib.md_state_recognition_signature(C.byref(rr),h)==0
        assert h.value.decode()==r.意味署名
def check(s,a):
    c=cv(s);d=cv(a);out=Update()
    try:
        expected,delta=状態更新(s,a)
    except (ValueError,TypeError):
        assert lib.md_state_update(C.byref(c),C.byref(d),C.byref(out))!=0
        assert not out.owner
        return s,False
    rc=lib.md_state_update(C.byref(c),C.byref(d),C.byref(out))
    assert rc==0,(rc,s,a)
    try:
        actual=normalized(out.state);expected_norm=正規化(expected)
        if actual!=expected_norm:
            k=[k for k in expected_norm['項目'] if expected_norm['項目'][k]!=actual['項目'][k]]
            raise AssertionError((k,[(x,actual['項目'][x],expected_norm['項目'][x]) for x in k],s,a))
        assert normalized(out.difference)==正規化(delta),(normalized(out.difference),正規化(delta),s,a)
        h=C.create_string_buffer(65)
        assert lib.md_state_signature(out.state,h)==0 and h.value.decode()==expected.状態署名
    finally:lib.md_state_update_free(C.byref(out))
    return expected,True
doc=Doc('d','v1','原文','資料元',語彙=('語彙',))
def run_state_tests():
    r1=Rec('r1','対象','関係',1,Kind.確定,(doc.出典(),),検証契約='契約')
    r2=Rec('r2','対象','関係',2,Kind.確定,依存=('r1',),検証契約='契約')
    hyp=Hyp('h','仮説',(Prediction('r1',1),),依存=('r2',))
    draft=Draft('g',(('f',42),),('v',),依存署名=(('認識:r2','signature'),),区分='検証済み')
    form=Formation('m',frozenset({'ready'}),frozenset({'done'}),('action',),'context',('source',),検証契約='verified')
    branch=Branch('b',認識=(r1,r2))
    s=State(目的=('目的',),要求状態=frozenset({'done'}),成立状態=frozenset({'ready','done'}),成果=(('f',1),),認識=(r1,r2),要求認識=frozenset({'r2'}),仮説=(hyp,),枝=(branch,),草案=(draft,),形成関係=(form,),記憶=Memory((doc,)),依存=(Edge('認識:r2','成果:f'),Edge('成果:f','状態:done'),Edge('認識:r1','形成:m'),Edge('認識:r1','枝:b')))
    check_state(State());check_state(s)
    s2,_=check(s,Action(Status.成立,記憶更新=s.記憶.更新((replace(doc,版='v2',本文='新原文'),))))
    check_state(s2)
    newdoc=replace(doc,版='v2',本文='新原文')
    newrec=replace(r1,根拠=(newdoc.出典(),),改訂=1)
    check(s,Action(Status.成立,記憶更新=s.記憶.更新((newdoc,)),認識更新=(newrec,)))
    check(s,Action(Status.成立,検証依存=(('認識:r2','stale'),)))
    check(s,Action(Status.成立,依存削除=(Edge('成果:f','状態:done'),)))
    check(s,Action(Status.成立,認識更新=(r1,),検証依存=(('資料:d',ノード署名(s,'資料:d')),)))
    check(s,Action(Status.成立,成果=(('f',3),),検証依存=(('認識:r2',ノード署名(s,'認識:r2')),)))
    check(s,Action(Status.成立,成果=(('f',3),)))
    rng=random.Random(20261221)
    success=0;failure=0;checked=0
    for run in range(70):
        cur=replace(s,成立状態=frozenset({'ready','done'}),再評価待ち=frozenset({'成果:f'}) if run%2 else frozenset())
        for step in range(9):
            k=rng.randrange(15);act=Action(Status.成立)
            if k==0:act=replace(act,追加状態=frozenset({rng.choice(['ready','done'])}))
            elif k==1:act=replace(act,削除状態=frozenset({rng.choice(['ready','done'])}))
            elif k==2:act=replace(act,追加残差=frozenset({'res'}))
            elif k==3:act=replace(act,解消残差=frozenset({'res'}))
            elif k==4:act=replace(act,成果=(('f',rng.randrange(5)),))
            elif k==5:act=replace(act,成果削除=frozenset({'f'}))
            elif k==6:act=replace(act,主体状態差分=(('u',('状態',rng.randrange(5))),))
            elif k==7:
                old=cur.記憶.正本[0];new=replace(old,版=f'v{run}-{step}',本文=f'原文{rng.randrange(5)}')
                act=replace(act,記憶更新=cur.記憶.更新((new,)),認識更新=(replace(r1,根拠=(new.出典(),)),) if rng.randrange(2) else ())
            elif k==8:act=replace(act,認識更新=(replace(r1,値=rng.randrange(5)),))
            elif k==9:act=replace(act,認識削除=frozenset({'r2'}))
            elif k==10:
                e=rng.choice([Edge('認識:r1','認識:r2'),Edge('成果:f','状態:done'),Edge('状態:done','成果:f'),Edge('認識:r2','仮説:h')])
                act=replace(act,依存削除=(e,)) if e in cur.依存 else replace(act,依存追加=(e,))
            elif k==11:act=replace(act,草案更新=(replace(draft,成果=(('f',rng.randrange(5)),)),))
            elif k==12:act=replace(act,枝更新=(branch,),仮説更新=(hyp,),形成更新=(form,))
            elif k==13:act=replace(act,検証依存=(('認識:r1','stale'),))
            else:
                p='認識:r2';act=replace(act,成果=(('f',rng.randrange(5)),),検証依存=((p,ノード署名(cur,p)),))
            cur,ok=check(cur,act)
            success+=ok;failure+=not ok
            if step%3==0:check_state(cur);checked+=1
    print('P03 state update differential:',success,'accepted /',failure,'rejected; independent state/node audits:',checked+3)

if __name__ == "__main__":
    run_state_tests()
