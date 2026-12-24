# Blade

Blade is a zero-dependency, formally verified systems programming language and self-hosting compiler targeting x86-64 Linux.

## Goals

- Formal verification is a hard gate in both development and release builds. Verified code proves memory safety, panic freedom, declared resource bounds, and declared specifications.
- Specifications are concise and human-auditable. Implementations and proofs optimize for runtime performance, minimal binary size, and fast compilation.
- Static bounds and explicit capabilities are the default. Dynamic allocation and effects are explicit.
- The toolchain has zero external dependencies and bootstraps from a minimal auditable hex seed through a tiny Lisp runtime to the self-hosted compiler.

## Repository layout

- `seed/`: Raw x86-64 Linux hex bootstrap seed and minimal assembler.
- `lisp/`: Minimal Lisp runtime built from `seed/`.
- `boot/`: Bootstrap Blade compiler written in the minimal Lisp runtime.
- `grammar/`: Unambiguous formal grammar specification for Blade.
- `src/`: Self-hosted, verified Blade compiler.
- `test/`: Bootstrap verification, property tests, deterministic simulation, and hardware differential tests.
- `bench/`: Reproducible compilation and runtime benchmarks.

## Status

Blade is under active development. Build and verification commands will be documented here as each bootstrap stage lands.
