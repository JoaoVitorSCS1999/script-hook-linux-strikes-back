"""Move LSWSSJetPackMod.dll's EP9JetpackContext writes to the offsets of game build 11152800.

Offsets read from the game's own reflection records. The height write (+0x3f4) matches no declared
field, so it is removed ("Increase Jetpack Height" has no effect).
"""
import struct, sys
src, dst = sys.argv[1], sys.argv[2]
d = bytearray(open(src, 'rb').read())
TEXT_DELTA = 0x180001000 - 0x400  # .text virtual address minus file offset

def patch(va, old, new):
    at = va - TEXT_DELTA
    assert bytes(d[at:at + len(old)]) == old, f'unexpected bytes at {va:#x} (different DLL version?)'
    d[at:at + len(old)] = new

def disp(prefix, value):
    return bytes.fromhex(prefix) + struct.pack('<I', value)

patch(0x1800071c0, disp('f30f1181', 0x450), disp('f30f1181', 0x460))  # Fuel Depletion Multiplier
patch(0x1800071c8, disp('8981', 0x468), disp('8981', 0x478))          # Amount of Bursts
patch(0x1800071de, disp('f30f1181', 0x454), disp('f30f1181', 0x464))  # Horizontal Burst Speed
patch(0x1800071e6, disp('f30f1189', 0x3f4), b'\x90' * 8)              # height: unknown field
open(dst, 'wb').write(d)
print('patched')
