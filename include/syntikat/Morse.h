#pragma once
// Morse: kirjoitettu teksti soi morsena nuotin korkeudella (ei JUCEa), nimiavaruus syn.
//
// Jokainen kosketin lähettää saman viestin omalla sävelellään (oma sekvensseri nuotin alusta), joten sointu on monta
// lennätintä päällekkäin. Rytmi tulee tekstistä: piste = 1 yksikkö, viiva = 3, merkin sisällä 1, kirjainten välissä 3,
// sanojen välissä 7. Yksikkö sanoina minuutissa (PARIS-standardi) tai isännän tahdista. Sävy: aalto, pehmeät
// reunat, sirkutus (vanhan lähettimen taajuushyppy), kohina ja häipyminen.
#include <string>
#include "Yhteiset.h"
#include "../Fx.h"

namespace syn
{
class Morse
{
public:
    struct P
    {
        double wpm = 18; double syncBeats = 0;   // > 0: yksikkö = jako
        int wave = 0;                            // 0 sini, 1 kantti, 2 saha
        double edge = 0.005;                     // reunojen pehmeys s
        double chirp = 0, noise = 0, fade = 0, fadeRate = 0.3;
        bool loop = true;
        double tone = 8000;
        double a = 0.001, r = 0.05, volDb = -10, octave = 0, bendRange = 2;
    };

    static const char* code (uint32_t c)
    {
        switch (c)
        {
            case 'A': return ".-"; case 'B': return "-..."; case 'C': return "-.-."; case 'D': return "-.."; case 'E': return ".";
            case 'F': return "..-."; case 'G': return "--."; case 'H': return "...."; case 'I': return ".."; case 'J': return ".---";
            case 'K': return "-.-"; case 'L': return ".-.."; case 'M': return "--"; case 'N': return "-."; case 'O': return "---";
            case 'P': return ".--."; case 'Q': return "--.-"; case 'R': return ".-."; case 'S': return "..."; case 'T': return "-";
            case 'U': return "..-"; case 'V': return "...-"; case 'W': return ".--"; case 'X': return "-..-"; case 'Y': return "-.--";
            case 'Z': return "--.."; case '0': return "-----"; case '1': return ".----"; case '2': return "..---"; case '3': return "...--";
            case '4': return "....-"; case '5': return "....."; case '6': return "-...."; case '7': return "--..."; case '8': return "---..";
            case '9': return "----."; case '.': return ".-.-.-"; case ',': return "--..--"; case '?': return "..--.."; case '!': return "-.-.--";
            case '/': return "-..-."; case '-': return "-....-"; case '=': return "-...-"; case '+': return ".-.-.";
            case 0xC4: return ".-.-";   // Ä
            case 0xD6: return "---.";   // Ö
            case 0xC5: return ".--.-";  // Å
            case 0xDC: return "..--";   // Ü
            default: return "";
        }
    }
    // teksti (UTF-8) -> elementit: +n = ääni n yksikköä, -n = tauko n yksikköä
    static std::vector<int> encode (const std::string& text)
    {
        std::vector<int> e;
        bool prevWord = true;
        for (size_t i = 0; i < text.size();)
        {
            uint32_t c = (unsigned char) text[i];
            if (c >= 0xC0 && i + 1 < text.size()) { c = ((c & 0x1F) << 6) | ((unsigned char) text[i + 1] & 0x3F); i += 2; }
            else ++i;
            if (c >= 'a' && c <= 'z') c -= 32;
            if (c >= 0xE0 && c <= 0xFE) c -= 32;   // ä ö å ü -> isot
            if (c == ' ' || c == '\n') { if (! prevWord) { if (! e.empty() && e.back() < 0) e.back() = -7; else e.push_back (-7); } prevWord = true; continue; }
            const char* m = code (c);
            if (! *m) continue;
            for (const char* q = m; *q; ++q) { e.push_back (*q == '.' ? 1 : 3); e.push_back (-1); }
            e.back() = -3;
            prevWord = false;
        }
        if (! e.empty() && e.back() > -7) e.back() = -7;
        return e;
    }

    void prepare (double sampleRate)
    {
        fs = sampleRate;
        poly.prepare (fs);
        poly.forEach ([this] (Voice& v) { v.owner = this; });
        rng.seedWith (5);
        reset();
    }
    void reset() { poly.reset(); }
    void set (const P& np) { p = np; vol = std::pow (10.0, p.volDb / 20.0); toneLp.set (std::min (p.tone, 0.45 * fs), 0.7, fs); }
    void setText (const std::string& t) { elems = encode (t.empty() ? std::string ("CQ") : t); }
    void noteOn (int n, float v) { poly.noteOn (n, v); }
    void noteOff (int n) { poly.noteOff (n); }
    void allOff() { poly.allOff(); }
    void pitchBend (double v) { bend = v * p.bendRange; }
    void render (float* L, float* R, int n, double bpm, double)
    {
        unitSec = p.syncBeats > 0 ? p.syncBeats * 60.0 / std::max (20.0, bpm) : 1.2 / std::max (2.0, p.wpm);
        for (int i = 0; i < n; ++i)
        {
            float l = 0, r = 0;
            poly.render (l, r);
            // ilmakehän kohina, kun jokin soi
            const int act = poly.activeCount();
            noiseEnv += 0.0005 * ((act > 0 ? 1.0 : 0.0) - noiseEnv);
            const double nz = p.noise * noiseEnv * 0.15 * rng.bi();
            fadePh += p.fadeRate / fs; fadePh -= std::floor (fadePh);
            const double qsb = 1.0 - p.fade * 0.5 * (1.0 + std::sin (2 * kPi * fadePh + 0.7 * std::sin (2 * kPi * fadePh * 0.37)));
            double bp, hp;
            const double y = toneLp.tick ((l + nz) * qsb, bp, hp);
            L[i] = R[i] = (float) (y * vol);
        }
    }

private:
    struct Voice
    {
        Morse* owner = nullptr;
        double fs = 48000, f = 600, vel = 1, ph = 0, key = 0, tEl = 0, chirpT = 1;
        size_t idx = 0;
        bool gate = false, on = false, done = false;
        double relEnv = 1;
        void prepare (double s) { fs = s; }
        void reset() { on = false; key = 0; }
        bool active() const { return on; }
        void start (int n, float v, bool)
        {
            f = mtof (n + 12.0 * owner->p.octave); vel = 0.5 + 0.5 * v;
            idx = 0; tEl = 0; gate = true; on = true; done = false; relEnv = 1; chirpT = 0;
        }
        void release() { gate = false; }
        void render (float& l, float&)
        {
            const auto& p = owner->p;
            const auto& el = owner->elems;
            if (el.empty()) { on = false; return; }
            // sekvensseri
            bool keyDown = false;
            if (! done)
            {
                const int e = el[idx % el.size()];
                keyDown = e > 0;
                tEl += 1.0 / fs;
                if (tEl >= std::abs (e) * owner->unitSec)
                {
                    tEl = 0; ++idx;
                    if (idx >= el.size()) { if (p.loop) idx = 0; else done = true; }
                    if (! done && el[idx % el.size()] > 0) chirpT = 0;
                }
            }
            const double target = keyDown ? 1.0 : 0.0;
            const double sl = 1.0 / std::max (1.0, p.edge * fs);
            key += std::clamp (target - key, -sl, sl);
            if (! gate) relEnv *= std::exp (-1.0 / (std::max (0.005, p.r) * fs));
            if ((! gate && relEnv < 1e-4) || (done && key < 1e-4)) { on = false; return; }
            chirpT += 1.0 / fs;
            const double fc = f * std::pow (2.0, owner->bend / 12.0) * (1.0 + p.chirp * 0.03 * std::exp (-chirpT * 40.0));
            const double dt = fc / fs;
            double s;
            switch (p.wave)
            {
                case 1: s = squareStep (ph, dt) * 0.6; break;
                case 2: s = sawStep (ph, dt) * 0.6; break;
                default: ph += dt; ph -= std::floor (ph); s = std::sin (2 * kPi * ph); break;
            }
            l += (float) (s * key * relEnv * vel * 0.5);
        }
    };
    friend struct Voice;

    double fs = 48000, bend = 0, vol = 0.3, unitSec = 0.066, noiseEnv = 0, fadePh = 0;
    P p;
    std::vector<int> elems = encode ("CQ CQ");
    Poly<Voice, 8> poly;
    kfx::Svf toneLp;
    Rng rng;
};
} // namespace syn
