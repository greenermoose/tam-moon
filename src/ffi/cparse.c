/*
** The cdef parser: hand-written recursive descent over a string.
** Every parse function returns 0 or -1 and writes nothing to Lua
** except through the registry name tables, so an error halfway
** through a declaration cannot leak: arena memory stays owned by
** the state, and the one luaL_error happens at the boundary.
*/

#include <stdint.h>
#include <limits.h>
#include <stdio.h>
#include <string.h>

#include "ffi/ctype.h"
#include "lauxlib.h"

enum { TK_EOF, TK_IDENT, TK_NUM, TK_CHAR, TK_STR, TK_PUNCT };
enum { ST_NONE, ST_TYPEDEF, ST_EXTERN, ST_STATIC };

typedef struct Parser {
    lua_State *L;
    TmfState *st;
    const char *p;
    int line;
    int tok, tokline;
    const char *ts;
    size_t tn;
    char errwhat[160];
    char errtok[64];
    int errline;
    int failed;
    int depth;
    int noeval;
    int decl_packed;
    size_t decl_align;
} Parser;

typedef struct Spec {
    int storage;
    CType *base;
    int packed;
    size_t alignmin;
} Spec;

typedef struct CVal {
    uint64_t u;
    int unsig;
} CVal;

typedef struct Cons {
    int kind;
    int isconst;
    size_t count;
    int isvla;
    int isqmark;
    CField *params;
    int nparams;
    int isvararg;
} Cons;

typedef struct Decl {
    const char *name;
    size_t namelen;
    int hasname;
    CType *type;
} Decl;

static int parse_specifiers(Parser *p, Spec *sp, int type_string);
static int parse_const_expr(Parser *p, CVal *v);
static int parse_declarator(Parser *p, CType *base, int allow_abstract,
                            Decl *out);

typedef struct ConsVec {
    Cons *v;
    int n;
} ConsVec;

static int decl_rec(Parser *p, int allow_abstract, ConsVec *cv,
                    const char **name, size_t *namelen, int *hasname);

/* ------------------------------------------------------------------ */
/* Errors and tokens. */

static void perr(Parser *p, const char *what) {
    size_t n;
    if (p->failed) {
        return;
    }
    p->failed = 1;
    {
        size_t i = 0;
        while (what[i] != '\0' && i < sizeof p->errwhat - 1) {
            p->errwhat[i] = what[i];
            i++;
        }
        p->errwhat[i] = '\0';
    }
    p->errline = p->tokline;
    if (p->tok == TK_EOF) {
        snprintf(p->errtok, sizeof p->errtok, "<eof>");
        return;
    }
    n = p->tn < sizeof p->errtok - 1 ? p->tn : sizeof p->errtok - 1;
    memcpy(p->errtok, p->ts, n);
    p->errtok[n] = '\0';
}

static int pfail(Parser *p, const char *what) {
    perr(p, what);
    return -1;
}

static int ident_is(const char *s, size_t n, const char *kw) {
    return strlen(kw) == n && memcmp(s, kw, n) == 0;
}

static int tok_is_ident(Parser *p, const char *kw) {
    return p->tok == TK_IDENT && ident_is(p->ts, p->tn, kw);
}

static int tok_is_punct(Parser *p, const char *s) {
    return p->tok == TK_PUNCT && ident_is(p->ts, p->tn, s);
}

static const char *const tmf_keywords[] = {
    "void", "bool", "_Bool", "char", "short", "int", "long", "float",
    "double", "signed", "unsigned", "__signed__", "struct", "union",
    "enum", "const", "volatile", "restrict", "__restrict",
    "__restrict__", "__const", "__const__", "__volatile__", "typedef",
    "extern", "static", "inline", "__inline", "__inline__", "asm",
    "__asm", "__asm__", "__attribute__", "__extension__", "sizeof",
    NULL
};

static int slice_is_keyword(const char *s, size_t n) {
    size_t i;
    for (i = 0; tmf_keywords[i] != NULL; i++) {
        if (ident_is(s, n, tmf_keywords[i])) {
            return 1;
        }
    }
    return 0;
}



static int is_idstart(int c) {
    return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || c == '_' ||
           c == '$';
}

static int is_idchar(int c) {
    return is_idstart(c) || (c >= '0' && c <= '9');
}

static int is_digit(int c) {
    return c >= '0' && c <= '9';
}

static void advance(Parser *p) {
    const char *s;
    if (p->failed) {
        p->tok = TK_EOF;
        return;
    }
    for (;;) {
        char c = *p->p;
        if (c == '\0') {
            p->tok = TK_EOF;
            p->ts = p->p;
            p->tn = 0;
            p->tokline = p->line;
            return;
        }
        if (c == '\n') {
            p->line++;
            p->p++;
            continue;
        }
        if (c == ' ' || c == '\t' || c == '\r' || c == '\v' || c == '\f') {
            p->p++;
            continue;
        }
        if (c == '/' && p->p[1] == '*') {
            const char *q = p->p + 2;
            int closed = 0;
            while (*q != '\0') {
                if (q[0] == '*' && q[1] == '/') {
                    closed = 1;
                    q += 2;
                    break;
                }
                if (*q == '\n') {
                    p->line++;
                }
                q++;
            }
            if (!closed) {
                p->ts = p->p;
                p->tn = 2;
                p->tokline = p->line;
                perr(p, "unterminated comment");
                p->tok = TK_EOF;
                return;
            }
            p->p = q;
            continue;
        }
        if (c == '/' && p->p[1] == '/') {
            p->p += 2;
            while (*p->p != '\0' && *p->p != '\n') {
                p->p++;
            }
            continue;
        }
        break;
    }
    s = p->p;
    p->tokline = p->line;
    p->ts = s;
    if (*s == '#') {
        p->tn = 1;
        perr(p, "unexpected '#'");
        p->tok = TK_EOF;
        return;
    }
    if (is_idstart((unsigned char)*s)) {
        p->p++;
        while (is_idchar((unsigned char)*p->p)) {
            p->p++;
        }
        p->tok = TK_IDENT;
    }
    else if (is_digit((unsigned char)*s) ||
             (*s == '.' && is_digit((unsigned char)s[1]))) {
        p->p++;
        while (is_idchar((unsigned char)*p->p) || *p->p == '.') {
            int last = (unsigned char)*p->p;
            p->p++;
            if ((last == 'e' || last == 'E' || last == 'p' || last == 'P') &&
                (*p->p == '+' || *p->p == '-')) {
                p->p++;
            }
        }
        p->tok = TK_NUM;
    }
    else if (*s == '\'' || *s == '"') {
        char quote = *s;
        p->p++;
        for (;;) {
            char c = *p->p;
            if (c == '\0' || c == '\n') {
                p->tn = (size_t)(p->p - s);
                perr(p, quote == '\'' ? "unterminated character constant"
                                      : "unterminated string");
                p->tok = TK_EOF;
                return;
            }
            if (c == '\\') {
                p->p++;
                if (*p->p == '\0' || *p->p == '\n') {
                    continue;
                }
                p->p++;
                continue;
            }
            p->p++;
            if (c == quote) {
                break;
            }
        }
        p->tok = (quote == '\'') ? TK_CHAR : TK_STR;
    }
    else if (*s == '.' && s[1] == '.' && s[2] == '.') {
        p->p += 3;
        p->tok = TK_PUNCT;
    }
    else {
        p->p++;
        p->tok = TK_PUNCT;
    }
    p->tn = (size_t)(p->p - s);
}

/* Lookahead: the token after the current one, then back again. */
typedef struct LexSnap {
    const char *p;
    int line, tok, tokline;
    const char *ts;
    size_t tn;
} LexSnap;

static LexSnap lex_save(Parser *p) {
    LexSnap s;
    s.p = p->p;
    s.line = p->line;
    s.tok = p->tok;
    s.tokline = p->tokline;
    s.ts = p->ts;
    s.tn = p->tn;
    return s;
}

static void lex_restore(Parser *p, const LexSnap *s) {
    p->p = s->p;
    p->line = s->line;
    p->tok = s->tok;
    p->tokline = s->tokline;
    p->ts = s->ts;
    p->tn = s->tn;
}

/* ------------------------------------------------------------------ */
/* Registry name tables. */

static char *name_cstr(Parser *p, const char *s, size_t n) {
    return tmf_arena_strndup(p->st, s, n);
}

static CType *lookup_named(Parser *p, const char *table, const char *name) {
    int idx = tmf_table(p->L, table);
    CType *t;
    lua_getfield(p->L, idx, name);
    t = lua_isnil(p->L, -1) ? NULL : lua_touserdata(p->L, -1);
    lua_pop(p->L, 2);
    return t;
}

static CType *lookup_type(Parser *p, const char *s, size_t n) {
    char *name = name_cstr(p, s, n);
    if (name == NULL) {
        return NULL;
    }
    return lookup_named(p, "tmf.types", name);
}

static void set_named(Parser *p, const char *table, const char *name,
                      CType *t) {
    int idx = tmf_table(p->L, table);
    lua_pushlightuserdata(p->L, t);
    lua_setfield(p->L, idx, name);
    lua_pop(p->L, 1);
}

static CType *lookup_tag_named(Parser *p, const char *key) {
    return lookup_named(p, "tmf.tags", key);
}

static void register_const(Parser *p, const char *name, int64_t v) {
    int idx = tmf_table(p->L, "tmf.consts");
    lua_pushinteger(p->L, (lua_Integer)v);
    lua_setfield(p->L, idx, name);
    lua_pop(p->L, 1);
}

static int lookup_const(Parser *p, const char *s, size_t n, int64_t *v) {
    char *name = name_cstr(p, s, n);
    int idx;
    if (name == NULL) {
        return 0;
    }
    idx = tmf_table(p->L, "tmf.consts");
    lua_getfield(p->L, idx, name);
    if (!lua_isinteger(p->L, -1)) {
        lua_pop(p->L, 2);
        return 0;
    }
    *v = (int64_t)lua_tointeger(p->L, -1);
    lua_pop(p->L, 2);
    return 1;
}

/* A funcs or vars entry; an existing entry is kept, as in LuaJIT. */
static void register_decl(Parser *p, const char *table, const char *name,
                          CType *t, const char *sym) {
    int idx = tmf_table(p->L, table);
    lua_getfield(p->L, idx, name);
    if (!lua_isnil(p->L, -1)) {
        lua_pop(p->L, 2);
        return;
    }
    lua_pop(p->L, 1);
    lua_newtable(p->L);
    lua_pushlightuserdata(p->L, t);
    lua_setfield(p->L, -2, "type");
    lua_pushstring(p->L, sym);
    lua_setfield(p->L, -2, "sym");
    lua_setfield(p->L, idx, name);
    lua_pop(p->L, 1);
}

/* ------------------------------------------------------------------ */
/* Literal decoding. */

static uint32_t decode_escape(const char **sp, const char *end) {
    const char *s = *sp + 1;         /* skip the backslash */
    uint32_t v;
    char c;
    if (s >= end) {
        *sp = s;
        return '\\';
    }
    c = *s++;
    switch (c) {
    case 'a': v = '\a'; break;
    case 'b': v = '\b'; break;
    case 'f': v = '\f'; break;
    case 'n': v = '\n'; break;
    case 'r': v = '\r'; break;
    case 't': v = '\t'; break;
    case 'v': v = '\v'; break;
    case 'x':
        v = 0;
        while (s < end && ((*s >= '0' && *s <= '9') ||
                           (*s >= 'a' && *s <= 'f') ||
                           (*s >= 'A' && *s <= 'F'))) {
            v = v * 16 + (uint32_t)(*s >= 'a' ? *s - 'a' + 10 :
                        *s >= 'A' ? *s - 'A' + 10 : *s - '0');
            s++;
        }
        break;
    default:
        if (c >= '0' && c <= '7') {
            int count = 1;
            v = (uint32_t)(c - '0');
            while (count < 3 && s < end && *s >= '0' && *s <= '7') {
                v = v * 8 + (uint32_t)(*s - '0');
                s++;
                count++;
            }
        }
        else {
            v = (uint32_t)(unsigned char)c;
        }
        break;
    }
    *sp = s;
    return v;
}

static int parse_char_const(Parser *p, CVal *v) {
    const char *s = p->ts + 1;
    const char *end = p->ts + p->tn - 1;
    uint64_t acc = 0;
    int count = 0;
    if (p->tn < 2 || end <= s) {
        return pfail(p, "empty character constant");
    }
    while (s < end) {
        uint32_t unit;
        if (*s == '\\') {
            unit = decode_escape(&s, end);
        }
        else {
            unit = (uint32_t)(unsigned char)*s;
            s++;
        }
        acc = count == 0 ? unit : (acc << 8) + unit;
        count++;
    }
    v->u = acc;
    v->unsig = 0;
    return 0;
}

static char *decode_string(Parser *p) {
    const char *s = p->ts + 1;
    const char *end = p->ts + p->tn - 1;
    char *out = tmf_arena(p->st, p->tn + 1, 1);
    size_t n = 0;
    if (out == NULL) {
        return NULL;
    }
    while (s < end) {
        if (*s == '\\') {
            out[n++] = (char)(decode_escape(&s, end) & 0xffu);
        }
        else {
            out[n++] = *s++;
        }
    }
    out[n] = '\0';
    return out;
}

static int digit_value(int c) {
    if (c >= '0' && c <= '9') {
        return c - '0';
    }
    if (c >= 'a' && c <= 'z') {
        return c - 'a' + 10;
    }
    if (c >= 'A' && c <= 'Z') {
        return c - 'A' + 10;
    }
    return -1;
}

static int parse_number(Parser *p, CVal *v) {
    const char *s = p->ts;
    size_t n = p->tn, i = 0, end = n;
    int base = 10, unsig = 0;
    uint64_t acc = 0;
    while (end > 0 && (s[end - 1] == 'u' || s[end - 1] == 'U' ||
                       s[end - 1] == 'l' || s[end - 1] == 'L')) {
        if (s[end - 1] == 'u' || s[end - 1] == 'U') {
            unsig = 1;
        }
        end--;
    }
    if (end >= 2 && s[0] == '0' && (s[1] == 'x' || s[1] == 'X')) {
        base = 16;
        i = 2;
    }
    else if (end >= 2 && s[0] == '0' && (s[1] == 'b' || s[1] == 'B')) {
        base = 2;
        i = 2;
    }
    else if (end > 1 && s[0] == '0') {
        base = 8;
    }
    if (i >= end) {
        return pfail(p, "invalid integer constant");
    }
    for (; i < end; i++) {
        int d = digit_value((unsigned char)s[i]);
        if (d < 0 || d >= base) {
            return pfail(p, "invalid integer constant");
        }
        acc = acc * (uint64_t)base + (uint64_t)d;
    }
    if (acc > (uint64_t)INT64_MAX) {
        unsig = 1;
    }
    v->u = acc;
    v->unsig = unsig;
    return 0;
}

/* ------------------------------------------------------------------ */
/* __attribute__((...)): only packed and aligned(n) have an effect. */

static int parse_attribute(Parser *p, int *packed, size_t *align) {
    int depth = 1;
    advance(p);                      /* the attribute keyword */
    if (!tok_is_punct(p, "(")) {
        return pfail(p, "expected '(' after __attribute__");
    }
    advance(p);
    if (!tok_is_punct(p, "(")) {
        return pfail(p, "expected '(' after __attribute__");
    }
    advance(p);
    for (;;) {
        if (p->tok == TK_EOF) {
            return pfail(p, "unterminated __attribute__");
        }
        if (tok_is_ident(p, "aligned")) {
            advance(p);
            if (tok_is_punct(p, "(")) {
                CVal v;
                advance(p);
                if (parse_const_expr(p, &v) < 0) {
                    return -1;
                }
                if (!tok_is_punct(p, ")")) {
                    return pfail(p, "expected ')' in aligned");
                }
                advance(p);
                if (v.u == 0 || v.u > (uint64_t)2147483648u) {
                    return pfail(p, "alignment is out of range");
                }
                if ((size_t)v.u > *align) {
                    *align = (size_t)v.u;
                }
            }
            continue;
        }
        if (tok_is_ident(p, "packed")) {
            *packed = 1;
            advance(p);
            continue;
        }
        if (tok_is_punct(p, "(")) {
            depth++;
        }
        else if (tok_is_punct(p, ")")) {
            depth--;
            advance(p);
            if (depth == 0) {
                break;
            }
            continue;
        }
        advance(p);
    }
    if (!tok_is_punct(p, ")")) {
        return pfail(p, "expected ')' after __attribute__");
    }
    advance(p);
    return 0;
}

static int skip_attributes(Parser *p, int *packed, size_t *align) {
    while (tok_is_ident(p, "__attribute__")) {
        if (parse_attribute(p, packed, align) < 0) {
            return -1;
        }
    }
    return 0;
}

/* ------------------------------------------------------------------ */
/* Constant expressions. Values ride in 64 bits; the unsigned flag   */
/* only chooses signed or unsigned division and comparison.          */

enum { OP_NONE, OP_OR, OP_AND, OP_BOR, OP_BXOR, OP_BAND, OP_EQ, OP_NE,
       OP_LT, OP_GT, OP_LE, OP_GE, OP_SHL, OP_SHR, OP_ADD, OP_SUB,
       OP_MUL, OP_DIV, OP_MOD };

static int tok_is_type_start(Parser *p);

static int peek_op(Parser *p, int *op, int *prec, int *ntok) {
    LexSnap save;
    *ntok = 1;
    if (p->tok != TK_PUNCT) {
        return 0;
    }
    save = lex_save(p);
    if (tok_is_punct(p, "|")) {
        advance(p);
        if (tok_is_punct(p, "|")) {
            *op = OP_OR; *prec = 1; *ntok = 2;
        }
        else if (tok_is_punct(p, "=")) {
            /* |= is not a constant operator */
        }
        else {
            *op = OP_BOR; *prec = 3;
        }
    }
    else if (tok_is_punct(p, "&")) {
        advance(p);
        if (tok_is_punct(p, "&")) {
            *op = OP_AND; *prec = 2; *ntok = 2;
        }
        else {
            *op = OP_BAND; *prec = 5;
        }
    }
    else if (tok_is_punct(p, "=")) {
        advance(p);
        if (tok_is_punct(p, "=")) {
            *op = OP_EQ; *prec = 6; *ntok = 2;
        }
    }
    else if (tok_is_punct(p, "!")) {
        advance(p);
        if (tok_is_punct(p, "=")) {
            *op = OP_NE; *prec = 6; *ntok = 2;
        }
    }
    else if (tok_is_punct(p, "<")) {
        advance(p);
        if (tok_is_punct(p, "<")) {
            *op = OP_SHL; *prec = 8; *ntok = 2;
        }
        else if (tok_is_punct(p, "=")) {
            *op = OP_LE; *prec = 7; *ntok = 2;
        }
        else {
            *op = OP_LT; *prec = 7;
        }
    }
    else if (tok_is_punct(p, ">")) {
        advance(p);
        if (tok_is_punct(p, ">")) {
            *op = OP_SHR; *prec = 8; *ntok = 2;
        }
        else if (tok_is_punct(p, "=")) {
            *op = OP_GE; *prec = 7; *ntok = 2;
        }
        else {
            *op = OP_GT; *prec = 7;
        }
    }
    else if (tok_is_punct(p, "^")) {
        *op = OP_BXOR; *prec = 4;
    }
    else if (tok_is_punct(p, "+")) {
        *op = OP_ADD; *prec = 9;
    }
    else if (tok_is_punct(p, "-")) {
        *op = OP_SUB; *prec = 9;
    }
    else if (tok_is_punct(p, "*")) {
        *op = OP_MUL; *prec = 10;
    }
    else if (tok_is_punct(p, "/")) {
        *op = OP_DIV; *prec = 10;
    }
    else if (tok_is_punct(p, "%")) {
        *op = OP_MOD; *prec = 10;
    }
    {
        int found = (*ntok > 0 && *op != OP_NONE);
        lex_restore(p, &save);
        if (!found) {
            *ntok = 0;
        }
        return found;
    }
}

static int cval_truthy(const CVal *v) {
    return v->u != 0;
}

static int combine_op(Parser *p, int op, const CVal *a, const CVal *b,
                      CVal *o) {
    int unsig = a->unsig || b->unsig;
    o->unsig = unsig;
    o->u = 0;
    switch (op) {
    case OP_OR:
        o->u = (cval_truthy(a) || cval_truthy(b)) ? 1 : 0;
        o->unsig = 0;
        return 0;
    case OP_AND:
        o->u = (cval_truthy(a) && cval_truthy(b)) ? 1 : 0;
        o->unsig = 0;
        return 0;
    case OP_BOR: o->u = a->u | b->u; return 0;
    case OP_BXOR: o->u = a->u ^ b->u; return 0;
    case OP_BAND: o->u = a->u & b->u; return 0;
    case OP_EQ: o->u = a->u == b->u; o->unsig = 0; return 0;
    case OP_NE: o->u = a->u != b->u; o->unsig = 0; return 0;
    case OP_LT: case OP_GT: case OP_LE: case OP_GE:
        if (unsig) {
            o->u = op == OP_LT ? a->u < b->u : op == OP_GT ? a->u > b->u :
                   op == OP_LE ? a->u <= b->u : a->u >= b->u;
        }
        else {
            int64_t x = (int64_t)a->u, y = (int64_t)b->u;
            o->u = op == OP_LT ? x < y : op == OP_GT ? x > y :
                   op == OP_LE ? x <= y : x >= y;
        }
        o->unsig = 0;
        return 0;
    case OP_SHL:
        if (b->u >= 64) {
            if (p->noeval == 0) {
                return pfail(p, "shift count out of range");
            }
            o->u = 0;
            return 0;
        }
        o->u = a->u << b->u;
        return 0;
    case OP_SHR:
        if (b->u >= 64) {
            if (p->noeval == 0) {
                return pfail(p, "shift count out of range");
            }
            o->u = 0;
            return 0;
        }
        if (unsig) {
            o->u = a->u >> b->u;
        }
        else {
            o->u = (uint64_t)((int64_t)a->u >> b->u);
        }
        return 0;
    case OP_ADD: o->u = a->u + b->u; return 0;
    case OP_SUB: o->u = a->u - b->u; return 0;
    case OP_MUL: o->u = a->u * b->u; return 0;
    case OP_DIV:
    case OP_MOD:
        if (b->u == 0) {
            if (p->noeval == 0) {
                return pfail(p, "division by zero");
            }
            o->u = 0;
            return 0;
        }
        if (unsig) {
            o->u = op == OP_DIV ? a->u / b->u : a->u % b->u;
        }
        else {
            int64_t x = (int64_t)a->u, y = (int64_t)b->u;
            if (x == INT64_MIN && y == -1) {
                o->u = op == OP_DIV ? (uint64_t)INT64_MIN : 0;
            }
            else {
                o->u = (uint64_t)(op == OP_DIV ? x / y : x % y);
            }
        }
        return 0;
    default:
        return pfail(p, "unknown operator");
    }
}

static int parse_unary(Parser *p, CVal *v);
static int parse_cond(Parser *p, CVal *v);

static int parse_binary(Parser *p, CVal *v, int minprec) {
    if (parse_unary(p, v) < 0) {
        return -1;
    }
    for (;;) {
        int op = OP_NONE, prec = 0, ntok = 0, i;
        CVal rhs, combined;
        int save_noeval;
        if (!peek_op(p, &op, &prec, &ntok) || prec < minprec) {
            return 0;
        }
        for (i = 0; i < ntok; i++) {
            advance(p);
        }
        if (p->failed) {
            return -1;
        }
        save_noeval = p->noeval;
        if ((op == OP_AND && !cval_truthy(v)) ||
            (op == OP_OR && cval_truthy(v))) {
            p->noeval++;
        }
        if (parse_binary(p, &rhs, prec + 1) < 0) {
            p->noeval = save_noeval;
            return -1;
        }
        p->noeval = save_noeval;
        if (combine_op(p, op, v, &rhs, &combined) < 0) {
            return -1;
        }
        *v = combined;
    }
}

static int parse_cond_inner(Parser *p, CVal *v) {
    CVal tv, fv;
    int truthy, saved;
    if (parse_binary(p, v, 1) < 0) {
        return -1;
    }
    if (!tok_is_punct(p, "?")) {
        return 0;
    }
    advance(p);
    truthy = cval_truthy(v);
    saved = p->noeval;
    if (!truthy) {
        p->noeval++;
    }
    if (parse_cond(p, &tv) < 0) {
        p->noeval = saved;
        return -1;
    }
    p->noeval = saved;
    if (!tok_is_punct(p, ":")) {
        return pfail(p, "expected ':' in conditional expression");
    }
    advance(p);
    if (truthy) {
        p->noeval++;
    }
    if (parse_cond(p, &fv) < 0) {
        p->noeval = saved;
        return -1;
    }
    p->noeval = saved;
    *v = truthy ? tv : fv;
    v->unsig = tv.unsig || fv.unsig;
    return 0;
}

static int parse_cond(Parser *p, CVal *v) {
    int rc;
    if (++p->depth > 100) {
        return pfail(p, "constant expression is nested too deep");
    }
    rc = parse_cond_inner(p, v);
    p->depth--;
    return rc;
}

static int parse_const_expr(Parser *p, CVal *v) {
    return parse_cond(p, v);
}

static int slice_is_type_word(const char *s, size_t n) {
    static const char *const words[] = {
        "void", "bool", "_Bool", "char", "short", "int", "long",
        "float", "double", "signed", "unsigned", "__signed__",
        "struct", "union", "enum", "const", "volatile", "restrict",
        "__restrict", "__restrict__", "__const", "__const__",
        "__volatile__", "typedef", "extern", "static", "inline",
        "__inline", "__inline__", "__extension__", "__attribute__",
        NULL
    };
    size_t i;
    for (i = 0; words[i] != NULL; i++) {
        if (ident_is(s, n, words[i])) {
            return 1;
        }
    }
    return 0;
}

static int tok_is_type_start(Parser *p) {
    if (p->tok != TK_IDENT) {
        return 0;
    }
    if (slice_is_type_word(p->ts, p->tn)) {
        return 1;
    }
    return lookup_type(p, p->ts, p->tn) != NULL;
}

static int parse_primary(Parser *p, CVal *v) {
    if (p->tok == TK_NUM) {
        int rc = parse_number(p, v);
        if (rc == 0) {
            advance(p);
        }
        return rc;
    }
    if (p->tok == TK_CHAR) {
        int rc = parse_char_const(p, v);
        if (rc == 0) {
            advance(p);
        }
        return rc;
    }
    if (p->tok == TK_IDENT) {
        int64_t iv;
        if (slice_is_keyword(p->ts, p->tn) ||
            !lookup_const(p, p->ts, p->tn, &iv)) {
            return pfail(p, "unknown constant");
        }
        advance(p);
        v->u = (uint64_t)iv;
        v->unsig = 0;
        return 0;
    }
    if (tok_is_punct(p, "(")) {
        advance(p);
        if (parse_const_expr(p, v) < 0) {
            return -1;
        }
        if (!tok_is_punct(p, ")")) {
            return pfail(p, "expected ')'");
        }
        advance(p);
        return 0;
    }
    return pfail(p, "expected constant expression");
}

static int parse_unary(Parser *p, CVal *v) {
    if (tok_is_ident(p, "sizeof")) {
        Spec sp;
        CType *t;
        Decl d;
        char err[160];
        advance(p);
        if (!tok_is_punct(p, "(")) {
            return pfail(p, "expected '(' after sizeof");
        }
        advance(p);
        if (!tok_is_type_start(p)) {
            return pfail(p, "expected type name in sizeof");
        }
        memset(&sp, 0, sizeof sp);
        if (parse_specifiers(p, &sp, 1) < 0) {
            return -1;
        }
        t = sp.base;
        if (!tok_is_punct(p, ")")) {
            if (parse_declarator(p, t, 1, &d) < 0) {
                return -1;
            }
            t = d.type;
        }
        if ((t->kind == CT_ARRAY || t->kind == CT_STRUCT ||
             t->kind == CT_UNION) &&
            tmf_layout(t, 0, 0, err, sizeof err) < 0) {
            return pfail(p, err);
        }
        if (!t->complete) {
            return pfail(p, "size of incomplete type is unknown");
        }
        if (!tok_is_punct(p, ")")) {
            return pfail(p, "expected ')' after sizeof type");
        }
        advance(p);
        v->u = t->size;
        v->unsig = 0;
        return 0;
    }
    if (tok_is_punct(p, "+") || tok_is_punct(p, "-") ||
        tok_is_punct(p, "~") || tok_is_punct(p, "!")) {
        char op = p->ts[0];
        int rc;
        advance(p);
        if (++p->depth > 100) {
            return pfail(p, "constant expression is nested too deep");
        }
        rc = parse_unary(p, v);
        p->depth--;
        if (rc < 0) {
            return -1;
        }
        if (op == '-') {
            v->u = (uint64_t)0 - v->u;
        }
        else if (op == '~') {
            v->u = ~v->u;
        }
        else if (op == '!') {
            v->u = cval_truthy(v) ? 0 : 1;
            v->unsig = 0;
        }
        return 0;
    }
    return parse_primary(p, v);
}

/* ------------------------------------------------------------------ */
/* Growable lists, allocated in the arena. */

typedef struct FieldVec {
    CField *v;
    int n;
} FieldVec;

static int fields_push(Parser *p, FieldVec *fv, char *name, CType *type) {
    CField *nv = tmf_arena(p->st, (size_t)(fv->n + 1) * sizeof(CField),
                           sizeof(CField));
    if (nv == NULL) {
        return pfail(p, "out of memory");
    }
    if (fv->n > 0) {
        memcpy(nv, fv->v, (size_t)fv->n * sizeof(CField));
    }
    nv[fv->n].name = name;
    nv[fv->n].type = type;
    nv[fv->n].offset = 0;
    fv->v = nv;
    fv->n++;
    return 0;
}

static int cons_push(Parser *p, ConsVec *cv, const Cons *c) {
    Cons *nv = tmf_arena(p->st, (size_t)(cv->n + 1) * sizeof(Cons),
                         sizeof(Cons));
    if (nv == NULL) {
        return pfail(p, "out of memory");
    }
    if (cv->n > 0) {
        memcpy(nv, cv->v, (size_t)cv->n * sizeof(Cons));
    }
    nv[cv->n] = *c;
    cv->v = nv;
    cv->n++;
    return 0;
}

/* ------------------------------------------------------------------ */
/* Declaration specifiers, tags, and struct members. */

static char *make_tag_key(Parser *p, const char *kw, const char *tag,
                          size_t n) {
    size_t kwn = strlen(kw);
    char *key = tmf_arena(p->st, kwn + 1 + n + 1, 1);
    if (key == NULL) {
        return NULL;
    }
    memcpy(key, kw, kwn);
    key[kwn] = ' ';
    memcpy(key + kwn + 1, tag, n);
    key[kwn + 1 + n] = '\0';
    return key;
}

static int parse_members(Parser *p, FieldVec *fv);

static int parse_enumerators(Parser *p, CType *t) {
    int64_t nextval = 0;
    int hasneg = 0;
    for (;;) {
        const char *name;
        size_t namelen;
        int64_t cur = nextval;
        if (tok_is_punct(p, "}")) {
            advance(p);
            t->isunsigned = hasneg ? 0 : 1;
            return 0;
        }
        if (p->tok == TK_EOF) {
            return pfail(p, "expected '}' in enum");
        }
        if (tok_is_punct(p, ";")) {
            advance(p);
            continue;
        }
        if (p->tok != TK_IDENT || slice_is_keyword(p->ts, p->tn)) {
            return pfail(p, "expected enumerator name");
        }
        name = p->ts;
        namelen = p->tn;
        advance(p);
        if (tok_is_punct(p, "=")) {
            CVal v;
            advance(p);
            if (parse_const_expr(p, &v) < 0) {
                return -1;
            }
            cur = (int64_t)v.u;
        }
        if (cur < 0) {
            hasneg = 1;
        }
        register_const(p, name_cstr(p, name, namelen), cur);
        nextval = (int64_t)((uint64_t)cur + 1);
        if (tok_is_punct(p, ",")) {
            advance(p);
            continue;
        }
        if (tok_is_punct(p, "}")) {
            continue;
        }
        return pfail(p, "expected ',' or '}' in enum");
    }
}

static int parse_tagged(Parser *p, int kind, Spec *sp, int type_string) {
    const char *kw = kind == CT_STRUCT ? "struct" :
                     kind == CT_UNION ? "union" : "enum";
    int packed = sp->packed;
    size_t alignmin = sp->alignmin;
    const char *tag = NULL;
    size_t taglen = 0;
    CType *t = NULL;
    char *key = NULL;
    advance(p);                      /* the struct/union/enum keyword */
    if (skip_attributes(p, &packed, &alignmin) < 0) {
        return -1;
    }
    if (p->tok == TK_IDENT && !slice_is_keyword(p->ts, p->tn)) {
        tag = p->ts;
        taglen = p->tn;
        advance(p);
    }
    if (skip_attributes(p, &packed, &alignmin) < 0) {
        return -1;
    }
    if (tok_is_punct(p, "{")) {
        if (++p->depth > 100) {
            return pfail(p, "declaration is nested too deep");
        }
        if (tag != NULL) {
            key = make_tag_key(p, kw, tag, taglen);
            t = key != NULL ? lookup_tag_named(p, key) : NULL;
            if (t != NULL && t->complete) {
                char msg[160];
                snprintf(msg, sizeof msg, "attempt to redefine '%s'",
                         name_cstr(p, tag, taglen));
                p->depth--;
                return pfail(p, msg);
            }
            if (t == NULL) {
                t = tmf_newtype(p->st);
                if (t == NULL) {
                    p->depth--;
                    return pfail(p, "out of memory");
                }
                t->kind = kind;
                t->name = name_cstr(p, tag, taglen);
                if (kind == CT_ENUM) {
                    t->size = 4;
                    t->align = 4;
                }
                set_named(p, "tmf.tags", key, t);
            }
        }
        else {
            t = tmf_newtype(p->st);
            if (t == NULL) {
                p->depth--;
                return pfail(p, "out of memory");
            }
            t->kind = kind;
            if (kind == CT_ENUM) {
                t->size = 4;
                t->align = 4;
            }
        }
        advance(p);                  /* '{' */
        if (kind == CT_ENUM) {
            if (parse_enumerators(p, t) < 0) {
                p->depth--;
                return -1;
            }
            t->size = 4;
            t->align = 4;
            t->complete = 1;
        }
        else {
            FieldVec fv;
            char err[160];
            fv.v = NULL;
            fv.n = 0;
            if (parse_members(p, &fv) < 0) {
                p->depth--;
                return -1;
            }
            t->fields = fv.v;
            t->nfields = fv.n;
            if (skip_attributes(p, &packed, &alignmin) < 0) {
                p->depth--;
                return -1;
            }
            if (tmf_layout(t, packed, alignmin, err, sizeof err) < 0) {
                p->depth--;
                return pfail(p, err);
            }
        }
        p->depth--;
    }
    else {
        if (tag == NULL) {
            return pfail(p, "expected tag name");
        }
        key = make_tag_key(p, kw, tag, taglen);
        t = key != NULL ? lookup_tag_named(p, key) : NULL;
        if (t == NULL) {
            char msg[200];
            if (type_string) {
                snprintf(msg, sizeof msg,
                         "undeclared or implicit tag '%s'",
                         name_cstr(p, tag, taglen));
                return pfail(p, msg);
            }
            t = tmf_newtype(p->st);
            if (t == NULL) {
                return pfail(p, "out of memory");
            }
            t->kind = kind;
            t->name = name_cstr(p, tag, taglen);
            if (kind == CT_ENUM) {
                t->size = 4;
                t->align = 4;
            }
            set_named(p, "tmf.tags", key, t);
        }
    }
    sp->base = t;
    sp->packed = packed;
    sp->alignmin = alignmin;
    return 0;
}

static int parse_members(Parser *p, FieldVec *fv) {
    for (;;) {
        Spec sp;
        if (tok_is_punct(p, "}")) {
            advance(p);
            return 0;
        }
        if (p->tok == TK_EOF) {
            return pfail(p, "expected '}' in struct");
        }
        if (tok_is_punct(p, ";")) {
            advance(p);
            continue;
        }
        memset(&sp, 0, sizeof sp);
        if (parse_specifiers(p, &sp, 0) < 0) {
            return -1;
        }
        if (sp.storage != ST_NONE) {
            return pfail(p, "storage class in struct member");
        }
        if (tok_is_punct(p, ";")) {
            if (sp.base->kind != CT_STRUCT && sp.base->kind != CT_UNION) {
                return pfail(p, "expected member declarator");
            }
            if (fields_push(p, fv, NULL, sp.base) < 0) {
                return -1;
            }
            advance(p);
            continue;
        }
        for (;;) {
            Decl d;
            CType *mt;
            char err[160];
            p->decl_packed = 0;
            p->decl_align = 0;
            if (parse_declarator(p, sp.base, 0, &d) < 0) {
                return -1;
            }
            if (tok_is_punct(p, ":")) {
                return pfail(p, "bit-fields are not supported");
            }
            if (d.type->kind == CT_FUNC) {
                return pfail(p, "member is a function");
            }
            mt = d.type;
            if (mt->kind == CT_ARRAY &&
                tmf_layout(mt, 0, 0, err, sizeof err) < 0) {
                return pfail(p, err);
            }
            {
                size_t ma = tmf_base(mt)->align;
                if (sp.alignmin > ma || p->decl_align > ma) {
                    mt = tmf_copytype(p->st, mt);
                    if (mt == NULL) {
                        return pfail(p, "out of memory");
                    }
                    if (sp.alignmin > ma) {
                        mt->align = sp.alignmin;
                    }
                    if (p->decl_align > ma) {
                        mt->align = p->decl_align;
                    }
                }
            }
            if (fields_push(p, fv, name_cstr(p, d.name, d.namelen), mt) < 0) {
                return -1;
            }
            if (tok_is_punct(p, ",")) {
                advance(p);
                continue;
            }
            if (tok_is_punct(p, ";")) {
                advance(p);
                break;
            }
            return pfail(p, "expected ';' in struct member");
        }
    }
}

typedef struct TypeWords {
    int nlong;
    int fvoid, fbool, fchar, fshort, fint, ffloat, fdouble;
    int fsigned, funsigned;
} TypeWords;

static CType *build_scalar(Parser *p, const TypeWords *w) {
    CType *t = tmf_newtype(p->st);
    if (t == NULL) {
        perr(p, "out of memory");
        return NULL;
    }
    if (w->fvoid) {
        if (w->fbool || w->fchar || w->fshort || w->fint || w->ffloat ||
            w->fdouble || w->fsigned || w->funsigned || w->nlong > 0) {
            perr(p, "invalid type specifiers");
            return NULL;
        }
        t->kind = CT_VOID;
        t->align = 1;
        return t;
    }
    if (w->fbool) {
        if (w->fchar || w->fshort || w->fint || w->ffloat || w->fdouble ||
            w->fsigned || w->funsigned || w->nlong > 0) {
            perr(p, "invalid type specifiers");
            return NULL;
        }
        t->kind = CT_BOOL;
        t->size = 1;
        t->align = 1;
        t->complete = 1;
        return t;
    }
    if (w->ffloat) {
        if (w->fchar || w->fshort || w->fint || w->fdouble || w->fsigned ||
            w->funsigned || w->nlong > 0) {
            perr(p, "invalid type specifiers");
            return NULL;
        }
        t->kind = CT_FLOAT;
        t->size = 4;
        t->align = 4;
        t->complete = 1;
        return t;
    }
    if (w->fdouble) {
        if (w->fchar || w->fshort || w->fint || w->fsigned ||
            w->funsigned || w->nlong > 1) {
            perr(p, "invalid type specifiers");
            return NULL;
        }
        t->kind = CT_FLOAT;
        t->size = w->nlong == 1 ? 16 : 8;
        t->align = w->nlong == 1 ? 16 : 8;
        t->complete = 1;
        return t;
    }
    if (w->nlong > 2 || (w->fchar && (w->fshort || w->fint || w->nlong > 0)) ||
        (w->fshort && w->nlong > 0)) {
        perr(p, "invalid type specifiers");
        return NULL;
    }
    t->kind = CT_INT;
    t->isunsigned = w->funsigned;
    if (w->fchar) {
        t->size = 1;
        /* Plain char is unsigned on ARM64, as in its C. */
        t->isunsigned = w->funsigned || (CHAR_MIN == 0 && !w->fsigned);
    }
    else if (w->fshort) {
        t->size = 2;
    }
    else if (w->nlong > 0) {
        t->size = 8;
    }
    else {
        t->size = 4;
    }
    t->align = t->size;
    t->complete = 1;
    return t;
}

static int parse_specifiers(Parser *p, Spec *sp, int type_string) {
    TypeWords w;
    int pending_const = 0, saw_word = 0;
    memset(sp, 0, sizeof *sp);
    memset(&w, 0, sizeof w);
    for (;;) {
        if (p->tok != TK_IDENT) {
            break;
        }
        if (tok_is_ident(p, "__attribute__")) {
            if (skip_attributes(p, &sp->packed, &sp->alignmin) < 0) {
                return -1;
            }
            continue;
        }
        if (tok_is_ident(p, "const") || tok_is_ident(p, "__const") ||
            tok_is_ident(p, "__const__")) {
            pending_const = 1;
            advance(p);
            continue;
        }
        if (tok_is_ident(p, "volatile") || tok_is_ident(p, "restrict") ||
            tok_is_ident(p, "__restrict") ||
            tok_is_ident(p, "__restrict__") ||
            tok_is_ident(p, "__volatile__") || tok_is_ident(p, "inline") ||
            tok_is_ident(p, "__inline") || tok_is_ident(p, "__inline__") ||
            tok_is_ident(p, "__extension__")) {
            advance(p);
            continue;
        }
        if (tok_is_ident(p, "typedef") || tok_is_ident(p, "extern") ||
            tok_is_ident(p, "static")) {
            int st = tok_is_ident(p, "typedef") ? ST_TYPEDEF :
                     tok_is_ident(p, "extern") ? ST_EXTERN : ST_STATIC;
            if (sp->storage != ST_NONE) {
                return pfail(p, "duplicate storage class");
            }
            sp->storage = st;
            advance(p);
            continue;
        }
        if (tok_is_ident(p, "struct") || tok_is_ident(p, "union") ||
            tok_is_ident(p, "enum")) {
            int kind = tok_is_ident(p, "struct") ? CT_STRUCT :
                       tok_is_ident(p, "union") ? CT_UNION : CT_ENUM;
            if (sp->base != NULL || saw_word) {
                return pfail(p, "multiple type specifiers");
            }
            if (parse_tagged(p, kind, sp, type_string) < 0) {
                return -1;
            }
            continue;
        }
        {
            int *flag = NULL;
            if (tok_is_ident(p, "void")) {
                flag = &w.fvoid;
            }
            else if (tok_is_ident(p, "bool") || tok_is_ident(p, "_Bool")) {
                flag = &w.fbool;
            }
            else if (tok_is_ident(p, "char")) {
                flag = &w.fchar;
            }
            else if (tok_is_ident(p, "short")) {
                flag = &w.fshort;
            }
            else if (tok_is_ident(p, "int")) {
                flag = &w.fint;
            }
            else if (tok_is_ident(p, "float")) {
                flag = &w.ffloat;
            }
            else if (tok_is_ident(p, "double")) {
                flag = &w.fdouble;
            }
            else if (tok_is_ident(p, "signed") ||
                     tok_is_ident(p, "__signed__")) {
                flag = &w.fsigned;
            }
            else if (tok_is_ident(p, "unsigned")) {
                flag = &w.funsigned;
            }
            else if (tok_is_ident(p, "long")) {
                w.nlong++;
                saw_word = 1;
                advance(p);
                continue;
            }
            if (flag != NULL) {
                if (sp->base != NULL) {
                    return pfail(p, "multiple type specifiers");
                }
                if (*flag) {
                    return pfail(p, "duplicate type specifier");
                }
                *flag = 1;
                saw_word = 1;
                advance(p);
                continue;
            }
        }
        if (sp->base == NULL && !saw_word) {
            CType *bt = lookup_type(p, p->ts, p->tn);
            if (bt != NULL) {
                sp->base = bt;
                advance(p);
                continue;
            }
        }
        break;
    }
    if (saw_word) {
        CType *base = build_scalar(p, &w);
        if (base == NULL) {
            return -1;
        }
        sp->base = base;
    }
    if (sp->base == NULL) {
        return pfail(p, "expected type specifier");
    }
    if (pending_const) {
        CType *copy = tmf_copytype(p->st, sp->base);
        if (copy == NULL) {
            return pfail(p, "out of memory");
        }
        copy->isconst = 1;
        if (copy->kind == CT_STRUCT || copy->kind == CT_UNION ||
            copy->kind == CT_ENUM) {
            /* The original may still be incomplete; the copy must
            ** follow it when the tag is defined. */
            copy->orig = (CType *)tmf_base(sp->base);
        }
        sp->base = copy;
    }
    return 0;
}

/* ------------------------------------------------------------------ */
/* Declarators. A declarator is read from the name outwards: the    */
/* first thing read binds loosest. decl_rec collects constructors   */
/* in reading order, so `int *a[3]` (array of pointers) and          */
/* `int (*a)[3]` (pointer to an array) differ only in where the      */
/* parentheses fall. Applying the list in reverse to the base type  */
/* then builds the type.                                             */

static int parse_params(Parser *p, CField **out, int *nout, int *isvararg) {
    FieldVec fv;
    fv.v = NULL;
    fv.n = 0;
    *out = NULL;
    *nout = 0;
    *isvararg = 0;
    advance(p);                      /* '(' */
    if (tok_is_punct(p, ")")) {
        advance(p);
        return 0;
    }
    if (tok_is_ident(p, "void")) {
        LexSnap save = lex_save(p);
        advance(p);
        if (tok_is_punct(p, ")")) {
            advance(p);
            return 0;
        }
        lex_restore(p, &save);
    }
    for (;;) {
        Spec sp;
        CType *pt;
        char *pname = NULL;
        if (tok_is_punct(p, "...")) {
            advance(p);
            if (!tok_is_punct(p, ")")) {
                return pfail(p, "expected ')' after ...");
            }
            advance(p);
            *isvararg = 1;
            break;
        }
        memset(&sp, 0, sizeof sp);
        if (parse_specifiers(p, &sp, 0) < 0) {
            return -1;
        }
        pt = sp.base;
        if (!tok_is_punct(p, ",") && !tok_is_punct(p, ")")) {
            Decl d;
            if (parse_declarator(p, pt, 1, &d) < 0) {
                return -1;
            }
            pt = d.type;
            if (d.hasname) {
                pname = name_cstr(p, d.name, d.namelen);
            }
        }
        /* An array or function parameter decays to a pointer. */
        if (pt->kind == CT_ARRAY || pt->kind == CT_FUNC) {
            CType *nt;
            char err[160];
            if (pt->kind == CT_ARRAY &&
                tmf_layout(pt, 0, 0, err, sizeof err) < 0) {
                return pfail(p, err);
            }
            nt = tmf_newtype(p->st);
            if (nt == NULL) {
                return pfail(p, "out of memory");
            }
            nt->kind = CT_PTR;
            nt->elem = pt->kind == CT_ARRAY ? pt->elem : pt;
            nt->size = sizeof(void *);
            nt->align = sizeof(void *);
            nt->complete = 1;
            pt = nt;
        }
        if (fields_push(p, &fv, pname, pt) < 0) {
            return -1;
        }
        if (tok_is_punct(p, ",")) {
            advance(p);
            continue;
        }
        if (tok_is_punct(p, ")")) {
            advance(p);
            break;
        }
        return pfail(p, "expected ',' or ')' in parameters");
    }
    *out = fv.v;
    *nout = fv.n;
    return 0;
}

static int parse_suffixes(Parser *p, ConsVec *cv) {
    for (;;) {
        Cons c;
        if (tok_is_ident(p, "__attribute__")) {
            if (skip_attributes(p, &p->decl_packed, &p->decl_align) < 0) {
                return -1;
            }
            continue;
        }
        if (tok_is_punct(p, "[")) {
            memset(&c, 0, sizeof c);
            c.kind = CT_ARRAY;
            advance(p);
            if (tok_is_punct(p, "]")) {
                c.isvla = 1;
            }
            else if (tok_is_punct(p, "?")) {
                advance(p);
                c.isvla = 1;
                c.isqmark = 1;
                if (!tok_is_punct(p, "]")) {
                    return pfail(p, "expected ']' in array declarator");
                }
            }
            else {
                CVal v;
                if (parse_const_expr(p, &v) < 0) {
                    return -1;
                }
                if (!v.unsig && (int64_t)v.u < 0) {
                    return pfail(p, "array size is negative");
                }
                c.count = (size_t)v.u;
            }
            if (!tok_is_punct(p, "]")) {
                return pfail(p, "expected ']' in array declarator");
            }
            advance(p);
            if (cons_push(p, cv, &c) < 0) {
                return -1;
            }
            continue;
        }
        if (tok_is_punct(p, "(")) {
            memset(&c, 0, sizeof c);
            c.kind = CT_FUNC;
            if (parse_params(p, &c.params, &c.nparams, &c.isvararg) < 0) {
                return -1;
            }
            if (cons_push(p, cv, &c) < 0) {
                return -1;
            }
            continue;
        }
        return 0;
    }
}

static int decl_rec_inner(Parser *p, int allow_abstract, ConsVec *cv,
                          const char **name, size_t *namelen, int *hasname) {
    while (tok_is_ident(p, "__attribute__")) {
        if (skip_attributes(p, &p->decl_packed, &p->decl_align) < 0) {
            return -1;
        }
    }
    if (tok_is_punct(p, "*")) {
        Cons c;
        memset(&c, 0, sizeof c);
        c.kind = CT_PTR;
        advance(p);
        while (p->tok == TK_IDENT) {
            if (tok_is_ident(p, "const") || tok_is_ident(p, "__const") ||
                tok_is_ident(p, "__const__")) {
                c.isconst = 1;
                advance(p);
                continue;
            }
            if (tok_is_ident(p, "volatile") ||
                tok_is_ident(p, "__volatile__") ||
                tok_is_ident(p, "restrict") ||
                tok_is_ident(p, "__restrict") ||
                tok_is_ident(p, "__restrict__")) {
                advance(p);
                continue;
            }
            if (tok_is_ident(p, "__attribute__")) {
                if (skip_attributes(p, &p->decl_packed, &p->decl_align) < 0) {
                    return -1;
                }
                continue;
            }
            break;
        }
        if (decl_rec(p, allow_abstract, cv, name, namelen, hasname) < 0) {
            return -1;
        }
        return cons_push(p, cv, &c);
    }
    if (tok_is_punct(p, "(")) {
        LexSnap save = lex_save(p);
        int is_paren;
        advance(p);
        if (p->failed) {
            return -1;
        }
        if (tok_is_punct(p, "*") || tok_is_punct(p, "(")) {
            is_paren = 1;
        }
        else if (p->tok == TK_IDENT) {
            is_paren = tok_is_ident(p, "__attribute__") ||
                       (!slice_is_type_word(p->ts, p->tn) &&
                        !slice_is_keyword(p->ts, p->tn) &&
                        lookup_type(p, p->ts, p->tn) == NULL);
        }
        else {
            is_paren = 0;
        }
        lex_restore(p, &save);
        if (is_paren) {
            advance(p);              /* '(' */
            if (decl_rec(p, allow_abstract, cv, name, namelen,
                         hasname) < 0) {
                return -1;
            }
            if (!tok_is_punct(p, ")")) {
                return pfail(p, "expected ')' in declarator");
            }
            advance(p);
            return parse_suffixes(p, cv);
        }
    }
    if (p->tok == TK_IDENT && !slice_is_keyword(p->ts, p->tn)) {
        *name = p->ts;
        *namelen = p->tn;
        *hasname = 1;
        advance(p);
    }
    else if (!allow_abstract) {
        return pfail(p, "expected identifier in declaration");
    }
    return parse_suffixes(p, cv);
}

static int decl_rec(Parser *p, int allow_abstract, ConsVec *cv,
                    const char **name, size_t *namelen, int *hasname) {
    int rc;
    if (++p->depth > 100) {
        return pfail(p, "declarator is nested too deep");
    }
    rc = decl_rec_inner(p, allow_abstract, cv, name, namelen, hasname);
    p->depth--;
    return rc;
}

static int parse_declarator(Parser *p, CType *base, int allow_abstract,
                            Decl *out) {
    ConsVec cv;
    const char *name = NULL;
    size_t namelen = 0;
    int hasname = 0;
    CType *t = base;
    int i;
    memset(out, 0, sizeof *out);
    cv.v = NULL;
    cv.n = 0;
    if (decl_rec(p, allow_abstract, &cv, &name, &namelen, &hasname) < 0) {
        return -1;
    }
    out->name = name;
    out->namelen = namelen;
    out->hasname = hasname;
    for (i = cv.n - 1; i >= 0; i--) {
        Cons *c = &cv.v[i];
        CType *nt = tmf_newtype(p->st);
        if (nt == NULL) {
            return pfail(p, "out of memory");
        }
        nt->kind = c->kind;
        nt->elem = t;
        if (c->kind == CT_PTR) {
            nt->isconst = c->isconst;
            nt->size = sizeof(void *);
            nt->align = sizeof(void *);
            nt->complete = 1;
        }
        else if (c->kind == CT_ARRAY) {
            char lerr[160];
            nt->count = c->count;
            nt->isvla = c->isvla;
            nt->isqmark = c->isqmark;
            nt->align = t->align;
            /* Lay out inner arrays as they are built, so an outer
            ** array of arrays finds its element complete. Failure is
            ** left for the caller that needs a complete type. */
            (void)tmf_layout(nt, 0, 0, lerr, sizeof lerr);
        }
        else {                       /* CT_FUNC */
            nt->fields = c->params;
            nt->nfields = c->nparams;
            nt->isvararg = c->isvararg;
            nt->align = 1;
        }
        t = nt;
    }
    out->type = t;
    return 0;
}

/* ------------------------------------------------------------------ */
/* Whole declarations, and the two entry points. */

static int parse_declaration(Parser *p) {
    Spec sp;
    memset(&sp, 0, sizeof sp);
    if (parse_specifiers(p, &sp, 0) < 0) {
        return -1;
    }
    if (tok_is_punct(p, ";")) {
        if (sp.storage == ST_TYPEDEF) {
            return pfail(p, "expected declarator after typedef");
        }
        advance(p);
        return 0;
    }
    /* LuaJIT lets a struct, union or enum specifier end the text. */
    if (p->tok == TK_EOF && sp.base != NULL &&
        (sp.base->kind == CT_STRUCT || sp.base->kind == CT_UNION ||
         sp.base->kind == CT_ENUM)) {
        return 0;
    }
    for (;;) {
        Decl d;
        char *sym = NULL;
        char *name;
        int64_t initval = 0;
        int hasinit = 0;
        char err[160];
        p->decl_packed = 0;
        p->decl_align = 0;
        if (parse_declarator(p, sp.base, 0, &d) < 0) {
            return -1;
        }
        if (tok_is_ident(p, "__asm__") || tok_is_ident(p, "__asm") ||
            tok_is_ident(p, "asm")) {
            advance(p);
            if (tok_is_ident(p, "volatile") ||
                tok_is_ident(p, "__volatile__")) {
                advance(p);
            }
            if (!tok_is_punct(p, "(")) {
                return pfail(p, "expected '(' in asm");
            }
            advance(p);
            if (p->tok != TK_STR) {
                return pfail(p, "expected string in asm");
            }
            sym = decode_string(p);
            if (sym == NULL) {
                return pfail(p, "out of memory");
            }
            advance(p);
            if (!tok_is_punct(p, ")")) {
                return pfail(p, "expected ')' in asm");
            }
            advance(p);
        }
        if (skip_attributes(p, &p->decl_packed, &p->decl_align) < 0) {
            return -1;
        }
        if (tok_is_punct(p, "=")) {
            CVal v;
            if (!(sp.storage == ST_STATIC && d.type == sp.base &&
                  d.type->isconst &&
                  (d.type->kind == CT_INT || d.type->kind == CT_ENUM ||
                   d.type->kind == CT_BOOL))) {
                return pfail(p, "expected ';'");
            }
            advance(p);
            if (parse_const_expr(p, &v) < 0) {
                return -1;
            }
            initval = (int64_t)v.u;
            hasinit = 1;
        }
        if (d.type->kind == CT_ARRAY &&
            tmf_layout(d.type, 0, 0, err, sizeof err) < 0) {
            return pfail(p, err);
        }
        if (sp.storage != ST_TYPEDEF &&
            (d.type->kind == CT_STRUCT || d.type->kind == CT_UNION) &&
            !d.type->complete) {
            return pfail(p, "variable has incomplete type");
        }
        name = name_cstr(p, d.name, d.namelen);
        if (name == NULL) {
            return pfail(p, "out of memory");
        }
        if (sym == NULL) {
            sym = name;
        }
        if (sp.storage == ST_TYPEDEF) {
            if (lookup_type(p, d.name, d.namelen) == NULL) {
                set_named(p, "tmf.types", name, d.type);
            }
        }
        else if (hasinit) {
            register_const(p, name, initval);
        }
        else if (d.type->kind == CT_FUNC) {
            register_decl(p, "tmf.funcs", name, d.type, sym);
        }
        else {
            register_decl(p, "tmf.vars", name, d.type, sym);
        }
        if (tok_is_punct(p, ",")) {
            advance(p);
            continue;
        }
        if (tok_is_punct(p, ";")) {
            advance(p);
            return 0;
        }
        if (p->tok == TK_EOF) {
            return 0;
        }
        return pfail(p, "expected ',' or ';'");
    }
}

static void parser_init(Parser *p, lua_State *L, const char *text) {
    memset(p, 0, sizeof *p);
    p->L = L;
    p->st = tmf_state(L);
    p->p = text;
    p->line = 1;
    advance(p);
}

static int parser_raise(Parser *p) {
    return luaL_error(p->L, "%s near '%s' at line %d", p->errwhat,
                      p->errtok, p->errline);
}

int tmf_cdef(lua_State *L) {
    const char *text = luaL_checkstring(L, 1);
    Parser p;
    if (strlen(text) > 1048576) {
        return luaL_error(L, "declaration text is too long");
    }
    parser_init(&p, L, text);
    while (p.tok != TK_EOF && !p.failed) {
        if (tok_is_punct(&p, ";")) {
            advance(&p);
        }
        else if (parse_declaration(&p) < 0) {
            break;
        }
    }
    if (p.failed) {
        return parser_raise(&p);
    }
    return 0;
}

const CType *tmf_parsetype(lua_State *L, const char *text) {
    Parser p;
    Spec sp;
    CType *t;
    char err[160];
    parser_init(&p, L, text);
    memset(&sp, 0, sizeof sp);
    if (parse_specifiers(&p, &sp, 1) < 0) {
        parser_raise(&p);
    }
    t = sp.base;
    if (p.tok != TK_EOF) {
        Decl d;
        if (parse_declarator(&p, t, 1, &d) < 0) {
            parser_raise(&p);
        }
        if (d.hasname) {
            perr(&p, "expected end of type");
            parser_raise(&p);
        }
        t = d.type;
    }
    if (p.tok != TK_EOF) {
        perr(&p, "expected end of type");
        parser_raise(&p);
    }
    if (t->kind == CT_ARRAY && tmf_layout(t, 0, 0, err, sizeof err) < 0) {
        perr(&p, err);
        parser_raise(&p);
    }
    return t;
}
