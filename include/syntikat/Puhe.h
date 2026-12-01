#pragma once
// Puhe: pieni suomenkielinen formanttipuhesyntetisaattori (80-luvun SAM-henkeen), nimiavaruus syn. Ei JUCEa.
//
// Suomi kirjoitetaan kuten äännetään, joten teksti -> foneemit on lähes suora: kaksoiskirjain = pitkä äänne,
// "ng" ja "nk" = äng-äänne. Jokaisella foneemilla on kolme formanttia, kesto, soinnillisuus ja kohinakaista.
// Synteesi: Rosenbergin glottispulssi soitetussa sävelessä -> kolme sarjaresonaattoria (kohteet liukuvat
// foneemista toiseen) + kitkaäänteiden kohina kaistanpäästön läpi. Klusiilit = sulku + purske.
#include <string>
#include "Yhteiset.h"
#include "../Fx.h"

namespace syn
{
struct Foneemi
{
    double f1, f2, f3;       // formantit Hz
    double amp;              // soinnillisen osan taso
    double noise, nf, nq;    // kohinan taso, keskitaajuus, Q
    double dur;              // perus kesto s
    int kind;                // 0 vokaali, 1 sonorantti, 2 frikatiivi, 3 klusiili (soinniton), 4 klusiili (soinnillinen), 5 tauko, 6 tärykkä
};

class Puhe
{
public:
    static Foneemi phon (uint32_t c)
    {
        switch (c)
        {
            case 'a': return { 700, 1150, 2500, 1.0, 0, 0, 1, 0.09, 0 };
            case 'e': return { 450, 1850, 2550, 1.0, 0, 0, 1, 0.09, 0 };
            case 'i': return { 300, 2250, 2950, 0.9, 0, 0, 1, 0.08, 0 };
            case 'o': return { 460, 820, 2600, 1.0, 0, 0, 1, 0.09, 0 };
            case 'u': return { 330, 750, 2400, 0.9, 0, 0, 1, 0.08, 0 };
            case 'y': return { 300, 1750, 2200, 0.9, 0, 0, 1, 0.08, 0 };
            case 0xE4: return { 660, 1650, 2500, 1.0, 0, 0, 1, 0.09, 0 };   // ä
            case 0xF6: return { 450, 1500, 2400, 1.0, 0, 0, 1, 0.09, 0 };   // ö
            case 0xE5: return { 460, 820, 2600, 1.0, 0, 0, 1, 0.09, 0 };    // å ~ o
            case 'm': return { 250, 1100, 2200, 0.45, 0, 0, 1, 0.06, 1 };
            case 'n': return { 250, 1500, 2500, 0.45, 0, 0, 1, 0.06, 1 };
            case 'N': return { 250, 2000, 2600, 0.45, 0, 0, 1, 0.07, 1 };   // ng
            case 'l': return { 360, 1100, 2700, 0.6, 0, 0, 1, 0.06, 1 };
            case 'r': return { 450, 1250, 2500, 0.6, 0, 0, 1, 0.07, 6 };
            case 'j': return { 280, 2200, 3000, 0.55, 0, 0, 1, 0.05, 1 };
            case 'v': case 'w': return { 300, 1100, 2300, 0.45, 0.1, 3000, 1, 0.05, 1 };
            case 'h': return { 0, 0, 0, 0.0, 0.35, 1500, 0.7, 0.06, 2 };
            case 's': case 'z': return { 0, 0, 0, 0.0, 0.6, 5500, 2.5, 0.09, 2 };
            case 'f': return { 0, 0, 0, 0.0, 0.3, 4000, 0.8, 0.08, 2 };
            case 'p': return { 0, 0, 0, 0.0, 0.5, 900, 1.2, 0.07, 3 };
            case 't': return { 0, 0, 0, 0.0, 0.6, 3500, 1.5, 0.07, 3 };
            case 'k': case 'c': case 'q': return { 0, 0, 0, 0.0, 0.6, 1800, 2.0, 0.08, 3 };
            case 'b': return { 250, 900, 2300, 0.4, 0.4, 900, 1.2, 0.05, 4 };
            case 'd': return { 250, 1600, 2600, 0.4, 0.4, 3000, 1.5, 0.05, 4 };
            case 'g': return { 250, 1900, 2500, 0.4, 0.4, 1800, 2.0, 0.05, 4 };
            case 'x': return { 0, 0, 0, 0.0, 0.6, 5500, 2.5, 0.12, 2 };     // ks
            case ',': return { 0, 0, 0, 0, 0, 0, 1, 0.22, 5 };
            case '.': case '!': case '?': return { 0, 0, 0, 0, 0, 0, 1, 0.4, 5 };
            default: return { 0, 0, 0, 0, 0, 0, 1, 0.12, 5 };               // välilyönti ym.
        }
    }
    struct Seg { Foneemi f; double dur; };

    // teksti (UTF-8) -> segmentit; numerot luetaan suomeksi
    static std::vector<Seg> parse (const std::string& in)
    {
        std::u32string t;
        for (size_t i = 0; i < in.size();)
        {
            uint32_t c = (unsigned char) in[i];
            if (c >= 0xC0 && i + 1 < in.size()) { c = ((c & 0x1F) << 6) | ((unsigned char) in[i + 1] & 0x3F); i += 2; } else ++i;
            if (c >= 'A' && c <= 'Z') c += 32;
            if (c == 0xC4 || c == 0xD6 || c == 0xC5) c += 32;
            if (c >= '0' && c <= '9')
            {
                static const char* nums[] = { "nolla", "yksi", "kaksi", "kolme", "neljä", "viisi", "kuusi", "seitsemän", "kahdeksan", "yhdeksän" };
                const std::string w = std::string (nums[c - '0']) + " ";
                for (size_t k = 0; k < w.size();)
                {
                    uint32_t d = (unsigned char) w[k];
                    if (d >= 0xC0) { d = ((d & 0x1F) << 6) | ((unsigned char) w[k + 1] & 0x3F); k += 2; } else ++k;
                    t.push_back (d);
                }
                continue;
            }
            t.push_back (c);
        }
        std::vector<Seg> s;
        for (size_t i = 0; i < t.size(); ++i)
        {
            uint32_t c = t[i];
            if (c == 'n' && i + 1 < t.size() && (t[i + 1] == 'g' || t[i + 1] == 'k')) { c = 'N'; if (t[i + 1] == 'g') { t[i + 1] = 'N'; } }
            Foneemi f = phon (c);
            double dur = f.dur;
            // pitkä äänne: sama kirjain uudelleen
            if (i + 1 < t.size() && t[i + 1] == c && f.kind != 5) { dur *= f.kind == 3 ? 1.9 : 2.0; ++i; }
            if (c == 'x') { s.push_back ({ phon ('k'), 0.06 }); }
            s.push_back ({ f, dur });
        }
        s.push_back ({ phon ('.'), 0.3 });
        return s;
    }
};

// Yksi puhuva ääni: laula/puhu segmentit sävelessä f
class Puhuja1
{
public:
    void prepare (double sampleRate) { fs = sampleRate; static uint32_t sc = 1; rng.seedWith (sc++); reset(); }
    void reset() { for (auto& r : res) r.reset(); nz.reset(); idx = 0; t = 0; ph = 0; cur = { 500, 1500, 2500, 0, 0, 1000, 1, 0.1, 5 }; done = true; }
    void start (const std::vector<Puhe::Seg>* s) { segs = s; idx = 0; t = 0; done = segs == nullptr || segs->empty(); }
    bool finished() const { return done; }
    // f = perustaajuus, speed = nopeuskerroin, shift = formanttien siirto (kerroin), breath = kohina glottiksessa
    double tick (double f, double speed, double shift, double breath, double vib)
    {
        if (done) return 0.0;
        const auto& sg = (*segs)[idx];
        const Foneemi& F = sg.f;
        t += speed / fs;
        // formanttikohteet liukuvat (~25 ms)
        const double a = 1.0 - std::exp (-1.0 / (0.025 * fs) * speed);
        if (F.kind != 2 && F.kind != 3 && F.kind != 5)
        {
            cur.f1 += a * (F.f1 - cur.f1); cur.f2 += a * (F.f2 - cur.f2); cur.f3 += a * (F.f3 - cur.f3);
        }
        double vTarget = F.amp, nTarget = F.noise;
        if (F.kind == 3 || F.kind == 4)
        {
            // sulku ensin, purske lopussa
            const double u = t / sg.dur;
            nTarget = u > 0.75 ? F.noise : 0.0;
            vTarget = F.kind == 4 ? (u < 0.75 ? 0.15 : F.amp) : 0.0;
            if (u > 0.75 && u - speed / fs / sg.dur <= 0.75) burst = 1.0;
        }
        if (F.kind == 6) vTarget = F.amp * (0.4 + 0.6 * (std::sin (2 * kPi * 26.0 * t) > 0)); // tärykkä r
        vAmp += 0.004 * (vTarget - vAmp) * speed * 4;
        nAmp += 0.01 * (nTarget - nAmp);
        if (F.kind == 2 || F.kind == 3 || F.kind == 4) { nzF += 0.05 * (F.nf - nzF); nzQ = F.nq; }
        if (++cc >= 16) { cc = 0; coeffs (shift); }
        // glottispulssi (Rosenberg) + vibrato
        ph += f * (1.0 + vib) / fs;
        if (ph >= 1.0) ph -= 1.0;
        const double op = 0.6;
        double g = ph < op ? (ph < op * 0.66 ? 0.5 * (1 - std::cos (kPi * ph / (op * 0.66))) : std::cos (kPi * 0.5 * (ph - op * 0.66) / (op * 0.34))) : 0.0;
        g = g - 0.35 + breath * 0.3 * rng.bi();
        double v = g * vAmp;
        // sarjaformantit (Klattin kaskadi: resonaattorit, joiden tasavirtavahvistus on 1)
        double bp, hp;
        double y = v;
        for (auto& rr : res) y = rr.tick (y, bp, hp);
        y = y - lowCut; lowCut += 0.01 * y;   // kevyt ylipäästö
        // kohina (frikatiivit, purskeet, h)
        const double nsrc = rng.bi() * (nAmp + burst * 0.8);
        burst *= 0.995;
        nz.tick (nsrc, bp, hp);
        y += bp * 0.6;
        if (t >= sg.dur) { t = 0; if (++idx >= segs->size()) done = true; }
        return y;
    }

private:
    void coeffs (double shift)
    {
        const double F[3] = { cur.f1, cur.f2, cur.f3 }, Q[3] = { 5, 7, 9 };
        for (int k = 0; k < 3; ++k) { res[k].set (std::clamp (F[k] * shift, 100.0, 0.45 * fs), Q[k], fs); kq[k] = 1.0 / Q[k] * 2.0; }
        nz.set (std::clamp (nzF * shift, 200.0, 0.45 * fs), nzQ, fs);
    }
    double fs = 48000, t = 0, ph = 0, vAmp = 0, nAmp = 0, burst = 0, nzF = 3000, nzQ = 1, kq[3] { 1, 1, 1 }, lowCut = 0;
    Foneemi cur { 500, 1500, 2500, 0, 0, 1000, 1, 0.1, 5 };
    const std::vector<Puhe::Seg>* segs = nullptr;
    size_t idx = 0;
    int cc = 0;
    bool done = true;
    kfx::Svf res[3], nz;
    Rng rng;
};
} // namespace syn
