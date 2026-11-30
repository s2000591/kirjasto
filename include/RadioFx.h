#pragma once
// Radioefektit (ei JUCEa), nimiavaruus kfx. Tehty Avaruusradion RX-efektipaikkoihin (v4), mutta käyvät
// mihin tahansa pluginiin. Kaikki ovat avaruus- ja radioteemaisia:
//
//   Eme       kuukaiku (Earth–Moon–Earth): n. 2,5 s viive, kaistanrajaus, hidas häipyminen (QSB) ja
//             pieni Doppler-huojunta palaavassa signaalissa
//   Whistler  dispersio: pitkä allpass-ketju viivästää matalia taajuuksia eniten, jolloin iskut
//             venyvät laskeviksi vihellyksiksi (VLF-whistlerit)
//   Ssb       taajuussiirto Hilbert-muuntimella ("väärin viritetty SSB"); siirto huojuu hitaasti
//             ja seuraa halutessa Driftiä (RxContext::drift)
//   Agc       vastaanottimen automaattinen vahvistus: hiljaiset kohdat nostetaan ja kohina nousee
//             niiden mukana, äänekkäät pumppaavat
//   Link      DEEP SPACE LINK: heikko yhteys – bittisyvyys, satunnaiset katkot, näytetaajuuden
//             pudotukset ja bittivirheet; Signal = yhteyden laatu
//   Sferics   ilmastolliset napsahdukset (Poisson-jakautuneet, raskashäntäiset voimakkuudet) kerroksena
//   Jammer    häirintälähetin ("bubble jammer"): pyyhkäisevä, kupliva sävy kerroksena
//   Dfs       Digital Filter Simulator -henkinen kellotettu suodin: 4-tasoinen kvantisointi →
//             4-vaiheinen viive → hanojen painot (alipäästö ↔ kaistanpäästö ↔ ylipäästö ↔ kampa)
//   Demux     Demux Phaser -henkinen: 6 allpass-astetta, kolme bittiä (RxContext::bitA/B/C)
//             valitsevat yhden kahdeksasta taajuussarjasta → rytmisesti hyppivä vaihe
//   PllTuner  PLL-"radiovirittin" (Giant B0n0 -henkinen, mono): esivalinta virittää aseman,
//             PLL lukittuu sen taajuuteen ja ulisee, liukuu ja luistaa (ei RxSlot-tyyppi:
//             suodinmoodi, Avaruusradiossa Tunerin PLL-tila)
//
// Kaikilla sama rajapinta: prepare(fs), reset(), set(a, b) (molemmat 0..1, merkitys rxKnobName),
// process(l, r, ctx) yksi stereonäyte paikallaan (palauttaa käsitellyn signaalin, kuiva mukana).
// RxSlot kokoaa ne yhteen efektipaikkaan: tyypin valinta (ristihäivytys), Mix ja pehmeä katto.
// Muistia varataan vain prepare-kutsussa (ei äänisäikeessä).
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <vector>
#include "Fx.h"
#include "pll/Pll.h"

namespace kfx
{
// Ulkoiset ohjaukset: bitit (esim. logiikkaportit ja rekisterin bitti) ja hidas kaaos (-1..1).
struct RxContext
{
    bool bitA = false, bitB = false, bitC = false;
    double drift = 0.0;
};

namespace rxd
{
    // xorshift32: nopea, toistettava satunnaisuus (kiinteä siemen)
    struct Rng
    {
        uint32_t s = 0x9E3779B9u;
        explicit Rng(uint32_t seed = 0x9E3779B9u) : s(seed ? seed : 1u) {}
        uint32_t next() { s ^= s << 13; s ^= s >> 17; s ^= s << 5; return s; }
        double uni() { return (next() >> 8) * (1.0 / 16777216.0); }   // 0..1
        double bi() { return uni() * 2.0 - 1.0; }                      // -1..1
    };

    // Viivelinja murto-osaisella lukukohdalla (lineaarinen interpolointi)
    struct Line
    {
        std::vector<float> buf;
        int w = 0;
        void prepare(int n) { buf.assign(static_cast<size_t>(std::max(n, 4)), 0.0f); w = 0; }
        void reset() { std::fill(buf.begin(), buf.end(), 0.0f); w = 0; }
        void write(double x) { buf[static_cast<size_t>(w)] = static_cast<float>(x); if (++w >= static_cast<int>(buf.size())) w = 0; }
        double read(double delay) const
        {
            const int n = static_cast<int>(buf.size());
            delay = std::clamp(delay, 1.0, static_cast<double>(n - 2));
            double p = static_cast<double>(w) - delay;
            while (p < 0) p += n;
            const int i0 = static_cast<int>(p);
            const int i1 = (i0 + 1) % n;
            const double f = p - i0;
            return buf[static_cast<size_t>(i0)] * (1.0 - f) + buf[static_cast<size_t>(i1)] * f;
        }
    };

    // Ensimmäisen kertaluvun allpass: y = -a x + x1 + a y1
    struct Ap1
    {
        double a = 0, x1 = 0, y1 = 0;
        double tick(double x) { const double y = -a * x + x1 + a * y1; x1 = x; y1 = y; return y; }
        void reset() { x1 = y1 = 0; }
    };

    // Hilbert-muunnin (Olli Niemitalon allpass-parit): kaksi lähtöä, joiden vaihe-ero on n. 90°
    // välillä 20 Hz – 0,47 fs. Ensimmäisellä ketjulla yhden näytteen lisäviive.
    struct Hilbert
    {
        struct Ap2
        {
            double c = 0, x1 = 0, x2 = 0, y1 = 0, y2 = 0;
            double tick(double x) { const double y = c * (x + y2) - x2; x2 = x1; x1 = x; y2 = y1; y1 = y; return y; }
            void reset() { x1 = x2 = y1 = y2 = 0; }
        };
        std::array<Ap2, 4> p1, p2;
        double d = 0;
        Hilbert()
        {
            const double a1[4] { 0.6923878, 0.9360654322959, 0.9882295226860, 0.9987488452737 };
            const double a2[4] { 0.4021921162426, 0.8561710882420, 0.9722909545651, 0.9952884791278 };
            for (int i = 0; i < 4; ++i) { p1[static_cast<size_t>(i)].c = a1[i] * a1[i]; p2[static_cast<size_t>(i)].c = a2[i] * a2[i]; }
        }
        void reset() { for (auto& a : p1) a.reset(); for (auto& a : p2) a.reset(); d = 0; }
        void tick(double x, double& re, double& im)
        {
            double u = x, v = x;
            for (auto& a : p1) u = a.tick(u);
            for (auto& a : p2) v = a.tick(v);
            re = d; d = u;   // yhden näytteen viive
            im = v;
        }
    };

    inline double softCeil(double x) { return 0.9 * std::tanh(x / 0.9); }
}

// ---------------------------------------------------------------------------------------------------
// EME-kuukaiku. a = viive 0,8–4 s (keskellä n. 2,5 s), b = häipyminen ja Doppler-huojunta.
struct Eme
{
    double fs = 48000;
    rxd::Line lineL, lineR;
    Svf hpL, hpR, lpL, lpR;
    rxd::Rng rng { 0xE3Eu };
    double delaySec = 2.5, fadeAmt = 0.5, phase = 0, wobble = 0, wobbleTarget = 0, wobbleCount = 0;
    void prepare(double sampleRate)
    {
        fs = sampleRate;
        lineL.prepare(static_cast<int>(4.2 * fs)); lineR.prepare(static_cast<int>(4.2 * fs));
        for (auto* f : { &hpL, &hpR }) f->set(350.0, 0.7, fs);
        for (auto* f : { &lpL, &lpR }) f->set(2600.0, 0.7, fs);
        reset();
    }
    void reset() { lineL.reset(); lineR.reset(); hpL.reset(); hpR.reset(); lpL.reset(); lpR.reset(); phase = wobble = wobbleTarget = 0; wobbleCount = 0; }
    void set(double a, double b) { delaySec = 0.8 + 3.2 * std::clamp(a, 0.0, 1.0); fadeAmt = std::clamp(b, 0.0, 1.0); }
    void process(double& l, double& r, const RxContext&)
    {
        // Hidas QSB-häipyminen (n. 0,13 Hz) ja satunnainen Doppler-ryömintä (n. 3 kertaa sekunnissa uusi suunta).
        phase += 0.13 / fs; if (phase >= 1) phase -= 1;
        const double qsb = 1.0 - 0.85 * fadeAmt * (0.5 + 0.5 * std::sin(2 * kPiFx * phase));
        if (--wobbleCount <= 0) { wobbleCount = fs * 0.3; wobbleTarget = rng.bi(); }
        wobble += (wobbleTarget - wobble) * (1.0 / (0.3 * fs));
        const double d = delaySec * fs * (1.0 + 0.002 * fadeAmt * wobble);
        double bp, hp;
        auto shape = [&](Svf& h, Svf& lp, double x) { h.tick(x, bp, hp); const double hx = hp; return lp.tick(hx, bp, hp); };
        const double echoL = shape(hpL, lpL, lineL.read(d)) * qsb;
        const double echoR = shape(hpR, lpR, lineR.read(d * 1.003)) * qsb;
        // Pieni takaisinkytkentä: kaiku palaa vielä heikompana (signaali kiertää uudelleen).
        lineL.write(l + 0.3 * echoL);
        lineR.write(r + 0.3 * echoR);
        l += 0.9 * echoL;
        r += 0.9 * echoR;
    }
};

// ---------------------------------------------------------------------------------------------------
// WHISTLER-dispersio. a = dispersio (allpass-kertoimet → kuinka pitkiksi vihellyksiksi iskut venyvät),
// b = sävy (alipäästö 1,5–12 kHz).
struct Whistler
{
    static constexpr int kStages = 48;
    double fs = 48000;
    std::array<rxd::Ap1, kStages> apL, apR;
    Svf toneL, toneR;
    void prepare(double sampleRate) { fs = sampleRate; reset(); set(0.5, 0.5); }
    void reset() { for (auto& a : apL) a.reset(); for (auto& a : apR) a.reset(); toneL.reset(); toneR.reset(); }
    void set(double a, double b)
    {
        // Kerroin lähellä 1:tä = suuri ryhmäviive matalilla taajuuksilla -> korkeat saapuvat ensin.
        const double k = 0.55 + 0.42 * std::clamp(a, 0.0, 1.0);
        for (int i = 0; i < kStages; ++i)
        {
            const double ki = k * (0.985 + 0.015 * (i % 3) / 2.0);   // pieni hajonta: vähemmän soivaa resonanssia
            apL[static_cast<size_t>(i)].a = ki;
            apR[static_cast<size_t>(i)].a = ki * 0.998;
        }
        const double fc = 1500.0 * std::pow(8.0, std::clamp(b, 0.0, 1.0));
        toneL.set(fc, 0.6, fs); toneR.set(fc, 0.6, fs);
    }
    void process(double& l, double& r, const RxContext&)
    {
        double xl = l, xr = r, bp, hp;
        for (auto& a : apL) xl = a.tick(xl);
        for (auto& a : apR) xr = a.tick(xr);
        l = toneL.tick(xl, bp, hp);
        r = toneR.tick(xr, bp, hp);
    }
};

// ---------------------------------------------------------------------------------------------------
// SSB-taajuussiirto. a = siirto -400…+400 Hz (keskellä 0), b = huojunta (hidas satunnainen ryömintä
// ja RxContext::drift).
struct Ssb
{
    double fs = 48000;
    rxd::Hilbert hl, hr;
    rxd::Rng rng { 0x55Bu };
    double shiftHz = 0, wobbleAmt = 0, phase = 0, wander = 0, wanderTarget = 0, wanderCount = 0;
    void prepare(double sampleRate) { fs = sampleRate; reset(); }
    void reset() { hl.reset(); hr.reset(); phase = wander = wanderTarget = 0; wanderCount = 0; }
    void set(double a, double b)
    {
        const double u = std::clamp(a, 0.0, 1.0) * 2.0 - 1.0;
        shiftHz = 400.0 * u * std::abs(u);   // hienosäätö keskellä
        wobbleAmt = std::clamp(b, 0.0, 1.0);
    }
    void process(double& l, double& r, const RxContext& c)
    {
        if (--wanderCount <= 0) { wanderCount = fs * 0.8; wanderTarget = rng.bi(); }
        wander += (wanderTarget - wander) * (1.0 / (0.8 * fs));
        const double hz = shiftHz + wobbleAmt * (25.0 * wander + 60.0 * c.drift);
        phase += hz / fs;
        phase -= std::floor(phase);
        const double cs = std::cos(2 * kPiFx * phase), sn = std::sin(2 * kPiFx * phase);
        double re, im;
        hl.tick(l, re, im); l = re * cs + im * sn;
        hr.tick(r, re, im); r = re * cs + im * sn;
    }
};

// ---------------------------------------------------------------------------------------------------
// AGC-pumppaus. a = nopeus (hidas = pitkä hengitys, nopea = pumppaava), b = kohinan määrä.
struct Agc
{
    double fs = 48000, env = 0.1, gain = 1, attack = 0.01, release = 0.001, noiseAmt = 0.3;
    rxd::Rng rng { 0xA6Cu };
    Svf noiseL, noiseR;
    void prepare(double sampleRate) { fs = sampleRate; noiseL.set(2500, 0.5, fs); noiseR.set(2500, 0.5, fs); reset(); set(0.5, 0.3); }
    void reset() { env = 0.1; gain = 1; noiseL.reset(); noiseR.reset(); }
    void set(double a, double b)
    {
        const double u = std::clamp(a, 0.0, 1.0);
        const double att = 0.03 * std::pow(0.1, u);     // 30 ms … 3 ms
        const double rel = 2.0 * std::pow(0.04, u);     // 2 s … 80 ms
        attack = 1.0 - std::exp(-1.0 / (att * fs));
        release = 1.0 - std::exp(-1.0 / (rel * fs));
        noiseAmt = std::clamp(b, 0.0, 1.0);
    }
    void process(double& l, double& r, const RxContext&)
    {
        const double level = std::max(std::abs(l), std::abs(r));
        env += (level > env ? attack : release) * (level - env);
        const double target = std::clamp(0.25 / std::max(env, 1.0e-3), 0.3, 12.0);
        gain += 0.002 * (target - gain);
        // Kohina vahvistuu samassa suhteessa kuin hiljainen signaali: kuuluu tauoissa.
        double bp, hp;
        const double nl = noiseL.tick(rng.bi(), bp, hp), nr = noiseR.tick(rng.bi(), bp, hp);
        const double n = noiseAmt * 0.015 * gain;
        l = l * gain + n * nl;
        r = r * gain + n * nr;
    }
};

// ---------------------------------------------------------------------------------------------------
// DEEP SPACE LINK. a = Signal (0 = huono yhteys, 1 = puhdas), b = tapahtumien tiheys (katkot ja pudotukset).
struct Link
{
    double fs = 48000, quality = 0.5, eventRate = 0.5;
    rxd::Rng rng { 0x11Bu };
    int dropRemaining = 0, dropLength = 1, holdRemaining = 0, holdFactor = 1, holdCounter = 0;
    double heldL = 0, heldR = 0, gate = 1;
    void prepare(double sampleRate) { fs = sampleRate; reset(); }
    void reset() { dropRemaining = holdRemaining = holdCounter = 0; heldL = heldR = 0; gate = 1; }
    void set(double a, double b) { quality = std::clamp(a, 0.0, 1.0); eventRate = std::clamp(b, 0.0, 1.0); }
    void process(double& l, double& r, const RxContext&)
    {
        // Satunnaiset tapahtumat (Poisson): katko tai näytetaajuuden pudotus.
        const double perSecond = (0.2 + 6.0 * eventRate) * (1.1 - quality);
        if (dropRemaining <= 0 && holdRemaining <= 0 && rng.uni() < perSecond / fs)
        {
            if (rng.uni() < 0.5) { dropLength = static_cast<int>(fs * (0.02 + 0.3 * rng.uni())); dropRemaining = dropLength; }
            else { holdRemaining = static_cast<int>(fs * (0.08 + 0.5 * rng.uni())); holdFactor = 4 + static_cast<int>(rng.uni() * 28); }
        }
        // Katko: 5 ms:n liukuma alas ja takaisin (ei naksahdusta).
        const double fade = 1.0 / (0.005 * fs);
        if (dropRemaining > 0) { --dropRemaining; gate = std::max(0.0, gate - fade); }
        else gate = std::min(1.0, gate + fade);
        // Näytetaajuuden pudotus: pidetään näytettä holdFactor näytteen ajan.
        if (holdRemaining > 0)
        {
            --holdRemaining;
            if (holdCounter-- <= 0) { holdCounter = holdFactor - 1; heldL = l; heldR = r; }
            l = heldL; r = heldR;
        }
        // Bittisyvyys 4–14 bittiä Signalin mukaan, harvinaiset bittivirheet (yksi bitti kääntyy).
        const double bits = 4.0 + 10.0 * quality;
        const double steps = std::pow(2.0, bits - 1.0);
        auto crush = [&](double x)
        {
            long q = std::lround(std::clamp(x, -1.0, 1.0) * steps);
            if (rng.uni() < (1.0 - quality) * 2.0e-4)
                q ^= 1L << static_cast<int>(rng.uni() * (bits - 1.0));
            return static_cast<double>(q) / steps;
        };
        l = crush(l) * gate;
        r = crush(r) * gate;
    }
};

// ---------------------------------------------------------------------------------------------------
// SFERICS: ilmastolliset napsahdukset kerroksena. a = tiheys (0,5–40 / s), b = sävy (1–7 kHz).
struct Sferics
{
    double fs = 48000, rate = 5, amp = 0, ampDecay = 0.99, panL = 0.5, panR = 0.5;
    rxd::Rng rng { 0x5FEu };
    Svf bpL, bpR;
    void prepare(double sampleRate) { fs = sampleRate; reset(); set(0.4, 0.5); }
    void reset() { amp = 0; bpL.reset(); bpR.reset(); }
    void set(double a, double b)
    {
        rate = 0.5 * std::pow(80.0, std::clamp(a, 0.0, 1.0));
        const double fc = 1000.0 * std::pow(7.0, std::clamp(b, 0.0, 1.0));
        bpL.set(fc, 1.2, fs); bpR.set(fc * 1.07, 1.2, fs);
    }
    void process(double& l, double& r, const RxContext&)
    {
        if (rng.uni() < rate / fs)
        {
            // Raskashäntäinen voimakkuus: useimmat hiljaisia, harvoin iso rasahdus.
            const double u = std::max(rng.uni(), 1.0e-3);
            amp = std::min(1.0, 0.08 / std::pow(u, 0.7));
            ampDecay = std::exp(-1.0 / (fs * (0.0008 + 0.004 * rng.uni())));
            const double p = rng.uni();
            panL = std::sqrt(1.0 - p); panR = std::sqrt(p);
        }
        double bp, hp;
        const double nl = rng.bi() * amp * panL, nr = rng.bi() * amp * panR;
        amp *= ampDecay;
        bpL.tick(nl, bp, hp); const double cl = bp;
        bpR.tick(nr, bp, hp); const double cr = bp;
        l += 0.8 * cl;
        r += 0.8 * cr;
    }
};

// ---------------------------------------------------------------------------------------------------
// JAMMER: häirintälähettimen kupliva pyyhkäisy kerroksena. a = pyyhkäisyn nopeus (0,2–12 Hz),
// b = korkeus ja kuplinta.
struct Jammer
{
    double fs = 48000, sweepRate = 1, height = 0.5, sweep = 0, bubble = 0, carrier = 0;
    void prepare(double sampleRate) { fs = sampleRate; reset(); }
    void reset() { sweep = bubble = carrier = 0; }
    void set(double a, double b) { sweepRate = 0.2 * std::pow(60.0, std::clamp(a, 0.0, 1.0)); height = std::clamp(b, 0.0, 1.0); }
    void process(double& l, double& r, const RxContext&)
    {
        // Sahapyyhkäisy alhaalta ylös, päälle nopea "kupla"-vibrato (35 Hz).
        sweep += sweepRate / fs; sweep -= std::floor(sweep);
        bubble += 35.0 / fs; bubble -= std::floor(bubble);
        const double lo = 300.0 + 500.0 * height, hi = 1200.0 + 2800.0 * height;
        const double f = (lo + (hi - lo) * sweep) * (1.0 + 0.06 * (0.3 + height) * std::sin(2 * kPiFx * bubble));
        carrier += f / fs; carrier -= std::floor(carrier);
        // Kantti pehmennettynä (tanh) -> radiomainen, mutta ei pistävä.
        const double tone = std::tanh(3.0 * std::sin(2 * kPiFx * carrier)) * 0.22;
        l += tone;
        r += tone;
    }
};

// ---------------------------------------------------------------------------------------------------
// DFS: kellotettu "digitaalinen" suodin. a = kello (100 Hz – 20 kHz), b = hanojen muoto
// (alipäästö → kaistanpäästö → ylipäästö → kampa, liukuen).
struct Dfs
{
    double fs = 48000, clockHz = 2000, phase = 0, shape = 0;
    std::array<double, 4> stL {}, stR {};
    double outL = 0, outR = 0;
    Lp1 smoothL, smoothR;
    void prepare(double sampleRate) { fs = sampleRate; reset(); set(0.5, 0.0); }
    void reset() { stL = {}; stR = {}; outL = outR = 0; phase = 0; smoothL.z = smoothR.z = 0; }
    void set(double a, double b)
    {
        clockHz = 100.0 * std::pow(200.0, std::clamp(a, 0.0, 1.0));
        shape = std::clamp(b, 0.0, 1.0);
        smoothL.set(std::min(clockHz * 0.5, 0.45 * fs), fs);
        smoothR.set(std::min(clockHz * 0.5, 0.45 * fs), fs);
    }
    static double quant4(double x)
    {
        // 4 tasoa (unaarinen kvantisointi): -1, -1/3, 1/3, 1
        const double y = std::clamp(x, -1.0, 1.0);
        return y < -0.5 ? -1.0 : (y < 0.0 ? -1.0 / 3.0 : (y < 0.5 ? 1.0 / 3.0 : 1.0));
    }
    std::array<double, 4> taps() const
    {
        static const double k[4][4] { { 0.25, 0.25, 0.25, 0.25 },    // alipäästö
                                      { 0.5, 0.0, -0.5, 0.0 },       // kaistanpäästö
                                      { 0.25, -0.25, 0.25, -0.25 },  // ylipäästö
                                      { 0.5, 0.0, 0.0, 0.5 } };      // kampa
        const double p = shape * 3.0;
        const int i = std::min(2, static_cast<int>(p));
        const double t = p - i;
        std::array<double, 4> out {};
        for (int j = 0; j < 4; ++j) out[static_cast<size_t>(j)] = k[i][j] + t * (k[i + 1][j] - k[i][j]);
        return out;
    }
    void process(double& l, double& r, const RxContext&)
    {
        phase += clockHz / fs;
        if (phase >= 1.0)
        {
            phase -= std::floor(phase);
            for (int j = 3; j > 0; --j) { stL[static_cast<size_t>(j)] = stL[static_cast<size_t>(j - 1)]; stR[static_cast<size_t>(j)] = stR[static_cast<size_t>(j - 1)]; }
            stL[0] = quant4(l * 1.5); stR[0] = quant4(r * 1.5);
            const auto c = taps();
            outL = outR = 0;
            for (size_t j = 0; j < 4; ++j) { outL += c[j] * stL[j]; outR += c[j] * stR[j]; }
        }
        l = smoothL.tick(outL) * 0.6;
        r = smoothR.tick(outR) * 0.6;
    }
};

// ---------------------------------------------------------------------------------------------------
// DEMUX-phaser. Kolme bittiä (ctx.bitA, bitB, bitC) = osoite 0–7, joka valitsee yhden kahdeksasta
// taulukoidusta taajuussarjasta; kertoimet liukuvat 4 ms:ssa. a = taajuuksien skaala (¼× … 4×),
// b = takaisinkytkentä (syvempi lovi).
struct Demux
{
    static constexpr int kStages = 6;
    double fs = 48000, scale = 1, feedback = 0.3, fbL = 0, fbR = 0, glide = 0.01;
    std::array<rxd::Ap1, kStages> apL, apR;
    std::array<double, kStages> coef {};
    void prepare(double sampleRate) { fs = sampleRate; glide = 1.0 - std::exp(-1.0 / (0.004 * fs)); reset(); }
    void reset() { for (auto& a : apL) a.reset(); for (auto& a : apR) a.reset(); fbL = fbR = 0; coef.fill(0.0); }
    void set(double a, double b) { scale = std::pow(4.0, std::clamp(a, 0.0, 1.0) * 2.0 - 1.0); feedback = 0.85 * std::clamp(b, 0.0, 1.0); }
    void process(double& l, double& r, const RxContext& c)
    {
        // Kahdeksan sarjaa: perustaajuus ja porrastus vaihtelevat (kuin muistiin poltetut asetukset).
        static const double base[8]   { 180, 420, 950, 260, 1800, 600, 3200, 130 };
        static const double spread[8] { 1.6, 1.35, 1.25, 2.1, 1.15, 1.8, 1.1, 2.6 };
        const int address = (c.bitA ? 1 : 0) | (c.bitB ? 2 : 0) | (c.bitC ? 4 : 0);
        for (int i = 0; i < kStages; ++i)
        {
            const double f = std::min(base[address] * scale * std::pow(spread[address], i), 0.45 * fs);
            const double t = std::tan(kPiFx * f / fs);
            const double target = (1.0 - t) / (1.0 + t);   // allpassin kerroin -> taite f:ssä
            coef[static_cast<size_t>(i)] += glide * (target - coef[static_cast<size_t>(i)]);
            apL[static_cast<size_t>(i)].a = coef[static_cast<size_t>(i)];
            apR[static_cast<size_t>(i)].a = coef[static_cast<size_t>(i)];
        }
        double xl = l + feedback * fbL, xr = r + feedback * fbR;
        for (auto& a : apL) xl = a.tick(xl);
        for (auto& a : apR) xr = a.tick(xr);
        fbL = xl; fbR = xr;
        l = 0.5 * (l + xl);
        r = 0.5 * (r + xr);
    }
};

// ---------------------------------------------------------------------------------------------------
// PLL-radiovirittin (mono). process(x, keskitaajuus, reso, mode):
//   keskitaajuus = virityskohta (esivalinnan kaistanpäästö + PLL:n lepotaajuus)
//   reso 0..1    = kaappaus: pieni = kapea esivalinta, hidas ja vakaa lukko; suuri = leveä, nopea,
//                  vähän vaimennettu ja lopulta luistava silmukka (ulina ja rahina)
//   mode 0..1    = lähtö: 0 = esivalittu asema, 0,5 = heterodyni (asema × PLL: erotussävelet,
//                  vihellys), 1 = pelkkä lukittu PLL-oskillaattori (seuraa aseman voimakkuutta)
// Ilman lukittavaa signaalia PLL palaa hitaasti virityskohtaan ("kohinan seassa etsivä virittin").
class PllTuner
{
public:
    void prepare(double sampleRate)
    {
        fs = sampleRate;
        loop.prepare(static_cast<float>(fs));
        loop.setComparator(pll::Pll::Comparator::Edge);
        reset();
    }
    void reset()
    {
        loop.reset();
        pre.reset(); post.reset();
        env = 0; high = false; vco = 0;
        loop.jumpTowards(440.0f, 1.0f);
    }
    double process(double x, double centerHz, double reso, double mode)
    {
        centerHz = std::clamp(centerHz, 20.0, 0.4 * fs);
        reso = std::clamp(reso, 0.0, 1.0);
        mode = std::clamp(mode, 0.0, 1.0);

        // Esivalinta: kaistanpäästö virityskohtaan (Q 1,5 … 0,5 – leveämpi kun reso nousee).
        double bp, hp;
        pre.set(centerHz, 1.5 - reso, fs);
        pre.tick(x, bp, hp);
        const double station = bp;

        // Komparaattori hystereesillä -> referenssin reunat PLL:lle.
        env += (std::abs(station) > env ? 0.01 : 0.0005) * (std::abs(station) - env);
        const double th = 0.1 * env + 1.0e-5;
        bool edge = false;
        if (! high && station > th) { high = true; edge = true; }
        else if (high && station < -th) high = false;

        loop.setTrackSpeed(static_cast<float>(0.15 + 0.6 * reso));
        loop.setDamping(static_cast<float>(0.9 - 0.75 * reso));
        loop.setChaos(static_cast<float>(std::max(0.0, (reso - 0.7) / 0.3) * 0.6));
        // Paluu virityskohtaan: hidas veto, jottei PLL karkaa pysyvästi toiselle asemalle.
        loop.jumpTowards(static_cast<float>(centerHz), static_cast<float>(env < 1.0e-3 ? 2.0e-4 : 1.0e-6));   // ilman asemaa nopeammin
        const auto o = loop.process(edge, high);

        // PLL-oskillaattori (kolmio, pehmeämpi kuin kantti) aseman voimakkuudella; pieni pohjataso,
        // jotta virittimen ulina kuuluu myös hiljaisissa kohdissa.
        vco = o.triangle * (2.5 * env + 0.02);
        const double het = station * (o.square >= 0 ? 1.0 : -1.0);   // heterodyni (kytkevä sekoitin)
        post.set(std::min(6000.0, 0.45 * fs), 0.7, fs);
        double lp = post.tick(het, bp, hp);
        double y;
        if (mode < 0.5) y = station + (lp - station) * (mode * 2.0);
        else            y = lp + (vco - lp) * ((mode - 0.5) * 2.0);
        return std::isfinite(y) ? y : (reset(), 0.0);
    }
    double frequency() const { return static_cast<double>(loop.frequency()); }
    double phaseDelta() const { return static_cast<double>(loop.phaseDelta()); }

private:
    double fs = 48000, env = 0, vco = 0;
    bool high = false;
    pll::Pll loop;
    Svf pre, post;
};

// ---------------------------------------------------------------------------------------------------
// RxSlot: yksi efektipaikka. Uudet tyypit lisätään aina loppuun (tallennetut asetukset viittaavat numeroon).
enum RxType { rxOff = 0, rxEme, rxWhistler, rxSsb, rxAgc, rxLink, rxSferics, rxJammer, rxDfs, rxDemux, rxCount };

inline const char* rxTypeName(int t)
{
    static const char* n[] = { "OFF", "EME", "WHISTLER", "SSB", "AGC", "LINK", "SFERICS", "JAMMER", "DFS", "DEMUX" };
    return (t >= 0 && t < rxCount) ? n[t] : "?";
}

// Nuppien A ja B nimet tyypeittäin (käyttöliittymälle).
inline const char* rxKnobName(int t, int knob)
{
    static const char* n[rxCount][2] { { "A", "B" }, { "Time", "Fade" }, { "Disp", "Tone" }, { "Shift", "Wobble" },
                                       { "Speed", "Noise" }, { "Signal", "Events" }, { "Rate", "Tone" },
                                       { "Sweep", "Height" }, { "Clock", "Taps" }, { "Freq", "Feedback" } };
    return (t >= 0 && t < rxCount && (knob == 0 || knob == 1)) ? n[t][knob] : "?";
}

class RxSlot
{
public:
    void prepare(double sampleRate)
    {
        fs = sampleRate;
        eme.prepare(fs); whistler.prepare(fs); ssb.prepare(fs); agc.prepare(fs); link.prepare(fs);
        sferics.prepare(fs); jammer.prepare(fs); dfs.prepare(fs); demux.prepare(fs);
        fadeStep = 1.0 / (0.03 * fs);
        reset();
    }

    void reset()
    {
        eme.reset(); whistler.reset(); ssb.reset(); agc.reset(); link.reset();
        sferics.reset(); jammer.reset(); dfs.reset(); demux.reset();
        fade = 1.0; previousType = type;
    }

    // type: RxType; mix, a, b: 0..1. Tyypin vaihto ristihäivyttää 30 ms (uusi aloittaa puhtaalta pöydältä).
    void set(int newType, double newMix, double a, double b)
    {
        newType = std::clamp(newType, 0, static_cast<int>(rxCount) - 1);
        if (newType != type)
        {
            previousType = type;
            type = newType;
            fade = 0.0;
            resetType(type);
        }
        mix = std::clamp(newMix, 0.0, 1.0);
        knobA = std::clamp(a, 0.0, 1.0);
        knobB = std::clamp(b, 0.0, 1.0);
        setType(type);
        if (fade < 1.0) setType(previousType);
    }

    void process(double& l, double& r, const RxContext& c)
    {
        if (type == rxOff && fade >= 1.0)
            return;
        const double dryL = l, dryR = r;
        double wl = l, wr = r;
        run(type, wl, wr, c);
        if (fade < 1.0)
        {
            double pl = l, pr = r;
            run(previousType, pl, pr, c);
            wl = pl + fade * (wl - pl);
            wr = pr + fade * (wr - pr);
            fade = std::min(1.0, fade + fadeStep);
        }
        // Märälle pehmeä katto (≤ 0,9); NaN-suoja: rikkinäinen efekti -> nollaus ja kuiva läpi.
        if (! std::isfinite(wl) || ! std::isfinite(wr)) { reset(); wl = dryL; wr = dryR; }
        wl = rxd::softCeil(wl);
        wr = rxd::softCeil(wr);
        l = dryL + mix * (wl - dryL);
        r = dryR + mix * (wr - dryR);
    }

    int getType() const { return type; }
    // Tarvitseeko paikkaa ajaa (OFF ilman käynnissä olevaa häivytystä ei koske signaaliin).
    bool isActive() const { return type != rxOff || fade < 1.0; }

private:
    void resetType(int t)
    {
        switch (t)
        {
            case rxEme: eme.reset(); break;          case rxWhistler: whistler.reset(); break;
            case rxSsb: ssb.reset(); break;          case rxAgc: agc.reset(); break;
            case rxLink: link.reset(); break;        case rxSferics: sferics.reset(); break;
            case rxJammer: jammer.reset(); break;    case rxDfs: dfs.reset(); break;
            case rxDemux: demux.reset(); break;      default: break;
        }
    }
    void setType(int t)
    {
        switch (t)
        {
            case rxEme: eme.set(knobA, knobB); break;          case rxWhistler: whistler.set(knobA, knobB); break;
            case rxSsb: ssb.set(knobA, knobB); break;          case rxAgc: agc.set(knobA, knobB); break;
            case rxLink: link.set(knobA, knobB); break;        case rxSferics: sferics.set(knobA, knobB); break;
            case rxJammer: jammer.set(knobA, knobB); break;    case rxDfs: dfs.set(knobA, knobB); break;
            case rxDemux: demux.set(knobA, knobB); break;      default: break;
        }
    }
    void run(int t, double& l, double& r, const RxContext& c)
    {
        switch (t)
        {
            case rxEme: eme.process(l, r, c); break;          case rxWhistler: whistler.process(l, r, c); break;
            case rxSsb: ssb.process(l, r, c); break;          case rxAgc: agc.process(l, r, c); break;
            case rxLink: link.process(l, r, c); break;        case rxSferics: sferics.process(l, r, c); break;
            case rxJammer: jammer.process(l, r, c); break;    case rxDfs: dfs.process(l, r, c); break;
            case rxDemux: demux.process(l, r, c); break;      default: break;
        }
    }

    double fs = 48000, mix = 0.5, knobA = 0.5, knobB = 0.5, fade = 1.0, fadeStep = 0.001;
    int type = rxOff, previousType = rxOff;
    Eme eme; Whistler whistler; Ssb ssb; Agc agc; Link link; Sferics sferics; Jammer jammer; Dfs dfs; Demux demux;
};
} // namespace kfx
