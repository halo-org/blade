#include "pipeline.h"
#include <string.h>

static bool error(Pipeline *p, Id offset, const char *why) {
    if (!p->error) {
        p->error = why;
        p->error_offset = offset;
    }
    return false;
}

static bool at(Pipeline *p, Id token, const char *why) {
    return error(p, p->tok.offset[token], why);
}

static bool digit(unsigned c) { return c - '0' < 10; }
static bool alpha(unsigned c) { return (c | 32) - 'a' < 26 || c == '_'; }

static unsigned keyword(const char *s, Id n) {
    switch (n) {
    case 2: if (!memcmp(s, "fn", 2)) return FN; break;
    case 3:
        if (!memcmp(s, "mod", 3)) return MOD;
        if (!memcmp(s, "let", 3)) return LET;
        if (!memcmp(s, "u32", 3)) return U32;
        break;
    case 4:
        if (!memcmp(s, "uses", 4)) return USES;
        if (!memcmp(s, "spec", 4)) return SPEC;
        if (!memcmp(s, "bool", 4)) return BOOL;
        if (!memcmp(s, "true", 4)) return TRUE;
        break;
    case 5:
        if (!memcmp(s, "false", 5)) return FALSE;
        if (!memcmp(s, "steps", 5)) return STEPS;
        if (!memcmp(s, "stack", 5)) return STACK;
        break;
    case 6:
        if (!memcmp(s, "ensure", 6)) return ENSURE;
        if (!memcmp(s, "result", 6)) return RESULT;
        if (!memcmp(s, "bounds", 6)) return BOUNDS;
        if (!memcmp(s, "return", 6)) return RETURN;
        if (!memcmp(s, "select", 6)) return SELECT;
        break;
    }
    return IDENT;
}

static const bool punctuation[256] = {
    ['('] = true, [')'] = true, ['{'] = true, ['}'] = true, [':'] = true,
    [','] = true, [';'] = true, ['='] = true, ['+'] = true, ['-'] = true,
    ['*'] = true, ['^'] = true, ['|'] = true, ['&'] = true, ['<'] = true
};

bool lex(Pipeline *p, const char *source, Id size) {
    const unsigned char *s = (const unsigned char *)source;
    Tokens *t = &p->tok;
    p->source = source;
    p->error = NULL;
    p->cursor = p->error_offset = t->count = p->fn.count = 0;
    p->ast.count = p->mir.count = 0;
    if (size > SOURCE_LIMIT) return error(p, SOURCE_LIMIT, "source limit");
    Id n = 0;
    for (Id i = 0; i < size;) {
        Id start = i;
        unsigned c = s[i++];
        if (c == ' ' || c == '\n' || c == '\t' || c == '\r') continue;
        if (alpha(c)) {
            while (i < size && (alpha(s[i]) || digit(s[i]))) i++;
            c = keyword(source + start, i - start);
        } else if (digit(c)) {
            while (i < size && digit(s[i])) i++;
            c = NUM;
        } else if (c == '=' && i < size && s[i] == '=') {
            c = EQ;
            i++;
        } else if (c == '-' && i < size && s[i] == '>') {
            c = ARROW;
            i++;
        } else if (!punctuation[c]) {
            return error(p, start, "invalid character");
        }
        if (i - start > 255) return error(p, start, "token too long");
        if (n == TOKEN_LIMIT - 1) return error(p, start, "token limit");
        t->tag[n] = c;
        t->length[n] = i - start;
        t->offset[n++] = start;
    }
    t->tag[n] = END;
    t->length[n] = 0;
    t->offset[n] = size;
    t->count = n + 1;
    return true;
}

static unsigned peek(const Pipeline *p) { return p->tok.tag[p->cursor]; }

static bool take(Pipeline *p, unsigned tag) {
    if (peek(p) != tag) return false;
    p->cursor++;
    return true;
}

static bool need(Pipeline *p, unsigned tag) {
    return take(p, tag) || at(p, p->cursor, "unexpected token");
}

static unsigned type(Pipeline *p) {
    if (take(p, U32)) return U32;
    if (take(p, BOOL)) return BOOL;
    at(p, p->cursor, "expected type");
    return 0;
}

static Id node(Pipeline *p, Id span, unsigned tag, unsigned ty, Id x, Id y, Id z) {
    Nodes *a = &p->ast;
    if (a->count == NODE_LIMIT) {
        at(p, span, "node limit");
        return 0;
    }
    Id i = a->count++;
    a->tag[i] = tag;
    a->type_id[i] = ty;
    a->span[i] = span;
    a->lhs[i] = x;
    a->rhs[i] = y;
    a->extra[i] = z;
    return i;
}

static Id number(Pipeline *p, Id t) {
    const char *s = p->source + p->tok.offset[t];
    Id value = 0;
    for (unsigned i = 0; i < p->tok.length[t]; i++) {
        unsigned d = s[i] - '0';
        if (value > (UINT32_MAX - d) / 10) {
            at(p, t, "u32 overflow");
            return 0;
        }
        value = 10 * value + d;
    }
    return value;
}

static const bool binary[256] = {
    [EQ] = true, ['<'] = true, ['|'] = true, ['^'] = true, ['&'] = true,
    ['+'] = true, ['-'] = true, ['*'] = true
};

/* Postorder construction makes all subsequent walks iterative. */
static Id expr(Pipeline *p, bool allow_op, unsigned depth) {
    Id t = p->cursor, left;
    if (depth >= DEPTH_LIMIT) {
        at(p, t, "expression depth");
        return 0;
    }
    unsigned op = peek(p);
    if (take(p, NUM)) {
        left = node(p, t, NUM, U32, number(p, t), 0, 0);
    } else if (take(p, RESULT)) {
        left = node(p, t, RESULT, 0, 0, 0, 0);
    } else if (take(p, TRUE) || take(p, FALSE)) {
        left = node(p, t, NUM, BOOL, op == TRUE, 0, 0);
    } else if (take(p, IDENT) || take(p, SELECT)) {
        if (op == IDENT && peek(p) != '(') {
            left = node(p, t, IDENT, 0, 0, 0, 0);
        } else {
            if (!need(p, '(')) return 0;
            Id x = expr(p, true, depth + 1);
            if (p->error || !need(p, ',')) return 0;
            Id y = expr(p, true, depth + 1), z = 0;
            if (op == SELECT) {
                if (p->error || !need(p, ',')) return 0;
                z = expr(p, true, depth + 1);
            }
            if (p->error || !need(p, ')')) return 0;
            left = node(p, t, op == IDENT ? CALL : SELECT, 0, x, y, z);
        }
    } else if (take(p, '(')) {
        left = expr(p, true, depth + 1);
        if (p->error || !need(p, ')')) return 0;
    } else {
        at(p, t, "expected expression");
        return 0;
    }
    if (!p->error && allow_op && binary[peek(p)]) {
        t = p->cursor++;
        op = p->tok.tag[t];
        Id right = expr(p, false, depth + 1);
        if (p->error) return 0;
        left = node(p, t, op, 0, left, right, 0);
    }
    return left;
}

bool parse(Pipeline *p) {
    Functions *fn = &p->fn;
    if (!need(p, MOD) || !need(p, IDENT) || !need(p, '{')) return false;
    while (peek(p) != '}') {
        if (fn->count == FUNCTION_LIMIT) return at(p, p->cursor, "function limit");
        Id f = fn->count++;
        if (!need(p, FN)) return false;
        fn->name[f] = p->cursor;
        fn->ast[f] = p->ast.count;
        if (!need(p, IDENT) || !need(p, '(')) return false;
        for (Id i = 0; i < 2; i++) {
            Id arg = p->cursor;
            if (!need(p, IDENT) || !need(p, ':')) return false;
            unsigned ty = type(p);
            if (!ty || !need(p, i == 0 ? ',' : ')')) return false;
            node(p, arg, ARG, ty, i, 0, 0);
        }
        if (!need(p, ARROW)) return false;
        fn->result[f] = type(p);
        if (p->error || !need(p, USES) || !need(p, '(') || !need(p, ')') ||
            !need(p, BOUNDS) || !need(p, '(') || !need(p, STACK) ||
            !need(p, ':') || !need(p, NUM)) return false;
        fn->stack[f] = number(p, p->cursor - 1);
        if (!need(p, ',') || !need(p, STEPS) || !need(p, ':') || !need(p, NUM))
            return false;
        fn->steps[f] = number(p, p->cursor - 1);
        if (p->error || !need(p, ')') || !need(p, '{') || !need(p, SPEC) ||
            !need(p, '{') || !need(p, ENSURE)) return false;
        Id post = p->cursor - 1;
        Id check = expr(p, true, 0);
        if (p->error || !need(p, ';') || !need(p, '}')) return false;
        node(p, post, ENSURE, BOOL, check, 0, 0);
        while (take(p, LET)) {
            Id name = p->cursor;
            if (!need(p, IDENT) || !need(p, ':')) return false;
            unsigned ty = type(p);
            if (p->error || !need(p, '=')) return false;
            Id init = expr(p, true, 0);
            if (p->error || !need(p, ';')) return false;
            node(p, name, LET, ty, init, 0, 0);
            if (p->error) return false;
        }
        Id ret = p->cursor;
        if (!need(p, RETURN)) return false;
        Id result = expr(p, true, 0);
        if (p->error || !need(p, ';') || !need(p, '}')) return false;
        node(p, ret, RETURN, fn->result[f], result, 0, 0);
        if (p->error) return false;
    }
    fn->ast[fn->count] = p->ast.count;
    if (!need(p, '}') || !need(p, END)) return false;
    return fn->count || at(p, p->cursor - 1, "empty program");
}

/* Open addressing. IDs are biased by one only inside the tables. Each
 * scope fills at most half its table. Compare full slices, not hashes. */
_Static_assert((FUNCTION_LIMIT & (FUNCTION_LIMIT - 1)) == 0, "power of two");
_Static_assert((LOCAL_LIMIT & (LOCAL_LIMIT - 1)) == 0, "power of two");
static Id *lookup(const Pipeline *p, Id name, Id *table, Id mask, const Id *names) {
    Id len = p->tok.length[name], hash = 0;
    const char *s = p->source + p->tok.offset[name];
    for (Id i = 0; i < len; i++) hash = hash * 33 + (unsigned char)s[i];
    for (Id slot = hash & mask;; slot = (slot + 1) & mask) {
        Id entry = table[slot];
        if (!entry) return &table[slot];
        Id t = names[entry - 1];
        if (p->tok.length[t] == len && !memcmp(s, p->source + p->tok.offset[t], len))
            return &table[slot];
    }
}

static Id *global(Pipeline *p, Id name) {
    return lookup(p, name, p->globals, FUNCTION_LIMIT * 2 - 1, p->fn.name);
}

bool resolve(Pipeline *p) {
    Functions *fn = &p->fn;
    Nodes *a = &p->ast;
    memset(p->globals, 0, sizeof p->globals);
    for (Id f = 0; f < fn->count; f++) {
        bool in_spec = true;
        Id locals[LOCAL_LIMIT * 2] = {0}, count = 0;
        for (Id i = fn->ast[f]; i < fn->ast[f + 1]; i++) {
            Id t = a->span[i], x = a->lhs[i], y = a->rhs[i];
            unsigned op = a->tag[i], ty = a->type_id[i];
            if (op == NUM) continue;
            if (op == RESULT) {
                if (!in_spec) return at(p, t, "result outside spec");
                a->type_id[i] = fn->result[f];
                continue;
            }
            if (op == ENSURE) in_spec = false;
            if (op == LET || op == RETURN || op == ENSURE) {
                if (ty != a->type_id[x]) return at(p, t, "type mismatch");
                a->type_id[i] = a->type_id[x];
                if (op != LET) continue;
            }
            if (op == ARG || op == LET || op == IDENT) {
                Id *slot = lookup(p, t, locals, LOCAL_LIMIT * 2 - 1, a->span);
                if (op == IDENT) {
                    if (!*slot) return at(p, t, "unbound variable");
                    a->lhs[i] = *slot - 1;
                    a->type_id[i] = a->type_id[*slot - 1];
                } else {
                    if (*slot) return at(p, t, "duplicate binding");
                    if (count++ == LOCAL_LIMIT) return at(p, t, "local limit");
                    *slot = i + 1;
                }
                continue;
            }
            unsigned l = a->type_id[x], r = a->type_id[y];
            if (op == CALL) {
                Id id = *global(p, t);
                if (!id) return at(p, t, "unknown or forward call");
                Id arg = fn->ast[id - 1];
                if (l != a->type_id[arg] || r != a->type_id[arg + 1])
                    return at(p, t, "argument type");
                a->extra[i] = id - 1;
                a->type_id[i] = fn->result[id - 1];
            } else if (op == SELECT) {
                if (l != BOOL || r != a->type_id[a->extra[i]])
                    return at(p, t, "select type");
                a->type_id[i] = r;
            } else {
                if (l != r || (op != EQ && l != U32)) return at(p, t, "operand type");
                a->type_id[i] = op == EQ || op == '<' ? BOOL : U32;
            }
        }
        Id *slot = global(p, fn->name[f]);
        if (*slot) return at(p, fn->name[f], "duplicate function");
        *slot = f + 1;
    }
    return true;
}

/* Relocate operand IDs while copying one instruction. Literals, argument
 * numbers and function IDs are not SSA references. Also safe in place. */
static void relocate(Nodes *out, Id j, const Nodes *in, Id i, const Id *map) {
    unsigned op = in->tag[i];
    Id x = in->lhs[i], y = in->rhs[i], z = in->extra[i];
    if (op != NUM && op != ARG && op != RESULT) {
        x = map[x];
        if (op != RETURN && op != ENSURE) y = map[y];
        if (op == SELECT) z = map[z];
    }
    out->tag[j] = op;
    out->type_id[j] = in->type_id[i];
    out->span[j] = in->span[i];
    out->lhs[j] = x;
    out->rhs[j] = y;
    out->extra[j] = z;
}

void lower(Pipeline *p) {
    Nodes *a = &p->ast, *m = &p->mir;
    Functions *fn = &p->fn;
    Id j = 0;
    for (Id f = 0; f < fn->count; f++) {
        fn->mir[f] = j;
        for (Id i = fn->ast[f]; i < fn->ast[f + 1]; i++) {
            if (a->tag[i] == LET || a->tag[i] == IDENT) {
                p->map[i] = p->map[a->lhs[i]];
            } else {
                p->map[i] = j;
                relocate(m, j++, a, i, p->map);
            }
        }
    }
    m->count = fn->mir[fn->count] = j;
}

void dce(Pipeline *p) {
    Nodes *m = &p->mir;
    Functions *fn = &p->fn;
    Id *live = p->map;
    memset(live, 0, m->count * sizeof *live);
    for (Id i = m->count; i-- > 0;) {
        unsigned op = m->tag[i];
        if (op == RETURN || op == ENSURE) live[i] = 1;
        if (!live[i] || op == ARG || op == NUM || op == RESULT) continue;
        live[m->lhs[i]] = 1;
        if (op != RETURN && op != ENSURE) live[m->rhs[i]] = 1;
        if (op == SELECT) live[m->extra[i]] = 1;
    }
    /* Postorder lets each live bit turn into its new ID as we compact. */
    Id j = 0;
    for (Id f = 0; f < fn->count; f++) {
        Id first = fn->mir[f];
        fn->mir[f] = j;
        for (Id i = first; i < fn->mir[f + 1]; i++) {
            if (!live[i]) continue;
            live[i] = j;
            relocate(m, j++, m, i, live);
        }
    }
    m->count = fn->mir[fn->count] = j;
}
