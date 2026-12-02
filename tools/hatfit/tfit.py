# Sovittaa avoimen hatin kaistakohtaisen vaimenemisen (dr) ja moodien tason (lv) oikeaan näytteeseen.
# Tulostaa KORJAUKSET, jotka lisätään Drums.h:n Prof-rivin dr[18]- ja lv[18]-taulukoihin.
#   python3 mkexp.py ../../include/Drums.h exp/Drums.h && g++ -O2 -std=c++17 -I exp render.cpp -o rexp
#   python3 -I tfit.py [kierrokset]
# Älä aja kahta sovitusta rinnakkain samalla tulostiedostolla (tässä tiedosto on nimetty prosessin mukaan).
import sys, os, json; A = sys.argv[1:]
HERE = os.path.dirname(os.path.abspath(__file__)); sys.path.insert(0, HERE); from m import *
R = align(load(B + 'oh04.wav')); sp = round(30550 / 31570, 5)
KF = [400, 500, 630, 800, 1000, 1250, 1600, 2000, 2500, 3150, 4000, 5000, 6300, 8000, 10000, 12500, 14000, 15000]
TW = [(0.03, 0.08), (0.08, 0.14), (0.14, 0.2), (0.2, 0.27), (0.27, 0.34), (0.34, 0.41), (0.41, 0.5)]
tc = np.array([(a + b) / 2 for a, b in TW])
def bt(x):
    out = []
    for a, b in TW:
        s = x[int(a * fs):int(b * fs)]; S = np.abs(np.fft.rfft(s * np.hanning(len(s)))) ** 2 / len(s); f = np.fft.rfftfreq(len(s), 1 / fs)
        out.append([10 * np.log10(S[(f >= c * 2 ** (-1 / 6)) & (f < c * 2 ** (1 / 6))].sum() + 1e-20) for c in KF])
    z = np.array(out); return z - 10 * np.log10((10 ** (z[0] / 10)).sum())
r = bt(R)
def syn(dr, lv, seeds):
    for i in range(18): os.environ[f'X_DR{i}'] = str(dr[i]); os.environ[f'X_LV{i}'] = str(lv[i])
    return np.mean([bt(render(dict(speed=sp, seed=s), binary=HERE + '/rexp', out=f'/tmp/hatfit_{os.getpid()}.f32')) for s in seeds], 0)
def fit(iters=4, seeds=(909, 1, 2, 3, 4, 5)):
    dr = np.zeros(18); lv = np.zeros(18)
    for it in range(iters + 1):
        d = r - syn(dr, lv, seeds)
        p = np.array([np.polyfit(tc - 0.2, d[:, j], 1) for j in range(18)])   # kulma (dB/s) ja taso 0,2 s:n kohdalla
        print(it, 'rms %.2f | kulma rms %.1f | taso rms %.2f' % (np.sqrt((d ** 2).mean()), np.sqrt((p[:, 0] ** 2).mean()), np.sqrt((p[:, 1] ** 2).mean())), flush=True)
        if it == iters: break
        dr = np.clip(dr - 0.7 * p[:, 0], -45, 60); lv = np.clip(lv + 0.7 * p[:, 1], -12, 12)
    print('dr-korjaus', list(np.round(dr, 1))); print('lv-korjaus', list(np.round(lv, 2)))
    print('kaista    ' + ' '.join(f'{c / 1000:5.1f}' for c in KF))
    for i, (a, b) in enumerate(TW): print(f'{a:.2f}-{b:.2f} ' + ' '.join(f'{v:5.1f}' for v in d[i]))
if __name__ == '__main__': fit(int(A[0]) if A else 4)
