#include "pipeline.h"
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>

static Id emit(char *s, Id pos, const char *format, ...) {
    va_list ap;
    va_start(ap, format);
    int n = vsnprintf(s + pos, SOURCE_LIMIT - pos, format, ap);
    va_end(ap);
    if (n < 0 || (Id)n >= SOURCE_LIMIT - pos) abort();
    return pos + (Id)n;
}

/* Each product family has a fingerprint, eligibility predicate, quote and
 * dispatch function. A parent dispatch links families into a call DAG.
 * Keep speculative alternatives in source to exercise transitive DCE. */
Id workload(char *s) {
    Id pos = emit(s, 0, "mod pricing {\n");
    for (Id i = 0; i < 1250; i++) {
        pos = emit(s, pos,
            "fn bucket%u(key: u32, seed: u32) -> u32 uses() bounds(stack: 4096, steps: 8192) {\n"
            "    spec { ensure result < 65536; }\n", i);
        if (i == 0) {
            pos = emit(s, pos, "    let base: u32 = key + seed;\n");
        } else {
            pos = emit(s, pos,
                "    let base: u32 = route%u(key, seed);\n"
                "    let spare: u32 = base & 255;\n"
                "    let probe: u32 = spare ^ key;\n", (i - 1) / 2);
        }
        pos = emit(s, pos,
            "    let a: u32 = base ^ %u;\n"
            "    let b: u32 = seed * %u;\n"
            "    let c: u32 = a + b;\n"
            "    let wrap: bool = c < a;\n"
            "    let salt: u32 = select(wrap, seed, key);\n"
            "    let d: u32 = salt %c c;\n"
            "    let e: u32 = (d ^ a) * %u;\n"
            "    let f: u32 = (b | e) + key;\n"
            "    let low: u32 = f & 65535;\n"
            "    let high: u32 = e & 65535;\n"
            "    let smaller: bool = high < low;\n"
            "    let pick: u32 = select(smaller, high, low);\n"
            "    let mixed: u32 = pick ^ d;\n"
            "    return mixed & 65535;\n"
            "}\n", i * 2654435761u, 31 + i * 2, "^-+"[i % 3], 257 + 2 * i);
        pos = emit(s, pos,
            "fn eligible%u(units: u32, rate: u32) -> bool uses() bounds(stack: 256, steps: 64) {\n"
            "    spec { ensure select(result, units < %u, true); }\n"
            "    let max: u32 = %u;\n"
            "    let floor: u32 = %u;\n"
            "    let bounded: bool = units < max;\n"
            "    let enough: bool = floor < units;\n"
            "    let price: u32 = rate & 65535;\n"
            "    let cost: u32 = price * units;\n"
            "    let fee: u32 = cost + %u;\n"
            "    let audit: u32 = fee ^ price;\n"
            "    let ceiling: u32 = %u;\n"
            "    let cheap: bool = cost < ceiling;\n"
            "    let nonzero: bool = 0 < price;\n"
            "    let valid: bool = select(nonzero, cheap, false);\n"
            "    let inrange: bool = select(bounded, enough, false);\n"
            "    let allow: bool = select(inrange, valid, false);\n"
            "    let closed: bool = rate == 0;\n"
            "    let ok: bool = select(closed, false, allow);\n"
            "    return ok;\n"
            "}\n", i, 1000 + i, 1000 + i, i % 17, 1 + i, 500000 + i * 59);
        pos = emit(s, pos,
            "fn quote%u(price: u32, valid: bool) -> u32 uses() bounds(stack: 256, steps: 64) {\n"
            "    spec { ensure result < 65536; }\n"
            "    let base: u32 = price & 65535;\n"
            "    let coupon: u32 = %u;\n"
            "    let enough: bool = coupon < base;\n"
            "    let active: bool = select(valid, enough, false);\n"
            "    let saving: u32 = select(active, coupon, 0);\n"
            "    let net: u32 = base - saving;\n"
            "    let tax: u32 = net * %u;\n"
            "    let taxed: u32 = tax + net;\n"
            "    let shipping: u32 = %u;\n"
            "    let free: bool = %u < net;\n"
            "    let delivery: u32 = select(free, 0, shipping);\n"
            "    let gross: u32 = delivery + net;\n"
            "    let ceiling: u32 = 65535;\n"
            "    let over: bool = ceiling < gross;\n"
            "    let total: u32 = select(over, ceiling, gross);\n"
            "    let due: u32 = select(valid, total, 0);\n"
            "    return due;\n"
            "}\n", i, 25 + i, 1 + i % 9, 125 + i, 9500 - i);
        pos = emit(s, pos,
            "fn route%u(qty: u32, rate: u32) -> u32 uses() bounds(stack: 4096, steps: 8192) {\n"
            "    spec { ensure result < 4096; }\n"
            "    let ok: bool = eligible%u(qty, rate);\n"
            "    let due: u32 = quote%u(rate, ok);\n"
            "    let total: u32 = due * qty;\n"
            "    let bin: u32 = bucket%u(qty, rate);\n"
            "    let width: u32 = %u;\n"
            "    let area: u32 = bin & width;\n"
            "    let postal: u32 = area + %u;\n"
            "    let remote: bool = %u < postal;\n"
            "    let test: u32 = postal ^ total;\n"
            "    let trial: u32 = test & 31;\n"
            "    let local: u32 = bin %c due;\n"
            "    let trunk: u32 = postal | total;\n"
            "    let lane: u32 = select(remote, trunk, local);\n"
            "    let code: u32 = lane & 4095;\n"
            "    let backup: u32 = area & 4095;\n"
            "    let route: u32 = select(ok, code, backup);\n"
            "    return route;\n"
            "}\n", i, i, i, i, 255 + i, i % 41, 80 + i / 3, "^+|"[i % 3]);
    }
    return emit(s, pos, "}\n");
}
