"""Print the scope and exact artifacts of a checked conditional theorem."""

import json
from pathlib import Path

TCB = {'kernel_monitor': 'kernel.py', 'source_mir': 'language.py',
       'isa_linux': 'machine.py', 'composition': 'theorem.py'}

AXIOMS = {
    'foundations': 'Finite tables denote total functions by extensional equality; '
                   'ordinary induction over finite traces and exact integer arithmetic.',
    'checker_host': 'The listed trusted files implement the stated semantics. '
                    'Python 3 builtins, collections.namedtuple, struct.iter_unpack, '
                    'struct.pack and itertools.product execute correctly, with sufficient '
                    'resources and no mutation, import substitution or untrusted plugins.',
    'isa': 'The modeled x86-64 instructions have their specified sequential effects '
           'on zero-extended registers, flags and little-endian stack words. No CPU '
           'faults, asynchronous interference, debugger or external memory writes.',
    'linux': 'Successful static ELF64 load maps the single RX segment at 0x400000 '
             'and enters at 0x400078. [rsp] is argc; stack_bytes below rsp are '
             'writable and disjoint from code. Linux syscall 60 exits with dil, '
             'without interception, signals or resource failure.',
    'identity': 'The trusted checker actually running matches its listed source. '
                'The intended input is exactly the supplied prefix AST; the bytes '
                'loaded for execution are exactly the checked image, not a rebuilt '
                'or substituted artifact. No trust in the compiler or a digest.',
}


def trusted_loc():
    root = Path(__file__).resolve().parent
    return {stage: len((root / name).read_bytes().splitlines()) for stage, name in TCB.items()}


def manifest(theorem):
    return {
        'claim': 'For every x=0..255, running image with argc=x+1 exits with exits[x].',
        'axioms': AXIOMS,
        'trusted_files': TCB,
        'trusted_physical_lines': trusted_loc(),
        'excluded': 'Producer, Horn program, proof, mappings, benchmark and this report. '
                    'Host implementation is an assumption, not included in project LOC.',
        'checked': ['Horn rule induction invariant', 'typed AST to MIR node witnesses',
                    'MIR stack to x86 block simulation'],
        'ast_hex': theorem.ast.hex(),
        'image_hex': theorem.image.hex(),
        'exits_hex': theorem.exits.hex(),
        'stack_bytes': theorem.stack_bytes,
    }


if __name__ == '__main__':
    import argparse
    from producer import SAMPLE, compile_ast
    from theorem import check

    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--ast', type=bytes.fromhex, default=SAMPLE, help='prefix AST in hex')
    parser.add_argument('--out', type=Path, help='create this ELF after checking')
    args = parser.parse_args()
    theorem = check(*compile_ast(args.ast))
    if args.out:
        with args.out.open('xb') as executable:
            executable.write(theorem.image)
        args.out.chmod(0o500)
    print(json.dumps(manifest(theorem), indent=2))
