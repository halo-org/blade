# A one-use vault request

The vault borrows a secret key and consumes a nonce to check whether both
buffers contain a nonzero byte. A policy handler can refuse the request
before it consumes a nonce. Both paths wipe the key. The program uses no
heap and returns zero if the accepted request, the refusal and both wipes
behave as expected.

The fixed inputs make this a lifetime and information-flow example, not
a way to generate keys, authenticate data or allocate unique nonces.

## Run it

From the repository root after bootstrap:

```sh
file=examples/crypto_vault/main.blade
build/blade prove "$file"
build/blade audit --strict --nonfunc "$file"
build/blade cost "$file"
build/blade test --nonfunc "$file"
build/blade build --nonfunc "$file" -o build/vault
build/blade verify build/vault
build/vault
```

Run `python3 -B examples/crypto_vault/check.py` to repeat the checks with
both compiler tiers. The script checks five compile-time rejections. It
also removes the wipe count from the result check and requires the proof
to fail. Finally it leaves one byte untouched and requires the program to
return an error.

## What the checks establish

- `SecretKey` and `Nonce` are sealed, linear records. `use-once` takes a
  read loan on the key and takes ownership of the nonce. That particular
  nonce cannot be used again. Linearity does not stop a program from
  constructing another nonce with the same contents.
- `ready` scans all `KeyLen` bytes before releasing a single presence bit
  with `declassify`. The audit locates this release. The executable verifier
  checks constant-time control flow and addressing in the marked code.
- `request` registers cleanup before invoking the policy. Its `defer` block
  passes a mutable loan of the original key to `wipe-key`. It reads back the
  buffer, consumes the owner, and counts a wipe only if every byte was zero.
  An escaping refusal runs the same cleanup. The wipe covers that storage,
  not registers, earlier inputs or unrelated copies.
- `nonce-present` has a linear step bound in the input length. The compiler
  substitutes `NonceLen` at the call. The entry point has a 512-byte stack
  limit, a zero-byte heap limit and an 8192-step limit.
- The postconditions cover the result check and the exit code range. The
  inline tests exercise acceptance, refusal and blank inputs. The negative
  tests check a second use of a moved key, missing cleanup, nonce reuse,
  branching on a secret and a step bound that is too small.
