"""Count pinned Rattle component sources from a local checkout, not the network.

Physical LOC (including comments and blanks) for selected components only.
Not an audited total trusted base or a claim of comparable language coverage.
Component selection follows rattle/docs/THREAT_MODEL.md and antt/README.md.
"""

import subprocess
import sys
from pathlib import PurePosixPath
from manifest import trusted_loc

# anthropics/rattle
REVISION = '3237c1496bb7566637d2bacf51c67d8c984d4e56'
PATHS = {
    'kernel_monitor': ('antt/kernels/judge/src/',),
    'source_mir': tuple('rattle/compiler/'+part+'/'
                        for part in ('syntax', 'resolve', 'typeck', 'lower')),
    'isa_linux': ('x86-model/x86/antt/X86/', 'x86-model/x86-user/antt/X86User/'),
    'composition': ('rattle/compiler/driver/',),
}


def measure(repo, prefixes):
    git = ['git', '-C', repo]
    listing = subprocess.check_output([*git, 'ls-tree', '-r', REVISION, *prefixes])
    ids = []
    for line in listing.splitlines():
        mode, _, oid, name = line.split(maxsplit=3)
        path = PurePosixPath(name.decode())
        suffix = {'rattle': '.rt', 'antt': '.rs', 'x86-model': '.antt'}[path.parts[0]]
        if mode not in (b'100644', b'100755') or path.suffix != suffix:
            continue
        if {'tests', 'Proofs', 'proofs'} & set(path.parts):
            continue
        if path.suffix == '.rt' and 'src' not in path.parts:
            continue
        ids.append(oid)
    if not ids:
        raise ValueError('missing component sources')
    data = subprocess.check_output([*git, 'cat-file', '--batch'], input=b'\n'.join(ids)+b'\n')
    pos = total = 0
    for oid in ids:
        end = data.index(b'\n', pos)
        actual, kind, size = data[pos:end].split()
        if actual != oid or kind != b'blob':
            raise ValueError('unexpected git object')
        pos = end+1
        total += len(data[pos:pos+int(size)].splitlines())
        pos += int(size)+1
    return len(ids), total


if __name__ == '__main__':
    print('stage blade_tcb_loc rattle_files rattle_selected_loc', REVISION)
    for stage, count in trusted_loc().items():
        print(stage, count, *measure(sys.argv[1], PATHS[stage]))
