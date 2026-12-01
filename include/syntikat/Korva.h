#pragma once
// Korva: ääni, joka syntyy vasta kuulijan korvassa (ei JUCEa), nimiavaruus syn.
//
//   Erotussävel   jokainen nuotti soittaa kaksi korkeaa siniä f1 ja f2 = f1 + sävel. Korvan epälineaarisuus tuottaa
//                 erotussävelen (f2 − f1), jota signaalissa ei ole: melodia kuuluu matalalla, vaikka kaiutin soittaa vain
//                 korkeita ääniä. Apu-nuppi lisää heikon todellisen erotussävelen (kaiuttimille, joilla ilmiö on heikko).
//   Huojunta      binauraalinen huojunta: vasen f, oikea f + huojunta (vain kuulokkeilla). Huojunta voi seurata säveltä.
//   Shepard       jokainen nuotti on Shepard-ääni: oktaavien päässä toisistaan olevat osat kellokäyrän alla,
//                 valinnainen loputon liuku ylös tai alas.
#include "Yhteiset.h"

namespace syn
{
class Korva
{
public:
    enum Mode { Erotus = 0, Huojunta, Shepard };
    struct P
    {
        int mode = Erotus;
        double carrier = 3000;     // erotussävelen kantoaalto (f1) Hz
        double spread = 0;         // kantoaallon satunnaisuus äänten välillä (Hz)
        double help = 0;           // todellisen erotussävelen määrä
        double beat = 6;           // huojunta Hz
        bool beatTrack = false;    // huojunta = sävelen murto-osa
        double shepCentre = 500, shepWidth = 1.5, shepGlide = 0;  // Hz, oktaavia (kellon leveys), okt/s
        double a = 0.05, d = 0.3, s = 0.9, r = 0.5;
        double volDb = -12, bendRange = 2, octave = 0;
    };

    void prepare (double sampleRate)
    {
        fs = sampleRate;
        poly.prepare (fs);
        poly.forEach ([this] (Voice& v) { v.owner = this; });
        reset();
    }
    void reset() { poly.reset(); shepPh = 0; }
    void set (const P& np) { p = np; poly.forEach ([this] (Voice& v) { v.update(); }); vol = std::pow (10.0, p.volDb / 20.0); }
    void noteOn (int n, float v) { poly.noteOn (n, v); }
    void noteOff (int n) { poly.noteOff (n); }
    void allOff() { poly.allOff(); }
    void pitchBend (double v) { bend = v * p.bendRange; }
    void render (float* L, float* R, int n, double, double)
    {
        for (int i = 0; i < n; ++i)
        {
            shepPh += p.shepGlide / fs; shepPh -= std::floor (shepPh);
            float l = 0, r = 0;
            poly.render (l, r);
            L[i] = (float) (l * vol); R[i] = (float) (r * vol);
        }
    }

private:
    struct Voice
    {
        Korva* owner = nullptr;
        double fs = 48000, f = 220, vel = 1, ph[2] {}, phH = 0, f1off = 0, lastShep = 0;
        std::array<double, 10> sph {};
        Adsr env;
        Rng rng { 21 };
        void prepare (double s) { fs = s; env.prepare (fs); static uint32_t sc = 1; rng.seedWith (sc++); }
        void reset() { env.kill(); }
        bool active() const { return env.active(); }
        void update() { const auto& p = owner->p; env.set (p.a, p.d, p.s, p.r); }
        void start (int n, float v, bool legato)
        {
            f = mtof (n + 12.0 * owner->p.octave); vel = 0.5 + 0.5 * v;
            f1off = owner->p.spread * rng.bi();
            env.gate (true, ! legato);
        }
        void release() { env.gate (false); }
        void render (float& l, float& r)
        {
            const auto& p = owner->p;
            const double e = env.tick() * vel;
            const double fb = f * std::pow (2.0, owner->bend / 12.0);
            double outL = 0, outR = 0;
            switch (p.mode)
            {
                case Erotus:
                {
                    const double f1 = std::max (200.0, p.carrier + f1off), f2 = f1 + fb;
                    ph[0] += f1 / fs; ph[0] -= std::floor (ph[0]);
                    ph[1] += f2 / fs; ph[1] -= std::floor (ph[1]);
                    phH += fb / fs; phH -= std::floor (phH);
                    const double s = 0.5 * (std::sin (2 * kPi * ph[0]) + std::sin (2 * kPi * ph[1])) + p.help * 0.3 * std::sin (2 * kPi * phH);
                    outL = outR = s;
                    break;
                }
                case Huojunta:
                {
                    const double b = p.beatTrack ? fb * p.beat / 100.0 : p.beat;
                    ph[0] += fb / fs; ph[0] -= std::floor (ph[0]);
                    ph[1] += (fb + b) / fs; ph[1] -= std::floor (ph[1]);
                    outL = std::sin (2 * kPi * ph[0]); outR = std::sin (2 * kPi * ph[1]);
                    break;
                }
                default:
                {
                    // Shepard: osat oktaavin välein, kellokäyrä log-taajuudella; liuku siirtää kaikkia yhdessä
                    const double sp = owner->shepPh;
                    // liukuman kiertäessä täyden oktaavin osat siirtyvät yhden paikan (vaiheet mukana: ei naksahdusta)
                    if (sp - lastShep < -0.5) { for (int k = 0; k < 9; ++k) sph[(size_t) k] = sph[(size_t) k + 1]; sph[9] = 0; }
                    else if (sp - lastShep > 0.5) { for (int k = 9; k > 0; --k) sph[(size_t) k] = sph[(size_t) k - 1]; sph[0] = 0; }
                    lastShep = sp;
                    const double base = fb * std::pow (2.0, sp);
                    double s = 0, wsum = 0;
                    for (int k = 0; k < 10; ++k)
                    {
                        double fk = base * std::pow (2.0, k - 5);
                        const double oct = std::log2 (fk / p.shepCentre);
                        const double w = std::exp (-0.5 * oct * oct / (p.shepWidth * p.shepWidth));
                        if (fk > 0.45 * fs || fk < 15) continue;
                        sph[(size_t) k] += fk / fs; sph[(size_t) k] -= std::floor (sph[(size_t) k]);
                        s += w * std::sin (2 * kPi * sph[(size_t) k]); wsum += w;
                    }
                    outL = outR = s / std::max (1.0, wsum);
                    break;
                }
            }
            l += (float) (outL * e * 0.5); r += (float) (outR * e * 0.5);
        }
    };
    friend struct Voice;

    double fs = 48000, bend = 0, vol = 0.25, shepPh = 0;
    P p;
    Poly<Voice, 8> poly;
};
} // namespace syn
