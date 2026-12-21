# SPDX-License-Identifier: Apache-2.0
# Development-only differential verification against the pinned Python source.
# Runtime and normal C tests do not depend on Python.
import ctypes as C, random, sys
from minidora.統合駆動_v2.依存 import HDS依存辺, 下流集合, 上流集合
from minidora.統合駆動_v2.計画 import HDS作用仕様, HDS探索契約, 目的経路を構成, 作用列を構成
from minidora.統合駆動_v2.認識 import HDS認識項目, 認識区分
from minidora.統合駆動_v2.状態更新 import 有効認識
from minidora.統合駆動_v2.記憶 import HDS資料,HDS記憶
from minidora.HDS非退行包絡 import HDS非退行包絡,HDS証拠優越包絡
from minidora.統合駆動_v2.政策 import HDS運用政策
from types import SimpleNamespace
lib=C.CDLL(sys.argv[1])
P=C.c_char_p; Z=C.c_size_t; B=C.c_bool
class Strings(C.Structure): _fields_=[('items',C.POINTER(P)),('count',Z)]
class Edge(C.Structure): _fields_=[('parent',P),('child',P)]
class Spec(C.Structure): _fields_=[('id',P)]+[(k,Strings) for k in ['inputs','outputs','purpose','explicit','targets','acquires','deletes','residuals']]+[('complete',B),('exploration',B),('cost',Z)]
class Conn(C.Structure): _fields_=[('action',P),('node',P),('kind',C.c_int)]
class Route(C.Structure): _fields_=[(k,Strings) for k in ['necessary','related','unknown','unrelated']]+[('connections',C.POINTER(Conn)),('count',Z)]
class Plan(C.Structure): _fields_=[('actions',Strings),('explored',Z),('cost',Z),('truncated',B)]
class Doc(C.Structure): _fields_=[('id',P),('version',P),('signature',P)]
class Fact(C.Structure): _fields_=[('id',P),('kind',C.c_int),('evidence',C.POINTER(Doc)),('evidence_count',Z),('conditions',Z),('counter',Z),('deps',Strings),('verify',P)]
class State(C.Structure): _fields_=[('facts',C.POINTER(Fact)),('count',Z),('docs',C.POINTER(Doc)),('doc_count',Z),('pending',Strings)]
class Env(C.Structure): _fields_=[('output',C.c_void_p),('baseline',C.c_void_p),('extension',C.c_void_p),('locked',B),('adopted',B),('reasons',P*3),('count',Z)]
Approval=C.CFUNCTYPE(B,C.c_void_p,C.c_void_p); Proof=C.CFUNCTYPE(B,C.c_void_p,C.c_void_p,C.c_void_p); Ext=C.CFUNCTYPE(C.c_void_p,C.c_void_p)
lib.md_reachable.argtypes=[Strings,C.POINTER(Edge),Z,B,C.POINTER(Strings)]
lib.md_set_free.argtypes=[C.POINTER(Strings)]
lib.md_purpose_route.argtypes=[Strings,C.POINTER(Spec),Z,C.POINTER(Route)]
lib.md_purpose_route_free.argtypes=[C.POINTER(Route)]
lib.md_plan.argtypes=[Strings,Strings,Strings,Strings,Strings,C.POINTER(Spec),Z,Z,Z,Z,C.c_void_p,C.c_void_p,C.POINTER(Plan)]
lib.md_plan_free.argtypes=[C.POINTER(Plan)]
lib.md_recognition_valid.argtypes=[C.POINTER(State),P,C.POINTER(B)]
lib.md_permission.argtypes=[P,Strings,Strings,Strings]
lib.md_nonregression.argtypes=[C.c_void_p,Approval,Ext,Approval,Proof,C.c_void_p,C.POINTER(Env)]
lib.md_superior_evidence.argtypes=[C.c_void_p,C.c_void_p,Approval,Approval,Proof,C.c_void_p,C.POINTER(Env)]
def S(v):
 v=tuple(v); return Strings((P*len(v))(*(x.encode() for x in v)),len(v))
def unpack(s): return tuple(s.items[i].decode() for i in range(s.count))
def spec(x):
 return Spec(x.作用ID.encode(),S(x.入力ノード集合),S(x.出力ノード集合),S(x.目的依存),S(()),S(x.探索.利用先 if x.探索 else ()),S(x.探索.取得ノード if x.探索 else ()),S('状態:'+k for k in x.削除状態),S('残差:'+k for k in x.追加残差),x.契約完全,x.探索 is not None,x.資源負荷)
rng=random.Random(20261221)
nodes=['認識:a','資料:b','成果:c','状態:d','状態:e','仮説:f']; checks=0
for _ in range(500):
 edges=tuple(HDS依存辺(a,b) for a in nodes for b in nodes if a!=b and rng.random()<.17)
 roots=set(rng.sample(nodes,rng.randrange(5)))
 ce=(Edge*len(edges))(*(Edge(e.前提.encode(),e.後続.encode()) for e in edges))
 for up,fn in ((False,下流集合),(True,上流集合)):
  out=Strings();assert lib.md_reachable(S(roots),ce,len(edges),up,C.byref(out))==0
  assert set(unpack(out))==fn(roots,edges);lib.md_set_free(C.byref(out));checks+=1
print('dependency differential:',checks)
checks=0
for base in (False,True):
 for ext in (False,True):
  for proof in (False,True):
   for super_mode in (False,True):
    ba=Approval(lambda x,c:base);ea=Approval(lambda x,c:ext);pr=Proof(lambda a,b,c:proof);run=Ext(lambda c:2);out=Env()
    if super_mode:
     py=HDS証拠優越包絡(1,2,基準承認判定=lambda x:base,拡張承認判定=lambda x:ext,証拠優越証明=lambda a,b:proof)
     rc=lib.md_superior_evidence(1,2,ba,ea,pr,None,C.byref(out))
    else:
     py=HDS非退行包絡(1,基準承認判定=lambda x:base,拡張実行=lambda:2,拡張承認判定=lambda x:ext,拡張採用証明=lambda a,b:proof)
     rc=lib.md_nonregression(1,ba,run,ea,pr,None,C.byref(out))
    assert rc==0
    assert (out.output,out.baseline,out.extension,out.locked,out.adopted,tuple(x.decode() for x in out.reasons[:out.count]))==(py.出力,py.基準結果,py.拡張結果,py.基準固定,py.拡張採用,py.理由)
    checks+=1
print('envelope differential:',checks)
checks=0
for _ in range(300):
 forbidden=tuple(rng.sample(['a','b','c'],rng.randrange(4)));required=tuple(rng.sample(['r','s','t'],rng.randrange(4)));allowed=tuple(rng.sample(['r','s','t'],rng.randrange(4))); action=rng.choice(['a','b','c'])
 py=HDS運用政策(禁止作用=forbidden,許可権限=allowed).許可判定(action,required)
 assert lib.md_permission(action.encode(),S(forbidden),S(required),S(allowed))=={None:0,'方針制約':1,'権限制約':2}[py];checks+=1
print('permission differential:',checks)
checks=0
for _ in range(200):
 doc=HDS資料('D','v1','原文','出所');mem=HDS記憶((doc,))
 ref=doc.出典();old=HDS資料('D','v2','原文','出所').出典()
 refs=[ref,old]
 facts=[]
 for i in range(5):
  deps=tuple(rng.sample([str(k) for k in range(6)],rng.randrange(3)))
  ev=(rng.choice(refs),) if rng.random()<.7 or not deps else ()
  kind=rng.choice([認識区分.確定,認識区分.未観測,認識区分.弱支持])
  facts.append(HDS認識項目(str(i),'item','relation',区分=kind,根拠=ev,依存=deps,検証契約='v1'))
 pending=frozenset('認識:'+str(i) for i in range(5) if rng.random()<.13)
 st=SimpleNamespace(認識辞書=lambda:{x.ID:x for x in facts},記憶=mem,再評価待ち=pending)
 cdocs=(Doc*1)(Doc(doc.ID.encode(),doc.版.encode(),doc.内容署名.encode()))
 cfacts=(Fact*len(facts))(*(Fact(f.ID.encode(),list(認識区分).index(f.区分),(Doc*len(f.根拠))(*(Doc(r.資料ID.encode(),r.版.encode(),r.内容署名.encode()) for r in f.根拠)),len(f.根拠),0,0,S(f.依存),b'v1') for f in facts))
 state=State(cfacts,len(facts),cdocs,1,S(pending))
 for i in range(6):
  ok=B();assert lib.md_recognition_valid(C.byref(state),str(i).encode(),C.byref(ok))==0
  assert ok.value==有効認識(st,str(i));checks+=1
print('recognition validity differential:',checks)
checks=0
def sample(items):return frozenset(x for x in items if rng.random()<.23)
states=['a','b','c'];res=['x','y'];art=['k','l','m']
kindnames=['生成','消費','前処理','探索先','取得予定']
for trial in range(1500):
 ss=[]
 for i in range(rng.randrange(1,8)):
  add=sample(states);rm=sample(states)-add;resolve=sample(res);introduce=sample(res)-resolve
  explore=HDS探索契約('e','unknown',('成果:k',),('状態:b',)) if rng.random()<.12 else None
  ss.append(HDS作用仕様(str(i),入力状態=sample(states),追加状態=add,削除状態=rm,解消残差=resolve,追加残差=introduce,読取成果=tuple(sample(art)),生成成果=tuple(sample(art)),目的依存=tuple('状態:'+x for x in sample(states)),契約完全=rng.choice([True,False]),純粋=explore is not None,探索=explore,資源負荷=rng.randrange(4)))
 initial=sample(states);residual=sample(res);required=sample(states);available=sample(art);reqnodes=sample(art)
 roots=set('状態:'+x for x in required)|set('残差:'+x for x in residual)|set('成果:'+x for x in reqnodes)
 cs=(Spec*len(ss))(*(spec(x) for x in ss))
 route=Route()
 croots=S(roots);assert lib.md_purpose_route(croots,cs,len(ss),C.byref(route))==0
 pyroute=目的経路を構成(roots,ss)
 result=(set(unpack(route.necessary)),unpack(route.related),unpack(route.unknown),unpack(route.unrelated),tuple((x.action.decode(),x.node.decode(),kindnames[x.kind]) for x in route.connections[:route.count]))
 expected=(pyroute.必要ノード,tuple(x.作用ID for x in pyroute.仕様群),pyroute.未構成作用,pyroute.無関係作用,pyroute.接続)
 assert result==expected,(trial,result,expected)
 lib.md_purpose_route_free(C.byref(route))
 depth=rng.randrange(1,8);limit=rng.randrange(1,36);cost=rng.randrange(0,10);out=Plan()
 py=作用列を構成(initial,residual,required,ss,最大深さ=depth,最大状態数=limit,最大資源=cost,可用ノード=frozenset('成果:'+x for x in available),要求ノード=frozenset('成果:'+x for x in reqnodes))
 assert lib.md_plan(S('状態:'+x for x in initial),S('残差:'+x for x in residual),S('状態:'+x for x in required),S('成果:'+x for x in available),S('成果:'+x for x in reqnodes),cs,len(ss),depth,limit,cost,None,None,C.byref(out))==0
 result=unpack(out.actions),out.explored,out.truncated,out.cost
 expected=py.作用列,py.探索状態数,py.打切り,py.予定資源
 assert result==expected,(trial,result,expected,initial,residual,required,available,reqnodes,ss)
 lib.md_plan_free(C.byref(out));checks+=1
print('route and plan differential:',checks,'each')
