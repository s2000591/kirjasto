import numpy as np, subprocess
fs=44100
def load(p, sr=44100):
    raw=subprocess.run(['ffmpeg','-v','error','-i',p,'-f','f32le','-ac','1','-ar',str(sr),'-'],capture_output=True).stdout
    return np.frombuffer(raw,np.float32).astype(float)
def envdb(x,win=0.005,hop=0.005,sr=44100):
    w=int(win*sr); h=int(hop*sr); n=(len(x)-w)//h
    e=np.array([np.sqrt(np.mean(x[i*h:i*h+w]**2)) for i in range(n)])
    return 20*np.log10(e+1e-9)
def stft(x,n=1024,hop=256):
    w=np.hanning(n); fr=[np.abs(np.fft.rfft(x[i:i+n]*w)) for i in range(0,len(x)-n,hop)]
    return np.array(fr)
