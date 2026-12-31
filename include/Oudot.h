#pragma once
// Oudot aika-alueen efektit (ei JUCEa), nimiavaruus kfx.
//
//   HajoavaSilmukka  nauhasilmukka, joka kuluu joka kierroksella: diskantti katoaa, oksidi varisee (katkot kasautuvat),
//                    kohina kasvaa (Disintegration Loops -henkinen). Kulunut ääni kirjoitetaan takaisin nauhalle.
//   Modeemi          ääni koodataan monitaajuus-FSK:ksi (yksi sävy per näyte) ja puretaan takaisin. Linjan laatu
//                    ja kellovirhe rikkovat purun palasiksi. Linja-nupilla kuulee itse piipityksen.
//   Binauraali       yhden äänilähteen sijoitus pään ympärille: ITD, pään varjo, korvalehden lovi korkeudelle,
//                    etäisyys (taso, ilma, lattiaheijastus). Kierto ja vaeltelu
//   Kiertorata       1–4 kopiota tulosta kiertää kuulijaa Keplerin ellipsiradoilla: Doppler etäisyyden muutoksesta,
//                    taso ja sävy etäisyydestä, binauraalinen suunta
//   Pakkovire        resonaattoripankki seuraa soitettua melodiaa (MIDI): rummut, puhe tai kohina laulavat sävelmän
//   Muotoilija       piirrettävä waveshaper: kaksi 9 pisteen käyrää, morph niiden välillä, 2× ylinäytteistys
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <vector>
#include "Reverbs.h"

namespace kfx
{
namespace od
{
constexpr double kPi = 3.14159265358979323846;
inline double onePoleA (double fc, double fs) { return 1.0 - std::exp (-2.0 * kPi * std::clamp (fc, 1.0, 0.49 * fs) / fs); }
} // namespace od

// ===================================================================================================
// Hajoava silmukka
// ===================================================================================================
class HajoavaSilmukka
{
public:
    enum State { Tyhja = 0, Nauhoittaa, Soittaa };

    void prepare (double sampleRate, double maxSec = 32.0, uint32_t seed = 11)
    {
        fs = sampleRate; rng.seedWith (seed);
        const size_t n = (size_t) (maxSec * fs) + 4;
        for (int c = 0; c < 2; ++c) { tape[c].assign (n, 0.0f); orig[c].assign (n, 0.0f); }
        damage.assign (n / kBlk + 2, 0.0f);
        state = Tyhja; len = (int) (4.0 * fs); pos = 0; passes = 0;
        lpL = lpR = 0; wowPh = 0;
    }
    // pituus s, kuluminen 0..1 (kuinka nopeasti kaikki tapahtuu), diskantti 0..1 (kuinka paljon sävy tummuu per kierros),
    // katkot 0..1, kohina 0..1, läpi 0..1 (tulon kuuntelu silmukan päällä)
    void set (double lengthSec, double wear01, double treble01, double flakes01, double noise01, double through01)
    {
        const int n = (int) std::clamp (lengthSec * fs, 0.05 * fs, (double) tape[0].size() - 2);
        if (state != Soittaa) len = n;       // pituus lukittuu, kun silmukka soi
        wear = std::clamp (wear01, 0.0, 1.0); treb = std::clamp (treble01, 0.0, 1.0);
        flake = std::clamp (flakes01, 0.0, 1.0); hiss = std::clamp (noise01, 0.0, 1.0); thru = std::clamp (through01, 0.0, 1.0);
    }
    void reset() { state = Tyhja; pos = passes = 0; lpL = lpR = wowPh = 0; }
    void capture() { state = Nauhoittaa; pos = 0; passes = 0; std::fill (damage.begin(), damage.end(), 0.0f); }
    void restore() // palauttaa alkuperäisen nauhoituksen
    {
        if (state != Soittaa) return;
        for (int c = 0; c < 2; ++c) std::copy (orig[c].begin(), orig[c].begin() + len, tape[c].begin());
        std::fill (damage.begin(), damage.end(), 0.0f); passes = 0;
    }
    void setAutoCapture (bool a) { autoCap = a; }
    State status() const { return state; }
    int pass() const { return passes; }
    double position() const { return len > 0 ? (double) pos / len : 0; }

    void process (float& l, float& r)
    {
        const float il = l, ir = r;
        if (state == Tyhja)
        {
            if (autoCap && std::max (std::abs (l), std::abs (r)) > 0.02f) capture();
            else return; // läpi sellaisenaan
        }
        if (state == Nauhoittaa)
        {
            tape[0][(size_t) pos] = orig[0][(size_t) pos] = l;
            tape[1][(size_t) pos] = orig[1][(size_t) pos] = r;
            if (++pos >= len)
            {
                // reunat pehmeiksi (ei naksahdusta silmukan saumaan)
                const int fade = std::min (len / 4, (int) (0.005 * fs));
                for (int i = 0; i < fade; ++i)
                {
                    const float g = (float) i / fade;
                    for (int c = 0; c < 2; ++c) { tape[c][(size_t) i] *= g; tape[c][(size_t) (len - 1 - i)] *= g;
                                                  orig[c][(size_t) i] = tape[c][(size_t) i]; orig[c][(size_t) (len - 1 - i)] = tape[c][(size_t) (len - 1 - i)]; }
                }
                state = Soittaa; pos = 0; passes = 0;
            }
            return; // nauhoituksen aikana kuuluu tulo
        }
        // --- soitto ja kuluminen ---
        float y[2] = { tape[0][(size_t) pos], tape[1][(size_t) pos] };
        const double w = 0.15 + 0.85 * wear;
        // diskantin katoaminen: jokainen kierros suodattaa uudelleen (kertautuu)
        const double fc = 16000.0 * std::pow (0.05, treb * w * 0.35) ;
        const double a = od::onePoleA (fc, fs);
        lpL += a * (y[0] - lpL); lpR += a * (y[1] - lpR);
        y[0] = (float) lpL; y[1] = (float) lpR;
        // oksidin variseminen: vauriokartta kasvaa satunnaisesti ja leviää naapureihin
        const size_t bi = (size_t) (pos / kBlk);
        if (pos % kBlk == 0)
        {
            const double p = flake * w * 0.004;
            if (rng.uni() < p) damage[bi] = std::min (1.0f, damage[bi] + (float) (0.3 + 0.7 * rng.uni()));
            if (damage[bi] > 0.05f) // kulunut kohta leviää
            {
                if (bi + 1 < damage.size() && rng.uni() < 0.1 * w) damage[bi + 1] = std::min (1.0f, damage[bi + 1] + 0.1f * damage[bi]);
                if (bi > 0 && rng.uni() < 0.1 * w) damage[bi - 1] = std::min (1.0f, damage[bi - 1] + 0.1f * damage[bi]);
            }
        }
        // vaurion pehmeä interpolointi lohkojen välillä
        const double fr = (pos % kBlk) / (double) kBlk;
        const double dmg = damage[bi] * (1 - fr) + damage[std::min (bi + 1, damage.size() - 1)] * fr;
        const float keep = (float) (1.0 - 0.25 * dmg * w);
        // kohinan kasvu
        const float nz = (float) (hiss * w * 0.0006 * (rng.bi() + rng.bi()));
        for (int c = 0; c < 2; ++c)
        {
            float v = y[c] * keep + nz;
            v = (float) std::tanh (v * 1.02) / 1.02f;    // nauhan lievä saturaatio
            tape[c][(size_t) pos] = v;
        }
        // lähtöön lievää huojuntaa (ei kirjoiteta nauhalle)
        wowPh += 0.4 / fs;
        float outL = tape[0][(size_t) pos], outR = tape[1][(size_t) pos];
        if (++pos >= len) { pos = 0; ++passes; }
        (void) wowPh;
        l = outL + (float) thru * il;
        r = outR + (float) thru * ir;
    }

private:
    static constexpr int kBlk = 256;
    double fs = 48000, wear = 0.5, treb = 0.5, flake = 0.5, hiss = 0.3, thru = 0.0, lpL = 0, lpR = 0, wowPh = 0;
    State state = Tyhja;
    int len = 0, pos = 0, passes = 0;
    bool autoCap = false;
    std::vector<float> tape[2], orig[2], damage;
    rv::Rng rng;
};

// ===================================================================================================
// Modeemi (M-FSK)
// ===================================================================================================
class Modeemi
{
public:
    void prepare (double sampleRate, uint32_t seed = 13)
    {
        fs = sampleRate; rng.seedWith (seed);
        reset();
        set (baud, bits, quality, clkErr, line, smooth);   // kertoimet näytetaajuuden mukaan myös oletusasetuksilla
    }
    void reset()
    {
        dcX = dcY = 0;
        accIn = 0; nIn = 0; symPhTx = 0; symPhRx = 0.37; txPh = 0; sym = 0;
        decoded = 0; held = 0; lp1 = lp2 = 0;
        std::fill (std::begin (gc), std::end (gc), 0.0); std::fill (std::begin (gs), std::end (gs), 0.0);
        std::fill (std::begin (rxPh), std::end (rxPh), 0.0);
    }
    // baud 100..12000, bitit 1..5 (2..32 sävyä), laatu 0..1 (1 = puhdas linja), kellovirhe 0..1, linja 0..1 (piipityksen osuus lähdössä),
    // silotus 0..1
    void set (double baudV, int bitsV, double quality01, double clockErr01, double line01, double smooth01)
    {
        baud = std::clamp (baudV, 50.0, 16000.0); bits = std::clamp (bitsV, 1, 5); M = 1 << bits;
        quality = std::clamp (quality01, 0.0, 1.0); clkErr = std::clamp (clockErr01, 0.0, 1.0);
        line = std::clamp (line01, 0.0, 1.0); smooth = std::clamp (smooth01, 0.0, 1.0);
        f0 = 900.0;
        spacing = std::min (baud, (std::min (19000.0, 0.45 * fs) - f0) / std::max (1, M - 1));
        lpA = od::onePoleA (std::max (50.0, 0.5 * baud * (1.0 - 0.9 * smooth)), fs);
    }

    void process (float& l, float& r)
    {
        const double x = 0.5 * (l + r);
        // --- lähetin: näyte per symboli (keskiarvo = alipäästö), μ-law, sävy
        accIn += x; ++nIn;
        symPhTx += baud / fs;
        if (symPhTx >= 1.0)
        {
            symPhTx -= 1.0;
            const double v = std::clamp (accIn / std::max (1, nIn), -1.0, 1.0);
            accIn = 0; nIn = 0;
            const double mu = 255.0;
            const double c = (v < 0 ? -1 : 1) * std::log1p (mu * std::abs (v)) / std::log1p (mu);  // -1..1
            sym = std::clamp ((int) std::floor ((c * 0.5 + 0.5) * M), 0, M - 1);
        }
        txPh += (f0 + sym * spacing) / fs;
        txPh -= std::floor (txPh);
        double sig = std::sin (2 * od::kPi * txPh);
        // --- linja: kohina, vaiheiskut, häipymät
        const double bad = 1.0 - quality;
        // linjan häiriöt ovat näytetaajuudesta riippumattomia: kohinan tiheys kaistalla ja tapahtumia sekunnissa pysyvät samoina
        const double rs = fs / 48000.0;
        sig += bad * 1.4 * std::sqrt (rs) * (rng.bi() + rng.bi() + rng.bi()) / 1.7;
        if (rng.uni() < bad * bad * 0.0005 / rs) txPh += rng.uni();     // vaihehyppy
        if (rng.uni() < bad * bad * 0.0002 / rs) fadeT = (int) (rng.uni() * 0.03 * fs);
        if (fadeT > 0) { --fadeT; sig *= 0.05; }
        // --- vastaanotin: oma symbolikello (kellovirhe), Goertzel-tyyppinen korrelaatio jokaiselle sävylle
        for (int k = 0; k < M; ++k)
        {
            rxPh[k] += (f0 + k * spacing) / fs; rxPh[k] -= std::floor (rxPh[k]);
            gc[k] += sig * std::cos (2 * od::kPi * rxPh[k]);
            gs[k] += sig * std::sin (2 * od::kPi * rxPh[k]);
        }
        const double drift = clkErr * (0.02 * std::sin (2 * od::kPi * driftPh) + 0.01);
        driftPh += 0.3 / fs;
        symPhRx += baud * (1.0 + drift) / fs;
        if (symPhRx >= 1.0)
        {
            symPhRx -= 1.0;
            int best = 0; double bv = -1;
            for (int k = 0; k < M; ++k)
            {
                const double e = gc[k] * gc[k] + gs[k] * gs[k];
                if (e > bv) { bv = e; best = k; }
                gc[k] = gs[k] = 0;
            }
            const double c = ((best + 0.5) / M) * 2.0 - 1.0;
            const double mu = 255.0;
            decoded = (c < 0 ? -1 : 1) * (std::pow (1.0 + mu, std::abs (c)) - 1.0) / mu;
        }
        lp1 += lpA * (decoded - lp1); lp2 += lpA * (lp1 - lp2);
        // parillinen tasomäärä: hiljaisuus purkautuu pieneksi vakioksi (ei nollatasoa), joten tasavirta poistetaan (~10 Hz)
        const double dec = lp2 - dcX + (1.0 - 2.0 * od::kPi * 10.0 / fs) * dcY; dcX = lp2; dcY = dec;
        const double out = (1.0 - line) * dec + line * 0.25 * sig;
        l = r = (float) out;
    }
    // viive näytteinä (noin kaksi symbolia)
    int latency() const { return (int) (2.0 * fs / baud); }

private:
    double fs = 48000, baud = 2400, quality = 1, clkErr = 0, line = 0, smooth = 0.3, f0 = 900, spacing = 2400, lpA = 0.1;
    int bits = 4, M = 16, sym = 0, nIn = 0, fadeT = 0;
    double accIn = 0, symPhTx = 0, symPhRx = 0, txPh = 0, decoded = 0, held = 0, lp1 = 0, lp2 = 0, driftPh = 0;
    double dcX = 0, dcY = 0;
    double gc[32] {}, gs[32] {}, rxPh[32] {};
    rv::Rng rng;
};

// ===================================================================================================
// Binauraalinen sijoitus (yksi lähde → stereo). Kulmat asteina: atsimuutti 0 = edessä, 90 = oikealla.
// ===================================================================================================
class BinauralSource
{
public:
    void prepare (double sampleRate)
    {
        fs = sampleRate;
        for (auto& d : ear) d.allocate ((int) (0.002 * fs) + 16);
        floorD.allocate ((int) (0.05 * fs) + 16);
        reset();
    }
    void reset() { for (auto& d : ear) d.clear(); floorD.clear(); s1 = s2 = s3 = s4 = n1 = n2 = n1b = n2b = 0; first = true; cc = 0; }
    // atsimuutti °, korkeus °, etäisyys m (0.3..)
    void setPosition (double az, double el, double dist)
    {
        tAz = az; tEl = std::clamp (el, -60.0, 90.0); tD = std::max (0.3, dist);
        if (first) { cAz = tAz; cEl = tEl; cD = tD; first = false; }
    }
    void process (float x, float& l, float& r)
    {
        if (--cc <= 0) { cc = 16; control(); }
        air += airA * (x - air);
        floorD.push ((float) air);
        const double refl = floorD.getf (reflD) * reflG;
        const float src = (float) ((air + refl) * g);
        ear[0].push (src); ear[1].push (src);
        float yl = ear[0].getf (2.0 + std::max (0.0, itd)), yr = ear[1].getf (2.0 + std::max (0.0, -itd));
        // pään varjo: kauempi korva tummuu
        s1 += aL * (yl - s1); s2 += aR * (yr - s2);
        yl = (float) (s1 * (1.0 - 0.3 * shL) + 0.15 * shR * (yl - s1));
        yr = (float) (s2 * (1.0 - 0.3 * shR) + 0.15 * shL * (yr - s2));
        // takaa tummempi
        s3 += aB * (yl - s3); s4 += aB * (yr - s4);
        yl = (float) s3; yr = (float) s4;
        notch (yl, n1, n2); notch (yr, n1b, n2b);
        l = yl; r = yr;
    }

private:
    void control()
    {
        // pehmeä liike (kulma lyhintä reittiä), ohjausnopeudella
        const double dAz = std::remainder (tAz - cAz, 360.0);
        cAz += 0.03 * dAz; cEl += 0.03 * (tEl - cEl); cD += 0.03 * (tD - cD);
        const double az = cAz * od::kPi / 180.0, el = cEl * od::kPi / 180.0;
        const double s = std::sin (az) * std::cos (el);                       // oikealle -1..1
        const double front = std::cos (az) * std::cos (el);                   // eteen
        // ITD (Woodworth), pään säde 8.75 cm
        const double th = std::asin (std::clamp (s, -1.0, 1.0));
        itd = 0.0875 / 343.0 * (th + std::sin (th)) * fs;                    // + = oikea lähempänä
        g = 1.0 / std::max (0.5, cD);
        airA = od::onePoleA (20000.0 / (1.0 + cD / 15.0), fs);
        // lattiaheijastus (korvat 1.6 m, lähde samalla korkeudella)
        const double direct = cD, bounce = std::sqrt (cD * cD + 3.2 * 3.2);
        reflD = std::max (2.0, (bounce - direct) / 343.0 * fs); reflG = 0.35 * direct / bounce;
        shL = std::max (0.0, s); shR = std::max (0.0, -s);
        aL = od::onePoleA (20000.0 * std::pow (0.08, shL), fs); aR = od::onePoleA (20000.0 * std::pow (0.08, shR), fs);
        const double back = std::max (0.0, -front);
        aB = od::onePoleA (16000.0 * std::pow (0.35, back), fs);
        // korvalehden lovi: korkeus siirtää lovea (7 kHz alhaalla → 11 kHz ylhäällä), SVF-lovi ~ -12 dB
        const double fn = 7000.0 + 4000.0 * (cEl + 60.0) / 150.0;
        const double gg = std::tan (od::kPi * fn / fs);
        na1 = 1 / (1 + gg * (gg + nk)); na2 = gg * na1; na3 = gg * na2;
    }
    void notch (float& x, double& z1, double& z2)
    {
        const double v3 = x - z2, v1 = na1 * z1 + na2 * v3, v2 = z2 + na2 * z1 + na3 * v3;
        z1 = 2 * v1 - z1; z2 = 2 * v2 - z2;
        x = (float) (x - 0.75 * nk * v1);
    }
    double fs = 48000, tAz = 0, tEl = 0, tD = 1, cAz = 0, cEl = 0, cD = 1, air = 0, airA = 1;
    double s1 = 0, s2 = 0, s3 = 0, s4 = 0, n1 = 0, n2 = 0, n1b = 0, n2b = 0;
    double itd = 0, g = 1, reflD = 2, reflG = 0, shL = 0, shR = 0, aL = 1, aR = 1, aB = 1, na1 = 1, na2 = 0, na3 = 0, nk = 1.2;
    int cc = 0;
    bool first = true;
    rv::Delay ear[2], floorD;
};

class Binauraali
{
public:
    std::array<float,3> location {}; // azimuth, elevation, metres
    void prepare (double sampleRate, uint32_t seed = 21) { fs = sampleRate; src.prepare (fs); rng.seedWith (seed); rotPh = 0; wx = wy = 0; }
    void reset() { src.reset(); }
    // atsimuutti °, korkeus °, etäisyys m, kierto Hz (− = vastapäivään), vaeltelu 0..1, leveys 0..1 (alkuperäistä stereota mukaan)
    void set (double az, double el, double dist, double rotHz, double wander01, double width01)
    {
        az0 = az; el0 = el; d0 = dist; rot = rotHz; wander = std::clamp (wander01, 0.0, 1.0); width = std::clamp (width01, 0.0, 1.0);
    }
    void process (float& l, float& r)
    {
        rotPh += rot / fs; rotPh -= std::floor (rotPh);
        if (++cnt >= 64)
        {
            cnt = 0;
            // vaeltelu: hidas satunnaiskävely (mehiläinen pään ympärillä)
            wx += 0.02 * (rng.bi() - 0.02 * wx); wy += 0.02 * (rng.bi() - 0.02 * wy);
            wx = std::clamp (wx, -1.0, 1.0); wy = std::clamp (wy, -1.0, 1.0);
            const double az=az0 + 360.0 * rotPh + wander * 120.0 * wx, el=el0 + wander * 40.0 * wy, dist=d0 * (1.0 + 0.5 * wander * wx * wy);
            location = {float(az),float(el),float(dist)};
            src.setPosition (az, el, dist);
        }
        const float m = 0.5f * (l + r), sd = 0.5f * (l - r);
        float bl, br;
        src.process (m, bl, br);
        l = bl + (float) width * sd; r = br - (float) width * sd;
    }

private:
    double fs = 48000, az0 = 0, el0 = 0, d0 = 1.5, rot = 0, wander = 0, width = 0, rotPh = 0, wx = 0, wy = 0;
    int cnt = 0;
    BinauralSource src;
    rv::Rng rng;
};

// ===================================================================================================
// Kiertorata
// ===================================================================================================
class Kiertorata
{
public:
    std::array<float,12> location {}; // right, forward, up in metres
    static constexpr int kMax = 4;
    void prepare (double sampleRate)
    {
        fs = sampleRate;
        dly.allocate ((int) (2.5 * fs) + 16);
        for (auto& b : body) { b.bin.prepare (fs); b.lp = 0; b.dSm = -1; }
        ph = 0; cnt = 0;
    }
    void reset() { dly.clear(); for (auto& b : body) { b.bin.reset(); b.lp = 0; b.dSm = -1; } }
    // kappaleita 1..4, kierrosaika s (yksi kierros), säde m (iso-akselin puolikas), eksentrisyys 0..0.95,
    // kallistus ° (radan taso: 0 = vaakataso, 90 = pystyssä), Doppler 0..1 (0 = ei sävelmuutosta, 1 = luonnollinen, >1 liioiteltu), hajonta 0..1
    void set (int bodies, double periodSec, double radiusM, double ecc, double inclDeg, double doppler, double spread01)
    {
        n = std::clamp (bodies, 1, kMax); period = std::clamp (periodSec, 0.05, 120.0); a = std::clamp (radiusM, 0.5, 60.0);
        e = std::clamp (ecc, 0.0, 0.95); incl = inclDeg * od::kPi / 180.0; dop = std::clamp (doppler, 0.0, 4.0); spread = std::clamp (spread01, 0.0, 1.0);
    }
    void setPhase (double p) { extPh = p; } // ulkoinen vaihe 0..1 (tahdistus), < 0 = vapaa

    void process (float& l, float& r)
    {
        if (extPh >= 0) ph = extPh;
        else { ph += 1.0 / (period * fs); ph -= std::floor (ph); }
        const float x = 0.5f * (l + r);
        dly.push (x);
        if (++cnt >= 16) { cnt = 0; geometry(); }
        double ol = 0, orr = 0;
        for (int i = 0; i < n; ++i)
        {
            auto& b = body[(size_t) i];
            // viive liukuu pehmeästi -> Doppler
            b.dSm += 0.02 * (b.dTarget - b.dSm);
            float s = dly.getf (std::max (2.0, b.dSm));
            s *= (float) b.gain;
            float bl, br;
            b.bin.process (s, bl, br);
            ol += bl; orr += br;
        }
        const double norm = 1.0 / std::sqrt ((double) n);
        l = (float) (ol * norm); r = (float) (orr * norm);
    }

private:
    void geometry()
    {
        const double b = a * std::sqrt (1.0 - e * e);
        for (int i = 0; i < n; ++i)
        {
            auto& bd = body[(size_t) i];
            double M = 2.0 * od::kPi * (ph + (double) i / n);
            // Keplerin yhtälö E − e sin E = M (Newton)
            double E = M;
            for (int it = 0; it < 6; ++it) E -= (E - e * std::sin (E) - M) / (1.0 - e * std::cos (E));
            // kuulija polttopisteessä
            double px = a * (std::cos (E) - e), py = b * std::sin (E);
            // radan suunta kappaleittain (hajonta kääntää ratoja)
            const double rotA = spread * 2.0 * od::kPi * i / n;
            const double x = px * std::cos (rotA) - py * std::sin (rotA);
            const double y = px * std::sin (rotA) + py * std::cos (rotA);
            const double z = y * std::sin (incl), yh = y * std::cos (incl);
            location[3*i]=float(x); location[3*i+1]=float(yh); location[3*i+2]=float(z);
            const double dist = std::sqrt (x * x + yh * yh + z * z) + 0.3;
            const double az = std::atan2 (x, yh) * 180.0 / od::kPi;          // x = oikealle, yh = eteen
            const double el = std::atan2 (z, std::sqrt (x * x + yh * yh)) * 180.0 / od::kPi;
            const double c = 343.0 / std::max (0.001, dop);
            bd.dTarget = dop > 0.001 ? std::min ((double) dly.size() - 8, dist / c * fs + 2.0) : 2.0;
            if (bd.dSm < 0) bd.dSm = bd.dTarget;
            bd.gain = std::min (3.0, a / dist) * 0.7;
            bd.bin.setPosition (az, el, std::max (0.5, dist * 0.3));
        }
    }
    struct Body { BinauralSource bin; double dTarget = 2, dSm = -1, gain = 1, lp = 0; };
    double fs = 48000, period = 4, a = 6, e = 0.5, incl = 0, dop = 1, spread = 0.5, ph = 0, extPh = -1;
    int n = 2, cnt = 0;
    rv::Delay dly;
    std::array<Body, kMax> body;
};

// ===================================================================================================
// Pakkovire: MIDI-sävelet virittävät resonaattoripankin
// ===================================================================================================
class Pakkovire
{
public:
    static constexpr int kVoices = 6, kHarm = 12;
    void prepare (double sampleRate)
    {
        fs = sampleRate; agcA = 1.0 - std::exp (-1.0 / (0.3 * fs)); eIn = eOut = 0; gAgc = 10;
        for (auto& v : voice) { v.note = -1; v.amp = 0; v.target = 0; v.f = 220; v.fT = 220; for (auto& z : v.z) z = {}; }
        stamp = 0;
    }
    void reset() { for (auto& v : voice) { for (auto& z : v.z) z = {}; } }
    // q 0..1 (kapeus), yläsäveliä 1..12, kirkkaus -1..1, liuku s, release s, mix 0..1, mono (legato) vai poly
    void set (double q01, int harmonics, double bright, double glideSec, double releaseSec, double mix01, bool mono01)
    {
        q = 2.0 + 400.0 * std::pow (std::clamp (q01, 0.0, 1.0), 2.0);
        nh = std::clamp (harmonics, 1, kHarm); tilt = std::clamp (bright, -1.0, 1.0);
        glA = 1.0 - std::exp (-1.0 / (std::max (0.0005, glideSec) * fs));
        relK = std::exp (-1.0 / (std::max (0.01, releaseSec) * fs));
        mix = std::clamp (mix01, 0.0, 1.0); mono = mono01;
    }
    // drooni: kun yhtään säveltä ei pidetä, soi tämä (MIDI-numero, < 0 = ei droonia)
    void setDrone (int midiNote) { drone = midiNote; }
    void noteOn (int note)
    {
        const double f = 440.0 * std::pow (2.0, (note - 69) / 12.0);
        if (mono)
        {
            auto& v = voice[0];
            const bool legato = v.target > 0.5;
            v.note = note; v.fT = f; if (! legato || glA >= 0.999) v.f = f; v.target = 1; v.stamp = ++stamp;
            held.push_back (note);
            return;
        }
        // vapaa tai vanhin
        int best = 0; uint32_t oldest = UINT32_MAX;
        for (int i = 0; i < kVoices; ++i)
        {
            if (voice[(size_t) i].note == note) { best = i; break; }
            if (voice[(size_t) i].target < 0.5 && voice[(size_t) i].amp < 0.001) { best = i; oldest = 0; break; }
            if (voice[(size_t) i].stamp < oldest) { oldest = voice[(size_t) i].stamp; best = i; }
        }
        auto& v = voice[(size_t) best];
        v.note = note; v.f = v.fT = f; v.target = 1; v.stamp = ++stamp;
    }
    void noteOff (int note)
    {
        if (mono)
        {
            held.erase (std::remove (held.begin(), held.end(), note), held.end());
            auto& v = voice[0];
            if (! held.empty()) { v.note = held.back(); v.fT = 440.0 * std::pow (2.0, (v.note - 69) / 12.0); }
            else if (v.note == note) v.target = 0;
            return;
        }
        for (auto& v : voice) if (v.note == note) v.target = 0;
    }

    void process (float& l, float& r)
    {
        const float il = l, ir = r;
        // drooni, jos mikään ei soi
        bool any = false; for (auto& v : voice) any = any || v.target > 0.5;
        if (! any && drone >= 0 && droneVoice < 0) { noteOn (drone); droneVoice = drone; }
        if (any && droneVoice >= 0 && voice[0].note != droneVoice) { droneVoice = -1; }
        if (drone < 0 && droneVoice >= 0) { noteOff (droneVoice); droneVoice = -1; }
        double ol = 0, orr = 0;
        for (auto& v : voice)
        {
            if (v.target < 0.5 && v.amp < 1e-4) continue;
            v.amp = v.target > 0.5 ? v.amp + 0.002 * (1.0 - v.amp) : v.amp * relK;
            v.f += glA * (v.fT - v.f);
            if (++v.cc >= 32 || v.cc < 0) { v.cc = 0; coeffs (v); }
            double sl = 0, sr = 0;
            for (int h = 0; h < nh; ++h)
            {
                auto& z = v.z[(size_t) h];
                if (z.g <= 0) continue;
                sl += z.w * tick (z, 0, il);
                sr += z.w * tick (z, 1, ir);
            }
            ol += v.amp * sl; orr += v.amp * sr;
        }
        // automaattinen taso: märkä seuraa tulon voimakkuutta (kapeat resonaattorit päästävät vähän läpi)
        const double xi = 0.5 * (std::abs (il) + std::abs (ir)), xo = 0.5 * (std::abs (ol) + std::abs (orr));
        eIn += agcA * (xi - eIn); eOut += agcA * (xo - eOut);
        const double gt = std::clamp (eIn / (eOut + 1e-9), 0.5, 2000.0);
        gAgc += 0.0005 * (gt - gAgc);
        const double mk = gAgc * 0.8;
        l = (float) ((1.0 - mix) * il + mix * std::tanh (ol * mk));
        r = (float) ((1.0 - mix) * ir + mix * std::tanh (orr * mk));
    }

private:
    struct Res { double g = 0, k = 0, a1 = 0, a2 = 0, a3 = 0, w = 0, s[2][2] {}; };
    struct Voice { int note = -1, cc = -1; double amp = 0, target = 0, f = 220, fT = 220; uint32_t stamp = 0; std::array<Res, kHarm> z {}; };
    double tick (Res& z, int c, double x)
    {
        double& s1 = z.s[c][0]; double& s2 = z.s[c][1];
        const double v3 = x - s2, v1 = z.a1 * s1 + z.a2 * v3, v2 = s2 + z.a2 * s1 + z.a3 * v3;
        s1 = 2 * v1 - s1; s2 = 2 * v2 - s2;
        return z.k * v1; // kaistanpäästö, huippuvahvistus 1
    }
    void coeffs (Voice& v)
    {
        double wsum = 0;
        for (int h = 0; h < nh; ++h)
        {
            auto& z = v.z[(size_t) h];
            const double f = v.f * (h + 1);
            if (f > 0.45 * fs) { z.g = 0; continue; }
            z.g = std::tan (od::kPi * f / fs);
            z.k = 1.0 / q;
            z.a1 = 1 / (1 + z.g * (z.g + z.k)); z.a2 = z.g * z.a1; z.a3 = z.g * z.a2;
            z.w = std::pow (h + 1.0, -1.0 + tilt);
            wsum += z.w;
        }
        for (int h = 0; h < nh; ++h) v.z[(size_t) h].w /= std::max (1e-9, wsum) / 1.5;
    }
    double fs = 48000, q = 60, tilt = 0, glA = 1, relK = 0.999, mix = 1, eIn = 0, eOut = 0, gAgc = 10, agcA = 0.0005;
    int nh = 8, drone = -1, droneVoice = -1;
    bool mono = false;
    uint32_t stamp = 0;
    std::array<Voice, kVoices> voice {};
    std::vector<int> held;
};

// ===================================================================================================
// Muotoilija: piirrettävä waveshaper
// ===================================================================================================
class Muotoilija
{
public:
    static constexpr int kPts = 9, kTab = 2048;
    enum Over { Leikkaa = 0, Taita, Kierra };

    Muotoilija()
    {
        for (int c = 0; c < 2; ++c) for (int i = 0; i < kPts; ++i) pts[c][(size_t) i] = -1.0f + 2.0f * i / (kPts - 1);
        build();
    }
    void prepare (double sampleRate) { fs = sampleRate; for (auto& o : os) o.reset(); dcl = dcr = 0; tl = tr = 0; setTone (1.0); }
    void reset() { for (auto& o : os) o.reset(); dcl = dcr = 0; }
    // käyrä 0/1, piste 0..8 (x = -1, -0.75 … 1), y -1..1
    void setPoint (int curve, int i, float y) { if (pts[curve & 1][(size_t) std::clamp (i, 0, kPts - 1)] != y) { pts[curve & 1][(size_t) std::clamp (i, 0, kPts - 1)] = y; dirty = true; } }
    // morph 0..1, drive dB 0..36, bias -1..1, ylitys, symmetrinen (käyttää vain oikeaa puolta peilattuna)
    void set (double morph01, double driveDb, double biasV, int over, bool symmetric)
    {
        if (morph01 != morph || symmetric != sym) dirty = true;
        morph = std::clamp (morph01, 0.0, 1.0); drive = std::pow (10.0, std::clamp (driveDb, -12.0, 48.0) / 20.0);
        bias = std::clamp (biasV, -1.0, 1.0); ovr = std::clamp (over, 0, 2); sym = symmetric;
    }
    void setTone (double t01) { toneA = od::onePoleA (800.0 * std::pow (25.0, std::clamp (t01, 0.0, 1.0)), fs); }
    void process (float& l, float& r)
    {
        if (dirty) build();
        l = (float) one (l, 0, dcl, tl);
        r = (float) one (r, 1, dcr, tr);
    }
    // käyrän arvo (UI:n piirtoon)
    float curveAt (float x) const { return lookup (x); }
    // 8x-ylinäytteistys (ennen 5.12.2026: 2x): kova leikkaus, taitto ja kierto (epäjatkuva) laskostuivat pahasti
    static constexpr int latency() { return kh::OversamplerX<8>::latency(); }

private:
    double shape (double x) const
    {
        x = x * drive + bias * 0.5;
        if (ovr == Taita) { x = std::fmod (x + 1.0, 4.0); if (x < 0) x += 4.0; x = x < 2.0 ? x - 1.0 : 3.0 - x; }
        else if (ovr == Kierra) { x = std::fmod (x + 1.0, 2.0); if (x < 0) x += 2.0; x -= 1.0; }
        else x = std::clamp (x, -1.0, 1.0);
        return lookup ((float) x);
    }
    float lookup (float x) const
    {
        const float u = (std::clamp (x, -1.0f, 1.0f) + 1.0f) * 0.5f * (kTab - 1);
        const int i = std::min ((int) u, kTab - 2);
        const float t = u - i;
        return tab[(size_t) i] * (1 - t) + tab[(size_t) i + 1] * t;
    }
    double one (double x, int c, double& dc, double& tn)
    {
        double y = os[c].process (x, [this] (double v) { return shape (v); });
        dc += 0.0005 * (y - dc);
        y -= dc;
        tn += toneA * (y - tn);
        return tn;
    }
    void build()
    {
        dirty = false;
        std::array<float, kPts> p {};
        for (int i = 0; i < kPts; ++i) p[(size_t) i] = (float) ((1.0 - morph) * pts[0][(size_t) i] + morph * pts[1][(size_t) i]);
        if (sym) for (int i = 0; i < kPts / 2; ++i) p[(size_t) i] = -p[(size_t) (kPts - 1 - i)];
        if (sym) p[kPts / 2] = 0;
        // Catmull–Rom pisteiden läpi (sallii heilahdukset ja taitokset)
        for (int t = 0; t < kTab; ++t)
        {
            const double x = (double) t / (kTab - 1) * (kPts - 1);
            const int i = std::min ((int) x, kPts - 2);
            const double u = x - i;
            const double p0 = p[(size_t) std::max (0, i - 1)], p1 = p[(size_t) i], p2 = p[(size_t) i + 1], p3 = p[(size_t) std::min (kPts - 1, i + 2)];
            const double y = 0.5 * ((2 * p1) + (-p0 + p2) * u + (2 * p0 - 5 * p1 + 4 * p2 - p3) * u * u + (-p0 + 3 * p1 - 3 * p2 + p3) * u * u * u);
            tab[(size_t) t] = (float) std::clamp (y, -1.5, 1.5);
        }
    }
    double fs = 48000, morph = 0, drive = 1, bias = 0, dcl = 0, dcr = 0, tl = 0, tr = 0, toneA = 1;
    int ovr = 0;
    bool sym = false, dirty = true;
    std::array<std::array<float, kPts>, 2> pts {};
    std::array<float, kTab> tab {};
    kh::OversamplerX<8> os[2];
};
} // namespace kfx
