import sys,json; sys.path.insert(0,__import__('os').path.dirname(__import__('os').path.abspath(__file__))); from m import *
from scipy.signal import find_peaks
rs=refs()
def hi(x,t0,t1,nfft=1<<17):
    y,_=flatten(x); s=y[int(t0*fs):int(t1*fs)]; X=np.abs(np.fft.rfft(s*np.hanning(len(s)),nfft)); return X, np.fft.rfftfreq(nfft,1/fs)
X=np.mean([hi(r,0.03,0.49)[0] for r in rs],0); f=hi(rs[0],0.03,0.49)[1]
L=20*np.log10(X+1e-12)
# local median in +-1/6 oct
df=f[1]-f[0]; med=np.empty_like(L)
idx=np.arange(len(f)); 
for c in range(0,len(f),64):
    lo=int(f[c]*2**(-1/6)/df); hi_=int(f[c]*2**(1/6)/df)+2; med[c:c+64]=np.median(L[max(1,lo):hi_])
pk,pr=find_peaks(L,distance=int(12/df),prominence=6)
m=(f[pk]>350)&(f[pk]<15000); pk=pk[m]
ex=L[pk]-med[pk]
# early/late amplitude for decay
Xa=np.mean([hi(r,0.03,0.26)[0] for r in rs],0); Xb=np.mean([hi(r,0.26,0.49)[0] for r in rs],0)
tot=10*np.log10((X[(f>350)&(f<15000)]**2).sum())
rows=[(f[i],L[i],e,20*np.log10(Xb[i-2:i+3].max()/Xa[i-2:i+3].max())) for i,e in zip(pk,ex)]
rows.sort(key=lambda r:-r[1])
print('huippuja',len(rows),' yli 9 dB:',sum(1 for r in rows if r[2]>9))
# energy share of top N peaks (approx: peak bin power * ENBW)
for N in [20,40,80]:
    top=rows[:N]; print(N,'vahvinta: taajuudet',' '.join(f'{r[0]:.0f}' for r in sorted(top)[:N]))
print('top 30: f, taso suhteessa max, ylitys, myöh/aik dB'); 
for r in rows[:30]: print(f' {r[0]:7.1f} {r[1]-rows[0][1]:6.1f} {r[2]:5.1f} {r[3]:5.1f}')
json.dump([list(map(float,r)) for r in rows],open('/tmp/hatfit_peaks.json','w'))
