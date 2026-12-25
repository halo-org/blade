#include "agent.h"
#include <stdio.h>

/* The same ordered event stream feeds compact JSONL and keyword S-exprs.
 * Quoted values come from validated identifiers, fixed tokens or decimal
 * formatting; none can contain a quote, backslash or control character. */
typedef struct { Buffer b; bool sexpr, sep, failed; } Writer;
static void raw(Writer *w, const char *s) {
    size_t n=strlen(s);
    if (w->failed || n>w->b.cap-w->b.size) { w->failed=true; return; }
    memcpy(w->b.data+w->b.size,s,n);
    w->b.size+=n;
}
static void separate(Writer *w) {
    if (w->sep) raw(w,w->sexpr ? " " : ",");
    w->sep=true;
}
static void open_list(Writer *w, const char *kind) {
    separate(w);
    raw(w,w->sexpr ? "(" : kind);
    w->sep=false;
}
static void close_list(Writer *w, const char *kind) {
    raw(w,w->sexpr ? ")" : kind);
    w->sep=true;
}
static void key(Writer *w, const char *s) {
    separate(w);
    raw(w,w->sexpr ? ":" : "\"");
    raw(w,s);
    raw(w,w->sexpr ? " " : "\":");
    w->sep=false;
}
static void str(Writer *w, const char *s) {
    separate(w);
    raw(w,"\""); raw(w,s); raw(w,"\"");
}
static void num(Writer *w, size_t x) {
    char n[32];
    snprintf(n,sizeof(n),"%zu",x);
    separate(w); raw(w,n);
}
static void digest(Writer *w, Digest id) {
    const char *hex="0123456789abcdef";
    char s[65]={0};
    for (unsigned j=0; j<32; ++j) {
        s[2*j]=hex[id.bytes[j]>>4];
        s[2*j+1]=hex[id.bytes[j]&15];
    }
    str(w,s);
}
static void names(Writer *w, const Names *list) {
    open_list(w,"[");
    for (unsigned i=0; i<list->n; ++i) str(w,list->item[i]);
    close_list(w,"]");
}
static void expression(Writer *w, const Statement *s) {
    char text[TEXT];
    snprintf(text,TEXT,"%s%s%s%s%s",s->dst,*s->dst ? "=" : "",s->x,s->op,s->y);
    str(w,text);
}

static void failure(Writer *w, const Unit *m, const Failure *f, bool goal) {
    const Statement *s=m->code+f->pc;
    key(w,"at"); open_list(w,"["); num(w,s->start); num(w,s->end); close_list(w,"]");
    key(w,"code"); str(w,f->code);
    if (goal) {
        key(w,"given"); open_list(w,"[");
        for (unsigned j=0; j<m->args; ++j) {
            char text[TEXT];
            snprintf(text,TEXT,"%u<=%s<=%u",m->low[j],m->var[j],m->high[j]);
            str(w,text);
        }
        for (unsigned j=0; j<f->pc; ++j) expression(w,m->code+j);
        close_list(w,"]");
    }
    key(w,"in"); open_list(w,"{");
    /* Enumerate in declaration order, serialize object keys in UTF-8 order. */
    for (unsigned rank=0; rank<m->args; ++rank) {
        for (unsigned j=0; j<m->args; ++j) {
            unsigned less=0;
            for (unsigned k=0; k<m->args; ++k) less+=strcmp(m->var[k],m->var[j])<0;
            if (less==rank) { key(w,m->var[j]); num(w,f->arg[j]); }
        }
    }
    close_list(w,"}");
}

static void signature(Writer *w, const Unit *m) {
    open_list(w,"{");
    key(w,"args"); open_list(w,"[");
    for (unsigned j=0; j<m->args; ++j) {
        open_list(w,"[");
        str(w,m->var[j]); num(w,m->low[j]); num(w,m->high[j]);
        close_list(w,"]");
    }
    close_list(w,"]");
    key(w,"post"); open_list(w,"[");
    for (unsigned j=0; j<m->count; ++j)
        if (!strcmp(m->code[j].kind,"ensure")) expression(w,m->code+j);
    close_list(w,"]");
    key(w,"pre"); open_list(w,"[");
    for (unsigned j=0; j<m->requires; ++j) expression(w,m->code+j);
    close_list(w,"]");
    key(w,"ret"); str(w,"u8");
    close_list(w,"}");
}

bool emit(Buffer *out, bool sexpr, Query q, const Plan *p, const Failure *f, const Report *r) {
    if (out->size>out->cap || (unsigned)q>CACHE || (q==CACHE && !r)) return false;
    Writer state={.b=*out,.sexpr=sexpr}, *w=&state;
    const Unit *m=p->unit;
    bool diag=q==GOAL || q==DIAG;
    if (diag && (!f || (f->code && f->pc>=m->count))) return false;
    open_list(w,"{");
    if (diag && f->code) failure(w,m,f,q==GOAL);
    if (q==BOUNDS) {
        key(w,"bounds"); open_list(w,"{");
        key(w,"cases"); num(w,m->cases);
        key(w,"steps"); num(w,m->count-m->requires);
        key(w,"u8"); num(w,m->vars);
        close_list(w,"}");
    } else if (q==CACHE) {
        key(w,"cache"); open_list(w,"{");
        for (unsigned k=0; k<p->n; ++k) {
            unsigned i=p->sorted[k];
            key(w,m[i].name); str(w,r->hit[i] ? "hit" : "miss");
        }
        close_list(w,"}");
    } else if (q==MANIFEST) {
        key(w,"deps"); open_list(w,"{");
        for (unsigned k=0; k<m->imports.n; ++k) {
            key(w,m->imports.item[k]); digest(w,p->expected[p->dep[0][k]]);
        }
        close_list(w,"}");
    } else if (q==EFFECTS) {
        key(w,"effects"); names(w,&p->effects);
    }
    key(w,"m"); str(w,m->name);
    if (diag && f->code) {
        key(w,"need"); open_list(w,"["); str(w,f->need); close_list(w,"]");
    } else if (q==TYPE) {
        key(w,"type"); signature(w,m);
    } else if (q==MANIFEST) {
        key(w,"target"); str(w,p->target);
        key(w,"trust"); open_list(w,"{");
        key(w,"@target"); open_list(w,"[");
        for (const char *const *a=target_axioms(p->target); *a; ++a) str(w,*a);
        close_list(w,"]");
        for (unsigned k=0; k<p->n; ++k) {
            const Unit *u=m+p->sorted[k];
            key(w,u->name); names(w,&u->axioms);
        }
        close_list(w,"}");
    }
    key(w,"v"); num(w,1);
    if (diag) {
        key(w,"vc");
        if (f->code) str(w,f->vc);
        else { separate(w); raw(w,sexpr ? "nil" : "null"); }
    }
    close_list(w,"}");
    raw(w,"\n");
    if (w->failed) return false;
    *out=w->b;
    return true;
}
