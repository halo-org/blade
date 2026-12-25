#include "pipeline.h"
#ifdef NDEBUG
#error Run tests with assertions enabled
#endif
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

Id workload(char *s);
static Pipeline p;
static char text[SOURCE_LIMIT + 1];

static bool compile(const char *s, Id bytes) {
    if (!lex(&p, s, bytes) || !parse(&p) || !resolve(&p)) return false;
    lower(&p);
    return true;
}

static void reject(const char *s, const char *reason) {
    assert(!compile(s, strlen(s)));
    assert(p.error_offset <= strlen(s));
    if (strcmp(p.error, reason)) {
        fprintf(stderr, "got %s, expected %s\n", p.error, reason);
        abort();
    }
}

/* Interpret either postorder pool for the bounded fixtures. Evaluate the
 * postcondition after the body so RESULT has the actual return value. */
static Id evaluate(const Nodes *a, Id f, Id arg0, Id arg1) {
    const Id *starts = a == &p.ast ? p.fn.ast : p.fn.mir;
    Id start = starts[f], end = starts[f + 1], post = start;
    Id slot[128] = {0}, result = 0;
    assert(end <= a->count && end > start && end - start <= 128);
    assert(a->tag[end - 1] == RETURN);
    while (post < end && a->tag[post] != ENSURE) post++;
    assert(post < end);
    for (int pass = 0; pass < 2; pass++) {
        for (Id i = start; i < end; i++) {
            unsigned op = a->tag[i];
            Id *out = &slot[i - start];
            Id x = a->lhs[i], y = a->rhs[i], z = a->extra[i];
            assert(a->span[i] < p.tok.count);
            assert(a->type_id[i] == U32 || a->type_id[i] == BOOL);
            if (op == ARG) {
                assert(x < 2);
                *out = x ? arg1 : arg0;
                continue;
            }
            if ((i <= post) != pass) continue;
            if (op == NUM || op == RESULT) {
                *out = op == NUM ? x : result;
                continue;
            }
            assert(start <= x && x < i);
            x = slot[x - start];
            if (op == ENSURE || op == RETURN || op == IDENT || op == LET) {
                if (op == ENSURE) assert(x == 1);
                if (op == RETURN) result = x;
                if (op == IDENT || op == LET) assert(a == &p.ast);
                *out = x;
                continue;
            }
            assert(start <= y && y < i);
            y = slot[y - start];
            switch (op) {
            case CALL:
                assert(z < f);
                *out = evaluate(a, z, x, y);
                break;
            case SELECT:
                assert(start <= z && z < i && x <= 1);
                *out = x ? y : slot[z - start];
                break;
            case EQ:  *out = x == y; break;
            case '<': *out = x < y; break;
            case '+': *out = x + y; break;
            case '-': *out = x - y; break;
            case '*': *out = x * y; break;
            case '&': *out = x & y; break;
            case '|': *out = x | y; break;
            case '^': *out = x ^ y; break;
            default: abort();
            }
        }
    }
    return result;
}

#define SIG "(x:u32,y:u32)->u32 uses() bounds(stack:8,steps:32){"
#define POST "spec{ensure result==x;}"
#define OPEN "mod m{ fn sum" SIG
#define BODY OPEN POST

static void examples(void) {
    const char *s = OPEN "spec{ensure result==(x+y);} let t:u32=x+y; return t;}"
        "fn mix" SIG "spec{ensure result<256;}"
        "let dead:u32=sum(x,y); let more:u32=dead+4;"
        "let a:u32=select(x<y,sum(x,y),x-y); return a&255;}}";
    for (Id i = 0; i < strlen(s); i++) assert(!compile(s, i));
    assert(compile(s, strlen(s)));
    assert(p.fn.stack[0] == 8 && p.fn.steps[1] == 32);
    Id before = p.mir.count;
    dce(&p);
    assert(p.mir.count + 3 == before);
    for (Id x = 0; x < 256; x++) {
        for (Id y = 0; y < 256; y++) {
            Id want = (x < y ? x + y : x - y) & 255;
            assert(evaluate(&p.mir, 1, x, y) == want);
        }
    }
    assert(evaluate(&p.mir, 0, UINT32_MAX, 2) == 1);
    reject("", "unexpected token");
    reject("mod empty{}", "empty program");
    reject(BODY "return 4294967296;}}", "u32 overflow");
    reject(BODY "return @;}}", "invalid character");
    reject(BODY "return x+y+1;}}", "unexpected token");
    reject(BODY "return sum(x,y);}}", "unknown or forward call");
    reject(BODY "return absent;}}", "unbound variable");
    reject(BODY "return result;}}", "result outside spec");
    reject(BODY "return x<y;}}", "type mismatch");
    reject(BODY "return x*true;}}", "operand type");
    reject(BODY "return select(x,y,0);}}", "select type");
    reject(BODY "return select(true,x,false);}}", "select type");
    reject(OPEN "spec{ensure 1;} return x;}}", "type mismatch");
    reject(BODY "let dead:u32=true; return x;}}", "type mismatch");
    reject(BODY "let x:u32=x; return x;}}", "duplicate binding");
    reject(BODY "return x;} fn sum" SIG POST "return x;}}", "duplicate function");
    reject(BODY "return x;} fn f" SIG POST "return sum(y,true);}}", "argument type");
}

static Id tree(Id pos, Id leaves) {
    if (leaves == 1) text[pos++] = 'x';
    else {
        text[pos++] = '(';
        pos = tree(pos, leaves / 2);
        text[pos++] = '+';
        pos = tree(pos, leaves - leaves / 2);
        text[pos++] = ')';
    }
    return pos;
}

static void limits(void) {
    memset(text, ' ', sizeof text);
    assert(lex(&p, text, SOURCE_LIMIT));
    assert(!lex(&p, text, SOURCE_LIMIT+1) && !strcmp(p.error, "source limit"));
    memset(text, ';', TOKEN_LIMIT);
    assert(lex(&p, text, TOKEN_LIMIT-1));
    assert(!lex(&p, text, TOKEN_LIMIT) && !strcmp(p.error, "token limit"));
    memset(text, 'a', 256);
    assert(lex(&p, text, 255));
    assert(!lex(&p, text, 256) && !strcmp(p.error, "token too long"));
    Id pos = sprintf(text, BODY "return ");
    memset(text + pos, '(', DEPTH_LIMIT);
    text[pos + DEPTH_LIMIT] = 0;
    reject(text, "expression depth");
    pos = tree(pos, NODE_LIMIT / 2 + 1);
    strcpy(text + pos, ";}}");
    reject(text, "node limit");
    pos = sprintf(text, BODY);
    for (Id i = 0; i < LOCAL_LIMIT; i++)
        pos += sprintf(text + pos, "let v%u:u32=x;", i);
    strcpy(text + pos, "return x;}}");
    reject(text, "local limit");
    pos = sprintf(text, "mod m{");
    for (Id i = 0; i < FUNCTION_LIMIT; i++)
        pos += sprintf(text + pos, "fn f%u" SIG POST "return x;}", i);
    strcpy(text + pos, "}");
    assert(compile(text, pos + 1));
    strcpy(text + pos, "fn tail" SIG POST "return x;}}");
    reject(text, "function limit");
}

static void stress(void) {
    Id n = workload(text), lines = 0;
    for (Id i = 0; i < n; i++) lines += text[i] == '\n';
    assert(lines == 100000 && compile(text, n) && p.fn.count == 5000);
    Id expected[5000][2];
    for (Id f = 0; f < p.fn.count; f++) {
        for (Id k = 0; k < 2; k++) {
            Id x = k ? UINT32_MAX - f : 1 + f % 33;
            Id y = f % 4 == 2 ? k : 17 + f;
            expected[f][k] = evaluate(&p.ast, f, x, y);
            assert(evaluate(&p.mir, f, x, y) == expected[f][k]);
        }
    }
    Id before = p.mir.count;
    for (int pass = 0; pass < 2; pass++) {
        dce(&p);
        assert(p.mir.count + 14997 == before);
        for (Id f = 0; f < p.fn.count; f++) {
            for (Id k = 0; k < 2; k++) {
                Id x = k ? UINT32_MAX - f : 1 + f % 33;
                Id y = f % 4 == 2 ? k : 17 + f;
                assert(evaluate(&p.mir, f, x, y) == expected[f][k]);
            }
        }
    }
}

int main(void) {
    examples();
    limits();
    stress();
    puts("PASS: errors, capacities, 65536 reference cases, 10000 AST/MIR cases before and after DCE");
}
