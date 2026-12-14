"""CharacterCustomizer.dll: every menu of the character creator shows 10 rows instead of 3."""
import hashlib
import sys
src, dst = sys.argv[1], sys.argv[2]
d = bytearray(open(src, 'rb').read())
if hashlib.sha256(d).hexdigest() != '22df020ac65eb79fca3b1deb46077a63c57f5b1a5e37cb0fc315a302238b77f5':
    sys.exit("Expected original Character Customization 1.0.1")
TEXT_DELTA = 0x180001000 - 0x400  # .text virtual address minus file offset
for va, old, new in (
        # Reserve one extra class row. The original constructor still copies exactly 20.
        (0x180002497, 'b900050000', 'b940050000'),
        (0x1800024b2, '488d8800050000', '488d8840050000'),
        (0x18000b7ab, 'b903000000', 'b90a000000'),  # rows of a new menu
        (0x18000b8f9, '4883f903', '4883f90a'),      # panel height: up to 10 rows
        (0x18000b8ff, '8d4e02', '8d4e09'),          # panel height: longer lists
        (0x18000b9ad, '4883f903', '4883f90a'),      # "n/total" only for longer lists
        (0x18000bf3c, '458d6f03', '458d6f0a'),      # scrolling and "back"
        (0x18000c076, '83c0fd', '83c0f6')):         # wrap from the top to the bottom
    at, old, new = va - TEXT_DELTA, bytes.fromhex(old), bytes.fromhex(new)
    assert bytes(d[at:at + len(old)]) == old, f'unexpected bytes at {va:#x} (different DLL version?)'
    d[at:at + len(old)] = new
# Each submenu repeats the limit where it is built: "cmp rax,3 / mov [count],3 / ja".
for va in (0x1800188fc, 0x18001a10b, 0x18001a2b7, 0x18001a3ad, 0x18001a4a3, 0x18001a599,
           0x18001a68f, 0x18001a785, 0x18001a87b, 0x18001a93b, 0x18001a9fb, 0x18001aabb,
           0x18001ab7b, 0x18001ac3b, 0x18001acfb, 0x18001adbb, 0x18001ae7b, 0x18001af3b,
           0x18001b612, 0x18001b862, 0x18001ba52, 0x18001bca2, 0x18001bef2, 0x18001c32f):
    at = va - TEXT_DELTA
    assert bytes(d[at:at + 4]) == bytes.fromhex('4883f803'), f'unexpected bytes at {va:#x}'
    d[at + 3] = 10
    store = at + 4
    length = {0x05: 10, 0x45: 7}[d[store + 1]]  # mov dword [rip+disp32] / [rbp+disp8], imm32
    assert d[store] == 0xc7 and bytes(d[store + length - 4:store + length]) == bytes([3, 0, 0, 0]), f'no store at {va:#x}'
    d[store + length - 4] = 10
at = 0x180018243 - TEXT_DELTA  # the same limit as "mov ebx,3"
assert bytes(d[at:at + 5]) == bytes.fromhex('bb03000000'), 'unexpected bytes at 0x180018243'
d[at + 1] = 10
# The mod redraws "PRESS [F] TO ENTER..." every few milliseconds: give it zero alpha. It stays in the hook's
# list, which is how the pad dll knows the player is in range.
at = 0x1800179aa - TEXT_DELTA
assert bytes(d[at:at + 8]) == bytes.fromhex('c7442448ff000000'), 'unexpected bytes at the prompt alpha'
d[at + 4] = 0
open(dst, 'wb').write(d)
print('patched')
