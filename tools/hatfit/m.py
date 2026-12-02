import sys, subprocess, os; sys.path.insert(0,__import__('os').path.dirname(__import__('os').path.abspath(__file__)))
sys.argv=[sys.argv[0]]
from lib import *
HERE=os.path.dirname(os.path.abspath(__file__))
B=os.environ.get('HATFIT_DATA','/tmp/bpb909/data/BPB Cassette 909/clean/')   # vertailunäytteet (EI repoon: lisenssi kieltää jakelun)
def align(x):
    i=np.argmax(np.abs(x)>0.02*np.abs(x).max()); return x[max(0,i-2):]
def flatten(x):
    e=envdb(x,0.01,0.01); t=np.arange(len(e))*0.01+0.005; m=(t>0.05)&(t<0.45); p=np.polyfit(t[m],e[m],1)
    tt=np.arange(len(x))/fs; return x*10**(-(p[0]*tt)/20), p[0]
def bandsig(y,lo,hi):
    Y=np.fft.rfft(y); f=np.fft.rfftfreq(len(y),1/fs); Y[(f<lo)|(f>=hi)]=0; return np.fft.irfft(Y,len(y))
def env1(s,ms):
    w=int(ms*0.001*fs); return np.sqrt(np.convolve(s*s,np.ones(w)/w,'same'))
FB=[1000,2000,4000,6000,8000,11000,14000]
SB=[(700,2000),(2000,4000),(4000,7000),(7000,11000),(11000,15000)]
UB=[(1400,2800),(2800,5600),(5600,9000),(9000,13000)]
def texture(x):
    y,sl=flatten(x); a,b=int(0.06*fs),int(0.46*fs); s=y[a:b]; n=len(s)
    X=np.abs(np.fft.rfft(s*np.hanning(n)))**2; f=np.fft.rfftfreq(n,1/fs)
    fl=[10*np.log10(np.exp(np.mean(np.log(X[(f>=c*0.84)&(f<c*1.19)]+1e-30)))/np.mean(X[(f>=c*0.84)&(f<c*1.19)])) for c in FB]
    h=n//2
    def res(q):
        Q=np.log(np.abs(np.fft.rfft(q*np.hanning(h)))**2+1e-20); return Q-np.convolve(Q,np.ones(41)/41,'same')
    r1,r2=res(s[:h]),res(s[h:2*h]); f2=np.fft.rfftfreq(h,1/fs)
    st=[np.corrcoef(r1[(f2>=lo)&(f2<hi)],r2[(f2>=lo)&(f2<hi)])[0,1] for lo,hi in SB]
    fu=[]
    for lo,hi in UB:
        e=20*np.log10(env1(bandsig(y,lo,hi),3.0)[a:b]+1e-9); e=e-np.polyval(np.polyfit(np.arange(len(e)),e,2),np.arange(len(e))); fu.append(e.std())
    k=np.mean(s[:n//2]**4)/np.mean(s[:n//2]**2)**2
    return dict(sl=sl,fl=np.array(fl),st=np.array(st),fu=np.array(fu),k=k)
FC=[400*2**(i/6) for i in range(0,36)]
def spec(x,t0,t1,frac=6):
    s=x[int(t0*fs):int(t1*fs)]; n=len(s); X=np.abs(np.fft.rfft(s*np.hanning(n)))**2; f=np.fft.rfftfreq(n,1/fs)
    return np.array([10*np.log10(X[(f>=c*2**(-0.5/frac))&(f<c*2**(0.5/frac))].sum()+1e-20) for c in FC if c<21000])
WINS=[(0,0.012),(0.012,0.05),(0.05,0.15),(0.15,0.3),(0.3,0.5)]
def profile(x):
    P=np.array([spec(x,a,b) for a,b in WINS]); return P-10*np.log10((10**(P[2]/10)).sum())
FCU=[c for c in FC if c<21000]
def proloss(P,R,fmax=20000):
    m=np.array(FCU)<fmax; d=(P-R)[:,m]; w=np.array([0.5,1,2,2,1.5])[:,None]
    return float(np.sqrt((w*d*d).sum()/(w.sum()*m.sum()))), np.sqrt((d*d).mean(1))
RATE0=30550.0
def loadp(p,ratio):
    raw=subprocess.run(['ffmpeg','-v','error','-i',p,'-af',f'asetrate={44100*ratio:.3f},aresample=44100:resampler=soxr','-f','f32le','-ac','1','-'],capture_output=True).stdout
    return np.frombuffer(raw,np.float32).astype(float)
def refs(pitched=True):
    return [align(loadp(B+k+'.wav',31570.0/RATE0) if pitched else load(B+k+'.wav')) for k in ['oh03','oh04']]
def render(args,dec=10,out='/tmp/hatfit_t.f32',binary=HERE+'/render'):
    subprocess.run([binary,out,'44100',str(dec)]+[f'{k}={v}' for k,v in args.items()],check=True)
    return align(np.fromfile(out,np.float32).astype(float))
_R=None
def reftex():
    global _R
    if _R is None: _R=texture(refs()[0])
    return _R
def texloss(t):
    r=reftex(); return float(np.mean((t['fl']-r['fl'])**2)/4 + np.mean((t['st']-r['st'])**2)*40 + np.mean((t['fu']-r['fu'])**2)*20)
def fmt(t): return 'fl '+' '.join(f'{v:5.1f}' for v in t['fl'])+' | st '+' '.join(f'{v:4.2f}' for v in t['st'])+' | fu '+' '.join(f'{v:4.2f}' for v in t['fu'])+f" | k {t['k']:.2f} sl {t['sl']:.0f}"

GB=[(1400,3000),(3000,5000),(5000,8000),(8000,11000)]
def fine(x):
    y,_=flatten(x); s=y[int(0.03*fs):int(0.49*fs)]; n=1<<15
    X=np.log(np.abs(np.fft.rfft(s*np.hanning(len(s)),n))**2+1e-20); return X-np.convolve(X,np.ones(61)/61,'same')
_F=None
def fprint(x):
    global _F
    if _F is None: _F=fine(refs()[0])
    a=fine(x); f=np.fft.rfftfreq(1<<15,1/fs)
    return np.array([np.corrcoef(a[(f>=lo)&(f<hi)],_F[(f>=lo)&(f<hi)])[0,1] for lo,hi in GB])
