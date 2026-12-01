#pragma once
// Jää: järven jään laulu (ei JUCEa), nimiavaruus syn.
//
// Jäässä taivutusaallot ovat dispersiivisiä: korkeat taajuudet kulkevat nopeammin, joten napsahdus saapuu
// kuulijalle laskevana "piu"-vihellyksenä. Sama ilmiö on laser-zap. Malli: heräte (napsahdus tai halkeama)
// → venytettyjen allpassien ketju (dispersio) → takaisinkytketty viivelinja, joka on viritetty soitettuun
// säveleen (ketjun vaihe-viive vähennetään). Pitkä takaisinkytkentä = soiva jääpingi, lyhyt + toisto = goa-zap.
#include "Yhteiset.h"
#include "../Reverbs.h"

namespace syn
{
class Jaa
{
public:
    static constexpr int kMaxStages = 64, kMaxStretch = 8;
    struct P
    {
        double disp = 0.8;        // allpass-kertoimen suuruus 0..0.99 (dispersion voimakkuus); laskeva = negatiivinen kerroin
        int stages = 24;          // allpasseja
        int stretch = 2;          // z^-M venytys (pidempi vihellys)
        bool up = false;          // nouseva chirp (kerroin negatiivinen)
        double crack = 0.2;       // halkeaman rakeisuus (0 = puhdas napsahdus, 1 = pitkä rätinä)
        double ring = 0.85;       // takaisinkytkentä (soiton pituus)
        double bright = 0.6;      // silmukan vaimennus
        double repeat = 0;        // > 0: uusi heräte toistuvasti (Hz)
        double chirpMix = 0.4;    // suora vihellys (ilman silmukkaa) lähdössä
        double octave = 0;
        double a = 0.001, d = 1.0, s = 0.0, r = 0.8;
        double volDb = -6, bendRange = 2, glide = 0, width = 0.5;
        bool mono = false;
    };

    void prepare (double sampleRate)
    {
        fs = sampleRate;
        poly.prepare (fs);
        poly.forEach ([this] (Voice& v) { v.owner = this; });
        reset();
    }
    void reset() { poly.reset(); }
    void set (const P& np)
    {
        p = np;
        p.stages = std::clamp (p.stages, 1, kMaxStages); p.stretch = std::clamp (p.stretch, 1, kMaxStretch);
        poly.setMono (p.mono);
        poly.forEach ([this] (Voice& v) { v.update(); });
        vol = std::pow (10.0, p.volDb / 20.0);
    }
    void noteOn (int n, float v) { poly.noteOn (n, v); }
    void noteOff (int n) { poly.noteOff (n); }
    void allOff() { poly.allOff(); }
    void pitchBend (double v) { bend = v * p.bendRange; poly.forEach ([] (Voice& vv) { vv.retune(); }); }
    void render (float* L, float* R, int n, double, double)
    {
        for (int i = 0; i < n; ++i)
        {
            float l = 0, r = 0;
            poly.render (l, r);
            L[i] = (float) (l * vol); R[i] = (float) (r * vol);
        }
    }
    // stretched-allpassin vaiheviive näytteinä kulmataajuudella w
    static double apPhaseDelay (double a, int M, double w)
    {
        // H = (a + z^-M) / (1 + a z^-M)
        const double c = std::cos (M * w), s = std::sin (M * w);
        const double phN = std::atan2 (-s, a + c), phD = std::atan2 (-a * s, 1.0 + a * c);
        double ph = phN - phD;
        while (ph > 0) ph -= 2 * kPi;   // kausaalinen: vaihe laskee
        return -ph / w;
    }

private:
    struct Voice
    {
        Jaa* owner = nullptr;
        double fs = 48000, f0 = 220, fT = 220, vel = 1, loopD = 100, crackT = 0, repT = 0, lp = 0, dc = 0, fb = 0, chirpGain = 1, ex1 = 0, ex2 = 0;
        int note = -1, gc = 0;
        std::array<std::array<double, kMaxStretch * 2 + 2>, kMaxStages> apBuf {};
        std::array<int, kMaxStages> apPos {};
        kfx::rv::Delay loop;
        Adsr env;
        Rng rng { 5 };
        bool gate = false;
        double pan = 0;

        void prepare (double s) { fs = s; loop.allocate ((int) (fs / 15.0) + 64); env.prepare (fs); static uint32_t seedCounter = 1; rng.seedWith (seedCounter++); }
        void reset() { for (auto& b : apBuf) b.fill (0); apPos.fill (0); loop.clear(); env.kill(); lp = dc = fb = 0; note = -1; }
        bool active() const { return env.active(); }
        void update() { const auto& p = owner->p; env.set (p.a, p.d, p.s, p.r); retune(); }
        void retune()
        {
            if (! owner) return;
            const auto& p = owner->p;
            const double f = f0 * std::pow (2.0, owner->bend / 12.0 + p.octave);
            const double w = 2 * kPi * std::min (f, 0.45 * fs) / fs;
            const double a = (p.up ? 1.0 : -1.0) * std::clamp (p.disp, 0.0, 0.99);
            const double chain = p.stages * apPhaseDelay (a, p.stretch, w);
            const double per = fs / std::max (1.0, f);
            double d = per - chain;
            while (d < 2.0) d += per;
            loopD = std::min (d, (double) loop.size() - 8.0);
            // pitkä dispersio levittää herätteen energian pitkälle ajalle: suora vihellys kompensoidaan
            const double aa = std::abs (a);
            const double gd = p.stages * p.stretch * (1.0 + aa) / std::max (0.005, 1.0 - aa);
            chirpGain = std::min (12.0, std::sqrt (std::max (1.0, gd / 64.0)));
        }
        void start (int n, float v, bool legato)
        {
            const auto& p = owner->p;
            note = n; vel = 0.4 + 0.6 * v; fT = mtof (n);
            if (! legato || p.glide <= 0.0005) f0 = fT;
            retune();
            env.gate (true, ! legato);
            gate = true;
            if (! legato) { crackT = 0.002 + 0.25 * p.crack * p.crack; repT = 0; pan = owner->p.width * rng.bi(); }
        }
        void release() { env.gate (false); gate = false; }

        void render (float& l, float& r)
        {
            const auto& p = owner->p;
            const double e = env.tick();
            if (++gc >= 32) { gc = 0; if (p.glide > 0.0005 && std::abs (f0 - fT) > 0.01) { f0 += (fT - f0) * (1.0 - std::exp (-32.0 / (p.glide * fs))); retune(); } }
            // heräte: napsahdus + halkeaman rakeet
            double x = 0;
            if (crackT > 0)
            {
                crackT -= 1.0 / fs;
                const double dens = 0.02 + 0.3 * (1.0 - p.crack);
                if (rng.uni() < dens) x = vel * rng.bi() * (0.4 + 0.6 * crackT / (0.002 + 0.25 * p.crack * p.crack));
            }
            if (p.repeat > 0 && gate)
            {
                repT -= p.repeat / fs;
                if (repT <= 0) { repT += 1.0; x += vel * 0.8; }
            }
            // herätteen alipäästö: ilman sitä koko diskanttikaista saapuisi heti piikkinä
            const double ea = 1.0 - std::exp (-2.0 * kPi * (1500.0 + 5000.0 * p.bright) / fs);
            ex1 += ea * (x - ex1); ex2 += ea * (ex1 - ex2);
            x = ex2 * 3.0 * chirpGain;
            // dispersioketju
            const double a = (p.up ? 1.0 : -1.0) * std::clamp (p.disp, 0.0, 0.99);
            const int M = p.stretch, sz = 2 * kMaxStretch + 2;
            double y = x + fb;
            for (int k = 0; k < p.stages; ++k)
            {
                // H = (a + z^-M)/(1 + a z^-M): w[n] = y - a·w[n-M], out = a·w[n] + w[n-M]
                auto& b = apBuf[(size_t) k];
                int& pos = apPos[(size_t) k];
                int rp = pos - M; if (rp < 0) rp += sz;
                const double wm = b[(size_t) rp];
                const double w = y - a * wm;
                b[(size_t) pos] = w;
                y = a * w + wm;
                if (++pos >= sz) pos = 0;
            }
            const double chirp = y;
            // viritetty silmukka
            loop.push ((float) chirp);
            double fbk = loop.getf (loopD + 1.0);
            const double damp = 0.05 + 0.9 * (1.0 - p.bright);
            lp = (1.0 - damp) * fbk + damp * lp;
            dc += 0.001 * (lp - dc);
            fb = std::clamp (p.ring, 0.0, 0.999) * (lp - dc);
            fb = std::tanh (fb);
            double out = (p.chirpMix * chirp + (1.0 - p.chirpMix) * fbk) * e * 2.0 / (1.0 + 0.25 * chirpGain);
            out = 1.2 * softclip (out / 1.2);
            l += (float) (out * (1.0 - 0.5 * pan)); r += (float) (out * (1.0 + 0.5 * pan));
            if (! env.active()) { for (auto& bb : apBuf) bb.fill (0); loop.clear(); fb = 0; }
        }
    };
    friend struct Voice;

    double fs = 48000, bend = 0, vol = 0.5;
    P p;
    Poly<Voice, 8> poly;
};
} // namespace syn
