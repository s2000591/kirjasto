import numpy as np, glob
from scipy.signal import find_peaks
fs=44100
for f in sorted(glob.glob('/tmp/sr/fx/DELAY_*.npy')):
    d,w=np.load(f); w=w/np.abs(w).max()
    # verhokäyrä 2 ms
    W=88; n=len(w)//W; e=np.sqrt(np.mean(w[:n*W].reshape(n,W)**2,1)); edb=20*np.log10(e+1e-9)
    pk,pr=find_peaks(edb,prominence=4,distance=20)
    t=[(round(p*2), round(edb[p],1)) for p in pk if edb[p]>-60][:10]
    # repeats' spectrum: centroid in 40 ms window at each peak
    cen=[]
    for p in pk[:6]:
        s=w[p*W:p*W+int(0.04*fs)]
        if len(s)<100: break
        S=np.abs(np.fft.rfft(s*np.hanning(len(s))))**2; fr=np.fft.rfftfreq(len(s),1/fs); cen.append(round(float((fr*S).sum()/S.sum())))
    print(f.split('/')[-1], t, 'cen', cen)
