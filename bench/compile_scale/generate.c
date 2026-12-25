#include "scale.h"

/* Independent scalar oracle. Some filters update the input buffer, so an
   earlier miscompile can also affect every subsequent consumer. */
int generate(unsigned n, const char *src, const char *oracle) {
    if (n<6 || n>FUNCTIONS) return 0;
    FILE *out=fopen(src,"w"), *ref=fopen(oracle,"wb");
    if (!out || !ref) {
        if (out) fclose(out);
        if (ref) fclose(ref);
        return 0;
    }
    int failed=0;
    uint32_t data[SAMPLES];
    for (unsigned i=0; i<SAMPLES; ++i) data[i]=sample(i);
    fputs("(module FilterBank\n  (export)\n  (import)\n"
          "  (struct Control (layout 8 4)\n    (gain u32 0)\n    (offset u32 4))\n",out);
    /* Six initial read-only probes have one fewer statement, offsetting
       the six module header lines: exactly 25*n canonical source lines. */
    for (unsigned k=0; k<n; ++k) {
        uint32_t seed=sample(k+1024), width=16+seed%113;
        uint32_t clip=(1u<<(6+seed%11))-1, low=seed%255+1;
        uint32_t mask=(1u<<(8+(seed>>8)%9))-1;
        int store=k>=6 && k%3, extra=k>=6 && !store;
        int multiply=(seed & 4)!=0;
        fprintf(out,
            "  (fn channel%05u (params (samples (array u32 %u)) (cfg (ref Control))) u32\n"
            "    (uses (%s samples) (read cfg))\n"
            "    (bounds (stack 128) (heap 0) (steps 8192))\n"
            "    (spec\n"
            "      (requires (<= (field cfg gain) 63) (<= (field cfg offset) 1023))\n"
            "      (ensures (<= result %u)))\n"
            "    (body\n"
            "      (let scale (field cfg gain))\n"
            "      (let bias (field cfg offset))\n"
            "      (var sum u32 0)\n"
            "      (for i 0 %u\n"
            "        (invariant (<= i %u))\n"
            "        (decreases (- %u i))\n"
            "        (body\n"
            "          (let raw (at samples i))\n"
            "          (let lane (& raw %u))\n"
            "          (let product (%c lane scale))\n"
            "          (let shifted (+ product bias))\n"
            "          (let phase (& i %u))\n"
            "          (let weighted (+ shifted phase))\n"
            "          (let mixed (^ weighted %u))\n",
            k,width,store?"write":"read",width*mask,width,width,width,
            clip,multiply?'*':'+',low,seed);
        if (extra) fputs("          (let folded (^ mixed lane))\n",out);
        fprintf(out,"          (let pixel (& %s %u))\n",extra?"folded":"mixed",mask);
        if (store) fputs("          (put samples i pixel)\n",out);
        fprintf(out,"          (set! sum (+ sum pixel))))\n      (return sum)))%s\n",k+1==n?")":"");
        uint32_t sum=0;
        for (unsigned i=0; i<width; ++i) {
            uint32_t lane=data[i]&clip;
            uint32_t value=(multiply ? lane*GAIN : lane+GAIN)+OFFSET+(i&low);
            value=(value ^ seed ^ (extra ? lane : 0)) & mask;
            if (store) data[i]=value;
            sum+=value;
        }
        if (fwrite(&sum,sizeof sum,1,ref)!=1) { failed=1; break; }
    }
    if (ferror(out) || ferror(ref)) failed=1;
    if (fclose(out)) failed=1;
    if (fclose(ref)) failed=1;
    return !failed;
}
