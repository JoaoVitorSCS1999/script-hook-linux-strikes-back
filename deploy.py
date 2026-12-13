"""Copy drag-and-drop/ into the game folder, only when the game is closed.

Each file is written next to its target and renamed over it, so a file the game has mapped is never
rewritten in place. Usage: python3 -I deploy.py [--wait] [game folder]
"""
import filecmp, os, pathlib, shutil, sys, time

def running():
    for p in filter(str.isdigit, os.listdir('/proc')):
        try:
            if b'ScriptHookLSWSS.dll' in open(f'/proc/{p}/maps', 'rb').read():
                return True
            if open(f'/proc/{p}/comm').read().startswith('LEGOSTARWARS'):
                return True
        except OSError:
            pass
    return False

args = [a for a in sys.argv[1:] if a != '--wait']
game = pathlib.Path(args[0] if args else
                    '~/Games/Steam/steamapps/common/LEGO Star Wars - The Skywalker Saga').expanduser()
src = pathlib.Path(__file__).resolve().parent / 'drag-and-drop'
while running():
    if '--wait' not in sys.argv:
        sys.exit('the game is running: nothing copied')
    time.sleep(2)
for f in sorted(p for p in src.rglob('*') if p.is_file()):
    to = game / f.relative_to(src)
    if to.exists() and filecmp.cmp(f, to, shallow=False):
        continue
    to.parent.mkdir(parents=True, exist_ok=True)
    tmp = to.with_name(to.name + '.new')
    shutil.copyfile(f, tmp)
    os.replace(tmp, to)
    print('installed', f.relative_to(src))
