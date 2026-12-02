# Tekee Drums.h:sta kokeiluversion exp/Drums.h, jossa kaistakohtaisiin taulukoihin (Prof::dr, Prof::lv) voi lisätä
# korjauksia ympäristömuuttujilla X_DR0..17 (dB/s) ja X_LV0..17 (dB) kääntämättä uudelleen. tfit.py käyttää tätä.
#   python3 mkexp.py ../../include/Drums.h exp/Drums.h && g++ -O2 -std=c++17 -I exp render.cpp -o rexp
import sys, os
src, dst = sys.argv[1], sys.argv[2]
s = open(src).read()
def rep(a, b):
    global s
    assert a in s, 'ankkuri puuttuu: ' + a
    s = s.replace(a, b, 1)
rep('#include <vector>', '#include <vector>\n#include <cstdlib>\n#include <string>')
rep('        auto lowExtra = [&] (double f, double& gain) {',
    '        double xdr[18], xlv[18];\n'
    '        for (int i = 0; i < 18; ++i) { const char* a = getenv (("X_DR" + std::to_string (i)).c_str()); const char* b = getenv (("X_LV" + std::to_string (i)).c_str()); xdr[i] = a ? atof (a) : 0.0; xlv[i] = b ? atof (b) : 0.0; }\n'
    '        auto lowExtra = [&] (double f, double& gain) {')
rep('gain = std::pow (10.0, (interp (P.lv, fc) - ', 'gain = std::pow (10.0, (interp (P.lv, fc) + interp (xlv, fc) - ')
rep('return interp (P.dr, fc) * P.decay / dec;', 'return (interp (P.dr, fc) + interp (xdr, fc)) * P.decay / dec;')
os.makedirs(os.path.dirname(dst) or '.', exist_ok=True)
open(dst, 'w').write(s)
