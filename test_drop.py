from pathlib import Path
import os, subprocess, sys, tempfile, zipfile, shutil
from patch import TARGETS

with tempfile.TemporaryDirectory() as folder:
    game = Path(folder)
    with zipfile.ZipFile('dist/linux-strikes-back-drop.zip') as z:
        assert set(z.namelist()) == {'dinput8.dll','scripts/LSWSSPad.dll','scripts/LSWSSPad.ini','INSTALL.txt','MinHook-LICENSE.txt'}
        z.extractall(game)
    probe = game / 'probe.exe'
    subprocess.run(['x86_64-w64-mingw32-gcc','-x','c','-','-o',probe,'-ldinput8','-ldxguid'],input=b"""
#define DIRECTINPUT_VERSION 0x0800
#include <windows.h>
#include <dinput.h>
int main(void) {
    void *input = NULL;
    return FAILED(DirectInput8Create(GetModuleHandle(NULL), 0x800, &IID_IDirectInput8W, &input, NULL));
}
""",check=True)
    log = game / 'Linux-Strikes-Back.log'
    def launch():
        log.unlink(missing_ok=True)
        subprocess.run(['wine',probe],cwd=game,check=True,timeout=45,
                       env=dict(os.environ,WINEDLLOVERRIDES='dinput8=n,b',WINEDEBUG='-all'))
        print(log.read_text())
        return log.read_text()
    hook = game / 'ScriptHookLSWSS.dll'
    hook.write_bytes(b'unknown')
    assert 'Unsupported' in launch() and hook.read_bytes()==b'unknown'
    for name, script in TARGETS.items():
        target = game / name
        src, = Path('..').glob(('ScripHook */ScripHook' if target == hook else target.stem+' *')+'/'+target.name)
        shutil.copy(src,target)
        expected = game / 'expected'
        subprocess.run([sys.executable,script,src,expected],check=True)
        assert "Script Hook loaded" in launch()
        assert target.read_bytes()==expected.read_bytes()
        assert Path(str(target)+'.lsb-original').read_bytes()==src.read_bytes()
    times = {p:p.stat().st_mtime_ns for p in game.rglob('*') if p.suffix in ('.dll','.lsb-original')}
    assert "Script Hook loaded" in launch()
    assert all(p.stat().st_mtime_ns==t for p,t in times.items())
    print('Drop checks passed')
