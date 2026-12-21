# SPDX-License-Identifier: Apache-2.0
# Direct differential tests against the fixed Python implementation, not saved answers.
import ctypes as C
from dataclasses import replace
from compare_state import cv,lib,VP,normalized,State,Rec,Kind,Memory,Doc,Hyp,Prediction,Observation
from minidora.コア.値 import 正規化,署名
from minidora.統合駆動_v2.意味構成 import 不足を抽出,不足意味構成作用
from minidora.統合駆動_v2.観測 import HDS観測器 as Observer,HDS観測値 as ObsValue,必要観測を構成
from minidora.統合駆動_v2.作用 import 観測作用
class Owned(C.Structure):_fields_=[('value',VP),('owner',C.c_void_p)]
lib.md_owned_value_free.argtypes=[C.POINTER(Owned)]
Callback=C.CFUNCTYPE(C.c_int,VP,VP,C.c_void_p,C.POINTER(VP))
class NativeObserver(C.Structure):
    _fields_=[('id',C.c_char_p),('version',C.c_char_p),('verification_version',C.c_char_p),('method',C.c_char_p),
        ('cost',C.c_size_t),('permissions',C.POINTER(C.c_char_p)),('permission_count',C.c_size_t),
        ('get',Callback),('verify',Callback),('context',C.c_void_p)]
def raw_field(pointer,name):
    fields=pointer.contents.as_.structure
    for i in range(fields.count):
        f=fields.fields[i]
        if C.string_at(f.name.data,f.name.size).decode()==name:return f.value
    raise AssertionError(name)
def remaining(p):
    t=raw_field(p,'残使用回数').contents.as_.text
    return int(C.string_at(t.data,t.size))
def cmp(name,args,types,expected):
    f=getattr(lib,name);f.argtypes=types+[C.POINTER(Owned)];f.restype=C.c_int
    owned=[];ca=[]
    for t,v in zip(types,args):
        if t==VP:
            c=cv(v);owned.append(c);ca.append(C.byref(c))
        else:ca.append(v)
    out=Owned()
    try:
        exp=expected()
    except (ValueError,TypeError):
        assert f(*ca,C.byref(out))!=0 and not out.owner,(name,args)
        return
    rc=f(*ca,C.byref(out))
    try:
        assert rc==0,(name,rc,args,exp)
        actual=normalized(out.value);want=正規化(exp)
        assert actual==want,(name,args,actual,want)
        if name=='md_memory_plan':
            assert remaining(out.value)==exp.残使用回数
        elif name=='md_memory_consume':
            assert remaining(out.value.contents.as_.sequence.items[1])==exp[1].残使用回数
        elif name=='md_observation_action' and args[-1] and exp.記憶更新.計画 is not None:
            assert remaining(raw_field(raw_field(out.value,'記憶更新'),'計画'))==exp.記憶更新.計画.残使用回数
    finally:lib.md_owned_value_free(C.byref(out))
def one(name,args,expected):cmp(name,args,[VP]*len(args),expected)
candidate=[f'{a}の{b}{ending}' for a in ('装置','設備 A','  主語😀','対象の別名','対象、他','A\nB','同じ')
        for b in ('状態','電圧値','  出力  ','関係の種類','同じ')
        for ending in ('が不明','が未観測です。','は判明していないである','を調べてください！','を確認してください','は不明かもしれない','を表示','が不明であるただし')]
candidate+=['','   ','　対象の値が不明\n','あ'*120+'の'+'い'*120+'が不明','あ'*121+'の値が不明',
           '😀'*120+'の値が不明','\u2003装置の状態が未確認\u3000','対象の関係が不明！?','対象の関係は不明。\n','対象の関係を教えてほしい']
for s in candidate:one('md_shortage_extract',(s,),lambda:不足を抽出(s))
for i,s in enumerate(candidate[::5]):
    if not s.strip():continue
    state=State(残差=frozenset({s,'他の属性を確認'}))
    action=不足意味構成作用()
    for e in (False,True):
        cmp('md_shortage_action',(state,e),[VP,C.c_bool],lambda:action.実行(state) if e else action.機会(state))
print('P14 shortage extraction:',len(candidate),'inputs; generation and opportunity sampled')
for i in range(160):
    rec=(Rec('r','装置','出力',区分=Kind.未観測),Rec('r2','装置','入力',区分=Kind.失効 if i%2 else Kind.暫定))
    h=(Hyp('h1','仮説1',(Prediction('r2',1),),排他群='g'),Hyp('h2','仮説2',(Prediction('r2',2),),区分=Kind.棄却 if i%3==0 else Kind.暫定,排他群='g'))
    requested=frozenset({'r'} if i%2 else {'r2','unknown'})
    existing=(Observation('q','装置','状態'),) if i%5 else ()
    cap=1+i%4
    cmp('md_observation_requests',(rec,requested,h,existing,cap),[VP,VP,VP,VP,C.c_size_t],lambda:必要観測を構成(rec,requested,h,existing,最大件数=cap))
print('P14 observation request construction: 160 sets')
words=('Straße','ΟΣ','β','K','İ','ﬃ','ＡＢＣ','知識','Ꭰ','ı','ძ')
docs=tuple(Doc('d%d'%i,'v1','本文'+w,'出所',語彙=(w,)) for i,w in enumerate(words))
m=Memory(docs)
for i,w in enumerate(words):
    for term in (w,w.casefold(),w.upper(),w.lower(),'none'):
        p=m.計画する('q',(term,),'e',3)
        cmp('md_memory_plan',(m,'q',(term,),'e',3),[VP,VP,VP,VP,C.c_size_t],lambda:p)
        one('md_memory_consume',(p,m,'q','e'),lambda:p.消費('q',m,'e'))
        one('md_memory_consume',(replace(p,残使用回数=0),m,'q','e'),lambda:replace(p,残使用回数=0).消費('q',m,'e'))
    new=replace(docs[i],版='v2',本文='new')
    one('md_memory_update',(m,(new,)),lambda:m.更新((new,)))
    wrong=replace(docs[i],本文='swapped')
    one('md_memory_update',(m,(wrong,)),lambda:m.更新((wrong,)))
print('P15 memory: 55 Unicode plans, consume and expired-plan rejection; 22 version updates')
for case in range(96):
    q=Observation('r','装置','電圧',範囲='A',時点='T',語群=('電圧',),解消残差=('残差',))
    state=State(認識=(Rec('r','装置','電圧',改訂=case%5,範囲='A',時点='T'),),残差=frozenset({'残差'}))
    d1=Doc('d1','v1','raw1','source',語彙=('電圧',));d2=Doc('d2','v1','raw2','source')
    v1=ObsValue(case%7,(d1.出典(),),'装置','電圧','A' if case%3 else 'B','T',資料群=(d1,))
    v2=ObsValue(case%7+(case%2),(d2.出典(),),'装置','電圧','A','T',資料群=(d2,) if case%5 else ())
    response=(v1,v2) if case%4 else v1
    verify=case%6!=0
    oracle=Observer('calc',lambda q,s:response,lambda q,v:verify,手段='計算',資源負荷=2,必要権限=('read',))
    co=cv(response);cvfy=cv(verify)
    @Callback
    def get(s,r,ctx,out):out[0]=C.pointer(co);return 0
    @Callback
    def check(q,v,ctx,out):out[0]=C.pointer(cvfy);return 0
    rights=(C.c_char_p*1)(b'read');native=NativeObserver(b'calc',b'v1',b'v1','計算'.encode(),2,rights,1,get,check,None)
    a=観測作用(q,oracle)
    for e in (False,True):
        cmp('md_observation_action',(state,q,C.byref(native),3,e),[VP,VP,C.POINTER(NativeObserver),C.c_size_t,C.c_bool],lambda:a.実行(state) if e else a.機会(state))
print('P15 observation: 96 opportunity/result pairs spanning unique, conflicting, scope mismatch, rejected and missing source')
from minidora.統合駆動_v2.検証 import HDS草案 as Draft,HDS検証器 as Verifier
from minidora.統合駆動_v2.作用 import 草案検証作用
from minidora.統合駆動_v2.自動記憶 import 原資料を圧縮,自動記憶圧縮作用
class NativeVerifier(C.Structure):
    _fields_=[('id',C.c_char_p),('version',C.c_char_p),('verify',Callback),('context',C.c_void_p)]
for i in range(60):
    s=State(要求状態=frozenset({'done'}))
    d=Draft('draft',(('result',i),),('v','w'),依存署名=(('状態:ready',s.ノード署名('状態:ready') if i%4 else 'stale'),),追加状態=frozenset({'done'}))
    s=replace(s,草案=(d,))
    good=cv(i%3!=0);other=cv(True)
    @Callback
    def v(sc,t,ctx,out):out[0]=C.pointer(good);return 0
    @Callback
    def w(sc,t,ctx,out):out[0]=C.pointer(other);return 0
    natives=(NativeVerifier*2)(NativeVerifier(b'v',b'1',v,None),NativeVerifier(b'w',b'2',w,None))
    py=(Verifier('v',lambda sc,t:i%3!=0,'1'),Verifier('w',lambda sc,t:True,'2'))
    n=1 if i%5==0 else 2
    action=草案検証作用('draft',py[:n])
    for e in (False,True):
        cmp('md_draft_action',(s,'draft',natives,n,e),[VP,VP,C.POINTER(NativeVerifier),C.c_size_t,C.c_bool],lambda:action.実行(s) if e else action.機会(s))
print('P16 draft validation: 60 opportunity/result pairs')
for i in range(80):
    d=Doc('d','v1',('A😀の値。条件の場合。\n\nBの状態！ただし未確定？'+('長い'*i)+'。')*(1+i%3),'source')
    terms=('値','状態') if i%2 else ('条件',)
    max_len=32+i
    cmp('md_compress_document',(d,terms,max_len),[VP,VP,C.c_size_t],lambda:原資料を圧縮(d,terms,最大文字数=max_len))
    s=State(目的=('値',),記憶=Memory((d,)))
    action=自動記憶圧縮作用(16,max_len)
    for e in (False,True):
        cmp('md_compression_action',(s,16,max_len,e),[VP,C.c_size_t,C.c_size_t,C.c_bool],lambda:action.実行(s) if e else action.機会(s))
print('P16 compression: 80 document and opportunity/result pairs')
