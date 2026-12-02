import sys; sys.path.insert(0,__import__('os').path.dirname(__import__('os').path.abspath(__file__))); from m import *
R=align(load(B+'oh04.wav')); sp=round(30550/31570,5)
X=[render(dict(speed=sp,seed=s)) for s in (909,1,2,3,4,5)]
KF=[400,500,630,800,1000,1250,1600,2000,2500,3150,4000,5000,6300,8000,10000,12500,16000]
TW=[(0.03,0.08),(0.08,0.14),(0.14,0.2),(0.2,0.27),(0.27,0.34),(0.34,0.41),(0.41,0.5)]
def bt(x):
    out=[]
    for a,b in TW:
        s=x[int(a*fs):int(b*fs)]; S=np.abs(np.fft.rfft(s*np.hanning(len(s))))**2/len(s); f=np.fft.rfftfreq(len(s),1/fs)
        out.append([10*np.log10(S[(f>=c*2**(-1/6))&(f<c*2**(1/6))].sum()+1e-20) for c in KF])
    return np.array(out)
r=bt(R); s=np.mean([bt(x) for x in X],0)
r-=10*np.log10((10**(r[0]/10)).sum()); s-=10*np.log10((10**(s[0]/10)).sum())
tc=np.array([(a+b)/2 for a,b in TW])
print('kaista   '+' '.join(f'{c/1000:5.1f}' for c in KF))
for i,(a,b) in enumerate(TW): print(f'{a:.2f}-{b:.2f} '+' '.join(f'{v:5.1f}' for v in (r-s)[i]))
sr=[np.polyfit(tc,r[:,j],1)[0] for j in range(len(KF))]; ss=[np.polyfit(tc,s[:,j],1)[0] for j in range(len(KF))]
print('ref dB/s '+' '.join(f'{v:5.0f}' for v in sr)); print('syn dB/s '+' '.join(f'{v:5.0f}' for v in ss))
# kaksivaiheisuus: kulma alku (0.03-0.2) ja loppu (0.2-0.5)
for nm,z in (('ref',r),('syn',s)):
    print(nm,'alku '+' '.join(f'{np.polyfit(tc[:3],z[:3,j],1)[0]:5.0f}' for j in range(len(KF)))); print(nm,'loppu'+' '.join(f'{np.polyfit(tc[3:],z[3:,j],1)[0]:5.0f}' for j in range(len(KF))))
print('kokonaistaso ref',' '.join(f'{10*np.log10((10**(r[i]/10)).sum()):5.1f}' for i in range(len(TW)))); print('kokonaistaso syn',' '.join(f'{10*np.log10((10**(s[i]/10)).sum()):5.1f}' for i in range(len(TW))))
np.save('/tmp/hatfit_ref_bt.npy',r)
