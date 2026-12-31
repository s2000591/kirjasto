"""Stereo float tests. Relative dB ratios use measured input, absolute peaks use 1 FS."""
import csv
from pathlib import Path
import numpy as np


def db(x):
    return round(float(20*np.log10(max(1.e-9, x))), 4)


def rms(x):
    return float(np.mean(x*x)**.5)


def gain(x):
    return db(rms(x[:, 2:])/max(1.e-12, rms(x[:, :2])))


def spectrum(x):
    return np.abs(np.fft.rfft(x)) * (2/len(x))


def line_ratio(x, freq, rate):
    # Coherent final 0.5 s, including odd-Hz tones via complex projection.
    v = x[len(x)//2:]
    phase = np.exp((-2j*np.pi*freq/rate)*np.arange(len(v)))
    amps = np.abs(phase @ v)
    return db(amps[2]/max(1.e-12, amps[0]))


def residual(x):
    # Includes interharmonics, modulation, transients and noise, not an alias-only figure.
    f = spectrum(x[-24000:, 2])
    return db(np.linalg.norm(np.delete(f, [0,3150,6300,9450])) / max(1.e-12,f[3150]))


def evaluate(folder):
    with (folder/'runs.csv').open(encoding='utf-8') as stream:
        runs = {r['test']:r for r in csv.DictReader(stream)}
    def read(key):
        x = np.fromfile(folder/(key+'.f32'), dtype='<f4').reshape(-1,4).astype(float)
        if len(x) < int(runs[key]['hz']) or not np.isfinite(x).all():
            raise ValueError('Bad data: '+key)
        return x
    a = read('normal')
    wet = a[:,2:]
    m = dict(latency=int(runs['normal']['latency']), cpu_pct=float(runs['normal']['cpu_pct']),
             max_us=float(runs['normal']['max_us']), gain_db=gain(a), peak_dbfs=db(abs(wet).max()),
             dc_avg=float(wet[:,0].mean()), silence_dbfs=db(abs(read('quiet')[:,2:]).max()))
    for key in ('repeat','bounce','odd','large'):
        m[key+'_null_db'] = db(rms(read(key)[:,2:]-wet)/max(1.e-12,rms(wet)))
    def impulse(key):
        x = read(key)
        peak = int(abs(x[:,2]).argmax()) if abs(x[:,2]).max()>1e-8 else None
        delay = int(runs[key]['latency'])
        aligned = np.zeros_like(x[:,:2])
        if 0 <= delay < len(x):
            aligned[delay:]=x[:len(x)-delay,:2]
        return (None if peak is None else peak-len(x)//4, db(np.max(abs(aligned-x[:,2:]))),
                db(abs(x[:,3]).max()))
    m['bypass_samples'],m['bypass_err_dbfs'],_ = impulse('bypass')
    for rate in (44100,48000,96000):
        s = str(rate)
        m['latency_'+s] = int(runs['pulse'+s]['latency'])
        m['peak_at_'+s],_,m['right_'+s+'_dbfs'] = impulse('pulse'+s)
        m['tone_'+s+'_db'] = line_ratio(read('tone'+s),1000,rate)
        mix = read('mix'+s)
        for f in (113,999,6101):
            m[f'g{f}_{s}_db'] = line_ratio(mix,f,rate)
    tone = spectrum(read('tone48000')[-24000:,2])
    m['h2_h5_dbc'] = db(np.linalg.norm(tone[1000:2501:500])/max(tone[500],1e-12))
    m['imd_1k_dbfs'] = db(spectrum(read('imd')[-24000:,2])[500])
    m['hf_residual_dbc'] = residual(read('hf'))
    m['hf_fundamental_dbfs'] = db(spectrum(read('hf')[-24000:,2])[3150])
    x=read('levels')
    for i in range(5):
        m[f'gain_at_{-36+9*i}_db']=gain(x[i*48000+36000:(i+1)*48000])
    x=read('resonance')
    for f in (350,1250,2500,6300):
        m[f'res_{f}_db']=line_ratio(x,f,48000)
    if 'limit0' in runs:
        for i in range(3):
            y=read('limit'+str(i))[12000:36000,2]
            # RMS to peak is exact for a pure sine. This only tests the steady Fs/4 probe.
            m[f'limit{i}_sine_peak_dbfs']=db(rms(y)*np.sqrt(2))
            m[f'limit{i}_sample_dbfs']=db(abs(y).max())
            # Exactly 9600 periods, interpolate the stationary stretch separately from the limiter.
            edge=read('edge'+str(i))[12000:36000,2]
            spec=np.fft.rfft(edge)
            spec[-1]*=.5
            m[f'edge{i}_64x_dbfs']=db(abs(np.fft.irfft(spec,64*len(edge))*64).max())
    if 'drive18_0' in runs:
        for i in range(4):
            y=read('drive18_'+str(i))
            f=spectrum(y[-24000:,2])
            m[f'drive18_{i}_3300_dbc']=db(f[1650]/max(1.e-12,f[3150]))
            m[f'drive18_{i}_residual_dbc']=residual(y)
    if 'auto0' in runs:
        for i in (0,1):
            m[f'auto{i}_gain_db']=gain(read('auto'+str(i))[-48000:])
    return m


def observations(m):
    # Never infer declared delay from the impulse peak of a wet effect.
    if m['bypass_err_dbfs'] > -80:
        yield 'bypass'
    if m['repeat_null_db'] > -80:
        yield 'variable'
    else:
        for key in ('odd','large','bounce'):
            if m[key+'_null_db'] > -60:
                yield key
    if m['silence_dbfs'] > -90:
        yield 'silence'
    if m['peak_dbfs'] <= -120:
        yield 'no_output'
    if m['peak_dbfs'] > 0:
        yield 'over_0'
    if abs(m['tone_44100_db']-m['tone_96000_db']) > 1:
        yield 'rate'
