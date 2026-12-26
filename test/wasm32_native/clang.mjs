// Freestanding adapters use the original reference computation, not the
// native input generators or checksum harness. Buffers are supplied by V8.
import {execFileSync, spawnSync} from 'node:child_process';
import {readFileSync} from 'node:fs';
import {join} from 'node:path';
import {dir, emit} from './harness.mjs';

const preamble = `
#include <stdint.h>
#include <stddef.h>
#include <wasm_simd128.h>
#define memcpy __builtin_memcpy
#define memset __builtin_memset
#define check(ok,msg) do { if (!(ok)) __builtin_trap(); } while (0)
static inline int neq(const char *a,const char *b,unsigned n) {
    for (unsigned i=0;i<n;++i) if (a[i]!=b[i]) return 1;
    return 0;
}
#define strncmp neq
#define memcmp neq
`;
export function clang(name) {
  const src = readFileSync(new URL('../../bench/ref_c/'+name+'.c',import.meta.url),'utf8');
  function part(first, last = 'void run(', ...edits) {
    const start = src.indexOf(first), end = src.indexOf(last,start);
    if (start < 0 || end < start) throw Error('reference structure changed: ' + name);
    let code = src.slice(start, end);
    for (const [pattern, replacement] of edits) {
      const adapted = code.replace(pattern, replacement);
      if (code === adapted) throw Error('missing adapter pattern: ' + pattern);
      code = adapted;
    }
    return code;
  }
  const limits = () => part('enum {', 'const struct workload');
  const entry = (args,body) => 'unsigned run('+args+') {\n'+body+'\n}\n';
  switch (name) {
    case 'quicksort':
      return preamble + part('static uint64_t median') +
        entry('uint64_t *p,unsigned n,void *out', 'sort(p,n); return 0;');
    case 'sha256':
      return preamble + part('static uint32_t ror') + entry('uint8_t *p,unsigned n,uint32_t *out',
        'sha256(out,p,n); for (unsigned i=0;i<8;++i) out[i]=__builtin_bswap32(out[i]); return 0;');
    case 'byte_scan':
      return preamble + part('void run(', 'uint64_t checksum', ['void run(void)',
        'unsigned run(uint8_t *source,unsigned size,uint8_t *flags)'], [/}\s*$/, 'return 0;\n}']);
    case 'sexpr_parse':
      return preamble + part('typedef struct','static node ast') +
        '\nstatic char *source; static node *ast; static unsigned size,cursor,used;\n' +
        part('static void skip', 'uint64_t checksum', ['void run(void) {',
          'unsigned run(char *in,unsigned n,node *out) { source=in; size=n; ast=out;'], [/}\s*$/, 'return used;\n}']);
    case 'btree_ops':
      return preamble + limits() + part('typedef struct','static node pool') +
        '\nstatic node *pool; static uint32_t root,used;\n' +
        part('static uint32_t alloc_node', 'void run(', ['sizeof pool / sizeof *pool', 'count / min + 3']) +
        entry('uint32_t *p,unsigned n,uint32_t *out',`
          pool=(node*)(out+n); used=0; root=alloc_node();
          for(unsigned i=0;i<n;++i) insert(*p++);
          for(unsigned i=0;i<n;++i) out[i]=lookup(*p++);
          for(unsigned i=0;i<n;++i) remove_key(*p++);
          return root;`);
    case 'simd_dot':
      return preamble + entry('float *p,unsigned n,float *q',`
        float *sums=p-32;
        for(unsigned i=0;i<n;i+=32) for(unsigned j=0;j<32;j+=4) {
            v128_t a=wasm_v128_load(p+i+j), b=wasm_v128_load(q+i+j);
            wasm_v128_store(sums+j,wasm_f32x4_add(wasm_v128_load(sums+j),wasm_f32x4_mul(a,b)));
        }
        float result=0;
        for(unsigned i=0;i<32;++i) result+=sums[i];
        unsigned bits; memcpy(&bits,&result,4); return bits;`);
    case 'sat_tiny':
      return preamble + limits() + part('typedef struct','static clause formulas') +
        part('static void assign') + entry('clause *p,unsigned n,int *out',`
          static solver s;
          for(unsigned i=0;i<n;++i) {
            *out++=solve(&s,p); p+=clauses;
            memcpy(out,s.value,sizeof s.value); out+=variables;
          }
          return 0;`);
    case 'mini_compile':
      return preamble + limits() + part('static unsigned reg') +
        entry('const char *p,unsigned n,uint8_t *out','return compile(p,out);');
    default: throw Error(name);
  }
}

function linker() {
  if (process.env.WASM_LD) return [process.env.WASM_LD];
  const probe = spawnSync('wasm-ld', ['--version']);
  if (probe.status === 0) return ['wasm-ld'];
  if (probe.error?.code !== 'ENOENT') throw probe.error ?? Error('wasm-ld --version failed');
  // Fall back to rust-lld only if wasm-ld is absent.
  const rust = (...args) => execFileSync('rustc', args, {encoding:'utf8'}).trim();
  const host = rust('-vV').match(/host: (.*)/)[1];
  return [join(rust('--print', 'sysroot'), 'lib', 'rustlib', host, 'bin', 'rust-lld'),
          '-flavor', 'wasm'];
}
const [ld, ...flags] = linker();
export function baseline(name, opt = 'Oz') {
  if (opt !== 'Oz' && opt !== 'O3') throw Error('invalid optimization: ' + opt);
  const obj = join(dir, name + '.' + opt + '.o');
  const dest = join(dir, name + '.' + opt + '.wasm');
  emit(process.env.CLANG || 'clang', ['--target=wasm32-unknown-unknown',
    '-' + opt, '-msimd128', '-mbulk-memory', '-ffreestanding', '-ffunction-sections',
    '-fdata-sections', '-x', 'c', '-c', '-'], obj, {input:clang(name)});
  return emit(ld, [...flags, '--no-entry', '--strip-all', '--gc-sections',
    '--compress-relocations', '--export-memory', '--export=run',
    '-z', 'stack-size=32768', obj], dest);
}
