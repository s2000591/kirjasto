import sys; A=sys.argv[1:]
import sys; sys.path.insert(0,__import__('os').path.dirname(__import__('os').path.abspath(__file__))); from m import *
import m
SEEDS=[int(v) for v in A] if A else (909,1,2,3)
R=align(load(B+'oh04.wav')); sp=round(30550/31570,5); m._R=texture(R); Rp=profile(R)
X=[render(dict(speed=sp,seed=s)) for s in SEEDS]
def sp3(x,a,b):
    s=x[int(a*fs):int(b*fs)]; n=len(s); S=np.abs(np.fft.rfft(s*np.hanning(n)))**2; f=np.fft.rfftfreq(n,1/fs)
    fc=[250*2**(i/3) for i in range(20)]
    v=np.array([10*np.log10(S[(f>=c*2**(-1/6))&(f<c*2**(1/6))].sum()+1e-20) for c in fc]); return fc,v-10*np.log10((10**(v/10)).sum())
for a,b in [(0.0,0.05),(0.05,0.2),(0.2,0.5),(0,0.5)]:
    fc,r=sp3(R,a,b); s=np.mean([sp3(x,a,b)[1] for x in X],0)
    print(f'{a}-{b} ref-syn',' '.join(f'{v:4.1f}' for v in r-s))
def cen(x,a,b):
    s=x[int(a*fs):int(b*fs)]; S=np.abs(np.fft.rfft(s*np.hanning(len(s))))**2; f=np.fft.rfftfreq(len(s),1/fs); return (f*S).sum()/S.sum()
for a,b in [(0,0.05),(0.05,0.2),(0.2,0.5)]: print('painopiste',a,b,'ref %.0f syn %.0f'%(cen(R,a,b),np.mean([cen(x,a,b) for x in X])))
T=[texture(x) for x in X]; pl=[proloss(profile(x),Rp) for x in X]
print('tex %.2f spek %.2f ('%(np.mean([texloss(t) for t in T]),np.mean([p[0] for p in pl])),' '.join(f'{v:.1f}' for v in np.mean([p[1] for p in pl],0)),')')
