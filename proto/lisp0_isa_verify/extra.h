#ifndef LISP0_EXTRA_H
#define LISP0_EXTRA_H

#include "x86.h"

/* Separate machine forms: REP MOVSQ and bare MOVSQ differ in RCX handling. */
enum Form {
    SCASB_NE, CMPSB_E, MOVSB_REP, MOVSQ_REP, MOVSQ_ONE, STOSB_ONE, STOSQ_REP,
    CLC_ONE, STC_ONE, CQO_ONE, BTS_Q, BTR_Q, FORMS
};
enum { DF = 1 << 10 };
typedef struct {
    uint64_t forms[FORMS], strings, flag_reads, undefined_reads;
} Trace;
extern uint64_t access_faults;
enum X86Result audited_step(X86 *x, Trace *trace);
#endif
