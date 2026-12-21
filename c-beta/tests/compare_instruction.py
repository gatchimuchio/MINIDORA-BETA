# SPDX-License-Identifier: Apache-2.0
import ctypes as C, random
from dataclasses import replace
from compare_state import check, cv, lib, VP, State, Action, Status, Edge, Rec, Kind, Observation, doc, Memory
from minidora.コア.指示関係 import HDS指示座標 as Coordinate,HDS指示条件 as Condition,HDS指示関係 as Instruction,HDS帰還先 as Destination,座標状態 as CoordState
from minidora.統合駆動_v2.目的保持 import 目的契約署名,目的ノード署名,目的ノード有効
lib.md_purpose_node_valid.argtypes=[VP,C.c_char_p,C.POINTER(C.c_bool)]
lib.md_purpose_node_signature.argtypes=[VP,C.c_char_p,C.c_char_p]
lib.md_purpose_contract_signature.argtypes=[VP,C.c_char_p]
nodes=('状態:ready','成果:f','認識:r','認識座標:r','残差:r','観測要求:o','指示条件:c','指示条件:missing')
def audit(s):
    cs=cv(s);h=C.create_string_buffer(65);flag=C.c_bool()
    assert lib.md_state_signature(C.byref(cs),h)==0 and h.value.decode()==s.状態署名
    assert lib.md_state_closed(C.byref(cs),C.byref(flag))==0 and flag.value==s.閉包済み,(flag.value,s.閉包済み,s)
    assert lib.md_purpose_contract_signature(C.byref(cs),h)==0 and h.value.decode()==目的契約署名(s)
    for n in nodes:
        assert lib.md_purpose_node_valid(C.byref(cs),n.encode(),C.byref(flag))==0 and flag.value==目的ノード有効(s,n),(n,flag.value,s)
        assert lib.md_purpose_node_signature(C.byref(cs),n.encode(),h)==0 and h.value.decode()==目的ノード署名(s,n),(n,h.value,目的ノード署名(s,n),s)
coord=Coordinate('x','目的','到達状態',True,CoordState.確定値,('原文',))
cond=Condition('c','x','成果:f','一致',42)
direction=Instruction('成果fを42にする','w',(coord,),条件=(cond,),帰還先=(Destination('x','成果:f','返却'),),要接続座標=('x',))
base=State(目的=('達成',),成果=(('f',42),),指示関係=direction)
audit(base)
s1,ok=check(base,Action(Status.成立,成果=(('f',7),)));assert ok;audit(s1)
s2,ok=check(s1,Action(Status.成立,成果=(('f',42),)));assert ok;audit(s2)
s3,ok=check(State(),Action(Status.成立,主体状態差分=(('HDS指示関係',direction),)));assert ok;audit(s3)
_,ok=check(s3,Action(Status.成立,主体状態差分=(('HDS指示関係',replace(direction,原文='別指示')),)));assert not ok
audit(State())
rng=random.Random(20261221)
for i in range(400):
    c=replace(coord,状態=rng.choice(list(CoordState)))
    value=rng.choice([42,7,True,None,'値'])
    n=rng.choice(nodes[:6])
    op=rng.choice(['有効','一致','不一致'])
    co=replace(cond,ノード=n,判定=op,期待値=None if op=='有効' else value,段階=rng.choice(['達成','維持','開始','返却','適用']))
    d=replace(direction,座標=(c,),条件=(co,),帰還先=direction.帰還先 if rng.randrange(2) else ())
    state=replace(base,指示関係=d,成果=(('f',value),) if rng.randrange(2) else (),成立状態=frozenset({'ready'}) if rng.randrange(2) else frozenset(),
        残差=frozenset({'r'}) if rng.randrange(2) else frozenset(),
        認識=(Rec('r','対象','関係',value,rng.choice([Kind.確定,Kind.暫定]),(doc.出典(),),検証契約='契約'),) if rng.randrange(2) else (),
        記憶=Memory((doc,)),観測要求=(Observation('o','対象','関係'),) if rng.randrange(2) else (),
        依存=rng.choice([(),(Edge('状態:ready','成果:f'),),(Edge('状態:ready','成果:f'),Edge('成果:f','状態:ready'))]))
    audit(state)
print('P05 directive/goal differential: 405 state audits plus 4 updates (1 conflict rejection)')
