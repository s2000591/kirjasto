import numpy as np, subprocess, sys
from scipy.signal import find_peaks
fs=44100
def meas_wet(r):
    W=441; n=len(r)//W; e=10*np.log10(np.mean(r[:n*W].reshape(n,W)**2,1)+1e-14); ip=int(np.argmax(e))
    j5=ip+np.argmax(e[ip:]<e[ip]-5); j35=ip+np.argmax(e[ip:]<e[ip]-35)
    rt=-60/((e[j35]-e[j5])/((j35-j5)*0.01)) if j35>j5 else 0
    S=np.abs(np.fft.rfft(r))**2; fr=np.fft.rfftfreq(len(r),1/fs); c=np.cumsum(S)/S.sum()
    return round(rt,2),[int(fr[np.searchsorted(c,q)]) for q in (0.1,0.5,0.9)]
def run(mode,dry,args):
    dry.astype(np.float32).tofile('/tmp/sr/fx/in.f32')
    subprocess.run(['/tmp/sr/fx/fxh',mode,'/tmp/sr/fx/in.f32','/tmp/sr/fx/out.f32']+[str(a) for a in args],check=True)
    return np.fromfile('/tmp/sr/fx/out.f32',np.float32).astype(float)
if __name__=='__main__':
    d,w=np.load('/tmp/sr/fx/SPRING_Clap.npy'); print('target', meas_wet(w-d))
    for L in (0.3,0.6):
      for tone in (0.2,0.4,0.6):
        y=run('spring',d,[L,3.0,tone,0.5,1]); print(L,tone,meas_wet(y))
