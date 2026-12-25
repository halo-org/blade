/* ref_c/prepare, run and checksum are unchanged. Evaluate S1 into separate
   storage; compare the observable state, not just the 64-bit checksums. */
#define SAME(ref,actual) check(!memcmp((ref),(actual),sizeof(ref)), #ref " differs")

int main(void) {
    prepare();
    run();
    check(checksum() == workload.expected, "C reference failed");
    check(SPEC_RESULT == workload.expected, "S1 spec disagrees with ref_c");
    u64 actual;
#if defined(TEST_quicksort)
    static u64 sorted[count];
    actual = s1_benchmark(sorted);
    SAME(data, sorted);
#elif defined(TEST_byte_scan)
    static u8 output[size];
    static u8 input[size];
    s1_prepare(input);
    SAME(source, input);
    actual = s1_benchmark(input, output);
    SAME(flags, output);
    for (unsigned i = 0; i < 256; ++i) {
        u8 mask = (i == 32 || (i >= 9 && i <= 13)) | (i == 34 ? 8 : 0);
        if (i && strchr("()[]{}", i)) mask |= 2;
        if (i && strchr(",:;", i)) mask |= 4;
        check(s1_classify(i) == mask, "delimiter mask");
    }
#elif defined(TEST_sha256)
    static u8 cyclic[size];
    u32 result[8];
    actual = s1_benchmark(cyclic, result);
    SAME(input, cyclic);
    SAME(digest, result);
#elif defined(TEST_sexpr_parse)
    static Node nodes[size+1];
    Reader reader;
    static u8 input[size];
    s1_prepare(input);
    SAME(source, input);
    actual = s1_benchmark(input, nodes, &reader);
    check(used == reader.used && cursor == reader.cursor, "reader state");
    SAME(ast, nodes);
#elif defined(TEST_btree_ops)
    static Node arena[count/min+3];
    static u32 ins[count], query[count], del[count], out[count];
    Tree t;
    actual = s1_benchmark(&t, arena, ins, query, del, out);
    check(t.root == root && t.used == used, "B-tree arena state");
    SAME(inserts, ins);
    SAME(queries, query);
    SAME(removes, del);
    SAME(found, out);
    SAME(pool, arena);
#elif defined(TEST_simd_dot)
    static f32 x[count], y[count];
    actual = s1_benchmark(x, y);
    SAME(a, x);
    SAME(b, y);
    check(actual == bits32(result), "f32 dot reduction");
#elif defined(TEST_sat_tiny)
    static i32 input[instances*clauses*3], verdict[instances];
    static Solver solved[instances];
    _Static_assert(sizeof formulas == sizeof input, "packed formulas");
    s1_prepare(input);
    SAME(formulas, input);
    actual = s1_benchmark(input, solved, verdict);
    SAME(sat, verdict);
    SAME(states, solved);
#elif defined(TEST_mini_compile)
    static u8 bytes[lines*6];
    static u8 input[sizeof source];
    s1_prepare(input);
    SAME(source, input);
    actual = s1_benchmark(input, bytes);
    SAME(code, bytes);
#else
#error no reference harness
#endif
    check(actual == workload.expected, "S1 checksum differs");
    printf("%016" PRIx64 "\n", actual);
}
