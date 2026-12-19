"""Run against the original extracted folders without touching the game."""
import itertools
from pathlib import Path
import subprocess
import sys
import tempfile
import shutil
from unified import EXE, HERE, MODULES

with tempfile.TemporaryDirectory() as tmp:
    root = Path(tmp) / 'linux'
    root.mkdir()
    custom = root.parent / 'CharacterCustomizer/win/CharacterCustomizer.dll'
    custom.parent.mkdir(parents=True)
    custom.write_bytes(b'independent test plugin')
    game = root / 'game'
    scripts = game / 'scripts'
    scripts.mkdir(parents=True)
    (game / EXE).touch()
    for file in HERE.glob('*.py'):
        shutil.copy2(file, root)
    shutil.copytree(HERE / 'dist/plugins', root / 'dist/plugins')
    keep = [scripts / 'LSWSSPad.ini', scripts / 'CustomizerData.dat',
            scripts / 'CharacterCustomizer' / 'Cantina Jedi.dat']
    original = [game / 'dinput8.dll', scripts / 'CharacterCustomizer.dll']
    for path in keep + original:
        path.parent.mkdir(exist_ok=True)
        path.write_bytes(b'original')
    cmd = [sys.executable, root / 'unified.py', game, '--sources', Path(sys.argv[1]) if len(sys.argv) > 1 else HERE.parent]
    for flags in itertools.product((False, True), repeat=2):
        (root / 'unified.ini').write_text('[Modules]\n' + ''.join(
            f'{name}={flag}\n' for name, flag in zip(MODULES, flags)))
        subprocess.run(cmd, check=True, stdout=subprocess.PIPE)
        for name, flag in zip(MODULES, flags):
            assert (scripts / (name + '.dll')).exists() == flag
        assert (scripts / 'LSWSSVoiceSwap.dll').exists() and (scripts / 'LSWSSSubLog.dll').exists() and (scripts / 'ADatLoader.dll').exists()
        assert all(path.read_bytes() == b'original' for path in keep)
        subprocess.run(cmd + ['--experimental-customizer'], check=True, stdout=subprocess.PIPE)
        editor = scripts / 'CharacterCustomizer.dll'
        assert editor.exists() == flags[0]
        if flags[0]:
            assert editor.read_bytes() == custom.read_bytes()
        assert (scripts / 'LSWSSJetPackMod.dll').exists() == flags[1]
        assert all(path.read_bytes() == b'original' for path in keep)
    subprocess.run(cmd + ['--undo'], check=True)
    assert all(path.read_bytes() == b'original' for path in keep + original)
    assert not (scripts / 'LSWSSPad.dll').exists()
    assert not (scripts / 'LSWSSVoiceSwap.dll').exists() and not (scripts / 'LSWSSSubLog.dll').exists() and not (scripts / 'ADatLoader.dll').exists()
    assert not (game / 'ScriptHookLSWSS.dll').exists()
    print('Both implementations, all four combinations and undo passed.')
