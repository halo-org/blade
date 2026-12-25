#include "stream.h"

int main(void) {
    static Certificate c;
    Problem p;
    for (int id = 0; id < 40; ++id) {
        example(&p, id);
        if (!certificate(stdin, &c, false) || !replay(&p, &c) ||
            c.conclusion.verdict != (id < 30 ? UNSAT : SAT)) {
            fprintf(stderr,"rejected certificate %d\n", id);
            return 1;
        }
    }
    if (getchar() != EOF || ferror(stdin)) return 1;
    puts("independent replay: 30 proofs and 10 countermodels");
    return 0;
}
