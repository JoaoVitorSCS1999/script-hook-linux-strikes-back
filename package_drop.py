"""Compile differences from the existing patchers. Only changed bytes enter the ZIP."""
import hashlib
from pathlib import Path
import subprocess
import sys
import tempfile
import zipfile

from patch import TARGETS, PLUGIN


def literals(data):
    return ''.join(f'\\x{b:02x}' for b in data)


def generate(root, tmp):
    rows = []
    for name, script in TARGETS.items():
        filename = Path(name).name
        pattern = 'ScripHook */ScripHook' if '/' not in name else Path(name).stem + ' *'
        src, = root.glob(pattern + '/' + filename)
        dst = tmp / filename
        subprocess.run([sys.executable, script, src, dst], check=True)
        before, after = src.read_bytes(), dst.read_bytes()
        if before == after or len(before) != len(after):
            raise ValueError(name)
        edits = ''.join(f'{{{i},{y}}},' for i, (x, y) in enumerate(zip(before, after)) if x != y)
        hashes = [literals(hashlib.sha256(data).digest()) for data in (before, after)]
        rows.append(f'{{L"{name}",{len(before)},"{hashes[0]}","{hashes[1]}",'
                    f'(const Edit[]){{{edits}}},{edits.count("{")}}},')
    (tmp / 'changes.inc').write_text('\n'.join(rows))


if __name__ == '__main__':
    with tempfile.TemporaryDirectory() as folder:
        tmp = Path(folder)
        generate(Path('..'), tmp)
        dll = tmp / 'dinput8.dll'
        subprocess.run(['x86_64-w64-mingw32-gcc', '-shared', '-O2', '-Wall', '-Werror',
                        '-s', '-I', tmp, 'drop.c', '-o', dll, '-lbcrypt'], check=True)
        with zipfile.ZipFile('dist/linux-strikes-back-drop.zip', 'w', zipfile.ZIP_DEFLATED) as z:
            z.write(dll, dll.name)
            for plugin in PLUGIN:
                z.write(Path('dist/plugins') / plugin, 'scripts/' + plugin)
            z.write('INSTALL.txt')
            z.write('dist/MinHook-LICENSE.txt', 'MinHook-LICENSE.txt')
