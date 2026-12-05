#pragma once
// Delayt (ei JUCEa), nimiavaruus kfx. Yhteiset palikat (rv::Delay, rv::PitchShift, rv::Fft, rv::Rng,
// rv::WetGuard) tulevat Reverbs.h:sta.
//
//   Luotain       Qu-Bit Nautilus -henkinen viiveverkko: 4 linjaa kanavaa kohti, Sensors / Dispersal / Reversal /
//                 Resolution, viivetilat Fade / Doppler / Shimmer / De-Shimmer, feedback-tilat Normal / Ping Pong /
//                 Cascade / Adrift, Chroma-efekti feedbackissa (LP4, HP4, bittimurska, saturaatio, taittaja, SOS),
//                 Freeze (beat repeat), Purge ja Sonar-CV/gate
//   Spektriviive  jokaisella taajuuskaistalla oma viiveaika (kallistus + hajonta), kaistakohtainen feedback,
//                 sävelsiirto feedbackissa ja spektrin jäädytys
//   Rakeviive     granulaarinen delay: grainit puskurista viiveen ympäriltä, sävel ja sen hajonta (myös kvantisoitu),
//                 spray, takaperin, feedback pilveen ja jäädytys
//   Kasetti       nauhakaiku: wow, flutter, kuluminen, kohina, saturaatio, katkot, kolme lukupäätä
//   Bbd           kellotettu bucket brigade: kellotaajuus = asteet / (2 · aika), joten pitkillä ajoilla syntyy aitoa
//                 laskostumista. Anti-alias-säädin, kompanderi (hengitys), kellomodulaatio
//   Digiviive     varhainen digitaalinen delay: sisäinen näytetaajuus ja bitit, aliasointi (0 = suodatettu,
//                 1 = paljas laskostuminen ja peilikuvat), kiinteä muisti, μ-law, bittivirheet, glitch-hypyt
//   Sointuviive   feedback kulkee valittujen sävelten moodien läpi: jokainen toisto kiteytyy sointua kohti
//   Parviviive    2–32 iskua, joiden voimakkuus seuraa tekstuuria ja ajoitus kaarta. Iskut voivat surista parvena
//   Perusviive    siisti stereo-/ping-pong-delay (suotimet, lämpö, modulaatio, aikaliuku)
//   Diffuusioviive toistot sumenevat allpass-ketjussa joka kierroksella kaiuksi
//   Aikakone      OAM Time Machine / Tap-O-Matic -henkinen 8 hanan delay
//   Ilmakeha      NE Electus Versio -henkinen kellotettu ilmakehägeneraattori (16 linjaa, Dense, Regen, LIM/DST/SHM, L/C/R)
//   Monikampa     kampa-resonaattori, jonka silmukasta luetaan 1–16 hanaa (Tasainen / Fibonacci / Karplus)
//   rytmiKuvio    16 iskun paikat kuviosta (Tasainen, Kiihtyvä, Hidastuva, Swing, Fibonacci, 3-3-2, Satunnainen, Pisarat)
//   Sadekone      Intellijel Rainmaker -henkinen 16 hanan rytmiviive (kuviot, kaaret, hanakohtainen suodin ja sävel)
//                 ja kampa-resonaattori (rinnakkain tai sarjassa, MIDI-sävel)
//
// Yhteistä: prepare(fs, ...), setterit blokin välein, process(l, r) yksi stereonäyte paikallaan, mix 0..1.
// Märällä on pehmeä katto (≤ 0,9). Ajat sekunteina; tempoon: kfx::beatsToSeconds(bpm, iskuja).
#include "Reverbs.h"

namespace kfx
{
inline double beatsToSeconds (double bpm, double beats) { return 60.0 / std::max (1.0, bpm) * beats; }
using rv::kPi;

namespace dl
{
// takaisinkytkennän turvaleikkuri: lineaarinen ~±1:een asti, sitten pehmeästi kohti ±2
inline float fbClip (float x) { return std::abs (x) < 1.0f ? x : (x > 0 ? 1.0f : -1.0f) * (1.0f + std::tanh (std::abs (x) - 1.0f)); }

// Sävelluokkien moodipankki (Viritetty-kaiun resonaattorit): yksikkövahvistus moodien keskellä
struct NoteBank
{
    static constexpr int kMax = 112;
    int n = 0;
    std::array<double, kMax> cr {}, ci {}, inG {}, zr {}, zi {};
    void clear() { zr.fill (0); zi.fill (0); }
    void build (uint16_t mask, double widthCents, double minT60, double a4, double fs, double fLo = 40.0, double fHi = 9000.0)
    {
        int k = 0;
        for (int oct = 0; oct < 11 && k < kMax; ++oct)
            for (int pc = 0; pc < 12 && k < kMax; ++pc)
            {
                if (! (mask & (1u << pc))) continue;
                const double f = a4 * std::pow (2.0, (oct * 12 + pc - 57) / 12.0);
                if (f < fLo || f > std::min (fHi, 0.45 * fs)) continue;
                const double bw = f * (std::pow (2.0, widthCents / 1200.0) - 1.0);
                double one = std::max (kPi * bw / fs, 6.9078 / (std::max (0.05, minT60) * fs));
                one = std::min (one, 0.5);
                const double r = 1.0 - one, w = 2.0 * kPi * f / fs;
                cr[(size_t) k] = r * std::cos (w); ci[(size_t) k] = r * std::sin (w); inG[(size_t) k] = one;
                ++k;
            }
        for (int j = k; j < n; ++j) zr[(size_t) j] = zi[(size_t) j] = 0;
        n = k;
        // Päällekkäiset moodit ja negatiivisten taajuuksien peilit muuttavat vahvistusta moodien kohdalla.
        // Normitetaan iteratiivisesti jokaisen moodin keskikohdan vaste ykköseksi ja lopuksi koko pankin
        // huippu korkeintaan ykköseksi, jotta feedback pysyy vakaana.
        auto respAt = [&] (int j) {
            const std::complex<double> e = std::polar (1.0, -std::atan2 (ci[(size_t) j], cr[(size_t) j]));
            std::complex<double> h = 0;
            for (int m = 0; m < n; ++m)
            {
                const std::complex<double> p (cr[(size_t) m], ci[(size_t) m]);
                h += inG[(size_t) m] * (1.0 / (1.0 - p * e) + 1.0 / (1.0 - std::conj (p) * e));
            }
            return std::abs (h);
        };
        for (int it = 0; it < 4; ++it)
        {
            std::array<double, kMax> g {};
            for (int j = 0; j < n; ++j) g[(size_t) j] = respAt (j);
            for (int j = 0; j < n; ++j) inG[(size_t) j] /= std::max (0.05, g[(size_t) j]);
        }
        double peak = 0;
        for (int j = 0; j < n; ++j) peak = std::max (peak, respAt (j));
        if (peak > 1.0) for (int j = 0; j < n; ++j) inG[(size_t) j] /= peak;
    }
    double tick (double x)
    {
        double s = 0;
        for (int k = 0; k < n; ++k)
        {
            const double a = zr[(size_t) k], b = zi[(size_t) k];
            const double nr = cr[(size_t) k] * a - ci[(size_t) k] * b + x * inG[(size_t) k];
            zi[(size_t) k] = ci[(size_t) k] * a + cr[(size_t) k] * b;
            zr[(size_t) k] = nr;
            s += 2.0 * nr;
        }
        if (! std::isfinite (s)) { clear(); s = 0; }
        return s;
    }
};

// Tekstuurit (samat nimet kuin Parvikaiussa)
inline double texture (int t, double u, uint32_t seed)
{
    u = std::clamp (u, 0.0, 1.0);
    switch (t)
    {
        case 0: return std::exp (-4.0 * u);                                   // Hajoava
        case 1: return 1.0;                                                   // Portti
        case 2: { const double f = u * 4.0 - std::floor (u * 4.0); return f < 0.35 ? 1.0 : 0.15; } // Pulssi
        case 3: return 0.1 + 0.9 * std::pow (u, 1.3);                         // Turpoaminen
        case 4: return std::exp (-4.0 * (1.0 - u));                           // Käänteinen
        case 5: return rv::hash01 ((int) (u * 12.0), 5, 2, seed) > 0.4 ? 0.3 + 0.7 * rv::hash01 ((int) (u * 12.0), 3, 7, seed) : 0.0; // Sirpaleet
        case 6: return 0.5 + 0.5 * std::cos (2.0 * kPi * 2.0 * u);           // Aalto
        default: return 1.0;
    }
}
} // namespace dl

// ===========================================================================
// Luotain: Qu-Bit Nautilus -henkinen viiveverkko
//   setTime(s)              perusaika (Resolution · kello). Apuri: resolutionSeconds(bpm, indeksi)
//   setSensors(0..1)        aktiiviset linjaparit 1..4 (2..8 linjaa)
//   setDispersal(0..1)      linjojen välit: linja i soi ajassa t·(1 + i·dispersal). Yhdellä parilla R hienovirittyy
//   setReversal(0..1)       0..8 takaperin soivaa linjaa järjestyksessä 1L, 1R, 2L, 2R, 3L, 3R, 4L, 4R
//   setFeedback(0..1)       0 = yksi toisto, 1 = loputon (pehmeä leikkuri pitää tason)
//   setDelayMode(m)         Fade / Doppler / Shimmer / DeShimmer; setShimmerInterval(1..12 puolisävelaskelta)
//   setFeedbackMode(m)      Normal / PingPong / Cascade / Adrift
//   setChroma(tyyppi, depth) feedbackissa: Absorptio (LP4), Kuohu (HP4), Taittuminen (bittimurska, depth valitsee
//                           kiinteän asetuksen), Pulssi (lämmin saturaatio), Toimintahäiriö (taittaja), SOS (raju särö)
//   setFreeze(bool)         lukitsee puskurit (pituus = linjan aika lukitushetkellä). Lukittuna aikaa muuttamalla
//                           syntyy uusia rytmejä samasta puskurista (beat repeat)
//   purge()                 tyhjentää linjat
//   sonarCv() 0..1, sonarGate(): viiveiden "pingeistä" syntyvä porrastettu CV ja 50 %:n portti
// ===========================================================================
class Luotain
{
public:
    enum DelayMode { Fade = 0, Doppler, Shimmer, DeShimmer, DelayModeCount };
    enum FeedbackMode { Normal = 0, PingPong, Cascade, Adrift, FeedbackModeCount };
    enum Chroma { Absorptio = 0, Kuohu, Taittuminen, Pulssi, Toimintahairio, Sos, ChromaCount };
    static const char* delayModeName (int m) { static const char* n[] = { "Fade", "Doppler", "Shimmer", "De-Shimmer" }; return (m >= 0 && m < DelayModeCount) ? n[m] : "?"; }
    static const char* feedbackModeName (int m) { static const char* n[] = { "Normal", "Ping Pong", "Cascade", "Adrift" }; return (m >= 0 && m < FeedbackModeCount) ? n[m] : "?"; }
    static const char* chromaName (int c) { static const char* n[] = { "Absorptio (LP4)", "Kuohu (HP4)", "Taittuminen (murska)", "Pulssi (saturaatio)", "Toimintahäiriö (taittaja)", "SOS (särö)" }; return (c >= 0 && c < ChromaCount) ? n[c] : "?"; }

    // Resolution-asteikko: 2 tahtia ... 1/512, pisteelliset ja trioliarvot (iskuina, neljäsosa = 1)
    static int resolutionCount() { return (int) resTable().size(); }
    static double resolutionBeats (int i) { const auto& t = resTable(); return t[(size_t) std::clamp (i, 0, (int) t.size() - 1)].beats; }
    static const char* resolutionName (int i) { const auto& t = resTable(); return t[(size_t) std::clamp (i, 0, (int) t.size() - 1)].name; }
    static double resolutionSeconds (double bpm, int i) { return beatsToSeconds (bpm, resolutionBeats (i)); }

    void prepare (double sampleRate, double maxSeconds = 10.0, uint32_t seed = 1)
    {
        fs = sampleRate; rng.seedWith (seed);
        maxT = std::clamp (maxSeconds, 0.1, 40.0);
        for (auto& ch : line)
            for (auto& L : ch)
            {
                L.buf.allocate ((int) (2.0 * maxT * fs) + 64);   // 2× takaperin soittoa varten
                L.ps.prepare (fs, 0.06);
                L.t = L.tOld = L.tTarget = 0.5 * fs; L.xf = 1.0;
            }
        guard.prepare (fs);
        aGlide = 1.0 - std::exp (-1.0 / (0.15 * fs));
        updateTargets();
        for (auto& ch : line) for (auto& L : ch) { L.t = L.tOld = L.tTarget; }
        updateChroma();
        purge();
    }
    void purge()
    {
        for (auto& ch : line) for (auto& L : ch) { L.buf.clear(); L.ps.clear(); L.y = 0; L.fb = 0; L.chroma.reset(); L.ping = 0; }
        frozen = false;
    }

    void setTime (double seconds) { time = std::clamp (seconds, 0.001, maxT); updateTargets(); }
    void setSensors (double s) { sensors = std::clamp (s, 0.0, 1.0); active = 1 + std::min (3, (int) (sensors * 4.0)); updateTargets(); }
    void setDispersal (double d) { disp = std::clamp (d, 0.0, 1.0); updateTargets(); }
    void setReversal (double r) { const int nr = (int) std::lround (std::clamp (r, 0.0, 1.0) * 8.0); for (int k = 0; k < 8; ++k) line[k & 1][k >> 1].rev = k < nr; }
    void setFeedback (double f) { fbAmt = std::clamp (f, 0.0, 1.0); }
    void setMix (double m) { mix = std::clamp (m, 0.0, 1.0); }
    void setDelayMode (int m) { dmode = std::clamp (m, 0, DelayModeCount - 1); updateShimmer(); }
    void setShimmerInterval (int semis) { interval = std::clamp (semis, 1, 12); updateShimmer(); }
    void setFeedbackMode (int m) { fmode = std::clamp (m, 0, FeedbackModeCount - 1); }
    void setChroma (int type, double depth) { chroma = std::clamp (type, 0, ChromaCount - 1); depthAmt = std::clamp (depth, 0.0, 1.0); updateChroma(); }
    void setFreeze (bool f)
    {
        if (f && ! frozen) for (auto& ch : line) for (auto& L : ch) { L.frozenLen = std::max (64.0, L.t); L.fph = 0; }
        frozen = f;
    }
    bool isFrozen() const { return frozen; }
    double sonarCv() const { return cv; }
    bool sonarGate() const { return gateLeft > 0; }
    int activePairs() const { return active; }

    void process (float& l, float& r)
    {
        const float in[2] = { l, r };
        const int nAll = 4;
        double y[2][4];
        // 1) luku
        for (int c = 0; c < 2; ++c)
            for (int i = 0; i < nAll; ++i)
            {
                Line& L = line[c][i];
                // aika liikkuu tilan mukaan
                if (dmode == Doppler) L.t += aGlide * (L.tTarget - L.t);
                else if (L.xf >= 1.0 && std::abs (L.tTarget - L.t) > 0.5) { L.tOld = L.t; L.t = L.tTarget; L.xf = 0.0; }
                double v;
                if (frozen) v = readFrozen (L);
                else if (L.rev) v = readReverse (L);
                else
                {
                    v = L.buf.getf (L.t);
                    if (L.xf < 1.0)
                    {
                        const double a = 0.5 - 0.5 * std::cos (kPi * L.xf);
                        v = (1.0 - a) * L.buf.getf (L.tOld) + a * v;
                        L.xf = std::min (1.0, L.xf + 1.0 / (0.05 * fs));
                    }
                }
                L.y = v; y[c][i] = v;
                // sonar: pingi aina, kun linjan aika on kulunut
                if (i < active && (L.ping += 1.0) >= L.t) { L.ping -= L.t; onPing (c, i); }
            }
        if (gateLeft > 0) --gateLeft;
        // 2) feedback-signaalit: (shimmer) -> chroma
        double f[2][4];
        for (int c = 0; c < 2; ++c)
            for (int i = 0; i < nAll; ++i)
            {
                Line& L = line[c][i];
                double s = y[c][i];
                if (dmode == Shimmer || dmode == DeShimmer) s = L.ps.tick ((float) s);
                f[c][i] = L.chroma.tick ((float) s);
            }
        // 3) kirjoitus reitityksen mukaan
        const double g = fbAmt;
        if (! frozen)
            for (int c = 0; c < 2; ++c)
                for (int i = 0; i < nAll; ++i)
                {
                    double w = 0;
                    switch (fmode)
                    {
                        case Normal:   w = in[c] + g * f[c][i]; break;
                        case PingPong: w = in[c] + g * f[1 - c][i]; break;
                        case Cascade:  w = (i == 0) ? in[c] + g * f[c][3] : f[c][i - 1]; break;
                        case Adrift:   w = (i == 0) ? in[c] + g * f[1 - c][3] : f[1 - c][i - 1]; break;
                        default: break;
                    }
                    w = dl::fbClip ((float) w);
                    line[c][i].buf.push ((float) w);
                }
        // 4) märkä: aktiiviset linjat (Cascade/Adrift: Sensors valitsee, mitkä ketjun linjat kuuluvat)
        double wet[2] = { 0, 0 };
        for (int c = 0; c < 2; ++c)
            for (int i = 0; i < active; ++i) wet[c] += y[c][i];
        const double norm = 1.0 / std::sqrt ((double) active);
        float wl = (float) (wet[0] * norm), wr = (float) (wet[1] * norm);
        guard.process (wl, wr);
        l = (float) ((1.0 - mix) * l + mix * wl);
        r = (float) ((1.0 - mix) * r + mix * wr);
    }

private:
    struct ChromaFx
    {
        int type = 0; double depth = 0, fs = 48000;
        Svf a, b; double hold = 0, ph = 0, step = 1, q = 65536;
        void reset() { a.reset(); b.reset(); hold = 0; ph = 0; }
        void set (int t, double d, double sampleRate, int lineIdx)
        {
            type = t; depth = d; fs = sampleRate;
            if (t == 0) { const double fc = 20000.0 * std::pow (0.01, d); a.set (fc, 0.541, fs); b.set (fc, 1.307, fs); }
            if (t == 1) { const double fc = 20.0 * std::pow (200.0, d); a.set (fc, 0.541, fs); b.set (fc, 1.307, fs); }
            if (t == 2)
            {
                // kiinteät murska-asetukset (bitit, taajuusjakaja); linjoilla hieman eri
                static const double tab[8][2] = { { 12, 2 }, { 10, 3 }, { 8, 4 }, { 6, 2 }, { 8, 8 }, { 5, 6 }, { 4, 12 }, { 3, 20 } };
                const int k = std::min (7, (int) (d * 8.0));
                q = std::pow (2.0, tab[k][0] - 1); step = 1.0 / (tab[k][1] + (lineIdx % 3));
            }
        }
        float tick (float x)
        {
            if (depth <= 0.0) return x;
            switch (type)
            {
                case 0: { double bp, hp; const double y = a.tick (x, bp, hp); return (float) b.tick (y, bp, hp); }
                case 1: { double bp, hp; a.tick (x, bp, hp); const double h1 = hp; b.tick (h1, bp, hp); return (float) hp; }
                case 2: { ph += step; if (ph >= 1.0) { ph -= 1.0; hold = std::round (x * q) / q; } return (float) hold; }
                case 3: { const double g = 1.0 + 8.0 * depth; return (float) (std::tanh (g * x) / g * (1.0 + 0.5 * depth)); }
                case 4: { const double g = 1.0 + 6.0 * depth; return (float) (std::sin (0.5 * kPi * g * x) / (0.5 * kPi * g) * 1.4); }
                case 5: { const double g = 1.0 + 40.0 * depth; return (float) (0.6 * std::tanh (g * x + 0.15 * depth)); }
                default: return x;
            }
        }
    };
    struct Line
    {
        rv::Delay buf; rv::PitchShift ps; ChromaFx chroma;
        double t = 24000, tOld = 24000, tTarget = 24000, xf = 1, revPh = 0, y = 0, fb = 0, ping = 0, frozenLen = 0, fph = 0;
        bool rev = false;
    };
    struct Res { double beats; const char* name; };
    static const std::vector<Res>& resTable()
    {
        static const std::vector<Res> t = {
            { 8, "2 tahtia" }, { 4, "1 tahti" }, { 3, "1/2." }, { 2, "1/2" }, { 4.0 / 3, "1/2t" }, { 1.5, "1/4." }, { 1, "1/4" },
            { 2.0 / 3, "1/4t" }, { 0.75, "1/8." }, { 0.5, "1/8" }, { 1.0 / 3, "1/8t" }, { 0.375, "1/16." }, { 0.25, "1/16" },
            { 1.0 / 6, "1/16t" }, { 0.125, "1/32" }, { 1.0 / 12, "1/32t" }, { 0.0625, "1/64" }, { 1.0 / 32, "1/128" },
            { 1.0 / 64, "1/256" }, { 1.0 / 128, "1/512" } };
        return t;
    }

    double fs = 48000, maxT = 10, time = 0.5, sensors = 0, disp = 0, fbAmt = 0.4, mix = 0.4, depthAmt = 0, aGlide = 0.001, cv = 0;
    int active = 1, dmode = Fade, fmode = Normal, chroma = Absorptio, interval = 12, gateLeft = 0;
    long pings = 0;
    bool frozen = false;
    Line line[2][4];
    rv::Rng rng;
    rv::WetGuard guard;

    void updateTargets()
    {
        for (int c = 0; c < 2; ++c)
            for (int i = 0; i < 4; ++i)
            {
                double t = time * (1.0 + i * disp);
                if (active == 1 && c == 1) t *= 1.0 + 0.04 * disp;   // yksi pari: Dispersal hienovirittää
                line[c][i].tTarget = std::clamp (t * fs, 4.0, maxT * fs);
            }
    }
    void updateShimmer()
    {
        const double ratio = dmode == Shimmer ? std::pow (2.0, interval / 12.0) : dmode == DeShimmer ? std::pow (2.0, -interval / 12.0) : 1.0;
        for (auto& ch : line) for (auto& L : ch) L.ps.setRatio (ratio);
    }
    void updateChroma() { int k = 0; for (auto& ch : line) for (auto& L : ch) L.chroma.set (chroma, depthAmt, fs, k++); }

    double readReverse (Line& L)
    {
        // kaksi lukupäätä puolen jakson päässä, viive kasvaa 2 / näyte -> takaperin normaalinopeudella
        const double seg = std::max (64.0, L.t);
        L.revPh += 1.0 / seg; L.revPh -= std::floor (L.revPh);
        double p2 = L.revPh + 0.5; p2 -= std::floor (p2);
        const double sa = std::sin (kPi * L.revPh), sb = std::sin (kPi * p2);
        return L.buf.getf (2.0 * L.revPh * seg + 3.0) * sa * sa + L.buf.getf (2.0 * p2 * seg + 3.0) * sb * sb;
    }
    double readFrozen (Line& L)
    {
        const double p = std::clamp (L.tTarget, 64.0, L.frozenLen);
        L.fph += 1.0; if (L.fph >= p) L.fph -= p;
        const double pos = L.rev ? p - L.fph : L.fph;
        const double edge = std::min (1.0, std::min (L.fph, p - L.fph) / 96.0);   // ei naksahdusta silmukan saumassa
        return L.buf.getf (L.frozenLen - pos + 2.0) * edge;
    }
    void onPing (int c, int i)
    {
        double s = 0;
        for (int k = 0; k < active; ++k) s += line[0][k].ping / line[0][k].t + 0.5 * line[1][k].ping / line[1][k].t;
        ++pings;
        // porrastettu CV: kultaisen leikkauksen askel pingilaskurista + linjojen vaiheet -> ei-toistuva kuvio,
        // joka seuraa viiveiden rytmiä (Dispersal ja Sensors muuttavat sitä)
        const double v = 0.6180339887 * pings + 0.37 * s + 0.13 * (c + 2 * i);
        cv = std::floor ((v - std::floor (v)) * 16.0) / 15.0;
        double tmin = 1e9;
        for (int k = 0; k < active; ++k) tmin = std::min (tmin, line[0][k].t);
        gateLeft = (int) (0.5 * tmin);
    }
};

// ===========================================================================
// Spektriviive: taajuuskaistakohtainen viive (STFT 1024 / hyppy 256)
//   set(aika s, feedback 0..1, mix)
//   setTilt(−1..1): kaistan viive = aika · (f / 1 kHz)^tilt (+ = diskantit myöhemmin, − = bassot myöhemmin)
//   setScatter(0..1): satunnainen kaistakohtainen hajonta (±1 oktaavi ajassa täydellä arvolla) -> sirisevä, hajoava kaiku
//   setDamp(0..1): feedback heikkenee kohti diskantteja
//   setShift(puolisävelaskeleet): feedback siirtää spektriä (spiraali ylös tai alas)
//   setFreeze(bool): kaistojen voimakkuudet pysähtyvät ja vaiheet etenevät (soiva jäätynyt spektri)
//   Viive sisältää STFT:n oman viiveen (768 näytettä), joten lyhin aika on ~21 ms.
// ===========================================================================
class Spektriviive
{
public:
    static constexpr int N = 1024, H = 256, B = N / 2 + 1;
    void prepare (double sampleRate, double maxSeconds = 4.0, uint32_t seed = 1)
    {
        fs = sampleRate; rng.seedWith (seed);
        F = (int) (std::clamp (maxSeconds, 0.1, 20.0) * fs / H) + 4;
        fft.init (N);
        win.resize (N);
        for (int i = 0; i < N; ++i) win[(size_t) i] = (float) (0.5 - 0.5 * std::cos (2.0 * kPi * i / N));
        for (int c = 0; c < 2; ++c)
        {
            ch[c].inFifo.assign (N, 0.0f); ch[c].outFifo.assign (N, 0.0f); ch[c].accum.assign (2 * N, 0.0f);
            ch[c].ring.assign ((size_t) F * B, {});
            ch[c].mag.assign (B, 0.0); ch[c].ph.assign (B, 0.0);
        }
        buf.resize (N); X.resize (B); Y.resize (B);
        scat.resize (B); dk.assign (B, 1); fbk.assign (B, 0.0);
        for (auto& s : scat) s = rng.bi();
        guard.prepare (fs);
        rover = N - H; wf = 0; dirty = true;
        reset();
    }
    void reset()
    {
        for (auto& c : ch)
        {
            std::fill (c.inFifo.begin(), c.inFifo.end(), 0.0f); std::fill (c.outFifo.begin(), c.outFifo.end(), 0.0f);
            std::fill (c.accum.begin(), c.accum.end(), 0.0f); std::fill (c.ring.begin(), c.ring.end(), std::complex<float> {});
            std::fill (c.mag.begin(), c.mag.end(), 0.0);
        }
        rover = N - H; fz = 0;
    }
    void set (double seconds, double feedback, double mix_) { time = seconds; fb = std::clamp (feedback, 0.0, 0.99); mix = std::clamp (mix_, 0.0, 1.0); dirty = true; }
    void setTilt (double t) { tilt = std::clamp (t, -1.0, 1.0); dirty = true; }
    void setScatter (double s) { scatter = std::clamp (s, 0.0, 1.0); dirty = true; }
    void setDamp (double d) { damp = std::clamp (d, 0.0, 1.0); dirty = true; }
    // ylöspäin siirrossa yksi lähdekaista syöttää useaa kaistaa: energia jaetaan, ettei feedback kasva
    void setShift (double semis) { ratio = std::pow (2.0, std::clamp (semis, -24.0, 24.0) / 12.0); shiftNorm = ratio > 1.0 ? 1.0 / std::sqrt (ratio) : 1.0; }
    void setFreeze (bool f) { freeze = f; }
    static constexpr int latency() { return N - H; }

    void process (float& l, float& r)
    {
        if (dirty) { dirty = false; coeffs(); }
        const float in[2] = { l, r };
        float out[2];
        for (int c = 0; c < 2; ++c)
        {
            ch[c].inFifo[(size_t) rover] = in[c];
            out[c] = ch[c].outFifo[(size_t) (rover - (N - H))];
        }
        if (++rover >= N) { rover = N - H; frame(); }
        guard.process (out[0], out[1]);
        l = (float) ((1.0 - mix) * l + mix * out[0]);
        r = (float) ((1.0 - mix) * r + mix * out[1]);
    }

private:
    struct Chan { std::vector<float> inFifo, outFifo, accum; std::vector<std::complex<float>> ring; std::vector<double> mag, ph; };
    double fs = 48000, time = 0.4, fb = 0.5, mix = 0.4, tilt = 0, scatter = 0, damp = 0.3, ratio = 1, shiftNorm = 1, fz = 0;
    bool freeze = false, dirty = true;
    int F = 100, rover = 0, wf = 0;
    Chan ch[2];
    rv::Fft fft;
    rv::Rng rng;
    std::vector<float> win;
    std::vector<std::complex<float>> buf, X, Y;
    std::vector<double> scat, fbk;
    std::vector<int> dk;
    rv::WetGuard guard;

    void coeffs()
    {
        const double base = std::max (1.0, (time * fs - (N - H)) / H);
        for (int k = 0; k < B; ++k)
        {
            const double f = std::max (40.0, (double) k * fs / N);
            const double d = base * std::pow (f / 1000.0, tilt) * std::pow (2.0, scatter * scat[(size_t) k]);
            dk[(size_t) k] = std::clamp ((int) std::lround (d), 1, F - 1);
            fbk[(size_t) k] = fb * (1.0 - damp * std::pow ((double) k / B, 0.7));
        }
    }
    void frame()
    {
        const double fzTarget = freeze ? 1.0 : 0.0;
        const double fzStep = 0.25;
        const double fzPrev = fz;
        fz = fz < fzTarget ? std::min (fzTarget, fz + fzStep) : std::max (fzTarget, fz - fzStep);
        constexpr float norm = 1.0f / (N * 1.5f);
        constexpr float lim = 0.5f * N;
        for (int c = 0; c < 2; ++c)
        {
            Chan& C = ch[c];
            for (int i = 0; i < N; ++i) buf[(size_t) i] = { C.inFifo[(size_t) i] * win[(size_t) i], 0.0f };
            fft.run (buf.data(), false);
            for (int k = 0; k < B; ++k) X[(size_t) k] = buf[(size_t) k];
            auto at = [&] (int j) -> const std::complex<float>& { int fi = wf - dk[(size_t) j]; if (fi < 0) fi += F; return C.ring[(size_t) fi * B + (size_t) j]; };
            for (int k = 0; k < B; ++k)
            {
                Y[(size_t) k] = at (k);
                int src = ratio == 1.0 ? k : (int) std::lround (k / ratio);
                const std::complex<float> fbv = (src >= 0 && src < B) ? at (src) : std::complex<float> {};
                std::complex<float> z = X[(size_t) k] + (float) (fbk[(size_t) k] * shiftNorm) * fbv;
                const float m = std::abs (z);
                if (m > lim) z *= lim / m;   // kaistan katto: feedback ei kasva rajatta
                if (fz < 1.0) C.ring[(size_t) wf * B + (size_t) k] = z;   // jäätyneenä rengas pysähtyy
            }
            // jäädytys: voimakkuus pidetään, vaiheet etenevät kaistan keskitaajuudella (+ pieni hajonta)
            for (int k = 0; k < B; ++k)
            {
                const double m = std::abs (Y[(size_t) k]);
                if (fzPrev == 0.0 && fz > 0.0) { C.mag[(size_t) k] = 0.5 * C.mag[(size_t) k] + 0.5 * m; C.ph[(size_t) k] = std::arg (Y[(size_t) k]); }
                if (fz == 0.0) C.mag[(size_t) k] = 0.8 * C.mag[(size_t) k] + 0.2 * m;
                C.ph[(size_t) k] += 0.5 * kPi * k + 0.25 * rng.bi();
                if (fz > 0.0)
                    Y[(size_t) k] = (float) (1.0 - fz) * Y[(size_t) k] + (float) fz * std::polar ((float) C.mag[(size_t) k], (float) std::remainder (C.ph[(size_t) k], 2 * kPi));
            }
            for (int k = 0; k < B; ++k)
            {
                buf[(size_t) k] = Y[(size_t) k];
                if (k > 0 && k < N / 2) buf[(size_t) (N - k)] = std::conj (Y[(size_t) k]);
            }
            buf[0] = { buf[0].real(), 0.0f }; buf[(size_t) N / 2] = { buf[(size_t) N / 2].real(), 0.0f };
            fft.run (buf.data(), true);
            for (int i = 0; i < N; ++i) C.accum[(size_t) i] += buf[(size_t) i].real() * win[(size_t) i] * norm;
            for (int i = 0; i < H; ++i) C.outFifo[(size_t) i] = std::isfinite (C.accum[(size_t) i]) ? C.accum[(size_t) i] : 0.0f;
            std::memmove (C.accum.data(), C.accum.data() + H, sizeof (float) * (size_t) (2 * N - H));
            std::fill (C.accum.begin() + (2 * N - H), C.accum.end(), 0.0f);
            std::memmove (C.inFifo.data(), C.inFifo.data() + H, sizeof (float) * (size_t) (N - H));
        }
        if (fz < 1.0) wf = (wf + 1) % F;
    }
};

// ===========================================================================
// Rakeviive: granulaarinen delay
//   set(aika s, koko s 0,01–0,5, tiheys grainia/s 1–100, feedback 0..1, mix)
//   setPitch(puolisävelaskeleet, hajonta puolisävelaskelina, kvantisoi): kvantisoitu hajonta valitsee
//       välit {−12, −5, 0, 7, 12, 19}
//   setSpray(0..1): lukukohdan satunnaisuus (± aika)
//   setReverse(0..1): takaperin soivien grainien todennäköisyys
//   setWidth(0..1): grainien satunnainen panorointi
//   setFreeze(bool): puskuri lakkaa tallentamasta, ja grainit jatkavat jäätyneestä materiaalista
// ===========================================================================
class Rakeviive
{
public:
    static constexpr int kMaxGrains = 48;
    void prepare (double sampleRate, double maxSeconds = 6.0, uint32_t seed = 1)
    {
        fs = sampleRate; rng.seedWith (seed);
        maxS = std::clamp (maxSeconds, 0.5, 30.0) * fs;
        for (auto& b : buf) b.allocate ((int) maxS + 64);
        for (auto& g : grains) g.on = false;
        guard.prepare (fs);
        reset();
    }
    void reset() { for (auto& b : buf) b.clear(); for (auto& g : grains) g.on = false; clock = 0; fbs[0] = fbs[1] = 0; }
    void set (double seconds, double grainSize, double density, double feedback, double mix_)
    {
        time = std::clamp (seconds, 0.005, maxS / fs * 0.95); size = std::clamp (grainSize, 0.01, 0.5);
        dens = std::clamp (density, 1.0, 100.0); fb = std::clamp (feedback, 0.0, 1.0); mix = std::clamp (mix_, 0.0, 1.0);
    }
    void setPitch (double semis, double spreadSemis = 0.0, bool quantize = false) { pitch = std::clamp (semis, -24.0, 24.0); spread = std::clamp (spreadSemis, 0.0, 24.0); quant = quantize; }
    void setSpray (double s) { spray = std::clamp (s, 0.0, 1.0); }
    void setReverse (double p) { revP = std::clamp (p, 0.0, 1.0); }
    void setWidth (double w) { width = std::clamp (w, 0.0, 1.0); }
    void setFreeze (bool f) { frozen = f; }
    int activeGrains() const { int n = 0; for (auto& g : grains) n += g.on; return n; }

    void process (float& l, float& r)
    {
        if (! frozen)
        {
            buf[0].push (dl::fbClip ((float) (l + fb * fbs[0])));
            buf[1].push (dl::fbClip ((float) (r + fb * fbs[1])));
        }
        if ((clock -= 1.0) <= 0.0) { clock += fs / dens * (0.7 + 0.6 * rng.uni()); spawn(); }
        double wl = 0, wr = 0;
        for (auto& g : grains)
        {
            if (! g.on) continue;
            const double u = g.t / g.len;
            const double w = std::sin (kPi * u); const double env = w * w;
            const double d = g.d0 + g.t * g.slope;
            const double a = buf[0].getf (d), b = buf[1].getf (d);
            wl += env * (g.gl * a + g.xl * b);
            wr += env * (g.gr * b + g.xr * a);
            if ((g.t += 1.0) >= g.len) g.on = false;
        }
        const double norm = 1.0 / std::sqrt (std::max (1.0, dens * size * 0.6));
        wl *= norm; wr *= norm;
        fbs[0] = std::tanh (wl); fbs[1] = std::tanh (wr);
        float ol = (float) wl, orr = (float) wr;
        guard.process (ol, orr);
        l = (float) ((1.0 - mix) * l + mix * ol);
        r = (float) ((1.0 - mix) * r + mix * orr);
    }

private:
    struct Grain { bool on = false; double d0 = 0, slope = 0, t = 0, len = 1, gl = 1, gr = 1, xl = 0, xr = 0; };
    double fs = 48000, maxS = 288000, time = 0.4, size = 0.12, dens = 12, fb = 0.3, mix = 0.4;
    double pitch = 0, spread = 0, spray = 0.2, revP = 0, width = 0.5, clock = 0, fbs[2] {};
    bool quant = false, frozen = false;
    rv::Delay buf[2];
    std::array<Grain, kMaxGrains> grains;
    rv::Rng rng;
    rv::WetGuard guard;

    void spawn()
    {
        Grain* g = nullptr;
        for (auto& c : grains) if (! c.on) { g = &c; break; }
        if (! g) return;
        double st = pitch;
        if (spread > 0)
        {
            if (quant)
            {
                static const double iv[6] = { -12, -5, 0, 7, 12, 19 };
                const double want = spread * rng.bi();
                // lähin sallittu väli, joka mahtuu hajontaan
                double best = 0, bd = 1e9;
                for (double v : iv) if (std::abs (v) <= spread + 0.01 && std::abs (v - want) < bd) { bd = std::abs (v - want); best = v; }
                st += best;
            }
            else st += spread * rng.bi();
        }
        const double rate = std::pow (2.0, st / 12.0) * (rng.uni() < revP ? -1.0 : 1.0);
        const double len = size * fs * (0.8 + 0.4 * rng.uni());
        const double slope = 1.0 - rate;   // viive muuttuu näin paljon näytettä kohti
        double d0 = time * fs * (1.0 + spray * rng.bi());
        const double lo = 4.0, hi = maxS - 8.0;
        if (slope < 0) d0 = std::max (d0, lo - slope * len); else d0 = std::max (d0, lo);
        if (slope > 0) d0 = std::min (d0, hi - slope * len); else d0 = std::min (d0, hi);
        if (d0 < lo) return;
        const double p = width * rng.bi();                      // −1..1
        const double pl = std::sqrt (0.5 * (1.0 - p)), pr = std::sqrt (0.5 * (1.0 + p));
        // leveys 0: stereo säilyy (L->L, R->R); leveys 1: mono-graini panoroituna
        const double ml = width * pl * 0.7071, mr = width * pr * 0.7071;
        *g = { true, d0, slope, 0.0, len, (1.0 - width) + ml, (1.0 - width) + mr, ml, mr };
    }
};

// ===========================================================================
// Kasetti: nauhakaiku
//   set(aika s, feedback 0..1.1, mix)
//   setTape(wow, flutter, kuluminen, kohina, saturaatio, katkot), kaikki 0..1
//       kuluminen: kaista kapenee (14 kHz -> ~2 kHz), basso ohenee, wow epäsäännöllistyy
//   setHeads(maski 1..7): lukupäät ajoissa aika · 1/3, 2/3, 1 (bitti 0, 1, 2), kuten nauhakaikulaitteissa
// ===========================================================================
class Kasetti
{
public:
    void prepare (double sampleRate, double maxSeconds = 4.0, uint32_t seed = 1)
    {
        fs = sampleRate; rng.seedWith (seed);
        maxT = std::clamp (maxSeconds, 0.1, 20.0);
        for (auto& b : buf) b.allocate ((int) ((maxT + 0.05) * fs) + 64);
        guard.prepare (fs);
        setTape (wow, flut, age, hiss, drive, drop);
        reset();
    }
    void reset()
    {
        for (auto& b : buf) b.clear();
        for (int c = 0; c < 2; ++c) { lp1[c].reset(); lp2[c].reset(); hp[c].lp.z = 0; bump[c].reset(); fbv[c] = 0; pink[c] = 0; }
        dropG = 1; dropT = 0;
    }
    void set (double seconds, double feedback, double mix_) { time = std::clamp (seconds, 0.01, maxT); fb = std::clamp (feedback, 0.0, 1.1); mix = std::clamp (mix_, 0.0, 1.0); }
    void setTape (double wow_, double flutter, double ageAmt, double hissAmt, double sat, double dropouts)
    {
        wow = std::clamp (wow_, 0.0, 1.0); flut = std::clamp (flutter, 0.0, 1.0); age = std::clamp (ageAmt, 0.0, 1.0);
        hiss = std::clamp (hissAmt, 0.0, 1.0); drive = std::clamp (sat, 0.0, 1.0); drop = std::clamp (dropouts, 0.0, 1.0);
        const double fc = 14000.0 * std::pow (0.15, age);
        for (int c = 0; c < 2; ++c)
        {
            lp1[c].set (fc, 0.6, fs); lp2[c].set (fc * 1.3, 0.55, fs);
            hp[c].set (40.0 + 120.0 * age, fs);
            bump[c].peak (85.0, 1.2, 2.5 + 2.0 * age, fs);
        }
    }
    void setHeads (int mask) { heads = std::clamp (mask, 1, 7); }

    void process (float& l, float& r)
    {
        // kuljetus: sama nauha molemmille kanaville
        wowPh += (0.45 + 0.25 * std::sin (2 * kPi * slowPh)) / fs; wowPh -= std::floor (wowPh);
        slowPh += 0.05 / fs; slowPh -= std::floor (slowPh);
        flPh += (7.5 + 2.0 * flJit) / fs; flPh -= std::floor (flPh);
        if (--ctl <= 0)
        {
            ctl = 64;
            flJit += 0.2 * rng.bi() - 0.05 * flJit;
            wowWalk += (0.08 + 0.4 * age) * rng.bi() * 0.05 - 0.002 * wowWalk;
            wowWalk = std::clamp (wowWalk, -1.0, 1.0);
            // katkot: satunnainen hetkellinen vaimeneminen (nauhan kuluma)
            if (dropT <= 0 && rng.uni() < drop * drop * 64.0 / fs * 2.5) { dropT = (0.03 + 0.15 * rng.uni()) * fs; dropDepth = 0.15 + 0.6 * rng.uni(); }
        }
        if (dropT > 0) dropT -= 1;
        dropG += ((dropT > 0 ? dropDepth : 1.0) - dropG) * 0.004;
        const double mod = (wow * (0.004 * std::sin (2 * kPi * wowPh) + 0.003 * wowWalk) + flut * 0.00035 * (std::sin (2 * kPi * flPh) + 0.4 * flJit)) * fs;
        const double baseD = time * fs;
        const float in[2] = { l, r };
        double wet[2];
        const int nh = ((heads & 1) ? 1 : 0) + ((heads & 2) ? 1 : 0) + ((heads & 4) ? 1 : 0);
        for (int c = 0; c < 2; ++c)
        {
            double p = 0;
            for (int h = 0; h < 3; ++h)
                if (heads & (1 << h)) p += buf[c].getf (baseD * (h + 1) / 3.0 + mod + 4.0);
            p /= std::sqrt ((double) nh);
            double bp, hpv;
            p = bump[c].tick (p);
            p = lp1[c].tick (p, bp, hpv);
            p = lp2[c].tick (p, bp, hpv);
            p = hp[c].tick (p);
            p *= dropG;
            wet[c] = p;
            // nauhakohina (vaaleanpunainen-ish)
            pink[c] += 0.07 * (rng.bi() - pink[c]);
            const double n = (0.6 * pink[c] + 0.15 * rng.bi()) * hiss * 0.02;
            const double g = 1.0 + 5.0 * drive;
            const double rec = in[c] + fb * p;
            const double sat = std::tanh (g * rec + 0.08 * drive * rec * rec) / g * (1.0 + 0.6 * drive);
            buf[c].push ((float) (sat + n));
            fbv[c] = p;
        }
        float ol = (float) wet[0], orr = (float) wet[1];
        guard.process (ol, orr);
        l = (float) ((1.0 - mix) * l + mix * ol);
        r = (float) ((1.0 - mix) * r + mix * orr);
    }

private:
    double fs = 48000, maxT = 4, time = 0.35, fb = 0.45, mix = 0.4;
    double wow = 0.3, flut = 0.3, age = 0.3, hiss = 0.2, drive = 0.3, drop = 0.1;
    double wowPh = 0, slowPh = 0, flPh = 0, flJit = 0, wowWalk = 0, dropG = 1, dropT = 0, dropDepth = 0.5, fbv[2] {}, pink[2] {};
    int heads = 4, ctl = 0;
    rv::Delay buf[2];
    Svf lp1[2], lp2[2];
    Hp1 hp[2];
    Biquad bump[2];
    rv::Rng rng;
    rv::WetGuard guard;
};

// ===========================================================================
// Bbd: kellotettu bucket brigade -viive
//   set(aika s, feedback 0..1.05, mix)
//   setStages(0..3): 512, 1024, 2048 tai 4096 astetta. Kello = asteet / (2 · aika), esim. 4096 astetta ja 500 ms
//       -> 4,1 kHz kello -> kaista ~2 kHz ja kaikki sen yli laskostuu
//   setAntiAlias(0..1): 1 = tulo- ja ulostulosuotimet kellon puolikkaassa (aito laite), 0 = ei suotimia (laskostuu)
//   setMod(syvyys 0..1, nopeus Hz): kellon modulaatio (vibrato/kuoro)
//   setColor(kohina 0..1, kompanderi 0..1): kohina ja NE570-tyylinen 2:1-kompanderi, joka "hengittää"
//   L ja R ovat omat linjansa, ja modulaatio on niissä vastakkaisessa vaiheessa.
//   Kalibrointi (docs/kaikujen-kalibrointi.md): TR-505 + analoginen Moog-delay -pari (SampleRadar) ~ set(0.104, 0.62,
//     mix 0.4), setStages(2) = 2048 astetta, setAntiAlias(1): toistot 105 ms:n välein, -4..-5 dB / toisto,
//     painopiste pysyy ~1,25 kHz:ssä (taputus) kuten alkuperäisessä.
// ===========================================================================
class Bbd
{
public:
    void prepare (double sampleRate, uint32_t seed = 1)
    {
        fs = sampleRate; rng.seedWith (seed);
        for (auto& c : ch) { c.bucket.assign (2048 + 4, 0.0f); c.w = 0; }
        guard.prepare (fs);
        setStages (st); set (time, fb, mix);
        reset();
    }
    void reset()
    {
        for (auto& c : ch)
        {
            std::fill (c.bucket.begin(), c.bucket.end(), 0.0f);
            c.w = 0; c.ph = 0; c.prevIn = 0; c.hold = 0; c.envC = 1e-3; c.envE = 1e-3; c.y = 0;
            for (auto& f : c.aa) { f.reset(); } for (auto& f : c.rc) { f.reset(); }
        }
    }
    void set (double seconds, double feedback, double mix_) { time = seconds; fb = std::clamp (feedback, 0.0, 1.05); mix = std::clamp (mix_, 0.0, 1.0); dirty = true; }
    void setStages (int idx) { st = std::clamp (idx, 0, 3); M = 256 << st; dirty = true; }
    void setAntiAlias (double a) { aa = std::clamp (a, 0.0, 1.0); dirty = true; }
    void setMod (double depth, double rateHz) { mDepth = std::clamp (depth, 0.0, 1.0); mRate = std::clamp (rateHz, 0.01, 15.0); }
    void setColor (double noise, double compander) { noiseAmt = std::clamp (noise, 0.0, 1.0); comp = std::clamp (compander, 0.0, 1.0); }
    double clockHz() const { return fclk; }
    double minTime() const { return M / (4.0 * fs); }
    double maxTime() const { return M / 1000.0; }

    void process (float& l, float& r)
    {
        if (dirty) { dirty = false; coeffs(); }
        mPh += mRate / fs; mPh -= std::floor (mPh);
        const float in[2] = { l, r };
        double out[2];
        const double kA = 1.0 - std::exp (-1.0 / (0.004 * fs)), kR = 1.0 - std::exp (-1.0 / (0.06 * fs));
        for (int c = 0; c < 2; ++c)
        {
            Ch& C = ch[c];
            // tulo + feedback, tulosuodin, kompressori (2:1)
            double x = in[c] + fb * C.y;
            double bp, hp;
            for (auto& f : C.aa) x = f.tick (x, bp, hp);
            const double ax = std::abs (x);
            C.envC += (ax > C.envC ? kA : kR) * (ax - C.envC);
            const double gc = comp > 0 ? std::pow (std::max (C.envC, 1e-4), -0.5 * comp) : 1.0;
            const double xc = std::min (8.0, gc) * x;
            // kello: tämän näytteen aikana tulevat tikit
            const double fc = fclk * (1.0 + mDepth * 0.25 * std::sin (2 * kPi * (mPh + 0.5 * c)));
            C.ph += fc / fs;
            while (C.ph >= 1.0)
            {
                C.ph -= 1.0;
                const double frac = 1.0 - C.ph * fs / fc;   // tikin paikka tämän näytteen sisällä
                const double s = C.prevIn + (xc - C.prevIn) * std::clamp (frac, 0.0, 1.0);
                // vanhin ämpäri ulos (pidetään), uusi sisään; aste leikkaa pehmeästi
                C.hold = C.bucket[(size_t) C.w] * leak;
                C.bucket[(size_t) C.w] = (float) (std::tanh (s * 0.7) / 0.7 + noiseAmt * 0.004 * rng.bi());
                if (++C.w >= M) C.w = 0;
            }
            C.prevIn = xc;
            // rekonstruktio: pidetty arvo -> suodin -> ekspanderi (1:2)
            double y = C.hold;
            for (auto& f : C.rc) y = f.tick (y, bp, hp);
            const double ay = std::abs (y);
            C.envE += (ay > C.envE ? kA : kR) * (ay - C.envE);
            const double ge = comp > 0 ? std::pow (std::max (C.envE, 1e-4), comp) : 1.0;
            y *= std::min (8.0, ge);
            C.y = dl::fbClip ((float) y);
            out[c] = y;
        }
        float ol = (float) out[0], orr = (float) out[1];
        guard.process (ol, orr);
        l = (float) ((1.0 - mix) * l + mix * ol);
        r = (float) ((1.0 - mix) * r + mix * orr);
    }

private:
    struct Ch { std::vector<float> bucket; int w = 0; double ph = 0, prevIn = 0, hold = 0, envC = 1e-3, envE = 1e-3, y = 0; Svf aa[2], rc[2]; };
    double fs = 48000, time = 0.3, fb = 0.4, mix = 0.4, aa = 1.0, mDepth = 0.0, mRate = 0.6, mPh = 0, noiseAmt = 0.3, comp = 0.7;
    double fclk = 10000, leak = 0.9999;
    int st = 1, M = 512;
    bool dirty = true;
    Ch ch[2];
    rv::Rng rng;
    rv::WetGuard guard;
    void coeffs()
    {
        time = std::clamp (time, minTime(), maxTime());
        fclk = M / time;
        const double full = std::min (18000.0, 0.45 * fs);
        const double cut = std::exp (std::log (full) * (1.0 - aa) + std::log (std::min (full, 0.42 * fclk)) * aa);
        for (auto& c : ch) { c.aa[0].set (cut, 0.541, fs); c.aa[1].set (cut, 1.307, fs); c.rc[0].set (cut, 0.541, fs); c.rc[1].set (cut, 1.307, fs); }
        leak = std::pow (0.8, 1.0 / M);            // varauksen vuoto: noin −2 dB koko ketjun läpi
    }
};

// ===========================================================================
// Digiviive: varhainen digitaalinen delay, jossa aliasointi on säädin
//   set(aika s, feedback 0..1.05, mix)
//   setRate(Hz 1000–48000), setBits(4–16), setMuLaw(bool)
//   setAlias(0..1): 0 = tulo ja lähtö suodatetaan sisäisen taajuuden puolikkaaseen (siisti mutta tumma),
//       1 = ei suodatusta: tulo laskostuu, ja porrasmainen lähtö tuottaa peilikuvat (metallinen, sirisevä)
//   setMemory(s): kiinteä muisti sekunteina täydellä taajuudella (0 = rajaton). Kun aika ylittää muistin,
//       sisäinen taajuus laskee (= aika / muisti) kuten vanhoissa laitteissa: pitkä viive = rouhea
//   setErrors(glitch 0..1, bittivirheet 0..1): glitch = lyhyitä toistoja ja hyppyjä lukukohdassa,
//       bittivirheet = satunnaisia käännettyjä bittejä tallennetuissa näytteissä
// ===========================================================================
class Digiviive
{
public:
    void prepare (double sampleRate, double maxSeconds = 4.0, uint32_t seed = 1)
    {
        fs = sampleRate; rng.seedWith (seed);
        maxT = std::clamp (maxSeconds, 0.1, 20.0);
        for (auto& b : buf) b.assign ((size_t) (maxT * 48000.0) + 64, 0.0f);
        guard.prepare (fs);
        dirty = true;
        reset();
    }
    void reset()
    {
        for (auto& b : buf) std::fill (b.begin(), b.end(), 0.0f);
        w = 0; ph = 0; for (auto& c : st) c = {};
        glitchLeft = 0;
    }
    void set (double seconds, double feedback, double mix_) { time = std::clamp (seconds, 0.001, maxT); fb = std::clamp (feedback, 0.0, 1.05); mix = std::clamp (mix_, 0.0, 1.0); dirty = true; }
    void setRate (double hz) { rate = std::clamp (hz, 1000.0, 48000.0); dirty = true; }
    void setBits (double b) { bits = std::clamp (b, 4.0, 16.0); }
    void setMuLaw (bool m) { mu = m; }
    void setAlias (double a) { alias = std::clamp (a, 0.0, 1.0); dirty = true; }
    void setMemory (double seconds) { memSec = std::max (0.0, seconds); dirty = true; }
    void setErrors (double glitch, double bitErrors) { gl = std::clamp (glitch, 0.0, 1.0); be = std::clamp (bitErrors, 0.0, 1.0); }
    double internalRate() const { return rint; }

    void process (float& l, float& r)
    {
        if (dirty) { dirty = false; coeffs(); }
        const float in[2] = { l, r };
        double x[2];
        for (int c = 0; c < 2; ++c)
        {
            double v = in[c] + fb * st[c].y;
            double bp, hp;
            double f = v;
            for (auto& q : st[c].aa) f = q.tick (f, bp, hp);
            x[c] = v + (f - v) * (1.0 - alias);    // alias 1 = suodin ohi
        }
        ph += rint / fs;
        while (ph >= 1.0)
        {
            ph -= 1.0;
            const double frac = 1.0 - ph * fs / rint;
            const int n = (int) buf[0].size();
            // glitch: lyhyt toisto tai hyppy
            if (glitchLeft <= 0 && rng.uni() < gl * gl * 6.0 / rint)
            {
                glitchLen = std::max (8, (int) ((0.02 + 0.1 * rng.uni()) * rint));
                glitchLeft = glitchLen * (1 + (int) (rng.uni() * 4.0));
                glitchJump = (int) (rng.uni() * 0.5 * D);
                glitchPos = 0;
            }
            int rd = w - D - (glitchLeft > 0 ? glitchJump : 0);
            if (glitchLeft > 0) { rd = w - D - glitchJump - glitchLen + (glitchPos % glitchLen); ++glitchPos; --glitchLeft; }
            while (rd < 0) rd += n;
            rd %= n;
            for (int c = 0; c < 2; ++c)
            {
                const double s = st[c].prev + (x[c] - st[c].prev) * std::clamp (frac, 0.0, 1.0);
                buf[c][(size_t) w] = (float) quant (dl::fbClip ((float) s));
                st[c].hold = buf[c][(size_t) rd];
            }
            if (++w >= n) w = 0;
        }
        double out[2];
        for (int c = 0; c < 2; ++c)
        {
            st[c].prev = x[c];
            double y = st[c].hold, bp, hp;
            double f = y;
            for (auto& q : st[c].rc) f = q.tick (f, bp, hp);
            y = y + (f - y) * (1.0 - alias);       // porrasmainen lähtö = peilikuvat
            st[c].y = y;
            out[c] = y;
        }
        float ol = (float) out[0], orr = (float) out[1];
        guard.process (ol, orr);
        l = (float) ((1.0 - mix) * l + mix * ol);
        r = (float) ((1.0 - mix) * r + mix * orr);
    }

private:
    struct St { double prev = 0, hold = 0, y = 0; Svf aa[4], rc[4]; };
    double fs = 48000, maxT = 4, time = 0.3, fb = 0.4, mix = 0.4, rate = 16000, bits = 12, alias = 0.5, memSec = 0, gl = 0, be = 0;
    double rint = 16000, ph = 0;
    bool mu = false, dirty = true;
    int w = 0, D = 4800, glitchLeft = 0, glitchLen = 0, glitchJump = 0, glitchPos = 0;
    std::vector<float> buf[2];
    St st[2];
    rv::Rng rng;
    rv::WetGuard guard;
    void coeffs()
    {
        rint = rate;
        if (memSec > 0) rint = std::min (rint, std::max (1000.0, memSec * 48000.0 / time));
        D = std::clamp ((int) std::lround (time * rint), 1, (int) buf[0].size() - 2);
        // 8-napainen Butterworth (neljä SVF-astetta) 0,42 · sisäinen taajuus
        const double cut = std::min (0.42 * rint, 0.45 * fs);
        static const double q8[4] = { 0.5098, 0.6013, 0.9000, 2.5629 };
        for (auto& c : st) for (int k = 0; k < 4; ++k) { c.aa[k].set (cut, q8[k], fs); c.rc[k].set (cut, q8[k], fs); }
    }
    double quant (double v)
    {
        if (mu) v = (v < 0 ? -1.0 : 1.0) * std::log1p (255.0 * std::min (1.0, std::abs (v))) / std::log1p (255.0);
        const double q = std::pow (2.0, bits - 1.0);
        // katkaisu kohti nollaa (ei pyöristystä): muuten feedback jäisi jumiin pienimpään askeleeseen (rajasykli)
        long iv = (long) std::trunc (std::clamp (v, -1.0, 1.0) * (q - 1));
        if (be > 0 && rng.uni() < be * be * 0.02 * 48000.0 / fs)   // virheitä sekunnissa sama kaikilla näytetaajuuksilla
        {
            const int bit = (int) (rng.uni() * std::max (1.0, bits - 1.0));
            iv ^= (1L << bit);
        }
        v = iv / (q - 1);
        if (mu) v = (v < 0 ? -1.0 : 1.0) * (std::pow (256.0, std::abs (v)) - 1.0) / 255.0;
        return v;
    }
};

// ===========================================================================
// Sointuviive: feedback kulkee sävelten moodien läpi -> toistot kiteytyvät sointua kohti
//   set(aika s, feedback 0..1, kide 0..1, mix)
//       kide = kuinka suuri osa feedbackista kulkee moodien läpi (0 = tavallinen delay)
//   setNotes(maski) ja noteOn/noteOff (MIDI), setWidth(senttiä 2–200), setDamp(0..1), setTuning(A4)
//   setFreeze(bool): tulo pois ja feedback 1: sointu jää soimaan
// ===========================================================================
class Sointuviive
{
public:
    void prepare (double sampleRate, double maxSeconds = 4.0)
    {
        fs = sampleRate;
        maxT = std::clamp (maxSeconds, 0.05, 20.0);
        for (auto& b : buf) b.allocate ((int) (maxT * fs) + 64);
        guard.prepare (fs);
        dirty = true;
        reset();
    }
    void reset() { for (auto& b : buf) b.clear(); for (auto& k : bank) k.clear(); for (auto& z : lp) z.z = 0; for (auto& h : dc) h.lp.z = 0; }
    void set (double seconds, double feedback, double crystal, double mix_)
    {
        time = std::clamp (seconds, 0.01, maxT); fb = std::clamp (feedback, 0.0, 1.0); kide = std::clamp (crystal, 0.0, 1.0); mix = std::clamp (mix_, 0.0, 1.0);
        dirty = true;
    }
    void setNotes (uint16_t mask) { manual = mask & 0x0FFF; dirty = true; }
    void noteOn (int midi) { if (midi >= 0) { ++held[midi % 12]; dirty = true; } }
    void noteOff (int midi) { if (midi >= 0 && held[midi % 12] > 0) { --held[midi % 12]; dirty = true; } }
    void setWidth (double cents) { width = std::clamp (cents, 2.0, 200.0); dirty = true; }
    void setDamp (double d) { damp = std::clamp (d, 0.0, 1.0); dirty = true; }
    void setTuning (double a4Hz) { a4 = std::clamp (a4Hz, 400.0, 480.0); dirty = true; }
    void setFreeze (bool f) { frozen = f; }
    uint16_t activeMask() const { uint16_t m = manual; for (int i = 0; i < 12; ++i) if (held[i] > 0) m |= (uint16_t) (1u << i); return m; }

    void process (float& l, float& r)
    {
        if (dirty) { dirty = false; coeffs(); }
        const float in[2] = { l, r };
        double out[2];
        const double g = frozen ? 1.0 : fb;
        for (int c = 0; c < 2; ++c)
        {
            const double y = buf[c].getf (time * fs);
            double s = lp[c].tick (y);
            if (kide > 0) s = (1.0 - kide) * s + kide * bank[c].tick (s);
            s = dc[c].tick (s);
            buf[c].push (dl::fbClip ((float) ((frozen ? 0.0 : in[c]) + g * s)));
            out[c] = y;
        }
        float ol = (float) out[0], orr = (float) out[1];
        guard.process (ol, orr);
        l = (float) ((1.0 - mix) * l + mix * ol);
        r = (float) ((1.0 - mix) * r + mix * orr);
    }

private:
    double fs = 48000, maxT = 4, time = 0.4, fb = 0.7, kide = 0.7, mix = 0.4, width = 25, damp = 0.2, a4 = 440;
    uint16_t manual = 0x091;
    int held[12] {};
    bool frozen = false, dirty = true;
    rv::Delay buf[2];
    dl::NoteBank bank[2];
    Lp1 lp[2];
    Hp1 dc[2];
    rv::WetGuard guard;
    void coeffs()
    {
        for (auto& b : bank) b.build (activeMask(), width, 0.3 * time, a4, fs);
        for (int c = 0; c < 2; ++c) { lp[c].set (18000.0 * std::pow (0.12, damp), fs); dc[c].set (25.0, fs); }
    }
};

// ===========================================================================
// Parviviive: tekstuurin muotoilema monihana-delay
//   set(aika s = koko kuvion pituus, iskuja 2–32, feedback 0..1, mix)
//   setTexture(0..6): Hajoava, Portti, Pulssi, Turpoaminen, Käänteinen, Sirpaleet, Aalto (iskujen voimakkuus)
//   setCurve(−1..1): iskujen ajoitus. 0 = tasaväli, + = kiihtyy (pomppiva pallo), − = hidastuu
//   setScatter(0..1): satunnainen ajoitus, setWidth(0..1): satunnainen panorointi
//   setSwarm(syvyys 0..1, nopeus 0..1): jokainen isku ajelehtii omaa satunnaista polkuaan (surina, kuoro)
//   setTone(0..1): alipäästö toistoille ja feedbackille
//   Feedback otetaan pisimmästä iskusta: koko kuvio toistuu aika-sekunnin välein, ja silmukkavahvistus on fb.
// ===========================================================================
class Parviviive
{
public:
    static constexpr int kMaxTaps = 32;
    void prepare (double sampleRate, double maxSeconds = 4.0, uint32_t seed = 1)
    {
        fs = sampleRate; sd = seed; rng.seedWith (seed);
        maxT = std::clamp (maxSeconds, 0.1, 20.0);
        for (auto& b : buf) b.allocate ((int) ((maxT + 0.05) * fs) + 64);
        guard.prepare (fs);
        dirty = true;
        reset();
    }
    void reset() { for (auto& b : buf) b.clear(); for (auto& t : taps) { t.walk = 0; t.target = 0; } fbs[0] = fbs[1] = 0; for (auto& z : lp) z.z = 0; for (auto& z : lpF) z.z = 0; }
    void set (double seconds, int tapCount, double feedback, double mix_)
    {
        time = std::clamp (seconds, 0.01, maxT); K = std::clamp (tapCount, 2, kMaxTaps);
        fb = std::clamp (feedback, 0.0, 1.0); mix = std::clamp (mix_, 0.0, 1.0); dirty = true;
    }
    void setTexture (int t) { tex = std::clamp (t, 0, 6); dirty = true; }
    void setCurve (double c) { curve = std::clamp (c, -1.0, 1.0); dirty = true; }
    void setScatter (double s) { scatter = std::clamp (s, 0.0, 1.0); dirty = true; }
    void setWidth (double w) { width = std::clamp (w, 0.0, 1.0); dirty = true; }
    void setSwarm (double depth, double speed) { swDepth = std::clamp (depth, 0.0, 1.0); swSpeed = std::clamp (speed, 0.0, 1.0); }
    void setTone (double t) { tone = std::clamp (t, 0.0, 1.0); dirty = true; }

    void process (float& l, float& r)
    {
        if (dirty) { dirty = false; build(); }
        if (--ctl <= 0)
        {
            ctl = 32;
            const double hz = 0.3 + 12.0 * swSpeed * swSpeed;
            const double k = std::min (1.0, 32.0 * hz * 2.0 / fs);
            for (int j = 0; j < K; ++j)
            {
                if (rng.uni() < 32.0 * hz / fs) taps[(size_t) j].target = rng.bi();
                taps[(size_t) j].walk += k * (taps[(size_t) j].target - taps[(size_t) j].walk);
            }
        }
        const double depthS = swDepth * 0.012 * fs;
        double wl = 0, wr = 0, lastL = 0, lastR = 0;
        for (int j = 0; j < K; ++j)
        {
            const Tap& t = taps[(size_t) j];
            if (j == K - 1) { lastL = buf[0].getf (t.d + depthS * (1.0 + t.walk) + 2.0); lastR = buf[1].getf (t.d + depthS * (1.0 + t.walk) + 2.0); }
            const double d = t.d + depthS * (1.0 + t.walk) + 2.0;
            const double a = buf[0].getf (d), b = buf[1].getf (d);
            wl += t.g * (t.ll * a + t.lr * b);
            wr += t.g * (t.rr * b + t.rl * a);
        }
        double out[2] = { lp[0].tick (wl), lp[1].tick (wr) };
        // feedback pisimmästä iskusta (ilman tekstuurin painoa): koko kuvio toistuu, silmukkavahvistus = fb
        const double last[2] = { lpF[0].tick (lastL), lpF[1].tick (lastR) };
        const float in[2] = { l, r };
        for (int c = 0; c < 2; ++c)
        {
            buf[c].push (dl::fbClip ((float) (in[c] + fb * fbs[c])));
            fbs[c] = std::tanh (last[c]);
        }
        float ol = (float) out[0], orr = (float) out[1];
        guard.process (ol, orr);
        l = (float) ((1.0 - mix) * l + mix * ol);
        r = (float) ((1.0 - mix) * r + mix * orr);
    }

private:
    struct Tap { double d = 0, g = 0, ll = 1, lr = 0, rr = 1, rl = 0, walk = 0, target = 0; };
    double fs = 48000, maxT = 4, time = 0.8, fb = 0.3, mix = 0.4, curve = 0, scatter = 0, width = 0.5, swDepth = 0, swSpeed = 0.3, tone = 0.7, fbs[2] {};
    int K = 8, tex = 0, ctl = 0;
    uint32_t sd = 1;
    bool dirty = true;
    std::array<Tap, kMaxTaps> taps {};
    rv::Delay buf[2];
    Lp1 lp[2], lpF[2];
    rv::Rng rng;
    rv::WetGuard guard;
    void build()
    {
        rv::Rng r (sd * 7919u + 13u);
        const double expo = std::pow (2.0, -1.6 * curve);   // + = alku harva, loppu tiheä (kiihtyy)
        double e = 0;
        for (int j = 0; j < K; ++j)
        {
            const double u = (j + 1.0) / K;
            const double jit = scatter * 0.5 / K * r.bi();
            const double pos = std::clamp (std::pow (std::clamp (u + jit, 0.01, 1.0), expo), 0.005, 1.0);
            Tap& t = taps[(size_t) j];
            t.d = std::max (4.0, pos * time * fs - (swDepth * 0.012 * fs));
            t.g = dl::texture (tex, (double) j / std::max (1, K - 1), sd);
            const double p = width * r.bi();
            const double pl = std::sqrt (0.5 * (1.0 - p)), pr = std::sqrt (0.5 * (1.0 + p));
            t.ll = (1.0 - width) + width * pl * 0.7071; t.lr = width * pl * 0.7071;
            t.rr = (1.0 - width) + width * pr * 0.7071; t.rl = width * pr * 0.7071;
            e += t.g * t.g;
        }
        const double s = e > 1e-9 ? 1.0 / std::sqrt (e) : 0.0;
        for (int j = 0; j < K; ++j) taps[(size_t) j].g *= s;
        for (auto& z : lp) z.set (1500.0 * std::pow (12.0, tone), fs);
        for (auto& z : lpF) z.set (1500.0 * std::pow (12.0, tone), fs);
    }
};

// ===========================================================================
// Lisäykset 1.12.2026:
//   Perusviive      siisti stereo-/ping-pong-delay: suotimet ja lämpö feedbackissa, modulaatio, aikaliuku
//   Diffuusioviive  toistot kulkevat allpass-ketjun läpi ja sumenevat joka kierroksella kaiuksi
//   Aikakone        OAM Time Machine / Tap-O-Matic -henkinen 8 hanan delay: hanakohtainen taso ja balanssi,
//                   Spread, feedback kaikista hanoista tai vain 8:sta, HP/LP feedbackissa tai tulossa, blur
//   Ilmakehä        Noise Engineering Electus Versio -henkinen "ei aivan kaiku, ei aivan delay": 16 linjaa,
//                   Dense (kaiut -> kaiku), Regen (yli 3:n duckaus), sävy (DJ-suodin silmukassa), LFO
//                   (satunnainen / sini), tila LIM / DST / SHM ja rakenne L / C / R
// ===========================================================================

// ===========================================================================
// Perusviive
//   set(aika s, R-suhde 0,25–2, feedback 0..1,1, mix)
//   setMode(0 Stereo, 1 Ping-pong, 2 Ristiin)  Ping-pong: tulo mono, toistot vuorotellen L/R
//   setFilters(HP Hz, LP Hz)   feedbackissa (12 dB/okt), kertautuvat joka kierroksella
//   setMod(syvyys 0..1, nopeus Hz)  lukukohdan modulaatio (enintään ~4 ms), kanavat 90° eri vaiheessa
//   setWarmth(0..1)   pehmeä saturaatio feedbackissa
//   setGlide(s)       ajan muutoksen liuku (0 = hyppää ristiinhäivytyksellä, > 0 = sävel taipuu kuin nauhalla)
//   setFreeze(bool)   tulo pois, feedback 1, suotimet ohi
// ===========================================================================
class Perusviive
{
public:
    void prepare (double sampleRate, double maxSeconds = 4.0)
    {
        fs = sampleRate;
        maxT = std::clamp (maxSeconds, 0.1, 20.0);
        for (auto& b : buf) b.allocate ((int) ((maxT * 2.0 + 0.05) * fs) + 64);
        guard.prepare (fs);
        dirty = true;
        reset();
    }
    void reset()
    {
        for (auto& b : buf) b.clear();
        for (int c = 0; c < 2; ++c) { hp[c].reset(); lp[c].reset(); y[c] = 0; cur[c] = tgt[c]; }
        xf = 1.0;
    }
    void set (double seconds, double ratioR, double feedback, double mix_)
    {
        time = std::clamp (seconds, 0.001, maxT); ratio = std::clamp (ratioR, 0.25, 2.0);
        fb = std::clamp (feedback, 0.0, 1.1); mix = std::clamp (mix_, 0.0, 1.0); dirty = true;
    }
    void setMode (int m) { mode = std::clamp (m, 0, 2); }
    void setFilters (double hpHz, double lpHz) { hpF = std::clamp (hpHz, 10.0, 5000.0); lpF = std::clamp (lpHz, 200.0, 22000.0); dirty = true; }
    void setMod (double depth, double rateHz) { mDepth = std::clamp (depth, 0.0, 1.0); mRate = std::clamp (rateHz, 0.01, 12.0); }
    void setWarmth (double w) { warm = std::clamp (w, 0.0, 1.0); }
    void setGlide (double seconds) { glideS = std::max (0.0, seconds); dirty = true; }
    void setFreeze (bool f) { frozen = f; }

    void process (float& l, float& r)
    {
        if (dirty) coeffs();
        ph += mRate / fs; if (ph >= 1.0) ph -= 1.0;
        const double md = mDepth * 0.004 * fs;
        double out[2];
        for (int c = 0; c < 2; ++c)
        {
            const double m = md * (1.0 + std::sin (2.0 * kPi * (ph + 0.25 * c)));
            if (glideS > 0) cur[c] += glideA * (tgt[c] - cur[c]);
            if (glideS > 0 || xf >= 1.0) out[c] = buf[c].getf (cur[c] + m);
            else out[c] = (1.0 - xf) * buf[c].getf (old[c] + m) + xf * buf[c].getf (cur[c] + m);
        }
        if (glideS <= 0)
        {
            if (xf < 1.0) xf = std::min (1.0, xf + xfStep);
            else if (std::abs (tgt[0] - cur[0]) > 0.5 || std::abs (tgt[1] - cur[1]) > 0.5)
            { old[0] = cur[0]; old[1] = cur[1]; cur[0] = tgt[0]; cur[1] = tgt[1]; xf = 0.0; }
        }
        const double g = frozen ? 1.0 : fb;
        double f[2];
        for (int c = 0; c < 2; ++c)
        {
            double s = out[c];
            if (! frozen)
            {
                double bp, h;
                hp[c].tick (s, bp, h); s = h;
                s = lp[c].tick (s, bp, h);
                if (warm > 0) { const double k = 1.0 + 2.5 * warm; s = std::tanh (k * s) / k; } // piensignaalivahvistus 1
            }
            f[c] = g * s;
        }
        const float il = frozen ? 0.0f : l, ir = frozen ? 0.0f : r;
        float wl, wr;
        switch (mode)
        {
            case 1:  wl = (float) (0.5f * (il + ir) + f[1]); wr = (float) f[0]; break;             // ping-pong
            case 2:  wl = (float) (il + 0.35 * f[0] + 0.65 * f[1]); wr = (float) (ir + 0.35 * f[1] + 0.65 * f[0]); break;
            default: wl = (float) (il + f[0]); wr = (float) (ir + f[1]); break;
        }
        buf[0].push (dl::fbClip (wl)); buf[1].push (dl::fbClip (wr));
        float ol = (float) out[0], orr = (float) out[1];
        guard.process (ol, orr);
        l = (float) ((1.0 - mix) * l + mix * ol);
        r = (float) ((1.0 - mix) * r + mix * orr);
    }

private:
    void coeffs()
    {
        dirty = false;
        tgt[0] = std::max (2.0, time * fs);
        tgt[1] = std::max (2.0, std::min (time * ratio, maxT * 2.0) * fs);
        for (int c = 0; c < 2; ++c) { hp[c].set (hpF, 0.707, fs); lp[c].set (lpF, 0.707, fs); }
        glideA = glideS > 0 ? 1.0 - std::exp (-1.0 / (glideS * fs)) : 1.0;
        xfStep = 1.0 / (0.03 * fs);
    }

    double fs = 48000, maxT = 4, time = 0.375, ratio = 1, fb = 0.4, mix = 0.35;
    double hpF = 80, lpF = 9000, mDepth = 0, mRate = 0.5, warm = 0, glideS = 0.15, glideA = 0.001, xfStep = 0.001;
    double cur[2] { 18000, 18000 }, tgt[2] { 18000, 18000 }, old[2] {}, y[2] {}, ph = 0, xf = 1;
    int mode = 0;
    bool frozen = false, dirty = true;
    rv::Delay buf[2];
    Svf hp[2], lp[2];
    rv::WetGuard guard;
};

// ===========================================================================
// Diffuusioviive
//   set(aika s, feedback 0..1,05, diffuusio 0..1, mix)
//   setDiffuser(koko 0..1, modulaatio 0..1)  allpassien pituus 3–60 ms ja niiden huojunta
//   setTone(0..1)       feedbackin alipäästö 1–18 kHz
//   setPingPong(bool)
//   setFreeze(bool)
//   Ensimmäinen toisto on (diffuusio < 0,5) puhdas, ja jokainen kierros sumentaa lisää. Diffuusion
//   yläpäässä myös tulo sumennetaan, jolloin jo ensimmäinen toisto on pehmeä pilvi.
// ===========================================================================
class Diffuusioviive
{
public:
    void prepare (double sampleRate, double maxSeconds = 4.0, uint32_t seed = 1)
    {
        fs = sampleRate;
        maxT = std::clamp (maxSeconds, 0.1, 20.0);
        rv::Rng rg (seed + 41);
        for (int c = 0; c < 2; ++c)
        {
            buf[c].allocate ((int) ((maxT + 0.05) * fs) + 64);
            for (int j = 0; j < 4; ++j) { ap[c][j].allocate ((int) (0.08 * fs)); ph[c][j] = rg.uni(); }
            for (auto& a : inAp[c]) a.allocate ((int) (0.04 * fs));
            dc[c].set (30.0, fs);
        }
        guard.prepare (fs);
        dirty = true;
        reset();
    }
    void reset()
    {
        for (int c = 0; c < 2; ++c) { buf[c].clear(); for (auto& a : ap[c]) a.clear(); for (auto& a : inAp[c]) a.clear(); lp[c].z = 0; dc[c].lp.z = 0; }
        cur = std::max (2.0, time * fs);
    }
    void set (double seconds, double feedback, double diffusion, double mix_)
    {
        time = std::clamp (seconds, 0.005, maxT); fb = std::clamp (feedback, 0.0, 1.05);
        dif = std::clamp (diffusion, 0.0, 1.0); mix = std::clamp (mix_, 0.0, 1.0); dirty = true;
    }
    void setDiffuser (double size, double mod) { dSize = std::clamp (size, 0.0, 1.0); dMod = std::clamp (mod, 0.0, 1.0); dirty = true; }
    void setTone (double t) { tone = std::clamp (t, 0.0, 1.0); dirty = true; }
    void setPingPong (bool p) { pp = p; }
    void setFreeze (bool f) { frozen = f; }

    void process (float& l, float& r)
    {
        if (dirty) coeffs();
        cur += 0.0004 * (tgt - cur);
        const float in[2] = { frozen ? 0.0f : l, frozen ? 0.0f : r };
        double y[2], f[2];
        for (int c = 0; c < 2; ++c)
        {
            y[c] = buf[c].getf (cur * (c ? 1.0 + 0.013 * dif : 1.0));
            double s = y[c];
            for (int j = 0; j < 4; ++j)
            {
                ph[c][j] += (0.11 + 0.07 * j) / fs; if (ph[c][j] >= 1.0) ph[c][j] -= 1.0;
                s = ap[c][j].tickf ((float) s, apLen[c][j] * (1.0 + 0.04 * dMod * std::sin (2.0 * kPi * ph[c][j])));
            }
            if (! frozen) s = dc[c].tick (lp[c].tick (s));
            f[c] = (frozen ? 1.0 : fb) * s;
        }
        float x[2] = { in[0], in[1] };
        if (preG > 0) for (int c = 0; c < 2; ++c) for (auto& a : inAp[c]) x[c] = a.tick (x[c]);
        for (int c = 0; c < 2; ++c)
        {
            const double back = pp ? f[1 - c] : f[c];
            const float inj = pp ? (c == 0 ? 0.5f * (x[0] + x[1]) : 0.0f) : x[c];
            buf[c].push (dl::fbClip (inj + (float) back));
        }
        float ol = (float) y[0], orr = (float) y[1];
        guard.process (ol, orr);
        l = (float) ((1.0 - mix) * l + mix * ol);
        r = (float) ((1.0 - mix) * r + mix * orr);
    }

private:
    void coeffs()
    {
        dirty = false;
        tgt = std::max (2.0, time * fs);
        static const double rel[2][4] = { { 1.0, 0.77, 0.59, 0.43 }, { 0.93, 0.71, 0.53, 0.47 } };
        const double baseMs = 3.0 + 57.0 * dSize * dSize;
        for (int c = 0; c < 2; ++c)
            for (int j = 0; j < 4; ++j) { apLen[c][j] = std::max (4.0, baseMs * rel[c][j] * 0.001 * fs); ap[c][j].g = (float) (0.72 * dif); }
        preG = std::max (0.0, dif - 0.5) * 1.3;
        static const double ims[2][3] = { { 3.1, 7.3, 13.9 }, { 3.7, 6.1, 15.1 } };
        for (int c = 0; c < 2; ++c)
            for (int j = 0; j < 3; ++j) { inAp[c][j].setLen ((int) (ims[c][j] * 0.001 * fs * (0.5 + dSize))); inAp[c][j].g = (float) preG; }
        for (auto& z : lp) z.set (1000.0 * std::pow (18.0, tone), fs);
    }

    double fs = 48000, maxT = 4, time = 0.4, fb = 0.55, dif = 0.5, mix = 0.35, dSize = 0.4, dMod = 0.3, tone = 0.7;
    double cur = 19200, tgt = 19200, preG = 0, apLen[2][4] {}, ph[2][4] {};
    bool pp = false, frozen = false, dirty = true;
    rv::Delay buf[2];
    rv::Allpass ap[2][4], inAp[2][3];
    Lp1 lp[2];
    Hp1 dc[2];
    rv::WetGuard guard;
};

// ===========================================================================
// Aikakone: 8 hanan delay (OAM Time Machine / Tap-O-Matic -henkinen, oma toteutus)
//   setTime(s)            pisimmän hanan (8) aika, 1 ms – maxSeconds
//   setSpread(−1..1)      hanojen paikat: 0 = tasavälein (i/8 · aika), − = kasautuvat "nykyhetkeen",
//                         + = kasautuvat pisimmän ajan päähän
//   setTap(i 0..7, taso 0..1, balanssi −1..1)   balanssi vaimentaa vastakkaista kanavaa (mono-tulolla = panorointi)
//   setDry(taso, balanssi)  kuiva "hana 0"
//   setFeedback(0..1,25)  ~0,9–1,0 = sound on sound (ei häviä eikä kasva), yli 1 = kaoottinen, särövahvistin-
//                         mainen. Yli 1 myös blur: hanojen siirtymät satunnaistuvat (jitter)
//   setFeedbackSource(0 kaikki hanat, 1 vain hana 8)
//   setFilters(HP Hz, LP Hz, reso 0..1, paikka 0 = feedback, 1 = tulo)
//     feedbackissa ensimmäinen kierros soi suodattamattomana, tulossa kaikki suodattuu
//   Ajan muutos ei taivuta säveltä: hana siirtyy uuteen kohtaan ristiinhäivyttäen (~200 ms), kuten esikuvassa.
// ===========================================================================
class Aikakone
{
public:
    static constexpr int kTaps = 8;
    void prepare (double sampleRate, double maxSeconds = 8.0, uint32_t seed = 1)
    {
        fs = sampleRate; rng.seedWith (seed);
        maxT = std::clamp (maxSeconds, 0.1, 30.0);
        for (auto& b : buf) b.allocate ((int) ((maxT + 0.05) * fs) + 64);
        guard.prepare (fs);
        dirty = true;
        reset();
    }
    void reset()
    {
        if (dirty) coeffs();
        for (auto& b : buf) b.clear();
        for (auto& t : tp) { t.a = t.b = t.target; t.x = 1.0; }
        for (int c = 0; c < 2; ++c) { hp[c].reset(); lp[c].reset(); fbS[c] = 0; }
    }
    void setTime (double seconds) { time = std::clamp (seconds, 0.001, maxT); dirty = true; }
    void setSpread (double s) { spread = std::clamp (s, -1.0, 1.0); dirty = true; }
    void setTap (int i, double level, double balance)
    {
        if (i < 0 || i >= kTaps) return;
        tp[i].lvl = std::clamp (level, 0.0, 1.0); tp[i].bal = std::clamp (balance, -1.0, 1.0);
    }
    void setDry (double level, double balance) { dryL = std::clamp (level, 0.0, 1.0); dryB = std::clamp (balance, -1.0, 1.0); }
    void setFeedback (double f) { fb = std::clamp (f, 0.0, 1.25); }
    void setFeedbackSource (int s) { fbSrc = s ? 1 : 0; }
    void setFilters (double hpHz, double lpHz, double reso, int position)
    {
        hpF = std::clamp (hpHz, 10.0, 5000.0); lpF = std::clamp (lpHz, 200.0, 22000.0);
        res = std::clamp (reso, 0.0, 1.0); fPos = position ? 1 : 0; dirty = true;
    }
    void setFreeze (bool f) { frozen = f; }
    // hanan i (0..7) suhteellinen paikka 0..1 annetulla spreadilla
    static double tapPosition (int i, double s)
    {
        const double x = (i + 1) / (double) kTaps;
        const double e = std::pow (2.0, -2.2 * std::clamp (s, -1.0, 1.0));
        return std::pow (x, e);
    }
    double tapSeconds (int i) const { return tp[std::clamp (i, 0, kTaps - 1)].target / fs; }

    void process (float& l, float& r)
    {
        if (dirty) coeffs();
        const float inRaw[2] = { frozen ? 0.0f : l, frozen ? 0.0f : r };
        // hanojen ristiinhäivytys uuteen paikkaan
        const double blur = std::max (0.0, fb - 1.0) * 4.0;
        double tapL[kTaps], tapR[kTaps];
        for (int i = 0; i < kTaps; ++i)
        {
            auto& t = tp[i];
            if (t.x >= 1.0)
            {
                double want = t.target;
                if (blur > 0 && rng.uni() < blur * 0.0005 * 48000.0 / fs) want *= 1.0 + 0.05 * blur * rng.bi();
                if (std::abs (want - t.b) > 1.0) { t.a = t.b; t.b = std::clamp (want, 2.0, maxT * fs); t.x = 0.0; t.rate = std::max (0.2, 1.0 + blur * rng.bi() * 0.8); }
            }
            double L, R;
            if (t.x < 1.0)
            {
                const double w = 0.5 - 0.5 * std::cos (kPi * t.x);
                L = (1.0 - w) * buf[0].getf (t.a) + w * buf[0].getf (t.b);
                R = (1.0 - w) * buf[1].getf (t.a) + w * buf[1].getf (t.b);
                t.x = std::min (1.0, t.x + t.rate * xfStep);
            }
            else { L = buf[0].getf (t.b); R = buf[1].getf (t.b); }
            tapL[i] = L; tapR[i] = R;
        }
        // lähtö: hanat tasoineen ja balansseineen
        double oL = 0, oR = 0, sumLvl = 0, fL = 0, fR = 0;
        for (int i = 0; i < kTaps; ++i)
        {
            const double gl = tp[i].lvl * std::min (1.0, 1.0 - tp[i].bal), gr = tp[i].lvl * std::min (1.0, 1.0 + tp[i].bal);
            oL += gl * tapL[i]; oR += gr * tapR[i];
            fL += tp[i].lvl * tapL[i]; fR += tp[i].lvl * tapR[i];
            sumLvl += tp[i].lvl;
        }
        // feedback-lähde: kaikkien hanojen summa (normitettu tasoilla) tai pelkkä hana 8
        double sL, sR;
        if (fbSrc == 1) { sL = tapL[kTaps - 1]; sR = tapR[kTaps - 1]; }
        else { const double n = 1.0 / std::max (1.0, sumLvl); sL = fL * n; sR = fR * n; }
        const double g = frozen ? 1.0 : fb;
        float w[2];
        for (int c = 0; c < 2; ++c)
        {
            double s = c ? sR : sL;
            double x = inRaw[c];
            if (fPos == 0 && ! frozen) s = filt (c, s);
            // ~1: sound on sound (piensignaalivahvistus = g, kovat kohdat puristuvat). Yli ykkösen hiljaiset
            // kohdat kasvavat, kunnes vahvistinmainen saturaatio pysäyttää ne: kaaos pysyy rajoissa
            if (g > 0.95) { const double k = 1.0 + 3.0 * (g - 0.95); s = g * std::tanh (k * s) / k; }
            else s *= g;
            if (fPos == 1 && ! frozen) { x = filt (c, x + s); s = 0; }
            w[c] = dl::fbClip ((float) (x + s));
        }
        buf[0].push (w[0]); buf[1].push (w[1]);
        float ol = (float) oL, orr = (float) oR;
        guard.process (ol, orr);
        const double dl_ = dryL * std::min (1.0, 1.0 - dryB), dr_ = dryL * std::min (1.0, 1.0 + dryB);
        l = (float) (dl_ * l + ol);
        r = (float) (dr_ * r + orr);
    }

private:
    struct Tap { double lvl = 0, bal = 0, target = 4800, a = 4800, b = 4800, x = 1, rate = 1; };
    double filt (int c, double x)
    {
        double bp, h;
        if (hpOn) { hp[c].tick (x, bp, h); x = h; }
        if (lpOn) x = lp[c].tick (x, bp, h);
        return x;
    }
    void coeffs()
    {
        dirty = false;
        for (int i = 0; i < kTaps; ++i) tp[i].target = std::clamp (tapPosition (i, spread) * time * fs, 2.0, maxT * fs);
        const double q = 0.707 + 6.0 * res * res;
        for (int c = 0; c < 2; ++c) { hp[c].set (hpF, q, fs); lp[c].set (lpF, q, fs); }
        // ääriasennoissa suodin on kokonaan ohi (sound on sound ei tummu)
        hpOn = hpF > 21.0; lpOn = lpF < 19500.0;
        xfStep = 1.0 / (0.2 * fs);
    }

    double fs = 48000, maxT = 8, time = 1.0, spread = 0, fb = 0.3, dryL = 0, dryB = 0;
    double hpF = 20, lpF = 20000, res = 0, xfStep = 1e-4, fbS[2] {};
    int fbSrc = 0, fPos = 0;
    bool frozen = false, dirty = true, hpOn = false, lpOn = false;
    Tap tp[kTaps];
    rv::Delay buf[2];
    Svf hp[2], lp[2];
    rv::Rng rng;
    rv::WetGuard guard;
};

// ===========================================================================
// Ilmakehä: kellotettu ilmakehägeneraattori (NE Electus Versio -henkinen, oma toteutus)
//   setSize(s)       perusaika (vapaa: 4 ms kampamaisista purskeista 2 s:n kaikuihin). Tahdistettuna
//                    aika = isku / suhde, suhteet sizeRatio(0..8): 2/1, 7/4, 3/2, 5/4, 1, 7/8, 3/4, 5/8, 1/2
//   setDense(0..1)   0 = selkeät kaiut perusajassa, 1 = linjat hajaantuvat ja diffusoituvat kaiuksi
//   setRegen(0..1)   0 = vähän, ~0,5 = lyhyet kesyt hännät, yli 0,5 = 100 % (ikuinen, kehittyvä),
//                    yli 0,75 = uusi tulo duckaa hännän (sidechain)
//   setTone(−1..1)   DJ-suodin silmukassa: − = alipäästö, + = ylipäästö, 0 = ohi
//   setLfo(nopeus Hz 0,02–12, index −1..1)  index − = satunnainen, + = sini, 0 = ei modulaatiota
//   setMode(0 LIM, 1 DST, 2 SHM)  LIM = rajoitin pitää hännän puhtaana, DST = leikkuri säröttää ja
//                    kasvattaa, SHM = oktaavi ylös takaisin silmukkaan
//   setStructure(0 L, 1 C, 2 R)   L = rinnakkaiset kammat (kaiut), C = kaikki linjat sekoittuvat
//                    (Householder, kaikumainen), R = ketju: linja syöttää seuraavaa vuorotellen kanavalta toiselle
//   setFreeze(bool), mix
// ===========================================================================
class Ilmakeha
{
public:
    static constexpr int N = 16;
    static double sizeRatio (int i) { static const double r[9] = { 2.0, 1.75, 1.5, 1.25, 1.0, 0.875, 0.75, 0.625, 0.5 }; return r[std::clamp (i, 0, 8)]; }
    static const char* sizeRatioName (int i) { static const char* n[9] = { "2/1", "7/4", "3/2", "5/4", "1/1", "7/8", "3/4", "5/8", "1/2" }; return n[std::clamp (i, 0, 8)]; }
    // vapaan tilan aika Size-nupista 0..1
    static double freeSeconds (double size01) { return 0.004 * std::pow (500.0, std::clamp (size01, 0.0, 1.0)); }

    void prepare (double sampleRate, double maxSeconds = 4.0, uint32_t seed = 1)
    {
        fs = sampleRate; rng.seedWith (seed);
        maxT = std::clamp (maxSeconds, 0.1, 12.0);
        for (int i = 0; i < N; ++i) { line[i].allocate ((int) ((maxT + 0.06) * fs) + 64); ph[i] = rng.uni(); }
        for (int c = 0; c < 2; ++c) { for (auto& a : diff[c]) a.allocate ((int) (0.06 * fs)); shim[c].prepare (fs, 0.08); }
        guard.prepare (fs);
        dirty = true;
        coeffs();
        for (int i = 0; i < N; ++i) cur[i] = tgt[i];
        reset();
    }
    void reset()
    {
        for (int i = 0; i < N; ++i) { line[i].clear(); svf[i].reset(); y[i] = 0; rnd[i] = rndT[i] = 0; }
        for (int c = 0; c < 2; ++c) { for (auto& a : diff[c]) a.clear(); shim[c].clear(); }
        env = 0; lim = 1;
    }
    void setSize (double seconds) { size = std::clamp (seconds, 0.002, maxT); dirty = true; }
    void setDense (double d) { dense = std::clamp (d, 0.0, 1.0); dirty = true; }
    void setRegen (double r) { regen = std::clamp (r, 0.0, 1.0); dirty = true; }
    void setTone (double t) { tone = std::clamp (t, -1.0, 1.0); dirty = true; }
    void setLfo (double rateHz, double index) { lfoHz = std::clamp (rateHz, 0.01, 20.0); idx = std::clamp (index, -1.0, 1.0); }
    void setMode (int m) { mode = std::clamp (m, 0, 2); dirty = true; }
    void setStructure (int s) { structure = std::clamp (s, 0, 2); }
    void setFreeze (bool f) { if (f != frozen) { frozen = f; dirty = true; } }
    void setMix (double m) { mix = std::clamp (m, 0.0, 1.0); }

    void process (float& l, float& r)
    {
        if (dirty || --ctl <= 0) { coeffs(); ctl = 64; dirty = false; }
        const double inG = frozen ? 0.0 : 1.0;
        float in[2] = { (float) (l * inG), (float) (r * inG) };
        // sidechain-duckaus: tulon verho
        const double pk = std::max (std::abs ((double) l), std::abs ((double) r));
        env = pk > env ? env + 0.3 * (pk - env) : env * envRel;
        // diffuusio tulossa (Dense)
        for (int c = 0; c < 2; ++c) { float x = in[c]; for (auto& a : diff[c]) x = a.tick (x); in[c] = (float) ((1.0 - 0.5 * dense) * in[c] + dense * x); }
        // linjojen luku ja LFO
        ph0 += lfoHz / fs; const bool tick = ph0 >= 1.0; if (tick) ph0 -= 1.0;
        double v[N];
        double sumC[2] = { 0, 0 };
        for (int i = 0; i < N; ++i)
        {
            cur[i] += glide * (tgt[i] - cur[i]);
            double m = 0;
            if (idx > 0.0)
            {
                ph[i] += lfoHz * (0.9 + 0.013 * i) / fs; if (ph[i] >= 1.0) ph[i] -= 1.0;
                m = std::sin (2.0 * kPi * ph[i]);
            }
            else if (idx < 0.0)
            {
                if (tick) rndT[i] = rng.bi();
                rnd[i] += rndA * (rndT[i] - rnd[i]);
                m = rnd[i];
            }
            const double depth = idx * idx * std::min (0.25 * cur[i], 0.012 * fs);
            v[i] = line[i].getf (cur[i] + depth * (1.0 + m));
            sumC[i & 1] += v[i];
        }
        // silmukka: sävy, vahvistus, tila
        double fbv[N];
        for (int i = 0; i < N; ++i)
        {
            double s = v[i];
            if (! frozen && tone != 0.0) { double bp, h; const double lo = svf[i].tick (s, bp, h); s = tone < 0 ? lo : h; }
            fbv[i] = s * gl[i];
        }
        // rakenne
        double w[N];
        if (structure == 1)
        {
            double sum = 0; for (int i = 0; i < N; ++i) sum += fbv[i];
            const double k = 2.0 / N * sum;
            for (int i = 0; i < N; ++i) w[i] = fbv[i] - k;              // Householder
        }
        else if (structure == 2)
        {
            for (int i = 0; i < N; ++i) w[i] = fbv[(i + N - 1) % N];   // ketju: i-1 -> i (kanava vaihtuu joka askel)
        }
        else for (int i = 0; i < N; ++i) w[i] = fbv[i];
        // shimmer: oktaavi ylös kanavasummasta takaisin silmukkaan
        double sh[2] = { 0, 0 };
        if (mode == 2) for (int c = 0; c < 2; ++c) sh[c] = 0.3 * shim[c].tick ((float) (sumC[c] * (1.0 / 8.0)));
        // tila: LIM = verhoon perustuva rajoitin, DST = leikkuri
        double peak = 0;
        for (int i = 0; i < N; ++i) peak = std::max (peak, std::abs (w[i]));
        if (mode != 1)
        {
            const double want = peak > 0.5 ? 0.5 / peak : 1.0;
            lim = want < lim ? want : lim + 0.0005 * (want - lim);
        }
        for (int i = 0; i < N; ++i)
        {
            double s = w[i] + sh[i & 1] * gl[i];
            if (mode == 1)
            {
                // epäsymmetrinen leikkuri, piensignaalivahvistus 1: hiljaiset hännät eivät kasva, kovat säröytyvät
                const double d = 1.6 + 2.0 * std::max (0.0, regen - 0.5), b = 0.12, tb = std::tanh (b);
                s = (std::tanh (d * s + b) - tb) / (d * (1.0 - tb * tb));
            }
            else s *= lim;
            const double inj = in[i & 1] * inW[i];
            line[i].push (dl::fbClip ((float) (inj + s)));
        }
        // lähtö ja duckaus
        double oL = sumC[0] * outK, oR = sumC[1] * outK;
        const double duck = duckAmt > 0 ? 1.0 / (1.0 + duckAmt * 15.0 * env) : 1.0;
        float ol = (float) (oL * duck), orr = (float) (oR * duck);
        guard.process (ol, orr);
        l = (float) ((1.0 - mix) * l + mix * ol);
        r = (float) ((1.0 - mix) * r + mix * orr);
    }

private:
    void coeffs()
    {
        // linjojen pituudet: Dense 0 -> kaikki perusajassa (selkeä kaiku), 1 -> hajallaan 0,3..1 × aika
        static const double spreadL[N / 2] = { 0.0, 0.137, 0.271, 0.359, 0.449, 0.523, 0.613, 0.701 };
        static const double spreadR[N / 2] = { 0.031, 0.163, 0.241, 0.383, 0.467, 0.557, 0.587, 0.683 };
        const double T = size * fs;
        for (int i = 0; i < N; ++i)
        {
            const double sp = (i & 1) ? spreadR[i >> 1] : spreadL[i >> 1];
            // pienellä Densellä linjat ovat aika · 1 tai 2 (kaksi kaikutasoa), isolla hajallaan
            const double echoMul = ((i >> 1) & 1) ? 2.0 : 1.0;
            const double dm = std::pow (dense, 0.8);
            double len = T * ((1.0 - dm) * echoMul + dm * (1.0 - sp));
            if (len > maxT * fs) len = T * (1.0 - dm * sp);
            tgt[i] = std::clamp (len, 4.0, maxT * fs);
        }
        // regen -> silmukkavahvistus ajalle T (pidemmät linjat vaimenevat samassa ajassa)
        double g;
        if (regen < 0.5) g = 0.92 * std::pow (regen / 0.5, 0.7);
        else g = 0.92 + 0.08 * std::min (1.0, (regen - 0.5) / 0.08);
        if (mode == 1 && regen > 0.5) g *= 1.0 + 0.04 * (regen - 0.5);
        if (frozen) g = 1.0;
        for (int i = 0; i < N; ++i)
        {
            const double rel = cur[i] > 1.0 ? cur[i] / std::max (4.0, T) : 1.0;
            gl[i] = g >= 1.0 ? g : std::pow (g, std::clamp (rel, 0.25, 2.5));
        }
        duckAmt = frozen ? 0.0 : std::clamp ((regen - 0.75) / 0.25, 0.0, 1.0);
        // sävy: DJ-suodin
        const double a = std::abs (tone);
        const double fc = tone < 0 ? 20000.0 * std::pow (300.0 / 20000.0, a) : 20.0 * std::pow (150.0, a);
        for (auto& s : svf) s.set (fc, 0.75, fs);
        // tulon jako linjoille: pienellä Densellä vain "perus"linjat
        for (int i = 0; i < N; ++i) inW[i] = 0.35;
        outK = 0.9 / std::sqrt (N / 2.0) * (1.0 + 0.6 * (1.0 - dense));
        glide = 1.0 - std::exp (-1.0 / (0.06 * fs));
        rndA = 1.0 - std::exp (-2.0 * kPi * std::max (0.5, lfoHz * 2.0) / fs);
        envRel = std::exp (-1.0 / (0.12 * fs));
        static const double dms[2][3] = { { 5.3, 9.7, 17.1 }, { 6.1, 8.9, 19.3 } };
        for (int c = 0; c < 2; ++c)
            for (int j = 0; j < 3; ++j)
            {
                diff[c][j].setLen ((int) (std::min (dms[c][j] * 0.001 * fs * (0.5 + 2.0 * std::min (1.0, size)), 0.055 * fs)));
                diff[c][j].g = (float) (0.7 * dense);
            }
        for (int c = 0; c < 2; ++c) shim[c].setRatio (2.0);
    }

    double fs = 48000, maxT = 4, size = 0.4, dense = 0.5, regen = 0.4, tone = 0, lfoHz = 0.3, idx = 0, mix = 0.4;
    double gl[N] {}, cur[N] {}, tgt[N] {}, ph[N] {}, rnd[N] {}, rndT[N] {}, y[N] {}, inW[N] {};
    double ph0 = 0, env = 0, envRel = 0.999, lim = 1, duckAmt = 0, outK = 0.25, glide = 0.001, rndA = 0.001;
    int mode = 0, structure = 1, ctl = 0;
    bool frozen = false, dirty = true;
    rv::Delay line[N];
    Svf svf[N];
    rv::Allpass diff[2][3];
    rv::PitchShift shim[2];
    rv::Rng rng;
    rv::WetGuard guard;
};

// ===========================================================================
// Monikampa: kampa-resonaattori, jonka silmukasta luetaan 1–16 hanaa (Rainmakerin kampaosan idea).
//   setPitch(Hz) silmukan pituus (liukuu ~30 ms), setFeedback(0..0,999), setDamp(0..1) tummuu joka kierroksella,
//   setTaps(1..16, kuvio 0 Tasainen / 1 Fibonacci / 2 Karplus = vain pisin hana eli puhdas kieli).
//   Tulo pienenee feedbackin kasvaessa, joten taso pysyy suunnilleen samana. tick(x) yksi kanava.
// ===========================================================================
class Monikampa
{
public:
    static constexpr int kMax = 16;
    void prepare (double sampleRate, double lowestHz = 15.0)
    {
        fs = sampleRate; d.allocate ((int) (fs / std::max (5.0, lowestHz)) + 64);
        smoothK = 1.0 - std::exp (-1.0 / (0.03 * fs));
        dirty = true; clear();
    }
    void clear() { d.clear(); z = 0; len = lenT; }
    void setPitch (double hz) { const double l = std::clamp (fs / std::max (1.0, hz), 4.0, (double) d.size() - 8); if (l != lenT) lenT = l; }
    void setFeedback (double f) { const double v = std::clamp (f, 0.0, 0.999); if (v != fb) { fb = v; dirty = true; } }
    void setDamp (double dm) { dampA = 1.0 - 0.92 * std::clamp (dm, 0.0, 1.0); }
    void setTaps (int n, int pattern)
    {
        n = std::clamp (n, 1, kMax); pattern = std::clamp (pattern, 0, 2);
        if (n != taps || pattern != pat) { taps = n; pat = pattern; dirty = true; }
    }
    double frequency() const { return fs / lenT; }
    double tick (double x)
    {
        if (dirty) build();
        len += smoothK * (lenT - len);
        const double y = d.getf (len);
        z += dampA * (y - z);
        const double fbS = std::tanh (1.2 * z) / 1.2;   // pehmeä epälineaarisuus pitää resonanssin rajoissa
        d.push ((float) (x * inG + fb * fbS));
        double o = 0;
        for (int k = 0; k < count; ++k) o += tg[k] * d.getf (std::max (2.0, tpos[k] * len));
        return o * outG;
    }

private:
    static double fib (int k) { double a = 1, b = 2; for (int j = 0; j < k; ++j) { const double c = a + b; a = b; b = c; } return a; }
    void build()
    {
        dirty = false;
        count = pat == 2 ? 1 : taps;
        double gs = 0;
        for (int k = 0; k < count; ++k)
        {
            const double p = pat == 2 ? 1.0 : pat == 1 ? fib (k) / fib (count - 1) : (k + 1.0) / count;
            tpos[k] = std::clamp (p, 0.0, 1.0);
            tg[k] = 1.0 - 0.5 * k / std::max (1, count);
            gs += tg[k];
        }
        inG = std::sqrt (1.0 - fb * fb * 0.98);
        outG = 1.0 / std::max (1.0, gs);
    }
    rv::Delay d;
    double fs = 48000, len = 100, lenT = 100, z = 0, fb = 0.9, dampA = 0.7, smoothK = 0.001, inG = 0.4, outG = 1;
    double tpos[kMax] {}, tg[kMax] {};
    int taps = 1, pat = 0, count = 1;
    bool dirty = true;
};

// ===========================================================================
// Rytmikuvio: n iskun paikat 0..1 (viimeinen = 1) monihanaiseen delayhin, sekvensseriin tai rumpuihin.
//   0 Tasainen, 1 Kiihtyvä, 2 Hidastuva, 3 Swing, 4 Fibonacci, 5 3-3-2, 6 Satunnainen, 7 Pisarat (ryppäitä)
//   Satunnaiset kuviot käyttävät annettua generaattoria (sama siemen = sama kuvio). n enintään 16.
// ===========================================================================
inline const char* rytmiKuvioNimi (int k)
{
    static const char* n[] = { "Tasainen", "Kiihtyvä", "Hidastuva", "Swing", "Fibonacci", "3-3-2", "Satunnainen", "Pisarat" };
    return n[std::clamp (k, 0, 7)];
}
inline void rytmiKuvio (int pattern, int n, rv::Rng& r, double* p)
{
    n = std::clamp (n, 1, 16);
    switch (std::clamp (pattern, 0, 7))
    {
        default:
        case 0: for (int k = 0; k < n; ++k) p[k] = (k + 1.0) / n; break;
        case 1: for (int k = 0; k < n; ++k) p[k] = std::pow ((k + 1.0) / n, 0.5); break;          // kiihtyvä
        case 2: for (int k = 0; k < n; ++k) p[k] = std::pow ((k + 1.0) / n, 1.9); break;          // hidastuva
        case 3:                                                                                     // swing
        {
            // joka toinen hana myöhästyy kolmanneksen askeleesta
            for (int k = 0; k < n; ++k) p[k] = std::min (1.0, (k + 1.0 + ((k % 2) == 0 ? 0.34 : 0.0)) / n);
            p[n - 1] = 1.0;
            break;
        }
        case 4:                                                                                     // Fibonacci
        {
            double a = 1, b = 2, f[16];
            for (int k = 0; k < n; ++k) { f[k] = a; const double c = a + b; a = b; b = c; }
            for (int k = 0; k < n; ++k) p[k] = f[k] / f[n - 1];
            break;
        }
        case 5:                                                                                     // 3-3-2
        {
            const int iv[3] = { 3, 3, 2 };
            double acc = 0;
            for (int k = 0; k < n; ++k) { acc += iv[k % 3]; p[k] = acc; }
            for (int k = 0; k < n; ++k) p[k] /= acc;
            break;
        }
        case 6:                                                                                     // satunnainen
        {
            for (int k = 0; k < n - 1; ++k) p[k] = 0.03 + 0.94 * r.uni();
            std::sort (p, p + n - 1);
            p[n - 1] = 1.0;
            break;
        }
        case 7:                                                                                     // pisarat: ryppäitä
        {
            int k = 0;
            while (k < n)
            {
                const double c = 0.05 + 0.9 * r.uni();
                const int m = 2 + (int) (r.uni() * 3.0);
                for (int j = 0; j < m && k < n; ++j, ++k) p[k] = std::min (1.0, c + j * (0.012 + 0.02 * r.uni()));
            }
            std::sort (p, p + n);
            p[n - 1] = 1.0;
            break;
        }
    }
}

// ===========================================================================
// Sadekone: 16 hanan rytmiviive ja kampa-resonaattori (Intellijel/Cylonix Rainmaker -henkinen, yksinkertaistettu,
// oma toteutus julkisen manuaalin kuvauksen pohjalta).
//   Esikuvassa jokaista 16 hanaa säädetään erikseen. Tässä hanat säädetään kerralla "kaarilla": hanan k paikka tulee
//   kuviosta ja sen taso, panorointi, suotimen taajuus ja sävel liukuvat ensimmäisestä viimeiseen hanaan.
//   Satunnaisuus heittää jokaista hanaa siemenen mukaan (sama siemen = sama sade).
//
//   setTime(s)              koko sateen pituus = viimeisen hanan viive (enintään maxSeconds)
//   setTaps(1..16)          hanojen määrä
//   setPattern(0..7)        Tasainen, Kiihtyvä, Hidastuva, Swing, Fibonacci, 3-3-2, Satunnainen, Pisarat
//   setLevels(kaari −1..1)  − = hanat hiljenevät loppua kohti, + = voimistuvat, 0 = tasan
//   setSpread(leveys 0..1)  hanat vuorotellen vasemmalle ja oikealle, leviävät loppua kohti
//   setFilter(tyyppi 0 ohi / 1 LP / 2 BP / 3 HP, Hz, reso 0..1, kaari −1..1)
//                           kaari: ensimmäinen hana kaari·3 oktaavia alempana ja viimeinen yhtä paljon ylempänä
//   setPitch(st −12..12, kaari st −12..12, rae s)  kaikkien hanojen sävel + kaari (viimeinen hana saa koko kaaren),
//                           rakeinen sävelsiirto suoraan viivelinjasta
//   setRandom(määrä 0..1, siemen)  heittää paikkaa, tasoa, panorointia, taajuutta ja säveltä
//   setFeedback(0..1.1, sävy −1..1, sävel st)  feedback viimeisestä hanasta (ennen suodinta). Sävy = DJ-suodin,
//                           sävel siirtää jokaista kierrosta (spiraali)
//   setComb(reitti 0 ohi / 1 rinnakkain / 2 sarjassa, Hz, feedback 0..1, sävy 0..1, hanoja 1..16, kuvio 0..2, taso)
//                           kuviot: Tasainen, Fibonacci, Karplus (vain pisin hana = puhdas kieli)
//   noteOn(n)               asettaa kamman sävelen (setCombFollow(true))
//   setFreeze(bool), setMix(0..1)
// ===========================================================================
class Sadekone
{
public:
    static constexpr int kTaps = 16;
    void prepare (double sampleRate, double maxSeconds = 10.0, uint32_t seed = 1)
    {
        fs = sampleRate; (void) seed;
        maxT = std::clamp (maxSeconds, 0.1, 20.0);
        for (auto& b : buf) b.allocate ((int) ((maxT + 0.5) * fs) + 64);
        for (auto& c : comb) c.prepare (fs, 15.0);
        for (auto& p : fbShift) p.prepare (fs, 0.06);
        guard.prepare (fs);
        smoothK = 1.0 - std::exp (-1.0 / (0.03 * fs));
        dirty = true;
        reset();
    }
    void reset()
    {
        if (dirty) build();
        for (auto& b : buf) b.clear();
        for (auto& p : fbShift) p.clear();
        for (auto& t : tp) { t.d = t.dT; t.ph = 0; for (auto& f : t.f) f.reset(); }
        for (auto& c : comb) c.clear();
        for (int c = 0; c < 2; ++c) { tone[c].reset(); fbs[c] = 0; }
    }
    void setTime (double s) { upd (time, std::clamp (s, 0.002, maxT)); }
    void setTaps (int n) { updI (N, std::clamp (n, 1, kTaps)); }
    void setPattern (int p) { updI (pattern, std::clamp (p, 0, 7)); }
    void setLevels (double curve) { upd (lvlCurve, std::clamp (curve, -1.0, 1.0)); }
    void setSpread (double w) { upd (spread, std::clamp (w, 0.0, 1.0)); }
    void setFilter (int type, double hz, double reso, double curve)
    {
        updI (fType, std::clamp (type, 0, 3)); upd (fHz, std::clamp (hz, 20.0, 18000.0));
        upd (fRes, std::clamp (reso, 0.0, 1.0)); upd (fCurve, std::clamp (curve, -1.0, 1.0));
    }
    void setPitch (double st, double curveSt, double grainSec = 0.07)
    {
        upd (pitch, std::clamp (st, -12.0, 12.0)); upd (pCurve, std::clamp (curveSt, -12.0, 12.0));
        upd (grain, std::clamp (grainSec, 0.01, 0.25));
    }
    void setRandom (double amount, int seed) { upd (rnd, std::clamp (amount, 0.0, 1.0)); updI (seedI, seed); }
    void setFeedback (double f, double toneAmt, double st)
    {
        fb = std::clamp (f, 0.0, 1.1);
        upd (fbTone, std::clamp (toneAmt, -1.0, 1.0));
        upd (fbPitch, std::clamp (st, -12.0, 12.0));
    }
    void setComb (int route, double hz, double feedback, double damp, int taps, int pat, double level)
    {
        combRoute = std::clamp (route, 0, 2);
        upd (combHz, std::clamp (hz, 20.0, 4000.0)); upd (combFb, std::clamp (feedback, 0.0, 0.999));
        upd (combDamp, std::clamp (damp, 0.0, 1.0)); updI (combN, std::clamp (taps, 1, 16));
        updI (combPat, std::clamp (pat, 0, 2)); combLvl = std::clamp (level, 0.0, 1.5);
    }
    void setCombFollow (bool on) { if (follow != on) { follow = on; dirty = true; } }
    void noteOn (int n) { note = n; if (follow) dirty = true; }
    void noteOff (int) {}
    void setFreeze (bool f) { frozen = f; }
    void setMix (double m) { mix = std::clamp (m, 0.0, 1.0); }

    // hanan i (0..N-1) suhteellinen paikka 0..1 (ilman satunnaisuutta); testejä ja käyttöliittymää varten
    double tapSeconds (int i) const { return tp[(size_t) std::clamp (i, 0, kTaps - 1)].dT / fs; }
    double tapPitch (int i) const { return tp[(size_t) std::clamp (i, 0, kTaps - 1)].st; }
    double combFrequency() const { return comb[0].frequency(); }

    void process (float& l, float& r)
    {
        if (dirty) build();
        const float in[2] = { l, r };
        double x[2] = { frozen ? 0.0 : (double) l, frozen ? 0.0 : (double) r };

        // --- kampa sarjassa: tulo kamman läpi ennen rytmiviivettä
        if (combRoute == 2)
            for (int c = 0; c < 2; ++c) x[c] = combLvl * comb[c].tick (x[c]) + (1.0 - std::min (1.0, combLvl)) * x[c];

        // --- rytmiviive: hanat
        double oL = 0, oR = 0, lastL = 0, lastR = 0;
        for (int k = 0; k < N; ++k)
        {
            auto& t = tp[(size_t) k];
            t.d += smoothK * (t.dT - t.d);
            double a, b;
            if (t.ratio == 1.0) { a = buf[0].getf (t.d); b = buf[1].getf (t.d); }
            else
            {
                // rakeinen sävelsiirto suoraan viivelinjasta: neljä raetta neljänneksen välein (sin²-ikkunat, summa 2).
                // Neljä raetta kahden sijaan vähentää ikkunoinnin aiheuttamaa huojuntaa ja sivukaistoja
                t.ph += (1.0 - t.ratio) / win; t.ph -= std::floor (t.ph);
                a = b = 0;
                for (int q = 0; q < 4; ++q)
                {
                    double ph = t.ph + 0.25 * q; ph -= std::floor (ph);
                    const double sw = std::sin (rv::kPi * ph), wq = 0.5 * sw * sw, dq = t.d + ph * win;
                    a += buf[0].getf (dq) * wq; b += buf[1].getf (dq) * wq;
                }
            }
            if (k == N - 1) { lastL = a; lastR = b; }
            if (fType != 0)
            {
                double bp, hp;
                double lo = t.f[0].tick (a, bp, hp); a = fType == 1 ? lo : fType == 2 ? bp * bpGain : hp;
                lo = t.f[1].tick (b, bp, hp);        b = fType == 1 ? lo : fType == 2 ? bp * bpGain : hp;
            }
            oL += t.gl * a; oR += t.gr * b;
        }
        oL *= outNorm; oR *= outNorm;

        // --- feedback viimeisestä hanasta: sävy, sävel, vahvistus
        const double g = frozen ? 1.0 : fb;
        float w[2];
        for (int c = 0; c < 2; ++c)
        {
            double s = c ? lastR : lastL;
            if (! frozen)
            {
                if (toneOn) { double bp, hp; const double lo = tone[c].tick (s, bp, hp); s = fbTone < 0 ? lo : hp; }
                if (fbRatio != 1.0) s = fbShift[c].tick ((float) s);
            }
            s = g > 0.95 ? g * std::tanh (s) : g * s;
            w[c] = dl::fbClip ((float) (x[c] + s));
        }
        buf[0].push (w[0]); buf[1].push (w[1]);

        // --- kampa rinnakkain: kuiva tulo kamman läpi, summataan märkään
        if (combRoute == 1)
        {
            oL += combLvl * comb[0].tick ( frozen ? 0.0 : in[0]);
            oR += combLvl * comb[1].tick ( frozen ? 0.0 : in[1]);
        }
        float ol = (float) oL, orr = (float) oR;
        guard.process (ol, orr);
        l = (float) ((1.0 - mix) * in[0] + mix * ol);
        r = (float) ((1.0 - mix) * in[1] + mix * orr);
    }

private:
    struct Tap { double dT = 4800, d = 4800, gl = 0, gr = 0, ratio = 1, st = 0, ph = 0; Svf f[2]; };

    void upd (double& v, double n) { if (v != n) { v = n; dirty = true; } }
    void updI (int& v, int n) { if (v != n) { v = n; dirty = true; } }

    void build()
    {
        dirty = false;
        rv::Rng r ((uint32_t) seedI * 7919u + 17u);
        double pos[kTaps];
        rytmiKuvio (pattern, N, r, pos);
        win = grain * fs;
        double sumG = 0;
        for (int k = 0; k < kTaps; ++k)
        {
            auto& t = tp[(size_t) k];
            // satunnaisluvut arvotaan aina samassa järjestyksessä: siemen pitää sateen samana
            const double r1 = r.bi(), r2 = r.bi(), r3 = r.bi(), r4 = r.bi(), r5 = r.bi(), r6 = r.uni();
            if (k >= N) { t.gl = t.gr = 0; continue; }
            const double x = N > 1 ? k / (double) (N - 1) : 1.0;
            double ps = pos[k];
            if (pattern < 6 && k < N - 1) ps = std::clamp (ps + rnd * 0.5 / N * r1, 0.002, 1.0);
            t.dT = std::clamp (ps * time * fs, 2.0, maxT * fs);
            // taso
            double lv = lvlCurve < 0 ? 1.0 + lvlCurve * 0.93 * x : 1.0 - lvlCurve * 0.93 * (1.0 - x);
            lv *= 1.0 - 0.85 * rnd * r6;
            // panorointi
            double pan = spread * ((k % 2) ? 1.0 : -1.0) * (0.35 + 0.65 * x) + rnd * 0.6 * r2;
            pan = std::clamp (pan, -1.0, 1.0);
            t.gl = lv * std::sqrt (0.5 * (1.0 - pan)); t.gr = lv * std::sqrt (0.5 * (1.0 + pan));
            sumG += lv;
            // suodin
            const double oct = fCurve * 3.0 * (2.0 * x - 1.0) + rnd * 1.5 * r3;
            const double fc = std::clamp (fHz * std::pow (2.0, oct), 25.0, 0.45 * fs);
            const double q = 0.6 + 14.0 * fRes * fRes;
            for (auto& f : t.f) f.set (fc, q, fs);
            // sävel
            t.st = std::clamp (pitch + pCurve * x + rnd * 2.0 * r4 * (std::abs (pitch) + std::abs (pCurve) > 0 ? 1.0 : 0.0), -24.0, 24.0);
            t.ratio = std::abs (t.st) < 1e-4 ? 1.0 : std::pow (2.0, t.st / 12.0);
            (void) r5;
        }
        bpGain = 1.0 + 1.5 * (1.0 - fRes);   // kaistanpäästö on hiljaisempi: tasataan
        outNorm = 1.0 / std::sqrt (std::max (1.0, sumG));
        // feedbackin sävy ja sävel
        toneOn = std::abs (fbTone) > 0.02;
        for (auto& t : tone)
            t.set (fbTone < 0 ? 18000.0 * std::pow (2.0, fbTone * 8.0) : 20.0 * std::pow (2.0, fbTone * 8.5), 0.8, fs);
        fbRatio = std::abs (fbPitch) < 1e-4 ? 1.0 : std::pow (2.0, fbPitch / 12.0);
        for (auto& p : fbShift) p.setRatio (fbRatio);
        // kampa: oikea kanava 5 senttiä alempana (leveys)
        const double hz = (follow && note >= 0) ? 440.0 * std::pow (2.0, (note - 69) / 12.0) : combHz;
        comb[0].setPitch (hz); comb[1].setPitch (hz * std::pow (2.0, -5.0 / 1200.0));
        for (auto& c : comb) { c.setFeedback (combFb); c.setDamp (combDamp); c.setTaps (combN, combPat); }
    }

    double fs = 48000, maxT = 10, time = 1.0, lvlCurve = -0.4, spread = 0.6, fHz = 2000, fRes = 0.3, fCurve = 0;
    double pitch = 0, pCurve = 0, grain = 0.07, win = 3360, rnd = 0, fb = 0.3, fbTone = 0, fbPitch = 0, mix = 0.5;
    double combHz = 110, combFb = 0.9, combDamp = 0.3, combLvl = 1.0;
    double bpGain = 2, outNorm = 0.3, fbRatio = 1, smoothK = 0.001, fbs[2] {};
    int N = 8, pattern = 0, fType = 1, seedI = 1, combRoute = 0, combN = 1, combPat = 0, note = -1;
    bool frozen = false, dirty = true, toneOn = false, follow = false;
    std::array<Tap, kTaps> tp {};
    Monikampa comb[2];
    rv::Delay buf[2];
    Svf tone[2];
    rv::PitchShift fbShift[2];
    rv::WetGuard guard;
};

} // namespace kfx
