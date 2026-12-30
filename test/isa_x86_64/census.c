/* Inspect fixed-address Blade and Lisp0 artifacts without executing them.
   Pair these code spans with the indexed branch matrix for an independent
   check of boundaries, mnemonics and operands with GNU objdump. */
#include "model/x86.h"
#include "branch_matrix.h"

#include <assert.h>
#include <elf.h>
#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

#ifdef NDEBUG
#error "The instruction census requires assertions"
#endif

enum { BASE = 0x400000, HEAD = sizeof(Elf64_Ehdr) + sizeof(Elf64_Phdr),
       LIMIT = 4 * 1024 * 1024, ROW = 16 };
static uint8_t file[LIMIT], starts[LIMIT], targets[LIMIT];
static unsigned hits[OP_COUNT], prefixes[256], modes[4], scales[4], width[16];
static unsigned span127, span128;
static unsigned instructions, slices, cuts, branches, indirect, calls, returns;

static uint64_t le(size_t at, unsigned bytes)
{
    uint64_t value = 0;
    assert(bytes <= 8 && at <= LIMIT - bytes);
    memcpy(&value, file + at, bytes);
    return value;
}

/* Only skip positive JMP spans with a matching address witness. Strings
   and constant arrays materialize the address immediately after the data.
   Vector tables are addressed relative to the next instruction instead. */
static int literal(unsigned start, unsigned end, unsigned limit)
{
    if (end <= start || end >= limit) return 0;
    if (limit - end >= 5 && (file[end] == 0xb8 || file[end] == 0x68) &&
        le(end + 1, 4) == BASE + start) return 1;
    static const uint8_t shuffle[] = {0xf3,0x44,0x0f,0x6f,0x15,2,0,0,0,0xeb,16};
    if (end - start == 16 && start >= HEAD + sizeof shuffle &&
        !memcmp(file + start - sizeof shuffle, shuffle, sizeof shuffle))
        return 1;
    if (end - start == 80 && limit - end >= 45) {
        /* One 16-byte nibble mask and four lookup vectors. Each broadcast
           addresses its own row, in order. */
        for (unsigned k = 0; k < 5; ++k) {
            unsigned pos = end + 9 * k;
            if (le(pos, 4) != 0x5a7de2c4 || file[pos+4] != 5 + 8*k ||
                (uint32_t)(pos + 9 + le(pos+5, 4)) != start + 16*k) return 0;
        }
        return 1;
    }
    return 0;
}

/* Lisp0's fatal routine consumes the call's return address as its message.
   The string reader has a separate escape map, not a fatal message. */
static unsigned message(unsigned start, unsigned end)
{
    unsigned p = start;
    while (p < end && file[p] >= 32 && file[p] <= 126) ++p;
    if (p == start || p + 2 > end || file[p] != 10 || file[p+1]) return start;
    return p + 2;
}

static void count(const uint8_t *p, Instruction ins)
{
    ++instructions;
    ++hits[ins.op];
    ++width[ins.length];
    if (ins.modrm) {
        unsigned modrm = ins.modrm - 1;
        ++modes[modrm >> 6];
        assert(!!ins.sib == ((modrm >> 6) != 3 && (modrm & 7) == 4));
        if (ins.sib) ++scales[(ins.sib - 1) >> 6];
    } else assert(!ins.sib);
    unsigned i = 0;
    while (i < ins.length && (p[i] == 0x66 || p[i] == 0xf2 || p[i] == 0xf3 ||
                             (p[i] & 0xf0) == 0x40)) ++prefixes[p[i++]];
    assert(i < ins.length);
    if (p[i] == 0xc4 || p[i] == 0xc5 || p[i] == 0x62) ++prefixes[p[i]];
    /* The window fast path switches from disp8 to disp32 at 128. Count
       only decoded RAX <- RAX + offset forms, not embedded literals. */
    if (ins.op == LEA && p[0] == 0x48) {
        if (ins.modrm == 0x40 + 1 && ins.displacement == 127) ++span127;
        if (ins.modrm == 0x80 + 1 && ins.displacement == 128) ++span128;
    }
    if (ins.op == CALL) ++calls;
    if (ins.op == RET) ++returns;
    if (ins.relative) ++branches;
    else if (ins.op == CALL || ins.op == JMP) ++indirect;
}

static void collect(const char *path, int lisp, FILE *out)
{
    FILE *in = fopen(path, "rb");
    assert(in);
    unsigned n = fread(file, 1, LIMIT, in);
    assert(feof(in) && !ferror(in) && !fclose(in) && n > HEAD + ROW);
    Elf64_Ehdr header;
    Elf64_Phdr segment;
    memcpy(&header, file, sizeof header);
    memcpy(&segment, file + sizeof header, sizeof segment);
    assert(!memcmp(header.e_ident, ELFMAG, SELFMAG) && header.e_machine == EM_X86_64 &&
           header.e_entry == BASE + HEAD && header.e_phnum == 1 &&
           header.e_phoff == sizeof header && header.e_phentsize == sizeof segment &&
           segment.p_type == PT_LOAD && segment.p_vaddr == BASE && !segment.p_offset &&
           segment.p_filesz == n && segment.p_flags == (PF_R | PF_X));
    unsigned end = n;
    if (lisp) {
        const char tail[] = "lisp0: ()#f#t#<procedure>#<cycle>";
        for (end = HEAD; end + sizeof tail <= n; ++end)
            if (!memcmp(file + end, tail, sizeof tail - 1)) break;
        assert(end + sizeof tail <= n);
    } else {
        assert(!memcmp(file + n - 8, "BLADETV1", 8));
        uint64_t functions = le(n - ROW, 8);
        assert(functions && functions <= (n - HEAD - ROW) / ROW);
        end -= (functions + 1) * ROW;
    }
    memset(starts, 0, end);
    memset(targets, 0, end);
    const uint8_t escapes[] = {'n','t','r','0',92,34,10,9,13,0,92,34};
    unsigned map = 0, reader = 0;
    unsigned before = instructions, fatal = 0, messages = 0, code = 0;
    for (unsigned pc = HEAD; pc < end;) {
        Instruction ins;
        if (x86_decode(file + pc, end - pc, &ins) != STEP) {
            fprintf(stderr, "%s: unmodeled instruction at %#x (%02x)\n", path, pc, file[pc]);
            exit(1);
        }
        assert(ins.length && ins.length <= 15 && ins.length <= end - pc);
        for (unsigned k = 0; k < ins.length; ++k) {
            Instruction partial;
            assert(x86_decode(file + pc, k, &partial) == PAGE_FAULT);
            ++cuts;
        }
        starts[pc] = 1;
        count(file + pc, ins);
        assert(fwrite(file + pc, 1, ins.length, out) == ins.length);
        code += ins.length;
        pc += ins.length;
        /* Lisp0 keeps the six escape keys and values after a RET. Also
           require the reader's RIP-relative LEA to name that exact span. */
        if (lisp && ins.op == RET && end - pc >= sizeof escapes &&
            !memcmp(file + pc, escapes, sizeof escapes)) {
            assert(!map);
            map = pc;
            pc += sizeof escapes;
        }
        if (lisp && ins.op == LEA && ins.modrm == 0x3d + 1 &&
            map && pc + ins.displacement == map) ++reader;
        if (!ins.relative) continue;
        uint64_t target = pc + ins.displacement;
        assert(target >= HEAD && target < end);
        targets[target] = 1;
        if (!lisp && ins.op == JMP && literal(pc, target, end)) pc = target;
        if (lisp && ins.op == CALL) {
            unsigned next = message(pc, end);
            if (next != pc) {
                assert(!fatal || fatal == target);
                fatal = target;
                ++messages;
                pc = next;
            }
        }
    }
    for (unsigned pc = HEAD; pc < end; ++pc) assert(!targets[pc] || starts[pc]);
    if (lisp) {
        assert(reader && messages && n - end >= 2 * 73);
        for (unsigned p = n - 2 * 73; p < n; p += 2) {
            unsigned handler = p - le(p, 2);
            assert(handler < end && starts[handler]);
        }
    } else {
        for (unsigned pos = end; pos < n - ROW; pos += ROW) {
            unsigned entry = le(pos, 4);
            assert(entry < end && starts[entry]);
        }
    }
    ++slices;
    printf("%s instructions=%u code=%u inline_data=%u\n", path,
           instructions - before, code, end - HEAD - code);
}

static const char *const conditions[] = {
    "o","no","b","ae","e","ne","be","a","s","ns","p","np","l","ge","le","g"
};
static const char *const regs[] = {
    "rax","rcx","rdx","rbx","rsp","rbp","rsi","rdi",
    "r8","r9","r10","r11","r12","r13","r14","r15"
};

static int mnemonic(Instruction d, const char *name)
{
#define NAME(op) [op] = #op
    static const char *const words[OP_COUNT] = {
        NAME(MOV), NAME(MOVZX), NAME(MOVSX), NAME(LEA), NAME(ADD), NAME(OR), NAME(ADC),
        NAME(SBB), NAME(AND), NAME(SUB), NAME(XOR), NAME(CMP), NAME(TEST), NAME(NOT), NAME(NEG),
        NAME(MUL), NAME(IMUL), NAME(DIV), NAME(IDIV), NAME(ROL), NAME(ROR), NAME(SHL),
        NAME(SHR), NAME(SAR), NAME(SETCC), NAME(CMOVCC), NAME(JMP), NAME(JCC), NAME(CALL),
        NAME(RET), NAME(PUSH), NAME(POP), NAME(SYSCALL), NAME(NOP), NAME(INC), NAME(DEC),
        NAME(BT), NAME(CMPS), NAME(LEAVE), NAME(MOVSB), NAME(STOSB), NAME(XCHG), NAME(CDQ),
        NAME(BSF), NAME(POPCNT), NAME(BSWAP), NAME(SHLX), NAME(SHRX), NAME(SARX), NAME(MOVSQ),
        NAME(STOSQ), NAME(LODSB), NAME(SCASB), NAME(BTS), NAME(STC), NAME(CPUID), NAME(XGETBV),
        NAME(MOVDQU), NAME(MOVDQA), NAME(PSHUFB), NAME(PALIGNR), NAME(PBLENDW), NAME(ADDSS),
        NAME(DIVSS), NAME(CVTSI2SS), NAME(SHA256MSG1), NAME(SHA256MSG2), NAME(SHA256RNDS2),
        NAME(PADDD), NAME(PADDQ), NAME(PXOR), NAME(PAND), NAME(POR), NAME(PCMPEQB),
        NAME(PMOVMSKB), NAME(VMOVDQU), NAME(VPADDD), NAME(VPADDQ), NAME(VPXOR), NAME(VPAND),
        NAME(VPOR), NAME(VPCMPEQB), NAME(VPMOVMSKB), NAME(ADDPS), NAME(MULPS), NAME(VADDPS),
        NAME(VMULPS), NAME(MOVD), NAME(VMOVD), NAME(PMADDWD), NAME(VPMADDWD), NAME(PSHUFD),
        NAME(VPSHUFD), NAME(VPMULLD), NAME(VEXTRACTI128), NAME(VZEROUPPER), NAME(MOVUPS),
        NAME(VMOVUPS), NAME(PCMPEQD), NAME(PCMPGTD), NAME(MOVMSKPS), NAME(PSRLD), NAME(PSUBD),
        NAME(VPSUBD), NAME(VPSRLW), NAME(VPSHUFB), NAME(VBROADCASTI128), NAME(KMOVW),
        NAME(KNOTW), NAME(KXORW), NAME(VMOVDQU64), NAME(VPBROADCASTQ), NAME(VPCMPUQ),
        NAME(VPCOMPRESSQ),
    };
#undef NAME
    switch (d.op) {
    case JCC: case SETCC: case CMOVCC: {
        const char *stem = d.op == JCC ? "j" : d.op == SETCC ? "set" : "cmov";
        return !strncmp(name, stem, strlen(stem)) && !strcmp(name + strlen(stem), conditions[d.cc]);
    }
    case MOV: return !strcmp(name, "mov") || !strcmp(name, "movabs");
    case MOVSX: return !strcmp(name, "movsx") || !strcmp(name, "movsxd");
    case CDQ: return !strcmp(name, d.bits == 64 ? "cqo" : d.bits == 32 ? "cdq" : "cwd");
    case VPCMPUQ: return !strcmp(name, "vpcmpltuq");
    case MOVSB: case MOVSQ: return !strcmp(name, "movs");
    case STOSB: case STOSQ: return !strcmp(name, "stos");
    case LODSB: return !strcmp(name, "lods");
    case SCASB: return !strcmp(name, "scas");
    default: return words[d.op] && !strcasecmp(name, words[d.op]);
    }
}

/* Compare the explicit address, not just the mnemonic. The displacement
   comes from the model with all registers zero. Use the actual ModRM and
   SIB fields to check the register names and scale in the listing. */
static int address(Instruction d, const char *line)
{
    const char *p = strchr(line, '[');
    if (!p) return 0;
    ++p;
    unsigned mod = (d.modrm - 1) >> 6;
    unsigned base = ((d.sib ? d.sib : d.modrm) - 1) & 7;
    int omitted = !mod && base == 5;
    if (!omitted || !d.sib) {
        const char *reg = omitted ? "rip" : regs[base + 8 * (d.rex & 1)];
        if (strncmp(p, reg, strlen(reg))) return 0;
        p += strlen(reg);
    }
    if (d.sib) {
        unsigned sib = d.sib - 1, index = ((sib >> 3) & 7) + 4 * (d.rex & 2);
        if (index != RSP) {
            if (!omitted && *p++ != '+') return 0;
            const char *r = regs[index];
            if (strncmp(p, r, strlen(r))) return 0;
            p += strlen(r);
            if (*p++ != '*' || *p++ != '0' + (1 << (sib >> 6))) return 0;
        }
    }
    if (*p == ']') return !d.displacement;
    char *end;
    uint64_t disp = strtoull(p, &end, 0);
    return end != p && *end == ']' && disp == d.displacement;
}

static void indexed_instruction(IndexedCase *b, unsigned start, unsigned end,
                                enum X86Op op)
{
    const uint8_t *p = b->code + start;
    Instruction d;
    assert(x86_decode(p, b->size - start, &d) == STEP);
    assert(d.op == op && d.length == end - start);
    if (op == JCC) {
        assert(d.cc == b->cc && d.relative && d.displacement == b->size - b->move);
    } else if (op == SETCC && end < b->size && b->set_low) {
        assert(d.cc == b->cc && d.bits == 8 && d.sib);
        assert(d.displacement == (uint64_t)b->disp);
    } else if (op == SETCC && end < b->size) {
        assert(d.cc == b->cc && d.bits == 8 && !d.rex);
        assert(d.modrm - 1 == (b->high ? 0xc4 : 0xc0));
    } else if (op == MOVZX || op == MOVSX) {
        assert(d.bits == 32 && d.modrm - 1 == 0xc0 && !d.rex);
    } else if (op == SETCC) {
        assert(d.cc == b->cc && d.bits == 8 && d.sib);
        assert(d.displacement == (uint64_t)(b->disp + FLAG_SLOT));
    } else if (op == CMOVCC && start == b->move) {
        int offset = 512 + 19 * (int)b->scale + b->disp;
        assert(d.cc == b->cc && d.bits == b->width && ((d.modrm - 1) & 0xc7) == 5);
        assert(d.displacement == (uint64_t)(offset - 2 * PAGE) + b->size - end);
    } else if ((op == ADC || op == SBB) && b->byte_carry) {
        assert(d.bits == 8 && !d.rex && d.modrm - 1 == (b->high ? 0xc4 : 0xe0));
    } else if (op == CMP && start) {
        assert(d.bits == 64 && d.modrm - 1 >= 192);
    } else if (op != MOV) {
        if (op == CMOVCC) assert(d.cc == b->cc);
        assert(d.bits == b->width && d.sib && d.displacement == (uint64_t)b->disp);
    }
    for (unsigned k = 0; k < d.length; ++k) {
        Instruction partial;
        assert(x86_decode(p, k, &partial) == PAGE_FAULT);
        ++cuts;
    }
    count(p, d);
}

static void indexed_stream(FILE *out)
{
    IndexedCase b;
    for (unsigned i = 0; i < BRANCH_CASES; ++i) {
        encode_branch(&b, i);
        indexed_instruction(&b, 0, b.next, CMP);
        indexed_instruction(&b, b.next, b.move, JCC);
        indexed_instruction(&b, b.move, b.size, MOV);
        assert(fwrite(b.code, 1, b.size, out) == b.size);
    }
    for (unsigned i = 0; i < CARRY_CASES; ++i) {
        encode_carry(&b, i);
        indexed_instruction(&b, 0, b.next, i & 1 ? SBB : ADC);
        indexed_instruction(&b, b.next, b.size, SETCC);
        assert(fwrite(b.code, 1, b.size, out) == b.size);
    }
    for (unsigned i = 0; i < UNARY_CASES; ++i) {
        encode_unary(&b, i);
        indexed_instruction(&b, 0, b.next, i & 2 ? NEG : NOT);
        indexed_instruction(&b, b.next, b.move, i & 1 ? SBB : ADC);
        indexed_instruction(&b, b.move, b.size, SETCC);
        assert(fwrite(b.code, 1, b.size, out) == b.size);
    }
    for (unsigned i = 0; i < ALIAS_CASES; ++i) {
        encode_alias(&b, i);
        indexed_instruction(&b, 0, b.next, CMP);
        indexed_instruction(&b, b.next, b.move, SETCC);
        indexed_instruction(&b, b.move, b.size, i & 1 ? MOVSX : MOVZX);
        assert(fwrite(b.code, 1, b.size, out) == b.size);
    }
    for (unsigned i = 0; i < BYTE_CARRY_CASES; ++i) {
        encode_byte_carry(&b, i);
        indexed_instruction(&b, 0, b.next, CMP);
        indexed_instruction(&b, b.next, b.move, i & 1 ? SBB : ADC);
        indexed_instruction(&b, b.move, b.size, SETCC);
        assert(fwrite(b.code, 1, b.size, out) == b.size);
    }
    for (unsigned i = 0; i < LIMB_CASES; ++i) {
        encode_limbs(&b, i);
        IndexedCase upper = b;
        upper.disp += (int)b.width / 8;
        indexed_instruction(&b, 0, b.next, i & 1 ? SBB : ADC);
        indexed_instruction(&upper, b.next, b.move, i & 2 ? SBB : ADC);
        indexed_instruction(&b, b.move, b.size, SETCC);
        assert(fwrite(b.code, 1, b.size, out) == b.size);
    }
    for (unsigned i = 0; i < TOP_BYTE_CASES; ++i) {
        encode_top_byte(&b, i);
        IndexedCase high = b;
        high.disp += (int)b.width / 8 - 1;
        high.width = 8;
        indexed_instruction(&b, 0, b.next, i & 1 ? SUB : ADD);
        indexed_instruction(&high, b.next, b.move, i & 2 ? DEC : INC);
        indexed_instruction(&b, b.move, b.size, SETCC);
        assert(fwrite(b.code, 1, b.size, out) == b.size);
    }
    for (unsigned i = 0; i < ROTATE_CASES; ++i) {
        encode_rotate(&b, i);
        indexed_instruction(&b, 0, b.next, i & 1 ? SBB : ADC);
        indexed_instruction(&b, b.next, b.move, i & 2 ? ROR : ROL);
        indexed_instruction(&b, b.move, b.size, SETCC);
        assert(fwrite(b.code, 1, b.size, out) == b.size);
    }
    for (unsigned i = 0; i < SHIFT_CARRY_CASES; ++i) {
        encode_shift_carry(&b, i);
        indexed_instruction(&b, 0, b.next, i & 2 ? SHR : SHL);
        indexed_instruction(&b, b.next, b.move, i & 1 ? SBB : ADC);
        indexed_instruction(&b, b.move, b.size, SETCC);
        assert(fwrite(b.code, 1, b.size, out) == b.size);
    }
    for (unsigned i = 0; i < FEEDBACK_CASES; ++i) {
        encode_feedback(&b, i);
        indexed_instruction(&b, 0, b.next, i & 1 ? SUB : ADD);
        indexed_instruction(&b, b.next, b.move, SETCC);
        indexed_instruction(&b, b.move, b.size, i & 2 ? SBB : ADC);
        assert(fwrite(b.code, 1, b.size, out) == b.size);
    }
    for (unsigned i = 0; i < PARTIAL_CASES; ++i) {
        encode_partial(&b, i);
        indexed_instruction(&b, 0, b.next, CMP);
        indexed_instruction(&b, b.next, b.move, i & 1 ? DEC : INC);
        indexed_instruction(&b, b.move, b.size, SETCC);
        assert(fwrite(b.code, 1, b.size, out) == b.size);
    }
    for (unsigned i = 0; i < SELECT_CASES; ++i) {
        encode_select(&b, i);
        indexed_instruction(&b, 0, b.next, i & 1 ? SUB : ADD);
        indexed_instruction(&b, b.next, b.move, CMOVCC);
        indexed_instruction(&b, b.move, b.size, SETCC);
        assert(fwrite(b.code, 1, b.size, out) == b.size);
    }
    for (unsigned i = 0; i < SHIFT_BIT_CASES; ++i) {
        encode_shift_bit(&b, i);
        indexed_instruction(&b, 0, b.next,
                            b.shift == X_SHL ? SHL : b.shift == X_SHR ? SHR : SAR);
        indexed_instruction(&b, b.next, b.move, BTS);
        indexed_instruction(&b, b.move, b.compare, CMOVCC);
        indexed_instruction(&b, b.compare, b.size, CMP);
        assert(fwrite(b.code, 1, b.size, out) == b.size);
    }
}

/* Check sign extension as printed by objdump, not just immediate width.
   Only the 83 form and 64-bit operand size need implicit high bytes. */
static int immediate(const uint8_t *p, Instruction d, const char *line)
{
    unsigned k = *p == 0x66;
    if ((p[k] & 0xf0) == 0x40) ++k;
    if (p[k] != 0x80 && p[k] != 0x81 && p[k] != 0x83) return 0;
    unsigned bytes = p[k] == 0x81 ? (d.bits == 16 ? 2 : 4) : 1;
    uint64_t raw = 0, top = UINT64_C(1) << (8 * bytes - 1);
    memcpy(&raw, p + d.length - bytes, bytes);
    uint64_t mask = UINT64_MAX >> (64 - d.bits);
    uint64_t value = ((raw ^ top) - top) & mask;
    const char *arg = strstr(line, "],");
    char *end;
    assert(arg && strtoull(arg + 2, &end, 0) == value && end != arg + 2 && *end == '\n');
    return 1;
}

/* The flat stream has no embedded data. A wrong model length will no
   longer land on objdump's next address, even for the last instruction. */
static void compare(const char *path, const char *listing)
{
    FILE *in = fopen(path, "rb"), *text = fopen(listing, "r");
    assert(in && text);
    enum { templates = BRANCH_CASES + CARRY_CASES + PARTIAL_CASES + SELECT_CASES +
                       SHIFT_BIT_CASES + UNARY_CASES + ALIAS_CASES + BYTE_CARRY_CASES +
                       LIMB_CASES + TOP_BYTE_CASES + ROTATE_CASES + SHIFT_CARRY_CASES +
                       FEEDBACK_CASES };
    static uint8_t flat[LIMIT + templates * sizeof(((IndexedCase *)0)->code)];
    unsigned n = fread(flat, 1, sizeof flat, in), pc = 0, checked = 0;
    assert(n && feof(in) && !ferror(in) && !fclose(in));
    unsigned addresses = 0, immediates = 0;
    char line[512], word[32], arg[32];
    while (fgets(line, sizeof line, text)) {
        unsigned offset;
        int fields = sscanf(line, " %x: %31s %31s", &offset, word, arg);
        if (fields < 2) continue;
        int prefix = !strcmp(word, "rex") || !strcmp(word, "rep") ||
                     !strcmp(word, "repz") || !strcmp(word, "repnz");
        const char *op = prefix ? arg : word;
        Instruction d;
        assert(!prefix || fields == 3);
        if (offset != pc || x86_decode(flat + pc, n - pc, &d) != STEP || !mnemonic(d, op)) {
            fprintf(stderr, "objdump mismatch at flat offset %#x: %s", pc, line);
            exit(1);
        }
        if (d.modrm && (d.modrm - 1) < 192) {
            if (!address(d, line)) {
                fprintf(stderr, "address mismatch at flat offset %#x: %s", pc, line);
                exit(1);
            }
            if (d.sib && (d.op == CMP || d.op == ADC || d.op == SBB ||
                          d.op == ADD || d.op == SUB))
                immediates += immediate(flat + pc, d, line);
            ++addresses;
        }
        pc += d.length;
        if (d.relative) {
            char *end;
            assert(fields == 3 && !prefix && !strncmp(arg, "0x", 2));
            uint64_t target = strtoull(arg, &end, 16);
            assert(!*end && target == pc + d.displacement);
        }
        ++checked;
    }
    assert(!ferror(text) && !fclose(text) && pc == n);
    printf("objdump_immediates=%u\n", immediates);
    printf("objdump_agreements=%u bytes=%u addresses=%u\n", checked, pc, addresses);
}

/* Give GNU as the original operands rather than a disassembly. Compare
   all bytes, including REX, displacement and immediate size choices. */
enum Assembly { UNARY, ALIAS, BYTE_CARRY, LIMBS, TOP_BYTE, ROTATE, SHIFT_CARRY, FEEDBACK };
static void indexed_assembly(const char *path, enum Assembly form)
{
    FILE *out = fopen(path, "wb");
    assert(out);
    static const struct {
        unsigned cases;
        void (*encode)(IndexedCase *, unsigned);
    } forms[] = {
        [UNARY] = {UNARY_CASES, encode_unary},
        [ALIAS] = {ALIAS_CASES, encode_alias},
        [BYTE_CARRY] = {BYTE_CARRY_CASES, encode_byte_carry},
        [LIMBS] = {LIMB_CASES, encode_limbs},
        [TOP_BYTE] = {TOP_BYTE_CASES, encode_top_byte},
        [ROTATE] = {ROTATE_CASES, encode_rotate},
        [SHIFT_CARRY] = {SHIFT_CARRY_CASES, encode_shift_carry},
        [FEEDBACK] = {FEEDBACK_CASES, encode_feedback},
    };
    for (unsigned i = 0; i < forms[form].cases; ++i) {
        IndexedCase b;
        forms[form].encode(&b, i);
        char size = b.width == 8 ? 'b' : b.width == 16 ? 'w' : b.width == 32 ? 'l' : 'q';
        const char *base = regs[b.reg], *index = regs[b.index];
        if (form == BYTE_CARRY || form == ALIAS) {
            printf("cmp%c $%" PRId64 ",%d(%%%s,%%%s,%u)\n", size,
                   b.imm, b.disp, base, index, b.scale);
        }
        if (form == FEEDBACK) {
            printf("%s%c $%" PRId64 ",%d(%%%s,%%%s,%u)\n", i & 1 ? "sub" : "add", size,
                   b.imm, b.disp, base, index, b.scale);
            printf("set%s %d(%%%s,%%%s,%u)\n", conditions[b.cc], b.disp, base, index, b.scale);
            printf("%s%c $%" PRId64 ",%d(%%%s,%%%s,%u)\n", i & 2 ? "sbb" : "adc", size,
                   -1 - b.imm, b.disp, base, index, b.scale);
        } else if (form == ALIAS) {
            printf("set%s %%%s\n", conditions[b.cc], i & 2 ? "ah" : "al");
            printf("mov%cwl %%ax,%%eax\n", i & 1 ? 's' : 'z');
        } else {
            if (form == TOP_BYTE) {
                printf("%s%c $%" PRId64 ",%d(%%%s,%%%s,%u)\n", i & 1 ? "sub" : "add", size,
                       b.imm, b.disp, base, index, b.scale);
                printf("%sb %d(%%%s,%%%s,%u)\n", i & 2 ? "dec" : "inc",
                       b.disp + (int)b.width / 8 - 1, base, index, b.scale);
            } else if (form == LIMBS || form == ROTATE) {
                printf("%s%c $%" PRId64 ",%d(%%%s,%%%s,%u)\n", i & 1 ? "sbb" : "adc", size,
                       b.imm, b.disp, base, index, b.scale);
                if (form == ROTATE)
                    printf("%s%c $1,%d(%%%s,%%%s,%u)\n", i & 2 ? "ror" : "rol", size,
                           b.disp, base, index, b.scale);
                else
                    printf("%s%c $%" PRId64 ",%d(%%%s,%%%s,%u)\n", i & 2 ? "sbb" : "adc", size,
                           -1 - b.imm, b.disp + (int)b.width / 8, base, index, b.scale);
            } else if (form == BYTE_CARRY) {
                printf("%sb %s\n", i & 1 ? "sbb" : "adc", i & 2 ? "%al,%ah" : "%ah,%al");
            } else {
                if (form == SHIFT_CARRY)
                    printf("%s%c $1,%d(%%%s,%%%s,%u)\n", i & 2 ? "shr" : "shl", size,
                           b.disp, base, index, b.scale);
                else
                    printf("%s%c %d(%%%s,%%%s,%u)\n", i & 2 ? "neg" : "not", size,
                           b.disp, base, index, b.scale);
                printf("%s%c $%" PRId64 ",%d(%%%s,%%%s,%u)\n", i & 1 ? "sbb" : "adc", size,
                       b.imm, b.disp, base, index, b.scale);
            }
            printf("set%s %d(%%%s,%%%s,%u)\n", conditions[b.cc], b.disp + FLAG_SLOT,
                   base, index, b.scale);
        }
        assert(fwrite(b.code, 1, b.size, out) == b.size);
    }
    assert(!fclose(out) && !fclose(stdout));
}

int main(int argc, char **argv)
{
    if (argc == 3) {
        if (!strcmp(argv[1], "--unary")) indexed_assembly(argv[2], UNARY);
        else if (!strcmp(argv[1], "--alias")) indexed_assembly(argv[2], ALIAS);
        else if (!strcmp(argv[1], "--byte-carry")) indexed_assembly(argv[2], BYTE_CARRY);
        else if (!strcmp(argv[1], "--limbs")) indexed_assembly(argv[2], LIMBS);
        else if (!strcmp(argv[1], "--top-byte")) indexed_assembly(argv[2], TOP_BYTE);
        else if (!strcmp(argv[1], "--rotate")) indexed_assembly(argv[2], ROTATE);
        else if (!strcmp(argv[1], "--shift-carry")) indexed_assembly(argv[2], SHIFT_CARRY);
        else if (!strcmp(argv[1], "--feedback")) indexed_assembly(argv[2], FEEDBACK);
        else return 2;
        return 0;
    }
    if (argc == 4 && !strcmp(argv[1], "--compare")) {
        compare(argv[2], argv[3]);
        return 0;
    }
    /* Bootstrap triple, eight paired benchmarks and five tier triples. */
    if (argc != 2 + 3 + 8*2 + 5*3) return 2;
    FILE *out = fopen(argv[1], "wb");
    assert(out);
    for (int i = 2; i < argc; ++i) collect(argv[i], i == 2, out);
    /* Synthetic sequences must not satisfy image coverage requirements. */
    unsigned image_rex = 0;
    for (unsigned i = 0x40; i <= 0x4f; ++i) image_rex += prefixes[i];
    assert(prefixes[0x66] && prefixes[0xf2] && prefixes[0xf3] && image_rex);
    assert(prefixes[0xc4] && prefixes[0xc5] && prefixes[0x62]);
    assert(hits[SYSCALL] && hits[JCC] && calls && returns && indirect);
    assert(hits[SHA256RNDS2] && hits[VPCOMPRESSQ] && hits[SCASB]);
    for (unsigned i = 0; i < 4; ++i) assert(modes[i] && scales[i]);
    assert(span127 && span128);
    unsigned original = instructions;
    indexed_stream(out);
    assert(instructions == original + 3 * BRANCH_CASES + 2 * CARRY_CASES +
                           3 * PARTIAL_CASES + 3 * SELECT_CASES + 4 * SHIFT_BIT_CASES +
                           3 * UNARY_CASES + 3 * ALIAS_CASES + 3 * BYTE_CARRY_CASES +
                           3 * LIMB_CASES + 3 * TOP_BYTE_CASES + 3 * ROTATE_CASES +
                           3 * SHIFT_CARRY_CASES + 3 * FEEDBACK_CASES);
    assert(!fclose(out));
    unsigned families = 0, rex = 0, longest = 0;
    for (unsigned i = 0; i < OP_COUNT; ++i) families += !!hits[i];
    for (unsigned i = 0x40; i <= 0x4f; ++i) rex += prefixes[i];
    for (unsigned i = 1; i < 16; ++i) if (width[i]) longest = i;
    printf("feedback_templates=%u\n", FEEDBACK_CASES);
    printf("shift_carry_templates=%u\n", SHIFT_CARRY_CASES);
    printf("rotate_templates=%u\n", ROTATE_CASES);
    printf("top_byte_templates=%u\n", TOP_BYTE_CASES);
    printf("limb_templates=%u\n", LIMB_CASES);
    printf("byte_carry_templates=%u\n", BYTE_CARRY_CASES);
    printf("byte_alias_templates=%u\n", ALIAS_CASES);
    printf("unary_carry_templates=%u\n", UNARY_CASES);
    printf("shifted_bit_templates=%u\n", SHIFT_BIT_CASES);
    printf("updated_select_templates=%u\n", SELECT_CASES);
    printf("partial_flag_templates=%u\n", PARTIAL_CASES);
    printf("carry_templates=%u\n", CARRY_CASES);
    printf("image_instructions=%u branch_templates=%u\n", original, BRANCH_CASES);
    printf("lea_disp127=%u lea_disp128=%u\n", span127, span128);
    printf("modrm=%u/%u/%u/%u sib_scales=%u/%u/%u/%u\n",
           modes[0], modes[1], modes[2], modes[3], scales[0], scales[1], scales[2], scales[3]);
    printf("images=%u instructions=%u families=%u longest=%u truncated=%u "
           "rex=%u vex2=%u vex3=%u evex=%u direct=%u indirect=%u calls=%u ret=%u syscalls=%u\n",
           slices, instructions, families, longest, cuts, rex, prefixes[0xc5], prefixes[0xc4],
           prefixes[0x62], branches, indirect, calls, returns, hits[SYSCALL]);
}
