# Suljetun hatin mittarit ja sovitus (vertailu: hh04.wav). Käyttö: python3 -I closed.py [fit N | peaks]
import sys, os, json; A = sys.argv[1:]
HERE = os.path.dirname(os.path.abspath(__file__)); sys.path.insert(0, HERE); from m import *
R = align(load(B + 'hh04.wav')); sp = round(30550 / 31570, 5)
VCA = float(os.environ.get('HH_VCA', '0.36'))
KF = [400, 500, 630, 800, 1000, 1250, 1600, 2000, 2500, 3150, 4000, 5000, 6300, 8000, 10000, 12500, 14000, 15000]
TW = [(0.006, 0.022), (0.022, 0.042), (0.042, 0.066), (0.066, 0.095), (0.095, 0.13), (0.13, 0.175)]
tc = np.array([(a + b) / 2 for a, b in TW]); T0 = 0.014
def bt(x):
    out = []
    for a, b in TW:
        s = x[int(a * fs):int(b * fs)]; S = np.abs(np.fft.rfft(s * np.hanning(len(s)))) ** 2 / len(s); f = np.fft.rfftfreq(len(s), 1 / fs)
        out.append([10 * np.log10(S[(f >= c * 2 ** (-1 / 6)) & (f < c * 2 ** (1 / 6))].sum() + 1e-20) for c in KF])
    z = np.array(out); return z - 10 * np.log10((10 ** (z[0] / 10)).sum())
def flat1(x, a=0.008, b=0.17):
    e = envdb(x, 0.004, 0.004); t = np.arange(len(e)) * 0.004 + 0.002; m = (t > 0.01) & (t < 0.17); p = np.polyfit(t[m], e[m], 1)
    y = x * 10 ** (-(p[0] * np.arange(len(x)) / fs) / 20); return y[int(a * fs):int(b * fs)], p[0]
FBc = [1000, 2000, 4000, 6000, 8000, 11000, 14000]; SBc = [(700, 2000), (2000, 4000), (4000, 7000), (7000, 11000), (11000, 15000)]
def tex(x):
    s, sl = flat1(x); n = len(s); X = np.abs(np.fft.rfft(s * np.hanning(n))) ** 2; f = np.fft.rfftfreq(n, 1 / fs)
    fl = [10 * np.log10(np.exp(np.mean(np.log(X[(f >= c * 0.84) & (f < c * 1.19)] + 1e-30))) / np.mean(X[(f >= c * 0.84) & (f < c * 1.19)])) for c in FBc]
    h = n // 2
    def res(q):
        Q = np.log(np.abs(np.fft.rfft(q * np.hanning(h))) ** 2 + 1e-20); return Q - np.convolve(Q, np.ones(21) / 21, 'same')
    r1, r2 = res(s[:h]), res(s[h:2 * h]); f2 = np.fft.rfftfreq(h, 1 / fs)
    st = [np.corrcoef(r1[(f2 >= lo) & (f2 < hi)], r2[(f2 >= lo) & (f2 < hi)])[0, 1] for lo, hi in SBc]
    return np.array(fl), np.array(st), sl
SEG = [0, 0.5, 1, 1.5, 2, 3, 4, 6, 8, 12, 16, 24, 32]
def onset(x):
    body = np.sqrt(np.mean(x[int(0.02 * fs):int(0.04 * fs)] ** 2))
    return np.array([20 * np.log10(np.sqrt(np.mean(x[int(a * fs / 1000):max(int(a * fs / 1000) + 2, int(b * fs / 1000))] ** 2)) / body + 1e-9) for a, b in zip(SEG[:-1], SEG[1:])])
def cen(x, a, b):
    s = x[int(a * fs):int(b * fs)]; S = np.abs(np.fft.rfft(s * np.hanning(len(s)))) ** 2; f = np.fft.rfftfreq(len(s), 1 / fs); return (f * S).sum() / S.sum()
BIN = os.environ.get('HH_BIN', HERE + '/render')
def syn1(seed, extra={}):
    return render(dict(dict(type=0, speed=sp, seed=seed), **extra), dec=VCA, binary=BIN, out=f'/tmp/hatfit_{os.getpid()}.f32')
def report(seeds=(909, 1, 2, 3), extra={}):
    X = [syn1(s, extra) for s in seeds]
    r = bt(R); d = r - np.mean([bt(x) for x in X], 0)
    fr, sr, slr = tex(R); T = [tex(x) for x in X]; fl = np.mean([t[0] for t in T], 0); st = np.mean([t[1] for t in T], 0)
    orf = onset(R); os_ = np.mean([onset(x) for x in X], 0)
    print('kaistat rms %.2f dB | vaimeneminen ref %.0f syn %.0f dB/s' % (np.sqrt((d ** 2).mean()), slr, np.mean([t[2] for t in T])))
    print('kaista    ' + ' '.join(f'{c / 1000:5.1f}' for c in KF))
    for i, (a, b) in enumerate(TW): print(f'{a:.3f}-{b:.3f} ' + ' '.join(f'{v:5.1f}' for v in d[i]))
    print('fl ref', ' '.join(f'{v:5.1f}' for v in fr), '| syn', ' '.join(f'{v:5.1f}' for v in fl), '| rms %.2f' % np.sqrt(np.mean((fr - fl) ** 2)))
    print('st ref', ' '.join(f'{v:5.2f}' for v in sr), '| syn', ' '.join(f'{v:5.2f}' for v in st))
    print('aluke ref', ' '.join(f'{v:5.1f}' for v in orf)); print('aluke syn', ' '.join(f'{v:5.1f}' for v in os_), '| rms %.2f' % np.sqrt(np.mean((orf - os_) ** 2)))
    print('painopiste', ' '.join('%.0f/%.0f' % (cen(R, a, b), np.mean([cen(x, a, b) for x in X])) for a, b in [(0, 0.02), (0.02, 0.07), (0.07, 0.17)]))
def fit(iters=4, seeds=(909, 1, 2, 3, 4, 5)):
    r = bt(R); dr = np.zeros(18); lv = np.zeros(18)
    for it in range(iters + 1):
        for i in range(18): os.environ[f'X_DR{i}'] = str(dr[i]); os.environ[f'X_LV{i}'] = str(lv[i])
        d = r - np.mean([bt(render(dict(type=0, speed=sp, seed=s), dec=VCA, binary=HERE + '/rexp', out=f'/tmp/hatfit_{os.getpid()}.f32')) for s in seeds], 0)
        p = np.array([np.polyfit(tc - T0, d[:, j], 1) for j in range(18)])
        print(it, 'rms %.2f | kulma rms %.1f | taso rms %.2f' % (np.sqrt((d ** 2).mean()), np.sqrt((p[:, 0] ** 2).mean()), np.sqrt((p[:, 1] ** 2).mean())), flush=True)
        if it == iters: break
        dr = np.clip(dr - 0.6 * p[:, 0], -150, 200); lv = lv + 0.7 * p[:, 1]; lv = np.clip(lv - lv.mean(), -14, 14)
    print('dr-korjaus', [float(v) for v in np.round(dr, 0)]); print('lv-korjaus', [float(v) for v in np.round(lv, 1)])
def peaks():
    from scipy.signal import find_peaks
    s, _ = flat1(R, 0.008, 0.2); n = 1 << 16; X = np.abs(np.fft.rfft(s * np.hanning(len(s)), n)); f = np.fft.rfftfreq(n, 1 / fs); L = 20 * np.log10(X + 1e-12); df = f[1] - f[0]
    med = np.empty_like(L)
    for c in range(0, len(f), 32):
        lo = int(f[c] * 2 ** (-1 / 6) / df); hi_ = int(f[c] * 2 ** (1 / 6) / df) + 2; med[c:c + 32] = np.median(L[max(1, lo):hi_])
    pk, _ = find_peaks(L, distance=int(25 / df), prominence=6); pk = pk[(f[pk] > 350) & (f[pk] < 15000)]
    h = len(s) // 2; Xa = np.abs(np.fft.rfft(s[:h] * np.hanning(h), n)); Xb = np.abs(np.fft.rfft(s[h:2 * h] * np.hanning(h), n))
    rows = sorted([(f[i], L[i], L[i] - med[i], 20 * np.log10(Xb[i - 3:i + 4].max() / Xa[i - 3:i + 4].max())) for i in pk], key=lambda r: -r[1])
    print('huippuja', len(rows), 'yli 9 dB:', sum(1 for r in rows if r[2] > 9), 'yli 12 dB:', sum(1 for r in rows if r[2] > 12))
    top = [r for r in rows if r[2] > 9][:48]; mx = top[0][1]; hd = h / fs
    # rom-taajuuteen 31570 skaalattuna (kone 30550): hz * 31570/30550; late = dB/s ero puoliskojen välillä
    tab = sorted([(r[0] * 31570 / 30550, r[1] - mx, r[3] / hd) for r in top])
    print('static const Partial closed[] = { ' + ', '.join('{ %.0f, %.1f, %.0f }' % t for t in tab) + ' };'); print(len(tab))
if __name__ == '__main__':
    if A and A[0] == 'fit': fit(int(A[1]) if len(A) > 1 else 4)
    elif A and A[0] == 'peaks': peaks()
    else: report()
