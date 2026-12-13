"""Patch ScriptHookLSWSS.dll for Proton:
1. the D3D11 dummy swap chain gets its own hidden window (not the foreground window);
2. the overlay render target is rebuilt every frame (the old one went stale after resizes / alt-tab);
3. the black full-screen fade the mods ask for is not drawn (its timing and state stay).
"""
import struct, subprocess, sys, tempfile, pathlib
src, dst = sys.argv[1], sys.argv[2]
d = bytearray(open(src, 'rb').read())
BASE, CALL, IAT_FG = 0x180000000, 0x180042ee4, 0x18004c440
IAT_GMH, IAT_GPA = 0x18004c120, 0x18004c0a8
pe = struct.unpack_from('<I', d, 0x3c)[0]
sec = pe + 24 + struct.unpack_from('<H', d, pe + 20)[0]
assert d[sec:sec + 5] == b'.text'
vsize, va, rsize, raw = struct.unpack_from('<IIII', d, sec + 8)
cave = (va + vsize + 15) & ~15
off = lambda rva: rva - va + raw
asm = f'''.intel_syntax noprefix
.globl _start
_start:
    sub rsp, 0x68
    lea rcx, [rip + user32]
    call qword ptr [rip + IAT_GMH]
    mov rcx, rax
    lea rdx, [rip + fname]
    call qword ptr [rip + IAT_GPA]
    xor ecx, ecx
    lea rdx, [rip + cls]
    lea r8, [rip + title]
    xor r9d, r9d
    mov qword ptr [rsp+0x20], 0
    mov qword ptr [rsp+0x28], 0
    mov qword ptr [rsp+0x30], 8
    mov qword ptr [rsp+0x38], 8
    mov qword ptr [rsp+0x40], 0
    mov qword ptr [rsp+0x48], 0
    mov qword ptr [rsp+0x50], 0
    mov qword ptr [rsp+0x58], 0
    call rax
    add rsp, 0x68
    ret
user32: .asciz "user32.dll"
fname: .asciz "CreateWindowExA"
cls: .asciz "STATIC"
title: .asciz ""
'''
with tempfile.TemporaryDirectory() as t:
    t = pathlib.Path(t)
    (t / 'c.s').write_text(asm)
    subprocess.run(['as', '-o', t / 'c.o', t / 'c.s'], check=True)
    subprocess.run(['ld', f'-Ttext={BASE + cave:#x}', f'--defsym=IAT_GMH={IAT_GMH:#x}',
                    f'--defsym=IAT_GPA={IAT_GPA:#x}', '-o', t / 'c.elf', t / 'c.o'], check=True)
    subprocess.run(['objcopy', '-O', 'binary', '-j', '.text', t / 'c.elf', t / 'c.bin'], check=True)
    code = (t / 'c.bin').read_bytes()
assert cave + len(code) <= va + rsize, 'no room'
assert not any(d[off(cave):off(cave) + len(code)]), 'cave not empty'
at = off(CALL - BASE)
old = b'\xff\x15' + struct.pack('<i', IAT_FG - (CALL + 6))
assert bytes(d[at:at + 6]) == old, 'unexpected bytes at call site (different DLL version?)'
d[at:at + 6] = b'\xe8' + struct.pack('<i', cave - (CALL - BASE) - 5) + b'\x90'
d[off(cave):off(cave) + len(code)] = code
struct.pack_into('<I', d, sec + 8, cave + len(code) - va)

# Patch 2: at this point of the Present hook rsi = the swap chain. Replace the OMSetRenderTargets call.
SITE, END = 0x180042a01, 0x180042a1f
RTV, CTX, DEV, IID_TEX = 0x18005d090, 0x18005d098, 0x18005d0b8, 0x180051f58
def rel(a):  # bytes of the original call site, to refuse another DLL version
    return bytes(d[off(a - BASE):off(a - BASE) + 3])
assert rel(SITE) == b'\x48\x8b\x0d' and bytes(d[off(END - 6 - BASE):off(END - BASE)]) == bytes.fromhex('ff9008010000'), 'unexpected bytes'
release = """
    mov rcx, qword ptr [rip + RTV]
    test rcx, rcx
    jz {0}f
    mov rax, qword ptr [rcx]
    call qword ptr [rax+0x10]
    mov qword ptr [rip + RTV], 0
{0}:
"""
frame = ('.intel_syntax noprefix\n.globl _start\n_start:\n    sub rsp, 0x38\n' + release.format(1) + """
    mov qword ptr [rsp+0x20], 0
    mov rcx, rsi
    xor edx, edx
    lea r8, [rip + IID]
    lea r9, [rsp+0x20]
    mov rax, qword ptr [rcx]
    call qword ptr [rax+0x48]
    test eax, eax
    js 9f
    mov rcx, qword ptr [rip + DEV]
    mov rdx, qword ptr [rsp+0x20]
    xor r8d, r8d
    lea r9, [rip + RTV]
    mov rax, qword ptr [rcx]
    call qword ptr [rax+0x48]
    mov rcx, qword ptr [rsp+0x20]
    mov rax, qword ptr [rcx]
    call qword ptr [rax+0x10]
    mov rcx, qword ptr [rip + CTX]
    mov rax, qword ptr [rcx]
    mov edx, 1
    lea r8, [rip + RTV]
    xor r9d, r9d
    call qword ptr [rax+0x108]
""" + release.format(2) + """
9:  add rsp, 0x38
    ret
""")
cave2 = (cave + len(code) + 15) & ~15
with tempfile.TemporaryDirectory() as t:
    t = pathlib.Path(t)
    (t / 'f.s').write_text(frame)
    subprocess.run(['as', '-o', t / 'f.o', t / 'f.s'], check=True)
    subprocess.run(['ld', f'-Ttext={BASE + cave2:#x}', f'--defsym=RTV={RTV:#x}', f'--defsym=CTX={CTX:#x}',
                    f'--defsym=DEV={DEV:#x}', f'--defsym=IID={IID_TEX:#x}', '-o', t / 'f.elf', t / 'f.o'], check=True)
    subprocess.run(['objcopy', '-O', 'binary', '-j', '.text', t / 'f.elf', t / 'f.bin'], check=True)
    code2 = (t / 'f.bin').read_bytes()
assert cave2 + len(code2) <= va + rsize, f'no room ({len(code2)} bytes)'
assert not any(d[off(cave2):off(cave2) + len(code2)]), 'cave not empty'
d[off(cave2):off(cave2) + len(code2)] = code2
call = b'\xe8' + struct.pack('<i', cave2 - (SITE - BASE) - 5)
d[off(SITE - BASE):off(END - BASE)] = call + b'\x90' * (END - SITE - 5)
struct.pack_into('<I', d, sec + 8, cave2 + len(code2) - va)
fade = off(0x1800428f1 - BASE)
assert bytes(d[fade:fade + 5]) == bytes.fromhex('e8da2dfeff'), 'unexpected bytes at the fade draw'
d[fade:fade + 5] = b'\x90' * 5
open(dst, 'wb').write(d)
print(f'frame cave rva {cave2:#x}, {len(code2)} bytes')
