#include "special_wasm.h"
#include "../common/json.h"

#include <float.h>
#include <math.h>
#include <stdlib.h>
#include <string.h>

_Static_assert(sizeof(float)==4 && sizeof(double)==8 && FLT_RADIX==2 &&
               FLT_MANT_DIG==24 && DBL_MANT_DIG==53,
               "WASM requires binary32 and binary64 host values");
_Static_assert(sizeof(uintptr_t)<=sizeof(uint64_t),
               "WASM externref API stores pointer values in 64 bits");

enum {
    TYPE_I32=0x7f, TYPE_I64=0x7e, TYPE_F32=0x7d, TYPE_F64=0x7c,
    TYPE_NONNULL_EXTERNREF=0x01, TYPE_NONNULL_FUNCREF=0x02,
    TYPE_BLOCK_VOID=0x40, TYPE_EXTERNREF=0x6f, TYPE_FUNCREF=0x70,
    TYPE_LIMIT=64, FUNCTION_LIMIT=128, GLOBAL_LIMIT=64, EXPORT_LIMIT=64,
    TABLE_COUNT_LIMIT=64,
    DATA_LIMIT=64, ELEMENT_LIMIT=64, TABLE_LIMIT=1024,
    TRUNC_SAT_LAST=7, BULK_MEMORY_INIT=8, BULK_DATA_DROP=9,
    BULK_MEMORY_COPY=10, BULK_MEMORY_FILL=11, BULK_TABLE_INIT=12,
    BULK_ELEMENT_DROP=13, BULK_TABLE_COPY=14, BULK_TABLE_GROW=15,
    BULK_TABLE_SIZE=16, BULK_TABLE_FILL=17,
    LOCAL_LIMIT=256, STACK_LIMIT=512, CONTROL_LIMIT=128,
    CALL_LIMIT=32, PAGE_LIMIT=128, PAGE_BYTES=65536, IOV_LIMIT=1024
};
#define WASM_REF_NULL ((uint64_t)UINTPTR_MAX)

typedef struct { const uint8_t *data; size_t size; } Slice;
typedef struct { const uint8_t *p, *end; MdWasmStatus status; } Cursor;
static uint64_t load_le(const uint8_t *p, unsigned n);
typedef struct {
    uint8_t parameters[MD_WASM_ARGUMENT_LIMIT], result, count;
} Signature;
typedef enum {
    NO_IMPORT, FD_READ, FD_WRITE, PATH_OPEN, FD_CLOSE, PROC_EXIT,
    ARGS_SIZES_GET, ENVIRON_SIZES_GET, ARGS_GET, ENVIRON_GET,
    FD_PRESTAT_GET, FD_PRESTAT_DIR_NAME, FD_FDSTAT_GET, FD_FILESTAT_GET,
    PATH_FILESTAT_GET, FD_SEEK, FD_TELL, FD_FDSTAT_SET_FLAGS, FD_SYNC, FD_DATASYNC
} Import;
typedef struct { uint32_t type; Import host; Slice body; } Function;
typedef struct {
    uint8_t type;
    bool mutable;
    uint64_t bits;
} Global;
typedef struct { Slice name; uint32_t index; uint8_t kind; } Export;
typedef struct { uint32_t offset; Slice source; bool passive; } Data;
typedef struct { size_t bytes; uint32_t count; uint8_t type; bool expressions, passive; } Element;
typedef struct { uint32_t offset, initial_size, maximum; uint8_t type; } Table;
typedef struct {
    Signature types[TYPE_LIMIT];
    Function functions[FUNCTION_LIMIT];
    Global globals[GLOBAL_LIMIT];
    Export exports[EXPORT_LIMIT];
    Data segments[DATA_LIMIT];
    Element elements[ELEMENT_LIMIT];
    Table tables[TABLE_COUNT_LIMIT];
    uintptr_t table_entries[TABLE_LIMIT];
    uint32_t table_capacity;
    uint32_t declared_functions[(FUNCTION_LIMIT+31u)/32u];
    size_t type_count, function_count, import_count, global_count, export_count;
    size_t segment_count, element_count, table_count;
    uint32_t pages, max_pages, start_function, data_count;
    const uint8_t *binary;
    size_t binary_length;
    bool memory, has_start, has_data_count;
} Module;

static uint8_t byte(Cursor *c)
{
    if (c->p==c->end) {
        c->status=MD_WASM_INVALID;
        return 0;
    }
    return *c->p++;
}

static Slice take(Cursor *c, size_t n)
{
    if (n>(size_t)(c->end-c->p)) {
        c->status=MD_WASM_INVALID;
        return (Slice){0};
    }
    Slice result={c->p,n};
    c->p+=n;
    return result;
}

/* Accept the standard width-bounded unsigned and signed LEB128 encodings. */
static uint64_t leb(Cursor *c, unsigned width, bool is_signed)
{
    uint64_t value=0;
    for (unsigned shift=0; shift<width; shift+=7) {
        uint8_t raw=byte(c);
        if (c->status!=MD_WASM_OK) return 0;
        unsigned remaining=width-shift;
        unsigned count=remaining<7 ? remaining : 7;
        uint8_t mask=(uint8_t)((1u<<count)-1u);
        bool negative=is_signed && (raw&(1u<<(count-1u)))!=0;
        uint8_t upper=(uint8_t)(raw&(0x7fu^mask));
        if (upper!=(negative ? (uint8_t)(0x7fu^mask) : 0u)) break;
        value|=(uint64_t)(raw&mask)<<shift;
        if (!(raw&0x80u)) {
            unsigned used=shift+count;
            if (negative && used<64) value|=UINT64_MAX<<used;
            return value;
        }
    }
    c->status=MD_WASM_INVALID;
    return 0;
}

static uint32_t u32(Cursor *c)
{
    return (uint32_t)leb(c,32,false);
}

static Slice vector(Cursor *c)
{
    uint32_t n=u32(c);
    return c->status==MD_WASM_OK ? take(c,n) : (Slice){0};
}

static Slice name(Cursor *c)
{
    Slice value=vector(c);
    if (c->status==MD_WASM_OK && !md_utf8_valid((const char *)value.data,value.size))
        c->status=MD_WASM_INVALID;
    return value;
}

static bool literal(Slice s, const char *text)
{
    return s.size==strlen(text) && (s.size==0 || memcmp(s.data,text,s.size)==0);
}

static bool same(Slice a, Slice b)
{
    return a.size==b.size && (!a.size || memcmp(a.data,b.data,a.size)==0);
}

static bool reference_type(uint8_t type)
{
    return type==TYPE_EXTERNREF || type==TYPE_FUNCREF ||
           type==TYPE_NONNULL_EXTERNREF || type==TYPE_NONNULL_FUNCREF;
}

static bool nullable_reference_type(uint8_t type)
{
    return type==TYPE_EXTERNREF || type==TYPE_FUNCREF;
}

static bool function_reference_type(uint8_t type)
{
    return type==TYPE_FUNCREF || type==TYPE_NONNULL_FUNCREF;
}

static uint8_t nonnull_reference_type(uint8_t type)
{
    return type==TYPE_FUNCREF ? TYPE_NONNULL_FUNCREF :
           type==TYPE_EXTERNREF ? TYPE_NONNULL_EXTERNREF : type;
}

static uint8_t heap_reference_type(uint64_t heap,bool nullable)
{
    if (heap==(uint64_t)(int64_t)-16) return nullable ? TYPE_FUNCREF : TYPE_NONNULL_FUNCREF;
    if (heap==(uint64_t)(int64_t)-17) return nullable ? TYPE_EXTERNREF : TYPE_NONNULL_EXTERNREF;
    return 0;
}

static bool type_compatible(uint8_t wanted,uint8_t actual)
{
    return !wanted || !actual || wanted==actual ||
           (wanted==TYPE_FUNCREF && actual==TYPE_NONNULL_FUNCREF) ||
           (wanted==TYPE_EXTERNREF && actual==TYPE_NONNULL_EXTERNREF);
}

static bool value_type(uint8_t type)
{
    return type==TYPE_I32 || type==TYPE_I64 || type==TYPE_F32 ||
           type==TYPE_F64 || reference_type(type);
}

static bool number_type(uint8_t type)
{
    return type==TYPE_I32 || type==TYPE_I64 || type==TYPE_F32 || type==TYPE_F64;
}

static uint8_t type(Cursor *c)
{
    uint8_t value=byte(c);
    if (value==0x63 || value==0x64) {
        uint64_t heap=leb(c,33,true);
        if (c->status!=MD_WASM_OK) return 0;
        uint8_t reference=heap_reference_type(heap,value==0x63);
        if (reference) return reference;
        c->status=MD_WASM_UNSUPPORTED;
        return 0;
    }
    if (c->status==MD_WASM_OK &&
        !(number_type(value) || value==TYPE_EXTERNREF || value==TYPE_FUNCREF))
        c->status=MD_WASM_UNSUPPORTED;
    return value;
}

static bool limited_count(Cursor *c, uint32_t n, size_t maximum)
{
    if (c->status!=MD_WASM_OK) return false;
    if (n<=maximum) return true;
    c->status=MD_WASM_LIMIT;
    return false;
}

static void type_section(Cursor *c, Module *m, uint32_t n)
{
    if (!limited_count(c,n,TYPE_LIMIT)) return;
    for (size_t i=0; i<n && c->status==MD_WASM_OK; ++i) {
        if (byte(c)!=0x60) {
            c->status=MD_WASM_INVALID;
            return;
        }
        Signature *sig=&m->types[i];
        uint32_t args=u32(c);
        if (!limited_count(c,args,MD_WASM_ARGUMENT_LIMIT)) return;
        sig->count=(uint8_t)args;
        for (size_t a=0; a<args && c->status==MD_WASM_OK; ++a) sig->parameters[a]=type(c);
        uint32_t results=u32(c);
        if (!limited_count(c,results,1)) return;
        if (results) sig->result=type(c);
    }
    m->type_count=n;
}

static Import match_import(Slice field, const Signature *sig)
{
    static const struct {
        const char *name, *parameters;
        Import id;
        bool return_value;
    } available[]={
        { "fd_read","iiii",FD_READ,true }, {"fd_write","iiii",FD_WRITE,true},
        { "path_open","iiiiijjii",PATH_OPEN,true }, {"fd_close","i",FD_CLOSE,true},
        { "proc_exit","i",PROC_EXIT,false }, {"args_sizes_get","ii",ARGS_SIZES_GET,true},
        { "environ_sizes_get","ii",ENVIRON_SIZES_GET,true }, {"args_get","ii",ARGS_GET,true},
        { "environ_get","ii",ENVIRON_GET,true }, {"fd_prestat_get","ii",FD_PRESTAT_GET,true},
        { "fd_prestat_dir_name","iii",FD_PRESTAT_DIR_NAME,true },
        { "fd_fdstat_get","ii",FD_FDSTAT_GET,true },
        { "fd_filestat_get","ii",FD_FILESTAT_GET,true },
        { "path_filestat_get","iiiii",PATH_FILESTAT_GET,true },
        { "fd_seek","ijii",FD_SEEK,true }, {"fd_tell","ii",FD_TELL,true},
        { "fd_fdstat_set_flags","ii",FD_FDSTAT_SET_FLAGS,true },
        { "fd_sync","i",FD_SYNC,true }, {"fd_datasync","i",FD_DATASYNC,true}
    };
    for (size_t i=0; i<sizeof available/sizeof available[0]; ++i) {
        if (!literal(field,available[i].name)) continue;
        size_t count=strlen(available[i].parameters);
        if (sig->count<count || sig->result!=(available[i].return_value ? TYPE_I32 : 0))
            return NO_IMPORT;
        /* Legacy JS bindings ignored additional integer arguments. No binding
           here observes anything beyond its documented argument prefix. */
        for (size_t j=0; j<count; ++j)
            if (sig->parameters[j]!=(available[i].parameters[j]=='i' ? TYPE_I32 : TYPE_I64))
                return NO_IMPORT;
        return available[i].id;
    }
    return NO_IMPORT;
}

static void import_section(Cursor *c, Module *m, uint32_t n)
{
    if (!limited_count(c,n,FUNCTION_LIMIT)) return;
    for (size_t i=0; i<n && c->status==MD_WASM_OK; ++i) {
        Slice ns=name(c), field=name(c);
        uint8_t kind=byte(c);
        if (!literal(ns,"wasi_snapshot_preview1") || kind!=0) {
            if (c->status==MD_WASM_OK) c->status=MD_WASM_UNSUPPORTED;
            return;
        }
        uint32_t index=u32(c);
        if (c->status!=MD_WASM_OK || index>=m->type_count) {
            c->status=MD_WASM_INVALID;
            return;
        }
        Import host=match_import(field,&m->types[index]);
        if (host==NO_IMPORT) {
            c->status=MD_WASM_UNSUPPORTED;
            return;
        }
        m->functions[i]=(Function){ .type=index,.host=host };
    }
    m->function_count=m->import_count=n;
}

static void function_section(Cursor *c, Module *m, uint32_t n)
{
    if (!limited_count(c,n,FUNCTION_LIMIT-m->import_count)) return;
    for (size_t i=0; i<n && c->status==MD_WASM_OK; ++i) {
        uint32_t index=u32(c);
        if (index>=m->type_count) {
            c->status=MD_WASM_INVALID;
            return;
        }
        m->functions[m->function_count++].type=index;
    }
}

static void memory_section(Cursor *c, Module *m, uint32_t n)
{
    if (n==0) return;
    if (n!=1 || byte(c)!=1) {
        if (c->status==MD_WASM_OK) c->status=MD_WASM_UNSUPPORTED;
        return;
    }
    uint32_t start=u32(c), max=u32(c);
    if (start>max) c->status=MD_WASM_INVALID;
    if (!limited_count(c,max,PAGE_LIMIT)) return;
    m->memory=true;
    m->pages=start;
    m->max_pages=max;
}

static void table_section(Cursor *c, Module *m, uint32_t n)
{
    if (!n) return;
    if (!limited_count(c,n,TABLE_COUNT_LIMIT)) return;
    for (size_t i=0; i<n && c->status==MD_WASM_OK; ++i) {
        uint8_t ref_type=type(c);
        if (c->status!=MD_WASM_OK) return;
        if (!reference_type(ref_type)) {
            c->status=MD_WASM_UNSUPPORTED;
            return;
        }
        uint32_t flags=u32(c);
        if (flags>1) {c->status=MD_WASM_UNSUPPORTED;return;}
        uint32_t minimum=u32(c), declared_maximum=flags ? u32(c) : UINT32_MAX;
        if (c->status!=MD_WASM_OK) return;
        if (minimum>declared_maximum) {c->status=MD_WASM_INVALID;return;}
        if (minimum>TABLE_LIMIT-m->table_capacity) {c->status=MD_WASM_LIMIT;return;}
        uint32_t maximum=declared_maximum<TABLE_LIMIT ? declared_maximum : TABLE_LIMIT;
        if (maximum<minimum) {c->status=MD_WASM_LIMIT;return;}
        uint32_t offset=m->table_capacity;
        m->tables[m->table_count++]=(Table){offset,minimum,maximum,ref_type};
        for (uint32_t j=0; j<minimum; ++j) m->table_entries[offset+j]=WASM_REF_NULL;
        m->table_capacity+=minimum;
    }
}

static uint64_t initializer(Cursor *c, uint8_t wanted)
{
    uint8_t op=byte(c);
    if (c->status!=MD_WASM_OK) return 0;
    uint64_t value;
    if (reference_type(wanted)) {
        if (op==0xd0) {
            uint64_t heap=leb(c,33,true);
            if (c->status!=MD_WASM_OK) return 0;
            if (!nullable_reference_type(wanted) || heap_reference_type(heap,true)!=wanted) {
                c->status=MD_WASM_UNSUPPORTED;
                return 0;
            }
            value=WASM_REF_NULL;
        } else if (function_reference_type(wanted) && op==0xd2) value=u32(c);
        else {c->status=MD_WASM_UNSUPPORTED;return 0;}
        if (c->status!=MD_WASM_OK) return 0;
        if (byte(c)!=0x0b) c->status=MD_WASM_INVALID;
        return value;
    }
    uint8_t expected=wanted==TYPE_I32 ? 0x41 : wanted==TYPE_I64 ? 0x42 :
                     wanted==TYPE_F32 ? 0x43 : wanted==TYPE_F64 ? 0x44 : 0;
    if (!expected || op!=expected) {
        c->status=MD_WASM_UNSUPPORTED;
        return 0;
    }
    if (wanted==TYPE_F32 || wanted==TYPE_F64) {
        unsigned bytes=wanted==TYPE_F32 ? 4u : 8u;
        Slice raw=take(c,bytes);
        if (c->status!=MD_WASM_OK) return 0;
        value=load_le(raw.data,bytes);
    } else value=leb(c,wanted==TYPE_I32 ? 32u : 64u,true);
    if (byte(c)!=0x0b) c->status=MD_WASM_INVALID;
    return wanted==TYPE_I32 || wanted==TYPE_F32 ? (uint32_t)value : value;
}

static uint64_t element_value(Cursor *c, uint8_t ref_type, bool expressions)
{
    return expressions ? initializer(c,ref_type) : u32(c);
}

static void global_section(Cursor *c, Module *m, uint32_t n)
{
    if (!limited_count(c,n,GLOBAL_LIMIT)) return;
    for (size_t i=0; i<n && c->status==MD_WASM_OK; ++i) {
        uint8_t kind=type(c), mut=byte(c);
        if (mut>1) c->status=MD_WASM_INVALID;
        if (c->status!=MD_WASM_OK) return;
        uint64_t initial=initializer(c,kind);
        if (function_reference_type(kind) && initial!=WASM_REF_NULL && initial>=m->function_count) {
            c->status=MD_WASM_INVALID;
            return;
        }
        m->globals[i]=(Global){ kind,mut!=0,initial };
    }
    m->global_count=n;
}

static void export_section(Cursor *c, Module *m, uint32_t n)
{
    if (!limited_count(c,n,EXPORT_LIMIT)) return;
    for (size_t i=0; i<n && c->status==MD_WASM_OK; ++i) {
        Export e={0};
        e.name=name(c);
        e.kind=byte(c);
        e.index=u32(c);
        bool valid;
        switch (e.kind) {
            case 0: valid=e.index<m->function_count; break;
            case 1: valid=e.index<m->table_count; break;
            case 2: valid=m->memory && e.index==0; break;
            case 3: valid=e.index<m->global_count; break;
            default: valid=false; break;
        }
        for (size_t j=0; j<i; ++j)
            if (same(e.name,m->exports[j].name)) valid=false;
        if (!valid) c->status=MD_WASM_INVALID;
        m->exports[i]=e;
    }
    m->export_count=n;
}

static void element_section(Cursor *c, Module *m, uint32_t n)
{
    if (!limited_count(c,n,ELEMENT_LIMIT)) return;
    for (size_t i=0; i<n && c->status==MD_WASM_OK; ++i) {
        uint32_t flags=u32(c), table=0, offset=0;
        bool active=flags==0 || flags==2 || flags==4 || flags==6;
        bool expressions=flags>=4 && flags<=7;
        if (flags>7) {c->status=MD_WASM_UNSUPPORTED;return;}
        if (flags==2 || flags==6) table=u32(c);
        if (c->status!=MD_WASM_OK) return;
        if (active) {
            if (table>=m->table_count) {c->status=MD_WASM_INVALID;return;}
            offset=(uint32_t)initializer(c,TYPE_I32);
        }
        uint8_t ref_type=TYPE_FUNCREF;
        if (expressions && flags!=4) {
            ref_type=type(c);
            if (c->status!=MD_WASM_OK) return;
        } else if (!expressions && flags!=0 && byte(c)!=0) {
            c->status=MD_WASM_UNSUPPORTED;
            return;
        }
        if (!reference_type(ref_type) ||
            (active && !type_compatible(m->tables[table].type,ref_type))) {
            c->status=MD_WASM_INVALID;
            return;
        }
        uint32_t count=u32(c);
        if (c->status!=MD_WASM_OK) return;
        if (active && (offset>m->tables[table].initial_size ||
                       count>m->tables[table].initial_size-offset)) {
            c->status=MD_WASM_INVALID;
            return;
        }
        size_t bytes=(size_t)(c->p-m->binary);
        bool passive=flags==1 || flags==5;
        m->elements[i]=(Element){bytes,count,ref_type,expressions,passive};
        for (size_t j=0; j<count; ++j) {
            uint64_t reference=element_value(c,ref_type,expressions);
            if (c->status!=MD_WASM_OK) return;
            if (function_reference_type(ref_type) &&
                ((!expressions || reference!=WASM_REF_NULL) && reference>=m->function_count)) {
                c->status=MD_WASM_INVALID;
                return;
            }
            if (function_reference_type(ref_type) && reference!=WASM_REF_NULL)
                m->declared_functions[reference>>5]|=UINT32_C(1)<<(reference&31u);
            if (active) m->table_entries[m->tables[table].offset+offset+j]=reference;
        }
    }
    m->element_count=n;
}

static bool function_declared(const Module *m, uint32_t function)
{
    return function<m->function_count &&
           (m->declared_functions[function>>5]&(UINT32_C(1)<<(function&31u)))!=0;
}

static bool function_reference_valid(const Module *m, uint64_t reference)
{
    return reference==WASM_REF_NULL ||
           (reference<=UINT32_MAX && function_declared(m,(uint32_t)reference));
}

static bool table_reference_valid(const Module *m,uint32_t table,uint64_t reference)
{
    if (table>=m->table_count) return false;
    uint8_t type=m->tables[table].type;
    bool valid=function_reference_type(type) ? function_reference_valid(m,reference) :
                reference==WASM_REF_NULL || reference<=(uint64_t)UINTPTR_MAX;
    return valid && (nullable_reference_type(type) || reference!=WASM_REF_NULL);
}

static void code_section(Cursor *c, Module *m, uint32_t n)
{
    if (n!=m->function_count-m->import_count) {
        c->status=MD_WASM_INVALID;
        return;
    }
    for (size_t i=0; i<n && c->status==MD_WASM_OK; ++i)
        m->functions[m->import_count+i].body=vector(c);
}

static void data_section(Cursor *c, Module *m, uint32_t n)
{
    if (!limited_count(c,n,DATA_LIMIT)) return;
    for (size_t i=0; i<n && c->status==MD_WASM_OK; ++i) {
        uint32_t flags=u32(c), memory=0, offset=0;
        bool passive=flags==1;
        if (flags==0 || flags==2) {
            if (flags==2) memory=u32(c);
            if (c->status!=MD_WASM_OK) return;
            if (memory) {c->status=MD_WASM_UNSUPPORTED;return;}
            if (!m->memory) {c->status=MD_WASM_INVALID;return;}
            offset=(uint32_t)initializer(c,TYPE_I32);
        } else if (!passive) {
            c->status=MD_WASM_UNSUPPORTED;
            return;
        }
        Slice source=vector(c);
        if (c->status!=MD_WASM_OK) return;
        m->segments[i]=(Data){offset,source,passive};
    }
    m->segment_count=n;
}

static void start_section(Cursor *c, Module *m)
{
    uint32_t function=u32(c);
    if (c->status!=MD_WASM_OK) return;
    if (function>=m->function_count) {c->status=MD_WASM_INVALID;return;}
    const Signature *signature=&m->types[m->functions[function].type];
    if (signature->count || signature->result) {c->status=MD_WASM_INVALID;return;}
    m->start_function=function;
    m->has_start=true;
}

static uint8_t section_order(uint8_t id)
{
    return id==12 ? 10 : id==10 ? 11 : id==11 ? 12 : id;
}

static void data_count_section(Cursor *c, Module *m)
{
    uint32_t count=u32(c);
    if (c->status!=MD_WASM_OK) return;
    if (count>DATA_LIMIT) {c->status=MD_WASM_LIMIT;return;}
    m->data_count=count;
    m->has_data_count=true;
}

static MdWasmStatus parse_module(const uint8_t *bytes, size_t length, Module *m)
{
    static const uint8_t header[]={0,0x61,0x73,0x6d,1,0,0,0};
    if (!bytes || length<sizeof header || memcmp(bytes,header,sizeof header))
        return MD_WASM_INVALID;
    if (length>MD_WASM_BYTE_LIMIT) return MD_WASM_LIMIT;
    m->binary=bytes;
    m->binary_length=length;
    Cursor reader={bytes+sizeof header,bytes+length,MD_WASM_OK};
    uint8_t previous=0;
    while (reader.p<reader.end) {
        uint8_t id=byte(&reader);
        if (id>12) return MD_WASM_UNSUPPORTED;
        Slice body=vector(&reader);
        if (reader.status!=MD_WASM_OK) return reader.status;
        Cursor section={body.data,body.data+body.size,MD_WASM_OK};
        if (id==0) {
            (void)name(&section);
            if (section.status!=MD_WASM_OK) return section.status;
            continue;
        }
        uint8_t order=section_order(id);
        if (order<=previous) return MD_WASM_INVALID;
        previous=order;
        if (id==8) {
            start_section(&section,m);
            if (section.status!=MD_WASM_OK) return section.status;
            if (section.p!=section.end) return MD_WASM_INVALID;
            continue;
        }
        if (id==12) {
            data_count_section(&section,m);
            if (section.status!=MD_WASM_OK) return section.status;
            if (section.p!=section.end) return MD_WASM_INVALID;
            continue;
        }
        uint32_t n=u32(&section);
        if (section.status!=MD_WASM_OK) return section.status;
        switch (id) {
            case 1: type_section(&section,m,n); break;
            case 2: import_section(&section,m,n); break;
            case 3: function_section(&section,m,n); break;
            case 4: table_section(&section,m,n); break;
            case 9: element_section(&section,m,n); break;
            case 5: memory_section(&section,m,n); break;
            case 6: global_section(&section,m,n); break;
            case 7: export_section(&section,m,n); break;
            case 10: code_section(&section,m,n); break;
            case 11: data_section(&section,m,n); break;
            default: return MD_WASM_UNSUPPORTED;
        }
        if (section.status!=MD_WASM_OK) return section.status;
        if (section.p!=section.end) return MD_WASM_INVALID;
    }
    if (m->has_data_count && m->data_count!=m->segment_count) return MD_WASM_INVALID;
    for (size_t i=0; i<m->table_count; ++i)
        if (!nullable_reference_type(m->tables[i].type))
            for (uint32_t j=0; j<m->tables[i].initial_size; ++j)
                if (m->table_entries[m->tables[i].offset+j]==WASM_REF_NULL) return MD_WASM_INVALID;
    for (size_t i=0; i<m->global_count; ++i) {
        Global global=m->globals[i];
        if (function_reference_type(global.type) && global.bits!=WASM_REF_NULL &&
            !function_declared(m,(uint32_t)global.bits)) return MD_WASM_INVALID;
    }
    for (size_t i=m->import_count; i<m->function_count; ++i)
        if (!m->functions[i].body.size) return MD_WASM_INVALID;
    return MD_WASM_OK;
}

typedef struct {
    uint8_t opcode, result;
    uint32_t index, alternate, end;
    uint64_t value;
} Instruction;
typedef struct {
    uint32_t first, end;
    size_t locals;
    uint32_t reference_locals[(LOCAL_LIMIT+31u)/32u];
} FunctionCode;
typedef struct {
    Module module;
    Instruction *instructions;
    FunctionCode ranges[FUNCTION_LIMIT];
    size_t used, capacity;
} Program;
typedef struct {
    uint8_t opcode, result;
    bool unreachable;
    size_t base;
    uint32_t begin, alternate;
} Control;
typedef struct {
    Control control[CONTROL_LIMIT];
    uint8_t stack[STACK_LIMIT], locals[LOCAL_LIMIT];
    size_t levels, depth, local_count;
} Validation;

static Control *active(Validation *v)
{
    return &v->control[v->levels-1];
}

static bool check_pop(Validation *v, uint8_t wanted, uint8_t *actual)
{
    Control *ctrl=active(v);
    uint8_t kind=0;
    if (v->depth==ctrl->base) {
        if (!ctrl->unreachable) return false;
    } else kind=v->stack[--v->depth];
    if (!type_compatible(wanted,kind)) return false;
    if (actual) *actual=kind;
    return true;
}

static bool check_push(Validation *v, uint8_t kind)
{
    if (v->depth==STACK_LIMIT) return false;
    v->stack[v->depth++]=kind;
    return true;
}

static void make_unreachable(Validation *v)
{
    v->depth=active(v)->base;
    active(v)->unreachable=true;
}

static bool check_end(Validation *v)
{
    uint8_t result=active(v)->result;
    return (!result || check_pop(v,result,NULL)) && v->depth==active(v)->base;
}

static bool enter(Validation *v, uint8_t opcode, uint8_t result, uint32_t index)
{
    if (v->levels==CONTROL_LIMIT) return false;
    v->control[v->levels++]=(Control){opcode,result,false,v->depth,index,UINT32_MAX};
    return true;
}

static bool check_arguments(Validation *v, const Signature *signature)
{
    for (size_t i=signature->count; i>0; --i)
        if (!check_pop(v,signature->parameters[i-1],NULL)) return false;
    return !signature->result || check_push(v,signature->result);
}

static bool same_signature(const Signature *left, const Signature *right)
{
    return left->count==right->count && left->result==right->result &&
           !memcmp(left->parameters,right->parameters,left->count);
}

typedef struct { uint8_t type, bytes; bool sign, store; } MemoryOp;

static MemoryOp memory_operation(uint8_t op)
{
    static const MemoryOp kinds[]={
        {TYPE_I32,4,false,false},{TYPE_I64,8,false,false},
        {TYPE_F32,4,false,false},{TYPE_F64,8,false,false},
        {TYPE_I32,1,true,false},{TYPE_I32,1,false,false},
        {TYPE_I32,2,true,false},{TYPE_I32,2,false,false},
        {TYPE_I64,1,true,false},{TYPE_I64,1,false,false},
        {TYPE_I64,2,true,false},{TYPE_I64,2,false,false},
        {TYPE_I64,4,true,false},{TYPE_I64,4,false,false},
        {TYPE_I32,4,false,true},{TYPE_I64,8,false,true},
        {TYPE_F32,4,false,true},{TYPE_F64,8,false,true},
        {TYPE_I32,1,false,true},{TYPE_I32,2,false,true},
        {TYPE_I64,1,false,true},{TYPE_I64,2,false,true},{TYPE_I64,4,false,true}
    };
    return kinds[op-0x28];
}

static bool verify_memory(Cursor *c, const Module *m, Validation *v, Instruction *in)
{
    MemoryOp op=memory_operation(in->opcode);
    if (!op.type) {
        c->status=MD_WASM_UNSUPPORTED;
        return false;
    }
    uint32_t align=u32(c);
    in->index=u32(c);
    if (!m->memory || c->status!=MD_WASM_OK || align>3 || (1u<<align)>op.bytes)
        return false;
    if (op.store && !check_pop(v,op.type,NULL)) return false;
    return check_pop(v,TYPE_I32,NULL) && (op.store || check_push(v,op.type));
}

typedef struct { uint8_t type, result, count; } NumericOp;

static NumericOp numeric_operation(uint8_t op)
{
    if (op>=0x45 && op<=0x5a)
        return (NumericOp){op<=0x4f ? TYPE_I32 : TYPE_I64,TYPE_I32,
                           (op==0x45 || op==0x50) ? 1 : 2};
    if (op>=0x67 && op<=0x8a) {
        bool wide=op>=0x79;
        uint8_t kind=wide ? TYPE_I64 : TYPE_I32;
        return (NumericOp){kind,kind,op<(wide ? 0x7c : 0x6a) ? 1 : 2};
    }
    if (op==0xa7) return (NumericOp){TYPE_I64,TYPE_I32,1};
    if (op==0xac || op==0xad) return (NumericOp){TYPE_I32,TYPE_I64,1};
    if (op>=0x5b && op<=0x60) return (NumericOp){TYPE_F32,TYPE_I32,2};
    if (op>=0x61 && op<=0x66) return (NumericOp){TYPE_F64,TYPE_I32,2};
    if (op>=0x8b && op<=0x98)
        return (NumericOp){TYPE_F32,TYPE_F32,op<=0x91 ? 1u : 2u};
    if (op>=0x99 && op<=0xa6)
        return (NumericOp){TYPE_F64,TYPE_F64,op<=0x9f ? 1u : 2u};
    if (op>=0xa8 && op<=0xab)
        return (NumericOp){op<=0xa9 ? TYPE_F32 : TYPE_F64,TYPE_I32,1};
    if (op>=0xae && op<=0xb1)
        return (NumericOp){op<=0xaf ? TYPE_F32 : TYPE_F64,TYPE_I64,1};
    if (op>=0xb2 && op<=0xb5)
        return (NumericOp){op<=0xb3 ? TYPE_I32 : TYPE_I64,TYPE_F32,1};
    if (op==0xb6) return (NumericOp){TYPE_F64,TYPE_F32,1};
    if (op>=0xb7 && op<=0xba)
        return (NumericOp){op<=0xb8 ? TYPE_I32 : TYPE_I64,TYPE_F64,1};
    if (op==0xbb) return (NumericOp){TYPE_F32,TYPE_F64,1};
    if (op==0xbc) return (NumericOp){TYPE_F32,TYPE_I32,1};
    if (op==0xbd) return (NumericOp){TYPE_F64,TYPE_I64,1};
    if (op==0xbe) return (NumericOp){TYPE_I32,TYPE_F32,1};
    if (op==0xbf) return (NumericOp){TYPE_I64,TYPE_F64,1};
    if (op>=0xc0 && op<=0xc4) {
        uint8_t kind=op<=0xc1 ? TYPE_I32 : TYPE_I64;
        return (NumericOp){kind,kind,1};
    }
    return (NumericOp){0};
}

static bool verify_instruction(Cursor *src, Program *p, Validation *v,
                                 Instruction *in, uint32_t index)
{
    Module *m=&p->module;
    if (in->opcode>=0x28 && in->opcode<=0x3e) return verify_memory(src,m,v,in);
    NumericOp op=numeric_operation(in->opcode);
    if (op.count) {
        for (unsigned i=0; i<op.count; ++i) if (!check_pop(v,op.type,NULL)) return false;
        return check_push(v,op.result);
    }
    switch (in->opcode) {
        case 0x00: make_unreachable(v); return true;
        case 0x01: return true;
        case 0x02: case 0x03: case 0x04: {
            uint8_t block=byte(src);
            if (block==0x63 || block==0x64) {
                uint64_t heap=leb(src,33,true);
                if (src->status!=MD_WASM_OK) return false;
                block=heap_reference_type(heap,block==0x63);
            } else if (block!=TYPE_BLOCK_VOID &&
                       !(number_type(block) || block==TYPE_EXTERNREF || block==TYPE_FUNCREF)) {
                src->status=MD_WASM_UNSUPPORTED;
                return false;
            }
            if (block!=TYPE_BLOCK_VOID && !value_type(block)) {
                if (src->status==MD_WASM_OK) src->status=MD_WASM_UNSUPPORTED;
                return false;
            }
            if (in->opcode==0x04 && !check_pop(v,TYPE_I32,NULL)) return false;
            in->result=block==TYPE_BLOCK_VOID ? 0 : block;
            if (!enter(v,in->opcode,in->result,index)) {
                src->status=MD_WASM_LIMIT;
                return false;
            }
            return true;
        }
        case 0x05: {
            Control *top=active(v);
            if (top->opcode!=0x04 || top->alternate!=UINT32_MAX || !check_end(v)) return false;
            top->alternate=index;
            top->unreachable=false;
            p->instructions[top->begin].alternate=index+1;
            return true;
        }
        case 0x0b: {
            Control top=*active(v);
            if (!check_end(v) || (top.opcode==0x04 && top.result && top.alternate==UINT32_MAX))
                return false;
            --v->levels;
            if (v->levels==0) return src->p==src->end;
            Instruction *start=&p->instructions[top.begin];
            start->end=index;
            if (start->alternate==UINT32_MAX) start->alternate=index;
            return !top.result || check_push(v,top.result);
        }
        case 0x0c: case 0x0d: case 0x0f: {
            in->index=in->opcode==0x0f ? (uint32_t)(v->levels-1) : u32(src);
            if (in->index>=v->levels) return false;
            const Control *target=&v->control[v->levels-1-in->index];
            uint8_t value=target->opcode==0x03 ? 0 : target->result;
            bool conditional=in->opcode==0x0d;
            if (conditional && !check_pop(v,TYPE_I32,NULL)) return false;
            if (value && !check_pop(v,value,NULL)) return false;
            if (conditional) return !value || check_push(v,value);
            make_unreachable(v);
            return true;
        }
        case 0xd5: case 0xd6: {
            in->index=u32(src);
            if (src->status!=MD_WASM_OK || in->index>=v->levels) return false;
            const Control *target=&v->control[v->levels-1u-in->index];
            uint8_t label=target->opcode==0x03 ? 0 : target->result;
            uint8_t reference=0;
            if (!check_pop(v,0,&reference) ||
                (reference && !nullable_reference_type(reference))) return false;
            uint8_t nonnull=nonnull_reference_type(reference);
            if (in->opcode==0xd5) {
                uint8_t prefix=0;
                if (label && !check_pop(v,label,&prefix)) return false;
                return (!label || check_push(v,prefix)) && check_push(v,nonnull);
            }
            return reference_type(label) &&
                   type_compatible(label,reference ? nonnull : label);
        }
        case 0x0e: {
            uint32_t count=u32(src);
            if (src->status!=MD_WASM_OK) return false;
            size_t remaining=(size_t)(src->end-src->p);
            if ((uint64_t)count>=remaining) {
                src->status=MD_WASM_INVALID;
                return false;
            }
            in->index=count;
            in->alternate=(uint32_t)(src->p-m->binary);
            uint8_t result=0;
            bool has_result=false;
            for (uint64_t i=0; i<=(uint64_t)count; ++i) {
                uint32_t depth=u32(src);
                if (src->status!=MD_WASM_OK || depth>=v->levels) return false;
                const Control *target=&v->control[v->levels-1u-depth];
                uint8_t kind=target->opcode==0x03 ? 0 : target->result;
                if (has_result && kind!=result) return false;
                result=kind;
                has_result=true;
            }
            if (!check_pop(v,TYPE_I32,NULL)) return false;
            if (result && !check_pop(v,result,NULL)) return false;
            make_unreachable(v);
            return true;
        }
        case 0x10:
            in->index=u32(src);
            return in->index<m->function_count &&
                   check_arguments(v,&m->types[m->functions[in->index].type]);
        case 0x11: {
            in->index=u32(src);
            uint32_t table=u32(src);
            if (src->status!=MD_WASM_OK || in->index>=m->type_count) return false;
            if (table>=m->table_count) {src->status=MD_WASM_INVALID;return false;}
            if (!function_reference_type(m->tables[table].type)) {
                src->status=MD_WASM_INVALID;
                return false;
            }
            in->value=table;
            return check_pop(v,TYPE_I32,NULL) && check_arguments(v,&m->types[in->index]);
        }
        case 0x14:
            in->index=u32(src);
            return src->status==MD_WASM_OK && in->index<m->type_count &&
                   check_pop(v,TYPE_FUNCREF,NULL) && check_arguments(v,&m->types[in->index]);
        case 0x1a: return check_pop(v,0,NULL);
        case 0x1b: {
            uint8_t a,b;
            if (!check_pop(v,TYPE_I32,NULL) || !check_pop(v,0,&a) ||
                !check_pop(v,a,&b)) return false;
            if (a && !number_type(a)) return false;
            return check_push(v,a ? a : b);
        }
        case 0x1c: {
            uint32_t count=u32(src);
            if (src->status!=MD_WASM_OK) return false;
            if (count!=1) {src->status=MD_WASM_INVALID;return false;}
            uint8_t kind=type(src);
            return src->status==MD_WASM_OK && check_pop(v,TYPE_I32,NULL) &&
                   check_pop(v,kind,NULL) && check_pop(v,kind,NULL) &&
                   check_push(v,kind);
        }
        case 0x20: case 0x21: case 0x22: {
            in->index=u32(src);
            if (in->index>=v->local_count) return false;
            uint8_t kind=v->locals[in->index];
            if (in->opcode==0x20) return check_push(v,kind);
            return check_pop(v,kind,NULL) && (in->opcode==0x21 || check_push(v,kind));
        }
        case 0x23: case 0x24: {
            in->index=u32(src);
            if (in->index>=m->global_count) return false;
            Global g=m->globals[in->index];
            return in->opcode==0x23 ? check_push(v,g.type) : g.mutable && check_pop(v,g.type,NULL);
        }
        case 0x25: case 0x26:
            in->index=u32(src);
            if (src->status!=MD_WASM_OK) return false;
            if (in->index>=m->table_count) {src->status=MD_WASM_INVALID;return false;}
            return in->opcode==0x25 ? check_pop(v,TYPE_I32,NULL) &&
                   check_push(v,m->tables[in->index].type) :
                   check_pop(v,m->tables[in->index].type,NULL) && check_pop(v,TYPE_I32,NULL);
        case 0x3f: case 0x40:
            return byte(src)==0 && m->memory &&
                   (in->opcode==0x3f || check_pop(v,TYPE_I32,NULL)) && check_push(v,TYPE_I32);
        case 0xfc: {
            uint32_t subcode=u32(src), first=0, second=0;
            in->index=subcode;
            if (src->status!=MD_WASM_OK) return false;
            if (subcode<=TRUNC_SAT_LAST) {
                uint8_t input=(subcode&2u) ? TYPE_F64 : TYPE_F32;
                uint8_t result=subcode<4 ? TYPE_I32 : TYPE_I64;
                return check_pop(v,input,NULL) && check_push(v,result);
            }
            if (subcode==BULK_TABLE_INIT) {
                first=u32(src);
                second=u32(src);
                if (src->status!=MD_WASM_OK) return false;
                if (first>=m->element_count || second>=m->table_count) {
                    src->status=MD_WASM_INVALID;
                    return false;
                }
                if (!type_compatible(m->tables[second].type,m->elements[first].type)) {
                    src->status=MD_WASM_INVALID;
                    return false;
                }
                in->value=first;
                in->alternate=second;
                for (unsigned i=0; i<3; ++i)
                    if (!check_pop(v,TYPE_I32,NULL)) return false;
                return true;
            }
            if (subcode==BULK_ELEMENT_DROP) {
                first=u32(src);
                if (src->status!=MD_WASM_OK) return false;
                if (first>=m->element_count) {src->status=MD_WASM_INVALID;return false;}
                in->value=first;
                return true;
            }
            if (subcode==BULK_TABLE_COPY) {
                first=u32(src);
                second=u32(src);
                if (src->status!=MD_WASM_OK) return false;
                if (first>=m->table_count || second>=m->table_count ||
                    !type_compatible(m->tables[first].type,m->tables[second].type)) {
                    src->status=MD_WASM_INVALID;
                    return false;
                }
                in->alternate=first;
                in->value=second;
                for (unsigned i=0; i<3; ++i)
                    if (!check_pop(v,TYPE_I32,NULL)) return false;
                return true;
            }
            if (subcode==BULK_TABLE_SIZE || subcode==BULK_TABLE_GROW ||
                subcode==BULK_TABLE_FILL) {
                first=u32(src);
                if (src->status!=MD_WASM_OK) return false;
                if (first>=m->table_count) {src->status=MD_WASM_INVALID;return false;}
                in->alternate=first;
                if (subcode==BULK_TABLE_SIZE) return check_push(v,TYPE_I32);
                if (subcode==BULK_TABLE_GROW)
                    return check_pop(v,TYPE_I32,NULL) &&
                           check_pop(v,m->tables[first].type,NULL) &&
                           check_push(v,TYPE_I32);
                return check_pop(v,TYPE_I32,NULL) &&
                       check_pop(v,m->tables[first].type,NULL) &&
                       check_pop(v,TYPE_I32,NULL);
            }
            if (subcode==BULK_MEMORY_INIT) {
                first=u32(src);
                second=u32(src);
                if (src->status!=MD_WASM_OK) return false;
                if (!m->has_data_count || first>=m->segment_count) {
                    src->status=MD_WASM_INVALID;
                    return false;
                }
                if (second) {src->status=MD_WASM_UNSUPPORTED;return false;}
                if (!m->memory) {src->status=MD_WASM_INVALID;return false;}
                in->value=first;
            } else if (subcode==BULK_DATA_DROP) {
                first=u32(src);
                if (src->status!=MD_WASM_OK) return false;
                if (!m->has_data_count || first>=m->segment_count) {
                    src->status=MD_WASM_INVALID;
                    return false;
                }
                in->value=first;
                return true;
            } else if (subcode==BULK_MEMORY_COPY) {
                first=u32(src);
                second=u32(src);
            } else if (subcode==BULK_MEMORY_FILL) {
                first=u32(src);
            } else {
                src->status=MD_WASM_UNSUPPORTED;
                return false;
            }
            if (src->status!=MD_WASM_OK) return false;
            if (subcode!=BULK_DATA_DROP) {
                if (!m->memory) {src->status=MD_WASM_INVALID;return false;}
                if (subcode==BULK_MEMORY_COPY || subcode==BULK_MEMORY_FILL) {
                    if (first || (subcode==BULK_MEMORY_COPY && second)) {
                        src->status=MD_WASM_UNSUPPORTED;
                        return false;
                    }
                }
            }
            for (unsigned i=0; i<3; ++i)
                if (!check_pop(v,TYPE_I32,NULL)) return false;
            return true;
        }
        case 0xd0: {
            uint64_t heap=leb(src,33,true);
            if (src->status!=MD_WASM_OK) return false;
            in->result=heap_reference_type(heap,true);
            if (!in->result) {src->status=MD_WASM_UNSUPPORTED;return false;}
            return check_push(v,in->result);
        }
        case 0xd1: {
            uint8_t reference;
            return check_pop(v,0,&reference) && (!reference || nullable_reference_type(reference)) &&
                   check_push(v,TYPE_I32);
        }
        case 0xd4: {
            uint8_t reference;
            if (!check_pop(v,0,&reference) ||
                (reference && !nullable_reference_type(reference))) return false;
            in->result=nonnull_reference_type(reference);
            return check_push(v,in->result);
        }
        case 0xd2:
            in->index=u32(src);
            return src->status==MD_WASM_OK && function_declared(m,in->index) &&
                   check_push(v,TYPE_NONNULL_FUNCREF);
        case 0x41: case 0x42:
            in->value=leb(src,in->opcode==0x41 ? 32u : 64u,true);
            if (in->opcode==0x41) in->value=(uint32_t)in->value;
            return check_push(v,in->opcode==0x41 ? TYPE_I32 : TYPE_I64);
        case 0x43: case 0x44: {
            unsigned bytes=in->opcode==0x43 ? 4u : 8u;
            Slice raw=take(src,bytes);
            if (src->status!=MD_WASM_OK) return false;
            in->value=load_le(raw.data,bytes);
            if (in->opcode==0x43) in->value=(uint32_t)in->value;
            return check_push(v,in->opcode==0x43 ? TYPE_F32 : TYPE_F64);
        }
        default: src->status=MD_WASM_UNSUPPORTED; return false;
    }
}

static MdWasmStatus validate_function(Program *p, size_t index)
{
    const Function *function=&p->module.functions[index];
    const Signature *signature=&p->module.types[function->type];
    Validation v={0};
    v.local_count=signature->count;
    memcpy(v.locals,signature->parameters,signature->count);
    Cursor source={function->body.data,function->body.data+function->body.size,MD_WASM_OK};
    uint32_t groups=u32(&source);
    if (!limited_count(&source,groups,LOCAL_LIMIT)) return source.status;
    for (size_t i=0; i<groups && source.status==MD_WASM_OK; ++i) {
        uint32_t count=u32(&source);
        uint8_t kind=type(&source);
        if (count && reference_type(kind) && !nullable_reference_type(kind))
            return MD_WASM_INVALID;
        if (!limited_count(&source,count,LOCAL_LIMIT-v.local_count)) return source.status;
        memset(v.locals+v.local_count,kind,count);
        v.local_count+=count;
    }

    FunctionCode *range=&p->ranges[index];
    range->first=(uint32_t)p->used;
    range->locals=v.local_count;
    for (size_t i=signature->count; i<v.local_count; ++i)
        if (nullable_reference_type(v.locals[i]))
            range->reference_locals[i>>5]|=UINT32_C(1)<<(i&31u);
    if (!enter(&v,0,signature->result,UINT32_MAX)) return MD_WASM_LIMIT;
    while (source.p<source.end && source.status==MD_WASM_OK) {
        if (!v.levels) return MD_WASM_INVALID;
        if (p->used==p->capacity) return MD_WASM_LIMIT;
        uint32_t at=(uint32_t)p->used++;
        Instruction *instruction=&p->instructions[at];
        instruction->opcode=byte(&source);
        instruction->alternate=UINT32_MAX;
        if (!verify_instruction(&source,p,&v,instruction,at))
            return source.status==MD_WASM_OK ? MD_WASM_INVALID : source.status;
    }
    range->end=(uint32_t)p->used;
    return source.status!=MD_WASM_OK ? source.status : v.levels ? MD_WASM_INVALID : MD_WASM_OK;
}

static MdWasmStatus load_program(const uint8_t *module, size_t bytes, Program *p)
{
    MdWasmStatus status=parse_module(module,bytes,&p->module);
    if (status!=MD_WASM_OK) return status;
    p->instructions=calloc(bytes,sizeof *p->instructions);
    if (!p->instructions) return MD_WASM_NO_MEMORY;
    p->capacity=bytes;
    for (size_t i=p->module.import_count; i<p->module.function_count; ++i) {
        status=validate_function(p,i);
        if (status!=MD_WASM_OK) return status;
    }
    return MD_WASM_OK;
}

static const Export *exported(const Module *m, uint8_t kind, const char *key)
{
    for (size_t i=0; i<m->export_count; ++i)
        if (m->exports[i].kind==kind && literal(m->exports[i].name,key)) return &m->exports[i];
    return NULL;
}

static const Export *entry(const Module *m)
{
    const Export *fn=exported(m,0,"_start");
    if (!fn || !exported(m,2,"memory")) return NULL;
    const Signature *sig=&m->types[m->functions[fn->index].type];
    return sig->count==0 && sig->result==0 ? fn : NULL;
}

MdWasmStatus md_wasm_inspect(const uint8_t *module, size_t bytes, MdWasmInfo *info)
{
    if (!info) return MD_WASM_INVALID;
    *info=(MdWasmInfo){0};
    Program p={0};
    MdWasmStatus status=load_program(module,bytes,&p);
    if (status==MD_WASM_OK) {
        const Module *m=&p.module;
        *info=(MdWasmInfo){m->type_count,m->function_count,m->import_count,m->export_count,
                           m->pages,m->max_pages,m->memory,entry(m)!=NULL};
    }
    free(p.instructions);
    return status;
}

enum {
    E_OK=0, E_BADF=8, E_EXIST=20, E_FAULT=21, E_INVAL=28, E_NOENT=44,
    E_NOSPC=51, E_NOTCAPABLE=76,
    RIGHT_READ=1<<1, RIGHT_WRITE=1<<6, RIGHT_STAT=1<<21,
    RIGHT_PATH=(1<<10)|(1<<13)|(1<<18)|RIGHT_STAT,
    RIGHTS_FILE=RIGHT_READ|RIGHT_WRITE|RIGHT_STAT|0x3d
};
typedef struct {
    uint8_t *bytes;
    size_t length, written, order;
} VirtualFile;
typedef struct {
    uint64_t rights;
    size_t file, position;
    bool open, append;
} Handle;
typedef struct {
    const Program *program;
    const MdWasmRequest *request;
    MdWasmObservation *output;
    VirtualFile files[MD_WASM_FILE_LIMIT];
    Handle handles[MD_WASM_FILE_LIMIT];
    bool standard[4], exited;
    bool dropped_segments[DATA_LIMIT];
    bool dropped_elements[ELEMENT_LIMIT];
    uint32_t exit_code, pages;
    uint32_t table_offsets[TABLE_COUNT_LIMIT], table_sizes[TABLE_COUNT_LIMIT], table_total;
    uintptr_t table_entries[TABLE_LIMIT];
    uint8_t *memory;
    size_t read_position, created_files;
    uint64_t globals[GLOBAL_LIMIT], fuel, consumed, instructions;
    MdWasmStatus status;
} Machine;

static bool charge(Machine *m,uint64_t work);

static bool table_range(const Machine *m,uint32_t table,uint32_t offset,uint32_t count)
{
    return table<m->program->module.table_count && offset<=m->table_sizes[table] &&
           count<=m->table_sizes[table]-offset;
}

static uintptr_t *table_entry(Machine *m,uint32_t table,uint32_t offset)
{
    return m->table_entries+m->table_offsets[table]+offset;
}

static bool grow_table(Machine *m,uint32_t table,uint32_t delta,uint64_t reference,
                       uint32_t *previous)
{
    const Module *mod=&m->program->module;
    uint32_t size=m->table_sizes[table];
    *previous=size;
    if (!table_reference_valid(mod,table,reference)) return false;
    if (delta>mod->tables[table].maximum-size || delta>TABLE_LIMIT-m->table_total) {
        *previous=UINT32_MAX;
        return true;
    }
    if (!delta) return true;
    size_t moved=0;
    for (size_t i=(size_t)table+1u; i<mod->table_count; ++i) moved+=m->table_sizes[i];
    if (!charge(m,(uint64_t)moved+delta)) return false;
    for (size_t i=mod->table_count; i>(size_t)table+1u; --i) {
        size_t following=i-1u;
        uint32_t offset=m->table_offsets[following];
        uint32_t following_size=m->table_sizes[following];
        memmove(m->table_entries+offset+delta,m->table_entries+offset,
                (size_t)following_size*sizeof m->table_entries[0]);
        m->table_offsets[following]+=delta;
    }
    uintptr_t *destination=table_entry(m,table,size);
    for (uint32_t i=0; i<delta; ++i) destination[i]=(uintptr_t)reference;
    m->table_sizes[table]+=delta;
    m->table_total+=delta;
    return true;
}

static uint64_t load_le(const uint8_t *p, unsigned n)
{
    uint64_t value=0;
    for (unsigned i=0; i<n; ++i) value|=(uint64_t)p[i]<<(i*8u);
    return value;
}

static void store_le(uint8_t *p, uint64_t value, unsigned n)
{
    for (unsigned i=0; i<n; ++i) p[i]=(uint8_t)(value>>(i*8u));
}

static uint8_t *address(Machine *m, uint64_t from, size_t length)
{
    size_t available=(size_t)m->pages*PAGE_BYTES;
    return m->memory && from<=available && length<=available-(size_t)from ?
        m->memory+(size_t)from : NULL;
}

static int64_t signed_bits(uint64_t bits)
{
    return bits<=INT64_MAX ? (int64_t)bits : -1-(int64_t)(UINT64_MAX-bits);
}

static uint64_t extend_sign(uint64_t bits, unsigned width)
{
    if (width<64 && (bits&(UINT64_C(1)<<(width-1u)))) bits|=UINT64_MAX<<width;
    return bits;
}

static bool charge(Machine *m, uint64_t work)
{
    if (work>m->fuel-m->consumed) {
        m->status=MD_WASM_LIMIT;
        return false;
    }
    m->consumed+=work;
    return true;
}

static Handle *file_handle(Machine *m, uint32_t fd, uint64_t rights)
{
    if (fd<4 || fd>=4+MD_WASM_FILE_LIMIT) return NULL;
    Handle *h=&m->handles[fd-4];
    return h->open && (h->rights&rights)==rights ? h : NULL;
}

static bool descriptor_open(const Machine *m, uint32_t fd)
{
    if (fd<4) return m->standard[fd];
    return fd<4+MD_WASM_FILE_LIMIT && m->handles[fd-4].open;
}

static int declared_name(Machine *m, uint32_t ptr, uint32_t bytes)
{
    if (!m->request || bytes>MD_WASM_NAME_LIMIT) return -1;
    uint8_t *field=address(m,ptr,bytes);
    if (!field) return -2;
    for (size_t i=0; i<m->request->file_count; ++i) {
        const char *name=m->request->files[i];
        if (strlen(name)==bytes && !memcmp(name,field,bytes)) return (int)i;
    }
    return -1;
}

static uint32_t open_virtual(Machine *m, const uint64_t args[])
{
    if (args[0]!=3 || !m->standard[3]) return E_BADF;
    uint32_t flags=(uint32_t)args[4];
    uint64_t rights=args[5];
    if ((args[1]&~UINT64_C(1)) || (flags&~UINT32_C(13)) || (args[7]&~UINT64_C(1)))
        return E_INVAL;
    if ((rights&~(uint64_t)RIGHTS_FILE) || args[6]) return E_NOTCAPABLE;
    int name_id=declared_name(m,(uint32_t)args[2],(uint32_t)args[3]);
    if (name_id<0) return name_id==-2 ? E_FAULT : E_NOTCAPABLE;
    uint8_t *result=address(m,args[8],4);
    if (!result) return E_FAULT;
    size_t slot=0;
    while (slot<MD_WASM_FILE_LIMIT && m->handles[slot].open) ++slot;
    VirtualFile *file=&m->files[name_id];
    if (file->bytes && (flags&5u)==5u) return E_EXIST;
    if (!file->bytes && !(flags&1u)) return E_NOENT;
    if ((!file->bytes || (flags&8u)) && !(rights&RIGHT_WRITE)) return E_NOTCAPABLE;
    if (slot==MD_WASM_FILE_LIMIT) return E_NOSPC;
    if (!file->bytes) {
        file->bytes=calloc(MD_WASM_BYTE_LIMIT,1);
        if (!file->bytes) {m->status=MD_WASM_NO_MEMORY;return E_NOSPC;}
        file->order=m->created_files++;
    }
    if (flags&8u) {
        memset(file->bytes,0,file->length);
        file->length=0;
    }
    m->handles[slot]=(Handle){rights,(size_t)name_id,0,true,(args[7]&1u)!=0};
    store_le(result,slot+4,4);
    return E_OK;
}

typedef struct { uint8_t *bytes; size_t length; } Vector;

static uint32_t transfer(Machine *m, const uint64_t args[], bool write)
{
    uint32_t fd=(uint32_t)args[0];
    bool stdio=write ? (fd==1 || fd==2) && m->standard[fd] :
                       fd==0 && m->standard[0];
    Handle *h=file_handle(m,fd,write ? RIGHT_WRITE : RIGHT_READ);
    if (!stdio && !h) return E_BADF;
    VirtualFile *file=h ? &m->files[h->file] : NULL;
    if (args[2]>IOV_LIMIT) {m->status=MD_WASM_TRAP;return E_INVAL;}
    size_t count=(size_t)args[2];
    uint8_t *table=address(m,args[1],count*8u), *out=address(m,args[3],4);
    if (!table || !out) return E_FAULT;
    if (!charge(m,count)) return E_NOSPC;
    Vector vectors[IOV_LIMIT];
    uint64_t total=0;
    for (size_t i=0; i<count; ++i) {
        size_t length=(size_t)load_le(table+i*8u+4,4);
        uint8_t *ptr=address(m,load_le(table+i*8u,4),length);
        if (!ptr) return E_FAULT;
        vectors[i]=(Vector){ptr,length};
        total+=length;
    }
    if (!write) {
        const uint8_t *source=file ? file->bytes : m->request->stdin_bytes;
        size_t length=file ? file->length : m->request->stdin_length;
        size_t *position=h ? &h->position : &m->read_position, moved=0;
        for (size_t i=0; i<count && *position<length; ++i) {
            size_t n=length-*position;
            if (n>vectors[i].length) n=vectors[i].length;
            if (!charge(m,(n+63u)/64u)) return E_NOSPC;
            if (n) memcpy(vectors[i].bytes,source+*position,n);
            *position+=n;
            moved+=n;
        }
        store_le(out,moved,4);
        return E_OK;
    }
    MdWasmBytes *stream=fd==1 ? &m->output->stdout_data : &m->output->stderr_data;
    size_t at=file ? h->append ? file->length : h->position : stream->length;
    if (at>MD_WASM_BYTE_LIMIT || total>MD_WASM_BYTE_LIMIT-at ||
        (file && total>MD_WASM_BYTE_LIMIT-file->written)) {
        m->status=MD_WASM_LIMIT;
        return E_NOSPC;
    }
    if (!charge(m,(total+63u)/64u)) return E_NOSPC;
    if (total && !file && !stream->bytes) {
        stream->bytes=malloc(MD_WASM_BYTE_LIMIT);
        if (!stream->bytes) {m->status=MD_WASM_NO_MEMORY;return E_NOSPC;}
    }
    uint8_t *destination=file ? file->bytes : stream->bytes;
    for (size_t i=0; i<count; ++i) {
        if (vectors[i].length) memcpy(destination+at,vectors[i].bytes,vectors[i].length);
        at+=vectors[i].length;
    }
    if (file) {
        h->position=at;
        if (at>file->length) file->length=at;
        file->written+=(size_t)total;
    } else stream->length=at;
    store_le(out,total,4);
    return E_OK;
}

static uint32_t stat_file(Machine *m, uint64_t position, uint8_t kind, size_t length)
{
    uint8_t *out=address(m,position,64);
    if (!out) return E_FAULT;
    memset(out,0,64);
    out[16]=kind;
    store_le(out+24,1,8);
    store_le(out+32,length,8);
    return E_OK;
}

static uint32_t virtual_call(Machine *m, Import import, const uint64_t args[])
{
    uint32_t fd=(uint32_t)args[0];
    Handle *h=file_handle(m,fd,0);
    uint8_t *out;
    switch (import) {
        case FD_READ: return transfer(m,args,false);
        case FD_WRITE: return transfer(m,args,true);
        case PATH_OPEN: return open_virtual(m,args);
        case FD_CLOSE:
            if (fd<4 && m->standard[fd]) {m->standard[fd]=false;return E_OK;}
            if (h) {h->open=false;return E_OK;}
            return E_BADF;
        case ARGS_SIZES_GET:
        case ENVIRON_SIZES_GET: {
            out=address(m,args[0],4);
            uint8_t *size=address(m,args[1],4);
            if (!out || !size) return E_FAULT;
            store_le(out,0,4);
            store_le(size,0,4);
            return E_OK;
        }
        case ARGS_GET: case ENVIRON_GET: return E_OK;
        case FD_PRESTAT_GET:
            if (fd!=3 || !m->standard[3]) return E_BADF;
            out=address(m,args[1],8);
            if (!out) return E_FAULT;
            memset(out,0,8);
            store_le(out+4,1,4);
            return E_OK;
        case FD_PRESTAT_DIR_NAME:
            if (fd!=3 || !m->standard[3]) return E_BADF;
            if (!args[2]) return E_INVAL;
            out=address(m,args[1],1);
            if (!out) return E_FAULT;
            *out='.';
            return E_OK;
        case FD_FDSTAT_GET:
            if (!descriptor_open(m,fd)) return E_BADF;
            out=address(m,args[1],24);
            if (!out) return E_FAULT;
            memset(out,0,24);
            out[0]=h ? 4 : fd==3 ? 3 : 2;
            store_le(out+2,h && h->append ? 1u : 0u,2);
            store_le(out+8,h ? h->rights : fd==3 ? RIGHT_PATH :
                               fd==0 ? RIGHT_READ|RIGHT_STAT : RIGHT_WRITE|RIGHT_STAT,8);
            store_le(out+16,fd==3 ? RIGHTS_FILE : 0,8);
            return E_OK;
        case FD_FILESTAT_GET:
            if (!descriptor_open(m,fd)) return E_BADF;
            if (h && !(h->rights&RIGHT_STAT)) return E_NOTCAPABLE;
            return stat_file(m,args[1],h ? 4 : fd==3 ? 3 : 2,
                             h ? m->files[h->file].length : 0);
        case PATH_FILESTAT_GET: {
            if (fd!=3 || !m->standard[3]) return E_BADF;
            if (args[1]&~UINT64_C(1)) return E_INVAL;
            int index=declared_name(m,(uint32_t)args[2],(uint32_t)args[3]);
            if (index<0) return index==-2 ? E_FAULT : E_NOTCAPABLE;
            VirtualFile *file=&m->files[index];
            if (!file->bytes) return E_NOENT;
            return stat_file(m,args[4],4,file->length);
        }
        case FD_SEEK: {
            if (!h || !(h->rights&(1u<<2))) return E_BADF;
            if (args[2]>2) return E_INVAL;
            size_t length=m->files[h->file].length;
            size_t base=args[2]==0 ? 0 : args[2]==1 ? h->position : length;
            int64_t by=signed_bits(args[1]);
            if (by<-(int64_t)base || by>(int64_t)length-(int64_t)base) return E_INVAL;
            size_t position=(size_t)((int64_t)base+by);
            out=address(m,args[3],8);
            if (!out) return E_FAULT;
            store_le(out,position,8);
            h->position=position;
            return E_OK;
        }
        case FD_TELL:
            if (!h || !(h->rights&(1u<<5))) return E_BADF;
            out=address(m,args[1],8);
            if (!out) return E_FAULT;
            store_le(out,h->position,8);
            return E_OK;
        case FD_FDSTAT_SET_FLAGS:
            if (!h || !(h->rights&(1u<<3))) return E_BADF;
            if (args[1]&~UINT64_C(1)) return E_INVAL;
            h->append=(args[1]&1u)!=0;
            return E_OK;
        case FD_SYNC: return h && (h->rights&(1u<<4)) ? E_OK : E_BADF;
        case FD_DATASYNC: return h && (h->rights&1u) ? E_OK : E_BADF;
        case PROC_EXIT:
            if (fd>255) {m->status=MD_WASM_TRAP;return E_INVAL;}
            m->exited=true;
            m->exit_code=fd;
            return E_OK;
        default: m->status=MD_WASM_UNSUPPORTED;return E_INVAL;
    }
}

static uint64_t mask_width(unsigned width)
{
    return width==32 ? UINT32_MAX : UINT64_MAX;
}

static uint64_t shift_right_signed(uint64_t bits, unsigned shift, unsigned width)
{
    if (!shift) return bits;
    uint64_t result=bits>>shift;
    if (bits&(UINT64_C(1)<<(width-1u)))
        result|=mask_width(width)^(mask_width(width)>>shift);
    return result;
}

static uint64_t count_bits(uint64_t bits, unsigned width, unsigned operation)
{
    unsigned result=0;
    if (operation==2) {
        for (;bits;bits&=bits-1) ++result;
        return result;
    }
    if (!bits) return width;
    if (operation==0) {
        uint64_t high=UINT64_C(1)<<(width-1u);
        while (!(bits&high)) {++result;bits<<=1;}
    } else {
        while (!(bits&1u)) {++result;bits>>=1;}
    }
    return result;
}

static bool integer_binary(unsigned index, unsigned width, uint64_t a, uint64_t b, uint64_t *out)
{
    unsigned shift=(unsigned)(b&(width-1u));
    uint64_t value=0;
    switch (index) {
        case 0: value=a+b; break;
        case 1: value=a-b; break;
        case 2: value=a*b; break;
        case 3: case 5: {
            if (!b) return false;
            uint64_t sign=UINT64_C(1)<<(width-1u);
            if (a==sign && b==mask_width(width)) {
                if (index==3) return false;
                value=0;
            } else {
                int64_t left=signed_bits(extend_sign(a,width)), right=signed_bits(extend_sign(b,width));
                value=(uint64_t)(index==3 ? left/right : left%right);
            }
            break;
        }
        case 4: if (!b) return false; value=a/b; break;
        case 6: if (!b) return false; value=a%b; break;
        case 7: value=a&b; break;
        case 8: value=a|b; break;
        case 9: value=a^b; break;
        case 10: value=a<<shift; break;
        case 11: value=shift_right_signed(a,shift,width); break;
        case 12: value=a>>shift; break;
        case 13: value=shift ? (a<<shift)|(a>>(width-shift)) : a; break;
        case 14: value=shift ? (a>>shift)|(a<<(width-shift)) : a; break;
        default: return false;
    }
    *out=value&mask_width(width);
    return true;
}

static bool compare_integer(uint8_t opcode, unsigned width, uint64_t a, uint64_t b)
{
    unsigned op=opcode-(width==32 ? 0x45u : 0x50u);
    uint64_t sign=UINT64_C(1)<<(width-1u);
    switch (op) {
        case 0: return !a;
        case 1: return a==b;
        case 2: return a!=b;
        case 3: return (a^sign)<(b^sign);
        case 4: return a<b;
        case 5: return (a^sign)>(b^sign);
        case 6: return a>b;
        case 7: return (a^sign)<=(b^sign);
        case 8: return a<=b;
        case 9: return (a^sign)>=(b^sign);
        default: return a>=b;
    }
}

static float f32_from_bits(uint64_t bits)
{
    uint32_t raw=(uint32_t)bits;
    float value;
    memcpy(&value,&raw,sizeof value);
    return value;
}

static double f64_from_bits(uint64_t bits)
{
    double value;
    memcpy(&value,&bits,sizeof value);
    return value;
}

static uint64_t f32_to_bits(float value)
{
    uint32_t bits;
    if (isnan(value)) return UINT32_C(0x7fc00000);
    memcpy(&bits,&value,sizeof bits);
    return bits;
}

static uint64_t f64_to_bits(double value)
{
    uint64_t bits;
    if (isnan(value)) return UINT64_C(0x7ff8000000000000);
    memcpy(&bits,&value,sizeof bits);
    return bits;
}

static double nearest_even(double value)
{
    if (!isfinite(value) || value==0.0 || fabs(value)>=0x1p52) return value;
    double lower=floor(value), fraction=value-lower;
    double rounded=fraction<0.5 ? lower : fraction>0.5 ? lower+1.0 :
                   fmod(lower,2.0)==0.0 ? lower : lower+1.0;
    return rounded==0.0 ? copysign(0.0,value) : rounded;
}

static double minimum_maximum(double a, double b, bool maximum)
{
    if (isnan(a) || isnan(b)) return NAN;
    if (a==b && a==0.0)
        return copysign(0.0,maximum ? (signbit(a) && signbit(b) ? -1.0 : 1.0) :
                                      (signbit(a) || signbit(b) ? -1.0 : 1.0));
    return maximum ? (a>b ? a : b) : (a<b ? a : b);
}

static bool float_to_integer(double value, bool is_signed, unsigned width,
                             uint64_t *out, bool saturating)
{
    if (isnan(value)) {
        if (!saturating) return false;
        *out=0;
        return true;
    }
    if (!saturating && !isfinite(value)) return false;
    double integer=trunc(value);
    if (is_signed) {
        double bound=width==32 ? 0x1p31 : 0x1p63;
        if (integer < -bound || integer >= bound) {
            if (!saturating) return false;
            if (integer<0.0)
                *out=width==32 ? UINT32_C(0x80000000) : UINT64_C(0x8000000000000000);
            else
                *out=width==32 ? UINT32_C(0x7fffffff) : UINT64_C(0x7fffffffffffffff);
            return true;
        }
        *out=width==32 ? (uint32_t)(int32_t)integer : (uint64_t)(int64_t)integer;
    } else {
        double bound=width==32 ? 0x1p32 : 0x1p64;
        if (integer<0.0 || integer>=bound) {
            if (!saturating) return false;
            *out=integer<0.0 ? 0 : width==32 ? UINT32_MAX : UINT64_MAX;
            return true;
        }
        *out=width==32 ? (uint32_t)integer : (uint64_t)integer;
    }
    return true;
}

static bool compute_float(uint8_t opcode, uint64_t a, uint64_t b, uint64_t *out)
{
    if (opcode>=0x5b && opcode<=0x66) {
        bool wide=opcode>=0x61;
        double left=wide ? f64_from_bits(a) : (double)f32_from_bits(a);
        double right=wide ? f64_from_bits(b) : (double)f32_from_bits(b);
        unsigned comparison=opcode-(wide ? 0x61u : 0x5bu);
        switch (comparison) {
            case 0: *out=left==right; break;
            case 1: *out=left!=right; break;
            case 2: *out=left<right; break;
            case 3: *out=left>right; break;
            case 4: *out=left<=right; break;
            default: *out=left>=right; break;
        }
        return true;
    }
    if (opcode>=0x8b && opcode<=0xa6) {
        bool wide=opcode>=0x99;
        unsigned operation=opcode-(wide ? 0x99u : 0x8bu);
        double x=wide ? f64_from_bits(a) : (double)f32_from_bits(a), result;
        double y=wide ? f64_from_bits(b) : (double)f32_from_bits(b);
        if (operation<=6) {
            switch (operation) {
                case 0: result=wide ? fabs(x) : (double)fabsf((float)x); break;
                case 1: result=wide ? -x : (double)-(float)x; break;
                case 2: result=wide ? ceil(x) : (double)ceilf((float)x); break;
                case 3: result=wide ? floor(x) : (double)floorf((float)x); break;
                case 4: result=wide ? trunc(x) : (double)truncf((float)x); break;
                case 5: result=nearest_even(x); break;
                default: result=wide ? sqrt(x) : (double)sqrtf((float)x); break;
            }
        } else {
            switch (operation) {
                case 7: result=wide ? x+y : (double)((float)x+(float)y); break;
                case 8: result=wide ? x-y : (double)((float)x-(float)y); break;
                case 9: result=wide ? x*y : (double)((float)x*(float)y); break;
                case 10: result=wide ? x/y : (double)((float)x/(float)y); break;
                case 11: result=minimum_maximum(x,y,false); break;
                case 12: result=minimum_maximum(x,y,true); break;
                default: result=wide ? copysign(x,y) : (double)copysignf((float)x,(float)y); break;
            }
        }
        *out=wide ? f64_to_bits(result) : f32_to_bits((float)result);
        return true;
    }
    if (opcode>=0xa8 && opcode<=0xab) {
        double value=opcode<=0xa9 ? (double)f32_from_bits(a) : f64_from_bits(a);
        return float_to_integer(value,(opcode&1u)==0,32,out,false);
    }
    if (opcode>=0xae && opcode<=0xb1) {
        double value=opcode<=0xaf ? (double)f32_from_bits(a) : f64_from_bits(a);
        return float_to_integer(value,(opcode&1u)==0,64,out,false);
    }
    if (opcode>=0xb2 && opcode<=0xb5) {
        unsigned width=opcode<=0xb3 ? 32u : 64u;
        double value;
        if (opcode&1u) value=width==32 ? (double)(uint32_t)a : (double)a;
        else value=width==32 ? (double)(int32_t)(uint32_t)a : (double)signed_bits(a);
        *out=f32_to_bits((float)value);
        return true;
    }
    switch (opcode) {
        case 0xb6: *out=f32_to_bits((float)f64_from_bits(a)); return true;
        case 0xb7: *out=f64_to_bits((double)(int32_t)(uint32_t)a); return true;
        case 0xb8: *out=f64_to_bits((double)(uint32_t)a); return true;
        case 0xb9: *out=f64_to_bits((double)signed_bits(a)); return true;
        case 0xba: *out=f64_to_bits((double)a); return true;
        case 0xbb: *out=f64_to_bits((double)f32_from_bits(a)); return true;
        case 0xbc: *out=(uint32_t)a; return true;
        case 0xbd: *out=a; return true;
        case 0xbe: *out=(uint32_t)a; return true;
        case 0xbf: *out=a; return true;
        default: return false;
    }
}

static bool compute_number(uint8_t opcode, NumericOp operation, uint64_t a, uint64_t b, uint64_t *out)
{
    if ((opcode>=0x5b && opcode<=0x66) || (opcode>=0x8b && opcode<=0xa6) ||
        (opcode>=0xa8 && opcode<=0xbf && opcode!=0xac && opcode!=0xad))
        return compute_float(opcode,a,b,out);
    unsigned width=operation.type==TYPE_I32 ? 32u : 64u;
    if (opcode<=0x5a) {
        *out=compare_integer(opcode,width,a,b);
        return true;
    }
    if (opcode<=0x8a) {
        if (operation.count==1) {
            *out=count_bits(a,width,opcode-(width==32 ? 0x67u : 0x79u));
            return true;
        }
        return integer_binary(opcode-(width==32 ? 0x6au : 0x7cu),width,a,b,out);
    }
    if (opcode==0xa7) *out=(uint32_t)a;
    else if (opcode==0xac) *out=extend_sign(a,32);
    else if (opcode==0xad) *out=a;
    else {
        unsigned bits=opcode==0xc0 || opcode==0xc2 ? 8u : opcode==0xc4 ? 32u : 16u;
        *out=extend_sign(a&((UINT64_C(1)<<bits)-1u),bits)&mask_width(width);
    }
    return true;
}

typedef struct { uint32_t head, end; size_t base; uint8_t opcode, result; } FrameControl;
typedef struct {
    FrameControl control[CONTROL_LIMIT];
    uint64_t locals[LOCAL_LIMIT], stack[STACK_LIMIT];
    size_t levels, depth;
    uint32_t pc;
} Frame;

static uint32_t grow_memory(Machine *m, uint64_t delta)
{
    const Module *mod=&m->program->module;
    uint32_t previous=m->pages;
    if (delta>mod->max_pages-previous) return UINT32_MAX;
    if (!delta) return previous;
    size_t growth=(size_t)delta*PAGE_BYTES, start=(size_t)previous*PAGE_BYTES;
    if (!charge(m,growth/64u)) return UINT32_MAX;
    uint8_t *memory=realloc(m->memory,start+growth);
    if (!memory) return UINT32_MAX;
    memset(memory+start,0,growth);
    m->memory=memory;
    m->pages+=(uint32_t)delta;
    return previous;
}

static bool access_memory(Machine *m, Frame *f, const Instruction *instruction)
{
    MemoryOp op=memory_operation(instruction->opcode);
    uint64_t value=op.store ? f->stack[--f->depth] : 0;
    uint64_t start=f->stack[--f->depth]+instruction->index;
    uint8_t *pointer=address(m,start,op.bytes);
    if (!pointer) return false;
    if (op.store) store_le(pointer,value,op.bytes);
    else {
        value=load_le(pointer,op.bytes);
        if (op.sign) value=extend_sign(value,op.bytes*8u);
        f->stack[f->depth++]=op.type==TYPE_I32 ? (uint32_t)value : value;
    }
    return true;
}

static void branch(Frame *f, uint32_t depth)
{
    size_t target=f->levels-1u-depth;
    const FrameControl *block=&f->control[target];
    bool loop=block->opcode==0x03;
    uint64_t value=!loop && block->result ? f->stack[f->depth-1u] : 0;
    f->levels=target+1u;
    f->depth=block->base;
    if (!loop && block->result) f->stack[f->depth++]=value;
    f->pc=loop ? block->head : block->end;
}

static bool invoke(Machine *m, uint32_t index, const uint64_t arguments[],
                   unsigned depth, uint64_t *result);

static bool invoke_from_stack(Machine *m, Frame *f, uint32_t function,
                              const Signature *expected, unsigned depth)
{
    const Module *mod=&m->program->module;
    if (function>=mod->function_count ||
        !same_signature(expected,&mod->types[mod->functions[function].type])) return false;
    uint64_t result=0;
    f->depth-=expected->count;
    if (!invoke(m,function,f->stack+f->depth,depth+1u,&result)) return false;
    if (expected->result) f->stack[f->depth++]=result;
    return true;
}

static bool execute_instruction(Machine *m, Frame *f, const Instruction *in, unsigned depth)
{
    const Module *mod=&m->program->module;
    if (in->opcode>=0x28 && in->opcode<=0x3e) return access_memory(m,f,in);
    NumericOp numeric=numeric_operation(in->opcode);
    if (numeric.count) {
        uint64_t right=numeric.count==2 ? f->stack[--f->depth] : 0, value;
        if (!compute_number(in->opcode,numeric,f->stack[--f->depth],right,&value)) return false;
        f->stack[f->depth++]=value;
        return true;
    }
    switch (in->opcode) {
        case 0x00: return false;
        case 0x01: return true;
        case 0x02: case 0x03: case 0x04: {
            bool alternate=in->opcode==0x04 && !f->stack[--f->depth];
            f->control[f->levels++]=(FrameControl){f->pc,in->end,f->depth,in->opcode,in->result};
            if (alternate) f->pc=in->alternate;
            return true;
        }
        case 0x05:
            f->pc=f->control[f->levels-1u].end;
            return true;
        case 0x0b:
            --f->levels;
            return true;
        case 0x0c: case 0x0d: case 0x0f:
            if (in->opcode!=0x0d || f->stack[--f->depth]) branch(f,in->index);
            return true;
        case 0xd5:
            if (f->stack[f->depth-1u]==WASM_REF_NULL) {
                --f->depth;
                branch(f,in->index);
            }
            return true;
        case 0xd6:
            if (f->stack[f->depth-1u]!=WASM_REF_NULL) branch(f,in->index);
            else --f->depth;
            return true;
        case 0x0e: {
            uint32_t selector=(uint32_t)f->stack[--f->depth];
            uint32_t target=selector<in->index ? selector : in->index;
            if (!charge(m,(uint64_t)target+1u)) return false;
            Cursor entries={mod->binary+in->alternate,mod->binary+mod->binary_length,MD_WASM_OK};
            uint32_t branch_depth=0;
            for (uint32_t i=0; i<=target; ++i) branch_depth=u32(&entries);
            if (entries.status!=MD_WASM_OK) return false;
            branch(f,branch_depth);
            return true;
        }
        case 0x10: {
            const Signature *s=&mod->types[mod->functions[in->index].type];
            return invoke_from_stack(m,f,in->index,s,depth);
        }
        case 0x11: {
            uint32_t slot=(uint32_t)f->stack[--f->depth];
            uint32_t table=(uint32_t)in->value;
            if (!table_range(m,table,slot,1)) return false;
            uint32_t function=(uint32_t)*table_entry(m,table,slot);
            return invoke_from_stack(m,f,function,&mod->types[in->index],depth);
        }
        case 0x14: {
            uint64_t reference=f->stack[--f->depth];
            if (!function_reference_valid(mod,reference) || reference==WASM_REF_NULL) return false;
            return invoke_from_stack(m,f,(uint32_t)reference,&mod->types[in->index],depth);
        }
        case 0x25: {
            uint32_t slot=(uint32_t)f->stack[--f->depth];
            if (!table_range(m,in->index,slot,1)) return false;
            f->stack[f->depth++]=*table_entry(m,in->index,slot);
            return true;
        }
        case 0x26: {
            uint64_t reference=f->stack[--f->depth];
            uint32_t slot=(uint32_t)f->stack[--f->depth];
            if (!table_range(m,in->index,slot,1) ||
                !table_reference_valid(mod,in->index,reference))
                return false;
            *table_entry(m,in->index,slot)=(uintptr_t)reference;
            return true;
        }
        case 0x1a: --f->depth;return true;
        case 0x1b: case 0x1c: {
            uint64_t condition=f->stack[--f->depth], other=f->stack[--f->depth];
            if (!condition) f->stack[f->depth-1u]=other;
            return true;
        }
        case 0x20: f->stack[f->depth++]=f->locals[in->index];return true;
        case 0x21: f->locals[in->index]=f->stack[--f->depth];return true;
        case 0x22: f->locals[in->index]=f->stack[f->depth-1u];return true;
        case 0x23: f->stack[f->depth++]=m->globals[in->index];return true;
        case 0x24: m->globals[in->index]=f->stack[--f->depth];return true;
        case 0xd0: f->stack[f->depth++]=WASM_REF_NULL;return true;
        case 0xd1: {
            uint64_t reference=f->stack[--f->depth];
            f->stack[f->depth++]=reference==WASM_REF_NULL;
            return true;
        }
        case 0xd4:
            return f->depth && f->stack[f->depth-1u]!=WASM_REF_NULL;
        case 0xd2: f->stack[f->depth++]=in->index;return true;
        case 0x3f: f->stack[f->depth++]=m->pages;return true;
        case 0x40: {
            uint64_t delta=f->stack[--f->depth];
            f->stack[f->depth++]=grow_memory(m,delta);
            return m->status==MD_WASM_OK;
        }
        case 0xfc: {
            if (in->index<=TRUNC_SAT_LAST) {
                uint64_t operand=f->stack[--f->depth], result=0;
                unsigned width=in->index<4 ? 32u : 64u;
                bool is_signed=(in->index&1u)==0;
                double value=(in->index&2u) ? f64_from_bits(operand) :
                                                   (double)f32_from_bits(operand);
                if (!float_to_integer(value,is_signed,width,&result,true)) return false;
                f->stack[f->depth++]=result;
                return true;
            }
            if (in->index==BULK_DATA_DROP) {
                m->dropped_segments[(size_t)in->value]=true;
                return true;
            }
            if (in->index==BULK_MEMORY_INIT) {
                uint32_t length=(uint32_t)f->stack[--f->depth];
                uint32_t source=(uint32_t)f->stack[--f->depth];
                uint32_t destination=(uint32_t)f->stack[--f->depth];
                size_t segment_index=(size_t)in->value;
                const Data *segment=&mod->segments[segment_index];
                size_t available=m->dropped_segments[segment_index] ? 0 : segment->source.size;
                uint8_t *to=address(m,destination,length);
                if (!to || source>available || length>available-source || !charge(m,length))
                    return false;
                if (length) memcpy(to,segment->source.data+source,length);
                return true;
            }
            if (in->index==BULK_ELEMENT_DROP) {
                m->dropped_elements[(size_t)in->value]=true;
                return true;
            }
            if (in->index==BULK_TABLE_INIT) {
                uint32_t length=(uint32_t)f->stack[--f->depth];
                uint32_t source=(uint32_t)f->stack[--f->depth];
                uint32_t destination=(uint32_t)f->stack[--f->depth];
                size_t segment_index=(size_t)in->value;
                const Element *segment=&mod->elements[segment_index];
                uint32_t available=m->dropped_elements[segment_index] ? 0 : segment->count;
                uint32_t table=in->alternate;
                if (!table_range(m,table,destination,length) ||
                    source>available || length>available-source ||
                    !charge(m,(uint64_t)source+length)) return false;
                Cursor entries={mod->binary+segment->bytes,mod->binary+mod->binary_length,MD_WASM_OK};
                for (uint32_t i=0; i<source; ++i)
                    (void)element_value(&entries,segment->type,segment->expressions);
                if (entries.status!=MD_WASM_OK) return false;
                for (uint32_t i=0; i<length; ++i) {
                    uint64_t reference=element_value(&entries,segment->type,segment->expressions);
                    if (entries.status!=MD_WASM_OK ||
                        !table_reference_valid(mod,table,reference))
                        return false;
                    *table_entry(m,table,destination+i)=(uintptr_t)reference;
                }
                return true;
            }
            if (in->index==BULK_TABLE_COPY) {
                uint32_t length=(uint32_t)f->stack[--f->depth];
                uint32_t source=(uint32_t)f->stack[--f->depth];
                uint32_t destination=(uint32_t)f->stack[--f->depth];
                uint32_t destination_table=in->alternate,source_table=(uint32_t)in->value;
                if (!table_range(m,destination_table,destination,length) ||
                    !table_range(m,source_table,source,length) ||
                    !charge(m,length)) return false;
                memmove(table_entry(m,destination_table,destination),
                        table_entry(m,source_table,source),
                        (size_t)length*sizeof m->table_entries[0]);
                return true;
            }
            if (in->index==BULK_TABLE_SIZE) {
                f->stack[f->depth++]=m->table_sizes[in->alternate];
                return true;
            }
            if (in->index==BULK_TABLE_GROW) {
                uint32_t delta=(uint32_t)f->stack[--f->depth];
                uint64_t reference=f->stack[--f->depth];
                uint32_t previous;
                if (!grow_table(m,in->alternate,delta,reference,&previous)) return false;
                f->stack[f->depth++]=previous;
                return true;
            }
            if (in->index==BULK_TABLE_FILL) {
                uint32_t length=(uint32_t)f->stack[--f->depth];
                uint64_t reference=f->stack[--f->depth];
                uint32_t destination=(uint32_t)f->stack[--f->depth];
                uint32_t table=in->alternate;
                if (!table_range(m,table,destination,length) ||
                    !table_reference_valid(mod,table,reference) || !charge(m,length)) return false;
                for (uint32_t i=0; i<length; ++i)
                    *table_entry(m,table,destination+i)=(uintptr_t)reference;
                return true;
            }
            uint32_t length=(uint32_t)f->stack[--f->depth];
            if (in->index==BULK_MEMORY_COPY) {
                uint32_t source=(uint32_t)f->stack[--f->depth];
                uint32_t destination=(uint32_t)f->stack[--f->depth];
                uint8_t *to=address(m,destination,length);
                uint8_t *from=address(m,source,length);
                if (!to || !from || !charge(m,length)) return false;
                memmove(to,from,length);
                return true;
            }
            if (in->index==BULK_MEMORY_FILL) {
                uint8_t value=(uint8_t)f->stack[--f->depth];
                uint32_t destination=(uint32_t)f->stack[--f->depth];
                uint8_t *to=address(m,destination,length);
                if (!to || !charge(m,length)) return false;
                memset(to,value,length);
                return true;
            }
            return false;
        }
        case 0x41: case 0x42: case 0x43: case 0x44:
            f->stack[f->depth++]=in->value;return true;
        default: return false;
    }
}

static bool invoke(Machine *m, uint32_t index, const uint64_t arguments[],
                   unsigned depth, uint64_t *result)
{
    if (depth>=CALL_LIMIT) {m->status=MD_WASM_LIMIT;return false;}
    const Module *mod=&m->program->module;
    const Function *function=&mod->functions[index];
    const Signature *signature=&mod->types[function->type];
    if (function->host) {
        *result=virtual_call(m,function->host,arguments);
        return m->status==MD_WASM_OK;
    }
    Frame *f=calloc(1,sizeof *f);
    if (!f) {m->status=MD_WASM_NO_MEMORY;return false;}
    const FunctionCode *range=&m->program->ranges[index];
    if (signature->count) memcpy(f->locals,arguments,signature->count*sizeof arguments[0]);
    for (size_t i=signature->count; i<range->locals; ++i)
        if (range->reference_locals[i>>5]&(UINT32_C(1)<<(i&31u))) f->locals[i]=WASM_REF_NULL;
    f->pc=range->first;
    f->levels=1;
    f->control[0]=(FrameControl){range->first,range->end-1u,0,0,signature->result};
    while (f->levels && !m->exited && m->status==MD_WASM_OK) {
        if (f->pc>=range->end) {m->status=MD_WASM_TRAP;break;}
        if (!charge(m,1)) break;
        ++m->instructions;
        const Instruction *instruction=&m->program->instructions[f->pc++];
        if (!execute_instruction(m,f,instruction,depth) && m->status==MD_WASM_OK) {
            m->status=MD_WASM_TRAP;
            break;
        }
    }
    if (signature->result && !m->exited && m->status==MD_WASM_OK) *result=f->stack[f->depth-1u];
    free(f);
    return m->status==MD_WASM_OK;
}

static bool initialize(Machine *m)
{
    const Module *mod=&m->program->module;
    m->status=MD_WASM_OK;
    m->pages=mod->pages;
    m->table_total=mod->table_capacity;
    for (size_t i=0; i<mod->table_count; ++i) {
        m->table_offsets[i]=mod->tables[i].offset;
        m->table_sizes[i]=mod->tables[i].initial_size;
    }
    if (mod->memory) {
        size_t bytes=(size_t)m->pages*PAGE_BYTES;
        m->memory=calloc(bytes ? bytes : 1,1);
        if (!m->memory) {m->status=MD_WASM_NO_MEMORY;return false;}
    }
    memcpy(m->table_entries,mod->table_entries,
           m->table_total*sizeof mod->table_entries[0]);
    for (size_t i=0; i<mod->global_count; ++i) m->globals[i]=mod->globals[i].bits;
    for (size_t i=0; i<mod->element_count; ++i)
        if (!mod->elements[i].passive) m->dropped_elements[i]=true;
    for (size_t i=0; i<mod->segment_count; ++i) {
        const Data *segment=&mod->segments[i];
        if (segment->passive) continue;
        uint8_t *dest=address(m,segment->offset,segment->source.size);
        if (!dest) {m->status=MD_WASM_TRAP;return false;}
        if (segment->source.size) memcpy(dest,segment->source.data,segment->source.size);
        m->dropped_segments[i]=true;
    }
    for (size_t i=0; i<4; ++i) m->standard[i]=true;
    if (mod->has_start) {
        uint64_t ignored=0;
        if (!invoke(m,mod->start_function,NULL,0,&ignored)) return false;
    }
    return true;
}

static char ascii_lower(char ch)
{
    return ch>='A' && ch<='Z' ? (char)(ch-'A'+'a') : ch;
}

static bool safe_basename(const char *name)
{
    if (!name) return false;
    char key[MD_WASM_NAME_LIMIT+1u];
    size_t length=0;
    for (;name[length];++length) {
        if (length==MD_WASM_NAME_LIMIT) return false;
        char ch=ascii_lower(name[length]);
        bool ordinary=(ch>='a' && ch<='z') || (ch>='0' && ch<='9');
        if (!ordinary && (!length || (ch!='.' && ch!='_' && ch!='-'))) return false;
        key[length]=ch;
    }
    if (!length || key[length-1u]=='.') return false;
    key[length]='\0';
    if (!strcmp(key,"receipt.json")) return false;
    char *dot=strchr(key,'.');
    if (dot) *dot='\0';
    if (!strcmp(key,"con") || !strcmp(key,"prn") || !strcmp(key,"aux") || !strcmp(key,"nul"))
        return false;
    return strlen(key)!=4 || key[3]<'1' || key[3]>'9' ||
           (memcmp(key,"com",3) && memcmp(key,"lpt",3));
}

static bool same_basename(const char *a, const char *b)
{
    while (*a && ascii_lower(*a)==ascii_lower(*b)) {++a;++b;}
    return *a==*b;
}

static MdWasmStatus check_request(const MdWasmRequest *request)
{
    if (!request || (request->stdin_length && !request->stdin_bytes)) return MD_WASM_INVALID;
    if (request->file_count>MD_WASM_FILE_LIMIT || request->stdin_length>MD_WASM_BYTE_LIMIT ||
        request->fuel>MD_WASM_MAX_FUEL) return MD_WASM_LIMIT;
    for (size_t i=0; i<request->file_count; ++i) {
        if (!safe_basename(request->files[i])) return MD_WASM_INVALID;
        for (size_t j=0; j<i; ++j)
            if (same_basename(request->files[i],request->files[j])) return MD_WASM_INVALID;
    }
    return MD_WASM_OK;
}

MdWasmStatus md_wasm_evaluate(const uint8_t *module, size_t bytes, const char *export_name,
                             const MdWasmValue *arguments, size_t argument_count, uint64_t fuel,
                             MdWasmValue *out, uint64_t *instructions)
{
    if (!out || !export_name || (argument_count && !arguments)) return MD_WASM_INVALID;
    *out=(MdWasmValue){0};
    if (instructions) *instructions=0;
    if (fuel>MD_WASM_MAX_FUEL || argument_count>MD_WASM_ARGUMENT_LIMIT) return MD_WASM_LIMIT;
    Program program={0};
    MdWasmStatus status=load_program(module,bytes,&program);
    const Export *function=status==MD_WASM_OK ? exported(&program.module,0,export_name) : NULL;
    if (status==MD_WASM_OK && (program.module.import_count || !function)) status=MD_WASM_UNSUPPORTED;
    if (status==MD_WASM_OK) {
        const Signature *sig=&program.module.types[program.module.functions[function->index].type];
        if (sig->count!=argument_count) status=MD_WASM_INVALID;
        else if (function_reference_type(sig->result)) status=MD_WASM_UNSUPPORTED;
        uint64_t values[MD_WASM_ARGUMENT_LIMIT];
        for (size_t i=0; i<argument_count && status==MD_WASM_OK; ++i) {
            uint8_t wasm_type=sig->parameters[i];
            if (reference_type(wasm_type)) {
                if (function_reference_type(wasm_type)) {status=MD_WASM_UNSUPPORTED;break;}
                uint64_t pointer=arguments[i].bits;
                if (arguments[i].type!=MD_WASM_EXTERNREF || pointer>(uint64_t)UINTPTR_MAX ||
                    pointer==WASM_REF_NULL) {
                    status=MD_WASM_INVALID;
                    break;
                }
                uint8_t actual=pointer ? TYPE_NONNULL_EXTERNREF : TYPE_EXTERNREF;
                if (!type_compatible(wasm_type,actual)) status=MD_WASM_INVALID;
                else values[i]=pointer ? pointer : WASM_REF_NULL;
                continue;
            }
            MdWasmType kind=wasm_type==TYPE_I32 ? MD_WASM_I32 :
                            wasm_type==TYPE_I64 ? MD_WASM_I64 :
                            wasm_type==TYPE_F32 ? MD_WASM_F32 : MD_WASM_F64;
            if (arguments[i].type!=kind ||
                ((kind==MD_WASM_I32 || kind==MD_WASM_F32) && arguments[i].bits>UINT32_MAX))
                status=MD_WASM_INVALID;
            else values[i]=arguments[i].bits;
        }
        if (status==MD_WASM_OK) {
            Machine machine={.program=&program,.fuel=fuel ? fuel : MD_WASM_DEFAULT_FUEL};
            uint64_t result=0;
            if (initialize(&machine)) (void)invoke(&machine,function->index,values,0,&result);
            status=machine.status;
            free(machine.memory);
            if (instructions) *instructions=machine.instructions;
            if (status==MD_WASM_OK && reference_type(sig->result)) {
                if (result!=WASM_REF_NULL && result>(uint64_t)UINTPTR_MAX) status=MD_WASM_TRAP;
                else if (sig->result==TYPE_NONNULL_EXTERNREF && result==WASM_REF_NULL)
                    status=MD_WASM_TRAP;
                else *out=(MdWasmValue){MD_WASM_EXTERNREF,
                                        result==WASM_REF_NULL ? 0 : result};
            } else if (status==MD_WASM_OK) {
                *out=(MdWasmValue){sig->result==TYPE_I32 ? MD_WASM_I32 :
                    sig->result==TYPE_I64 ? MD_WASM_I64 : sig->result==TYPE_F32 ? MD_WASM_F32 :
                    sig->result==TYPE_F64 ? MD_WASM_F64 : MD_WASM_VOID,result};
            }
        }
    }
    free(program.instructions);
    return status;
}

MdWasmStatus md_wasm_run(const uint8_t *module, size_t bytes, const MdWasmRequest *request,
                        MdWasmObservation *out)
{
    if (!out) return MD_WASM_INVALID;
    *out=(MdWasmObservation){0};
    MdWasmStatus status=check_request(request);
    if (status!=MD_WASM_OK) return status;
    Program program={0};
    status=load_program(module,bytes,&program);
    const Export *fn=status==MD_WASM_OK ? entry(&program.module) : NULL;
    if (status==MD_WASM_OK && !fn) status=MD_WASM_UNSUPPORTED;
    if (status==MD_WASM_OK) {
        Machine m={.program=&program,.request=request,.output=out,
                   .fuel=request->fuel ? request->fuel : MD_WASM_DEFAULT_FUEL};
        uint64_t result=0;
        if (initialize(&m)) (void)invoke(&m,fn->index,NULL,0,&result);
        status=m.status;
        free(m.memory);
        out->instructions=m.instructions;
        out->exited=status==MD_WASM_OK;
        out->exit_code=m.exit_code;
        out->file_count=m.created_files;
        for (size_t i=0; i<request->file_count; ++i) {
            VirtualFile file=m.files[i];
            if (!file.bytes) continue;
            MdWasmArtifact *artifact=&out->files[file.order];
            size_t length=strlen(request->files[i])+1u;
            memcpy(artifact->name,request->files[i],length);
            artifact->data=(MdWasmBytes){file.bytes,file.length};
        }
    }
    free(program.instructions);
    return status;
}

void md_wasm_observation_release(MdWasmObservation *out)
{
    if (!out) return;
    free(out->stdout_data.bytes);
    free(out->stderr_data.bytes);
    for (size_t i=0; i<out->file_count; ++i) free(out->files[i].data.bytes);
    *out=(MdWasmObservation){0};
}

/* Original deterministic CSV aggregation programs from Rust CSV WASI v2.
   They consume the rows in the packet and do not contain the input or result.
   COUNT SHA-256 441718935aea698bcc0ac73b92a75825609515cca2e3ea9f19037731be9fa72c.
   SUM SHA-256 f69aeb421b76fe209176c681c4d09007f321206a3c5a85f31e5baaf8cd3d9013. */
static const uint8_t csv_count_module[]={
    0x00,0x61,0x73,0x6d,0x01,0x00,0x00,0x00,0x01,0x28,0x06,0x60,0x04,0x7f,0x7f,0x7f,
    0x7f,0x01,0x7f,0x60,0x09,0x7f,0x7f,0x7f,0x7f,0x7f,0x7e,0x7e,0x7f,0x7f,0x01,0x7f,
    0x60,0x01,0x7f,0x00,0x60,0x03,0x7f,0x7f,0x7f,0x00,0x60,0x02,0x7f,0x7e,0x00,0x60,
    0x00,0x00,0x02,0x8a,0x01,0x04,0x16,0x77,0x61,0x73,0x69,0x5f,0x73,0x6e,0x61,0x70,
    0x73,0x68,0x6f,0x74,0x5f,0x70,0x72,0x65,0x76,0x69,0x65,0x77,0x31,0x07,0x66,0x64,
    0x5f,0x72,0x65,0x61,0x64,0x00,0x00,0x16,0x77,0x61,0x73,0x69,0x5f,0x73,0x6e,0x61,
    0x70,0x73,0x68,0x6f,0x74,0x5f,0x70,0x72,0x65,0x76,0x69,0x65,0x77,0x31,0x08,0x66,
    0x64,0x5f,0x77,0x72,0x69,0x74,0x65,0x00,0x00,0x16,0x77,0x61,0x73,0x69,0x5f,0x73,
    0x6e,0x61,0x70,0x73,0x68,0x6f,0x74,0x5f,0x70,0x72,0x65,0x76,0x69,0x65,0x77,0x31,
    0x09,0x70,0x61,0x74,0x68,0x5f,0x6f,0x70,0x65,0x6e,0x00,0x01,0x16,0x77,0x61,0x73,
    0x69,0x5f,0x73,0x6e,0x61,0x70,0x73,0x68,0x6f,0x74,0x5f,0x70,0x72,0x65,0x76,0x69,
    0x65,0x77,0x31,0x09,0x70,0x72,0x6f,0x63,0x5f,0x65,0x78,0x69,0x74,0x00,0x02,0x03,
    0x04,0x03,0x03,0x04,0x05,0x05,0x04,0x01,0x01,0x02,0x02,0x07,0x13,0x02,0x06,0x6d,
    0x65,0x6d,0x6f,0x72,0x79,0x02,0x00,0x06,0x5f,0x73,0x74,0x61,0x72,0x74,0x00,0x06,
    0x0a,0xca,0x05,0x03,0x32,0x00,0x41,0x00,0x20,0x01,0x36,0x00,0x00,0x41,0x00,0x20,
    0x02,0x36,0x00,0x04,0x20,0x00,0x41,0x00,0x41,0x01,0x41,0x08,0x10,0x01,0x04,0x40,
    0x41,0x05,0x10,0x03,0x00,0x0b,0x41,0x08,0x28,0x00,0x00,0x20,0x02,0x47,0x04,0x40,
    0x41,0x05,0x10,0x03,0x00,0x0b,0x0b,0x61,0x01,0x02,0x7f,0x20,0x01,0x42,0x00,0x53,
    0x21,0x03,0x20,0x03,0x04,0x40,0x42,0x00,0x20,0x01,0x7d,0x21,0x01,0x0b,0x41,0xa0,
    0x0b,0x21,0x02,0x03,0x40,0x20,0x02,0x41,0x01,0x6b,0x21,0x02,0x20,0x02,0x20,0x01,
    0x42,0x0a,0x82,0xa7,0x41,0x30,0x6a,0x3a,0x00,0x00,0x20,0x01,0x42,0x0a,0x80,0x21,
    0x01,0x20,0x01,0x42,0x00,0x52,0x0d,0x00,0x0b,0x20,0x03,0x04,0x40,0x20,0x02,0x41,
    0x01,0x6b,0x21,0x02,0x20,0x02,0x41,0x2d,0x3a,0x00,0x00,0x0b,0x20,0x00,0x20,0x02,
    0x41,0xa0,0x0b,0x20,0x02,0x6b,0x10,0x04,0x0b,0xb2,0x04,0x02,0x0a,0x7f,0x03,0x7e,
    0x41,0x00,0x41,0x80,0xc0,0x00,0x36,0x00,0x00,0x41,0x00,0x41,0x80,0x80,0x04,0x36,
    0x00,0x04,0x41,0x00,0x41,0x00,0x41,0x01,0x41,0x08,0x10,0x00,0x04,0x40,0x41,0x03,
    0x10,0x03,0x00,0x0b,0x41,0x08,0x28,0x00,0x00,0x21,0x00,0x20,0x00,0x41,0x90,0x03,
    0x49,0x04,0x40,0x41,0x03,0x10,0x03,0x00,0x0b,0x41,0x80,0xc0,0x00,0x28,0x00,0x00,
    0x20,0x00,0x47,0x04,0x40,0x41,0x03,0x10,0x03,0x00,0x0b,0x41,0x80,0xc0,0x00,0x28,
    0x00,0x04,0x21,0x01,0x20,0x01,0x45,0x04,0x40,0x41,0x03,0x10,0x03,0x00,0x0b,0x20,
    0x01,0x41,0x80,0x20,0x4b,0x04,0x40,0x41,0x03,0x10,0x03,0x00,0x0b,0x41,0x80,0xc0,
    0x00,0x28,0x00,0x08,0x21,0x02,0x20,0x02,0x45,0x04,0x40,0x41,0x03,0x10,0x03,0x00,
    0x0b,0x20,0x02,0x41,0x30,0x4b,0x04,0x40,0x41,0x03,0x10,0x03,0x00,0x0b,0x20,0x01,
    0x41,0x0c,0x6c,0x41,0x90,0x03,0x6a,0x21,0x03,0x41,0x80,0xc0,0x00,0x28,0x00,0x0c,
    0x41,0xa0,0x02,0x4b,0x04,0x40,0x41,0x03,0x10,0x03,0x00,0x0b,0x20,0x03,0x41,0x80,
    0xc0,0x00,0x28,0x00,0x0c,0x6a,0x20,0x00,0x4b,0x04,0x40,0x41,0x03,0x10,0x03,0x00,
    0x0b,0x02,0x40,0x03,0x40,0x20,0x04,0x20,0x01,0x4f,0x0d,0x01,0x20,0x04,0x41,0x0c,
    0x6c,0x41,0x90,0xc3,0x00,0x6a,0x21,0x05,0x20,0x05,0x28,0x00,0x00,0x20,0x02,0x4f,
    0x04,0x40,0x41,0x03,0x10,0x03,0x00,0x0b,0x20,0x05,0x28,0x00,0x00,0x41,0x10,0x6c,
    0x41,0x80,0x02,0x6a,0x21,0x06,0x20,0x06,0x29,0x00,0x00,0x21,0x0a,0x42,0x01,0x21,
    0x0b,0x20,0x0a,0x20,0x0b,0x7c,0x21,0x0c,0x20,0x06,0x20,0x06,0x29,0x00,0x08,0x20,
    0x0b,0x42,0x3f,0x87,0x7c,0x20,0x0c,0x20,0x0a,0x54,0xad,0x7c,0x37,0x00,0x08,0x20,
    0x06,0x20,0x0c,0x37,0x00,0x00,0x20,0x04,0x41,0x01,0x6a,0x21,0x04,0x0c,0x00,0x0b,
    0x0b,0x41,0x00,0x21,0x04,0x02,0x40,0x03,0x40,0x20,0x04,0x20,0x02,0x4f,0x0d,0x01,
    0x20,0x04,0x41,0x10,0x6c,0x41,0x80,0x02,0x6a,0x21,0x06,0x20,0x06,0x29,0x00,0x08,
    0x20,0x06,0x29,0x00,0x00,0x42,0x3f,0x87,0x52,0x04,0x40,0x41,0x02,0x41,0xc0,0x09,
    0x41,0x3c,0x10,0x04,0x41,0x02,0x10,0x03,0x00,0x0b,0x20,0x04,0x41,0x01,0x6a,0x21,
    0x04,0x0c,0x00,0x0b,0x0b,0x41,0x03,0x41,0x00,0x41,0x80,0x08,0x41,0x0b,0x41,0x01,
    0x42,0xc0,0x00,0x42,0x00,0x41,0x00,0x41,0x0c,0x10,0x02,0x04,0x40,0x41,0x05,0x10,
    0x03,0x00,0x0b,0x41,0x0c,0x28,0x00,0x00,0x21,0x07,0x20,0x07,0x41,0x80,0xc0,0x00,
    0x20,0x03,0x6a,0x41,0x80,0xc0,0x00,0x28,0x00,0x0c,0x10,0x04,0x41,0x00,0x21,0x04,
    0x02,0x40,0x03,0x40,0x20,0x04,0x20,0x02,0x4f,0x0d,0x01,0x20,0x04,0x41,0x08,0x6c,
    0x41,0x90,0xc0,0x00,0x6a,0x21,0x05,0x20,0x05,0x28,0x00,0x00,0x21,0x08,0x20,0x05,
    0x28,0x00,0x04,0x21,0x09,0x20,0x08,0x20,0x00,0x4b,0x04,0x40,0x41,0x03,0x10,0x03,
    0x00,0x0b,0x20,0x09,0x20,0x00,0x20,0x08,0x6b,0x4b,0x04,0x40,0x41,0x03,0x10,0x03,
    0x00,0x0b,0x20,0x07,0x41,0x80,0xc0,0x00,0x20,0x08,0x6a,0x20,0x09,0x10,0x04,0x20,
    0x07,0x20,0x04,0x41,0x10,0x6c,0x41,0x80,0x02,0x6a,0x29,0x00,0x00,0x10,0x05,0x20,
    0x07,0x41,0xc0,0x0a,0x41,0x01,0x10,0x04,0x20,0x04,0x41,0x01,0x6a,0x21,0x04,0x0c,
    0x00,0x0b,0x0b,0x41,0x01,0x41,0xc0,0x08,0x41,0x2a,0x10,0x04,0x0b,0x0b,0x8b,0x01,
    0x04,0x00,0x41,0x80,0x08,0x0b,0x0b,0x73,0x75,0x6d,0x6d,0x61,0x72,0x79,0x2e,0x63,
    0x73,0x76,0x00,0x41,0xc0,0x08,0x0b,0x2a,0xe9,0x9b,0x86,0xe8,0xa8,0x88,0xe3,0x81,
    0x8c,0xe5,0xae,0x8c,0xe4,0xba,0x86,0xe3,0x81,0x97,0xe3,0x81,0xbe,0xe3,0x81,0x97,
    0xe3,0x81,0x9f,0xe3,0x80,0x82,0x73,0x75,0x6d,0x6d,0x61,0x72,0x79,0x2e,0x63,0x73,
    0x76,0x0a,0x00,0x41,0xc0,0x09,0x0b,0x3c,0xe6,0x95,0xb4,0xe6,0x95,0xb0,0xe3,0x81,
    0xae,0xe5,0x90,0x88,0xe8,0xa8,0x88,0xe3,0x81,0x8c,0x36,0x34,0xe3,0x83,0x93,0xe3,
    0x83,0x83,0xe3,0x83,0x88,0xe3,0x81,0xae,0xe7,0xaf,0x84,0xe5,0x9b,0xb2,0xe3,0x82,
    0x92,0xe8,0xb6,0x85,0xe3,0x81,0x88,0xe3,0x81,0xbe,0xe3,0x81,0x97,0xe3,0x81,0x9f,
    0xe3,0x80,0x82,0x0a,0x00,0x41,0xc0,0x0a,0x0b,0x01,0x0a,
};
static const uint8_t csv_sum_module[]={
    0x00,0x61,0x73,0x6d,0x01,0x00,0x00,0x00,0x01,0x28,0x06,0x60,0x04,0x7f,0x7f,0x7f,
    0x7f,0x01,0x7f,0x60,0x09,0x7f,0x7f,0x7f,0x7f,0x7f,0x7e,0x7e,0x7f,0x7f,0x01,0x7f,
    0x60,0x01,0x7f,0x00,0x60,0x03,0x7f,0x7f,0x7f,0x00,0x60,0x02,0x7f,0x7e,0x00,0x60,
    0x00,0x00,0x02,0x8a,0x01,0x04,0x16,0x77,0x61,0x73,0x69,0x5f,0x73,0x6e,0x61,0x70,
    0x73,0x68,0x6f,0x74,0x5f,0x70,0x72,0x65,0x76,0x69,0x65,0x77,0x31,0x07,0x66,0x64,
    0x5f,0x72,0x65,0x61,0x64,0x00,0x00,0x16,0x77,0x61,0x73,0x69,0x5f,0x73,0x6e,0x61,
    0x70,0x73,0x68,0x6f,0x74,0x5f,0x70,0x72,0x65,0x76,0x69,0x65,0x77,0x31,0x08,0x66,
    0x64,0x5f,0x77,0x72,0x69,0x74,0x65,0x00,0x00,0x16,0x77,0x61,0x73,0x69,0x5f,0x73,
    0x6e,0x61,0x70,0x73,0x68,0x6f,0x74,0x5f,0x70,0x72,0x65,0x76,0x69,0x65,0x77,0x31,
    0x09,0x70,0x61,0x74,0x68,0x5f,0x6f,0x70,0x65,0x6e,0x00,0x01,0x16,0x77,0x61,0x73,
    0x69,0x5f,0x73,0x6e,0x61,0x70,0x73,0x68,0x6f,0x74,0x5f,0x70,0x72,0x65,0x76,0x69,
    0x65,0x77,0x31,0x09,0x70,0x72,0x6f,0x63,0x5f,0x65,0x78,0x69,0x74,0x00,0x02,0x03,
    0x04,0x03,0x03,0x04,0x05,0x05,0x04,0x01,0x01,0x02,0x02,0x07,0x13,0x02,0x06,0x6d,
    0x65,0x6d,0x6f,0x72,0x79,0x02,0x00,0x06,0x5f,0x73,0x74,0x61,0x72,0x74,0x00,0x06,
    0x0a,0xcd,0x05,0x03,0x32,0x00,0x41,0x00,0x20,0x01,0x36,0x00,0x00,0x41,0x00,0x20,
    0x02,0x36,0x00,0x04,0x20,0x00,0x41,0x00,0x41,0x01,0x41,0x08,0x10,0x01,0x04,0x40,
    0x41,0x05,0x10,0x03,0x00,0x0b,0x41,0x08,0x28,0x00,0x00,0x20,0x02,0x47,0x04,0x40,
    0x41,0x05,0x10,0x03,0x00,0x0b,0x0b,0x61,0x01,0x02,0x7f,0x20,0x01,0x42,0x00,0x53,
    0x21,0x03,0x20,0x03,0x04,0x40,0x42,0x00,0x20,0x01,0x7d,0x21,0x01,0x0b,0x41,0xa0,
    0x0b,0x21,0x02,0x03,0x40,0x20,0x02,0x41,0x01,0x6b,0x21,0x02,0x20,0x02,0x20,0x01,
    0x42,0x0a,0x82,0xa7,0x41,0x30,0x6a,0x3a,0x00,0x00,0x20,0x01,0x42,0x0a,0x80,0x21,
    0x01,0x20,0x01,0x42,0x00,0x52,0x0d,0x00,0x0b,0x20,0x03,0x04,0x40,0x20,0x02,0x41,
    0x01,0x6b,0x21,0x02,0x20,0x02,0x41,0x2d,0x3a,0x00,0x00,0x0b,0x20,0x00,0x20,0x02,
    0x41,0xa0,0x0b,0x20,0x02,0x6b,0x10,0x04,0x0b,0xb5,0x04,0x02,0x0a,0x7f,0x03,0x7e,
    0x41,0x00,0x41,0x80,0xc0,0x00,0x36,0x00,0x00,0x41,0x00,0x41,0x80,0x80,0x04,0x36,
    0x00,0x04,0x41,0x00,0x41,0x00,0x41,0x01,0x41,0x08,0x10,0x00,0x04,0x40,0x41,0x03,
    0x10,0x03,0x00,0x0b,0x41,0x08,0x28,0x00,0x00,0x21,0x00,0x20,0x00,0x41,0x90,0x03,
    0x49,0x04,0x40,0x41,0x03,0x10,0x03,0x00,0x0b,0x41,0x80,0xc0,0x00,0x28,0x00,0x00,
    0x20,0x00,0x47,0x04,0x40,0x41,0x03,0x10,0x03,0x00,0x0b,0x41,0x80,0xc0,0x00,0x28,
    0x00,0x04,0x21,0x01,0x20,0x01,0x45,0x04,0x40,0x41,0x03,0x10,0x03,0x00,0x0b,0x20,
    0x01,0x41,0x80,0x20,0x4b,0x04,0x40,0x41,0x03,0x10,0x03,0x00,0x0b,0x41,0x80,0xc0,
    0x00,0x28,0x00,0x08,0x21,0x02,0x20,0x02,0x45,0x04,0x40,0x41,0x03,0x10,0x03,0x00,
    0x0b,0x20,0x02,0x41,0x30,0x4b,0x04,0x40,0x41,0x03,0x10,0x03,0x00,0x0b,0x20,0x01,
    0x41,0x0c,0x6c,0x41,0x90,0x03,0x6a,0x21,0x03,0x41,0x80,0xc0,0x00,0x28,0x00,0x0c,
    0x41,0xa0,0x02,0x4b,0x04,0x40,0x41,0x03,0x10,0x03,0x00,0x0b,0x20,0x03,0x41,0x80,
    0xc0,0x00,0x28,0x00,0x0c,0x6a,0x20,0x00,0x4b,0x04,0x40,0x41,0x03,0x10,0x03,0x00,
    0x0b,0x02,0x40,0x03,0x40,0x20,0x04,0x20,0x01,0x4f,0x0d,0x01,0x20,0x04,0x41,0x0c,
    0x6c,0x41,0x90,0xc3,0x00,0x6a,0x21,0x05,0x20,0x05,0x28,0x00,0x00,0x20,0x02,0x4f,
    0x04,0x40,0x41,0x03,0x10,0x03,0x00,0x0b,0x20,0x05,0x28,0x00,0x00,0x41,0x10,0x6c,
    0x41,0x80,0x02,0x6a,0x21,0x06,0x20,0x06,0x29,0x00,0x00,0x21,0x0a,0x20,0x05,0x29,
    0x00,0x04,0x21,0x0b,0x20,0x0a,0x20,0x0b,0x7c,0x21,0x0c,0x20,0x06,0x20,0x06,0x29,
    0x00,0x08,0x20,0x0b,0x42,0x3f,0x87,0x7c,0x20,0x0c,0x20,0x0a,0x54,0xad,0x7c,0x37,
    0x00,0x08,0x20,0x06,0x20,0x0c,0x37,0x00,0x00,0x20,0x04,0x41,0x01,0x6a,0x21,0x04,
    0x0c,0x00,0x0b,0x0b,0x41,0x00,0x21,0x04,0x02,0x40,0x03,0x40,0x20,0x04,0x20,0x02,
    0x4f,0x0d,0x01,0x20,0x04,0x41,0x10,0x6c,0x41,0x80,0x02,0x6a,0x21,0x06,0x20,0x06,
    0x29,0x00,0x08,0x20,0x06,0x29,0x00,0x00,0x42,0x3f,0x87,0x52,0x04,0x40,0x41,0x02,
    0x41,0xc0,0x09,0x41,0x3c,0x10,0x04,0x41,0x02,0x10,0x03,0x00,0x0b,0x20,0x04,0x41,
    0x01,0x6a,0x21,0x04,0x0c,0x00,0x0b,0x0b,0x41,0x03,0x41,0x00,0x41,0x80,0x08,0x41,
    0x0b,0x41,0x01,0x42,0xc0,0x00,0x42,0x00,0x41,0x00,0x41,0x0c,0x10,0x02,0x04,0x40,
    0x41,0x05,0x10,0x03,0x00,0x0b,0x41,0x0c,0x28,0x00,0x00,0x21,0x07,0x20,0x07,0x41,
    0x80,0xc0,0x00,0x20,0x03,0x6a,0x41,0x80,0xc0,0x00,0x28,0x00,0x0c,0x10,0x04,0x41,
    0x00,0x21,0x04,0x02,0x40,0x03,0x40,0x20,0x04,0x20,0x02,0x4f,0x0d,0x01,0x20,0x04,
    0x41,0x08,0x6c,0x41,0x90,0xc0,0x00,0x6a,0x21,0x05,0x20,0x05,0x28,0x00,0x00,0x21,
    0x08,0x20,0x05,0x28,0x00,0x04,0x21,0x09,0x20,0x08,0x20,0x00,0x4b,0x04,0x40,0x41,
    0x03,0x10,0x03,0x00,0x0b,0x20,0x09,0x20,0x00,0x20,0x08,0x6b,0x4b,0x04,0x40,0x41,
    0x03,0x10,0x03,0x00,0x0b,0x20,0x07,0x41,0x80,0xc0,0x00,0x20,0x08,0x6a,0x20,0x09,
    0x10,0x04,0x20,0x07,0x20,0x04,0x41,0x10,0x6c,0x41,0x80,0x02,0x6a,0x29,0x00,0x00,
    0x10,0x05,0x20,0x07,0x41,0xc0,0x0a,0x41,0x01,0x10,0x04,0x20,0x04,0x41,0x01,0x6a,
    0x21,0x04,0x0c,0x00,0x0b,0x0b,0x41,0x01,0x41,0xc0,0x08,0x41,0x2a,0x10,0x04,0x0b,
    0x0b,0x8b,0x01,0x04,0x00,0x41,0x80,0x08,0x0b,0x0b,0x73,0x75,0x6d,0x6d,0x61,0x72,
    0x79,0x2e,0x63,0x73,0x76,0x00,0x41,0xc0,0x08,0x0b,0x2a,0xe9,0x9b,0x86,0xe8,0xa8,
    0x88,0xe3,0x81,0x8c,0xe5,0xae,0x8c,0xe4,0xba,0x86,0xe3,0x81,0x97,0xe3,0x81,0xbe,
    0xe3,0x81,0x97,0xe3,0x81,0x9f,0xe3,0x80,0x82,0x73,0x75,0x6d,0x6d,0x61,0x72,0x79,
    0x2e,0x63,0x73,0x76,0x0a,0x00,0x41,0xc0,0x09,0x0b,0x3c,0xe6,0x95,0xb4,0xe6,0x95,
    0xb0,0xe3,0x81,0xae,0xe5,0x90,0x88,0xe8,0xa8,0x88,0xe3,0x81,0x8c,0x36,0x34,0xe3,
    0x83,0x93,0xe3,0x83,0x83,0xe3,0x83,0x88,0xe3,0x81,0xae,0xe7,0xaf,0x84,0xe5,0x9b,
    0xb2,0xe3,0x82,0x92,0xe8,0xb6,0x85,0xe3,0x81,0x88,0xe3,0x81,0xbe,0xe3,0x81,0x97,
    0xe3,0x81,0x9f,0xe3,0x80,0x82,0x0a,0x00,0x41,0xc0,0x0a,0x0b,0x01,0x0a,
};

enum {
    CSV_GROUPS=48, CSV_LABEL=128, CSV_HEADER=16, CSV_DESCRIPTOR=8,
    CSV_ROWS=4096, CSV_ROW=12, CSV_ROW_START=CSV_HEADER+CSV_GROUPS*CSV_DESCRIPTOR
};

typedef struct { uint8_t *data; size_t length; } Packet;

static bool append(Packet *p, const void *bytes, size_t n)
{
    if (n>MD_WASM_BYTE_LIMIT-p->length) return false;
    memcpy(p->data+p->length,bytes,n);
    p->length+=n;
    return true;
}

static bool csv_field(Packet *p, const char *value, size_t len)
{
    if (!memchr(value,',',len) && !memchr(value,'"',len)) return append(p,value,len);
    if (!append(p,"\"",1)) return false;
    for (size_t i=0; i<len; ++i) {
        if (value[i]=='"' && !append(p,"\"",1)) return false;
        if (!append(p,value+i,1)) return false;
    }
    return append(p,"\"",1);
}

static uint32_t codepoint(const char *p, size_t *width)
{
    unsigned char first=(unsigned char)p[0];
    if (first<0x80u) {
        *width=1;
        return first;
    }
    *width=first<0xe0u ? 2u : first<0xf0u ? 3u : 4u;
    uint32_t value=first&((1u<<(7u-*width))-1u);
    for (size_t i=1; i<*width; ++i) value=(value<<6)|((unsigned char)p[i]&0x3fu);
    return value;
}

static bool whitespace(uint32_t ch)
{
    return (ch>=9 && ch<=13) || ch==0x20 || ch==0x85 || ch==0xa0 || ch==0x1680 ||
           (ch>=0x2000 && ch<=0x200a) || ch==0x2028 || ch==0x2029 ||
           ch==0x202f || ch==0x205f || ch==0x3000;
}

static bool decimal(const char *text, size_t length, uint64_t *value)
{
    if (!length) return false;
    bool negative=text[0]=='-';
    if (negative || text[0]=='+') {++text;--length;}
    if (!length) return false;
    uint64_t limit=negative ? (uint64_t)INT64_MAX+1u : INT64_MAX;
    uint64_t number=0;
    for (size_t i=0; i<length; ++i) {
        if (text[i]<'0' || text[i]>'9') return false;
        unsigned digit=(unsigned)(text[i]-'0');
        if (number>(limit-digit)/10u) return false;
        number=number*10u+digit;
    }
    *value=negative ? 0u-number : number;
    return true;
}

static bool csv_label(const char *text, size_t size)
{
    if (!size || size>CSV_LABEL) return false;
    size_t start=size;
    for (size_t i=0; i<size;) {
        size_t n;
        uint32_t ch=codepoint(text+i,&n);
        if (ch<0x20 || (ch>=0x7f && ch<=0x9f)) return false;
        if (start==size && !whitespace(ch)) start=i;
        i+=n;
    }
    uint64_t unused;
    return start<size && (!strchr("=+-@",text[start]) || decimal(text+start,size-start,&unused));
}

static bool csv_number(const char *text, size_t size, uint64_t *value)
{
    size_t start=size, end=0;
    for (size_t i=0; i<size;) {
        size_t n;
        uint32_t ch=codepoint(text+i,&n);
        if (!whitespace(ch)) {
            if (start==size) start=i;
            end=i+n;
        }
        i+=n;
    }
    return start<end && decimal(text+start,end-start,value);
}

static bool recognized_column(const MdCsvTable *table, size_t target, char *buffer, size_t length)
{
    const MdCsvCell *cell=md_csv_cell(table,0,target);
    size_t index;
    return cell && md_csv_decode(table,cell,buffer,length) &&
           md_csv_column(table,buffer,cell->decoded_bytes,&index)==MD_CSV_OK && index==target;
}

static MdWasmStatus csv_packet(const MdCsvTable *table, size_t key, const size_t *sum,
                              MdCsvGroups *groups, Packet *packet)
{
    static const char label[]="集計値";
    char key_name[CSV_LABEL+1];
    const MdCsvCell *header=md_csv_cell(table,0,key);
    if (!recognized_column(table,key,key_name,sizeof key_name) ||
        !csv_label(key_name,header->decoded_bytes) || !strcmp(key_name,label))
        return MD_WASM_CSV_INVALID;
    if (sum && *sum>=table->columns) return MD_WASM_CSV_INVALID;

    MdCsvStatus status=md_csv_group(table,key,groups);
    if (status!=MD_CSV_OK) return status==MD_CSV_LIMIT ? MD_WASM_LIMIT :
        status==MD_CSV_NO_MEMORY ? MD_WASM_NO_MEMORY : MD_WASM_CSV_INVALID;
    if (!groups->count || groups->count>CSV_GROUPS) return MD_WASM_LIMIT;

    uint8_t group_of[CSV_ROWS+1];
    for (size_t i=0; i<groups->count; ++i) {
        const MdCsvGroup *group=&groups->groups[i];
        for (size_t j=0; j<group->count; ++j) group_of[groups->rows[group->offset+j]]=(uint8_t)i;
    }
    if (sum) {
        size_t capacity=1;
        for (size_t row=0; row<table->rows; ++row) {
            const MdCsvCell *c=md_csv_cell(table,row,*sum);
            if (!c) return MD_WASM_CSV_INVALID;
            if (c->decoded_bytes>=capacity) capacity=c->decoded_bytes+1u;
        }
        char *buffer=malloc(capacity);
        if (!buffer) return MD_WASM_NO_MEMORY;
        bool valid=recognized_column(table,*sum,buffer,capacity);
        for (size_t row=1; row<table->rows && valid; ++row) {
            const MdCsvCell *cell=md_csv_cell(table,row,*sum);
            uint64_t value=0;
            valid=md_csv_decode(table,cell,buffer,capacity) && csv_number(buffer,cell->decoded_bytes,&value);
            if (valid) store_le(packet->data+CSV_ROW_START+(row-1u)*CSV_ROW+4u,value,8);
        }
        free(buffer);
        if (!valid) return MD_WASM_CSV_INVALID;
    }
    for (size_t row=1; row<table->rows; ++row)
        store_le(packet->data+CSV_ROW_START+(row-1u)*CSV_ROW,group_of[row],4);
    if (!csv_field(packet,key_name,header->decoded_bytes) || !append(packet,",",1) ||
        !append(packet,label,sizeof label-1) || !append(packet,"\n",1)) return MD_WASM_LIMIT;
    size_t header_bytes=packet->length-(CSV_ROW_START+(table->rows-1u)*CSV_ROW);
    for (size_t i=0; i<groups->count; ++i) {
        const MdCsvCell *cell=md_csv_cell(table,groups->rows[groups->groups[i].offset],key);
        char name[CSV_LABEL+1];
        if (!cell || !md_csv_decode(table,cell,name,sizeof name) || !csv_label(name,cell->decoded_bytes))
            return MD_WASM_CSV_INVALID;
        size_t start=packet->length;
        if (!csv_field(packet,name,cell->decoded_bytes) || !append(packet,",",1))
            return MD_WASM_LIMIT;
        uint8_t *descriptor=packet->data+CSV_HEADER+CSV_DESCRIPTOR*i;
        store_le(descriptor,start,4);
        store_le(descriptor+4,packet->length-start,4);
    }
    store_le(packet->data,packet->length,4);
    store_le(packet->data+4,table->rows-1u,4);
    store_le(packet->data+8,groups->count,4);
    store_le(packet->data+12,header_bytes,4);
    return MD_WASM_OK;
}

MdWasmStatus md_wasm_csv_compile(const MdCsvTable *table, size_t group_column,
                               const size_t *sum_column, MdWasmProgram *out)
{
    if (!out) return MD_WASM_INVALID;
    *out=(MdWasmProgram){0};
    if (!table || table->rows<=1 || group_column>=table->columns) return MD_WASM_CSV_INVALID;
    if (table->rows>CSV_ROWS+1) return MD_WASM_LIMIT;
    Packet packet={calloc(MD_WASM_BYTE_LIMIT,1),CSV_ROW_START+(table->rows-1u)*CSV_ROW};
    if (!packet.data) return MD_WASM_NO_MEMORY;
    MdCsvGroups grouped={0};
    MdWasmStatus status=csv_packet(table,group_column,sum_column,&grouped,&packet);
    size_t count=grouped.count;
    md_csv_groups_release(&grouped);
    if (status!=MD_WASM_OK) {
        free(packet.data);
        return status;
    }
    const uint8_t *source=sum_column ? csv_sum_module : csv_count_module;
    size_t length=sum_column ? sizeof csv_sum_module : sizeof csv_count_module;
    uint8_t *compiled=malloc(length);
    if (!compiled) {
        free(packet.data);
        return MD_WASM_NO_MEMORY;
    }
    memcpy(compiled,source,length);
    *out=(MdWasmProgram){{compiled,length},{packet.data,packet.length},table->rows-1u,count};
    return MD_WASM_OK;
}

void md_wasm_program_release(MdWasmProgram *out)
{
    if (!out) return;
    free(out->module.bytes);
    free(out->stdin_data.bytes);
    *out=(MdWasmProgram){0};
}
