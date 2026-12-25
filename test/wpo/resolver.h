#ifndef RESOLVER_H
#define RESOLVER_H
#include <stdint.h>
#include <stdio.h>

enum { NAME = 32, MODULES = 64, DECL = 32, OPS = 64 };
typedef char Name[NAME];
typedef struct { uint32_t x, k, c; } Affine; // x*input + k*constant + c mod 2^32
typedef struct { Name name; int generic; uint32_t work; Affine post; } Signature;
typedef struct { Name name; uint32_t size, align; } Layout;
typedef struct { Name type, name; uint32_t offset; } Field;

// The only dependency type accepted by the verifier. No body, private
// field, trust record, dependency graph or pointer back to its owner.
typedef struct {
    Name name;
    int ntypes, nfields, nfns;
    Layout types[DECL];
    Field fields[DECL];
    Signature fns[DECL];
} Interface;

typedef enum { MOD_ADD, MOD_MUL, ADDK, MOD_CALL, APPLY, OFFSET } Opcode;
typedef struct { Opcode op; Name module, name, field; uint32_t value; } ModuleOp;
typedef struct { int count; ModuleOp ops[OPS]; } Body;
typedef struct {
    Interface local, api;
    int ndeps, ntrust;
    Name deps[DECL], trust[DECL];
    Body *body[DECL];
    int interface_only, cached, state;
    char *source, *saved, *certificate;
} Module;
typedef struct { int count; Module *modules[MODULES]; } World;

_Noreturn void fail(const char *format, ...);
int find_fn(const Interface *view, const char *name);
void write_api(FILE *out, const Interface *view);
void verify(Module *own, const Interface *imports[]);
Module *lookup(const World *world, const char *name);
void resolve(World *world, int count, char **paths);
void dispose(World *world);
void publish(const World *world, const char *dir);
void trust_bundle(FILE *out, const World *world);
void check_wpo(const World *w, const char *root);
#endif
