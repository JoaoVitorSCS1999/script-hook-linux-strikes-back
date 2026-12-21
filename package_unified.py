"""Build a local all-in-one ZIP from the three extracted mods."""
from pathlib import Path
from tempfile import TemporaryDirectory
from zipfile import ZipFile, ZIP_DEFLATED

from unified import HERE, MODULES, prepare

instructions = """Script Hook: Linux Strikes Back | All-in-one | Windows and Linux (Proton), build 11152800

Includes Script Hook, Character Customization 1.0.1 and JetPack 1.2.1
by their original authors, with Linux fixes and controller support.
The same files work on Windows and on Linux with Proton.
No separate mod installs or patch commands are required.

Restart the game after changing scripts. Hot reload can disable folder browsing and duplicate-safe saves.
Close the game. In Steam select Manage > Browse local files.
Back up any matching files outside the game folder before installing.
Extract the archive next to the game EXE. Merge scripts and keep existing
character saves, CustomizerData.dat and settings if upgrading.
Linux (Proton) only: in Steam > Properties > Launch Options enter
WINEDLLOVERRIDES="dinput8=n,b" %command%
Windows: no launch options are needed; the game loads dinput8.dll from its own folder.

Start in windowed or borderless mode. After loading, use F2 or View + D-pad Up.
Choose 2 or X for JetPack. B closes the menu. F3 opens JetPack directly.
Characters are chosen in the Datapad: open its Characters page and pick the
Created Characters filter, below Extra. The old F4 menu is hidden; set
[DEBUG] CharacterMenu=1 in scripts/LSWSSPad.ini to bring it back. At the hologram press B or F.
Create scripts/CharacterCustomizer/ for your own character packs. Keep existing .dat and
.ini files on upgrade. Replace both CharacterCustomizer.dll and LSWSSPad.dll.
In Character Class, choose a saber class and open Saber Color. Select Default,
Blue, Green, Purple, Yellow, Red or White. Ahsoka and Ventress have separate
left and right color menus. Maul uses one color for both ends.
Keep each .saber file beside its matching .dat when copying or updating saves.
In the creator, Voice and Helmet Effect choose the voice of the character; LSWSSVoiceSwap.dll and
LSWSSSubLog.dll (voice swap and subtitle names) work on this game build only. Leaving the creator with
Exit and nothing else selected gives your previous character back.
Loose files (ADatLoader.dll): put replacement game files in a DatLoader folder beside the game EXE, keeping the
game's own paths (DatLoader/CHARS/..., DatLoader/ADDITIONALCONTENT/CP_X/..., DatLoader/AUDIO/STREAMS/...; a missing
PC folder in AUDIO is added for you). The DAT files are not changed; delete the folder or the DLL to undo it.
DatLoader.log in the game folder lists what was swapped. Verified on game build 11152800 only (the path resolver hook refuses other builds).
The optional Ventress class requires the Clone Wars DLC. Entering the creator
can crash. Save your progress first.
To uninstall, close the game, remove the installed binaries and restore
your backups (and, on Linux, your previous launch options). Keep your character files.
"""


def main():
    output = HERE / 'dist/linux-strikes-back-all-in-one.zip'
    with TemporaryDirectory(dir=output.parent) as tmp:
        stage = Path(tmp)
        files = prepare(stage, HERE.parent, include_presets=False)
        required = {'dinput8.dll', 'ScriptHookLSWSS.dll', 'ScriptHookLSWSS.ini',
                    'ScriptHookLSWSS.otf', 'scripts/CustomizerData.dat'}
        required.update(f'scripts/{name}.{ext}' for name in (*MODULES, 'LSWSSPad')
                        for ext in ('dll', 'ini'))
        required.update({'scripts/LSWSSVoiceSwap.dll', 'scripts/LSWSSSubLog.dll', 'scripts/ADatLoader.dll'})
        names = {p.as_posix() for p in files}
        if names != required:
            raise SystemExit(f'Check unified.ini and source files: {names ^ required}')
        archive = stage / output.name
        with ZipFile(archive, 'w', ZIP_DEFLATED) as bundle:
            for name in sorted(names):
                bundle.write(files[Path(name)], name)
            bundle.writestr('DatLoader/', '')  # empty folder, ready for loose files
            license_text = (HERE / 'dist/MinHook-LICENSE.txt').read_text()
            bundle.writestr('INSTALL.txt', instructions + '\nMinHook license\n' + license_text)
        with ZipFile(archive) as bundle:
            if bundle.testzip():
                raise SystemExit('Invalid ZIP')
        archive.replace(output)
        print(f'{output}')


if __name__ == '__main__':
    main()
