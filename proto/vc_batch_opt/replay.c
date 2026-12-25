/* No solver or solver checker linked: rebuild statements from the
 * requested program revision, then pass each proof to the main kernel. */
#include "bundle.h"
#include <stdio.h>
#include <stdlib.h>

static Bundle bundle;
static Program source;

int main(int argc, char **argv) {
    if (argc != 2 || (strcmp(argv[1], "base") && strcmp(argv[1], "edited"))) return 2;
    generate(&source, !strcmp(argv[1], "edited") ? 5 : 0);
    size_t n = fread(&bundle,1,sizeof bundle,stdin);
    if (fgetc(stdin) != EOF || ferror(stdin) || n < offsetof(Bundle,word)
        || bundle.magic != MAGIC || bundle.count != TOTAL || bundle.offset[0]
        || bundle.offset[TOTAL] > WORDS || n != bytes(&bundle)) return 1;
    for (unsigned j = 0; j < FUNCTIONS; ++j)
        if (!same(bundle.key[j], function_key(&source,j))) return 1;
    for (unsigned i = 0; i < TOTAL; ++i)
        if (!replay_one(&source,&bundle,i)) return 1;
    printf("independent_kernel_replay=%d/%d revision=%s\n", TOTAL,TOTAL,argv[1]);
    return 0;
}
