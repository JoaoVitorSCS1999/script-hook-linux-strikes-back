#!/usr/bin/env python3
"""Apply the fixes to the Script Hook and mods already copied into the game folder, and add the plugin.

Usage: python3 patch.py "<game folder>"          apply (safe to run again)
       python3 patch.py "<game folder>" --undo   restore the original files

The originals are kept in <game folder>/linux-strikes-back-backup/. Every patch checks the bytes it
replaces and refuses another version of a file. The game must be closed.
"""
import os, pathlib, shutil, subprocess, sys

HERE = pathlib.Path(__file__).resolve().parent
TARGETS = {'ScriptHookLSWSS.dll': 'patch_hook.py',
           'scripts/LSWSSJetPackMod.dll': 'patch_jetpack.py',
           'scripts/CharacterCustomizer.dll': 'patch_customizer.py'}
PLUGIN = ('LSWSSPad.dll', 'LSWSSPad.ini', 'LSWSSVoiceSwap.dll', 'LSWSSSubLog.dll', 'ADatLoader.dll')

def game_running():
    for p in filter(str.isdigit, os.listdir('/proc')):
        try:
            if b'ScriptHookLSWSS.dll' in open(f'/proc/{p}/maps', 'rb').read():
                return True
        except OSError:
            pass
    return False

def main():
    args = [a for a in sys.argv[1:] if a != '--undo']
    if len(args) != 1:
        sys.exit(__doc__)
    game, backup = pathlib.Path(args[0]), pathlib.Path(args[0]) / 'linux-strikes-back-backup'
    if os.path.isdir('/proc') and game_running():
        sys.exit('close the game first')
    if '--undo' in sys.argv:
        for name in TARGETS:
            if (backup / name).exists():
                shutil.copy2(backup / name, game / name)
        for name in PLUGIN:
            (game / 'scripts' / name).unlink(missing_ok=True)
        print('restored')
        return
    if not (game / 'ScriptHookLSWSS.dll').exists():
        sys.exit('ScriptHookLSWSS.dll is not in that folder: install the Script Hook first')
    for tool in ('as', 'ld', 'objcopy'):
        if not shutil.which(tool):
            sys.exit(f'"{tool}" is missing: install binutils')
    for name, script in TARGETS.items():
        target, original = game / name, backup / name
        if not target.exists():
            print(f'skipped {name} (not installed)')
            continue
        if not original.exists():
            original.parent.mkdir(parents=True, exist_ok=True)
            shutil.copy2(target, original)
        new = target.with_name(target.name + '.new')
        if subprocess.run([sys.executable, str(HERE / script), str(original), str(new)]).returncode:
            new.unlink(missing_ok=True)
            sys.exit(f'{name} could not be patched (another version, or already modified): left as it was')
        os.replace(new, target)
    plugins = HERE / 'plugins' if (HERE / 'plugins').is_dir() else HERE / 'dist' / 'plugins'
    (game / 'scripts').mkdir(exist_ok=True)
    for name in PLUGIN:
        if name.endswith('.ini') and (game / 'scripts' / name).exists():
            continue  # keep the player's settings
        shutil.copy2(plugins / name, game / 'scripts' / name)
    print('done. Steam launch options: WINEDLLOVERRIDES="dinput8=n,b" %command%')

if __name__ == '__main__':
    main()
