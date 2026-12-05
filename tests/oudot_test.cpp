// Spectral.h ja Oudot.h: toiminta, rajat ja äärellisyys.
// g++ -std=c++17 -O2 -Iinclude tests/oudot_test.cpp -o oudot_test && ./oudot_test
#include "Spectral.h"
#include "Oudot.h"
#include <chrono>
#include <cstdio>
#include <functional>
#include <string>
#include <vector>

static int fails = 0;
static void check (bool ok, const std::string& what) { std::printf ("%s %s\n", ok ? "  ok  " : "  FAIL", what.c_str()); if (! ok) ++fails; }
static const double FS = 48000, PI = 3.14159265358979323846;
static std::string f2 (double v) { char b[32]; std::snprintf (b, sizeof b, "%.3g", v); return b; }

// sinin amplitudi taajuudella f (projektio)
static double amp (const std::vector<float>& x, size_t a, size_t b, double f)
{
    double c = 0, s = 0;
    for (size_t i = a; i < b; ++i) { c += x[i] * std::cos (2 * PI * f * i / FS); s += x[i] * std::sin (2 * PI * f * i / FS); }
    return 2.0 * std::sqrt (c * c + s * s) / (double) (b - a);
}
static double rms (const std::vector<float>& x, size_t a, size_t b)
{
    double s = 0; for (size_t i = a; i < b; ++i) s += (double) x[i] * x[i];
    return std::sqrt (s / std::max<size_t> (1, b - a));
}
static bool finite (const std::vector<float>& x) { for (float v : x) if (! std::isfinite (v)) return false; return true; }
static double peak (const std::vector<float>& x) { double p = 0; for (float v : x) p = std::max (p, (double) std::abs (v)); return p; }

template <class T>
static void run (T& fx, const std::function<float (int)>& src, int n, std::vector<float>& L, std::vector<float>& R)
{
    L.resize ((size_t) n); R.resize ((size_t) n);
    for (int i = 0; i < n; ++i) { float l = src (i), r = l; fx.process (l, r); L[(size_t) i] = l; R[(size_t) i] = r; }
}

int main()
{
    kfx::rv::Rng g (5);
    auto noise = [&] (int) { return (float) (0.3 * g.bi()); };
    auto saw = [] (int i) { double p = std::fmod (i * 200.0 / FS, 1.0); return (float) (0.4 * (2 * p - 1)); };
    std::vector<float> L, R;

    // ---------------------------------------------------------------- STFT-runko
    {
        kfx::Stft2 st; st.prepare (1024);
        std::vector<float> in, out;
        for (int i = 0; i < 20000; ++i)
        {
            float l = (float) (0.5 * std::sin (2 * PI * 437 * i / FS) + 0.2 * g.bi()), r = l;
            in.push_back (l);
            st.process (l, r, [] (std::complex<float>*, std::complex<float>*, int) {});
            out.push_back (l);
        }
        double err = 0;
        for (int i = 4000; i < 20000; ++i) err = std::max (err, (double) std::abs (out[(size_t) i] - in[(size_t) (i - st.latency())]));
        check (err < 1e-4, "Stft2: täydellinen rekonstruktio, viive " + std::to_string (st.latency()) + " (virhe " + f2 (err) + ")");
    }
    // ---------------------------------------------------------------- Pakkaus
    {
        auto tone = [] (int i) { return (float) (0.3 * std::sin (2 * PI * 440 * i / FS) + 0.2 * std::sin (2 * PI * 8000 * i / FS)); };
        kfx::Pakkaus p; p.prepare (FS); p.set (320, 0, 0);
        run (p, tone, 48000, L, R);
        const double a440 = amp (L, 10000, 48000, 440), a8k = amp (L, 10000, 48000, 8000);
        check (std::abs (a440 - 0.3) < 0.03 && std::abs (a8k - 0.2) < 0.03, "Pakkaus 320 kbps: lähes läpinäkyvä (" + f2 (a440) + ", " + f2 (a8k) + ")");
        kfx::Pakkaus q; q.prepare (FS); q.set (8, 0.5, 1.0);
        run (q, tone, 48000, L, R);
        check (amp (L, 10000, 48000, 8000) < 0.01 && amp (L, 10000, 48000, 440) > 0.1 && finite (L), "Pakkaus 8 kbps: 8 kHz katoaa, 440 Hz jää");
        kfx::Pakkaus w; w.prepare (FS); w.set (32, 1.0, 1.0);
        run (w, noise, 96000, L, R);
        check (finite (L) && peak (L) < 2.0 && rms (L, 10000, 96000) > 0.02, "Pakkaus 32 kbps kohinalla: äärellinen, rms " + f2 (rms (L, 10000, 96000)));
    }
    // ---------------------------------------------------------------- Elämä
    {
        for (int rule = 0; rule < kfx::Elama::numRules(); ++rule)
        {
            kfx::Elama e; e.prepare (FS); e.set (0.06, rule, 0.6, 0.4, 0.9, 0.4, true);
            run (e, noise, 96000, L, R);
            // portti muuttuu ajassa: lohkojen rms vaihtelee
            double mn = 9, mx = 0;
            for (int b = 4; b < 18; ++b) { const double v = rms (L, (size_t) b * 4800, (size_t) (b + 1) * 4800); mn = std::min (mn, v); mx = std::max (mx, v); }
            check (finite (L) && peak (L) < 3 && mx > 0.01, std::string ("Elämä ") + kfx::Elama::ruleName (rule) + ": elää (rms " + f2 (mn) + "…" + f2 (mx) + ")");
        }
    }
    // ---------------------------------------------------------------- Varjo
    {
        auto mix = [&] (int i) { return (float) (0.4 * std::sin (2 * PI * 1000 * i / FS) + 0.001 * g.bi()); };
        kfx::Varjo v; v.prepare (FS); v.set (0.3, 0.1, 0.5, 0.0, 0.0);
        run (v, mix, 96000, L, R);
        const double at = amp (L, 30000, 96000, 1000), off = amp (L, 30000, 96000, 4000) + amp (L, 30000, 96000, 300);
        check (finite (L) && at * 3 < off, "Varjo: tulon taajuudella hiljaista (" + f2 (at) + ") muualla soi (" + f2 (off) + ")");
    }
    // ---------------------------------------------------------------- Kuiskaaja
    {
        auto acorr = [] (const std::vector<float>& x, size_t a, size_t b, int lag) {
            double s = 0, e = 0;
            for (size_t i = a; i < b; ++i) { s += (double) x[i] * x[i - (size_t) lag]; e += (double) x[i] * x[i]; }
            return s / (e + 1e-12);
        };
        kfx::Kuiskaaja k; k.prepare (FS); k.set (1.0, 0.33, 0.0, 0.0);
        run (k, saw, 96000, L, R);
        const double ac = acorr (L, 20000, 90000, 240);
        std::vector<float> s0; for (int i = 0; i < 96000; ++i) s0.push_back (saw (i));
        check (acorr (s0, 20000, 90000, 240) > 0.9 && ac < 0.3 && rms (L, 20000, 90000) > 0.05, "Kuiskaaja: jaksollisuus katoaa (" + f2 (ac) + "), taso säilyy (" + f2 (rms (L, 20000, 90000)) + ")");
    }
    // ---------------------------------------------------------------- Spektrimorph
    {
        kfx::Spektrimorph m; m.prepare (FS); m.set (kfx::Spektrimorph::Vokooderi, 1.0, 0.25, 0, 0);
        L.assign (96000, 0);
        for (int i = 0; i < 96000; ++i)
        {
            const bool on = (i / 12000) % 2 == 0;
            float a = on ? (float) (0.3 * g.bi()) : 0.0f, ar = a;
            const float b = saw (i);
            m.process (a, ar, b, b);
            L[(size_t) i] = a;
        }
        const double onR = rms (L, 12000 * 2 + 2000, 12000 * 3 - 1000), offR = rms (L, 12000 * 3 + 2000, 12000 * 4 - 1000);
        check (finite (L) && onR > 0.02 && offR < 0.1 * onR, "Spektrimorph vokooderi: seuraa A:n verhoa (" + f2 (onR) + " / " + f2 (offR) + ")");
        for (int mode = 1; mode < 4; ++mode)
        {
            kfx::Spektrimorph x; x.prepare (FS); x.set (mode, 0.5, 0.25, 3, 0.2);
            bool fin = true;
            for (int i = 0; i < 48000; ++i) { float a = (float) (0.3 * g.bi()), ar = a; x.process (a, ar, saw (i), saw (i)); fin = fin && std::isfinite (a); }
            check (fin, "Spektrimorph tila " + std::to_string (mode) + ": äärellinen");
        }
    }
    // ---------------------------------------------------------------- Hajoava silmukka
    {
        kfx::HajoavaSilmukka h; h.prepare (FS, 4.0); h.set (0.5, 1.0, 1.0, 1.0, 1.0, 0.0);
        h.capture();
        std::vector<float> out;
        for (int i = 0; i < 48000 * 30; ++i)
        {
            float l = i < 24000 ? (float) (0.4 * std::sin (2 * PI * 6000 * i / FS)) : 0.0f, r = l;
            h.process (l, r); out.push_back (l);
        }
        const double early = amp (out, 24000 + 1000, 24000 + 12000, 6000);
        const double late = amp (out, out.size() - 24000 + 1000, out.size() - 12000, 6000);
        check (finite (out) && h.pass() > 50 && late < 0.3 * early, "Hajoava silmukka: diskantti katoaa kierroksittain (" + f2 (early) + " → " + f2 (late) + ", " + std::to_string (h.pass()) + " kierrosta)");
    }
    // ---------------------------------------------------------------- Modeemi
    {
        auto slow = [] (int i) { return (float) (0.6 * std::sin (2 * PI * 150 * i / FS)); };
        auto corrBest = [&] (const std::vector<float>& y) {
            double best = 0;
            for (int lag = 0; lag < 400; ++lag)
            {
                double s = 0, e1 = 0, e2 = 0;
                for (int i = 10000; i < 40000; ++i) { const double a = y[(size_t) i], b = slow (i - lag); s += a * b; e1 += a * a; e2 += b * b; }
                best = std::max (best, s / std::sqrt (e1 * e2 + 1e-12));
            }
            return best;
        };
        kfx::Modeemi m; m.prepare (FS); m.set (4800, 4, 1.0, 0.0, 0.0, 0.3);
        run (m, slow, 48000, L, R);
        const double good = corrBest (L);
        kfx::Modeemi b; b.prepare (FS); b.set (4800, 4, 0.0, 1.0, 0.0, 0.3);
        run (b, slow, 48000, L, R);
        const double bad = corrBest (L);
        check (good > 0.9 && bad < good - 0.1 && finite (L), "Modeemi: puhdas linja purkaa (" + f2 (good) + "), huono rikkoo (" + f2 (bad) + ")");
    }
    // ---------------------------------------------------------------- Binauraali
    {
        auto tone = [] (int i) { return (float) (0.3 * std::sin (2 * PI * 3000 * i / FS)); };
        kfx::Binauraali b; b.prepare (FS); b.set (90, 0, 1.5, 0, 0, 0);
        run (b, tone, 48000, L, R);
        const double rl = rms (R, 24000, 48000) / (rms (L, 24000, 48000) + 1e-9);
        kfx::Binauraali c; c.prepare (FS); c.set (-90, 0, 1.5, 0, 0, 0);
        run (c, tone, 48000, L, R);
        const double lr = rms (L, 24000, 48000) / (rms (R, 24000, 48000) + 1e-9);
        check (rl > 2 && lr > 2, "Binauraali: oikealla oikea kovempi (" + f2 (rl) + "×), vasemmalla vasen (" + f2 (lr) + "×)");
    }
    // ---------------------------------------------------------------- Kiertorata
    {
        auto tone = [] (int i) { return (float) (0.3 * std::sin (2 * PI * 1000 * i / FS)); };
        kfx::Kiertorata k; k.prepare (FS); k.set (1, 2.0, 20, 0.6, 0, 1.0, 0);
        run (k, tone, 48000 * 4, L, R);
        // nollakohtien taajuus 50 ms ikkunoissa
        double fmin = 1e9, fmax = 0;
        for (int w = 20; w < 75; ++w)
        {
            int zc = 0; const int a = w * 2400, b = a + 2400;
            for (int i = a + 1; i < b; ++i) if ((L[(size_t) i - 1] < 0) != (L[(size_t) i] < 0)) ++zc;
            const double f = zc / 2.0 / 0.05; fmin = std::min (fmin, f); fmax = std::max (fmax, f);
        }
        check (finite (L) && fmax > 1030 && fmin < 970, "Kiertorata: Doppler taivuttaa säveltä (" + f2 (fmin) + "…" + f2 (fmax) + " Hz)");
    }
    // ---------------------------------------------------------------- Pakkovire
    {
        kfx::Pakkovire p; p.prepare (FS); p.set (0.6, 8, 0.0, 0.01, 0.3, 1.0, false); p.noteOn (69);
        run (p, noise, 48000, L, R);
        const double a440 = amp (L, 10000, 48000, 440), a466 = amp (L, 10000, 48000, 466.16), a880 = amp (L, 10000, 48000, 880);
        check (finite (L) && a440 > 5 * a466 && a880 > 3 * a466, "Pakkovire: kohina laulaa A:ta (" + f2 (a440) + " vs " + f2 (a466) + ")");
        kfx::Pakkovire m; m.prepare (FS); m.set (0.5, 6, 0.0, 0.1, 0.3, 1.0, true);
        m.noteOn (60); bool fin = true;
        for (int i = 0; i < 48000; ++i) { if (i == 20000) m.noteOn (67); if (i == 30000) m.noteOff (67); float l = noise (i), r = l; m.process (l, r); fin = fin && std::isfinite (l); }
        check (fin, "Pakkovire mono-liuku: äärellinen");
    }
    // ---------------------------------------------------------------- Muotoilija
    {
        kfx::Muotoilija m; m.prepare (FS); m.set (0, 0, 0, 0, false); m.setTone (1.0);
        auto tone = [] (int i) { return (float) (0.5 * std::sin (2 * PI * 300 * i / FS)); };
        run (m, tone, 24000, L, R);
        double err = 0; const int lat = kfx::Muotoilija::latency();
        for (int i = 4000; i < 24000; ++i) err = std::max (err, (double) std::abs (L[(size_t) i] - tone (i - lat)));
        check (err < 0.03, "Muotoilija: suora käyrä ≈ läpi (virhe " + f2 (err) + ")");
        kfx::Muotoilija f; f.prepare (FS);
        for (int i = 0; i < 9; ++i) f.setPoint (1, i, (float) std::sin (3.0 * (-1.0 + i / 4.0)));
        f.set (1.0, 18, 0.3, kfx::Muotoilija::Taita, true);
        run (f, tone, 24000, L, R);
        check (finite (L) && peak (L) < 1.6 && rms (L, 4000, 24000) > 0.1, "Muotoilija: taitto, symmetria ja drive pysyvät rajoissa");
    }
    // ---------------------------------------------------------------- kuorma
    {
        auto t0 = std::chrono::steady_clock::now();
        kfx::Pakkaus p; p.prepare (FS); p.set (64, 0.5, 0.5);
        kfx::Elama e; e.prepare (FS); e.set (0.1, 0, 0.5, 0.5, 0.8, 0.5, true);
        kfx::Kiertorata k; k.prepare (FS); k.set (4, 3, 10, 0.5, 30, 1, 0.5);
        kfx::Pakkovire v; v.prepare (FS); v.set (0.5, 12, 0, 0.01, 0.5, 1, false);
        for (int n : { 60, 64, 67, 71, 74, 77 }) v.noteOn (n);
        double times[4] {};
        auto bench = [&] (int idx, auto& fx) {
            auto a = std::chrono::steady_clock::now();
            float acc = 0;
            for (int i = 0; i < 480000; ++i) { float l = (float) (0.3 * g.bi()), r = l; fx.process (l, r); acc += l; }
            times[idx] = std::chrono::duration<double> (std::chrono::steady_clock::now() - a).count() / 10.0 * 100.0;
            return acc;
        };
        bench (0, p); bench (1, e); bench (2, k); bench (3, v);
        std::printf ("  kuorma: Pakkaus %.2f %%, Elämä %.2f %%, Kiertorata(4) %.2f %%, Pakkovire(6×12) %.2f %%\n", times[0], times[1], times[2], times[3]);
        (void) t0;
    }
    { // 5.12.2026: Modeemi: ei tasavirtaa hiljaisuudessa, sama taso 48 ja 96 kHz:llä oletusasetuksilla; Muotoilija 8x
        auto run = [] (double fs, double& dc) {
            kfx::Modeemi m; m.prepare (fs); double e = 0, sum = 0; uint32_t s = 99; double z[2] {};
            const double a = 1.0 - std::exp (-2 * 3.14159265358979 * 3000.0 / fs);
            for (int i = 0; i < (int) (2 * fs); ++i)
            {
                s ^= s << 13; s ^= s >> 17; s ^= s << 5;
                double v = i < (int) fs ? 0.5 * ((double) (s >> 8) / 8388608.0 - 1.0) * std::sqrt (fs / 48000.0) : 0.0;
                for (auto& q : z) { q += a * (v - q); v = q; }
                float l = (float) v, r = l; m.process (l, r);
                if (i < (int) fs) e += l * l; else if (i > (int) (1.5 * fs)) sum += l;
            }
            dc = sum / (0.5 * fs);
            return 10 * std::log10 (e / fs + 1e-20);
        };
        double dc48, dc96; const double e48 = run (48000, dc48), e96 = run (96000, dc96);
        check (std::abs (dc48) < 1e-5 && std::abs (dc96) < 1e-5, "Modeemi: ei tasavirtaa hiljaisuudessa (" + std::to_string (dc48) + ")");
        check (std::abs (e48 - e96) < 2.0, "Modeemi: sama taso 48 ja 96 kHz:llä (" + std::to_string (e48) + " / " + std::to_string (e96) + " dB)");
        check (kfx::Muotoilija::latency() == 38, "Muotoilija: 8x-ylinäytteistys, viive 38");
    }
    std::printf (fails ? "\n%d FAIL\n" : "\nkaikki ok\n", fails);
    return fails ? 1 : 0;
}
