# SPDX-License-Identifier: Apache-2.0
# 固定Python版の標準作用選択器と直接比較する。実行時Python依存なし。
import ctypes as C
import random
from dataclasses import replace
from compare_values import cv, lib, VP
from minidora.HDS実行主体 import (
    HDS実行状態 as State,HDS作用機会 as Opportunity,HDS作用記録 as Record,
    HDS状態差 as Difference,HDS作用状態 as Status,標準HDS作用選択器 as Selector)
from minidora.統合駆動_v2.仮説 import HDS仮説 as Hyp,HDS予測 as Prediction
from minidora.統合駆動_v2.認識 import 認識区分 as Kind
from minidora.統合駆動_v2.適応記憶 import HDS適応記憶 as Memory,_経路経験 as Experience
from minidora.コア.効果 import 期待効果 as Effect

lib.md_state_select.argtypes=[VP,VP,VP,VP,C.POINTER(C.c_size_t)]
lib.md_state_select.restype=C.c_int
NONE=C.c_size_t(-1).value
def check(state,ops,hist=(),experiences=()):
    mem=Memory(4096)
    mem._経路経験列.extend(experiences)
    expected=Selector(mem).選択(state,ops,hist)
    i=next((i for i,o in enumerate(ops) if o is expected),NONE)
    cs,co,ch,ce=map(cv,(state,ops,hist,experiences))
    j=C.c_size_t()
    assert lib.md_state_select(C.byref(cs),C.byref(co),C.byref(ch),C.byref(ce),C.byref(j))==0
    assert j.value==i,(j.value,i,state,ops,hist,experiences)

rng=random.Random(20261221)
def subset(xs):return frozenset(x for x in xs if rng.randrange(2))
labels=('a','b','c');res=('r','t');obs=('o','p')
def history(op):return Record(1,op.作用ID,op.作用入力署名,Status.成立,'a','b',Difference('a','b'),(),())
state=State(要求状態=frozenset({'a'}),残差=frozenset({'r'}),要求認識=frozenset({'o'}),仮説=(
    Hyp('x','x',(Prediction('o',1),),排他群='g'),
    Hyp('y','y',(Prediction('o',2),),排他群='g')))
a=Opportunity('a','in',出力状態=frozenset({'a'}))
b=replace(a,作用ID='b',作用定義ID='b')
check(state,())
check(state,(a,b))
check(state,(b,a))
check(state,(a,b),(history(a),))
check(state,(replace(a,状態変更可能=False),))
check(state,(replace(a,入力状態=frozenset({'c'})),b))
check(state,(a,replace(b,識別対象=('o',))))
check(state,(a,replace(b,期待=Effect(解消残差=frozenset({'r'})))))
check(state,(a,b),experiences=(Experience('b',(),('a',),'1',True,3),Experience('b',(),('a',),'2',True,1)))
check(state,(a,b),experiences=(Experience('a',(),('a',),'1',False,3),Experience('a',(),('a',),'2',False,1)))
for run in range(1000):
    state=State(要求状態=subset(labels),成立状態=subset(labels),残差=subset(res),要求認識=subset(obs),仮説=tuple(
        Hyp(str(i),'仮説',tuple(Prediction(x,rng.randrange(3)) for x in sorted(subset(obs))),
            排他群=rng.choice(['','g','h']),区分=rng.choice([Kind.暫定,Kind.棄却,Kind.失効])) for i in range(rng.randrange(6))))
    ops=tuple(Opportunity(str(i),'in',入力状態=subset(labels),出力状態=subset(labels),解消対象=subset(res),
        資源負荷=rng.randrange(4),優先度=rng.choice([-1,0,1,.5]),状態変更可能=rng.randrange(5)!=0,
        識別対象=tuple(sorted(subset(obs))),期待=Effect(追加状態=subset(labels),解消残差=subset(res)))
        for i in range(rng.randrange(10)))
    hist=tuple(history(o) for o in ops if rng.randrange(5)==0)
    exps=tuple(Experience(o.作用定義ID,tuple(sorted(state.残差&o.計画解消対象)),
        tuple(sorted(state.未達状態&o.計画出力状態)),str(rng.randrange(5)),bool(rng.randrange(2)),rng.randrange(1,7))
        for o in ops for _ in range(rng.randrange(6)))
    check(state,ops,hist,exps)
print('P04 standard action selector: 1,010 differential comparisons')
