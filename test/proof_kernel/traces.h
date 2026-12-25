#include "kernel.h"
// T20 cases 0, 70, 80, 90 in suite.c: exact unmodified signed solver records.
static const Circuit slice_vc={
    .n=6,.nh=5,.hyp={2,3,4,5,-6},
    .gate={[2]={3,0,1,0},{3,1,2,0},{3,2,3,-1},{3,3,4,0},{3,2,4,-1}}
};
static const int slice_p[]={2,5,-6,4,0,1,7,-6,6,5,5,4,4,0};
static const Circuit paths_vc={
    .n=4,.nt=6,.nh=3,.hyp={2,3,-4},
    .gate={[2]={4,1,3,0},{4,2,3,0},{4,5,6,0}},
    .term={[5]={2,1,4,0},{2,2,4,0}}
};
static const int paths_p[]={3,4,1,2,1,3,3,6,5,0,1,5,-4,4,3,3,2,2,0};
static const Circuit frame_vc={
    .n=3,.nt=6,.nh=2,.hyp={-2,-3},
    .gate={[2]={4,1,2,0},{4,4,6,0}},
    .term={[4]={1,1,1,0},{1,1,1,0},{0,3,5,2}}
};
static const int frame_p[]={3,3,2,6,-1,3,5,4,0,1,4,-3,3,-2,2,0};
static const Circuit copy_vc={
    .n=4,.nt=8,.nh=2,.hyp={-2,-4},
    .gate={[2]={4,1,3,0},{4,1,1,0},{4,5,8,0}},
    .term={[2]={1,1,1,0},[4]={1,3,3,0},{1,1,1,0},{2,1,1,0},{0,2,6,3},{0,4,7,2}}
};
static const int copy_p[]={3,3,0,1,4,0,3,4,2,7,1,2,8,-1,3,5,2,0,1,6,3,5,-4,3,-2,2,0};

typedef struct { const Circuit *vc; const int *data; size_t n; } Trace;
#define TRACE(name) {&name##_vc, name##_p, COUNT(name##_p)}
static const Trace traces[] = {TRACE(slice), TRACE(paths), TRACE(frame), TRACE(copy)};
#undef TRACE
