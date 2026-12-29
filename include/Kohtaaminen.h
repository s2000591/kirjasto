#pragma once
// Kohtaaminen.h — kun kaksi ääntä soi yhtä aikaa, toinen muuttaa toista (ei JUCEa, C++17), nimiavaruus kfx.
//
// process (l, r, muuttaja, portti): l/r on kohde (stereo, käsitellään paikallaan), muuttaja on toinen ääni monona.
// Vaikutus kuuluu vain portin ollessa päällä, ja portti silotetaan (naksahtamaton). Kaksi oliota ristikkäin, joiden
// muuttajana on toisen edellinen lähtönäyte, muodostaa takaisinkytkennän: kaikki teot ovat rajattuja, joten se pysyy vakaana.
//
//   Murina   muuttaja moduloi kohteen vaihetta ääninopeudella (FM mille tahansa äänelle), lopussa mukaan rengasmodulaatio
//   Puhe     vokooderi: kohde puhuu muuttajan äänellä
//   Jaa      kohde jäätyy silmukaksi, jonka pituus on muuttajan jakso tai sen monikerta: jäätynyt haukku soi nuotissa
//   Vaisto   kohde väistää muuttajan verhoa
//   Tarttuu  kohteen sävel liukuu muuttajan säveleen  (soittimen hoidettava: tarttuma())
//   Soi      kohde näppäilee kahta kieltä, jotka on viritetty muuttajan säveleen
//   Taitto   aaltotaittaja, jonka määrä ja symmetria seuraavat muuttajaa
//   Kaiku    kohde heitetään tahdistettuun kaikuun, joka jää soimaan
//   Murene   näytetaajuus ja bitit putoavat muuttajan verhon mukana (laskostuminen on tarkoitus)
//   Kimpoaa  kohteen nuotti toistuu nopeasti  (sekvensserin hoidettava: kimmot())
#include <algorithm>
#include <cmath>
#include <vector>
#include "Muuntajat.h"
#include "Resonators.h"

namespace kfx
{
class Kohtaaminen
{
public:
    enum Teko { Murina = 0, Puhe, Jaa, Vaisto, Tarttuu, Soi, Taitto, Kaiku, Murene, Kimpoaa, kTeot };
    static const char* name (int t)
    {
        static const char* n[kTeot] = { "murisee", "puhuu", "jäätyy", "väistää", "tarttuu", "soi", "taittuu", "kaikuu", "murenee", "kimpoaa" };
        return n[std::clamp (t, 0, kTeot - 1)];
    }
    void prepare (double sampleRate)
    {
        fs = sampleRate;
        size_t n = 8; while (n < (size_t) (fs * 2.1)) n <<= 1;
        for (auto& b : hist) b.assign (n, 0.0f);
        for (auto& b : echo) b.assign (n, 0.0f);
        mask = n - 1;
        voc.prepare (fs); voc.set (14, 0.6, 3, 45, 0, 0.35, 0.3, false, 0.5, 1.0);
        for (auto& k : ks) k.prepare (fs, (int) (fs / 25.0) + 16);
        reset();
    }
    void reset()
    {
        for (auto& b : hist) std::fill (b.begin(), b.end(), 0.0f);
        for (auto& b : echo) std::fill (b.begin(), b.end(), 0.0f);
        voc.reset(); for (auto& k : ks) k.clear();
        g = env = 0; w = 0; froz = 0; frozLen = 0; since = 1 << 30; wasOn = false; hold[0] = hold[1] = 0; holdPh = 1; elp[0] = elp[1] = 0; tail = 0; tuned = 0; fx[0] = fx[1] = flp[0] = flp[1] = 0;
    }
    void set (int teko, double maara) { if (teko != verb) { verb = std::clamp (teko, 0, kTeot - 1); reset(); } amt = std::clamp (maara, 0.0, 1.0); }
    void setPitch (double muuttajaHz) { hz = std::clamp (muuttajaHz, 25.0, 4000.0); }
    void setEcho (double seconds) { echoS = std::clamp (seconds, 0.02, 2.0); }
    int teko() const { return verb; }
    double tarttuma() const { return verb == Tarttuu ? amt : 0.0; }                                       // 0..1: osuus sävelten välistä
    int kimmot() const { return verb == Kimpoaa && amt > 0.02 ? 2 + (int) std::lround (amt * 4.0) : 1; }  // iskuja nuotissa
    bool hiljaa() const { return g < 1e-4 && tail < 1e-5 && kFr < 1e-4; }
    // Kevyt vaihtoehto process()-kutsulle, kun portti on kiinni ja hiljaa(): pitää vain historian ajan tasalla.
    void lepaa (double l, double r) { hist[0][w] = (float) l; hist[1][w] = (float) r; echo[0][w] = echo[1][w] = 0.0f; w = (w + 1) & mask; wasOn = false; g = 0; if (since < (1 << 29)) ++since; }

    void process (double& l, double& r, double src, bool gate)
    {
        const bool start = gate && ! wasOn; wasOn = gate;
        g += (gate ? kGa : kGr) * ((gate ? 1.0 : 0.0) - g);
        const double as = std::abs (src); env += (as > env ? 0.02 : 0.0006) * (as - env);
        const double e = std::min (1.0, env * 3.5), a = amt * g;
        hist[0][w] = (float) l; hist[1][w] = (float) r;
        if (amt > 0)
            switch (verb)
            {
                case Murina:
                {
                    const double d = g * (0.0002 + 0.0011 * amt) * fs * (1.0 + std::tanh (2.2 * src));
                    const double x[2] = { read (hist[0], d), read (hist[1], d) };
                    const double rm = std::max (0.0, amt - 0.45) * 1.8 * g, m = 1.0 - 0.6 * rm + rm * std::tanh (3.0 * src) * 1.3;
                    l = x[0] * m; r = x[1] * m;
                    break;
                }
                case Puhe:
                {
                    double yl, yr; voc.process (0.5 * (l + r), src, src, yl, yr);
                    const double k = std::min (1.0, a * 1.3);
                    l += k * (0.75 * std::tanh (yl * 2.3) - l); r += k * (0.75 * std::tanh (yr * 2.3) - r);   // vokooderin tasonsäätö ylittää alkuiskussa: katto
                    break;
                }
                case Jaa:
                {
                    if (start) { since = 0; }
                    const int wait = (int) (0.055 * fs);
                    if (since == wait)
                    {
                        // pieni määrä = pitkä pala, iso = yksi jakso muuttajan säveltä
                        const double per = fs / hz; const int mult = std::max (1, (int) std::lround (0.045 * fs * std::pow (1.0 - amt, 1.5) / per));
                        frozLen = std::min ((double) (0.09 * fs), per * mult); frozAt = w; froz = 0; frozOn = true;
                        while (frozLen < 48) frozLen *= 2;
                    }
                    if (since < (1 << 29)) ++since;
                    double yl = 0, yr = 0;
                    if (frozOn)
                    {
                        // kaksi lukupäätä puolen silmukan välein: sauma ei naksahda, sävel säilyy
                        const double xf = std::min (0.5, 0.25);
                        const double p = froz / frozLen, m = p > 1.0 - xf ? (p - (1.0 - xf)) / xf : 0.0;
                        const double off = (double) ((w - frozAt) & mask) + frozLen - froz;
                        yl = read (hist[0], off) * (1 - m) + read (hist[0], off + frozLen) * m;
                        yr = read (hist[1], off) * (1 - m) + read (hist[1], off + frozLen) * m;
                        froz += 1.0; if (froz >= frozLen) froz -= frozLen;
                        if (g < 1e-3 || since > (int) (1.7 * fs)) frozOn = false;
                    }
                    kFr += 0.004 * ((frozOn && gate ? 1.0 : 0.0) - kFr);
                    const double k = kFr;
                    l = l * (1 - k) + yl * k * 1.15; r = r * (1 - k) + yr * k * 1.15;
                    break;
                }
                case Vaisto: { const double d = 1.0 - a * std::min (1.0, e * 1.4); l *= d; r *= d; break; }
                case Soi:
                {
                    if ((start || tuned == 0) && std::abs (hz - tuned) > 0.01)
                    { tuned = hz; const double T = 0.4 + 2.6 * amt; ks[0].tuneTo (hz, std::pow (10.0, -3.0 / (hz * T)), 0.22); ks[1].tuneTo (hz * 1.0035, std::pow (10.0, -3.0 / (hz * T)), 0.22); }
                    const double yl = ks[0].tick (l * g * 0.30, 0), yr = ks[1].tick (r * g * 0.30, 0);
                    tail += 0.001 * (std::abs (yl) - tail);
                    l = l * (1.0 - 0.55 * a) + soft (yl * 1.1) * std::sqrt (amt); r = r * (1.0 - 0.55 * a) + soft (yr * 1.1) * std::sqrt (amt);
                    break;
                }
                case Taitto:
                {
                    // Soinnuissa suuri määrä puuroutuu erotusääniksi, joten taitto kasvaa maltillisesti ja jyrkkyys rajataan.
                    // Laskostuminen vaimennetaan antiderivaatalla (ADAA): sinin integraali on suljettu lauseke.
                    const double dr = 1.0 + a * (1.2 + 3.6 * e), of = 0.35 * a * std::tanh (2.0 * src), k = std::min (1.0, a * 2.0), c = 1.0 / std::pow (dr, 0.45);
                    const double in[2] = { l, r }; double* out[2] = { &l, &r };
                    for (int ch = 0; ch < 2; ++ch)
                    {
                        const double u = 1.5707963 * (in[ch] * dr + of), d = u - fx[ch];
                        const double y = std::abs (d) > 1e-4 ? (std::cos (fx[ch]) - std::cos (u)) / d : std::sin (0.5 * (u + fx[ch]));
                        fx[ch] = u; flp[ch] += 0.55 * (y - std::sin (1.5707963 * of) - flp[ch]);
                        *out[ch] += k * (flp[ch] * c - in[ch]);
                    }
                    break;
                }
                case Kaiku:
                {
                    const double d = echoS * fs, fb = 0.35 + 0.45 * amt;
                    const double yl = read (echo[0], d), yr = read (echo[1], d);
                    elp[0] += 0.35 * (yl - elp[0]); elp[1] += 0.35 * (yr - elp[1]);
                    echo[0][w] = (float) soft (0.5 * (l + r) * g + fb * elp[1]); echo[1][w] = (float) (fb * elp[0]);   // ping-pong
                    tail += 0.001 * (std::abs (yl) + std::abs (yr) - tail);
                    l += 0.95 * std::sqrt (amt) * yl; r += 0.95 * std::sqrt (amt) * yr;
                    break;
                }
                case Murene:
                {
                    const double rate = std::pow (2.0, -(1.0 + 4.6 * a * (0.35 + 0.65 * e))) * 48000.0 / fs;
                    holdPh += a > 0.001 ? rate : 1.0;
                    if (holdPh >= 1.0) { holdPh -= std::floor (holdPh); const double q = std::pow (2.0, 11.0 - 7.5 * a); hold[0] = std::round (l * q) / q; hold[1] = std::round (r * q) / q; }
                    const double k = std::min (1.0, a * 3.0);
                    l += k * (hold[0] - l); r += k * (hold[1] - r);
                    break;
                }
                default: break;
            }
        w = (w + 1) & mask;
    }

private:
    static double soft (double x) { return x / std::sqrt (1.0 + 0.35 * x * x); }
    double read (const std::vector<float>& b, double d) const
    {
        d = std::clamp (d, 0.0, (double) mask - 4.0); const size_t i = (size_t) d; const double f = d - (double) i;
        const double y0 = b[(w - i) & mask], y1 = b[(w - i - 1) & mask];
        return y0 + f * (y1 - y0);
    }
    double fs = 48000, amt = 0.5, hz = 220, echoS = 0.375, g = 0, env = 0, kGa = 0.012, kGr = 0.0012;
    int verb = 0, since = 1 << 30;
    bool wasOn = false, frozOn = false;
    std::vector<float> hist[2], echo[2];
    size_t w = 0, mask = 7, frozAt = 0;
    double froz = 0, frozLen = 0, kFr = 0, hold[2] {}, holdPh = 1, elp[2] {}, tail = 0, tuned = 0, fx[2] {}, flp[2] {};
    Vokooderi voc; KsString ks[2];
};
} // namespace kfx
