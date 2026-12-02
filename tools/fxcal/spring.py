import numpy as np, glob
from scipy.signal import find_peaks, stft
fs=44100
for f in sorted(glob.glob('/tmp/sr/fx/SPRING_*.npy')):
    d,w=np.load(f); r=w-d
    W=441; n=len(r)//W; e=10*np.log10(np.mean(r[:n*W].reshape(n,W)**2,1)+1e-14); ip=int(np.argmax(e))
    # RT: lineaarinen sovitus -5..-35 dB
    j5=ip+np.argmax(e[ip:]<e[ip]-5); j35=ip+np.argmax(e[ip:]<e[ip]-35)
    slope=(e[j35]-e[j5])/((j35-j5)*0.01) if j35>j5 else 0
    rt=-60/slope if slope<0 else 0
    S=np.abs(np.fft.rfft(r))**2; fr=np.fft.rfftfreq(len(r),1/fs); c=np.cumsum(S)/S.sum()
    b10,b50,b90=[fr[np.searchsorted(c,q)] for q in (0.1,0.5,0.9)]
    # kaikujen väli: residuaalin verhon (1 ms) autokorrelaatio 10..120 ms
    W2=44; m=len(r)//W2; ev=np.sqrt(np.mean(r[:m*W2].reshape(m,W2)**2,1)); ev=ev[:int(1.0*fs/W2)]; ev=ev-ev.mean()
    ac=np.correlate(ev,ev,'full')[len(ev)-1:]; ac/=ac[0]
    pk,_=find_peaks(ac[10:150],prominence=0.03); lags=[(int(p+10),round(float(ac[p+10]),2)) for p in pk][:4]
    # dispersio: residuaalin ensimmäisen 150 ms painopiste ajassa taajuuskaistoittain
    disp=[]
    for lo,hi in [(200,500),(500,1000),(1000,2000),(2000,4000)]:
        sos=None
        F=np.fft.rfft(r[:int(0.25*fs)]); ff=np.fft.rfftfreq(int(0.25*fs),1/fs); F[(ff<lo)|(ff>hi)]=0; y=np.fft.irfft(F,int(0.25*fs))
        en=y**2; tt=np.arange(len(y))/fs; disp.append(round(float((tt*en).sum()/en.sum())*1000))
    print(f.split('/')[-1][7:-4], 'RT60 %.2f s'%rt, 'band10/50/90', int(b10),int(b50),int(b90), 'echo lags ms', lags, 'time centroid by band', disp)
