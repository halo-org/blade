"""Register-assigned SSA. Block parameters are simultaneous phi nodes.

Index arithmetic is checked in integer difference logic. Payload operations
are explicitly modulo 2**width. Only proven addresses reach the encoder.
"""
from dataclasses import dataclass


@dataclass(frozen=True)
class Value:
    name: int
    reg: str
    width: int

    def __str__(self):
        return f"%{self.name}:{self.width}@{self.reg}"


@dataclass(frozen=True)
class Block:
    name: str
    registers: tuple
    requires: object


# A triple (x,y,k) denotes x-y <= k. Constants are offsets from zero.
def le(x, y, k=0):
    return x, y, k


def lt(x, y):
    return le(x, y, -1)


def negate(test):
    x, y, k = test
    return y, x, -1 - k


class MIR:
    def __init__(self, workspace=0):
        self.workspace = workspace
        self.regions = []
        self.current = {}
        self.code = []
        self.ir = []
        self.vcs = []
        self.ids = 0
        self.facts = []
        self.labels = set()
        self.lemmas = set()
        self.emit = self.code.append

    def use(self, x):
        if self.current.get(x.reg) != x:
            raise ValueError(f"clobbered operand {x}")
        return f"X_{x.reg}"

    def define(self, reg, op, *args, width=64):
        self.ids += 1
        v = Value(self.ids, reg, width)
        self.current[reg] = v
        self.ir.append(" ".join([f"  {v} = {op}", *map(str, args)]))
        return v

    def prove(self, tag, *goals):
        for goal in goals:
            self.vcs.append((tag, (*self.facts, goal)))
            self.ir.append(f"  prove.{tag} {goal[0]} - {goal[1]} <= {goal[2]}")

    def start(self, block):
        self.current.clear()
        self.labels.add(block.name)
        self.emit(f"x_bind(c, &{block.name});")
        self.ir.append(f"{block.name}:")
        args = [self.define(reg, 'param') for reg in block.registers]
        self.facts = list(block.requires(*args))
        for x, y, k in self.facts:
            self.ir.append(f"  requires {x} - {y} <= {k}")
        return args

    def compare(self, a, b):
        if isinstance(b, int):
            self.emit(f"x_imm(c, X_CMP, 64, xr({self.use(a)}), {b});")
        else:
            self.emit(f"x_alu(c, X_CMP, 64, {self.use(a)}, xr({self.use(b)}), 0);")
        self.ir.append(f"  cmp.u64 {a} {b}")

    def edge(self, target, args, test=None, decreases=()):
        if tuple(x.reg for x in args) != target.registers or any(x.width != 64 for x in args):
            raise ValueError('bad phi layout')
        for x in args:
            self.use(x)
        cc = 'JMP'
        if test:
            a, b, k = test
            self.compare(a, b)
            cc = {-1: 'B', 0: 'BE'}[k]
            self.facts.append(test)
        self.prove('pre', *target.requires(*args))
        self.prove('decrease', *decreases)
        self.ir.append(f"  {cc} {target.name} " + " ".join(map(str, args)))
        self.emit(f"x_branch(c, X_{cc}, &{target.name}, 0);")
        if test:
            self.facts[-1] = negate(test)

    def const(self, reg, n, width=64):
        self.emit(f"x_imm(c, X_MOV, {width}, xr(X_{reg}), {n});")
        v = self.define(reg, 'const', n, width=width)
        if width == 64:
            self.facts.extend([le(v, n), le(n, v)])
        return v

    def copy(self, reg, src):
        self.emit(f"x_alu(c, X_MOV, {src.width}, X_{reg}, xr({self.use(src)}), 0);")
        v = self.define(reg, 'copy', src, width=src.width)
        if src.width == 64:
            self.facts.extend([le(v, src), le(src, v)])
        return v

    def advance(self, reg, src, step):
        self.prove('overflow', le(-step, src), le(src, (1 << 30) - step))
        self.emit(f"x_lea(c, 64, X_{reg}, xm({self.use(src)}, {step}));")
        v = self.define(reg, 'add.checked', src, step)
        self.facts.extend([le(v, src, step), le(src, v, -step)])
        return v

    def binary(self, op, x, y):
        op = op.upper()
        w = x.width
        if isinstance(y, int):
            self.emit(f"x_imm(c, X_{op}, {w}, xr({self.use(x)}), {y});")
        else:
            if w != y.width:
                raise ValueError('width mismatch')
            self.emit(f"x_alu(c, X_{op}, {w}, {self.use(x)}, xr({self.use(y)}), 0);")
        return self.define(x.reg, op.lower() + '.wrap', x, y, width=w)

    def shift(self, op, x, n):
        self.prove('shift', le(0, n), lt(n, x.width))
        self.emit(f"x_shift(c, X_{op}, {x.width}, xr({self.use(x)}), {n});")
        return self.define(x.reg, op.lower(), x, n, width=x.width)

    def region(self, base, size, unit):
        # All offsets fit a nonnegative disp32 relative to the mmap base.
        if unit not in (1, 2, 4, 8) or base % unit:
            raise ValueError('bad memory layout')
        self.prove('layout', le(0, base), le(0, size),
                   le(base + size * unit, self.workspace), le(self.workspace, 1 << 30))
        if self.regions:
            start, length, scale = self.regions[-1]
            self.prove('disjoint', le(start + length * scale, base))
        self.regions.append((base, size, unit))
        return self.regions[-1]

    def address(self, region, idx, displacement=0):
        if region not in self.regions:
            raise ValueError('unbound region')
        base, size, unit = region
        self.prove('bounds', le(-displacement, idx), le(idx, size - displacement - 1))
        if isinstance(idx, int):
            return f"xm(X_R15, {base + unit * (idx + displacement)})"
        return f"xs(X_R15, {self.use(idx)}, {unit}, {base + unit * displacement})"

    def load(self, reg, region, idx, disp=0):
        addr = self.address(region, idx, disp)
        w = region[2] * 8
        self.emit(f"x_alu(c, X_MOV, {w}, X_{reg}, {addr}, 0);")
        return self.define(reg, 'load', region, idx, disp, width=w)

    def store(self, region, idx, src, disp=0):
        addr = self.address(region, idx, disp)
        if region[2] * 8 != src.width:
            raise ValueError('bad store width')
        self.emit(f"x_alu(c, X_MOV, {src.width}, {self.use(src)}, {addr}, 1);")
        self.ir.append(f"  store {region} {idx} {disp} {src}")

    def finish(self):
        self.emit("x_simple(c, X_RET);")
        self.ir.append('  ret')

    def obligations(self):
        for _, terms in self.vcs:
            names = {}
            def term(x):
                return (0, x) if isinstance(x, int) else (names.setdefault(x, len(names) + 1), 0)
            words = [len(terms)]
            for a, b, k in terms:
                x, i = term(a)
                y, j = term(b)
                bound = k - i + j
                if not -(1 << 31) < bound < (1 << 31):
                    raise OverflowError("difference bound outside solver range")
                words.extend([x, y, bound])
            yield ' '.join(map(str, words)) + '\n'
