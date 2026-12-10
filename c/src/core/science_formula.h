#ifndef MD_SCIENCE_FORMULA_H
#define MD_SCIENCE_FORMULA_H

#include <stdbool.h>
#include <stddef.h>
#include <stdio.h>
#include <string.h>

/* A bounded presentation adapter. Physical domains and identities are checked by the caller. */
typedef struct {
    const char *at,*end;
    const char *angle;
    char *out;
    size_t used,capacity;
    bool rational_coefficients;
} MdFormulaText;

static bool formula_letter(char c)
{
    return (c>='a' && c<='z') || (c>='A' && c<='Z');
}

static bool formula_digit(char c)
{
    return c>='0' && c<='9';
}

static bool formula_take(MdFormulaText *text,const char *token)
{
    size_t n=strlen(token);
    if ((size_t)(text->end-text->at)<n || memcmp(text->at,token,n)) return false;
    text->at+=n;
    return true;
}

static bool formula_command(MdFormulaText *text,const char *token)
{
    const char *saved=text->at;
    if (!formula_take(text,token)) return false;
    if (text->at!=text->end && formula_letter(*text->at)) {
        text->at=saved;
        return false;
    }
    return true;
}

static bool formula_write(MdFormulaText *text,const char *source,size_t n)
{
    if (n>=text->capacity-text->used) return false;
    memcpy(text->out+text->used,source,n);
    text->used+=n;
    return true;
}

static bool formula_put(MdFormulaText *text,const char *token)
{
    return formula_write(text,token,strlen(token));
}

static bool formula_gap(MdFormulaText *text)
{
    bool line=false;
    for (;;) {
        while (text->at!=text->end && strchr(" \t\r\n",*text->at) && *text->at) {
            if (*text->at=='\r' || *text->at=='\n') line=true;
            ++text->at;
        }
        if (!formula_take(text," ") && !formula_take(text," ") && !formula_take(text," ") &&
            !formula_take(text,"\\,") && !formula_take(text,"\\:") && !formula_take(text,"\\;") &&
            !formula_take(text,"\\!") && !formula_take(text,"\\ ") &&
            !formula_command(text,"\\quad") && !formula_command(text,"\\qquad")) return line;
    }
}

static size_t formula_base_name(MdFormulaText *text,char name[65])
{
    static const struct {const char *tex,*unicode,*ascii;} letters[]={
        {"\\epsilon","ε","eps"},{"\\varepsilon","ϵ","eps"},{"\\mu","μ","mu"},
        {"\\pi","π","pi"},{"\\Phi","Φ","V"},{"\\phi","φ","V"},{"\\varphi","ϕ","V"},
        {"\\gamma","γ","gamma"},{"\\omega","ω","omega"},{"\\alpha","α","alpha"},{"\\theta","θ","theta"},
        {"\\Delta","Δ","Delta"},
        {"\\rho","ρ","rho"},
        {"\\hbar","ℏ","hbar"},{"\\hbar","ħ","hbar"}
    };
    if (formula_command(text,"\\vec") || formula_command(text,"\\mathbf") ||
        formula_command(text,"\\boldsymbol")) {
        (void)formula_gap(text);
        bool braced=formula_take(text,"{");
        (void)formula_gap(text);
        if (text->at==text->end || !formula_letter(*text->at) || !*text->at) return 0;
        name[0]=*text->at=='d' ? 'D' : *text->at;
        ++text->at;
        if (braced) {
            (void)formula_gap(text);
            if (!formula_take(text,"}")) return 0;
        }
        name[1]='\0';
        return 1u;
    }
    for (size_t i=0;i<sizeof letters/sizeof *letters;++i) {
        if (!formula_command(text,letters[i].tex) && !formula_take(text,letters[i].unicode)) continue;
        size_t bytes=strlen(letters[i].ascii);
        memcpy(name,letters[i].ascii,bytes+1u);
        return bytes;
    }
    bool styled=formula_command(text,"\\mathrm") || formula_command(text,"\\mathit");
    if (styled) {
        (void)formula_gap(text);
        if (!formula_take(text,"{")) return 0;
    }
    const char *first=text->at;
    if (first==text->end || !formula_letter(*first)) return 0;
    while (text->at!=text->end && (formula_letter(*text->at) || formula_digit(*text->at))) ++text->at;
    size_t size=(size_t)(text->at-first);
    if (size>64u || (styled && !formula_take(text,"}"))) return 0;
    memcpy(name,first,size);
    name[size]='\0';
    return size;
}

static size_t formula_name(MdFormulaText *text,char name[65])
{
    size_t bytes=formula_base_name(text,name);
    if (!bytes) return 0;
    if (formula_take(text,"₀")) {
        if (bytes==64u) return 0;
        name[bytes++]='0';
    } else if (formula_take(text,"_")) {
        (void)formula_gap(text);
        bool braced=formula_take(text,"{");
        (void)formula_gap(text);
        bool styled=formula_command(text,"\\mathrm") || formula_command(text,"\\mathit");
        if (styled && !formula_take(text,"{")) return 0;
        const char *first=text->at;
        size_t width=0;
        if (formula_command(text,"\\max")) {
            first="max";
            width=3u;
        } else {
            while (text->at!=text->end && (formula_letter(*text->at) || formula_digit(*text->at))) ++text->at;
            width=(size_t)(text->at-first);
        }
        if (styled && !formula_take(text,"}")) return 0;
        if (braced) {
            (void)formula_gap(text);
            if (!formula_take(text,"}")) return 0;
        }
        if (!width || width>64u-bytes) return 0;
        /* Preserve arbitrary identifier boundaries. These indices have conventional spellings. */
        bool compact=(!strcmp(name,"v") && width==3u && !memcmp(first,"max",3u)) ||
                     ((!strcmp(name,"mu") || !strcmp(name,"eps")) && width==1u && *first=='0');
        if (!compact && width==64u-bytes) return 0;
        if (!compact) name[bytes++]='_';
        memcpy(name+bytes,first,width);
        bytes+=width;
    } else {
        static const struct { const char *unicode; char ascii; } subscripts[]={
            {"ₐ",'a'},{"ₑ",'e'},{"ₕ",'h'},{"ᵢ",'i'},{"ⱼ",'j'},{"ₖ",'k'},
            {"ₗ",'l'},{"ₘ",'m'},{"ₙ",'n'},{"ₒ",'o'},{"ₚ",'p'},{"ᵣ",'r'},
            {"ₛ",'s'},{"ₜ",'t'},{"ᵤ",'u'},{"ᵥ",'v'},{"ₓ",'x'}
        };
        for (size_t i=0;i<sizeof subscripts/sizeof *subscripts;++i) {
            if (!formula_take(text,subscripts[i].unicode)) continue;
            if (bytes>62u) return 0;
            name[bytes++]='_';
            name[bytes++]=subscripts[i].ascii;
            name[bytes]='\0';
            break;
        }
    }
    name[bytes]='\0';
    return bytes;
}

static bool formula_has_assignment(MdFormulaText text)
{
    char name[65];
    if (!formula_take(&text,"$$") && !formula_take(&text,"$") && !formula_take(&text,"\\("))
        (void)formula_take(&text,"\\[");
    (void)formula_gap(&text);
    if (formula_command(&text,"\\nabla") || formula_take(&text,"∇")) {
        (void)formula_gap(&text);
        if (!formula_take(&text,"·") && !formula_take(&text,"⋅") &&
            !formula_command(&text,"\\cdot") && !formula_take(&text,"×") &&
            !formula_command(&text,"\\times")) return false;
        (void)formula_gap(&text);
    }
    if (!formula_name(&text,name)) return false;
    (void)formula_gap(&text);
    return formula_take(&text,"=");
}

static bool formula_dot(MdFormulaText *text)
{
    (void)formula_gap(text);
    return formula_take(text,"·") || formula_take(text,"⋅") || formula_take(text,".") ||
           formula_command(text,"\\cdot") || formula_command(text,"\\cdotp");
}

static bool formula_write_name(MdFormulaText *text,char name[65],size_t bytes,bool bare_divisor)
{
    if (bytes==1u && (name[0]=='D' || name[0]=='v')) {
        MdFormulaText rest=*text;
        char right[65];
        if (formula_dot(&rest)) {
            (void)formula_gap(&rest);
            if (formula_name(&rest,right)==1u &&
                ((name[0]=='D' && right[0]=='v') || (name[0]=='v' && right[0]=='D'))) {
                text->at=rest.at;
                return formula_put(text,"s");
            }
        }
    }
    /* Juxtaposition of single-letter quantities in conventional physics notation. */
    for (size_t i=0;i<bytes;++i)
        if (!strchr("AckdDmqrv",name[i]) && !(text->angle && strchr("hl",name[i])))
            return formula_write(text,name,bytes);
    if (bare_divisor && bytes>1u) return false;
    for (size_t i=0;i<bytes;++i) {
        if (i && !formula_put(text,"*")) return false;
        if (!formula_write(text,name+i,1u)) return false;
    }
    return true;
}

static bool formula_symbols(MdFormulaText *text,char close,unsigned depth);

static bool formula_group(MdFormulaText *text,unsigned depth)
{
    (void)formula_gap(text);
    char close;
    if (formula_take(text,"{")) close='}';
    else if (formula_take(text,"(")) close=')';
    else if (formula_take(text,"[")) close=']';
    else return false;
    return formula_symbols(text,close,depth+1u);
}

static bool formula_partial_group(MdFormulaText *text,char variable[65])
{
    (void)formula_gap(text);
    if (!formula_take(text,"{")) return false;
    (void)formula_gap(text);
    if (!formula_command(text,"\\partial") && !formula_take(text,"∂")) return false;
    (void)formula_gap(text);
    if (!formula_name(text,variable)) return false;
    (void)formula_gap(text);
    return formula_take(text,"}");
}

static bool formula_derivative_symbol(const char *variable,char symbol[65])
{
    size_t length=strlen(variable);
    if (!length || length>61u) return false;
    symbol[0]='d';
    memcpy(symbol+1u,variable,length);
    memcpy(symbol+1u+length,"dt",3u);
    return true;
}

static bool formula_partial_fraction(MdFormulaText *text)
{
    const char *saved=text->at;
    char numerator[65],denominator[65],symbol[65];
    if ((!formula_command(text,"\\frac") && !formula_command(text,"\\dfrac") &&
         !formula_command(text,"\\tfrac")) || !formula_partial_group(text,numerator) ||
        !formula_partial_group(text,denominator) || strcmp(denominator,"t") ||
        !formula_derivative_symbol(numerator,symbol) || !formula_put(text,symbol)) {
        text->at=saved;
        return false;
    }
    return true;
}

static bool formula_partial_derivative(MdFormulaText *text,bool *recognized)
{
    const char *saved=text->at;
    char variable[65],time[65],symbol[65];
    if (!formula_command(text,"\\partial") && !formula_take(text,"∂")) {
        *recognized=false;
        return true;
    }
    *recognized=true;
    (void)formula_gap(text);
    if (!formula_name(text,variable)) return false;
    (void)formula_gap(text);
    if (!formula_take(text,"/")) return false;
    (void)formula_gap(text);
    if ((!formula_command(text,"\\partial") && !formula_take(text,"∂")) ||
        !formula_name(text,time) || strcmp(time,"t") || !formula_derivative_symbol(variable,symbol)) {
        text->at=saved;
        return false;
    }
    return formula_put(text,symbol);
}

static bool formula_number(MdFormulaText *text)
{
    const char *first=text->at;
    while (text->at!=text->end && formula_digit(*text->at)) ++text->at;
    if (formula_take(text,"."))
        while (text->at!=text->end && formula_digit(*text->at)) ++text->at;
    if (text->at==first || (text->at-first==1 && *first=='.')) return false;
    const char *exponent=text->at;
    if (formula_take(text,"e") || formula_take(text,"E")) {
        if (!formula_take(text,"+")) (void)formula_take(text,"-");
        const char *digits=text->at;
        while (text->at!=text->end && formula_digit(*text->at)) ++text->at;
        if (digits==text->at) text->at=exponent;
    }
    return formula_write(text,first,(size_t)(text->at-first));
}

/* Closed integer function values are opaque symbols for exact identity comparison. */
static bool formula_numeric_function(MdFormulaText *text)
{
    static const char *const functions[]={
        "ln","log","exp","sin","cos","tan","sinh","cosh","tanh",
        "asin","acos","atan","arcsin","arccos","arctan"
    };
    const char *saved=text->at,*function=NULL;
    for (size_t i=0;i<sizeof functions/sizeof *functions;++i) {
        char command[16];
        int length=snprintf(command,sizeof command,"\\%s",functions[i]);
        if (length>0 && (size_t)length<sizeof command &&
            (formula_command(text,command) || formula_command(text,functions[i]))) {
            function=functions[i];
            break;
        }
    }
    if (!function) {
        text->at=saved;
        return false;
    }
    (void)formula_gap(text);
    char close;
    if (formula_take(text,"(")) close=')';
    else if (formula_take(text,"{")) close='}';
    else {
        text->at=saved;
        return false;
    }
    (void)formula_gap(text);
    bool negative=formula_take(text,"-");
    if (!negative) (void)formula_take(text,"+");
    const char *digits=text->at;
    while (text->at!=text->end && formula_digit(*text->at)) ++text->at;
    if (digits==text->at) {
        text->at=saved;
        return false;
    }
    const char *digits_end=text->at;
    const char *canonical=digits;
    while (canonical+1<digits_end && *canonical=='0') ++canonical;
    (void)formula_gap(text);
    if (text->at==text->end || *text->at++!=close) {
        text->at=saved;
        return false;
    }
    char symbol[96];
    int length=snprintf(symbol,sizeof symbol,"fn_%s_%s%.*s",function,negative?"m":"",
                         (int)(digits_end-canonical),canonical);
    return length>0 && (size_t)length<sizeof symbol && formula_put(text,symbol);
}

/* Read exponents attached to a trigonometric symbol or its argument. */
static bool formula_angle_exponent(MdFormulaText *text,unsigned *power,bool *present)
{
    static const char *const superscript[]={"⁰","¹","²","³","⁴","⁵","⁶","⁷","⁸","⁹"};
    MdFormulaText cursor=*text;
    (void)formula_gap(&cursor);
    *present=false;
    *power=0u;
    if (formula_take(&cursor,"^")) {
        (void)formula_gap(&cursor);
        char close='\0';
        if (formula_take(&cursor,"{")) close='}';
        else if (formula_take(&cursor,"(")) close=')';
        (void)formula_gap(&cursor);
        const char *digits=cursor.at;
        while (cursor.at!=cursor.end && formula_digit(*cursor.at)) {
            *power=*power*10u+(unsigned)(*cursor.at++-'0');
            if (*power>32u) return false;
        }
        if (digits==cursor.at) return false;
        if (close) {
            (void)formula_gap(&cursor);
            if (cursor.at==cursor.end || *cursor.at++!=close) return false;
        }
        *present=true;
    } else {
        for (;;) {
            unsigned digit=0;
            while (digit<10u && !formula_take(&cursor,superscript[digit])) ++digit;
            if (digit==10u) break;
            *power=*power*10u+digit;
            if (*power>32u) return false;
            *present=true;
        }
    }
    if (*present) *text=cursor;
    return true;
}

static bool formula_angle_argument(MdFormulaText *text)
{
    (void)formula_gap(text);
    bool sized=formula_command(text,"\\left") || formula_command(text,"\\bigl");
    if (sized) (void)formula_gap(text);
    char close='\0';
    if (formula_take(text,"(")) close=')';
    else if (formula_take(text,"{")) close='}';
    else if (formula_take(text,"[")) close=']';
    (void)formula_gap(text);
    if (sized && !close) return false;
    char name[65];
    if (!formula_base_name(text,name) || strcmp(name,text->angle) ||
        (text->at!=text->end && *text->at=='_')) return false;
    if (close) {
        (void)formula_gap(text);
        if (sized && !formula_command(text,"\\right") && !formula_command(text,"\\bigr")) return false;
        if (sized) (void)formula_gap(text);
        if (text->at==text->end || *text->at++!=close) return false;
    }
    return true;
}

/* Within a declared angle domain, t is its cosine and sin^2(angle)=1-t^2. */
static bool formula_trig(MdFormulaText *text,bool sine)
{
    unsigned power;
    bool present;
    if (!formula_angle_exponent(text,&power,&present) || !formula_angle_argument(text) ||
        (!present && !formula_angle_exponent(text,&power,&present))) return false;
    if (!present) power=1u;
    if (sine && (power%2u)) return false;
    if (sine) power/=2u;
    if (!formula_put(text,sine ? "((1-t^2)" : "(t")) return false;
    if (power!=1u) {
        char digits[2]={(char)('0'+power/10u),(char)('0'+power%10u)};
        if (!formula_put(text,"^") ||
            !formula_write(text,digits+(power<10u ? 1u : 0u),power<10u ? 1u : 2u)) return false;
    }
    return formula_put(text,")");
}

static bool formula_atom(MdFormulaText *text,unsigned depth,bool *bare_divisor)
{
    bool derivative;
    if (!formula_partial_derivative(text,&derivative)) return false;
    if (derivative) {
        *bare_divisor=false;
        return true;
    }
    if (formula_partial_fraction(text)) {
        *bare_divisor=false;
        return true;
    }
    if (formula_command(text,"\\nabla") || formula_take(text,"∇")) {
        (void)formula_gap(text);
        *bare_divisor=false;
        if (formula_dot(text)) return formula_put(text,"div");
        if (formula_take(text,"×") || formula_command(text,"\\times")) return formula_put(text,"curl");
        return false;
    }
    if (formula_numeric_function(text)) {
        *bare_divisor=false;
        return true;
    }
    if (text->angle && (formula_command(text,"\\cos") || formula_command(text,"cos")))
        return formula_trig(text,false);
    if (text->angle && (formula_command(text,"\\sin") || formula_command(text,"sin")))
        return formula_trig(text,true);
    if (formula_command(text,"\\frac") || formula_command(text,"\\dfrac") ||
        formula_command(text,"\\tfrac")) {
        *bare_divisor=false;
        return formula_put(text,"((") && formula_group(text,depth) && formula_put(text,")/(") &&
               formula_group(text,depth) && formula_put(text,"))");
    }
    if (formula_command(text,"sqrt") || formula_command(text,"\\sqrt") || formula_take(text,"√")) {
        *bare_divisor=false;
        return formula_put(text,"sqrt(") && formula_group(text,depth) && formula_put(text,")");
    }
    if (text->at!=text->end && strchr("([{",*text->at) && *text->at) {
        if (!text->used || text->out[text->used-1u]!='^') *bare_divisor=false;
        return formula_put(text,"(") && formula_group(text,depth) && formula_put(text,")");
    }
    if (text->at!=text->end && (formula_digit(*text->at) || *text->at=='.')) return formula_number(text);
    char name[65];
    size_t bytes=formula_name(text,name);
    return bytes && formula_write_name(text,name,bytes,*bare_divisor);
}

static bool formula_superscript(MdFormulaText *text,bool *handled)
{
    static const char *const digits[]={"⁰","¹","²","³","⁴","⁵","⁶","⁷","⁸","⁹"};
    const char *start=text->at;
    bool negative=formula_take(text,"⁻");
    size_t count=0;
    for (;;) {
        size_t digit=0;
        while (digit<10u && !formula_take(text,digits[digit])) ++digit;
        if (digit==10u) break;
        if (!count && !formula_put(text,negative ? "^(-" : "^")) return false;
        char value=(char)('0'+digit);
        if (!formula_write(text,&value,1u)) return false;
        ++count;
    }
    *handled=count!=0;
    if (!count) text->at=start;
    return !count || !negative || formula_put(text,")");
}

static bool formula_coefficient_division(const MdFormulaText *text)
{
    size_t at=text->used-1u; /* The last output byte is the division operator. */
    if (!at || !formula_digit(text->out[at-1u])) return false;
    while (at && (formula_digit(text->out[at-1u]) || text->out[at-1u]=='.')) --at;
    const char *next=text->at;
    while (next<text->end && (*next==' ' || *next=='\t')) ++next;
    return (!at || strchr("(+-*",text->out[at-1u])) && next<text->end && formula_digit(*next);
}

static bool formula_symbols(MdFormulaText *text,char close,unsigned depth)
{
    if (depth>20u) return false;
    unsigned math_delimiter=0;
    bool atom=false,assignment=false,bare_divisor=false;
    for (;;) {
        bool line=formula_gap(text);
        if (text->at==text->end) return !close && !math_delimiter && atom;
        if (close && *text->at==close) {
            ++text->at;
            return atom;
        }
        if (!close && !math_delimiter && line && assignment && atom && formula_has_assignment(*text)) {
            if (!formula_put(text,";")) return false;
            atom=assignment=bare_divisor=false;
        }
        if (!close && !math_delimiter && assignment && atom) {
            MdFormulaText next=*text;
            bool conjunction=formula_command(&next,"and") || formula_take(&next,"および") ||
                             formula_take(&next,"及び") || formula_take(&next,"と");
            if (conjunction) {
                (void)formula_gap(&next);
                if (formula_has_assignment(next)) {
                    text->at=next.at;
                    if (!formula_put(text,";")) return false;
                    atom=assignment=bare_divisor=false;
                    continue;
                }
            }
        }
        if (formula_command(text,"\\left") || formula_command(text,"\\bigl")) {
            (void)formula_gap(text);
            if (text->at==text->end || (*text->at!='(' && *text->at!='[')) return false;
        } else if (formula_command(text,"\\right") || formula_command(text,"\\bigr")) {
            (void)formula_gap(text);
            if (!close || text->at==text->end || *text->at!=close) return false;
            ++text->at;
            return atom;
        }
        if (!close && formula_take(text,"$$")) {
            if (math_delimiter && math_delimiter!=2u) return false;
            math_delimiter=math_delimiter ? 0u : 2u;
            continue;
        }
        if (!close && formula_take(text,"$")) {
            if (math_delimiter && math_delimiter!=1u) return false;
            math_delimiter=math_delimiter ? 0u : 1u;
            continue;
        }
        if (!close && (formula_take(text,"\\(") || formula_take(text,"\\["))) {
            if (math_delimiter) return false;
            math_delimiter=text->at[-1]=='(' ? 3u : 4u;
            continue;
        }
        if (!close && (formula_take(text,"\\)") || formula_take(text,"\\]"))) {
            if (math_delimiter!=(text->at[-1]==')' ? 3u : 4u)) return false;
            math_delimiter=0;
            continue;
        }
        if (!close && (formula_take(text,",") || formula_take(text,";") || formula_take(text,"\\\\"))) {
            if (!atom || !formula_put(text,";")) return false;
            atom=assignment=bare_divisor=false;
            continue;
        }
        if (formula_take(text,"=")) {
            if (close || assignment || !atom || !formula_put(text,"=")) return false;
            assignment=true;
            atom=bare_divisor=false;
            continue;
        }
        const char *operation=NULL;
        if (formula_take(text,"+") || formula_take(text,"＋")) operation="+";
        else if (formula_take(text,"-") || formula_take(text,"−")) operation="-";
        else if (formula_take(text,"**") || formula_take(text,"^")) operation="^";
        else if (formula_take(text,"*") || formula_take(text,"×") || formula_take(text,"·") ||
                 formula_take(text,"⋅") ||
                 formula_command(text,"\\cdot") || formula_command(text,"\\times")) operation="*";
        else if (formula_take(text,"/") || formula_take(text,"÷")) operation="/";
        if (operation) {
            if ((!atom && *operation!='+' && *operation!='-') || !formula_put(text,operation)) return false;
            if (atom && *operation!='^')
                bare_divisor=*operation=='/' &&
                             !(text->rational_coefficients && formula_coefficient_division(text));
            atom=false;
            continue;
        }
        if (atom) {
            bool handled;
            if (!formula_superscript(text,&handled)) return false;
            if (handled) continue;
            if (bare_divisor || !formula_put(text,"*")) return false;
        }
        if (!formula_atom(text,depth,&bare_divisor)) return false;
        atom=true;
    }
}

static bool formula_normalize(const char *source,size_t length,const char *angle,
                               bool rational_coefficients,char *out,size_t capacity)
{
    if (!source || !out || !length || length>8192u || !capacity || (angle && !*angle) ||
        memchr(source,0,length)) return false;
    MdFormulaText text={.at=source,.end=source+length,.angle=angle,.out=out,.capacity=capacity,
                        .rational_coefficients=rational_coefficients};
    if (!formula_symbols(&text,'\0',0u)) return false;
    out[text.used]='\0';
    return true;
}

static bool md_science_normalize_formula_with_angle(const char *source,size_t length,const char *angle,
                                                    char *out,size_t capacity)
{
    return formula_normalize(source,length,angle,false,out,capacity);
}

static bool md_science_normalize_formula(const char *source,size_t length,char *out,size_t capacity)
{
    return md_science_normalize_formula_with_angle(source,length,NULL,out,capacity);
}

#endif
