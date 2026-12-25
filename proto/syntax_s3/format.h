static void format(FILE *out, const Source *src) {
    int indent = 0, brackets = 0, parens = 0;
    unsigned last = 0;
    char prev = 0;
    for (size_t i = 0; i < src->used; ++i) {
        Node node = src->tree[i];
        if (node.tag >= START) continue;
        const unsigned char *text = src->text + node.pos;
        char c = *text;
        if (c == '}') --indent;
        int continuation = node.tag == T_invariant || node.tag == T_decreases;
        if (continuation || c == '}' || prev == '{' ||
            (prev == '}' && node.tag != T_else) ||
            (prev == ';' && !brackets) || (prev == ',' && !parens)) {
            fputc('\n', out);
            for (int j = 0; j < indent + continuation; ++j) fputs("    ", out);
        } else if (prev && !strchr("(.[@~!", prev) && !strchr("),.:;]", c) &&
                   !(c == '(' && (last == T_ID || last == T_uses || last == T_rev ||
                                  last == T_bounds || prev == ')' || prev == ']')) &&
                   !(c == '[' && (last == T_ID || last == T_simd || prev == ')' || prev == ']'))) {
            fputc(' ', out);
        }
        fwrite(text, 1, node.size, out);
        if (c == '{') ++indent;
        brackets += (c == '[') - (c == ']');
        parens += (c == '(') - (c == ')');
        prev = node.size == 1 ? c : ' ';
        last = node.tag;
    }
    fputc('\n', out);
}

static void audit(FILE *out, const Source *src) {
    size_t item = 0;
    for (size_t i = 0; i < src->used; ++i) {
        unsigned tag = src->tree[i].tag;
        if (tag == N_item) item = i;
        size_t begin = item, end;
        if (tag == N_contract) {
            end = i - 1; // signature up to the opening brace
        } else if (tag == N_predicate || tag == T_require || tag == T_ensure) {
            if (tag != N_predicate) {
                begin = i;
                fputs("    ", out);
            }
            // A named predicate is one subtree; a clause is keyword, expr, ';'.
            unsigned pending = tag == N_predicate ? 1 : 3;
            for (end = i; pending; ++end) {
                --pending;
                if (src->tree[end].tag >= START) pending += src->tree[end].size;
            }
        } else continue;
        Source view = {.tree = src->tree + begin, .text = src->text, .used = end-begin};
        format(out, &view);
    }
}
