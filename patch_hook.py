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

# ---------------------------------------------------------------------------------------------
# Patches 4..8 live in a new section, ".shpatch" (the .text padding is almost used up).
#  4. GameMainThreadCallFunc: a FIFO ring with a spin lock, drained completely (the calls queued when
#     the frame starts) every frame. The original was a LIFO vector without a lock, one call per frame.
#  5. Unload (INSERT): the queued calls, ImGui menus, rectangles and texts are dropped BEFORE the
#     scripts' DLLs are freed (they pointed into the freed code).
#  6. After the API is resolved, every function slot that is empty or outside the game image points to
#     a stub that returns 0 and is written to ScriptHookLSWSS.log ("unres slot xxx").
#  7. INSERT only counts when the game's window has the focus.
#  8. Optional (env SHL_ADDTOPARTY_P6=1): AddToParty passes p6=1 like the game does. Not tested in game.
# ---------------------------------------------------------------------------------------------
import os
sec_tab = sec + 8 * 40                     # the 9th section header (checked empty below)
nsec = struct.unpack_from('<H', d, pe + 6)[0]
assert nsec == 8 and not any(d[sec_tab:sec_tab + 40]), 'unexpected section table'
opt = pe + 24
size_of_image = struct.unpack_from('<I', d, opt + 56)[0]
file_align = struct.unpack_from('<I', d, opt + 36)[0]
sec_align = struct.unpack_from('<I', d, opt + 32)[0]
new_va = (size_of_image + sec_align - 1) & ~(sec_align - 1)
new_raw = (len(d) + file_align - 1) & ~(file_align - 1)

def at_text(a, n):
    o = off(a - BASE)
    return bytes(d[o:o + n])
# Every original byte sequence is checked: another DLL version is refused.
assert at_text(0x18003a760, 5) == bytes.fromhex('48894c2408'), 'GameMainThreadCallFunc differs'

assert at_text(0x18003eb10, 9) == bytes.fromhex('4053' '4883ec20' '488bd9'), 'queue drain differs'
assert at_text(0x18004317e, 8) == bytes.fromhex('33c9ff156a920000'), 'unload site differs'
assert at_text(0x180043159, 6) == bytes.fromhex('ff1589920000'), 'key poll site differs'
assert at_text(0x180038ecb, 6) == bytes.fromhex('ff15ef310100'), 'script loader differs'
assert at_text(0x18004314e, 5) == bytes.fromhex('e81d9affff'), 'resolver call differs'
assert at_text(0x18003c9d6, 9) == bytes.fromhex('450fb6c9' '4889442428'), 'AddToParty differs'

NAMES = {
 'ceb8': 'thread stack start 1 (SpawnCharacter)', 'cec0': 'thread stack start 2 (SpawnCharacter)',
 'cec8': 'thread stack start 3 (SpawnCharacter)', 'ced0': 'thread stack start 4 (SpawnCharacter)',
 'ced8': 'VisibilityComponent Set Visible', 'cee0': 'FindComponentByTypeName',
 'cee8': 'FindComponentByTypeNameRecursive', 'cef0': 'apiComponent SetParent', 'cef8': 'SetNoSerialise',
 'cf00': 'apiComponent IsActive', 'cf08': 'apiComponent Enable', 'cf10': 'apiComponent Delete',
 'cf18': 'FindCreateComponent', 'cf20': 'apiComponent Disable', 'cf28': 'AddToParty', 'cf38': 'GetNuThread',
 'cf48': 'EntityPlayAnim helper 1', 'cf50': 'EntityStopAnim', 'cf58': 'GetAnimNodeIdFromString',
 'cf68': 'EntityPlayAnim helper 2', 'cf70': 'EntityPlayAnim request', 'cf78': 'RequestChangeIdentityTo',
 'cf80': 'GetChangeIdentitySystemFromWorld', 'cf88': 'thread stack finish 1 (SpawnCharacter)',
 'cf90': 'thread stack finish 2 (SpawnCharacter)', 'cf98': 'thread stack finish 3 (SpawnCharacter)',
 'cfa0': 'thread stack finish 4 (SpawnCharacter)', 'cfc0': 'PlayTaggedSFX', 'cfe8': 'GetLocalMatrix',
 'cff0': 'GetRotation', 'cff8': 'SetRotation', 'd000': 'SetPosition', 'd008': 'SetName', 'd010': 'GetWorld',
 'd018': 'FindChildEntity', 'd020': 'Clone', 'd028': 'resource function 1 (LoadResourcePath)',
 'd030': 'CreateResourceHandle', 'd038': 'resource function 2 (LoadResourcePath)',
 'd040': 'RespawnController OnLeave', 'd048': 'RespawnController PlayAnim'}
CALLED = list(NAMES)
slots = '\n'.join(f'    .long 0x5{x}, name_{x} - slot_list' for x in CALLED)
names = '\n'.join(f'name_{x}: .asciz "{n}"' for x, n in NAMES.items())
SYM = dict(
    IAT_GMH=0x18004c120, IAT_GPA=0x18004c0a8, IAT_FG=0x18004c440, IAT_GAKS=0x18004c3e8, IAT_BEEP=0x18004c3f0,
    IAT_LOADLIB=0x18004c0c0, RELOADKEY=0x18005c048,
    F_SPAWN=0x18003e420, F_RESOLVE=0x18003cb70, TRAMP=0x18005d060,
    MENU_B=0x18005d150, MENU_E=0x18005d158, RECT_B=0x18005d120, RECT_E=0x18005d128,
    TEXT_B=0x18005d180, TEXT_E=0x18005d188, VEC_B=0x18005d168, VEC_E=0x18005d170, NEWVA=new_va)
asm5 = f"""
.intel_syntax noprefix
.globl _start
.macro ACQ
    lea r8, [rip + LOCK]
9990:
    mov eax, 1
    xchg eax, dword ptr [r8]
    test eax, eax
    jz 9991f
    pause
    jmp 9990b
9991:
.endm
.macro REL
    mov dword ptr [rip + LOCK], 0
.endm
_start:
# ---- plog: appends one line to ScriptHookPatch.log: "HH:MM:SS.mmm [shpatch] <wsprintf(fmt, a1, a2, a3)>"
plog:                         # rcx = format, rdx / r8 / r9 = up to 3 arguments (numbers or char*)
    push rbx
    push rsi
    push rdi
    sub rsp, 0x2d0
    mov qword ptr [rsp + 0x50], rdx
    mov qword ptr [rsp + 0x58], r8
    mov qword ptr [rsp + 0x60], r9
    mov qword ptr [rsp + 0x68], rcx
    lea rcx, [rip + s_kernel32]
    call qword ptr [rip + IAT_GMH]
    mov rbx, rax
    lea rcx, [rip + s_user32]
    call qword ptr [rip + IAT_GMH]
    mov rcx, rax
    lea rdx, [rip + s_wsprintf]
    call qword ptr [rip + IAT_GPA]
    mov rdi, rax
    mov rcx, rbx
    lea rdx, [rip + s_getlocal]
    call qword ptr [rip + IAT_GPA]
    lea rcx, [rsp + 0x40]
    call rax
    lea rcx, [rsp + 0xb0]
    lea rdx, [rip + f_hdr]
    movzx r8d, word ptr [rsp + 0x48]
    movzx r9d, word ptr [rsp + 0x4a]
    movzx eax, word ptr [rsp + 0x4c]
    mov qword ptr [rsp + 0x20], rax
    movzx eax, word ptr [rsp + 0x4e]
    mov qword ptr [rsp + 0x28], rax
    call rdi
    movsxd rsi, eax
    lea rcx, [rsp + rsi + 0xb0]
    mov rdx, qword ptr [rsp + 0x68]
    mov r8, qword ptr [rsp + 0x50]
    mov r9, qword ptr [rsp + 0x58]
    mov rax, qword ptr [rsp + 0x60]
    mov qword ptr [rsp + 0x20], rax
    call rdi
    movsxd rax, eax
    add rsi, rax
    mov byte ptr [rsp + rsi + 0xb0], 10
    inc rsi
    mov rcx, rbx
    lea rdx, [rip + s_createfile]
    call qword ptr [rip + IAT_GPA]
    mov qword ptr [rsp + 0x70], rax
    mov rcx, rbx
    lea rdx, [rip + s_writefile]
    call qword ptr [rip + IAT_GPA]
    mov qword ptr [rsp + 0x78], rax
    mov rcx, rbx
    lea rdx, [rip + s_closehandle]
    call qword ptr [rip + IAT_GPA]
    mov qword ptr [rsp + 0x80], rax
    lea rcx, [rip + s_logpath]
    mov edx, 4
    mov r8d, 3
    xor r9d, r9d
    mov qword ptr [rsp + 0x20], 4
    mov qword ptr [rsp + 0x28], 0x80
    mov qword ptr [rsp + 0x30], 0
    call qword ptr [rsp + 0x70]
    cmp rax, -1
    je 1f
    mov rdi, rax
    mov rcx, rdi
    lea rdx, [rsp + 0xb0]
    mov r8d, esi
    lea r9, [rsp + 0x38]
    mov qword ptr [rsp + 0x20], 0
    call qword ptr [rsp + 0x78]
    mov rcx, rdi
    call qword ptr [rsp + 0x80]
1:  add rsp, 0x2d0
    pop rdi
    pop rsi
    pop rbx
    ret
.balign 16
enqueue:                      # rcx = callback; drops it (and counts it) if 256 are already waiting
    ACQ
    mov eax, dword ptr [rip + TAIL]
    mov edx, eax
    sub edx, dword ptr [rip + HEAD]
    cmp edx, 256
    jae 5f
    mov edx, eax
    and edx, 255
    lea r9, [rip + RING]
    mov qword ptr [r9 + rdx*8], rcx
    inc eax
    mov dword ptr [rip + TAIL], eax
1:  REL
    ret
5:  inc dword ptr [rip + DROPPED]
    jmp 1b
.balign 16
drain:                        # replaces the per-frame detour; rcx = original argument
    push rbx
    push rsi
    sub rsp, 0x28
    mov rbx, rcx
    call F_SPAWN
    ACQ
    mov esi, dword ptr [rip + TAIL]
    sub esi, dword ptr [rip + HEAD]
    REL
2:  test esi, esi
    jle 4f
    ACQ
    mov eax, dword ptr [rip + HEAD]
    cmp eax, dword ptr [rip + TAIL]
    je 3f
    mov edx, eax
    and edx, 255
    lea r9, [rip + RING]
    mov rcx, qword ptr [r9 + rdx*8]
    inc eax
    mov dword ptr [rip + HEAD], eax
    REL
    call rcx
    dec esi
    jmp 2b
3:  REL
4:  mov eax, dword ptr [rip + DROPPED]
    cmp eax, dword ptr [rip + LOGGED]
    je 6f
    call drop_report
6:  mov rcx, rbx
    add rsp, 0x28
    pop rsi
    pop rbx
    jmp qword ptr [rip + TRAMP]
.balign 16
drop_report:                  # at most one line per second
    sub rsp, 0x28
    lea rcx, [rip + s_kernel32]
    call qword ptr [rip + IAT_GMH]
    mov rcx, rax
    lea rdx, [rip + s_gettick]
    call qword ptr [rip + IAT_GPA]
    call rax
    mov edx, eax
    sub edx, dword ptr [rip + LASTTICK]
    cmp edx, 1000
    jb 1f
    mov dword ptr [rip + LASTTICK], eax
    mov edx, dword ptr [rip + DROPPED]
    mov dword ptr [rip + LOGGED], edx
    lea rcx, [rip + f_drop]
    call plog
1:  add rsp, 0x28
    ret
.balign 16
unload_prep:                  # called instead of MessageBeep(0) on the first reload key press
    push rbx
    push rsi
    sub rsp, 0x38
    ACQ
    mov ebx, dword ptr [rip + TAIL]
    mov eax, ebx
    sub ebx, dword ptr [rip + HEAD]
    mov dword ptr [rip + HEAD], eax
    REL
    mov rax, qword ptr [rip + MENU_E]
    sub rax, qword ptr [rip + MENU_B]
    shr rax, 6
    mov esi, eax
    mov rax, qword ptr [rip + RECT_E]
    sub rax, qword ptr [rip + RECT_B]
    xor edx, edx
    mov ecx, 0x128
    div rcx
    mov dword ptr [rsp + 0x30], eax
    mov rax, qword ptr [rip + TEXT_E]
    sub rax, qword ptr [rip + TEXT_B]
    xor edx, edx
    mov ecx, 0x150
    div rcx
    add dword ptr [rsp + 0x30], eax
    mov rax, qword ptr [rip + MENU_B]
    mov qword ptr [rip + MENU_E], rax
    mov rax, qword ptr [rip + RECT_B]
    mov qword ptr [rip + RECT_E], rax
    mov rax, qword ptr [rip + TEXT_B]
    mov qword ptr [rip + TEXT_E], rax
    lea rcx, [rip + f_reload]
    mov edx, ebx
    mov r8d, esi
    mov r9d, dword ptr [rsp + 0x30]
    call plog
    xor ecx, ecx
    call qword ptr [rip + IAT_BEEP]
    add rsp, 0x38
    pop rsi
    pop rbx
    ret
.balign 16
keypoll:                      # ecx = key; returns bit 0 set only if a key press happened with the game focused
    sub rsp, 0x38
    call qword ptr [rip + IAT_GAKS]
    test al, 1
    jz 8f
    call qword ptr [rip + IAT_FG]
    test rax, rax
    jz 7f                     # no foreground window known (Proton): accept the key
    mov qword ptr [rsp + 0x30], rax
    lea rcx, [rip + s_user32]
    call qword ptr [rip + IAT_GMH]
    mov rcx, rax
    lea rdx, [rip + s_gwtpi]
    call qword ptr [rip + IAT_GPA]
    test rax, rax
    jz 7f
    mov dword ptr [rsp + 0x28], 0
    mov rcx, qword ptr [rsp + 0x30]
    lea rdx, [rsp + 0x28]
    call rax
    cmp dword ptr [rsp + 0x28], 0
    je 7f
    lea rcx, [rip + s_kernel32]
    call qword ptr [rip + IAT_GMH]
    mov rcx, rax
    lea rdx, [rip + s_gcpi]
    call qword ptr [rip + IAT_GPA]
    test rax, rax
    jz 7f
    call rax
    cmp eax, dword ptr [rsp + 0x28]
    jne 6f
7:  mov eax, 1
    jmp 8f
6:  lea rcx, [rip + f_focus]
    call plog
    xor eax, eax
8:  add rsp, 0x38
    ret
.balign 16
load_wrap:                    # replaces the call to LoadLibraryA in the script loader; rcx = path
    push rbx
    push rsi
    sub rsp, 0x28
    mov rbx, rcx
    call qword ptr [rip + IAT_LOADLIB]
    mov rsi, rax
    mov r8d, dword ptr gs:[0x68]
    test rax, rax
    jnz 1f
    lea rcx, [rip + f_script_fail]
    mov rdx, rbx
    call plog
    jmp 2f
1:  lea rcx, [rip + f_script_ok]
    mov rdx, rbx
    call plog
2:  mov rax, rsi
    add rsp, 0x28
    pop rsi
    pop rbx
    ret
.balign 16
resolve_guard:                # replaces the call to the API resolver
    push rbx
    push rsi
    push rdi
    push r12
    push r13
    push r14
    sub rsp, 0x68
    xor r14d, r14d
    lea rcx, [rip + f_banner]
    mov edx, 256
    mov r8d, dword ptr [rip + RELOADKEY]
    call plog
    call F_RESOLVE
    xor ecx, ecx
    call qword ptr [rip + IAT_GMH]
    mov rbx, rax
    mov eax, dword ptr [rbx + 0x3c]
    mov esi, dword ptr [rbx + rax + 0x50]
    add rsi, rbx
    lea r12, [rip + _start]
    sub r12, offset NEWVA
    lea rdi, [rip + slot_list]
10: mov eax, dword ptr [rdi]
    test eax, eax
    jz 20f
    lea r13, [r12 + rax]
    mov rcx, qword ptr [r13]
    cmp rcx, rbx
    jb 11f
    cmp rcx, rsi
    jb 12f
11: inc r14d
    lea rcx, [rip + stub_zero]
    mov qword ptr [r13], rcx
    movsxd rax, dword ptr [rdi + 4]
    lea rdx, [rip + slot_list]
    add rdx, rax
    lea rcx, [rip + f_unres]
    mov r8d, dword ptr [rdi]
    call plog
12: add rdi, 8
    jmp 10b
20: mov rax, qword ptr [rip + VEC_E]
    sub rax, qword ptr [rip + VEC_B]
    xor edx, edx
    mov ecx, 0x78
    div rcx
    mov edx, eax
    lea rcx, [rip + f_sum]
    mov r8d, r14d
    mov r9d, {len(CALLED)}
    call plog
    add rsp, 0x68
    pop r14
    pop r13
    pop r12
    pop rdi
    pop rsi
    pop rbx
    ret
stub_zero:
    xor eax, eax
    ret
s_user32: .asciz "user32.dll"
s_kernel32: .asciz "kernel32.dll"
s_gwtpi: .asciz "GetWindowThreadProcessId"
s_gcpi: .asciz "GetCurrentProcessId"
s_wsprintf: .asciz "wsprintfA"
s_getlocal: .asciz "GetLocalTime"
s_createfile: .asciz "CreateFileA"
s_writefile: .asciz "WriteFile"
s_closehandle: .asciz "CloseHandle"
s_gettick: .asciz "GetTickCount"
s_logpath: .asciz "ScriptHookPatch.log"
f_hdr: .asciz "%02d:%02d:%02d.%03d [shpatch] "
f_banner: .asciz "patch: Script Hook patches active (call queue: FIFO, %d slots; reload key code %d, 0 = disabled)"
f_unres: .asciz "api: UNRESOLVED '%s' (hook slot rva %x): calls to it now return 0 instead of crashing"
f_sum: .asciz "api: %d classes parsed; %d of %d API call slots unresolved (0 = everything the plugins need was found)"
f_script_ok: .asciz "script: loaded %s"
f_script_fail: .asciz "script: FAILED to load %s (Windows error %d; 126 = the file or one of its dependencies is missing, 193 = wrong architecture)"
f_drop: .asciz "queue: %d GameMainThreadCallFunc calls dropped so far because 256 were already waiting"
f_reload: .asciz "reload key: dropped %d queued calls, %d menus, %d drawn rectangles+texts before the scripts are freed"
f_focus: .asciz "reload key ignored: the game window does not have the focus"
{names}
.balign 4
slot_list:
{slots}
    .long 0
.balign 64
LOCK: .long 0
HEAD: .long 0
TAIL: .long 0
DROPPED: .long 0
LOGGED: .long 0
LASTTICK: .long 0
.balign 64
RING: .fill 256, 8, 0
"""
with tempfile.TemporaryDirectory() as t:
    t = pathlib.Path(t)
    (t / 'e.s').write_text(asm5)
    subprocess.run(['as', '-o', t / 'e.o', t / 'e.s'], check=True)
    defs = [f'--defsym={k}={v:#x}' for k, v in SYM.items()]
    subprocess.run(['ld', f'-Ttext={BASE + new_va:#x}', '-e', '_start', *defs, '-o', t / 'e.elf', t / 'e.o'], check=True)
    subprocess.run(['objcopy', '-O', 'binary', '-j', '.text', t / 'e.elf', t / 'e.bin'], check=True)
    ext = (t / 'e.bin').read_bytes()
    syms = subprocess.run(['nm', t / 'e.elf'], check=True, capture_output=True, text=True).stdout
addr = {l.split()[2]: int(l.split()[0], 16) for l in syms.splitlines() if len(l.split()) == 3}
assert all(k in addr for k in ('plog', 'enqueue', 'drain', 'unload_prep', 'keypoll', 'load_wrap', 'resolve_guard'))
d += bytes(new_raw - len(d))
d += ext + bytes(((len(ext) + file_align - 1) & ~(file_align - 1)) - len(ext))
hdr = b'.shpatch' + struct.pack('<IIIIIIHHI', len(ext), new_va, (len(ext) + file_align - 1) & ~(file_align - 1),
                                new_raw, 0, 0, 0, 0, 0xE0000060)
d[sec_tab:sec_tab + 40] = hdr
struct.pack_into('<H', d, pe + 6, nsec + 1)
struct.pack_into('<I', d, opt + 56, new_va + ((len(ext) + sec_align - 1) & ~(sec_align - 1)))

def jmp5(site, target, pad=0, opcode=0xe9):
    o = off(site - BASE)
    d[o:o + 5 + pad] = bytes([opcode]) + struct.pack('<i', target - site - 5) + b'\x90' * pad
jmp5(0x18003a760, addr['enqueue'])               # GameMainThreadCallFunc
jmp5(0x18003eb10, addr['drain'])                 # per-frame detour
jmp5(0x18004317e, addr['unload_prep'], 3, 0xe8)  # xor ecx,ecx / call MessageBeep
o = off(0x180043159 - BASE)                      # call [GetAsyncKeyState]
d[o:o + 6] = b'\xe8' + struct.pack('<i', addr['keypoll'] - 0x180043159 - 5) + b'\x90'
jmp5(0x18004314e, addr['resolve_guard'], 0, 0xe8)
jmp5(0x180038ecb, addr['load_wrap'], 1, 0xe8)   # call [LoadLibraryA] in the script loader
if os.environ.get('SHL_ADDTOPARTY_P6') == '1':
    o = off(0x18003c9da - BASE)
    assert bytes(d[o:o + 5]) == bytes.fromhex('4889442428')
    d[o:o + 5] = bytes.fromhex('c644242801')   # mov byte [rsp+0x28], 1  (p6)
open(dst, 'wb').write(d)
print(f'frame cave rva {cave2:#x}, {len(code2)} bytes; .shpatch rva {new_va:#x}, {len(ext)} bytes')
