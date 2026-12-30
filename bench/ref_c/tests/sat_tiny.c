#include "../sat_tiny.c"
#include "cases.h"

_Static_assert(sizeof(int) == 4 && sizeof(clause) == 12, "three i32 literals");

static void exercise(clause *f, int n, int possible) {
    for (int j = n; j < clauses; ++j) f[j] = f[j % n];
    feed(f, clauses * sizeof *f);
    int verdict = solve(&states[0], f);
    check(verdict == possible, "SAT vs enumeration");
    observe(&verdict, sizeof verdict);
    /* Every occurrence must appear once in the list for its literal.
       Strictly descending indices rule out cycles and duplicates. */
    int occurrences = 0;
    for (int lit = 0; lit < variables * 2; ++lit) {
        int prior = 3 * clauses;
        for (int k = states[0].head[lit]; k != -1; k = states[0].next[k]) {
            check(k >= 0 && k < prior && f[k / 3].lit[k % 3] == lit, "SAT occurrence");
            prior = k;
            ++occurrences;
        }
    }
    check(occurrences == clauses * 3, "SAT occurrence count");
    observe(states[0].head, sizeof states[0].head);
    observe(states[0].next, sizeof states[0].next);
    observe(states[0].bias, sizeof states[0].bias);
    if (verdict) {
        for (int j = 0; j < clauses; ++j)
            check(satisfied(states[0].value, f[j]), "SAT witness");
        check(states[0].used == variables, "incomplete SAT trail");
        int seen[variables] = {0};
        for (int j = 0; j < variables; ++j) {
            int lit = states[0].trail[j];
            check(lit >= 0 && lit < variables * 2 && !seen[lit / 2], "SAT trail order");
            check(states[0].value[lit / 2] == lit % 2, "SAT trail assignment");
            seen[lit / 2] = 1;
        }
        observe(states[0].trail, sizeof states[0].trail);
    } else {
        check(!states[0].used, "conflict did not unwind");
        for (int i = 0; i < variables; ++i) check(states[0].value[i] == -1, "stale decision");
    }
    complete(states[0].value, sizeof states[0].value);
}

/* Once x0 and x1 are chosen, every losing pair forces x2. An implication
   chain reaches a contradictory pair at its far end. For winner == 4 all
   four decisions fail. Otherwise the winning pair and an all-zero suffix
   are a witness. Two opposite x1 guards keep every clause ternary. */
static void chain(clause *f, int end, int winner, int rotation) {
    int n = 0;
    for (int pair = 0; pair < 4; ++pair)
        f[n++] = (clause){{1 - pair % 2, 3 - pair / 2, 4 + (pair != winner)}};
    for (int i = 3; i < end; ++i) {
        for (int guard = 2; guard < 4; ++guard)
            f[n++] = (clause){{2 * (i - 1), 2 * i + 1, guard}};
    }
    for (int guard = 2; guard < 4; ++guard)
        f[n++] = (clause){{2 * (end - 2), 2 * (end - 1), guard}};
    for (int i = 0; i < n; ++i) {
        clause c = f[i];
        for (int j = 0; j < 3; ++j) f[i].lit[j] = c.lit[(j + rotation) % 3];
    }
    exercise(f, n, winner < 4);
    if (winner < 4)
        check(states[0].value[0] + 2 * states[0].value[1] == winner, "SAT decision pair");
}

/* Bit m represents assignment m on five variables. Compute the complete
   truth table without the solver's literal test, then reverse the clause
   order and complement every variable. Models must correspond under NOT. */
static void truth_table(clause *f, int n, uint64_t *seed) {
    static const uint32_t ones[] = {0xaaaaaaaa, 0xcccccccc, 0xf0f0f0f0,
                                    0xff00ff00, 0xffff0000};
    clause reverse[64];
    uint32_t models = UINT32_MAX;
    for (int j = 0; j < n; ++j) {
        unsigned seen = 0;
        uint32_t row = 0;
        for (int k = 0; k < 3; ++k) {
            unsigned var;
            do var = random64(seed) % 5; while (seen & (1u << var));
            seen |= 1u << var;
            int sign = random64(seed) & 1;
            row |= sign ? ones[var] : ~ones[var];
            f[j].lit[k] = 2 * (int)var + sign;
            reverse[n - j - 1].lit[2 - k] = f[j].lit[k] ^ 1;
        }
        models &= row;
    }
    for (int invert = 0; invert < 2; ++invert) {
        if (invert) memcpy(f, reverse, (size_t)n * sizeof *f);
        exercise(f, n, models != 0);
        if (models) {
            unsigned index = 0;
            for (int k = 0; k < 5; ++k)
                index |= (unsigned)(states[0].value[k] ^ invert) << k;
            check(index < 32 && (models & (UINT32_C(1) << index)), "SAT table witness");
        }
    }
}

/* One clause excludes exactly one assignment to the three chosen
   variables. A distant third variable exercises the last head slots.
   The two leading variables keep even a contradiction cheap to unwind. */
static clause forbid(int mask, int last) {
    clause c = {{1 - (mask & 1), 3 - (mask >> 1 & 1), 2 * last + 1 - (mask >> 2)}};
    return c;
}

static void cube(clause *f, int last) {
    for (int excluded = 1; excluded < 256; ++excluded) {
        int n = 0;
        for (int mask = 0; mask < 8; ++mask)
            if (excluded & (1 << mask)) f[n++] = forbid(mask, last);
        exercise(f, n, excluded != 255);
        if (excluded != 255) {
            const int *v = states[0].value;
            int witness = v[0] + 2 * v[1] + 4 * v[last];
            check(!(excluded & (1 << witness)), "SAT excluded witness");
        }
    }
    /* Put the only conflicting clause at either end of the occurrence
       lists, or in the middle. Restore it and check solver reuse. */
    const int sites[] = {0, clauses / 2, clauses - 1};
    for (int winner = 0; winner < 8; ++winner) {
        for (int i = 0; i < clauses; ++i) f[i] = forbid((winner + 1 + i % 7) % 8, last);
        for (unsigned j = 0; j < sizeof sites / sizeof *sites; ++j) {
            clause saved = f[sites[j]];
            f[sites[j]] = forbid(winner, last);
            exercise(f, clauses, 0);
            f[sites[j]] = saved;
            exercise(f, clauses, 1);
        }
    }
}

/* Two unique three-variable models overlap at variables zero and one.
   The third bits remain independent even when they differ. */
static void overlap(clause *f) {
    for (int a = 0; a < 8; ++a) {
        for (int b = 0; b < 8; ++b) {
            int n = 0;
            for (int mask = 0; mask < 8; ++mask) {
                if (mask != a) f[n++] = forbid(mask, 2);
                if (mask != b) f[n++] = forbid(mask, variables - 1);
            }
            int possible = (a & 3) == (b & 3);
            exercise(f, n, possible);
            if (possible) {
                const int *v = states[0].value;
                check(v[0] + 2 * v[1] == (a & 3) && v[2] == a / 4 &&
                      v[variables - 1] == b / 4, "SAT overlapping models");
            }
        }
    }
}

/* Three triples share two leading variables. Whether the three local
   assignments agree on those two bits completely determines feasibility. */
static void triple(clause *f) {
    const int last[] = {2, variables / 2, variables - 1};
    for (int word = 0; word < 512; ++word) {
        int n = 0, possible = 1;
        for (int j = 0; j < 3; ++j) {
            int chosen = (word >> (3 * j)) & 7;
            possible &= (chosen & 3) == (word & 3);
            for (int mask = 0; mask < 8; ++mask)
                if (mask != chosen) f[n++] = forbid(mask, last[j]);
        }
        exercise(f, n, possible);
        if (possible) {
            const int *v = states[0].value;
            check(v[0] + 2 * v[1] == (word & 3), "shared choices");
            for (int j = 0; j < 3; ++j)
                check(v[last[j]] == ((word >> (3 * j + 2)) & 1), "independent choice");
        }
    }
}

/* Each side independently allows a subset of the four assignments to
   x0 and x1. Forbid both extensions of every omitted choice, once with
   a nearby guard and once with the last variable. */
static void intersections(clause *f) {
    for (unsigned a = 0; a < 15; ++a) {
        for (unsigned b = 0; b < 15; ++b) {
            int n = 0;
            for (int mask = 0; mask < 8; ++mask) {
                unsigned bit = 1u << (mask % 4);
                if (!(a & bit)) f[n++] = forbid(mask, 2);
                if (!(b & bit)) f[n++] = forbid(mask, variables - 1);
            }
            exercise(f, n, (a & b) != 0);
            if (a & b) {
                const int *v = states[0].value;
                check((a & b) & (1u << (v[0] + 2 * v[1])), "SAT intersection witness");
            }
        }
    }
}

/* Two triples share exactly one variable, in different literal slots.
   Their other four bits remain independent. Pin the distant bit at the
   end of the occurrence table and check both complete assignments. */
static void shared_bit(clause *f) {
    for (int a = 0; a < 8; ++a) {
        for (int b = 0; b < 8; ++b) {
            int n = 0;
            for (int mask = 0; mask < 8; ++mask) {
                if (mask != a) f[n++] = forbid(mask, 2);
                if (mask != b) {
                    clause c = forbid(mask, variables - 1);
                    c.lit[0] += 2; /* x0 becomes x1 */
                    c.lit[1] += 4; /* x1 becomes x3 */
                    f[n++] = c;
                }
            }
            int possible = ((a >> 1) & 1) == (b & 1);
            exercise(f, n, possible);
            if (possible) {
                const int *v = states[0].value;
                check(v[0] + 2 * v[1] + 4 * v[2] == a, "first triple");
                check(v[1] + 2 * v[3] + 4 * v[variables - 1] == b, "second triple");
            }
        }
    }
}

/* Each edge of a triangle allows one assignment, equality or inequality.
   A forbidden pair gets two opposite guards on the last variable. Compare
   the solver with direct enumeration of the three vertices. */
static void triangle(clause *f) {
    const unsigned relations[] = {1, 2, 4, 8, 9, 6};
    for (unsigned word = 0; word < 216; ++word) {
        unsigned allowed[3], digits = word;
        int n = 0;
        for (int i = 0; i < 3; ++i, digits /= 6) {
            allowed[i] = relations[digits % 6];
            for (int pair = 0; pair < 4; ++pair) {
                if (allowed[i] & (1u << pair)) continue;
                for (int guard = 0; guard < 2; ++guard)
                    f[n++] = (clause){{2 * i + 1 - pair % 2, 2 * ((i + 1) % 3) + 1 - pair / 2,
                                      2 * (variables - 1) + guard}};
            }
        }
        unsigned models = 0;
        for (unsigned m = 0; m < 8; ++m) {
            unsigned a = m & 1, b = (m >> 1) & 1, c = m >> 2;
            if ((allowed[0] & (1u << (a + 2 * b))) && (allowed[1] & (1u << (b + 2 * c))) &&
                (allowed[2] & (1u << (c + 2 * a)))) models |= 1u << m;
        }
        exercise(f, n, models != 0);
        if (models) {
            const int *v = states[0].value;
            check(models & (1u << (v[0] + 2 * v[1] + 4 * v[2])), "triangle witness");
        }
    }
}

/* Close a four-variable ring. Each edge can enforce equality,
   inequality, or an implication in either direction. Encode each
   forbidden pair twice with opposite guards on the last variable. */
static void ring(clause *f) {
    for (int word = 0; word < 256; ++word) {
        int n = 0;
        unsigned models = 0;
        for (int i = 0; i < 4; ++i) {
            int j = (i + 1) % 4, relation = (word >> (2 * i)) & 3;
            for (int pair = 0; pair < 4; ++pair) {
                int a = pair % 2, b = pair / 2;
                int allowed[] = {a == b, a != b, a <= b, a >= b};
                if (allowed[relation]) continue;
                for (int guard = 0; guard < 2; ++guard)
                    f[n++] = (clause){{2 * i + 1 - a, 2 * j + 1 - b, 2 * (variables - 1) + guard}};
            }
        }
        const unsigned masks[] = {9, 6, 13, 11};
        for (unsigned m = 0; m < 16; ++m) {
            int valid = 1;
            unsigned wrapped = m | ((m & 1) << 4);
            for (int i = 0; i < 4; ++i)
                if (!(masks[(word >> (2 * i)) & 3] & (1u << ((wrapped >> i) & 3)))) valid = 0;
            if (valid) models |= 1u << m;
        }
        exercise(f, n, models != 0);
        if (models) {
            const int *v = states[0].value;
            check(models & (1u << (v[0] + 2 * v[1] + 4 * v[2] + 8 * v[3])), "ring witness");
        }
    }
}

/* Two Boolean functions share their input pair and write separate
   results. Check whether the results can agree or differ, then verify
   the chosen pair in both truth tables. */
static void tables(clause *f) {
    for (int a = 0; a < 16; ++a) {
        for (int b = 0; b < 16; ++b) {
            for (int differ = 0; differ < 2; ++differ) {
                int n = 0;
                for (int pair = 0; pair < 4; ++pair) {
                    f[n++] = forbid(pair + 4 * (1 - ((a >> pair) & 1)), 2);
                    f[n++] = forbid(pair + 4 * (1 - ((b >> pair) & 1)), variables - 1);
                }
                for (int result = 0; result < 2; ++result) {
                    for (int guard = 0; guard < 2; ++guard)
                        f[n++] = (clause){{4 + result, 2 * (variables - 1) + 1 - (result ^ differ),
                                         guard}};
                }
                int possible = differ ? a != b : (a ^ b) != 15;
                exercise(f, n, possible);
                if (possible) {
                    const int *v = states[0].value;
                    int pair = v[0] + 2 * v[1];
                    check(v[2] == ((a >> pair) & 1), "first table result");
                    check(v[variables - 1] == ((b >> pair) & 1), "second table result");
                    check((v[2] ^ v[variables - 1]) == differ, "table relation");
                }
            }
        }
    }
}

/* Compose two truth tables. The second table reads x0 and the first
   result, not the original x1. Check each requested output by enumerating
   the four possible inputs independently of the clause encoding. */
static void compose(clause *f) {
    for (int a = 0; a < 16; ++a) {
        for (int b = 0; b < 16; ++b) {
            for (int want = 0; want < 2; ++want) {
                int n = 0, possible = 0;
                for (int pair = 0; pair < 4; ++pair) {
                    int first = (a >> pair) & 1;
                    int index = (pair & 1) + 2 * first;
                    if (((b >> index) & 1) == want) possible = 1;
                    f[n++] = forbid(pair + 4 * (1 - first), 2);
                    clause second = forbid(pair + 4 * (1 - ((b >> pair) & 1)), variables - 1);
                    second.lit[1] += 2;
                    f[n++] = second;
                    f[n++] = forbid(pair + 4 * (1 - want), variables - 1);
                }
                exercise(f, n, possible);
                if (possible) {
                    const int *v = states[0].value;
                    int first = (a >> (v[0] + 2 * v[1])) & 1;
                    check(v[2] == first && v[variables - 1] == want, "composed outputs");
                    check(((b >> (v[0] + 2 * first)) & 1) == want, "composed witness");
                }
            }
        }
    }
}

/* Close the loop between two Boolean functions. For a fixed control
   bit, the second output must reproduce the first input. Enumerate both
   possible starting bits separately from the clause construction. */
static void feedback(clause *f) {
    for (int a = 0; a < 16; ++a) {
        for (int b = 0; b < 16; ++b) {
            for (int control = 0; control < 2; ++control) {
                int n = 0, possible = 0;
                for (int pair = 0; pair < 4; ++pair) {
                    f[n++] = forbid(pair + 4 * (1 - ((a >> pair) & 1)), 2);
                    /* Input order for b is x2, x1. Its output is x0. */
                    f[n++] = (clause){{5 - (pair & 1), 3 - (pair >> 1), (b >> pair) & 1}};
                    f[n++] = forbid((pair & 1) + 2 * (1 - control) + 4 * (pair >> 1), 2);
                }
                for (int x = 0; x < 2; ++x) {
                    int y = (a >> (x + 2 * control)) & 1;
                    if (((b >> (y + 2 * control)) & 1) == x) possible = 1;
                }
                exercise(f, n, possible);
                if (possible) {
                    const int *v = states[0].value;
                    check(v[1] == control, "feedback control");
                    check(v[2] == ((a >> (v[0] + 2 * control)) & 1), "feedback forward");
                    check(v[0] == ((b >> (v[2] + 2 * control)) & 1), "feedback return");
                }
            }
        }
    }
}

/* Read two tables in opposite input orders. Constrain the parity of
   both outputs and the first input, so a witness must satisfy all three
   relations at once. The second output uses the last variable slot. */
static void parity(clause *f) {
    for (int a = 0; a < 16; ++a) {
        for (int b = 0; b < 16; ++b) {
            for (int want = 0; want < 2; ++want) {
                int n = 0, possible = 0;
                for (int pair = 0; pair < 4; ++pair) {
                    int x = pair & 1, y = pair >> 1;
                    int first = (a >> pair) & 1;
                    int second = (b >> (y + 2 * x)) & 1;
                    if ((x ^ first ^ second) == want) possible = 1;
                    f[n++] = forbid(pair + 4 * (1 - first), 2);
                    f[n++] = forbid(pair + 4 * (1 - second), variables - 1);
                    /* Here the pair denotes x and the first output. */
                    clause c = forbid(pair + 4 * (1 - (want ^ x ^ y)), variables - 1);
                    c.lit[1] += 2;
                    f[n++] = c;
                }
                exercise(f, n, possible);
                if (possible) {
                    const int *v = states[0].value;
                    check(v[2] == ((a >> (v[0] + 2 * v[1])) & 1), "forward table");
                    check(v[variables - 1] == ((b >> (v[1] + 2 * v[0])) & 1), "reverse table");
                    check((v[0] ^ v[2] ^ v[variables - 1]) == want, "output parity");
                }
            }
        }
    }
}

/* Force one row on (0, 1, 2) and one on (1, 2, last). The high
   pair of the first row must agree with the low pair of the second. */
static void shifted(clause *f) {
    for (int a = 0; a < 8; ++a) {
        for (int b = 0; b < 8; ++b) {
            int n = 0;
            for (int mask = 0; mask < 8; ++mask) {
                if (mask != a) f[n++] = forbid(mask, 2);
                if (mask != b) {
                    clause c = forbid(mask, variables - 1);
                    c.lit[0] += 2;
                    c.lit[1] += 2;
                    f[n++] = c;
                }
            }
            int possible = (a >> 1) == (b & 3);
            exercise(f, n, possible);
            if (possible) {
                const int *v = states[0].value;
                check(v[0] + 2 * v[1] + 4 * v[2] == a && v[variables - 1] == b / 4,
                      "shifted rows");
            }
        }
    }
}

/* Three forced rows slide over (0,1,2), (1,2,3) and (2,3,last).
   Both overlaps must agree, even when only the final pair conflicts. */
static void sliding(clause *f) {
    for (int word = 0; word < 512; ++word) {
        int rows[] = {word & 7, (word >> 3) & 7, word >> 6};
        int n = 0;
        for (int mask = 0; mask < 8; ++mask) {
            for (int i = 0; i < 3; ++i) {
                if (mask == rows[i]) continue;
                clause c = forbid(mask, i == 2 ? variables - 1 : i + 2);
                c.lit[0] += 2 * i;
                c.lit[1] += 2 * i;
                f[n++] = c;
            }
        }
        int possible = rows[0] / 2 == rows[1] % 4 && rows[1] / 2 == rows[2] % 4;
        exercise(f, n, possible);
        if (possible) {
            const int *v = states[0].value;
            check(v[0] + 2 * v[1] + 4 * v[2] == rows[0] && v[3] == rows[1] / 4 &&
                  v[variables - 1] == rows[2] / 4, "sliding rows");
        }
    }
}

/* Three triples cover the faces (0,1,2), (0,2,last) and (1,2,last).
   Compare their shared bits directly before checking the complete
   assignment returned for each compatible set of rows. */
static void corners(clause *f) {
    for (int word = 0; word < 512; ++word) {
        int a = word & 7, b = (word >> 3) & 7, c = word >> 6;
        int n = 0;
        for (int mask = 0; mask < 8; ++mask) {
            if (mask != a) f[n++] = forbid(mask, 2);
            clause face = forbid(mask, variables - 1);
            face.lit[1] += 2;
            if (mask != b) f[n++] = face;
            face.lit[0] += 2;
            if (mask != c) f[n++] = face;
        }
        int possible = (a & 1) == (b & 1) && a / 2 == c % 4 && b / 2 == c / 2;
        exercise(f, n, possible);
        if (possible) {
            const int *v = states[0].value;
            check(v[0] + 2 * v[1] + 4 * v[2] == a && v[variables - 1] == b / 4,
                  "shared faces");
        }
    }
}

/* Each triple fixes a different pair of private variables but
   shares variable zero. Its three requested values must agree. */
static void spokes(clause *f) {
    for (int word = 0; word < 512; ++word) {
        int rows[] = {word & 7, (word >> 3) & 7, word >> 6};
        int n = 0;
        for (int mask = 0; mask < 8; ++mask) {
            for (int i = 0; i < 3; ++i) {
                if (mask == rows[i]) continue;
                clause c = forbid(mask, i == 2 ? variables - 1 : 2 * i + 2);
                c.lit[1] += 4 * i;
                f[n++] = c;
            }
        }
        int possible = rows[0] % 2 == rows[1] % 2 && rows[1] % 2 == rows[2] % 2;
        exercise(f, n, possible);
        if (possible) {
            const int *v = states[0].value;
            check(v[0] + 2 * v[1] + 4 * v[2] == rows[0] &&
                  v[0] + 2 * v[3] + 4 * v[4] == rows[1] &&
                  v[0] + 2 * v[5] + 4 * v[variables - 1] == rows[2], "shared hub");
        }
    }
}

/* Each edge of a triangle fixes its endpoints and a private third
   bit. The incoming and outgoing edges must agree at every vertex. */
static void edge_rows(clause *f) {
    const int extra[] = {3, 4, variables - 1};
    for (int word = 0; word < 512; ++word) {
        int rows[] = {word & 7, (word >> 3) & 7, word >> 6};
        int n = 0, possible = 1;
        for (int i = 0; i < 3; ++i) {
            int next = (i + 1) % 3;
            if (((rows[i] >> 1) & 1) != (rows[next] & 1)) possible = 0;
            for (int mask = 0; mask < 8; ++mask) {
                if (mask == rows[i]) continue;
                clause c = forbid(mask, extra[i]);
                c.lit[0] += 2 * i;
                c.lit[1] += 2 * (next - 1);
                f[n++] = c;
            }
        }
        exercise(f, n, possible);
        if (possible) {
            const int *v = states[0].value;
            for (int i = 0; i < 3; ++i)
                check(v[i] + 2 * v[(i + 1) % 3] + 4 * v[extra[i]] == rows[i], "edge row");
        }
    }
}

/* Overlap two rows on the middle pair of variables. A third row
   bridges the two unshared endpoints and fixes the last variable. */
static void bridge(clause *f) {
    for (int word = 0; word < 512; ++word) {
        int a = word & 7, b = (word >> 3) & 7, c = word >> 6;
        int n = 0;
        for (int mask = 0; mask < 8; ++mask) {
            if (mask != a) f[n++] = forbid(mask, 2);
            if (mask != b) {
                clause right = forbid(mask, 3);
                right.lit[0] += 2;
                right.lit[1] += 2;
                f[n++] = right;
            }
            if (mask != c) {
                clause ends = forbid(mask, variables - 1);
                ends.lit[1] += 4;
                f[n++] = ends;
            }
        }
        int possible = a / 2 == b % 4 && c % 4 == a % 2 + 2 * (b / 4);
        exercise(f, n, possible);
        if (possible) {
            const int *v = states[0].value;
            check(v[0] + 2 * v[1] + 4 * v[2] == a && v[3] == b / 4 &&
                  v[variables - 1] == c / 4, "bridged rows");
        }
    }
}

/* Two lookup tables share the same two input bits. Constrain their
   conjunction with opposite guards on input zero, so all clauses
   stay ternary. The intersection of the tables is a direct oracle. */
static void conjunction(clause *f) {
    for (int a = 0; a < 16; ++a) {
        for (int b = 0; b < 16; ++b) {
            for (int want = 0; want < 2; ++want) {
                int n = 0;
                for (int pair = 0; pair < 4; ++pair) {
                    f[n++] = forbid(pair + 4 * (1 - ((a >> pair) & 1)), 2);
                    f[n++] = forbid(pair + 4 * (1 - ((b >> pair) & 1)), 3);
                    if ((pair == 3) == want) continue;
                    for (int guard = 0; guard < 2; ++guard)
                        f[n++] = (clause){{5 - (pair & 1), 7 - (pair >> 1), guard}};
                }
                int possible = want ? (a & b) != 0 : (a & b) != 15;
                exercise(f, n, possible);
                if (possible) {
                    const int *v = states[0].value;
                    int pair = v[0] + 2 * v[1];
                    check(v[2] == ((a >> pair) & 1) && v[3] == ((b >> pair) & 1) &&
                          (v[2] & v[3]) == want, "table conjunction");
                }
            }
        }
    }
}

/* Vote on the first input and both table outputs. The four possible
   input pairs give a four-bit vote mask, with x0 set in rows 1 and 3. */
static void majority(clause *f) {
    for (int a = 0; a < 16; ++a) {
        for (int b = 0; b < 16; ++b) {
            int votes = (a & b) | (10 & (a | b));
            for (int want = 0; want < 2; ++want) {
                int n = 0;
                for (int pair = 0; pair < 4; ++pair) {
                    f[n++] = forbid(pair + 4 * (1 - ((a >> pair) & 1)), 2);
                    f[n++] = forbid(pair + 4 * (1 - ((b >> pair) & 1)), 3);
                }
                for (int row = 0; row < 8; ++row) {
                    int sum = (row & 1) + ((row >> 1) & 1) + (row >> 2);
                    if ((sum >= 2) == want) continue;
                    clause c = forbid(row, 3);
                    c.lit[1] += 2; /* Vote on x0, x2 and x3. */
                    f[n++] = c;
                }
                int possible = want ? votes != 0 : votes != 15;
                exercise(f, n, possible);
                if (possible) {
                    const int *v = states[0].value;
                    int pair = v[0] + 2 * v[1];
                    check(v[2] == ((a >> pair) & 1) && v[3] == ((b >> pair) & 1) &&
                          (v[0] + v[2] + v[3] >= 2) == want, "majority witness");
                }
            }
        }
    }
}

/* Let the second input choose one of two outputs. The low two
   truth table rows come from b, the high two from a. */
static void selector(clause *f) {
    for (int a = 0; a < 16; ++a) {
        for (int b = 0; b < 16; ++b) {
            int selected = (a & 12) | (b & 3);
            for (int want = 0; want < 2; ++want) {
                int n = 0;
                for (int pair = 0; pair < 4; ++pair) {
                    f[n++] = forbid(pair + 4 * (1 - ((a >> pair) & 1)), 2);
                    f[n++] = forbid(pair + 4 * (1 - ((b >> pair) & 1)), 3);
                }
                for (int row = 0; row < 8; ++row) {
                    int output = row & 1 ? (row >> 1) & 1 : row >> 2;
                    if (output == want) continue;
                    clause c = forbid(row, 3);
                    c.lit[0] += 2; /* Test x1, x2 and x3. */
                    c.lit[1] += 2;
                    f[n++] = c;
                }
                int possible = want ? selected != 0 : selected != 15;
                exercise(f, n, possible);
                if (possible) {
                    const int *v = states[0].value;
                    int pair = v[0] + 2 * v[1];
                    check(v[2] == ((a >> pair) & 1) && v[3] == ((b >> pair) & 1) &&
                          (v[1] ? v[2] : v[3]) == want, "selector witness");
                }
            }
        }
    }
}

/* Compare two table outputs on the same pair of inputs. For each
   unwanted comparison, exclude both values of the last variable so
   the result cannot depend on that auxiliary bit. */
static void difference(clause *f) {
    for (int a = 0; a < 16; ++a) {
        for (int b = 0; b < 16; ++b) {
            int greater = a & ~b;
            for (int want = 0; want < 2; ++want) {
                int n = 0;
                for (int pair = 0; pair < 4; ++pair) {
                    f[n++] = forbid(pair + 4 * (1 - ((a >> pair) & 1)), 2);
                    f[n++] = forbid(pair + 4 * (1 - ((b >> pair) & 1)), 3);
                }
                for (int row = 0; row < 8; ++row) {
                    if (((row & 3) == 1) == want) continue;
                    clause c = forbid(row, variables - 1);
                    c.lit[0] += 4;
                    c.lit[1] += 4;
                    f[n++] = c;
                }
                int possible = want ? greater != 0 : greater != 15;
                exercise(f, n, possible);
                if (possible) {
                    const int *v = states[0].value;
                    int pair = v[0] + 2 * v[1];
                    check(v[2] == ((a >> pair) & 1) && v[3] == ((b >> pair) & 1) &&
                          (v[2] > v[3]) == want, "comparison witness");
                }
            }
        }
    }
}

/* Require the parity of two table outputs and their shared low
   input bit. The alternating mask gives the answer for all four
   inputs without evaluating the clauses. */
static void parity_tables(clause *f) {
    for (int a = 0; a < 16; ++a) {
        for (int b = 0; b < 16; ++b) {
            int answers = a ^ b ^ 10;
            for (int want = 0; want < 2; ++want) {
                int n = 0;
                for (int pair = 0; pair < 4; ++pair) {
                    f[n++] = forbid(pair + 4 * (1 - ((a >> pair) & 1)), 2);
                    f[n++] = forbid(pair + 4 * (1 - ((b >> pair) & 1)), 3);
                }
                for (int row = 0; row < 8; ++row) {
                    if (((row ^ (row >> 1) ^ (row >> 2)) & 1) == want) continue;
                    clause c = forbid(row, 3);
                    c.lit[1] += 2; /* Test x0, x2 and x3. */
                    f[n++] = c;
                }
                int possible = want ? answers != 0 : answers != 15;
                exercise(f, n, possible);
                if (possible) {
                    const int *v = states[0].value;
                    int pair = v[0] + 2 * v[1];
                    check(v[2] == ((a >> pair) & 1) && v[3] == ((b >> pair) & 1) &&
                          (v[0] ^ v[2] ^ v[3]) == want, "parity table witness");
                }
            }
        }
    }
}

/* The high input bit selects the comparison: strict order in the
   low two rows, equality in the high two. Compute the mask directly
   and check the selected relation on every returned witness. */
static void compare_tables(clause *f) {
    for (int a = 0; a < 16; ++a) {
        for (int b = 0; b < 16; ++b) {
            int answers = (a & ~b & 3) | (~(a ^ b) & 12);
            for (int want = 0; want < 2; ++want) {
                int n = 0;
                for (int pair = 0; pair < 4; ++pair) {
                    f[n++] = forbid(pair + 4 * (1 - ((a >> pair) & 1)), 2);
                    f[n++] = forbid(pair + 4 * (1 - ((b >> pair) & 1)), 3);
                }
                for (int row = 0; row < 8; ++row) {
                    int x = row >> 1 & 1, y = row >> 2;
                    if (((row & 1) ? x == y : x > y) == want) continue;
                    clause c = forbid(row, 3);
                    c.lit[0] += 2; /* Compare x2 and x3 under x1. */
                    c.lit[1] += 2;
                    f[n++] = c;
                }
                int possible = want ? answers != 0 : answers != 15;
                exercise(f, n, possible);
                if (possible) {
                    const int *v = states[0].value;
                    int pair = v[0] + 2 * v[1];
                    check(v[2] == ((a >> pair) & 1) && v[3] == ((b >> pair) & 1) &&
                          (v[1] ? v[2] == v[3] : v[2] > v[3]) == want,
                          "conditional comparison witness");
                }
            }
        }
    }
}

/* Invert the strict order of the two table outputs when a chosen
   input bit is set. The low and high guards toggle different pairs
   of rows in the four-bit result mask. */
static void guarded_order(clause *f) {
    for (int a = 0; a < 16; ++a) {
        for (int b = 0; b < 16; ++b) {
            for (int guard = 0; guard < 2; ++guard) {
                int answers = (~a & b) ^ (guard ? 12 : 10);
                for (int want = 0; want < 2; ++want) {
                    int n = 0;
                    for (int pair = 0; pair < 4; ++pair) {
                        f[n++] = forbid(pair + 4 * (1 - ((a >> pair) & 1)), 2);
                        f[n++] = forbid(pair + 4 * (1 - ((b >> pair) & 1)), 3);
                    }
                    for (int row = 0; row < 8; ++row) {
                        int x = row >> 1 & 1, y = row >> 2;
                        if (((row & 1) ? x >= y : x < y) == want) continue;
                        clause c = forbid(row, 3);
                        c.lit[0] += 2 * guard;
                        c.lit[1] += 2;
                        f[n++] = c;
                    }
                    int possible = want ? answers != 0 : answers != 15;
                    exercise(f, n, possible);
                    if (possible) {
                        const int *v = states[0].value;
                        int pair = v[0] + 2 * v[1];
                        check(v[2] == ((a >> pair) & 1) && v[3] == ((b >> pair) & 1) &&
                              ((v[2] < v[3]) ^ v[guard]) == want, "guarded order witness");
                    }
                }
            }
        }
    }
}

/* Require exactly one true bit among the high input bit and both
   table outputs, or its negation. The predicate admits three rows
   instead of four. Check its mask as odd parity minus unanimous votes. */
static void single_vote(clause *f) {
    for (int a = 0; a < 16; ++a) {
        for (int b = 0; b < 16; ++b) {
            int answers = (12 ^ a ^ b) & ~(12 & a & b);
            for (int want = 0; want < 2; ++want) {
                int n = 0;
                for (int pair = 0; pair < 4; ++pair) {
                    f[n++] = forbid(pair + 4 * (1 - ((a >> pair) & 1)), 2);
                    f[n++] = forbid(pair + 4 * (1 - ((b >> pair) & 1)), 3);
                }
                for (int row = 0; row < 8; ++row) {
                    int sum = (row & 1) + (row >> 1 & 1) + (row >> 2);
                    if ((sum == 1) == want) continue;
                    clause c = forbid(row, 3);
                    c.lit[0] += 2;
                    c.lit[1] += 2;
                    f[n++] = c;
                }
                int possible = want ? answers != 0 : answers != 15;
                exercise(f, n, possible);
                if (possible) {
                    const int *v = states[0].value;
                    int pair = v[0] + 2 * v[1];
                    check(v[2] == ((a >> pair) & 1) && v[3] == ((b >> pair) & 1) &&
                          (v[1] + v[2] + v[3] == 1) == want, "single vote witness");
                }
            }
        }
    }
}

/* Require the conjunction of both table outputs to equal the low
   input bit, or its inverse. The mask of low input bits is 1010.
   Intersecting the tables and XORing with that mask gives all rows
   where the two sides disagree. */
static void fixed_and(clause *f) {
    for (int a = 0; a < 16; ++a) {
        for (int b = 0; b < 16; ++b) {
            int different = (a & b) ^ 10;
            for (int flip = 0; flip < 2; ++flip) {
                int n = 0;
                for (int pair = 0; pair < 4; ++pair) {
                    f[n++] = forbid(pair + 4 * (1 - ((a >> pair) & 1)), 2);
                    f[n++] = forbid(pair + 4 * (1 - ((b >> pair) & 1)), 3);
                }
                for (int row = 0; row < 8; ++row) {
                    if (((row & 1) ^ flip) == (row >= 6)) continue;
                    clause c = forbid(row, 3);
                    c.lit[1] += 2; /* Compare x0 with x2 AND x3. */
                    f[n++] = c;
                }
                int possible = flip ? different != 0 : different != 15;
                exercise(f, n, possible);
                if (possible) {
                    const int *v = states[0].value;
                    int pair = v[0] + 2 * v[1];
                    check(v[2] == ((a >> pair) & 1) && v[3] == ((b >> pair) & 1) &&
                          (v[0] ^ flip) == (v[2] & v[3]), "fixed conjunction witness");
                }
            }
        }
    }
}

/* The high input bit is one in rows 2 and 3 of each two-input
   table. Compare that mask or its inverse to the union of outputs. */
static void fixed_or(clause *f) {
    for (int a = 0; a < 16; ++a) {
        for (int b = 0; b < 16; ++b) {
            for (int flip = 0; flip < 2; ++flip) {
                int n = 0;
                for (int pair = 0; pair < 4; ++pair) {
                    f[n++] = forbid(pair + 4 * (1 - ((a >> pair) & 1)), 2);
                    f[n++] = forbid(pair + 4 * (1 - ((b >> pair) & 1)), 3);
                }
                for (int row = 0; row < 8; ++row) {
                    if (((row & 1) ^ flip) == (row >= 2)) continue;
                    clause c = forbid(row, 3);
                    c.lit[0] += 2; /* Map the three bits to x1, x2, x3. */
                    c.lit[1] += 2;
                    f[n++] = c;
                }
                int possible = (a | b) != (flip ? 12 : 3);
                exercise(f, n, possible);
                if (possible) {
                    const int *v = states[0].value;
                    int pair = v[0] + 2 * v[1];
                    check(v[2] == ((a >> pair) & 1) && v[3] == ((b >> pair) & 1) &&
                          (v[1] ^ flip) == (v[2] | v[3]), "fixed disjunction witness");
                }
            }
        }
    }
}

/* Test implication between the two output columns. It agrees with
   x1 (or its inverse) somewhere unless every row differs. */
static void fixed_implication(clause *f) {
    for (int a = 0; a < 16; ++a) {
        for (int b = 0; b < 16; ++b) {
            for (int flip = 0; flip < 2; ++flip) {
                int n = 0;
                for (int pair = 0; pair < 4; ++pair) {
                    f[n++] = forbid(pair + 4 * (1 - ((a >> pair) & 1)), 2);
                    f[n++] = forbid(pair + 4 * (1 - ((b >> pair) & 1)), 3);
                }
                for (int row = 0; row < 8; ++row) {
                    int implies = !(row & 2) || (row & 4);
                    if (((row & 1) ^ flip) == implies) continue;
                    clause c = forbid(row, 3);
                    c.lit[0] += 2; /* Use x1, x2 and x3. */
                    c.lit[1] += 2;
                    f[n++] = c;
                }
                int possible = ((15 ^ a) | b) != (flip ? 12 : 3);
                exercise(f, n, possible);
                if (possible) {
                    const int *v = states[0].value;
                    int pair = v[0] + 2 * v[1];
                    check(v[2] == ((a >> pair) & 1) && v[3] == ((b >> pair) & 1) &&
                          (v[1] ^ flip) == (!v[2] || v[3]), "implication witness");
                }
            }
        }
    }
}

/* Feed a third table into the parity check. Its four-bit mask
   gives the carry, borrow or sum bit for every input pair. */
static void arithmetic_parity(clause *f, int mask) {
    for (int a = 0; a < 16; ++a) {
        for (int b = 0; b < 16; ++b) {
            for (int flip = 0; flip < 2; ++flip) {
                int n = 0;
                for (int pair = 0; pair < 4; ++pair) {
                    f[n++] = forbid(pair + 4 * (1 - ((a >> pair) & 1)), 2);
                    f[n++] = forbid(pair + 4 * (1 - ((b >> pair) & 1)), 3);
                    f[n++] = forbid(pair + 4 * (1 - ((mask >> pair) & 1)), 4);
                }
                for (int row = 0; row < 8; ++row) {
                    if (((row ^ (row >> 1) ^ (row >> 2)) & 1) == flip) continue;
                    clause c = forbid(row, 4);
                    c.lit[0] += 4; /* Test x2, x3 and x4. */
                    c.lit[1] += 4;
                    f[n++] = c;
                }
                int possible = (a ^ b ^ mask) != (flip ? 0 : 15);
                exercise(f, n, possible);
                if (possible) {
                    const int *v = states[0].value;
                    int pair = v[0] + 2 * v[1];
                    int bit = mask == 8 ? v[0] & v[1] :
                              mask == 4 ? (v[0] ^ 1) & v[1] :
                              mask == 2 ? v[0] & (v[1] ^ 1) :
                              mask == 9 ? v[0] == v[1] :
                              mask == 1 ? !(v[0] | v[1]) :
                              mask == 14 ? v[0] | v[1] :
                              mask == 7 ? !(v[0] & v[1]) : v[0] ^ v[1];
                    check(v[2] == ((a >> pair) & 1) && v[3] == ((b >> pair) & 1) &&
                          v[4] == bit && (v[2] ^ v[3] ^ v[4]) == flip,
                          "arithmetic parity witness");
                }
            }
        }
    }
}

int main(int argc, char **argv) {
    begin_cases(argc, argv);
    uint64_t seed = 7;
    clause *f = formulas[0];
    /* Differential test: enumerate all assignments on six variables. */
    for (int t = 0; t < 64; ++t) {
        int n = 12 + t % 32;
        for (int j = 0; j < n; ++j) {
            int *v = f[j].lit;
            do {
                for (int i = 0; i < 3; ++i) v[i] = random64(&seed) % 12;
            } while (v[0] / 2 == v[1] / 2 || v[0] / 2 == v[2] / 2 || v[1] / 2 == v[2] / 2);
        }
        int possible = 0;
        for (int m = 0; m < 64; ++m) {
            int v[6];
            for (int i = 0; i < 6; ++i) v[i] = (m >> i) & 1;
            int match = 1;
            for (int j = 0; j < n; ++j) match &= satisfied(v, f[j]);
            possible |= match;
        }
        exercise(f, n, possible);
    }
    /* Forbid seven assignments on the last three variables, then all
       eight on the first three. Reuse the solver across verdicts. */
    for (int omitted = 0; omitted <= 8; ++omitted) {
        int n = 0, base = omitted == 8 ? 0 : variables - 3;
        for (int mask = 0; mask < 8; ++mask) {
            if (mask == omitted) continue;
            for (int i = 0; i < 3; ++i) f[n].lit[i] = 2 * (base + i) + ((mask >> i) & 1);
            ++n;
        }
        exercise(f, n, omitted != 8);
    }
    const int widths[] = {4, 5, 7, 8, 31, 32, 63, 128, 199, variables};
    for (unsigned i = 0; i < sizeof widths / sizeof *widths; ++i)
        for (int rotation = 0; rotation < 3; ++rotation)
            for (int winner = 0; winner <= 4; ++winner)
                chain(f, widths[i], winner, rotation);
    for (int i = 0; i < 512; ++i) truth_table(f, 1 + i % 64, &seed);
    cube(f, 2);
    cube(f, variables - 1);
    overlap(f);
    triple(f);
    intersections(f);
    shared_bit(f);
    triangle(f);
    ring(f);
    tables(f);
    compose(f);
    feedback(f);
    parity(f);
    shifted(f);
    sliding(f);
    corners(f);
    spokes(f);
    edge_rows(f);
    bridge(f);
    conjunction(f);
    majority(f);
    selector(f);
    difference(f);
    parity_tables(f);
    compare_tables(f);
    guarded_order(f);
    single_vote(f);
    fixed_and(f);
    fixed_or(f);
    fixed_implication(f);
    arithmetic_parity(f, 8); /* carry */
    arithmetic_parity(f, 4); /* borrow */
    arithmetic_parity(f, 6); /* sum */
    arithmetic_parity(f, 2); /* borrow with the operands reversed */
    arithmetic_parity(f, 9); /* equal bits */
    arithmetic_parity(f, 1); /* both inputs clear */
    arithmetic_parity(f, 14); /* at least one bit set */
    arithmetic_parity(f, 7); /* no carry */
    finish_cases();
}
