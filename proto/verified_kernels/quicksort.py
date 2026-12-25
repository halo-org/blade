"""Unsigned in-place quicksort. Partition around a median of three.
Only the shorter partition consumes a frame; finish small runs by insertion.
"""
from mir import MIR, Block, lt, le


def choose_pivot(m, data, lo, last):
    m.lemmas.add('midpoint')
    m.prove('midpoint', le(0, lo), le(lo, last, -2), le(last, 1 << 20))
    mid = m.shift('SHR', m.binary('add', m.copy('R8', lo), last), 1)
    m.facts.extend([lt(lo, mid), lt(mid, last)])

    def order(x, y):
        keep = m.copy('BX', x)
        m.compare(x, y)
        m.emit(f"x_cmov(c, X_A, 64, {m.use(x)}, xr({m.use(y)}));")
        m.emit(f"x_cmov(c, X_A, 64, {m.use(y)}, xr({m.use(keep)}));")
        return m.define(x.reg, 'min.u64', x, y), m.define(y.reg, 'max.u64', x, y)

    x = m.load('AX', data, lo)
    y = m.load('R10', data, mid)
    z = m.load('DX', data, last)
    x, y = order(x, y)
    y, z = order(y, z)
    x, y = order(x, y)
    m.store(data, lo, x)
    m.store(data, mid, z)
    m.store(data, last, y)
    return y


def split(m, data, i, j, pivot):
    # Load both words before either store. At i == j both stores are identity.
    x = m.load('AX', data, j)
    y = m.load('BX', data, i)
    keep = m.copy('R8', x)
    m.compare(x, pivot)
    # CMOV and stores preserve the unsigned compare for the final ADC.
    for dst, src in [(x, y), (y, keep)]:
        m.emit(f"x_cmov(c, X_B, 64, {m.use(dst)}, xr({m.use(src)}));")
        word = m.define(dst.reg, 'select.b', src, dst)
        m.store(data, j if dst == x else i, word)
    m.prove('overflow', le(0, i), lt(i, data[1]))
    m.emit(f"x_imm(c, X_ADC, 64, xr({m.use(i)}), 0);")
    result = m.define(i.reg, 'add.checked.carry', i)
    m.facts.extend([le(i, result), le(result, i, 1)])
    return result


def recurse(m, sort, lo, hi, at, after, left_first):
    left, right = (lo, at), (after, hi)
    for args in (left, right):
        m.prove('pre', *sort.requires(*args))
    m.prove('decrease', lt(at, hi), lt(lo, after))
    m.prove('disjoint', lt(at, after))
    head, tail = (left, right) if left_first else (right, left)
    m.ir.append(f"  call sort {head[0]} {head[1]}; tail sort {tail[0]} {tail[1]}")
    for v in reversed(tail):
        m.emit(f"x_stack(c, 0, 64, xr({m.use(v)}));")
    for reg, v in zip(sort.registers, head):
        if reg != v.reg:
            m.copy(reg, v)
    m.emit('x_branch(c, X_CALL, &sort, 0);')
    for reg in sort.registers:
        m.emit(f"x_stack(c, 1, 64, xr(X_{reg}));")
    m.emit('x_branch(c, X_JMP, &sort, 0);')


def quicksort(n):
    m = MIR(8 * n)
    data = m.region(0, n, 8)
    region = lambda l, h: [le(0, l), le(l, h), le(h, n)]
    sort = Block('sort', ('DI', 'SI'), region)
    insert = Block('insert', sort.registers, region)
    part = Block('part', ('DI', 'SI', 'CX', 'DX', 'R10', 'R11'),
                 lambda l, h, i, j, p, last: region(l, h) + [
                     le(l, i), le(i, j), lt(j, last), le(last, h, -1), le(h, last, 1)])
    right = Block('right', ('DI', 'SI', 'CX', 'R9'),
                  lambda l, h, i, r: region(l, h) + [le(l, i), lt(i, r), le(r, h)])
    outer = Block('outer', ('DI', 'SI', 'DX'),
                  lambda l, h, k: region(l, h) + [le(l, k), lt(k, h)])
    inner = Block('inner', ('DI', 'SI', 'DX', 'CX', 'R10'),
                  lambda l, h, k, j, v: outer.requires(l, h, k) + [le(l, j), le(j, k)])
    place = Block('place', inner.registers, inner.requires)
    done = Block('done', (), lambda: [])

    m.prove('entry', *sort.requires(0, n))
    lo, hi = m.start(sort)
    threshold = m.advance('AX', lo, 20)
    m.edge(insert, [lo, hi], le(hi, threshold))
    last = m.advance('R11', hi, -1)
    pivot = choose_pivot(m, data, lo, last)
    i, j = m.copy('CX', lo), m.copy('DX', lo)
    m.edge(part, [lo, hi, i, j, pivot, last])

    lo, hi, i, j, pivot, last = m.start(part)
    at = split(m, data, i, j, pivot)
    nxt = m.advance('DX', j, 1)
    m.edge(part, [lo, hi, at, nxt, pivot, last], lt(nxt, last), [lt(j, nxt)])
    old = m.load('AX', data, at)
    m.store(data, last, old)
    m.store(data, at, pivot)
    after = m.advance('R9', at, 1)
    m.prove('overflow', le(lo, at), le(after, hi))
    left_n = m.binary('sub', m.copy('AX', at), lo)
    right_n = m.binary('sub', m.copy('BX', hi), after)
    m.edge(right, [lo, hi, at, after], lt(right_n, left_n))
    recurse(m, sort, lo, hi, at, after, True)
    recurse(m, sort, *m.start(right), False)

    lo, hi = m.start(insert)
    m.edge(done, [], le(hi, lo))
    k = m.copy('DX', lo)
    m.edge(outer, [lo, hi, k])
    lo, hi, k = m.start(outer)
    v = m.load('R10', data, k)
    j = m.copy('CX', k)
    m.edge(inner, [lo, hi, k, j, v])
    lo, hi, k, j, v = m.start(inner)
    m.edge(place, [lo, hi, k, j, v], le(j, lo))
    prev = m.load('AX', data, j, -1)
    m.edge(place, [lo, hi, k, j, v], le(prev, v))
    m.store(data, j, prev)
    back = m.advance('CX', j, -1)
    m.edge(inner, [lo, hi, k, back, v], decreases=[lt(back, j)])
    lo, hi, k, j, v = m.start(place)
    m.store(data, j, v)
    nxt = m.advance('DX', k, 1)
    m.edge(outer, [lo, hi, nxt], lt(nxt, hi), [lt(k, nxt)])
    m.start(done)
    m.finish()
    return m
