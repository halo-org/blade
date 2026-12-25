#ifndef TV_INTERNAL_H
#define TV_INTERNAL_H
#include "tv.h"
/* Proposer choices are untrusted. With a certificate, replay never calls
 * the proposer; without one, all proposals pass the same checks. */
typedef unsigned (*Propose)(void *, size_t, const uint16_t *, unsigned, uint16_t);
const char *tv_walk(TvMir, TvCode, const TvCert *, TvCert *, Propose, void *, uint64_t);
#endif
