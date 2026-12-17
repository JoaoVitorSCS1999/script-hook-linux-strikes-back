"""Stage local loose character variants from the installed game's own archives."""
import argparse
from pathlib import Path
import shutil
import subprocess
import tempfile

from saber_colors import blades, recolor
from ttdat import Dat, paths, records, read

DONORS = dict(blue='obiwan_padawan', green='quigonjinn', purple='macewindu',
              yellow='rey_ep9_orangesaber', red='dooku', white='ashokatano')
BASE = set(DONORS.values()) - {'ashokatano'} | {'darthmaul', 'kyloren'}
DLC = {'CP_CLONEWARS': {'asajjventress'}, 'CP_20THANNIVERSARY': {'darthvader_20th'},
       'CP_MANDALORIAN2': {'ashokatano', 'moffgideon'}}


def decode(game, tmp):
    result = {}
    packed = []
    archives = [(p, BASE) for p in game.glob('GAME*.DAT')]
    archives.extend((game / (name+'.DAT'), names) for name, names in DLC.items())
    for archive, names in archives:
        if not archive.exists():
            continue
        d = Dat(archive)
        try:
            rows = records(d)
            for path, index in paths(d).items():
                file = Path(path.lower())
                if file.suffix != '.prefab_baked' or file.stem not in names or '/chars/minifig/' not in '/'+path.lower():
                    continue
                if file.stem in result:
                    raise ValueError(f'Ambiguous prefab {file}')
                data = read(d, rows[index])
                if data.startswith(b'OODL'):
                    (tmp/file.stem).write_bytes(data)
                    packed.append(file.stem)
                result[file.stem] = data
        finally:
            d.f.close()
    if BASE - result.keys():
        raise ValueError(f'Missing classes {BASE - result.keys()}')
    if packed:
        dll = 'oo2core_8_win64.dll'
        shutil.copyfile(game/dll, tmp/dll)
        subprocess.run(['x86_64-w64-mingw32-gcc', Path(__file__).with_name('oodl.c').resolve(),
                        '-o', 'oodl.exe'], cwd=tmp, check=True)
        subprocess.run(['wine', 'oodl.exe', dll, *packed], cwd=tmp, check=True)
        for name in packed:
            result[name] = (tmp/(name+'.raw')).read_bytes()
    return result


def build(data, output):
    output.mkdir(parents=True, exist_ok=True)
    for name, original in data.items():
        # Keep relative dependencies and all serialized offsets intact.
        size = int.from_bytes(original[20:22], 'big')
        path = original[22:22+size-1].decode('ascii').lower()
        if (original[4:16] != b'.CC4HSERHSER' or not 1 < size <= 260 or
                original[21+size] or Path(path).name != name+'.prefab_baked' or
                not all(part.replace('_','').isalnum() for part in path.split('/')[:-1]) or
                len(name) < 4 or original.count(original[22:22+size]) != 1):
            raise ValueError(f'Unsupported prefab header for {name}')
        groups = blades(original)
        for color, source in DONORS.items():
            if source not in data:
                continue
            donor = data[source]
            variant = recolor(original, donor)
            # Check each core and prove that restoring only RGB fields recovers the input.
            restored = bytearray(variant)
            core = blades(donor)[0][2]
            for group in groups:
                if variant[group[2]:group[2]+12] != donor[core:core+12]:
                    raise ValueError(f'Wrong core for {name} {color}')
                for offset in group:
                    restored[offset:offset+12] = original[offset:offset+12]
            if restored != original:
                raise ValueError(f'Unexpected change to {name}')
            # Match choose_saber: replace three characters with cc + color initial.
            dest = Path(path).with_name(f'cc{color[0]}{name[3:]}.prefab_baked')
            encoded = dest.as_posix().encode('ascii')
            if len(encoded) != size-1 or dest == Path(path):
                raise ValueError(f'Invalid variant path {dest}')
            result = variant[:22] + encoded + variant[21+size:]
            target = output/dest
            target.parent.mkdir(parents=True, exist_ok=True)
            with target.open('xb') as out:
                out.write(result)
        print(name, len(groups), 'blade(s)')


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('game', type=Path)
    parser.add_argument('output', type=Path)
    args = parser.parse_args()
    with tempfile.TemporaryDirectory() as tmp:
        build(decode(args.game, Path(tmp)), args.output)
