#pragma once
// Rakeet.h — rakeiset ja soivat efektit (ei JUCEa, C++17), nimiavaruus kfx. Omia toteutuksia; ideoita on otettu avoimista
// Mutable Instruments -moduuleista ja niiden vaihtofirmiksistä (Clouds, Parasites, Kammerl Beat-Repeat) kuvausten pohjalta,
// koodia ei ole kopioitu.
//
//   Raepilvi     rakeita viimeisistä sekunneista: koko 8–600 ms, tiheys harvasta rapinasta pilveen, verho kantista
//                kolmion kautta kelloon. Rakeet voivat hyppiä oktaaveja, kvinttejä tai soitetun soinnun välejä.
//                set (koko, tiheys, hajonta, verho), kaikki 0..1; setSavel (0 pois, 1 oktaavit, 2 kvintit, 3 sointu);
//                setSointu (nuotit, n); setKaanteinen (0..1), setLeveys (0..1), setJaada (bool)
//   Raerytmi     pilkkoo äänen tahdin mukaan ja soittaa viipaleita uudestaan, takaperin, puolinopeudella, tiheinä
//                toistoina tai vanhempana palana. Päätökset lasketaan biisin kohdasta: sama kohta kuulostaa aina samalta.
//                set (määrä, viipale iskuina, villiys, siemen, jakso viipaleina), process (l, r, ppq, bpm): koko signaali
//   Sointukielet kahdeksan myötäsoivaa kieltä, jotka on viritetty soitettuun sointuun. Mikä tahansa ääni näppäilee niitä.
//                set (soimis s, sävy, hajonta, huojunta), setSointu (nuotit, n)
//
// Raepilvi ja Sointukielet palauttavat pelkän efektin (märkä), sekoita kuivaan itse.
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <vector>
#include "Resonators.h"
#include "Reverbs.h"

namespace kfx
{
class Raepilvi
{
public:
    static constexpr int kRakeita = 40;
    void prepare (double sampleRate, double maxSec = 4.0, uint32_t siemen = 3)
    {
        fs = sampleRate; size_t n = 8; while (n < (size_t) (maxSec * fs)) n <<= 1; for (auto& b : buf) b.assign (n, 0.0f); mask = n - 1; rng.seedWith (siemen); reset();
    }
    void reset() { for (auto& b : buf) std::fill (b.begin(), b.end(), 0.0f); for (auto& r : rae) r.on = false; w = 0; taynna = 0; seuraava = 0; taso = 1; }
    void set (double koko, double tiheys, double hajonta, double verho)
    { len = 0.008 * std::pow (75.0, c01 (koko)); lim = 0.35 * std::pow (40.0, c01 (tiheys)); haj = c01 (hajonta); ver = c01 (verho); }
    void setSavel (int m) { savel = std::clamp (m, 0, 3); }
    void setSointu (const int* n, int c) { ns = std::min (c, 6); for (int i = 0; i < ns; ++i) sointu[(size_t) i] = n[i] - n[0]; }
    void setKaanteinen (double k) { kaan = c01 (k); }
    void setLeveys (double l) { lev = c01 (l); }
    void setJaada (bool j) { jaa = j; }
    int soivia() const { int n = 0; for (auto& r : rae) n += r.on; return n; }

    void process (double& l, double& r)
    {
        if (! jaa) { buf[0][w] = (float) l; buf[1][w] = (float) r; w = (w + 1) & mask; taynna = std::min (taynna + 1, mask); }
        if ((seuraava -= 1.0) <= 0)
        {
            const double vali = len * fs / lim; seuraava += std::max (24.0, vali * (0.5 + rng.uni()));     // epätasainen väli: ei surinaa
            synnyta();
        }
        double yl = 0, yr = 0;
        for (auto& g : rae)
        {
            if (! g.on) continue;
            const double p = g.t / g.len; if (p >= 1) { g.on = false; continue; }
            const double e = verho (p, g.verho);
            const double q = g.x - std::floor (g.x / (double) (mask + 1)) * (double) (mask + 1); const size_t i = (size_t) q; const double f = q - (double) i;
            const double a = buf[0][i & mask] + f * (buf[0][(i + 1) & mask] - buf[0][i & mask]), b = buf[1][i & mask] + f * (buf[1][(i + 1) & mask] - buf[1][i & mask]);
            yl += e * (a * g.ll + b * g.rl); yr += e * (b * g.rr + a * g.lr); g.x += g.inc; g.t += 1;
        }
        const double k = (ver < 0.5 ? 0.68 + 0.57 * 2 * ver : 1.25) / std::sqrt (std::max (1.0, 0.55 * lim)); taso += 0.0005 * (k - taso); l = yl * taso; r = yr * taso;
    }

private:
    struct Rae { bool on = false; double x = 0, inc = 1, t = 0, len = 1, ll = 1, rr = 1, lr = 0, rl = 0, verho = 0.7; };
    static double c01 (double v) { return std::clamp (v, 0.0, 1.0); }
    // 0 = kantti (2 % reunat), 0,5 = kolmio, 1 = kello
    static double verho (double p, double v)
    {
        const double d = std::min (p, 1 - p) * 2, e = 0.04 + 0.96 * std::min (1.0, v * 2.0), t = std::min (1.0, d / e);
        const double s = v > 0.5 ? (v - 0.5) * 2 : 0.0; return t * (1 - s) + s * t * t * (3 - 2 * t);
    }
    void synnyta()
    {
        Rae* g = nullptr; for (auto& r : rae) if (! r.on) { g = &r; break; }
        if (g == nullptr || taynna < 64) return;
        double st = 0; const double u = rng.uni();
        if (savel == 1) st = u < 0.45 ? 0 : u < 0.8 ? 12 : -12;
        else if (savel == 2) { static const double q[5] = { 0, 7, 12, -5, 19 }; st = q[std::min (4, (int) (u * 5))]; }
        else if (savel == 3 && ns > 0) st = (sointu[(size_t) std::min (ns - 1, (int) (u * ns))] % 12) + (rng.uni() < 0.35 ? 12 : 0);
        const double inc = std::pow (2.0, st / 12.0), n = std::max (32.0, len * fs * (1.0 + 0.4 * haj * rng.bi())); const bool taka = rng.uni() < kaan;
        // Raja: lukukohta ei saa ohittaa kirjoituskohtaa eikä pudota puskurin perältä.
        const double alin = taka ? 4.0 : n * std::max (0.0, jaa ? inc : inc - 1.0) + 4.0, ylin = (double) taynna - 8.0 - n * (taka ? 1.0 + inc : inc < 1 ? 1.0 - inc : 0.0);
        if (ylin <= alin) return;
        const double d = std::min (ylin, alin + (jaa ? 1.0 : haj * haj) * rng.uni() * (ylin - alin));
        g->x = (double) w - d; g->inc = taka ? -inc : inc; g->t = 0; g->len = n; g->verho = ver; g->on = true;
        const double pan = lev * rng.bi(); g->ll = std::min (1.0, 1 - pan) * (1 - 0.5 * lev); g->rr = std::min (1.0, 1 + pan) * (1 - 0.5 * lev); g->rl = std::min (1.0, 1 - pan) * 0.5 * lev; g->lr = std::min (1.0, 1 + pan) * 0.5 * lev;
    }
    double fs = 48000, len = 0.1, lim = 4, haj = 0.3, ver = 0.7, kaan = 0, lev = 0.7, seuraava = 0, taso = 1;
    int savel = 0, ns = 0; bool jaa = false; size_t w = 0, mask = 7, taynna = 0;
    std::array<int, 6> sointu {}; std::vector<float> buf[2]; std::array<Rae, kRakeita> rae; rv::Rng rng;
};

class Raerytmi
{
public:
    enum Tapa { Toisto = 0, Takaperin, Tiheys, Puolikas, Vanha, Oktaavi, kTavat };
    void prepare (double sampleRate, double maxSec = 8.0)
    { fs = sampleRate; size_t n = 8; while (n < (size_t) (maxSec * fs)) n <<= 1; for (auto& b : buf) b.assign (n, 0.0f); mask = n - 1; reset(); }
    void reset() { for (auto& b : buf) std::fill (b.begin(), b.end(), 0.0f); w = 0; taynna = 0; nyt = {}; ennen = {}; x = 1; viim = -1000000; }
    void set (double maara, double viipaleIskuina, double villiys, uint32_t siemen = 1, int jakso = 64)
    { m = std::clamp (maara, 0.0, 1.0); vi = std::clamp (viipaleIskuina, 0.03125, 4.0); vil = std::clamp (villiys, 0.0, 1.0); sie = siemen; jak = std::max (1, jakso); }
    int tapa() const { return nyt.on ? nyt.tapa : -1; }

    void process (double& l, double& r, double ppq, double bpm)
    {
        buf[0][w] = (float) l; buf[1][w] = (float) r; w = (w + 1) & mask; taynna = std::min (taynna + 1, mask);
        const long k = (long) std::floor (ppq / vi + 1e-6);
        if (k != viim) { viim = k; ennen = nyt; nyt = paata (k, bpm); x = 0; }
        double al = l, ar = r, bl = l, br = r; lue (nyt, al, ar);
        if (x < 1) { lue (ennen, bl, br); l = bl + x * (al - bl); r = br + x * (ar - br); x = std::min (1.0, x + 1.0 / (0.004 * fs)); }
        else { l = al; r = ar; }
    }

private:
    struct V { bool on = false; int tapa = 0; double alku = 0, len = 1, inc = 1, t = 0; };
    static double arpa (uint32_t s, uint32_t a, uint32_t b) { uint32_t h = s * 2654435761u ^ (a + 1) * 3266489917u ^ (b + 7) * 668265263u; h ^= h >> 15; h *= 2246822519u; h ^= h >> 13; h *= 3266489917u; h ^= h >> 16; return h / 4294967296.0; }
    V paata (long k, double bpm) const
    {
        V v; const uint32_t q = (uint32_t) (((k % jak) + jak) % jak); const double S = vi * 60.0 / std::max (20.0, bpm) * fs;
        if (arpa (sie, q, 1) >= m || (double) taynna < S * 2 + 64) return v;
        v.on = true; const int n = 1 + (int) std::floor (vil * 0.999 * (kTavat - 1) + 0.5); v.tapa = std::min (n, (int) (arpa (sie, q, 2) * (n + 1)));
        double taakse = 1; v.len = S;
        if (v.tapa == Tiheys) v.len = S / (arpa (sie, q, 3) < 0.6 ? 2 : arpa (sie, q, 3) < 0.85 ? 4 : 3);
        else if (v.tapa == Puolikas) v.inc = 0.5; else if (v.tapa == Oktaavi) { v.inc = 2; v.len = S * 0.5; }
        else if (v.tapa == Vanha) taakse = 2 + std::floor (arpa (sie, q, 4) * 3);
        while (taakse > 1 && taakse * S + 64 > (double) taynna) taakse -= 1;
        v.alku = (double) w - taakse * S; return v;
    }
    void lue (V& v, double& l, double& r) const
    {
        if (! v.on) return;
        const double p = std::fmod (v.t, v.len), reuna = std::min (0.002 * fs, v.len * 0.1), e = std::min (1.0, std::min (p + 1, v.len - p) / reuna);     // sauma ei naksahda
        const double kohta = v.alku + (v.tapa == Takaperin ? v.len - 1 - p : p * v.inc), q = kohta - std::floor (kohta / (double) (mask + 1)) * (double) (mask + 1); const size_t i = (size_t) q; const double f = q - (double) i;
        l = e * (buf[0][i & mask] + f * (buf[0][(i + 1) & mask] - buf[0][i & mask])); r = e * (buf[1][i & mask] + f * (buf[1][(i + 1) & mask] - buf[1][i & mask])); v.t += 1;
    }
    double fs = 48000, m = 0.4, vi = 0.25, vil = 0.5, x = 1; uint32_t sie = 1; int jak = 64; long viim = -1000000; size_t w = 0, mask = 7, taynna = 0;
    std::vector<float> buf[2]; V nyt, ennen;
};

class Sointukielet
{
public:
    void prepare (double sampleRate) { fs = sampleRate; for (auto& k : ks) k.prepare (fs, (int) (fs / 30.0) + 16); for (auto& b : viive) b.allocate ((int) (0.12 * fs)); vahti.prepare (fs); reset(); }
    void reset() { for (auto& k : ks) k.clear(); for (auto& b : viive) b.clear(); for (auto& x : hp) x = 0; viritetty.fill (0); }
    void set (double soimisSek, double savy, double hajonta, double huojunta)
    { const double T = std::clamp (soimisSek, 0.05, 30.0), s = std::clamp (savy, 0.0, 1.0), h = std::clamp (huojunta, 0.0, 1.0); if (T != t60 || s != sv || h != hu) { t60 = T; sv = s; hu = h; viritetty.fill (0); } haj = std::clamp (hajonta, 0.0, 1.0); }
    // enintään neljä säveltä; puuttuvat täydennetään oktaaveilla, tyhjä lista jättää edellisen soinnun soimaan
    void setSointu (const int* n, int c)
    { if (c < 1) return; for (int i = 0; i < 4; ++i) { int m = n[std::min (c - 1, i % c)] + 12 * (i / c); if (c > 4 && i == 3) m = n[c - 1]; while (m < 36) m += 12; while (m > 96) m -= 12; nuotti[(size_t) i] = m; } }
    void process (double& l, double& r)
    {
        if (--ctl < 0)
        {
            ctl = 31;
            for (int i = 0; i < 4; ++i) for (int c = 0; c < 2; ++c)
            {
                const size_t j = (size_t) (i * 2 + c); const double f = 440.0 * std::pow (2.0, (nuotti[(size_t) i] - 69.0 + (c ? 1 : -1) * (0.01 + 0.10 * hu) * (1 + 0.3 * i)) / 12.0);
                if (std::abs (f - viritetty[j]) > 0.001) { if (viritetty[j] > 0) ks[j].scale (0.35); viritetty[j] = f; ks[j].tuneTo (f, std::pow (10.0, -3.0 / (f * t60)), 0.75 - 0.68 * sv); }
            }
        }
        const double in[2] = { l, r }; double y[2] {};
        for (int c = 0; c < 2; ++c) { hp[c] += 0.01 * (in[c] - hp[c]); viive[c].push ((float) (in[c] - hp[c])); }       // basso ei saa jyristä kieliä
        const double g = 0.055 + 0.10 / std::sqrt (1.0 + t60 * 3.0);
        for (int i = 0; i < 4; ++i) for (int c = 0; c < 2; ++c)
        {
            const double x = viive[(i + c) & 1 && haj > 0.3 ? 1 - c : c].get (1 + (int) (haj * haj * i * 0.028 * fs)); y[c] += ks[(size_t) (i * 2 + c)].tick (x * g, 0);     // hajonta: kielet soivat peräkkäin
        }
        float a = (float) (1.6 * y[0]), b = (float) (1.6 * y[1]); vahti.process (a, b); l = a; r = b;
    }

private:
    double fs = 48000, t60 = 2, sv = 0.5, haj = 0.2, hu = 0.3, hp[2] {}; int ctl = 0;
    std::array<int, 4> nuotti { 48, 55, 60, 63 }; std::array<double, 8> viritetty {}; std::array<KsString, 8> ks; rv::Delay viive[2]; rv::WetGuard vahti;
};
} // namespace kfx
