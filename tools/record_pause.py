"""Record the pause candidates, appending every change at once. Waits for the game; stops after 15 minutes."""
import pickle,time,os
H=[(int(a,16),int(p),int(u)) for a,p,u in (l.split() for l in open(os.path.join(os.path.dirname(os.path.abspath(__file__)),'..','knowledge','pause-candidates.txt')) if l[0]!='#')]
def game():
    for p in filter(str.isdigit,os.listdir('/proc')):
        try:
            if b'ScriptHookLSWSS.dll' in open(f'/proc/{p}/maps','rb').read(): return int(p)
        except OSError: pass
out=open('rec2.bin','wb'); end=time.time()+900; last=None; f=None; pid=None
while time.time()<end:
    if not f:
        pid=game()
        if not pid: time.sleep(2); continue
        f=open(f'/proc/{pid}/mem','rb',0); time.sleep(20)
    try:
        v=bytearray()
        for a,_,_ in H:
            f.seek(a); v+=f.read(1) or b'\xff'
    except OSError:
        f=None; continue
    if v!=last:
        pickle.dump((time.time(),pid,bytes(v)),out); out.flush(); last=v
    time.sleep(0.05)
