"""Build a local all-in-one ZIP from the three extracted mods."""
from pathlib import Path
from tempfile import TemporaryDirectory
from zipfile import ZipFile, ZIP_DEFLATED

from unified import HERE, MODULES, prepare

instructions = """Script Hook: Linux Strikes Back | All-in-one | Proton, build 11152800

Includes Script Hook, Character Customization 1.0.1 and JetPack 1.2.1
by their original authors, with Linux fixes and controller support.
No separate mod installs or patch commands are required.

Restart the game after changing scripts. Hot reload can disable folder browsing and duplicate-safe saves.
Close the game. In Steam select Manage > Browse local files.
Back up any matching files outside the game folder before installing.
Extract the archive next to the game EXE. Merge scripts and keep existing
character saves, CustomizerData.dat and settings if upgrading.
In Steam > Properties > Launch Options enter
WINEDLLOVERRIDES="dinput8=n,b" %command%

Start in windowed or borderless mode. After loading, use F2 or View + D-pad Up.
Choose 1 or Y for characters, 2 or X for JetPack. B closes the menu.
F4 and F3 also open the respective modules. At the hologram press B or F.
Place character packs in scripts/CharacterCustomizer/. Keep existing .dat and
.ini files on upgrade. Replace both CharacterCustomizer.dll and LSWSSPad.dll.
The optional Ventress class requires the Clone Wars DLC. Entering the creator
can crash. In-game selection and combat with Ventress remain unverified.
To uninstall, close the game, remove the installed binaries and restore
your backups and previous launch options. Keep your character files.
"""


def main():
    output = HERE / 'dist/linux-strikes-back-all-in-one.zip'
    with TemporaryDirectory(dir=output.parent) as tmp:
        stage = Path(tmp)
        files = prepare(stage, HERE.parent)
        required = {'dinput8.dll', 'ScriptHookLSWSS.dll', 'ScriptHookLSWSS.ini',
                    'ScriptHookLSWSS.otf', 'scripts/CustomizerData.dat'}
        required.update(f'scripts/{name}.{ext}' for name in (*MODULES, 'LSWSSPad')
                        for ext in ('dll', 'ini'))
        names = {p.as_posix() for p in files}
        presets = {p for p in names if p.startswith('scripts/CharacterCustomizer/')
                   and p.endswith('.dat')}
        if not presets or names != required | presets:
            raise SystemExit(f'Check unified.ini and source files: {names ^ required ^ presets}')
        archive = stage / output.name
        with ZipFile(archive, 'w', ZIP_DEFLATED) as bundle:
            for name in sorted(names):
                bundle.write(files[Path(name)], name)
            bundle.writestr('INSTALL.txt', instructions)
            bundle.write(HERE / 'dist/MinHook-LICENSE.txt', 'MinHook-LICENSE.txt')
        with ZipFile(archive) as bundle:
            if bundle.testzip():
                raise SystemExit('Invalid ZIP')
        archive.replace(output)
        print(f'{output} ({len(presets)} character presets)')


if __name__ == '__main__':
    main()
