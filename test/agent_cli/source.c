#include "agent.h"
#include <stdio.h>

static bool eq(const char *s, const char *t) { return strcmp(s,t)==0; }

/* UTF-8 scalar values only, including in multibyte identifiers. */
static bool identifier(const char *s, bool dotted) {
    const uint8_t *p = (const uint8_t *)s;
    if (!*p) return false;
    while (*p) {
        unsigned x = *p++;
        if (x < 128) {
            if ((x>='a' && x<='z') || (x>='A' && x<='Z') || x=='_') continue;
            if (p != (const uint8_t *)s+1 && ((x>='0' && x<='9') || (dotted && x=='.'))) continue;
            return false;
        }
        if (x<0xc2 || x>0xf4) return false;
        unsigned n = x<0xe0 ? 1 : x<0xf0 ? 2 : 3;
        if ((x==0xe0 && *p<0xa0) || (x==0xed && *p>=0xa0) ||
            (x==0xf0 && *p<0x90) || (x==0xf4 && *p>=0x90)) return false;
        while (n--) if ((*p++ & 0xc0) != 0x80) return false;
    }
    return true;
}

static bool literal(const char *s, unsigned *out) {
    if (!*s || (*s=='0' && s[1])) return false;
    unsigned n = 0;
    for (; *s; ++s) {
        if (*s<'0' || *s>'9') return false;
        n = 10*n + (*s-'0');
        if (n>255) return false;
    }
    *out = n;
    return true;
}

static bool append(Names *list, const char *s) {
    unsigned i = list->n;
    if (i==IMPORTS) return false;
    while (i && strcmp(s,list->item[i-1])<0) {
        strcpy(list->item[i],list->item[i-1]);
        --i;
    }
    if (i && eq(s,list->item[i-1])) return false;
    strcpy(list->item[i],s);
    list->n++;
    return true;
}

static bool bind(Unit *u, const char *s) {
    if (!identifier(s,false) || u->vars==VARS) return false;
    for (unsigned i=0; i<u->vars; ++i) if (eq(s,u->var[i])) return false;
    strcpy(u->var[u->vars++],s);
    return true;
}

static bool ref(const Unit *u, const char *s, bool post, unsigned *out) {
    if (literal(s,out)) { *out += VARS; return true; }
    for (unsigned i=0; i<u->vars; ++i) {
        if (eq(s,u->var[i]) && (!post || i<u->args || eq(s,"result"))) {
            *out = i;
            return true;
        }
    }
    return false;
}

static bool declaration(Unit *u, Name *t, unsigned n) {
    if (n==2 && eq(t[0],"import"))
        return identifier(t[1],false) && !eq(u->name,t[1]) && append(&u->imports,t[1]);
    if (n==2 && eq(t[0],"axiom")) {
        const char *dot = strchr(t[1],'.');
        return dot && (!strncmp(t[1],"hw.",3) || !strncmp(t[1],"ffi.",4) ||
                       !strncmp(t[1],"isa.",4) || !strncmp(t[1],"mmio.",5)) &&
               identifier(dot+1,true) && append(&u->axioms,t[1]);
    }
    if (n==2 && eq(t[0],"effect"))
        return (eq(t[1],"alloc") || eq(t[1],"read") || eq(t[1],"write") || eq(t[1],"io"))
               && append(&u->effects,t[1]);
    return false;
}

static bool statement(Unit *u, Name *t, unsigned n, size_t start, size_t end, bool post) {
    if (u->count == OPS) return false;
    Statement *s = &u->code[u->count++];
    s->start = start;
    s->end = end;
    strcpy(s->kind,t[0]);
    if (post != eq(t[0],"ensure")) return false;
    bool ret = eq(t[0],"return"), let = eq(t[0],"let");
    if (ret && n==2) {
        strcpy(s->dst,"result");
        strcpy(s->x,t[1]);
    } else if (let && n==6 && eq(t[2],"=") && !eq(t[1],"result")) {
        if (!(eq(t[4],"+") || eq(t[4],"-") || eq(t[4],"*") || eq(t[4],"/") ||
              eq(t[4],"%") || eq(t[4],"<<") || eq(t[4],">>"))) return false;
        strcpy(s->dst,t[1]); strcpy(s->x,t[3]); strcpy(s->op,t[4]); strcpy(s->y,t[5]);
    } else if (eq(t[0],"index") && n==3) {
        strcpy(s->x,t[1]); strcpy(s->op,"<"); strcpy(s->y,t[2]);
    } else if (n==4 && (post || eq(t[0],"assert") || eq(t[0],"require"))) {
        if (!(eq(t[2],"==") || eq(t[2],"!=") || eq(t[2],"<") || eq(t[2],"<=") ||
              eq(t[2],">") || eq(t[2],">="))) return false;
        if (eq(t[0],"require") && ++u->requires != u->count) return false;
        strcpy(s->x,t[1]); strcpy(s->op,t[2]); strcpy(s->y,t[3]);
    } else return false;
    if (!ref(u,s->x,post,&s->a) || (!ret && !ref(u,s->y,post,&s->b))) return false;
    s->dest = u->vars;
    return !s->dst[0] || bind(u,s->dst);
}

bool parse(Unit *u, const uint8_t *p, size_t len) {
    *u = (Unit){.cases=1};
    if (memchr(p,0,len)) return false;
    bool post = false;
    for (size_t pos=0; pos<len;) {
        Name t[6];
        unsigned n=0;
        size_t at[6], end=0;
        while (pos<len && p[pos]!='\n' && p[pos]!='\r') {
            if (p[pos]==' ' || p[pos]=='\t') { ++pos; continue; }
            if (n==6) return false;
            at[n] = pos;
            while (pos<len && !strchr(" \t\n\r",p[pos])) ++pos;
            size_t size = pos-at[n];
            if (size>=NAMES) return false;
            memcpy(t[n],p+at[n],size);
            t[n++][size]=0;
            end = pos;
        }
        if (pos<len) ++pos;
        if (!n) continue;
        if (!u->name[0]) {
            if (n!=2 || !eq(t[0],"module") || !identifier(t[1],false)) return false;
            strcpy(u->name,t[1]);
        } else if (!u->count && eq(t[0],"arg")) {
            unsigned j=u->args;
            if (n!=4 || j==ARGS || eq(t[1],"result") || !bind(u,t[1]) ||
                !literal(t[2],&u->low[j]) || !literal(t[3],&u->high[j]) ||
                u->low[j]>u->high[j]) return false;
            u->cases *= 1+u->high[j]-u->low[j];
            if (u->cases>65536) return false;
            ++u->args;
        } else if (!u->count && declaration(u,t,n)) {
            continue;
        } else {
            unsigned first=eq(t[0],"let") ? 3 : 1;
            if (first>=n || !statement(u,t,n,at[first],end,post)) return false;
            if (eq(t[0],"return")) post = true;
        }
    }
    return post;
}

static bool holds(unsigned a, const char *op, unsigned b) {
    if (eq(op,"==")) return a==b;
    if (eq(op,"!=")) return a!=b;
    if (eq(op,"<")) return a<b;
    if (eq(op,">")) return a>b;
    if (eq(op,"<=")) return a<=b;
    return a>=b;
}

static unsigned get(unsigned *value, unsigned k) { return k<VARS ? value[k] : k-VARS; }

static bool check(const Statement *s, unsigned *value, Failure *f) {
    unsigned a=get(value,s->a), b=s->y[0] ? get(value,s->b) : 0, z=0;
    const char *op=s->op;
    if (!s->dst[0]) {
        if (holds(a,op,b)) return true;
        f->code = s->kind;
        snprintf(f->vc,TEXT,"%s%s%s",s->x,op,s->y);
        snprintf(f->need,TEXT,"%u%s%u",a,op,b);
    } else if ((*op=='/' || *op=='%') && !b) {
        f->code = *op=='/' ? "div0" : "mod0";
        snprintf(f->vc,TEXT,"%s!=0",s->y);
        strcpy(f->need,"0!=0");
    } else if ((*op=='<' || *op=='>') && b>=8) {
        f->code="shift";
        snprintf(f->vc,TEXT,"%s<8",s->y);
        snprintf(f->need,TEXT,"%u<8",b);
    } else if (*op=='-' && a<b) {
        f->code="underflow";
        snprintf(f->vc,TEXT,"%s>=%s",s->x,s->y);
        snprintf(f->need,TEXT,"%u>=%u",a,b);
    } else {
        switch (*op) {
        case '+': z=a+b; break;
        case '-': z=a-b; break;
        case '*': z=a*b; break;
        case '/': z=a/b; break;
        case '%': z=a%b; break;
        case '<': z=a<<b; break;
        case '>': z=a>>b; break;
        default: z=a; break;
        }
        if (z<=255) { value[s->dest]=z; return true; }
        f->code="overflow";
        snprintf(f->vc,TEXT,"%s%s%s<=255",s->x,op,s->y);
        snprintf(f->need,TEXT,"%u<=255",z);
    }
    return false;
}

bool solve(const Unit *u, Failure *f) {
    *f = (Failure){0};
    bool feasible=false;
    for (unsigned k=0; k<u->cases; ++k) {
        unsigned value[VARS], cursor=k;
        for (unsigned j=u->args; j--;) {
            unsigned base = u->high[j]-u->low[j]+1;
            value[j]=f->arg[j]=u->low[j]+cursor%base;
            cursor/=base;
        }
        unsigned pc=0;
        for (; pc<u->requires; ++pc) {
            const Statement *s = u->code+pc;
            if (!holds(get(value,s->a),s->op,get(value,s->b))) break;
        }
        if (pc<u->requires) continue;
        feasible=true;
        for (; pc<u->count; ++pc) if (!check(u->code+pc,value,f)) {
            f->pc=pc;
            return true;
        }
    }
    return feasible;
}
