#pragma once
// Ikuinen nousija (Shepard–Risset) — ei JUCEa.
//
// Kahdeksan oktaavin välein olevaa kerrosta liukuu tasaisesti ylös (tai alas). Kerroksen
// voimakkuus on Gaussin kello logaritmisella taajuusakselilla: kerros syntyy hiljaa alhaalta,
// on voimakkaimmillaan keskellä ja häipyy ylhäällä, jolloin se palaa pohjalle kuulumatta.
// Korva kuulee loputtoman nousun.
//
// Kolme lähdettä, jotka voi sekoittaa:
//   sävy    — kerrosten sinit (+ Kirkkaus: 3. yläsävel antaa sahamaisemman värin)
//   kohina  — kohina kerrosten kaistanpäästöjen läpi (loputon "suhina ylös")
//   tulo    — mikä tahansa ääni samojen kaistanpäästöjen läpi (loputon suodinpyyhkäisy)
//
// Käyttö:
//   kfx::Riser r; r.prepare(fs);
//   r.set(kfx::Riser::octavesPerSecond(bpm, 4.0), 600.0, 1.5, sävy, kohina, tulo, 0.6, 0.0);
//   r.process(inL, inR, outL, outR);   // outiin tulee pelkkä nousija (ei kuivaa)
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>

namespace kfx
{
class Riser
{
public:
    static constexpr int kLayers = 8;

    // tempoon tahdistettu nopeus: yksi oktaavi barsPerOctave tahdissa (4/4); negatiivinen = alas
    static double octavesPerSecond(double bpm, double barsPerOctave)
    {
        return bpm / 60.0 / 4.0 / barsPerOctave;
    }

    void prepare(double sampleRate)
    {
        fs = sampleRate;
        pos = 0.0;
        for (auto& l : layer) l = Layer{};
        for (int i = 0; i < kLayers; ++i) layer[(size_t)i].ph = 0.137 * i; // ei yhteisiä vaiheita
        rng = 0x2545F491u;
    }

    // rate     oktaavia sekunnissa (+ ylös, − alas)
    // centerHz kellon keskikohta (voimakkain kerros)
    // width    kellon leveys oktaaveina (sigma); pieni = kapea ja "vihellys", suuri = täyteläinen
    // tone/noise/input  lähteiden tasot 0..1
    // q        kaistanpäästöjen kapeus 0..1 (kohina ja tulo)
    // bright   sävyn kirkkaus 0..1
    void set(double rate, double centerHz, double width, double tone, double noise, double input,
             double q, double bright)
    {
        rateOct = rate;
        center = std::clamp(centerHz, 40.0, 6000.0);
        sigma = std::clamp(width, 0.3, 4.0);
        gTone = tone; gNoise = noise; gIn = input;
        Q = 0.7 + 14.0 * std::clamp(q, 0.0, 1.0) * std::clamp(q, 0.0, 1.0);
        brightness = std::clamp(bright, 0.0, 1.0);
    }

    // stereo: out = pelkkä nousija (sekoita kuivan kanssa itse)
    void process(float inL, float inR, float& outL, float& outR)
    {
        // kerrosten paikka oktaaveina 0..kLayers; pohja = center / 2^(kLayers/2)
        pos += rateOct / fs;
        pos -= std::floor(pos / kLayers) * kLayers;
        const double base = center / std::pow(2.0, kLayers * 0.5);
        const double inv2s2 = 1.0 / (2.0 * sigma * sigma);

        double l = 0, r = 0, wsum = 0;
        for (int i = 0; i < kLayers; ++i)
        {
            auto& ly = layer[(size_t)i];
            double o = pos + i;
            if (o >= kLayers) o -= kLayers;
            const double d = o - kLayers * 0.5;
            // kello * reunojen häivytys (varmistaa nollan kun kerros hyppää pohjalle)
            const double edge = std::min(1.0, std::min(o, kLayers - o) * 2.0);
            const double w = std::exp(-d * d * inv2s2) * edge;
            wsum += w;
            const double f = base * std::pow(2.0, o);
            if (f > 0.45 * fs || w < 1e-5) { ly.decay(); continue; }

            if (gTone > 0)
            {
                ly.ph += f / fs; ly.ph -= std::floor(ly.ph);
                const double s = std::sin(2 * kPiR * ly.ph);
                const double s3 = f * 3.0 < 0.45 * fs ? std::sin(6 * kPiR * ly.ph) : 0.0;
                const double t = (s + brightness * 0.45 * s3) * w * gTone;
                l += t; r += t;
            }
            if (gNoise > 0 || gIn > 0)
            {
                const double g = std::tan(kPiR * std::min(f, 0.45 * fs) / fs);
                const double k = 1.0 / Q;
                const double nl = gNoise * white() + gIn * inL;
                const double nr = gNoise * white() + gIn * inR;
                // bp-ulostulo, vahvistus = 1 keskitaajuudella; kapealla Q:lla kohinaa nostetaan
                const double comp = std::sqrt(Q) * 3.2;
                l += ly.bpL.tick(nl, g, k) * k * w * comp;
                r += ly.bpR.tick(nr, g, k) * k * w * comp;
            }
        }
        const double norm = 1.0 / std::max(1e-6, wsum);
        outL = (float)(l * norm * 0.7);
        outR = (float)(r * norm * 0.7);
    }

    double position() const { return pos; } // testejä varten

private:
    static constexpr double kPiR = 3.14159265358979323846;
    struct Bp
    {
        double s1 = 0, s2 = 0;
        double tick(double x, double g, double k)
        {
            const double a1 = 1.0 / (1.0 + g * (g + k)), a2 = g * a1, a3 = g * a2;
            const double v3 = x - s2;
            const double v1 = a1 * s1 + a2 * v3;
            const double v2 = s2 + a2 * s1 + a3 * v3;
            s1 = 2 * v1 - s1; s2 = 2 * v2 - s2;
            return v1; // TPT-bp: huippu = 1/k = Q, kerrotaan k:lla kutsujassa -> 1
        }
    };
    struct Layer
    {
        double ph = 0;
        Bp bpL, bpR;
        void decay() { bpL.s1 *= 0.99; bpL.s2 *= 0.99; bpR.s1 *= 0.99; bpR.s2 *= 0.99; }
    };

    double fs = 48000, pos = 0, rateOct = 0.25, center = 600, sigma = 1.5;
    double gTone = 1, gNoise = 0, gIn = 0, Q = 2, brightness = 0;
    std::array<Layer, kLayers> layer{};
    uint32_t rng = 1;

    double white()
    {
        rng ^= rng << 13; rng ^= rng >> 17; rng ^= rng << 5;
        return (double)(rng >> 8) * (2.0 / 16777216.0) - 1.0;
    }
};
} // namespace kfx
