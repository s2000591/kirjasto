#pragma once
// Saturaatio (ei JUCEa), nimiavaruus kfx: neljä "studion" saturaatiomallia samoilla nupeilla (kuten KompMalli).
//
//   NAUHA     esikorostus (diskantti saturoituu ensin) -> magneettinen hystereesi (Jiles–Atherton, RK2, 2x ylinäyte;
//             J. Chowdhury, "Real-time physical modelling for analog tape machines", DAFx 2019) -> jälkikorostus ->
//             bassokumpu ja diskantin vaimeneminen nauhan nopeuden mukaan (SPEED 7,5 / 15 / 30 ips).
//             CHARACTER = alibias: 0 = hyvin biasoitu, lähes puhdas puristus; 1 = palautumaton magnetointi hallitsee
//             (rakeisempi, enemmän säröä). Huom: AC-biasia ei simuloida signaalina, vaan sen vaikutus palautuvan
//             osuuden (c) ja koersiivisuuden (k) kautta.
//   PUTKI     triodi: epäsymmetrinen käyrä (tanh ja neliötermi: toinen puoli litistyy aiemmin) -> parilliset harmoniset.
//             Biasin siirtymä tason mukana (verhonseuraaja siirtää toimintapistettä) ja syöttöjännitteen notkahdus
//             (sag: kova kohta puristuu). CHARACTER = siirtymän ja notkahduksen määrä.
//   MUUNTAJA  rauta kyllästyy matalilla taajuuksilla: vain jakotaajuuden alapuoli säröytyy, diskantti pysyy puhtaana.
//             CHARACTER = jakotaajuus 60..300 Hz.
//   KONSOLI   hyvin lievä sinikäyrä (Airwindows Console -henkinen): kumuloituva väri summaukseen, ei kuultavaa säröä.
//
// Nupit: DRIVE 0..1 (0..+24 dB, konsoli 0..+12 dB), TONE -1..1 (kallistus ±6 dB 1 kHz:n ympäri), MIX 0..1,
// OUTPUT dB, CHARACTER 0..1, SPEED 0..2 (vain nauha). Pienen signaalin vahvistus pidetään noin 0 dB:ssä (DRIVE ei
// nosta tasoa, vain säröä). Neutraali (DRIVE 0, TONE 0, OUTPUT 0 tai MIX 0) ohitetaan kokonaan.
// Viive aktiivisena: latency() näytettä (2x ylinäytteistys); kuiva signaali viivästetään samalla, joten MIX ei kampaa.
#include <algorithm>
#include <array>
#include <cmath>
#include "Fx.h"

namespace kfx
{
enum SatModel { smNauha = 0, smPutki, smMuuntaja, smKonsoli, smCount };
inline const char* satModelName (int m)
{
    static const char* n[] = { "NAUHA", "PUTKI", "MUUNTAJA", "KONSOLI" };
    return (m >= 0 && m < smCount) ? n[m] : "?";
}

// Jiles–Atherton-hystereesi (magnetointi M kentästä H), Chowdhuryn parametrit. step() integroi RK2:lla.
struct JilesAtherton
{
    double Ms = 3.5e5, a = 2.2e4, alpha = 1.6e-3, k = 27.0e3, c = 1.7e-1;
    double M = 0.0, Hp = 0.0;
    void reset() { M = 0.0; Hp = 0.0; }
    static double L (double x) { return std::abs (x) < 1e-4 ? x / 3.0 : 1.0 / std::tanh (x) - 1.0 / x; }
    static double Lp (double x)
    {
        if (std::abs (x) < 1e-4) return 1.0 / 3.0;
        const double s = std::sinh (x);
        return std::abs (x) > 300.0 ? 1.0 / (x * x) : 1.0 / (x * x) - 1.0 / (s * s);
    }
    double dMdH (double H, double dH, double m) const
    {
        const double Q = (H + alpha * m) / a;
        const double man = Ms * L (Q), dl = Lp (Q);
        const double delta = dH >= 0.0 ? 1.0 : -1.0, dm = man - m;
        const double deltaM = delta * dm > 0.0 ? 1.0 : 0.0;
        double den = (1.0 - c) * delta * k - alpha * dm;
        if (std::abs (den) < 1e-9) den = den < 0 ? -1e-9 : 1e-9;
        const double t2 = c * Ms / a * dl;
        return ((1.0 - c) * deltaM * dm / den + t2) / (1.0 - alpha * t2);
    }
    // Hystereesi riippuu vain H:n kulkemasta polusta, ei ajasta. Jos H hyppää yhdellä näytteellä paljon (sahan reuna,
    // isku), yksi RK2-askel on epätarkka, ja virhe riippuu reunan kohdasta näytteiden välissä: kuului aliharmonisena
    // rahinana (-29 dB 277 Hz:n sahalla). Iso muutos jaetaan siksi osa-askeliin (enintään a / 4 kerrallaan).
    double step (double H)
    {
        const double total = H - Hp;
        const int n = std::clamp ((int) std::ceil (std::abs (total) / (0.25 * a)), 1, kMaxSub);
        const double dH = total / n;
        for (int i = 0; i < n; ++i)
        {
            const double k1 = dMdH (Hp, dH, M) * dH;
            const double k2 = dMdH (Hp + 0.5 * dH, dH, M + 0.5 * k1) * dH;
            M = std::clamp (M + k2, -1.2 * Ms, 1.2 * Ms);
            Hp += dH;
        }
        if (! std::isfinite (M)) M = 0.0;
        Hp = H;
        return M / Ms;
    }
    static constexpr int kMaxSub = 16;
};

class Saturaatio
{
public:
    struct Params { int model = smNauha; double drive = 0.0, tone = 0.0, mix = 1.0, outDb = 0.0, character = 0.5; int speed = 1; };

    static constexpr int latency() { return kh::Oversampler2x::latency(); }

    void prepare (double sampleRate) { fs = sampleRate; calKey = -1.0; reset(); set (p); }
    void reset()
    {
        for (auto& c : ch)
        {
            c.os.reset(); c.osHi.reset(); c.pre.reset(); c.de.reset(); c.bump.reset(); c.hf.reset();
            c.ja.reset(); c.env = 0; c.lo = 0; c.tl = 0; c.dcX = c.dcY = 0;
            c.dry.fill (0.0); c.hiD.fill (0.0); c.dp = 0;
        }
    }
    void set (const Params& np)
    {
        p = np;
        p.model = std::clamp (p.model, 0, smCount - 1);
        p.drive = std::clamp (p.drive, 0.0, 1.0); p.tone = std::clamp (p.tone, -1.0, 1.0);
        p.mix = std::clamp (p.mix, 0.0, 1.0); p.character = std::clamp (p.character, 0.0, 1.0);
        p.speed = std::clamp (p.speed, 0, 2);
        on = p.mix > 0.001 && (p.drive > 0.001 || std::abs (p.tone) > 0.001 || std::abs (p.outDb) > 0.01);
        g = std::pow (10.0, p.drive * (p.model == smKonsoli ? 12.0 : 24.0) / 20.0);
        outG = std::pow (10.0, p.outDb / 20.0);
        tLo = std::pow (10.0, -6.0 * p.tone / 20.0); tHi = std::pow (10.0, 6.0 * p.tone / 20.0);
        aTilt = 1.0 - std::exp (-2.0 * kPiFx * 1000.0 / fs);
        aDc = std::exp (-2.0 * kPiFx * 10.0 / fs);
        const double fs2 = 2.0 * fs;
        aEnvUp = 1.0 - std::exp (-1.0 / (0.005 * fs2)); aEnvDn = 1.0 - std::exp (-1.0 / (0.06 * fs2));
        const double xo = 60.0 * std::pow (5.0, p.character);                         // muuntaja 60..300 Hz
        aLo = 1.0 - std::exp (-2.0 * kPiFx * xo / fs);
        // nauha: esi- ja jälkikorostus, bassokumpu ja diskantin vaimeneminen nopeuden mukaan
        static const double bumpHz[3] = { 40.0, 60.0, 90.0 }, hfHz[3] = { 11000.0, 17000.0, 22000.0 };
        for (auto& c : ch)
        {
            c.pre.shelf (true, 2500.0, 9.0, fs); c.de.shelf (true, 2500.0, -9.0, fs);
            c.bump.peak (bumpHz[p.speed], 1.1, 2.5, fs);
            lowpass (c.hf, std::min (hfHz[p.speed], 0.45 * fs), 0.6, fs);
            // CHARACTER = alibias: 0 = hyvin biasoitu (palautuva osuus suuri, lähes anhystereettinen), 1 = alibiasoitu
            // (palautumaton magnetointi ja kapea silmukka: rakeisempi, enemmän säröä ja "liimaa")
            c.ja.c = 0.85 - 0.4 * p.character; c.ja.k = 27.0e3 * (1.0 - 0.6 * p.character);
        }
        if (p.model == smNauha) calibrate();
    }
    bool active() const { return on; }
    // Vakioviive: myös ohitettuna signaali viivästetään latency() näytteellä, jolloin isännälle ilmoitettu viive pysyy
    // samana, kun saturaatio kytketään päälle tai pois (pluginit). Oletus pois: ohitus ilman viivettä.
    void setFixedLatency (bool b) { fixedLat = b; }

    void process (double& l, double& r)
    {
        if (! on)
        {
            if (! fixedLat) return;
            double* v[2] = { &l, &r };
            for (int i = 0; i < 2; ++i)
            {
                auto& c = ch[i];
                c.dry[(size_t) c.dp] = *v[i];
                c.dp = (c.dp + 1) % (kLat + 1);
                *v[i] = c.dry[(size_t) c.dp];
            }
            return;
        }
        double v[2] = { l, r };
        for (int i = 0; i < 2; ++i) v[i] = one (ch[i], v[i]);
        l = v[0]; r = v[1];
    }

private:
    static constexpr int kLat = kh::Oversampler2x::latency();
    struct Chan
    {
        kh::Oversampler2x os, osHi;
        Biquad pre, de, bump, hf;
        JilesAtherton ja;
        double env = 0, lo = 0, tl = 0, dcX = 0, dcY = 0;
        std::array<double, kLat + 1> dry {}, hiD {};
        int dp = 0;
    };
    static void lowpass (Biquad& b, double fc, double q, double fs)
    {
        const double w = 2 * kPiFx * fc / fs, c = std::cos (w), al = std::sin (w) / (2 * q), a0 = 1 + al;
        b.b0 = (1 - c) / 2 / a0; b.b1 = (1 - c) / a0; b.b2 = b.b0; b.a1 = -2 * c / a0; b.a2 = (1 - al) / a0;
    }
    // ylinäytteistetty epälineaarisuus (u = g * x), palauttaa pienellä signaalilla noin u
    double shape (Chan& c, double u)
    {
        switch (p.model)
        {
            case smNauha: return c.ja.step (u * hScale) * jaNorm;
            case smPutki:
            {
                const double a = std::abs (u);
                c.env += (a > c.env ? aEnvUp : aEnvDn) * (a - c.env);
                const double b = p.character * 0.5 * c.env;                         // biasin siirtymä
                // triodin käyrä: tanh + neliötermi (parilliset harmoniset kaikilla tasoilla, rajattu)
                auto f = [] (double x) { const double t = std::tanh (x); return t - 0.2 * t * t; };
                const double sag = 1.0 / (1.0 + p.character * 0.35 * c.env);
                return (f (u * sag + b) - f (b));   // toimintapiste siirtyy kohti litistyvää puolta: epäsymmetria kasvaa kovalla
            }
            case smMuuntaja: return std::tanh (u);
            default:
            {
                const double x = std::clamp (u, -1.5707963, 1.5707963);
                return std::sin (x);
            }
        }
    }
    double one (Chan& c, double x)
    {
        // kuiva signaali viiveeseen (MIX ilman kampasuodinta)
        c.dry[(size_t) c.dp] = x;
        const int rp = (c.dp + 1) % (kLat + 1);
        const double dryD = c.dry[(size_t) rp];
        double in = x, hi = 0.0;
        if (p.model == smNauha) in = c.pre.tick (x);
        else if (p.model == smMuuntaja)
        {
            c.lo += aLo * (x - c.lo);
            in = c.lo; hi = x - c.lo;
            c.hiD[(size_t) c.dp] = hi; hi = c.hiD[(size_t) rp];
        }
        c.dp = rp;
        const double gIn = p.model == smMuuntaja ? 2.0 * g : g;
        double a, b; c.os.upsample (in * gIn, a, b);
        a = shape (c, a); b = shape (c, b);
        double y = c.os.downsample (a, b) / gIn;
        if (p.model == smNauha) { y = c.de.tick (y); y = c.bump.tick (y); y = c.hf.tick (y); }
        else if (p.model == smMuuntaja) y += hi;
        // DC pois (putken biasin siirtymä, epäsymmetria)
        const double d = y - c.dcX + aDc * c.dcY; c.dcX = y; c.dcY = d; y = d;
        // kallistus
        if (p.tone != 0.0) { c.tl += aTilt * (y - c.tl); y = c.tl * tLo + (y - c.tl) * tHi; }
        return (dryD * (1.0 - p.mix) + y * p.mix) * outG;
    }
    // nauha: lähdön normitus niin, että hiljainen (-40 dBFS) 1 kHz:n sini kulkee noin 0 dB:llä
    void calibrate()
    {
        const double key = p.drive * 10.0 + p.character + 100.0 * fs;
        if (key == calKey) return;
        calKey = key;
        hScale = 6.0e4;   // täysi taso (u = 1) vie selvästi kyllästykseen; DRIVE (g) lisää
        JilesAtherton t; t.k = ch[0].ja.k; t.c = ch[0].ja.c;
        const double fs2 = 2.0 * fs, amp = 0.01 * g;
        double inPk = 0, outPk = 0;
        const int n = (int) (0.03 * fs2);
        for (int i = 0; i < n; ++i)
        {
            const double u = amp * std::sin (2 * kPiFx * 1000.0 * i / fs2);
            const double m = t.step (u * hScale);
            if (i > n / 2) { inPk = std::max (inPk, std::abs (u)); outPk = std::max (outPk, std::abs (m)); }
        }
        jaNorm = outPk > 1e-12 ? inPk / outPk : 1.0;
    }

    double fs = 48000;
    Params p;
    bool on = false, fixedLat = false;
    double g = 1, outG = 1, tLo = 1, tHi = 1, aTilt = 0.1, aDc = 0.999, aEnvUp = 0.01, aEnvDn = 0.001, aLo = 0.01;
    double hScale = 7700.0, jaNorm = 1.0, calKey = -1.0;
    Chan ch[2];
};
} // namespace kfx
