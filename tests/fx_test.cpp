// Efektien testit: äärellisyys, multibandin tasainen summa, särötyyppien tasot.
// g++ -std=c++17 -O2 -Iinclude tests/fx_test.cpp -o fx_test && ./fx_test
#include "Fx.h"
#include <complex>
#include <cstdio>
#include <random>
#include <utility>
#include <vector>
using namespace kfx;

static int fails = 0;
static void check(bool ok, const char* what) { std::printf("%s %s\n", ok ? "  ok  " : "  FAIL", what); if (!ok) ++fails; }

int main()
{
    const double fs = 48000;
    { // multiband ~0: summa tasainen (LR4)
        Multiband m; m.prepare(fs); m.set(1e-6, 0);
        const int N = 1 << 14; std::vector<double> y(N);
        for (int i = 0; i < N; ++i) y[i] = 100.0 * m.process(i == 0 ? 0.01 : 0.0); // pieni impulssi: pehmeä katto ei vaikuta
        double worst = 0;
        for (double f : { 40.0, 150.0, 1000.0, 2500.0, 12000.0 })
        {
            std::complex<double> H = 0;
            for (int i = 0; i < N; ++i) H += y[i] * std::polar(1.0, -2 * kPiFx * f * i / fs);
            worst = std::max(worst, std::abs(20 * std::log10(std::abs(H))));
        }
        char b[96]; std::snprintf(b, 96, "multiband-jako summautuu tasaiseksi (poikkeama %.2f dB)", worst);
        check(worst < 0.3, b);
    }
    { // kaikki särötyypit + kaista + EQ + phaser + multiband: äärellinen ja rajattu
        std::mt19937 r(3); std::uniform_real_distribution<double> U(-1, 1);
        for (int t = 0; t < dCount; ++t)
        {
            Dist d; d.prepare(fs); d.set(1.0, 0.7, 1.0, t, 600, 1.0);
            Eq3 e; e.prepare(fs); e.set(12, -12, 12);
            Phaser p; p.prepare(fs); p.set(1, 5, 0.95);
            Multiband m; m.prepare(fs); m.set(1, 1);
            bool fin = true; double pk = 0;
            for (int i = 0; i < 96000; ++i)
            {
                double x = 0.8 * std::sin(i * 0.01) + 0.3 * U(r);
                double y = m.process(p.process(e.process(d.process((float)x)), i / fs * 2));
                fin &= std::isfinite(y); pk = std::max(pk, std::abs(y));
            }
            char b[96]; std::snprintf(b, 96, "särötyyppi %d koko ketjussa: huippu %.2f", t, pk);
            check(fin && pk < 4.0, b);
        }
    }
    { // pedaalimallit: tasot lähellä toisiaan, luonne-erot
        const double sr = 48000;
        auto sine = [&](int t, double d, double tn, double f, double amp, double probe) {
            Dist ds; ds.prepare(sr); ds.set(d, tn, 1.0, t, 600, 0);
            std::complex<double> acc = 0; double e = 0; const int n = 48000;
            for (int i = 0; i < n; ++i) { const double y = ds.process((float)(amp * std::sin(2 * kPiFx * f * i / sr)));
                if (i >= n / 2) { acc += y * std::polar(1.0, -2 * kPiFx * probe * i / sr); e += y * y; } }
            return std::pair<double, double>(20 * std::log10(2.0 * std::abs(acc) / (n / 2) + 1e-12), 10 * std::log10(e / (n / 2) + 1e-20)); };
        // tasot: sini 110 Hz, keskiasetukset
        const double ref = sine(dRat, 0.6, 0.5, 110, 0.4, 110).second;
        for (int t = dTs808; t < dCount; ++t)
        {
            const double l = sine(t, 0.6, 0.5, 110, 0.4, 110).second;
            char b[96]; std::snprintf(b, 96, "%s: taso %.1f dB RATiin verrattuna", distTypeName(t), l - ref);
            check(std::abs(l - ref) < 6.0, b);
        }
        { // Octavia: 220 Hz sisään -> 440 Hz vahvempi kuin 220 Hz
            const double f1 = sine(dOctavia, 0.5, 0.8, 220, 0.4, 220).first, f2 = sine(dOctavia, 0.5, 0.8, 220, 0.4, 440).first;
            char b[96]; std::snprintf(b, 96, "Octavia: oktaavi ylös (440 Hz %.1f dB, 220 Hz %.1f dB)", f2, f1);
            check(f2 > f1 + 6, b);
        }
        { // Fuzz Face: hiljainen signaali, bias alhaalla -> pätkii (paljon hiljaisempi kuin bias ylhäällä)
            const double lo = sine(dFuzzFace, 0.6, 0.0, 110, 0.06, 110).second, hi = sine(dFuzzFace, 0.6, 1.0, 110, 0.06, 110).second;
            char b[96]; std::snprintf(b, 96, "Fuzz Face: matala bias kuristaa hiljaiset (%.1f vs %.1f dB)", lo, hi);
            check(lo < hi - 6, b);
        }
        { // HM-2: sävy nostaa 1.4 kHz:n aluetta
            const double a = sine(dHm2, 0.6, 0.0, 1400.0 / 3, 0.4, 1400).first, c = sine(dHm2, 0.6, 1.0, 1400.0 / 3, 0.4, 1400).first;
            char b[96]; std::snprintf(b, 96, "HM-2: sävy 1 nostaa 1.4 kHz (%.1f -> %.1f dB)", a, c);
            check(c > a + 6, b);
        }
        { // TS808: basso kulkee puhtaammin kuin RATissa
            for (int t : { (int)dTs808 })
            {
                const double dd = t == dKlon ? 0.5 : 0.8;   // Klon: puhdas sekoittuu mukaan keskiasetuksilla
                auto [h1, tot] = sine(t, dd, 0.5, 60, 0.3, 60);
                auto [r1, rtot] = sine(dRat, dd, 0.5, 60, 0.3, 60);
                // yläsävelten osuus kokonaistehosta (dB): pienempi = puhtaampi basso
                auto harm = [](double h, double tot) { return 10 * std::log10(std::max(1e-9, 1.0 - std::pow(10.0, (h - 3.0 - tot) / 10.0))); };
                const double hT = harm(h1, tot), hR = harm(r1, rtot);
                char b[112]; std::snprintf(b, 112, "%s: 60 Hz:n yläsävelet %.1f dB kokonaistehosta (RAT %.1f)", distTypeName(t), hT, hR);
                check(hT < hR - 3.0, b);
            }
        }
    }
    { // Exciter ja Ensemble: määrä 0 = bittitarkasti ohi, äärellinen, exciter lisää diskanttia
        Exciter ex; ex.prepare(48000); ex.set(0.0);
        Ensemble en; en.prepare(48000); en.set(0.0);
        bool same = true;
        for (int i = 0; i < 4800; ++i) { const float x = (float)std::sin(i * 0.05); float l = x, r = x; ex.process(l, r); en.process(l, r); same &= l == x && r == x; }
        check(same, "Exciter/Ensemble 0 = ohi");
        auto hiE = [](double amt) {
            Exciter e; e.prepare(48000); e.set(amt);
            std::complex<double> h2 = 0, h3 = 0;
            for (int i = 0; i < 48000; ++i) { float l = (float)(0.3 * std::sin(2 * kPiFx * 2000.0 * i / 48000)), r = l; e.process(l, r);
                if (i >= 24000) { h2 += (double)l * std::polar(1.0, -2 * kPiFx * 4000.0 * i / 48000); h3 += (double)l * std::polar(1.0, -2 * kPiFx * 6000.0 * i / 48000); } }
            return 20 * std::log10((std::abs(h2) + std::abs(h3)) / 12000.0 + 1e-12); };
        const double a = hiE(0.0), b = hiE(1.0);
        char buf[96]; std::snprintf(buf, 96, "Exciter lisää yläsäveliä 4 ja 6 kHz (%.1f -> %.1f dB)", a, b);
        check(b > a + 10, buf);
        Ensemble e2; e2.prepare(48000); e2.set(1.0); bool fin = true; double pk = 0, d = 0;
        for (int i = 0; i < 96000; ++i) { float l = (float)std::sin(i * 0.03), r = l; e2.process(l, r); fin &= std::isfinite(l); pk = std::max(pk, (double)std::abs(l)); if (i > 48000) d += std::abs(l - r); }
        std::snprintf(buf, 96, "Ensemble: rajattu (huippu %.2f) ja leventää (L-R %.3f)", pk, d / 48000);
        check(fin && pk < 1.5 && d / 48000 > 0.02, buf);
    }
    { // 5.12.2026: OversamplerX (2x / 4x / 8x) viive on tasan latency(); exciterin kuiva on kohdistettu; särö 8x
        auto lat = [] (auto& o, int L) { double err = 0; for (int i = 0; i < 4000; ++i) { const double y = o.process(std::sin(2 * kPiFx * 500 * i / 48000.0), [] (double v) { return v; });
            if (i > 300) err = std::max(err, std::abs(y - std::sin(2 * kPiFx * 500 * (i - L) / 48000.0))); } return err; };
        kh::OversamplerX<2> o2; kh::OversamplerX<4> o4; kh::OversamplerX<8> o8;
        check(lat(o2, 31) < 1e-4 && lat(o4, 37) < 1e-4 && lat(o8, 38) < 1e-4, "OversamplerX: viive 31 / 37 / 38 näytettä");
        // tilallinen funktio saa näytteet aikajärjestyksessä (argumenttien laskentajärjestys ei saa vaikuttaa)
        kh::OversamplerX<8> o; int n = 0; bool ordered = true; double prev = -1;
        for (int i = 0; i < 100; ++i) o.process(0.0, [&] (double v) { const double id = n++; ordered &= id > prev; prev = id; return v; });
        check(ordered && n == 800, "OversamplerX: 8 kutsua näytettä kohti järjestyksessä");
        Exciter e; e.prepare(48000); e.set(1e-9, 3000); double err = 0;
        for (int i = 0; i < 3000; ++i) { float l = (float) std::sin(i * 0.07), r = l; e.process(l, r); if (i > 200) err = std::max(err, (double) std::abs(l - std::sin((i - Exciter::latency()) * 0.07))); }
        check(err < 1e-5 && Exciter::latency() == 37, "Exciter: kuiva viivästetty latency() näytettä");
        check(Dist::kOs == 8 && Dist::latency() == 38, "Dist: 8x-ylinäytteistys, viive 38");
    }
    std::printf(fails ? "%d VIRHETTÄ\n" : "KAIKKI OK\n", fails);
    return fails ? 1 : 0;
}
