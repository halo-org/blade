#ifndef BLADE_REPLAY_H
#define BLADE_REPLAY_H
#include <stddef.h>
#include <stdint.h>

/* SysV integer functions: v0..v3 are RDI, RSI, RDX, RCX. Each total u64
   MIR operation defines the next SSA value. No memory, calls, live flags
   or undefined inputs. A certificate binds each decoded instruction to a
   result ID, including moves (aliases) and the final RET of RAX. */
enum Kind { CONSTANT, PLUS, MINUS, TIMES, BIT_AND, BIT_OR, BIT_XOR,
            LEFT, RIGHT, INVERT, NEGATE };
enum { OP_BYTES=11, MAX_OPS=250 };
int replay(const uint8_t *code, size_t size, const uint8_t *mir, size_t n,
           const uint8_t *proof, size_t length);
#endif
