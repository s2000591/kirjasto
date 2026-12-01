#pragma once
// Chip-palikat (ei JUCEa), nimiavaruus kchip. Luonnemallit, eivät piiriemulaatioita.
//
//   SidOsc      SID-henkinen oskillaattori: kolmio, saha, pulssi (PWM), kohina (23-bittinen LFSR) ja niiden
//               bittitason AND-yhdistelmät, kova synkka ja rengasmodulaatio toisesta SidOscista. 12-bittinen DAC
//   NesPulse    NES-pulssi: neljä pulssisuhdetta (12,5 / 25 / 50 / 75 %), 4-bittinen voimakkuus
//   NesTri      NES-kolmio: 32 askelta, 4-bittinen porras (ei voimakkuussäätöä, kuten oikeassa)
//   NesNoise    NES-kohina: 15-bittinen LFSR, pitkä ja lyhyt (93 askelta, sävyllinen) tila, 16 jaksoa
//   GbWave      Game Boy -aaltokanava: 32 × 4-bittinen aaltotaulukko, voimakkuus 100/50/25 %, valmiit aallot
//   Arp         trackerin nopea arpeggio: sointu käydään läpi ruututaajuudella (50/60 Hz tai vapaa)
// Pulssin ja sahan reunat polyBLEP-pehmennetty (ei liikaa laskostumista), muut tarkoituksella raakoja.
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <vector>

namespace kchip
{
constexpr double kPi = 3.14159265358979323846;

inline double polyBlep (double t, double dt)
{
    if (t < dt) { t /= dt; return t + t - t * t - 1.0; }
    if (t > 1.0 - dt) { t = (t - 1.0) / dt; return t * t + t + t + 1.0; }
    return 0.0;
}

// ---------------------------------------------------------------------------------------------------
class SidOsc
{
public:
    enum Wave : int { Tri = 1, Saw = 2, Pulse = 4, Noise = 8 }; // bittimaski, yhdistelmät AND-tetään
    void prepare (double sampleRate) { fs = sampleRate; ph = 0; lfsr = 0x7FFFF8; noiseOut = 0; lastPh = 0; wrapped = false; }
    void setFreq (double hz) { f = std::clamp (hz, 0.0, 0.45 * fs); }
    void setWave (int maskBits) { wave = maskBits & 15; }
    void setPulseWidth (double pw01) { pw = std::clamp (pw01, 0.01, 0.99); }
    void setSync (const SidOsc* src) { syncSrc = src; }
    void setRing (const SidOsc* src) { ringSrc = src; }
    bool justWrapped() const { return wrapped; }
    double phase() const { return ph; }

    double tick()
    {
        const double dt = f / fs;
        ph += dt;
        wrapped = false;
        if (ph >= 1.0) { ph -= 1.0; wrapped = true; }
        if (syncSrc && syncSrc->justWrapped()) ph = 0.0; // kova synkka
        // kohinan LFSR kellotetaan vaiheen bitistä 19 (≈ 16 kertaa jaksossa)
        const int noisePos = (int) (ph * 16.0);
        if (noisePos != lastNoisePos)
        {
            lastNoisePos = noisePos;
            const uint32_t bit = ((lfsr >> 22) ^ (lfsr >> 17)) & 1;
            lfsr = ((lfsr << 1) | bit) & 0x7FFFFF;
            noiseOut = (int) (((lfsr >> 20) & 1) << 11 | ((lfsr >> 18) & 1) << 10 | ((lfsr >> 14) & 1) << 9 | ((lfsr >> 11) & 1) << 8
                            | ((lfsr >> 9) & 1) << 7 | ((lfsr >> 5) & 1) << 6 | ((lfsr >> 2) & 1) << 5 | (lfsr & 1) << 4);
        }
        const bool single = wave == Tri || wave == Saw || wave == Pulse || wave == Noise;
        if (single && wave != Tri && wave != Noise)
        {
            // pehmennetyt reunat yksittäisille sahalle ja pulssille
            if (wave == Saw) return (2.0 * ph - 1.0) - polyBlep (ph, dt);
            double v = ph < pw ? 1.0 : -1.0;
            v += polyBlep (ph, dt);
            double t2 = ph - pw; if (t2 < 0) t2 += 1.0;
            v -= polyBlep (t2, dt);
            return v;
        }
        // 12-bittiset arvot ja AND
        const int acc = (int) (ph * 4096.0) & 4095;
        bool ring = ringSrc && ringSrc->phase() >= 0.5;
        int out = 4095;
        bool any = false;
        if (wave & Tri)
        {
            const int msb = ((acc >> 11) & 1) ^ (ring ? 1 : 0);
            const int t = ((msb ? ~acc : acc) << 1) & 4095;
            out &= t; any = true;
        }
        if (wave & Saw) { out &= acc; any = true; }
        if (wave & Pulse) { out &= (ph < pw ? 4095 : 0); any = true; }
        if (wave & Noise) { out &= noiseOut; any = true; }
        if (! any) out = 2048;
        return out / 2047.5 - 1.0;
    }

private:
    double fs = 48000, f = 220, ph = 0, pw = 0.5, lastPh = 0;
    int wave = Saw, noiseOut = 0, lastNoisePos = -1;
    uint32_t lfsr = 0x7FFFF8;
    bool wrapped = false;
    const SidOsc* syncSrc = nullptr;
    const SidOsc* ringSrc = nullptr;
};

// ---------------------------------------------------------------------------------------------------
class NesPulse
{
public:
    void prepare (double sampleRate) { fs = sampleRate; ph = 0; }
    void setFreq (double hz) { f = std::clamp (hz, 0.0, 0.45 * fs); }
    void setDuty (int d) { duty = std::clamp (d, 0, 3); }        // 0 = 12,5 %, 1 = 25 %, 2 = 50 %, 3 = 75 %
    void setVolume (int v) { vol = std::clamp (v, 0, 15); }
    double tick()
    {
        static const double dw[4] = { 0.125, 0.25, 0.5, 0.75 };
        const double dt = f / fs, pw = dw[duty];
        ph += dt; if (ph >= 1.0) ph -= 1.0;
        double v = ph < pw ? 1.0 : -1.0;
        v += polyBlep (ph, dt);
        double t2 = ph - pw; if (t2 < 0) t2 += 1.0;
        v -= polyBlep (t2, dt);
        return v * vol / 15.0;
    }

private:
    double fs = 48000, f = 220, ph = 0;
    int duty = 2, vol = 15;
};

class NesTri
{
public:
    void prepare (double sampleRate) { fs = sampleRate; ph = 0; }
    void setFreq (double hz) { f = std::clamp (hz, 0.0, 0.45 * fs); }
    double tick()
    {
        ph += f / fs; ph -= std::floor (ph);
        const int st = (int) (ph * 32.0) & 31;                       // 15,14,…,0,0,1,…,15
        const int v = st < 16 ? 15 - st : st - 16;
        return v / 7.5 - 1.0;
    }

private:
    double fs = 48000, f = 110, ph = 0;
};

class NesNoise
{
public:
    void prepare (double sampleRate) { fs = sampleRate; lfsr = 1; acc = 0; }
    void setPeriod (int i) { per = std::clamp (i, 0, 15); }      // 0 = korkein, 15 = matalin
    void setShort (bool s) { shortMode = s; }
    void setVolume (int v) { vol = std::clamp (v, 0, 15); }
    // NES:n jaksot (CPU-kellon jaksoina), NTSC 1,789773 MHz
    static double rateHz (int i)
    {
        static const int p[16] = { 4, 8, 16, 32, 64, 96, 128, 160, 202, 254, 380, 508, 762, 1016, 2034, 4068 };
        return 1789773.0 / p[std::clamp (i, 0, 15)];
    }
    double tick()
    {
        acc += rateHz (per) / fs;
        while (acc >= 1.0)
        {
            acc -= 1.0;
            const uint16_t fb = (uint16_t) ((lfsr ^ (lfsr >> (shortMode ? 6 : 1))) & 1);
            lfsr = (uint16_t) ((lfsr >> 1) | (fb << 14));
        }
        return ((lfsr & 1) ? -1.0 : 1.0) * vol / 15.0;
    }

private:
    double fs = 48000, acc = 0;
    uint16_t lfsr = 1;
    int per = 4, vol = 15;
    bool shortMode = false;
};

class GbWave
{
public:
    static int numPresets() { return 6; }
    static const char* presetName (int i)
    {
        static const char* n[] = { "Sini", "Kolmio", "Saha", "Pulssi 25 %", "Kaksoissaha", "Ontto" };
        return n[std::clamp (i, 0, 5)];
    }
    void prepare (double sampleRate) { fs = sampleRate; ph = 0; if (! init) loadPreset (2); }
    void setFreq (double hz) { f = std::clamp (hz, 0.0, 0.45 * fs); }
    void setVolumeShift (int s) { shift = std::clamp (s, 0, 3); }    // 0 = mykkä, 1 = 100 %, 2 = 50 %, 3 = 25 %
    void setSample (int i, int v4) { tab[(size_t) (i & 31)] = (uint8_t) std::clamp (v4, 0, 15); init = true; }
    void loadPreset (int p)
    {
        for (int i = 0; i < 32; ++i)
        {
            const double x = i / 32.0;
            double v;
            switch (p)
            {
                case 0: v = 0.5 + 0.5 * std::sin (2 * kPi * x); break;
                case 1: v = x < 0.5 ? 2 * x : 2 - 2 * x; break;
                case 2: v = x; break;
                case 3: v = x < 0.25 ? 1 : 0; break;
                case 4: v = std::fmod (2 * x, 1.0); break;
                default: v = 0.5 + 0.5 * std::sin (2 * kPi * x) * std::sin (6 * kPi * x); break;
            }
            tab[(size_t) i] = (uint8_t) std::clamp ((int) std::lround (v * 15.0), 0, 15);
        }
        init = true;
    }
    double tick()
    {
        ph += f / fs; ph -= std::floor (ph);
        if (shift == 0) return 0.0;
        const int v = tab[(size_t) ((int) (ph * 32.0) & 31)] >> (shift - 1);
        return (v / 7.5 - 1.0) / (1 << (shift - 1)) ;
    }

private:
    double fs = 48000, f = 220, ph = 0;
    int shift = 1;
    bool init = false;
    std::array<uint8_t, 32> tab {};
};

// ---------------------------------------------------------------------------------------------------
// Trackerin arpeggio: palauttaa nykyisen sävelen (puolisävelinä perussävelestä)
class Arp
{
public:
    void prepare (double sampleRate) { fs = sampleRate; acc = 0; idx = 0; }
    // askelnopeus Hz (50 = PAL-ruutu, 60 = NTSC), intervallit puolisävelinä (esim. 0, 4, 7)
    void set (double rateHz, std::initializer_list<int> iv) { rate = std::clamp (rateHz, 0.5, 400.0); n = 0; for (int v : iv) if (n < 8) steps[(size_t) n++] = v; }
    void setSteps (const int* iv, int count) { n = std::clamp (count, 1, 8); for (int i = 0; i < n; ++i) steps[(size_t) i] = iv[i]; }
    void setRate (double rateHz) { rate = std::clamp (rateHz, 0.5, 400.0); }
    void restart() { acc = 0; idx = 0; }
    int tick()
    {
        acc += rate / fs;
        if (acc >= 1.0) { acc -= 1.0; idx = (idx + 1) % std::max (1, n); }
        return steps[(size_t) idx];
    }

private:
    double fs = 48000, rate = 50, acc = 0;
    std::array<int, 8> steps { { 0, 4, 7 } };
    int n = 3, idx = 0;
};
} // namespace kchip
