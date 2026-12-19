"""Install from extracted sibling folders. Requires a built plugin and a closed game."""
import argparse
import configparser
import os
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile

from patch import HERE, game_running

GAME = 'LEGO Star Wars - The Skywalker Saga'
EXE = 'LEGOSTARWARSSKYWALKERSAGA_DX11.exe'
MODULES = ('CharacterCustomizer', 'LSWSSJetPackMod')


def discover():
    games = [root / 'steamapps/common' / GAME for root in
             (Path.home() / 'Games/Steam', Path.home() / '.local/share/Steam')]
    found = {p.resolve() for p in games if (p / EXE).is_file()}
    if len(found) != 1:
        sys.exit('Specify the game folder.')
    return found.pop()


def prepare(stage, sources, experimental=False, *, include_presets=True):
    config = configparser.ConfigParser()
    with (HERE / 'unified.ini').open() as stream:
        config.read_file(stream)
    hook, = sources.glob('ScripHook */ScripHook')
    for name in ('dinput8.dll', 'ScriptHookLSWSS.dll', 'ScriptHookLSWSS.ini', 'ScriptHookLSWSS.otf'):
        shutil.copy2(hook / name, stage / name)
    ini = stage / 'ScriptHookLSWSS.ini'   # INSERT unloads the plugins, which crashes the game with ours (hooks left in the game)
    ini.write_text(ini.read_text().replace('RELOAD_SCRIPTS_KEY=45', 'RELOAD_SCRIPTS_KEY=0'))
    scripts = stage / 'scripts'
    scripts.mkdir()
    for module in MODULES:
        if not config.getboolean('Modules', module):
            continue
        folder, = sources.glob(module + ' *')
        for ext in ('.dll', '.ini'):
            if experimental and module == 'CharacterCustomizer' and ext == '.dll':
                continue
            shutil.copy2(folder / (module + ext), scripts)
        if module == 'CharacterCustomizer':
            shutil.copy2(folder / 'CustomizerData.dat', scripts)
            if include_presets:
                shutil.copytree(folder / module, scripts / module)
    subprocess.run([sys.executable, HERE / 'patch.py', stage], check=True)
    if experimental and config.getboolean('Modules', 'CharacterCustomizer'):
        shutil.copy2(HERE.parent / 'CharacterCustomizer/win/CharacterCustomizer.dll', scripts)
    return {p.relative_to(stage): p for p in stage.rglob('*')
            if p.is_file() and 'linux-strikes-back-backup' not in p.parts}


def replace(src, dst):
    dst.parent.mkdir(parents=True, exist_ok=True)
    with tempfile.NamedTemporaryFile(dir=dst.parent, delete=False) as tmp:
        temp = Path(tmp.name)
    try:
        shutil.copy2(src, temp)
        os.replace(temp, dst)
    finally:
        temp.unlink(missing_ok=True)


def apply(game, files, work, undo=False):
    backup = game / '.lsw-unified'
    binaries = {Path(name) for name in ('dinput8.dll', 'ScriptHookLSWSS.dll', 'ScriptHookLSWSS.otf',
                'scripts/LSWSSPad.dll', 'scripts/LSWSSVoiceSwap.dll', 'scripts/LSWSSSubLog.dll', 'scripts/ADatLoader.dll',
                *(f'scripts/{m}.dll' for m in MODULES))}
    if backup.is_symlink() or (game / 'scripts').is_symlink():
        sys.exit('Refusing a symlinked backup or scripts directory.')
    if undo and not (backup / 'installed').is_file():
        sys.exit('No unified installation to restore.')
    for name in binaries | files.keys():
        target = game / name
        if target.is_symlink() or not target.resolve().is_relative_to(game):
            sys.exit(f'Unsafe path: {target}')
        if target.exists() and not target.is_file():
            sys.exit(f'Expected a file: {target}')
    if not backup.exists():
        backup.mkdir()
        for name in binaries:
            if (game / name).exists():
                replace(game / name, backup / name)
        (backup / 'installed').touch()
    if not (backup / 'installed').is_file():
        sys.exit('Incomplete backup. Inspect .lsw-unified before retrying.')
    changes = {}
    for name in binaries:
        original = backup / name
        changes[name] = (original if original.exists() else None) if undo else files.get(name)
    for name in files.keys() - binaries:
        if not (game / name).exists():
            changes[name] = files[name]
    previous = {}
    if game_running():
        sys.exit('Close the game first.')
    try:
        for name, src in changes.items():
            target = game / name
            old = work / 'rollback' / name
            if target.exists():
                replace(target, old)
            previous[target] = old if old.exists() else None
            if src:
                replace(src, target)
            else:
                target.unlink(missing_ok=True)
    except BaseException:
        for target, old in reversed(previous.items()):
            if old:
                replace(old, target)
            else:
                target.unlink(missing_ok=True)
        raise
    if undo:
        for name in binaries:
            (backup / name).unlink(missing_ok=True)
        (backup / "installed").unlink()
        if (backup / "scripts").exists():
            (backup / "scripts").rmdir()
        backup.rmdir()


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('game', type=Path, nargs='?')
    parser.add_argument('--sources', type=Path, default=HERE.parent)
    parser.add_argument('--experimental-customizer', action='store_true',
                        help='Use the independent editor with base switching only')
    parser.add_argument('--undo', action='store_true')
    args = parser.parse_args()
    game = args.game.resolve() if args.game else discover()
    if not (game / EXE).is_file() or game_running():
        sys.exit('Select the game folder and close the game first.')
    with tempfile.TemporaryDirectory() as tmp:
        work = Path(tmp)
        files = {} if args.undo else prepare(work, args.sources, args.experimental_customizer)
        apply(game, files, work, args.undo)
    print('Restored binaries. Settings and characters retained.' if args.undo else
          'Installed. Steam launch options: WINEDLLOVERRIDES="dinput8=n,b" %command%')


if __name__ == '__main__':
    main()
