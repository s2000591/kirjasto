import numpy as np
from scipy.signal import stft, find_peaks
from scipy.ndimage import uniform_filter1d, uniform_filter
fs=44100
for nm in ['Cymbal','Clap','Snare']:
    d,w=np.load(f'/tmp/sr/fx/PHASER_{nm}.npy')
    f,t,D=stft(d,fs,nperseg=4096,noverlap=4096-882); _,_,Wm=stft(w,fs,nperseg=4096,noverlap=4096-882)
    lev=20*np.log10(np.abs(Wm).sum(0)+1e-9); ok=lev>lev.max()-30
    dryavg=10*np.log10((np.abs(D[:,ok])**2).mean(1)+1e-12)
    Wd=10*np.log10(uniform_filter(np.abs(Wm)**2,(9,3))+1e-12)
    band=(f>100)&(f<8000)
    print(nm)
    for j in np.where(ok)[0][::2][:30]:
        r=Wd[band,j]-dryavg[band]; r=r-np.median(r)
        r=uniform_filter1d(r,9)
        pk,pp=find_peaks(-r,prominence=6,distance=20)
        print('  ',round(t[j]*1000),[ (int(f[band][p]),round(float(-r[p]),0)) for p in pk][:4])
