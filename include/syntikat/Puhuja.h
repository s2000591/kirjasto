#pragma once
// Puhuja ja Numeroasema (ei JUCEa), nimiavaruus syn. Molemmat käyttävät Puhe.h:n formanttipuhetta.
//
//   Puhuja        80-luvun puhesyntetisaattori, joka laulaa kirjoitetun suomenkielisen tekstin soitetulla sävelellä.
//                 Jokainen kosketin aloittaa tekstin alusta omalla sävelellään (kuoro). Robotti = tasainen sävel,
//                 muuten lauseen loppua kohti laskeva intonaatio. 80-luku = 8 kHz / 8 bittiä.
//   Numeroasema   lyhytaaltojen vakoiluasema: jokainen kosketin lukee seuraavan viiden numeron ryhmän suomeksi
//                 sävelellään, ensimmäistä ryhmää ennen soi tunnusmelodia. Kaikki kulkee huonon radiokelin läpi:
//                 kaistanrajaus, kohina, häipyminen, rätinä ja kupliva häirintälähetin.
#include "Puhe.h"

namespace syn
{
class Puhuja
{
public:
    struct P
    {
        double speed = 1.0, shift = 1.0, breath = 0.1, vib = 0.2, inton = 0.5, lofi = 0.5;
        bool loop = false;
        double a = 0.005, r = 0.2, volDb = -6, octave = 0, bendRange = 2;
        // numeroasema
        bool station = false;
        double radio = 0.6, jammer = 0.2, chime = 0.5;
    };

    void prepare (double sampleRate)
    {
        fs = sampleRate;
        for (auto& v : voices) v.sp.prepare (fs);
        rng.seedWith (31);
        if (segs.empty()) setText ("hei maailma");
        for (auto& f : radioBp) f.reset();
        reset();
    }
    void reset() { for (auto& v : voices) { v.on = false; v.sp.reset(); } held = 0; groupCount = 0; chimeT = -1; }
    void set (const P& np)
    {
        p = np; vol = std::pow (10.0, p.volDb / 20.0);
        radioBp[0].set (2400, 0.6, fs); radioBp[1].set (350, 0.6, fs);
        jamBp.set (1200, 3, fs);
    }
    void setText (const std::string& t) { text = t; segs = Puhe::parse (t.empty() ? std::string ("hei") : t); }
    void noteOn (int n, float vel)
    {
        Voice* v = nullptr;
        for (auto& x : voices) if (! x.on) { v = &x; break; }
        if (! v) v = &voices[(size_t) (vc++ % voices.size())];
        v->note = n; v->f = mtof (n + 12.0 * p.octave); v->vel = 0.5 + 0.5 * vel; v->gate = true; v->on = true; v->amp = 0; v->t = 0;
        if (p.station)
        {
            // uusi viiden numeron ryhmä
            std::string g;
            for (int k = 0; k < 5; ++k) { g += (char) ('0' + (int) (rng.uni() * 10.0) % 10); g += ' '; }
            v->own = Puhe::parse (g);
            v->sp.start (&v->own);
            if (groupCount++ == 0 && p.chime > 0) chimeT = 0;
        }
        else v->sp.start (&segs);
        ++held;
    }
    void noteOff (int n) { for (auto& v : voices) if (v.note == n && v.gate) { v.gate = false; held = std::max (0, held - 1); } }
    void allOff() { for (auto& v : voices) v.gate = false; held = 0; }
    void pitchBend (double v) { bend = v * p.bendRange; }
    void render (float* L, float* R, int n, double, double)
    {
        const double att = 1.0 - std::exp (-1.0 / (std::max (0.001, p.a) * fs)), rel = 1.0 - std::exp (-1.0 / (std::max (0.005, p.r) * fs));
        const double bendMul = std::pow (2.0, bend / 12.0);
        for (int i = 0; i < n; ++i)
        {
            vibPh += 5.5 / fs; vibPh -= std::floor (vibPh);
            double s = 0;
            int act = 0;
            for (auto& v : voices)
            {
                if (! v.on) continue;
                ++act;
                if (v.sp.finished() && v.gate && p.loop) v.sp.start (p.station ? &v.own : &segs);
                const double tgt = v.gate && ! v.sp.finished() ? 1.0 : 0.0;
                v.amp += (tgt > v.amp ? att : rel) * (tgt - v.amp);
                v.t += 1.0 / fs;
                // intonaatio: lause laskee loppua kohti, pieni elävä vaihtelu
                const double decl = p.inton * (-0.08 * std::min (1.0, v.t / 3.0) + 0.03 * std::sin (v.t * 2.3 + v.note));
                const double vib = p.vib * 0.012 * std::sin (2 * kPi * vibPh) * std::min (1.0, v.t * 2.0);
                const double y = v.sp.tick (v.f * bendMul * (1.0 + decl), p.speed, p.shift, p.breath, vib);
                s += y * v.amp * v.vel;
                if (! v.gate && v.amp < 1e-4) v.on = false;
                if (v.sp.finished() && v.amp < 1e-4 && ! p.loop) v.on = false;
            }
            s *= 0.3;
            actEnv += ((act > 0 || chimeT >= 0) ? 0.001 : 0.00005) * (((act > 0 || chimeT >= 0) ? 1.0 : 0.0) - actEnv);
            // tunnusmelodia (soittorasia) ennen ensimmäistä ryhmää
            if (chimeT >= 0)
            {
                static const int mel[] = { 0, 4, 7, 12, 7, 4, 0, -5 };
                const double nd = 0.22;
                const int k = (int) (chimeT / nd);
                if (k < 8)
                {
                    const double tt = chimeT - k * nd;
                    const double f = 880.0 * std::pow (2.0, mel[k] / 12.0);
                    s += p.chime * 0.3 * std::exp (-tt * 9.0) * (std::sin (2 * kPi * f * tt) + 0.3 * std::sin (2 * kPi * 2.76 * f * tt));
                }
                chimeT += 1.0 / fs;
                if (chimeT > 8 * 0.22 + 0.5) chimeT = -1;
            }
            // 80-luvun DAC: näytetaajuus ja bitit alas
            if (p.lofi > 0)
            {
                crushPh += (8000.0 + 30000.0 * (1.0 - p.lofi)) / fs;
                if (crushPh >= 1.0) { crushPh -= 1.0; const double q = std::pow (2.0, 15.0 - 8.0 * p.lofi); held0 = std::round (s * q) / q; }
                s = held0;
            }
            // numeroasema: radiokeli
            if (p.station)
            {
                double bp, hp;
                double y = radioBp[0].tick (s, bp, hp);         // alipäästö
                radioBp[1].tick (y, bp, hp); y = hp;             // ylipäästö
                qsbPh += 0.13 / fs;
                const double qsb = 1.0 - p.radio * 0.6 * (0.5 + 0.5 * std::sin (2 * kPi * qsbPh + 1.7 * std::sin (2 * kPi * qsbPh * 0.31)));
                y *= qsb;
                y += p.radio * 0.04 * rng.bi() * (act > 0 || chimeT >= 0 ? 1.0 : 0.3);
                if (rng.uni() < p.radio * 6.0 / fs) crackle = 0.4 * p.radio * rng.bi();
                y += crackle; crackle *= 0.8;
                // kupliva häirintälähetin
                jamPh += (2.0 + 5.0 * p.jammer) / fs; jamPh -= std::floor (jamPh);
                const double jf = 700.0 + 900.0 * (0.5 + 0.5 * std::sin (2 * kPi * jamPh));
                jamOsc += jf / fs; jamOsc -= std::floor (jamOsc);
                y += p.jammer * 0.15 * std::sin (2 * kPi * jamOsc) * (0.5 + 0.5 * std::sin (2 * kPi * jamPh * 7.0));
                s = std::tanh (y * 1.5) * std::min (1.0, actEnv * 3.0);
            }
            L[i] = R[i] = (float) (s * vol);
        }
    }

private:
    struct Voice { int note = -1; double f = 220, vel = 1, amp = 0, t = 0; bool gate = false, on = false; Puhuja1 sp; std::vector<Puhe::Seg> own; };
    double fs = 48000, bend = 0, vol = 0.5, vibPh = 0, crushPh = 0, held0 = 0, qsbPh = 0, crackle = 0, jamPh = 0, jamOsc = 0, chimeT = -1, actEnv = 0;
    int held = 0, groupCount = 0; unsigned vc = 0;
    P p;
    std::string text;
    std::vector<Puhe::Seg> segs;
    std::array<Voice, 6> voices {};
    kfx::Svf radioBp[2], jamBp;
    Rng rng;
};
} // namespace syn
