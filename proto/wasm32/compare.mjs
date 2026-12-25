// Requires clang with wasm32, rustc with wasm32-unknown-unknown, rust-lld.
// Both baselines use the same section GC, entry points and linker flags.
import {execFileSync} from 'node:child_process';
import {mkdtempSync, readFileSync, rmSync, writeFileSync} from 'node:fs';
import {tmpdir} from 'node:os';
import {join} from 'node:path';
import {fileURLToPath} from 'node:url';
import {benchmarks, IV, K, suite} from './programs.mjs';
import {emit} from './emit.mjs';
import {check} from './cases.mjs';

const dir = fileURLToPath(new URL('.', import.meta.url));
const temp = mkdtempSync(join(tmpdir(), 'wasm32-'));
const run = (exe, ...args) => execFileSync(exe, args, {cwd: dir, encoding: 'utf8',
  env: {...process.env, WASM_TABLES: join(temp, 'tables.rs')}}).trim();

try {
  const sysroot = run('rustc', '--print', 'sysroot');
  const host = run('rustc', '-vV').match(/host: (.*)/)[1];
  const lld = join(sysroot, 'lib/rustlib', host, 'bin/rust-lld');
  const tables = Object.entries({K, IV});
  writeFileSync(join(temp, 'tables.h'), tables.map(([id, xs]) =>
    'static const u32 ' + id + '[] = {' + xs + '};').join('\n'));
  writeFileSync(join(temp, 'tables.rs'), tables.map(([id, xs]) =>
    'static ' + id + ': [u32;' + xs.length + '] = [' + xs + '];').join('\n'));
  const target = '--target=wasm32-unknown-unknown';
  run('clang', target, '-Oz', '-ffreestanding', '-ffunction-sections', '-fdata-sections',
      '-I', temp, '-c', 'baseline.c', '-o', join(temp, 'clang.o'));
  run('rustc', target, '--crate-type=lib', '--emit=obj', '-Copt-level=z', '-Cpanic=abort',
      '-Ccodegen-units=1', 'baseline.rs', '-o', join(temp, 'rustc.o'));
  for (const name of benchmarks) {
    const blade = emit(suite(name));
    await check(name, blade);
    const sizes = {name, blade: blade.length};
    for (const compiler of ['clang', 'rustc']) {
      const path = join(temp, compiler + '.wasm');
      run(lld, '-flavor', 'wasm', '--no-entry', '--strip-all', '--gc-sections',
          '--export=' + name, '--compress-relocations',
          join(temp, compiler + '.o'), '-o', path);
      const binary = readFileSync(path);
      await check(name, binary);
      sizes[compiler] = binary.length;
    }
    console.log(JSON.stringify(sizes));
  }
} finally {
  rmSync(temp, {recursive: true, force: true});
}
