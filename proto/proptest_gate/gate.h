#ifndef BLADE_PROPTEST_H
#define BLADE_PROPTEST_H
#include <stdint.h>
#include <stddef.h>
#include <stdbool.h>

enum { LIMIT = 32 };
typedef struct { uint8_t n, data[LIMIT]; } Sample;
typedef struct {
    uint32_t edges; // reached branches
    uint32_t cause; // branches needed by this failure
    unsigned fault; // zero on success
} Observation;
typedef Observation (*Predicate)(const Sample *, bool mutant);
enum Domain { RAW, PRICE_LINES };
typedef struct {
    Predicate holds;
    unsigned min, max;
    enum Domain domain;
} Property;
typedef struct {
    Sample original, seed;
    Observation first;
    unsigned trials, retained, attempts;
    uint32_t coverage;
} Capture;

enum RunStatus { BAD_INPUT, PASS, FOUND };
enum RunStatus campaign(Property prop, uint64_t seed, unsigned trials, bool mutant, Capture *out);
bool minimize(Property prop, Capture *found);
bool regression(Property prop, const Capture *found);

enum Effect { PURE, HARDWARE, BOOT };
enum Role { EXAMPLE, GENERATED, COUNTEREXAMPLE, GOLDEN, BOUNDARY };
enum Verdict { ACCEPT, REDUNDANT, UNTAGGED, BAD_SOURCE, BAD_GENERATOR, DUPLICATE };
typedef struct {
    uint32_t subject, predicate, revision;
} Binding;
typedef struct {
    Binding binding;
    enum Effect effect;
    Property property;
} Subject;
typedef struct {
    Binding binding;
    enum Role role;
    unsigned source, trials;
    const uint8_t *literal;
    size_t length;
} Decl;
// Compiler inputs are separate from untrusted test declarations. Proof bindings
// identify the exact function revision and condition, not just a test label.
typedef struct {
    const Subject *subjects; size_t count;
    const Binding *proved; size_t proofs;
    const Decl *evidence; size_t receipts;
} Inventory;

enum Verdict gate(Inventory db, Decl test, const Decl *prior, size_t count);
#endif
