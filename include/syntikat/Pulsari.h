#pragma once
// Pulsari: pulsarisynteesi (Curtis Roads) soittimena (ei JUCEa), nimiavaruus syn.
//
// Pulsarijono: jokainen jakso (pulsarin taajuus fp) alkaa pulsaretilla, joka on lyhyt aaltojakso (formantti ff)
// ikkunan läpi, ja loppujakso on hiljaa. Kun fp on alle ~20 Hz, kuulee rytmin; sen yläpuolella sävelen, jonka
// sointia formantti muotoilee. Pudotus liu'uttaa fp:tä ja ff:ää nuotin alussa alas: sama nuppi vie
// potkurummusta bassoon. Pulsseja voi pudottaa pois kuviolla tai satunnaisesti (pulsarimaskaus).
#include "Yhteiset.h"
#include "../Fx.h"

namespace syn
{
class Pulsari
{
public:
    struct P
    {
        int pitchMode = 0;          // 0 = sävel (fp = nuotti), 1 = rytmi (fp = rate, nuotti -> formantti)
        double rate = 4;            // rytmitilan pulssia / s
        double syncBeats = 0;       // rytmitila tahdistettuna (iskuina / pulssi)
        double formant = 3;         // ff / fp (sävel-tilassa), rytmitilassa ff = nuotti × tämä / 3
        double formantSweep = 0;    // oktaavia, liukuu nuotin aikana (+ ylös)
        int wave = 0;               // pulsaretti: 0 sini, 1 saha, 2 kantti, 3 kohina, 4 sini^3
        int window = 1;             // 0 suora, 1 Gauss, 2 lasku (exp), 3 nousu
        double duty = 0.5;          // pulsaretin osuus jaksosta (0.05..1)
        double drop = 0;            // pudotus: alun fp/ff kerroin oktaaveina (0 = ei)
        double dropTime = 0.06;     // pudotuksen aika s
        uint8_t mask = 0xFF;        // 8 askeleen kuvio (bitti = pulssi soi)
        int maskLen = 8;
        double chance = 1;          // pulssin todennäköisyys
        double cutoff = 18000, reso = 0.1, drive = 0;
        double a = 0.001, d = 0.4, s = 0.8, r = 0.2;
        double volDb = -6, bendRange = 2, glide = 0;
        bool mono = false;
        bool pultsari = false;      // Pultsari-tila: pulsari, joka on ollut liian pitkään baarissa
        double promille = 0.5;      // kuinka pahasti (0..1)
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
        p = np; p.maskLen = std::clamp (p.maskLen, 1, 8);
        poly.setMono (p.mono);
        poly.forEach ([this] (Voice& v) { v.update(); });
        vol = std::pow (10.0, p.volDb / 20.0);
    }
    void noteOn (int n, float v) { poly.noteOn (n, v); }
    void noteOff (int n) { poly.noteOff (n); }
    void allOff() { poly.allOff(); }
    void pitchBend (double v) { bend = v * p.bendRange; }
    void render (float* L, float* R, int n, double bpm, double ppq)
    {
        const double ppqStep = bpm / 60.0 / fs;
        for (int i = 0; i < n; ++i)
        {
            curPpq = ppq >= 0 ? ppq + i * ppqStep : -1.0;
            float l = 0, r = 0;
            poly.render (l, r);
            L[i] = (float) (l * vol); R[i] = (float) (r * vol);
        }
    }

private:
    struct Voice
    {
        Pulsari* owner = nullptr;
        double fs = 48000, f0 = 110, fT = 110, vel = 1, ph = 1.0, fph = 0, t = 0, lastSlot = -1;
        int step = 0;
        bool sounding = false, gate = false;
        double noiseHold = 0, wob = 0, wobT = 0, stagger = 0, startCents = 0, hic = 1.0;
        Adsr env;
        kfx::Svf flt;
        Rng rng { 9 };
        int fc = 0;

        void prepare (double s) { fs = s; env.prepare (fs); static uint32_t seedCounter = 1; rng.seedWith (seedCounter++); }
        void reset() { env.kill(); flt.reset(); }
        bool active() const { return env.active(); }
        void update() { const auto& p = owner->p; env.set (p.a, p.d, p.s, p.r); }
        void start (int n, float v, bool legato)
        {
            const auto& p = owner->p;
            vel = 0.3 + 0.7 * v; fT = mtof (n);
            if (! legato || p.glide <= 0.0005) f0 = fT;
            env.gate (true, ! legato);
            gate = true;
            if (! legato) { ph = 1.0; t = 0; step = 0; lastSlot = -1; }
            startCents = (p.pultsari ? std::clamp (p.promille, 0.0, 1.0) : 0.0) * 90.0 * rng.bi();
        }
        void release() { env.gate (false); gate = false; }

        void render (float& l, float& r)
        {
            const auto& p = owner->p;
            const double e = env.tick();
            if (p.glide > 0.0005) f0 += (fT - f0) * (1.0 - std::exp (-1.0 / (p.glide * fs)));
            t += 1.0 / fs;
            double bendMul = std::pow (2.0, owner->bend / 12.0);
            // Pultsari: sammaltava vire (lähtee ohi, liukuu laiskasti kohdalleen, lipsuu alas ja huojuu)
            const double pr = p.pultsari ? std::clamp (p.promille, 0.0, 1.0) : 0.0;
            if (pr > 0)
            {
                wob += (wobT - wob) * (1.0 / (0.25 * fs));
                if (rng.uni() < 2.0 / fs) wobT = rng.bi();
                const double cents = startCents * std::exp (-t / 0.35) - pr * 40.0 * std::min (1.0, t / 4.0) + pr * 30.0 * wob;
                bendMul *= std::pow (2.0, cents / 1200.0);
                stagger += 0.0003 * (rng.bi() - stagger);
            }
            const double dropMul = p.drop > 0 ? std::pow (2.0, p.drop * std::exp (-t / std::max (0.001, p.dropTime))) : 1.0;
            double fp, ff;
            if (p.pitchMode == 0) { fp = f0 * bendMul * dropMul; ff = fp * std::max (1.0, p.formant); }
            else { fp = p.rate * dropMul; ff = f0 * bendMul * dropMul * p.formant / 3.0; }
            ff *= std::pow (2.0, p.formantSweep * std::min (1.0, t / 2.0));
            // uusi jakso?
            bool newPulse = false;
            if (p.pitchMode == 1 && p.syncBeats > 0 && owner->curPpq >= 0)
            {
                // kotimatka: harhailee tahdista pois ja löytää välillä takaisin
                const double q = owner->curPpq / p.syncBeats + pr * 0.35 * wob;
                const double slot = std::floor (q);
                if (slot != lastSlot) { lastSlot = slot; newPulse = true; }
                ph = q - std::floor (q);
            }
            else
            {
                ph += fp / fs * (1.0 + (p.pitchMode == 1 ? pr * 6.0 * stagger : 0.0));   // hoipertelu
                if (ph >= 1.0) { ph -= std::floor (ph); newPulse = true; }
            }
            if (newPulse)
            {
                const bool maskOn = (p.mask >> (step % p.maskLen)) & 1;
                ++step;
                sounding = maskOn && rng.uni() < p.chance;
                fph = 0;
                hic = 1.0;
                if (pr > 0)
                {
                    if (rng.uni() < pr * 0.2) sounding = false;          // kompastus: pulssi jää tulematta
                    if (rng.uni() < pr * 0.04) hic = 2.0;                // hikka: oktaavin hyppy ylös
                }
            }
            // pulsaretti: kesto = duty × jakso, sisällä ff-taajuinen aalto
            const double duty = std::clamp (p.duty, 0.02, 1.0);
            double y = 0;
            if (sounding && ph < duty)
            {
                const double u = ph / duty;               // 0..1 pulsaretin sisällä
                fph += ff * hic / fs;
                const double fp1 = fph - std::floor (fph);
                double w;
                switch (p.wave)
                {
                    case 1: w = 2 * fp1 - 1; break;
                    case 2: w = fp1 < 0.5 ? 1 : -1; break;
                    case 3: if (fp1 < ff / fs) noiseHold = rng.bi(); w = noiseHold; break;
                    case 4: { const double s = std::sin (2 * kPi * fp1); w = s * s * s; break; }
                    default: w = std::sin (2 * kPi * fp1); break;
                }
                double win;
                switch (p.window)
                {
                    case 0: win = 1.0; break;
                    case 2: win = std::exp (-5.0 * u); break;
                    case 3: win = 1.0 - std::exp (-5.0 * (1.0 - u)); break;
                    default: { const double z = (u - 0.5) * 4.0; win = std::exp (-z * z); break; }
                }
                y = w * win;
            }
            // suodin + särö
            if (++fc >= 16) { fc = 0; flt.set (std::min (p.cutoff, 0.45 * fs), 0.6 + 10.0 * p.reso * p.reso, fs); }
            double bp, hp;
            y = flt.tick (y, bp, hp);
            if (p.drive > 0) y = std::tanh (y * (1.0 + 8.0 * p.drive)) / (1.0 + 2.0 * p.drive);
            y *= e * vel * 0.7 * (hic > 1.5 ? 1.4 : 1.0);
            l += (float) y; r += (float) y;
        }
    };
    friend struct Voice;

    double fs = 48000, bend = 0, vol = 0.5, curPpq = -1;
    P p;
    Poly<Voice, 8> poly;
};
} // namespace syn
