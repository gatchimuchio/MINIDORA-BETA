# SPDX-License-Identifier: Apache-2.0
# Differential test only; no Python dependency in the C runtime.
import ctypes as C, dataclasses, enum, hashlib, json, math, random, struct, sys
from minidora.コア.値 import 正規化, 署名, 不変値
lib = C.CDLL(sys.argv[1])
class Text(C.Structure):
    _fields_ = [('data', C.POINTER(C.c_ubyte)), ('size', C.c_size_t)]
class Value(C.Structure): pass
VP=C.POINTER(Value)
class Sequence(C.Structure):
    _fields_=[('items', C.POINTER(VP)),('count', C.c_size_t)]
class Pair(C.Structure):
    _fields_=[('key',VP),('value',VP)]
class Mapping(C.Structure):
    _fields_=[('items',C.POINTER(Pair)),('count',C.c_size_t)]
class Named(C.Structure):
    _fields_=[('name',Text),('value',VP)]
class Field(C.Structure):
    _fields_=[('name',Text),('value',VP),('semantic',C.c_bool)]
class Structure(C.Structure):
    _fields_=[('name',Text),('fields',C.POINTER(Field)),('count',C.c_size_t)]
class Payload(C.Union):
    _fields_=[('boolean',C.c_bool),('real',C.c_double),('text',Text),('sequence',Sequence),
              ('mapping',Mapping),('named',Named),('structure',Structure)]
Value._fields_=[('type',C.c_int),('as_',Payload)]
lib.md_normalize_value.argtypes=[VP,C.POINTER(C.c_void_p)]
lib.md_value_signature.argtypes=[VP,C.c_char_p]
lib.md_immutable_value.argtypes=[VP];lib.md_immutable_value.restype=C.c_bool
lib.md_sha256.argtypes=[C.POINTER(C.c_ubyte),C.c_size_t,C.c_char_p]
c_free=C.CDLL(None).free;c_free.argtypes=[C.c_void_p]
def text(v):
    b=v.encode() if isinstance(v,str) else v
    return Text((C.c_ubyte*len(b))(*b),len(b))
def name(v):
    return text(type(v).__module__+'.'+type(v).__qualname__)
def cv(v):
    if isinstance(v,enum.Enum):return Value(10,Payload(named=Named(name(v),C.pointer(cv(v.value)))))
    if v is None:return Value(0)
    if type(v) is bool:return Value(1,Payload(boolean=v))
    if type(v) is int:return Value(2,Payload(text=text(str(v))))
    if type(v) is float:return Value(3,Payload(real=v))
    if type(v) is str:return Value(4,Payload(text=text(v)))
    if type(v) is bytes:return Value(5,Payload(text=text(v)))
    if isinstance(v,(tuple,list,set,frozenset)):
        a=(VP*len(v))(*(C.pointer(cv(x)) for x in v))
        return Value(6 if isinstance(v,tuple) else 7 if isinstance(v,list) else 8,Payload(sequence=Sequence(a,len(v))))
    if isinstance(v,dict):
        a=(Pair*len(v))(*(Pair(C.pointer(cv(k)),C.pointer(cv(x))) for k,x in v.items()))
        return Value(9,Payload(mapping=Mapping(a,len(v))))
    if callable(getattr(v,'HDS署名値',None)):
        return Value(11,Payload(named=Named(name(v),C.pointer(cv(v.HDS署名値())))))
    if dataclasses.is_dataclass(v):
        fields=dataclasses.fields(v);a=(Field*len(fields))(*(Field(text(f.name),C.pointer(cv(getattr(v,f.name))),f.metadata.get('意味',True)) for f in fields))
        return Value(12,Payload(structure=Structure(name(v),a,len(fields))))
    raise TypeError(type(v))
class Choice(enum.Enum):
    A='選択'
@dataclasses.dataclass
class Sample:
    a: object
    z: object
    hidden: object=dataclasses.field(default=0,metadata={'意味':False})
class Contract:
    def HDS署名値(self):return ('契約',42)
rng=random.Random(20261221)
def scalar():
    k=rng.randrange(7)
    if k==0:return None
    if k==1:return rng.choice([True,False])
    if k==2:return rng.randrange(-(10**80),10**80)
    if k==3:
        while True:
            x=struct.unpack('>d',rng.getrandbits(64).to_bytes(8,'big'))[0]
            if math.isfinite(x):return x
    if k==4:return ''.join(rng.choices(['日','A','\n','\0','"','\\','\u2028','🧪','\x1e',' '],k=rng.randrange(12)))
    if k==5:return rng.randbytes(rng.randrange(10))
    return Choice.A
def value(depth=0):
    if depth>=3 or rng.random()<.45:return scalar()
    k=rng.randrange(6)
    if k==0:return tuple(value(depth+1) for _ in range(rng.randrange(5)))
    if k==1:return [value(depth+1) for _ in range(rng.randrange(5))]
    if k==2:return set(scalar() for _ in range(rng.randrange(5)))
    if k==3:return {scalar():value(depth+1) for _ in range(rng.randrange(5))}
    if k==4:return Sample(value(depth+1),value(depth+1),rng.randrange(1000))
    return Contract()
def run_value_tests():
    checks=0
    for v in [None,True,False,0,-0.0,0.0,5e-324,-5e-324,1.0,2.0,1.7976931348623157e308,'\0','\u2028',Choice.A,Sample(1,'語'),Contract()]+[value() for _ in range(2500)]:
        c=cv(v);out=C.c_void_p();h=C.create_string_buffer(65)
        assert lib.md_normalize_value(C.byref(c),C.byref(out))==0
        actual=C.string_at(out).decode();c_free(out)
        expected=json.dumps(正規化(v),ensure_ascii=False,sort_keys=True,separators=(',',':'),allow_nan=False)
        assert actual==expected,(v,actual,expected)
        assert lib.md_value_signature(C.byref(c),h)==0 and h.value.decode()==署名(v)
        try: 不変値(v);immutable=True
        except TypeError: immutable=False
        assert lib.md_immutable_value(C.byref(c))==immutable
        checks+=1
    print('canonical value / signature / immutable differential:',checks,'each')
    for n in [0,1,55,56,63,64,65,127,128,129]+[rng.randrange(4096) for _ in range(300)]:
        b=rng.randbytes(n);a=(C.c_ubyte*n)(*b);h=C.create_string_buffer(65)
        assert lib.md_sha256(a,n,h)==0 and h.value.decode()==hashlib.sha256(b).hexdigest()
    print('SHA-256 differential: 310')

if __name__ == "__main__":
    run_value_tests()
