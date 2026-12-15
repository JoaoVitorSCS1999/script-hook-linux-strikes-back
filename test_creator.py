"""Run both native tests in scratch directories. Never load the game or edit installed files."""
import hashlib
import os
import subprocess
import sys
import tempfile
from pathlib import Path

mh = Path(os.environ.get('MINHOOK_DIR', '../minhook'))
hooks = [mh / 'src' / (name+'.c') for name in ('buffer', 'hook', 'trampoline', 'hde/hde64')]
image = Path(sys.argv[1]).read_bytes()
if hashlib.sha256(image).hexdigest() != '54b90b2460c7446f39c11821589d981231189fa53737f5cacfa565067e278366':
    sys.exit('Expected the patched 1.0.1 DLL with class reservation')
for test in ('test_folders', 'test_creator'):
    with tempfile.TemporaryDirectory() as tmp:
        root = Path(tmp)
        exe = root / (test + '.exe')
        subprocess.run(['x86_64-w64-mingw32-gcc', '-O2', test+'.c', 'pad/glyphs.c', '-I', mh/'include', *hooks,
                        '-o', exe, '-ldxguid', '-lgdi32'], check=True)
        data = bytearray(image)
        if test == 'test_creator':
            # Test fixture from CharacterCustomizer/tests/compare.py. Keep the CRT
            # constructors/destructors, disable the DLL's game-specific worker.
            data[0x1d770:0x1d776] = bytes.fromhex('b801000000c3')
            # Stop just after the native class menu loop, before gameplay begins.
            data[0x1a19f - 0xc00] = 0xcc
            # Menu refresh calls the absent game renderer.
            data[0xb880 - 0xc00] = 0xc3
            (root / 'ScriptHookLSWSS.otf').write_bytes(Path(sys.argv[2]).read_bytes())
        (root / 'CharacterCustomizer.dll').write_bytes(data)
        subprocess.run(['wine', exe], cwd=root, check=True, timeout=40)
