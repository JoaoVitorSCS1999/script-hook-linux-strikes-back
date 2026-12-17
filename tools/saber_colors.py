"""Transfer blade colors between decoded character prefabs. Never edit game archives."""
import argparse
from pathlib import Path
import re
import struct


def blades(data):
    """Return RGB offsets in light, glow, core, glow, trail order per blade."""
    shader = b'\0\x03\0\0\0\x01\0\0'
    glow = b'Colour.Value @ Slot 0 : vfx_items_defaultlsglow' + shader
    core = b'Saber Color.Value @ Slot 0 : vfx_defaultlightsaber_mat' + shader
    light = b'Lighsaber_Light\0\x03\0\0\0\xff\xff\0\x02'
    trail = b'MOBJ' + bytes(5) + b'\x0c\0\0\0TrailColour\0'
    starts = [m.start() for m in re.finditer(b'VFX_Item_DefaultLightsaber\0', data)]
    if not starts:
        # Crossguard and Darksaber put the trail before the light.
        cross = b'VFX_Item_KyloRenLightSaber1\0' in data
        if not cross and b'VFX_Item_BlackLightSaber\0' not in data:
            raise ValueError('Unknown blade')
        rim = b'Colour.Value @ Slot 0 : vfx_items_kylolsglow' + shader
        side = b'Colour.Value @ Slot 0 : vfx_item_lightsaberkyloren3' + shader
        if [data.count(k) for k in (light, rim, core, side, trail)] != [1, 2 if cross else 1, 1, 3 if cross else 0, 2]:
            raise ValueError('Unexpected special blade components')
        point = data.index(light) + 0xec
        streak = data.index(trail) + len(trail)
        if data[point-8:point] != struct.pack('<II', 3, 0) or not streak < point:
            raise ValueError('Unexpected special blade layout')
        glows = [m.end() for k in (rim, side) for m in re.finditer(re.escape(k), data)]
        offsets = (point, glows[0], data.index(core)+len(core), *glows[1:], streak)
        if not all(0 <= c <= 1 for i in offsets for c in struct.unpack_from('<3f', data, i)):
            raise ValueError('Invalid special blade color')
        return [offsets]
    if len(starts) != data.count(core):
        raise ValueError('Missing or unsupported saber assembly')
    groups = []
    for start, end in zip(starts, starts[1:] + [len(data)]):
        block = data[start:end]
        if (block.count(light), block.count(glow), block.count(core), block.count(trail)) != (1, 2, 1, 2):
            raise ValueError('Unexpected blade component count')
        point = block.index(light) + 0xec
        if block[point-8:point] != struct.pack('<II', 3, 0):
            raise ValueError('Unexpected light record')
        offsets = (point, block.index(glow)+len(glow), block.index(core)+len(core),
                   block.rindex(glow)+len(glow), block.rindex(trail)+len(trail))
        if block[offsets[-1]+12:offsets[-1]+16] != struct.pack('<f', 1):
            raise ValueError('Unexpected trail alpha')
        if any(i+12 > j for i, j in zip(offsets, offsets[1:])):
            raise ValueError('Unexpected component order')
        for i in offsets:
            if not all(0 <= c <= 1 for c in struct.unpack_from('<3f', block, i)):
                raise ValueError('Invalid saber color')
        groups.append(tuple(start+i for i in offsets))
    return groups


def recolor(character, donor):
    palette = blades(donor)[0]
    result = bytearray(character)
    for blade in blades(character):
        # Additional crossguard glows use the same donor rim.
        sources = [palette[0], palette[1], palette[2], *([palette[-2] if len(palette)>4 else palette[1]] * (len(blade)-4)), palette[-1]]
        for dst, src in zip(blade, sources):
            result[dst:dst+12] = donor[src:src+12]
    return bytes(result)


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    for arg in ('character', 'donor', 'output'):
        parser.add_argument(arg, type=Path)
    args = parser.parse_args()
    result = recolor(args.character.read_bytes(), args.donor.read_bytes())
    with args.output.open('xb') as out:
        out.write(result)
