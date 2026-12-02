import numpy as np, subprocess, glob, os, sys
from scipy.signal import correlate
R=sys.argv[1] if len(sys.argv) > 1 else 'Obscure Drum Machines/Hits'; fs=44100
def load(p):
    raw=subprocess.run(['ffmpeg','-v','error','-i',p,'-f','f32le','-ac','1','-'],capture_output=True).stdout
    return np.frombuffer(raw,np.float32).astype(float)
def find(pat): g=glob.glob(R+'/*/'+pat); return g[0] if g else None
def align(d,w):
    n=min(len(d),len(w),int(0.3*fs)); c=correlate(w[:n],d[:n],'full'); k=np.argmax(np.abs(c))-(n-1); return k
def edb(x,w=441):
    n=len(x)//w; return 20*np.log10(np.sqrt(np.mean(x[:n*w].reshape(n,w)**2,1))+1e-9)
for fxname,dryfmt,wetfmt,items in [
  ('DELAY','TR505 {}.wav','Moog Delay {}.wav',['Clap','Kick','Snare','Rim','Lo Cowbell|Cowbell Lo','Hi Conga|Conga Hi']),
  ('SPRING','Superdrums {}.wav','Spring Verb Superdrums {}.wav',['Clap','Kick','Snare','Rim','Hi Tom','Cymbal']),
  ('PHASER','Dr-110 {}.wav','Dr-110 Moog Phaser {}.wav',['Clap','Kick','Snare','Cymbal','Open Hat','Closed hat'])]:
    print('==',fxname)
    for it in items:
        a,b=(it.split('|')+[it])[:2]
        pd=find(dryfmt.format(a)); pw=find(wetfmt.format(b))
        if not pd or not pw: print(' missing',it,pd,pw); continue
        d=load(pd); w=load(pw); k=align(d,w)
        if k>0: w=w[k:]
        else: d=d[-k:]
        n=len(w); dd=np.zeros(n); dd[:min(n,len(d))]=d[:min(n,len(d))]
        g=np.dot(w[:2000],dd[:2000])/np.dot(dd[:2000],dd[:2000])
        res=w-g*dd   # märkä osuus (lineaarinen arvio)
        e=edb(res); ed=edb(dd*g)
        print(f' {it:12} lag {k:5} gain {g:.2f} len dry {len(d)/fs:.2f}s wet {len(w)/fs:.2f}s')
        np.save(f'/tmp/sr/fx/{fxname}_{a.replace(" ","")}.npy', np.vstack([dd*g,w]))
