// Classics.h — tunnettujen ja persoonallisten analogisuotimien mallit (ei JUCEa, C++17).
//
//   MoogLadder     Moog-transistoriporras, Huovilaisen epälineaarinen malli: 24 dB/okt, tanh
//                  jokaisessa asteessa, puolen näytteen takaisinkytkentä, basso ohenee resolla
//   SemSvf         Oberheim SEM: 12 dB tilamuuttuja, jatkuva LP → lovi → HP, pehmeä, ei kirku
//   Korg35         Korg MS-20: Sallen–Key, rajoitin takaisinkytkennässä, LP ja HP. Kaksi versiota
//                  (setVariant): Korg35 (vanhempi: pehmeä, kohisee) ja OTA (uudempi: kovempi resonanssi,
//                  rosoinen purske, kun resonanssi osuu mataliin harmonisiin). Viritetty äänitteestä
//   Ir3109         Roland IR3109 (Jupiter-8, Juno-106): OTA-porras, tanh erotuksesta, osittainen
//                  bassokompensaatio: silkkinen, basso säilyy paremmin kuin Moogissa
//   MrgLpfA        MRG Synthesizers MRG LPF/a (AS3320): "18 dB + 6 dB", yksi napa kauempana; ei
//                  bassokompensaatiota, tuloaste kyllästyy nopeasti (GAIN): hapan. Mitattu demovideosta
//   Polivoks       Polivoks (1982): operaatiovahvistinintegraattorit, joiden nopeus on rajallinen
//                  (slew) ja jotka törmäävät käyttöjännitteeseen: resonanssi rämisee ja ryskää
//   Wasp           EDP Wasp: CMOS-invertterit (CD4069) integraattoreina, epäsymmetrinen
//                  siirtokäyrä: hapan, ohut, surisevan ilkeä
//   SteinerParker  Steiner-Parker Synthacon: diodit resonanssisilmukassa, takaisinkytkentä voi
//                  ylittää ykkösen: aggressiivinen, kirkuva itseoskillointi
//   Vcs3           EMS VCS3: kytketty diodiporras, ohut (AC-kytketty lähtö), huojuva ja epävakaa,
//                  itseoskilloi siniä
//   ZPlane         E-mu Z-plane -henkinen (digitaalinen): seitsemän osan muodot, perussäädöt
//                  (morph, taajuus, transform), sisäinen saturaatio; 23 mallia, uusissa XY
//   SergeVcfq      Serge Variable Q VCF: kaistanpäästöpainotteinen, Q hyvin korkealle, pingattava
//
// Yhteiset ominaisuudet ("aito analoginen"):
//   * jokaisella instanssilla oma komponenttihajonta (siemen): napojen virityserot ±% ja
//     hidas lämpöajelehtiminen; Analogisuus 0 = ideaalinen, 1 = vanha laite
//   * epälineaarisuudet ovat piirin omissa kohdissa (asteet, takaisinkytkentä, kiskot),
//     ei pelkkää säröä perään
//   * pieni kohinapohja, jotta itseoskillointi käynnistyy kuten oikeassa laitteessa
//   * 2x ylinäytteistys, viive latency() (31 näytettä)
//   * process(x, fmOkt): cutoffin ääninopeuksinen modulaatio oktaaveina (audio-FM)
//
// Rajapinta kaikille: prepare(fs, siemen), reset(), setCutoff(Hz), setResonance(0..1),
// setDrive(0..1), setMode(int), setAnalog(0..1), process(x, fmOkt = 0).
// ClassicFilter kokoaa kaikki yhteen tyyppivalitsimen taakse. EnvFollower = Mu-Tron-henkinen
// verhonseuraaja, joka antaa cutoffin siirron oktaaveina.
#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include "KhFilters.h"
#if defined (__SSE2__) || defined (_M_X64) || defined (_M_AMD64)
 #include <emmintrin.h>
 #define KH_PAIR_SSE2 1
#endif

namespace kh
{
namespace an
{
// Kaksi lukua rinnakkain (vasen, oikea). x64: SSE2, joka on aina käytössä. Muualla kaksi tavallista laskua.
// Laskut pyöristyvät kuten double, joten pari antaa saman tuloksen kuin kaksi erillistä laskua.
struct Pair
{
#if KH_PAIR_SSE2
    __m128d v;
    Pair() : v (_mm_setzero_pd()) {}
    Pair (double x) : v (_mm_set1_pd (x)) {}
    Pair (double a, double b) : v (_mm_set_pd (b, a)) {}
    Pair (__m128d x) : v (x) {}
    void store (double& a, double& b) const { _mm_storel_pd (&a, v); _mm_storeh_pd (&b, v); }
    friend Pair operator+ (Pair a, Pair b) { return _mm_add_pd (a.v, b.v); }
    friend Pair operator- (Pair a, Pair b) { return _mm_sub_pd (a.v, b.v); }
    friend Pair operator* (Pair a, Pair b) { return _mm_mul_pd (a.v, b.v); }
    friend Pair operator/ (Pair a, Pair b) { return _mm_div_pd (a.v, b.v); }
#else
    double l = 0, h = 0;
    Pair() = default;
    Pair (double x) : l (x), h (x) {}
    Pair (double a, double b) : l (a), h (b) {}
    void store (double& a, double& b) const { a = l; b = h; }
    friend Pair operator+ (Pair a, Pair b) { return { a.l + b.l, a.h + b.h }; }
    friend Pair operator- (Pair a, Pair b) { return { a.l - b.l, a.h - b.h }; }
    friend Pair operator* (Pair a, Pair b) { return { a.l * b.l, a.h * b.h }; }
    friend Pair operator/ (Pair a, Pair b) { return { a.l / b.l, a.h / b.h }; }
#endif
};
inline double sqrtOf (double x) { return std::sqrt (x); }
// tanhF (w) / w
inline double tanhOver (double w)
{
    const double w2 = w * w;
    return w2 < 9.0 ? (27.0 + w2) / (27.0 + 9.0 * w2) : 1.0 / std::abs (w);
}
#if KH_PAIR_SSE2
inline Pair sqrtOf (Pair x) { return _mm_sqrt_pd (x.v); }
inline Pair tanhOver (Pair w)
{
    const Pair w2 = w * w;
    const __m128d in = _mm_cmplt_pd (w2.v, _mm_set1_pd (9.0));
    const auto pick = [in] (Pair a, Pair b) { return Pair (_mm_or_pd (_mm_and_pd (in, a.v), _mm_andnot_pd (in, b.v))); };
    const Pair mag = _mm_andnot_pd (_mm_set1_pd (-0.0), w.v);
    return pick (27.0 + w2, 1.0) / pick (27.0 + 9.0 * w2, mag);
}
#else
inline Pair sqrtOf (Pair x) { return { std::sqrt (x.l), std::sqrt (x.h) }; }
inline Pair tanhOver (Pair w) { return { tanhOver (w.l), tanhOver (w.h) }; }
#endif
// nopea tanh (Padé), rajattu ±1:een
inline double tanhF (double x)
{
    if (x > 3.0) return 1.0;
    if (x < -3.0) return -1.0;
    const double x2 = x * x;
    return x * (27.0 + x2) / (27.0 + 9.0 * x2);
}
// diodipari: pehmeä polvi kynnyksen kohdalla
inline double diode (double x, double th = 0.6) { return th * tanhF (x / th); }
// käyttöjännitekisko: lähes lineaarinen ja jyrkkä polvi
// (neljäs juuri kahtena neliöjuurena: sama tulos kuin pow (x, 0.25), mutta paljon halvempi)
template <class T>
inline T railT (T x, double r)
{
    const T u = x / r;
    return r * u / sqrtOf (sqrtOf (1.0 + u * u * u * u));
}
inline double rail (double x, double r = 1.3) { return railT (x, r); }

// Komponenttihajonta ja lämpöajelehtiminen
struct Analog
{
    uint32_t s = 1;
    double amount = 0.5;
    std::array<double, 4> mis { 1, 1, 1, 1 };   // napakohtaiset viritys-kertoimet
    double misRaw[4] {};
    double drift = 0, driftT = 0;
    int driftN = 0;
    double rnd() { s ^= s << 13; s ^= s >> 17; s ^= s << 5; return (double) (s >> 8) * (2.0 / 16777216.0) - 1.0; }
    void init (uint32_t seed)
    {
        s = seed * 2654435761u + 0x9E3779B9u; if (s == 0) s = 1;
        for (auto& m : misRaw) m = rnd();
        drift = driftT = 0; driftN = 0;
        setAmount (amount);
    }
    void setAmount (double a)
    {
        amount = std::clamp (a, 0.0, 1.0);
        for (int i = 0; i < 4; ++i) mis[(size_t) i] = 1.0 + 0.03 * amount * misRaw[i];   // ±3 %
    }
    // kutsu kerran näytettä kohti; palauttaa cutoffin kertoimen (± ~0,6 % täysillä)
    double tick (double fs, double extra = 1.0)
    {
        if (--driftN <= 0) { driftT = rnd(); driftN = (int) (fs * (0.3 + 0.6 * (rnd() * 0.5 + 0.5))); }
        drift += (driftT - drift) * (1.5 / fs);
        return 1.0 + 0.006 * amount * extra * drift;
    }
    double noise() { return 1.0e-5 * rnd(); }
};

// TPT-yksinapainen (Zavalishin)
struct Tpt1
{
    double z = 0, G = 0.5;
    void set (double g) { G = g / (1.0 + g); }
    double lp (double x) { const double v = (x - z) * G; const double y = v + z; z = y + v; return y; }
    double hp (double x) { return x - lp (x); }
};

inline double gOf (double fc, double fs) { return std::tan (kPi * std::clamp (fc, 5.0, 0.45 * fs) / fs); }
} // namespace an

// Yhteinen runko: 2x ylinäytteistys, analogisuus, FM
template <class Derived>
class ClassicBase
{
public:
    void prepare (double sampleRate, uint32_t seed = 1)
    {
        fs = sampleRate; fs2 = osf * sampleRate;
        an.init (seed);
        self().coreReset();
        up.reset(); dn.reset(); up4.reset(); dn4.reset(); hold4 = 0; dc.prepare (fs);
    }
    void reset() { self().coreReset(); up.reset(); dn.reset(); up4.reset(); dn4.reset(); hold4 = 0; }
    // Ylinäytteistys: 2 (oletus useimmilla) tai 4. Neljä on tarkoitettu suotimille, joiden epälineaarisuus on jyrkkä
    // (VCS3 ja Polivoks käyttävät sitä oletuksena), tai laatutilaksi: ytimen kuorma kaksinkertaistuu.
    // Kutsu ennen prepare()-kutsua tai sen jälkeen; tila nollataan.
    void setOversampling (int factor)
    {
        const int f = factor >= 4 ? 4 : 2;
        if (f == osf) return;
        osf = f; fs2 = osf * fs; reset();
    }
    int oversampling() const { return osf; }
    void setCutoff (double hz) { cutoff = hz; }
    void setResonance (double r) { res = std::clamp (r, 0.0, 1.0); }
    void setDrive (double d) { drive = std::clamp (d, 0.0, 1.0); }
    void setMode (int m) { mode = m; }
    void setAnalog (double a) { an.setAmount (a); }
    // viive näytteinä: 31 (2x) tai 37 (4x: toinen aste 5,5 + puolen näytteen tasaus)
    int latency() const { return Oversampler2x::latency() + (osf == 4 ? (OversamplerStage2::latency() + 1) / 2 : 0); }

    float process (float x, double fmOct = 0.0)
    {
        double a, b;
        up.upsample (x, a, b);
        if (osf == 2)
        {
            const double ya = self().tick (a + an.noise(), fmOct);
            const double yb = self().tick (b + an.noise(), fmOct);
            return (float) dc.process (dn.downsample (ya, yb));
        }
        double p, q;
        // (tick-kutsut erillisinä lauseina: argumenttien laskentajärjestys ei ole määrätty)
        up4.upsample (a, p, q);
        const double t0 = self().tick (p + an.noise(), fmOct);
        const double t1 = self().tick (q + an.noise(), fmOct);
        const double ra = dn4.downsample (t0, t1);
        up4.upsample (b, p, q);
        const double t2 = self().tick (p + an.noise(), fmOct);
        const double t3 = self().tick (q + an.noise(), fmOct);
        const double rb = dn4.downsample (t2, t3);
        // yhden 2x-näytteen lisäviive, jotta kokonaisviive on kokonaisluku peruskellossa
        const double ya = hold4, yb = ra; hold4 = rb;
        return (float) dc.process (dn.downsample (ya, yb));
    }

protected:
    double fs = 48000, fs2 = 96000, cutoff = 1000, res = 0.2, drive = 0.0;
    int mode = 0;
    an::Analog an;
    Oversampler2x up, dn;
    OversamplerStage2 up4, dn4;
    double hold4 = 0;
    int osf = 2;
    DcBlock dc;
    double fcNow (double fmOct, double driftExtra = 1.0)
    {
        double f = cutoff * an.tick (fs2, driftExtra);
        if (fmOct != 0.0) f *= std::exp2 (std::clamp (fmOct, -8.0, 8.0));
        return std::clamp (f, 10.0, 0.45 * fs2);
    }
private:
    Derived& self() { return static_cast<Derived&> (*this); }
};

// ---------------------------------------------------------------------------
// Moog-porras (Huovilainen 2004/2006): neljä epälineaarista astetta + puolen näytteen viive
class MoogLadder : public ClassicBase<MoogLadder>
{
public:
    void coreReset() { st.fill (0); stT.fill (0); dl.fill (0); }
    double tick (double x, double fmOct)
    {
        const double fc = fcNow (fmOct);
        const double f = fc / fs2;                           // normalisoitu (oma tila jo 2x)
        const double f2 = f * f, f3 = f2 * f;
        const double fcr = 1.8730 * f3 + 0.4955 * f2 - 0.6490 * f + 0.9988;
        const double acr = -3.9364 * f2 + 1.8409 * f + 0.9968;
        const double vt = 0.6 + 2.5 * drive;                 // "lämpöjännite": isompi = enemmän särmää
        const double tune = (1.0 - std::exp (-2.0 * kPi * f * fcr)) / vt;
        const double r4 = 4.0 * (res * 1.06) * acr;
        const double in = x * (1.0 + 0.5 * drive) - r4 * dl[5];
        st[0] = dl[0] + tune * an.mis[0] * (an::tanhF (in * vt) - stT[0]);
        dl[0] = st[0];
        for (int k = 1; k < 4; ++k)
        {
            stT[(size_t) k - 1] = an::tanhF (st[(size_t) k - 1] * vt);
            const double nxt = (k != 3) ? stT[(size_t) k] : an::tanhF (dl[(size_t) k] * vt);
            st[(size_t) k] = dl[(size_t) k] + tune * an.mis[(size_t) k] * (stT[(size_t) k - 1] - nxt);
            dl[(size_t) k] = st[(size_t) k];
        }
        dl[5] = (st[3] + dl[4]) * 0.5;
        dl[4] = st[3];
        return dl[5] * (1.0 + 0.6 * res) / (1.0 + 0.4 * drive);
    }
private:
    std::array<double, 4> st {}, stT {};
    std::array<double, 6> dl {};
};

// ---------------------------------------------------------------------------
// Oberheim SEM: TPT-tilamuuttuja, OTA-integraattorit saturoituvat pehmeästi.
// setMode: 0..100 = LP → lovi → HP (prosentteina), 200 = BP
class SemSvf : public ClassicBase<SemSvf>
{
public:
    void coreReset() { s1 = s2 = 0; }
    void setMorph (double m) { morph = std::clamp (m, 0.0, 1.0); }
    double tick (double x, double fmOct)
    {
        const double g = an::gOf (fcNow (fmOct), fs2) * an.mis[0];
        const double k = 2.0 - 1.93 * res;                   // SEM ei itseoskilloi
        const double in = x * (1.0 + 2.0 * drive);
        const double hp = (in - (k + g) * s1 - s2) / (1.0 + k * g + g * g);
        double bp = g * hp + s1;
        s1 = g * hp + bp;
        const double lp = g * bp + s2;
        s2 = g * bp + lp;
        // integraattorien pehmeä saturaatio
        s1 = 2.2 * an::tanhF (s1 / 2.2);
        s2 = 2.2 * an::tanhF (s2 / 2.2);
        double y;
        if (mode == 200) y = bp * k;
        else { const double m = mode >= 0 && mode <= 100 ? mode / 100.0 : morph; y = lp * (1.0 - m) + hp * m; }
        return y / (1.0 + 1.2 * drive);
    }
private:
    double s1 = 0, s2 = 0, morph = 0;
};

// ---------------------------------------------------------------------------
// Korg MS-20: Sallen–Key-alipäästö, jonka resonanssin rajoitin on TAKAISINKYTKENNÄSSÄ (ei signaalitiellä).
// setMode: 0 = LP, 1 = HP. setVariant: 0 = Korg35 (vanhempi), 1 = OTA (uudempi, LM13600).
//
// Viritetty 4.12.2026 äänitteestä, jossa samat nuotit soivat vuorotellen kummallakin suotimella (saha 65 Hz,
// cutoff-pyyhkäisy verholla). Mitattua, sahan huippu = 1 (perussävel 0 dB):
//   * resonanssi pysyy, vaikka tulo on kova: signaalitie on lineaarinen, vain takaisinkytkentä rajoittuu.
//     Vanha malli leikkasi myös signaalin, jolloin resonanssi katosi kokonaan nimellistasolla (tulo 1).
//   * pieni resonoiva harmoninen vahvistuu jopa +20 dB (K35) / +24 dB (OTA); iso rajoittuu: resonanssin taso
//     kyllästyy noin +5 dB:iin (K35, pehmeä diodipari, lähes siniä) ja +10 dB:iin (OTA).
//   * OTA rajoittaa kovalla ja epäsymmetrisellä polvella: kun resonanssi osuu mataliin harmonisiin, syntyy
//     koko spektrin rosoinen purske (parilliset ja parittomat); K35 pysyy puhtaana.
//   * K35 kohisee noin 8 dB enemmän (lähdön kohina, Analogisuus säätää; 0 = ei kohinaa).
// Rakenne: y1 = LP(u), y2 = LP(y1), u = x + k * raja (y1 - y2)  ->  H = 1 / (s^2 + (2 - k) s + 1), k = 2 itseoskilloi.
// Viiveetön silmukka ratkaistaan Newtonilla (yksi tuntematon: b = y1 - y2). Ylipäästö (mode 1) on Pirkle-rakenne.
class Korg35 : public ClassicBase<Korg35>
{
public:
    void setVariant (int v) { ota = v != 0; }
    void coreReset() { a1 = {}; a2 = {}; a3 = {}; z1 = z2 = 0; }
    double tick (double x, double fmOct)
    {
        const double g = an::gOf (fcNow (fmOct), fs2);
        const double G = g / (1.0 + g);
        const double in = x * (1.0 + 3.0 * drive);
        if (mode == 1)
        {
            const double K = 0.01 + 2.05 * res;
            a1.set (g * an.mis[0]); a2.set (g * an.mis[1]); a3.set (g * an.mis[2]);
            const double y1 = a1.hp (in);
            const double S35 = (-G / (1.0 + g)) * a2.z + (1.0 / (1.0 + g)) * a3.z;
            const double alpha = 1.0 / (1.0 - K * G + K * G * G);
            double u = alpha * (y1 + S35);
            double y = K * u;
            y = an::diode (y, 0.9);
            a3.lp (a2.hp (y));
            y /= K;
            return y / (1.0 + 1.5 * drive);
        }
        // --- alipäästö
        if (res != kRes) { kRes = res; kPow = std::pow (res, 0.6); }
        const double k = (ota ? 2.3 : 2.2) * kPow;
        const double g1 = g * an.mis[0], g2 = g * an.mis[1];
        const double G1 = g1 / (1.0 + g1), G2 = g2 / (1.0 + g2);
        // y1 = G1 u + (1 - G1) z1;  y2 = G2 y1 + (1 - G2) z2;  b = y1 - y2 = al u + be
        const double al = (1.0 - G2) * G1, be = (1.0 - G2) * ((1.0 - G1) * z1 - z2);
        const double c = al * in + be;
        double b = c + al * k * lim (bPrev);
        for (int it = 0; it < 3; ++it)
        {
            double d; const double f = limD (b, d);
            b -= (b - al * k * f - c) / (1.0 - al * k * d);
        }
        bPrev = b;
        const double u = in + k * lim (b);
        // asteet: puskurivahvistimien kiskot tulevat vastaan vasta kovalla DRIVElla
        double y1 = G1 * u + (1.0 - G1) * z1; z1 = 2.0 * y1 - z1;
        y1 = an::rail (y1, 4.0);
        double y2 = G2 * y1 + (1.0 - G2) * z2; z2 = 2.0 * y2 - z2;
        z1 = std::clamp (z1, -12.0, 12.0); z2 = std::clamp (z2, -12.0, 12.0);
        if (ota)
        {
            // OTA-version lähtöaste leikkaa, kun resonanssi ja signaali yhdessä ylittävät sen (sahan huippu 1 mahtuu
            // puhtaana): tästä tulee rosoinen purske, kun resonanssi osuu mataliin harmonisiin. Epäsymmetrinen.
            const double hi = 1.6, lo = 2.0, th = y2 >= 0.0 ? hi : lo, v = y2 / th, v2 = v * v, v8 = v2 * v2 * v2 * v2;
            y2 = y2 / std::sqrt (std::sqrt (std::sqrt (1.0 + v8)));
        }
        y2 += (ota ? 1.3e-3 : 3.2e-3) * an.amount * an.rnd();   // lähdön kohina (K35 kohisee enemmän)
        return y2 / (1.0 + 1.5 * drive);
    }
private:
    // takaisinkytkennän rajoitin: pehmeä (tanh), jotta itseoskillointi pysyy vireessä. K35 rajoittaa aikaisemmin;
    // OTA päästää resonanssin kovemmaksi, ja sen rosoisuus syntyy lähtöasteen leikkauksesta (tick).
    double lim (double b) const { double d; return limD (b, d); }
    double limD (double b, double& d) const
    {
        const double th = ota ? 2.4 : 1.1, t = std::tanh (b / th);
        d = 1.0 - t * t;
        return th * t;
    }
    an::Tpt1 a1, a2, a3;
    double z1 = 0, z2 = 0, bPrev = 0, kRes = -1, kPow = 0;   // kRes, kPow: resonanssin käyrä lasketaan vain muutoksesta
    bool ota = false;
};

// ---------------------------------------------------------------------------
// Roland IR3109: neljä OTA-astetta (tanh erotuksesta), tulon OTA, osittainen passband-kompensointi.
//
// Versio 2 (5.12.2026): viiveetön rakenne. Vanha versio laski asteet eksplisiittisesti ja takaisinkytkennässä oli
// näytteen viive, joten cutoffin noustessa resonanssi heikkeni (reso 0,9: +25 dB 300 Hz:ssä, +4 dB 8 kHz:ssä),
// viritys karkasi (8 kHz soi 9 kHz:ssä) ja itseoskillointi loppui 6 kHz:n yläpuolella. Nyt:
//   * asteet ovat puolisuunnikassäännöllä (TPT), ja jokaisen asteen tanh ratkaistaan implisiittisesti (yksi Newton-askel lineaarisesta arvauksesta)
//   * resonanssisilmukka ratkaistaan ilman viivettä: lähtö ennustetaan lineaarisilla asteilla ja tulon OTA Newtonilla
//   * epälineaarisuudet, tasot ja resonanssin käyrä ovat samat kuin ennen, joten matalilla cutoffeilla ääni on sama
class Ir3109 : public ClassicBase<Ir3109>
{
public:
    void coreReset() { z.fill (0); yPrev = 0; }
    double tick (double x, double fmOct)
    {
        const double g0 = an::gOf (fcNow (fmOct), fs2);
        const double vt = 0.8 + 2.0 * drive;
        const double k = 4.7 * res * 1.04;
        double g[4], G[4];
        for (int i = 0; i < 4; ++i) { g[i] = g0 * an.mis[(size_t) i]; G[i] = g[i] / (1.0 + g[i]); }
        // lineaarinen ennuste: y4 = Gam u + S
        const double Gam = G[0] * G[1] * G[2] * G[3];
        const double S = G[3] * (G[2] * (G[1] * (1.0 - G[0]) * z[0] + (1.0 - G[1]) * z[1]) + (1.0 - G[2]) * z[2]) + (1.0 - G[3]) * z[3];
        const double in = x * (1.0 + res * 1.04);
        double y = yPrev;
        for (int it = 0; it < 2; ++it)
        {
            const double t = an::tanhF ((in - k * y) * 0.8);
            y -= (y - Gam * t / 0.8 - S) / (1.0 + Gam * k * (1.0 - t * t));
        }
        yPrev = y;
        double u = an::tanhF ((in - k * y) * 0.8) / 0.8;     // tulon OTA
        for (int i = 0; i < 4; ++i)
        {
            // aste: o = z + g T(u - o), T(v) = tanh(v vt) / vt; alkuarvaus lineaarisesta asteesta
            const double zi = z[(size_t) i];
            double o = G[i] * u + (1.0 - G[i]) * zi;
            {
                const double t = an::tanhF ((u - o) * vt);
                o -= (o - zi - g[i] * t / vt) / (1.0 + g[i] * (1.0 - t * t));
            }
            z[(size_t) i] = 2.0 * o - zi;
            u = o;
        }
        return u / (1.0 + 0.3 * drive);
    }
private:
    std::array<double, 4> z {};
    double yPrev = 0;
};

// ---------------------------------------------------------------------------
// MRG Synthesizers MRG LPF/a: AS3320 (CEM3320-klooni), "18 dB + 6 dB": kolme napaa samassa kohdassa ja neljäs
// siirretty kauemmas. Ilman resonanssia polvi on loivempi kuin 24 dB:n portaassa, ja resonanssi tarvitsee enemmän
// takaisinkytkentää ja soi napojen yläpuolella. GAIN-säädin (setDrive) ajaa tuloasteen kyllästymään nopeasti.
//
// Mitattu 5.12.2026 demovideon äänestä (saha-bassolinja, 3 min 45 s; ei erillisiä testisignaaleja, joten luvut ovat
// sovituksia nuotti kerrallaan, virhe noin 1 dB):
//   * lähde on saha (harmoniset 1/n); malli H = G / (1 + k G), G = 1 / ((1+s)^3 (1+s/a)) sopii ~1,1 dB:n tarkkuudella
//   * resonanssia ei kompensoida: tulon taso pysyy samana (-26 dB), kun k nousee 0 -> 3,6, eli päästökaista laskee
//     1 / (1 + k) (mitattu kokonaistaso -9 dB, kun resonanssi nostettiin). Basso siis ohenee resonanssilla matalalla GAINilla
//   * kovalla GAINilla lähtötaso lukittuu: RMS on resonanssin kanssa noin 3,5 dB ja ilman sitä noin 7 dB puhtaan sahan
//     yläpuolella, ja päästökaistan lasku kutistuu noin 13 dB:stä noin 4 dB:iin: tuloaste kyllästyy, jolloin
//     takaisinkytkentä ei enää pysty vähentämään signaalia. Resonanssi kuuluu yhä mutta loivempana
//   * kyllästys on epäsymmetrinen (toinen puoli tasoittuu aiemmin): parillisia harmonisia
//   * EI mitattavissa äänitteestä: neljännen navan etäisyys a. Sovitusvirhe on sama a = 1..30 (ero < 0,1 dB). Heikko
//     vihje a = 1,5..2: sillä cutoff ja tulon taso pysyvät samoina, kun resonanssi nostetaan koskematta cutoffiin.
//     Valittu a = 2 (oktaavi). Jos piirikaavio löytyy, vaihda kFar
// Rakenne: neljä TPT-astetta, viiveetön silmukka; ainoa epälineaarisuus on tuloasteessa (tulo - k * lähtö), ratkaistaan
// Newtonilla (yksi tuntematon: lähtö). setCutoff = resonanssin taajuus (navat ovat 1 / 1,183 siitä), joten
// itseoskillointi soi cutoffin kohdalla.
class MrgLpfA : public ClassicBase<MrgLpfA>
{
public:
    static constexpr double kFar = 2.0;      // neljännen navan suhde kolmeen muuhun
    static constexpr double kRing = 1.183;   // resonanssin taajuus / napataajuus, kun kFar = 2 (3 atan w + atan w/2 = pi)
    static constexpr double kCrit = 4.32;    // itseoskilloinnin raja, kun kFar = 2
    void coreReset() { z.fill (0); yPrev = 0; }
    double tick (double x, double fmOct)
    {
        const double fp = fcNow (fmOct) / kRing;
        // kaksi tania neljän sijaan: kaukaisen navan g saadaan kaksinkertaisen kulman kaavasta, kun se mahtuu alle 0,45 fs
        const double g0 = an::gOf (fp, fs2);
        const double gF = fp * kFar < 0.40 * fs2 ? 2.0 * g0 / (1.0 - g0 * g0) : an::gOf (fp * kFar, fs2);
        double G[4];
        for (int i = 0; i < 4; ++i)
        {
            const double g = (i == 3 ? gF : g0) * an.mis[(size_t) i];
            G[i] = g / (1.0 + g);
        }
        // y4 = Gam u + S
        const double Gam = G[0] * G[1] * G[2] * G[3];
        const double S = G[3] * (G[2] * (G[1] * (1.0 - G[0]) * z[0] + (1.0 - G[1]) * z[1]) + (1.0 - G[2]) * z[2]) + (1.0 - G[3]) * z[3];
        const double k = kCrit * 1.07 * res;                 // itseoskilloi noin 0,93:sta ylöspäin
        if (drive != gDrive) { gDrive = drive; gIn = std::exp2 (3.2 * drive); }
        const double in = x * gIn;                           // GAIN: jopa +19 dB, kyllästyy nopeasti
        double y = yPrev;
        for (int it = 0; it < 2; ++it)
        {
            double d; const double u = sat (in - k * y, d);
            y -= (y - Gam * u - S) / (1.0 + Gam * k * d);
        }
        yPrev = y;
        double d; double v = sat (in - k * y, d);
        for (int i = 0; i < 4; ++i)
        {
            const double o = G[i] * v + (1.0 - G[i]) * z[(size_t) i];
            z[(size_t) i] = 2.0 * o - z[(size_t) i];
            v = o;
        }
        return v / (1.0 + 0.9 * drive);
    }
private:
    // tuloaste: epäsymmetrinen pehmeä kyllästys (kulmakerroin 1 nollassa molemmin puolin); sahan huippu 1 mahtuu lähes puhtaana
    static double sat (double v, double& d)
    {
        const double th = v >= 0.0 ? 1.6 : 2.2, t = std::tanh (v / th);
        d = 1.0 - t * t;
        return th * t;
    }
    std::array<double, 4> z {};
    double yPrev = 0, gDrive = -1, gIn = 1;
};

// ---------------------------------------------------------------------------
// Polivoks, Wasp ja Steiner-Parker, versio 2 (5.12.2026): TPT-tilamuuttujasuodin (Zavalishin). Vanhat versiot olivat
// Chamberlin-rakenteita (eksplisiittinen, 4x sisäisesti): viritys valui ylhäällä (Wasp: 10 kHz soi 7,4 kHz:ssä),
// resonanssia piti rajoittaa vakauden takia, ja Polivoksin kova nopeusrajoitus laskostui pahasti. Nyt hp ratkaistaan
// viiveettä, joten cutoff osuu koko alueella, ja epälineaarisuudet ovat samoissa kohdissa kuin ennen (integraattorien
// tuloissa, tiloissa ja takaisinkytkennässä), joten luonne ja tasot ovat matalilla cutoffeilla ennallaan.

// Polivoks: operaatiovahvistinintegraattorit, joiden nopeus on rajallinen (slew) ja jotka törmäävät kiskoihin.
// setMode: 0 = LP, 1 = BP
class Polivoks : public ClassicBase<Polivoks>
{
public:
    Polivoks() { osf = 4; }   // nopeusrajoitus on jyrkkä epälineaarisuus silmukassa: 4x oletuksena
    void coreReset() { s1 = s2 = 0; }
    double tick (double x, double fmOct)
    {
        const double g = an::gOf (fcNow (fmOct), fs2);
        const double g1 = g * an.mis[0], g2 = g * an.mis[1];
        // negatiivinen = kasvava värähtely. Itseoskilloinnin taso vakautetaan (vaimennus kääntyy positiiviseksi, kun
        // kaistanpäästön tila ylittää ~0,35), jolloin taso ja sen mukana viritys eivät riipu cutoffista
        double k = 2.0 - 2.1 * res;
        if (k < 0.0) k *= 1.0 - 8.0 * s1 * s1;
        // K140UD12-henkinen nopeusrajoitus: integraattorin suurin muutos näytettä kohti. Pehmeä polvi (ei kova
        // leikkaus kuten ennen), jolloin räminä säilyy mutta laskostuu vähemmän
        const double slew = kPi * 2600.0 / (1.0 + 2.5 * drive) / fs2;
        const double in = x * (1.0 + 2.5 * drive);
        // (Kokeiltu 5.12.2026: rajoituksen implisiittinen ratkaisu Newtonilla ei parantanut laskostumista, kaksinkertaisti
        // kuorman ja huononsi itseoskilloinnin viritystä ylhäällä, joten rajoitus tehdään lineaarisen ratkaisun jälkeen.)
        const double hp = (in - (k + g1) * s1 - s2) / (1.0 + k * g1 + g1 * g2);
        const double v1 = an::rail (g1 * hp, slew);
        const double bp = v1 + s1;
        s1 = an::rail (bp + v1, 1.25);
        const double v2 = an::rail (g2 * bp, slew);
        const double lp = v2 + s2;
        s2 = an::rail (lp + v2, 1.25);
        return (mode == 1 ? bp : lp) / (1.0 + 1.2 * drive);
    }
private:
    double s1 = 0, s2 = 0;
};

// ---------------------------------------------------------------------------
// EDP Wasp: CMOS-invertterien epäsymmetrinen siirtokäyrä integraattorien tuloissa.
// setMode: 0 = LP, 1 = BP, 2 = HP, 3 = lovi
class Wasp : public ClassicBase<Wasp>
{
public:
    void coreReset() { s1 = s2 = 0; }
    static double cmos (double v)
    {
        // jyrkkä keskikohta, pehmeät ja epäsymmetriset kiskot (CD4069 lineaarisessa käytössä):
        // positiivinen puoli taittuu loivemmin ja korkeammalle kuin negatiivinen
        return v >= 0.0 ? an::tanhF (1.3 * v) / 1.3 : an::tanhF (2.1 * v) / 1.75;
    }
    static double cmosD (double v, double& d)
    {
        if (v >= 0.0) { const double t = an::tanhF (1.3 * v); d = 1.0 - t * t; return t / 1.3; }
        const double t = an::tanhF (2.1 * v); d = 1.2 * (1.0 - t * t); return t / 1.75;
    }
    double tick (double x, double fmOct)
    {
        const double g = an::gOf (fcNow (fmOct), fs2);
        const double g1 = g * an.mis[0], g2 = g * an.mis[1];
        // itseoskilloinnin taso vakautetaan kuten Polivoksissa (ennen taso kasvoi cutoffin mukana 0,30 -> 0,95 ja
        // sävel jäi sitä mukaa alle: 10 kHz soi 7,4 kHz:ssä)
        double k = std::max (-0.12, 2.0 - 2.12 * res);
        if (k < 0.0) k *= 1.0 - 5.5 * s1 * s1;
        const double in = x * (1.0 + 3.0 * drive);
        // CMOS-käyrät ovat silmukan sisällä: ratkaistaan implisiittisesti (Newton, tuntematon v1)
        double hp = (in - (k + g1) * s1 - s2) / (1.0 + k * g1 + g1 * g2);
        double v1 = g1 * cmos (hp), bp = 0, lp = 0, v2 = 0;
        for (int it = 0; it < 2; ++it)
        {
            double d1, d2;
            bp = s1 + v1;
            v2 = g2 * cmosD (bp, d2);
            lp = s2 + v2;
            hp = in - k * bp - lp;
            const double r1 = g1 * cmosD (hp, d1);
            v1 -= (v1 - r1) / (1.0 + d1 * g1 * (k + d2 * g2));
        }
        bp = s1 + v1; v2 = g2 * cmos (bp); lp = s2 + v2; hp = in - k * bp - lp;
        s1 = an::rail (bp + v1, 1.6);
        s2 = an::rail (lp + v2, 1.6);
        double out;
        switch (mode)
        {
            case 1: out = bp; break;
            case 2: out = hp; break;
            case 3: out = hp + lp; break;
            default: out = lp; break;
        }
        return out / (1.0 + 1.5 * drive);
    }
private:
    double s1 = 0, s2 = 0;
};

// ---------------------------------------------------------------------------
// Steiner-Parker: diodit resonanssisilmukassa, takaisinkytkentä yli ykkösen.
// setMode: 0 = LP, 1 = BP, 2 = HP
class SteinerParker : public ClassicBase<SteinerParker>
{
public:
    void coreReset() { s1 = s2 = 0; }
    double tick (double x, double fmOct)
    {
        const double g = an::gOf (fcNow (fmOct), fs2);
        const double g1 = g * an.mis[0], g2 = g * an.mis[1];
        // vaimennus kulkee diodien läpi: iso värähtely vaimenee suhteessa vähemmän. Diodin vahvistus arvioidaan
        // kaistanpäästön tilasta (viiveetön ratkaisu tarvitsee lineaarisen kertoimen)
        const double a = std::abs (s1);
        const double k = (2.0 - 2.35 * res) * (a > 1.0e-6 ? an::diode (a, 0.55) / a : 1.0);   // reso yli 0,85: kirkuu
        const double in = x * (1.0 + 3.0 * drive);
        const double hp = (in - (k + g1) * s1 - s2) / (1.0 + k * g1 + g1 * g2);
        const double v1 = g1 * hp;
        const double bp = v1 + s1;
        s1 = an::rail (bp + v1, 1.4);
        const double v2 = g2 * bp;
        const double lp = v2 + s2;
        s2 = an::rail (lp + v2, 1.4);
        return (mode == 1 ? bp : mode == 2 ? hp : lp) / (1.0 + 1.5 * drive);
    }
private:
    double s1 = 0, s2 = 0;
};

// ---------------------------------------------------------------------------
// EMS VCS3: kytketty diodiporras, AC-kytketty ohut lähtö, tavallista suurempi ajelehtiminen.
//
// Versio 2 (5.12.2026). Vanha versio laski portaan eksplisiittisesti kahdeksankertaisella kellolla (kirjaston raskain
// suodin, 4 %), ja viritys oli paikattu kokeellisilla kertoimilla (8 kHz soi silti 8,9 kHz:ssä). Nyt:
//   * porras ratkaistaan implisiittisesti (puolisuunnikassääntö) 2x-kellossa: yhtälöryhmä on kolmidiagonaalinen, joten
//     ratkaisu on halpa (Thomasin algoritmi), ja resonanssin takaisinkytkentä ratkeaa samalla ilman viivettä
//   * diodien epälineaarisuus: jokaisen haaran johtavuus = tanh(v) / v edellisen näytteen jännitteestä (sekanttilinearisointi),
//     eli epälineaarisuudet ovat samoissa kohdissa kuin ennen
//   * viritys ja itseoskilloinnin raja tulevat portaan siirtofunktiosta (kRing, kCrit); ainoa kokeellinen korjaus on
//     itseoskilloinnin kyllästymisestä johtuva hidastuminen
//   * laskostuminen kovalla tulolla on äärimmäisessä testissä noin 3 dB vanhaa heikompi (2x vs. 8x), kuorma puolet
class Vcs3 : public ClassicBase<Vcs3>
{
public:
    Vcs3() { osf = 4; }       // kyllästyvät diodihaarat: 4x oletuksena
    static constexpr double kRing = 0.72648;   // resonanssin kulmataajuus / asteen kulmataajuus (vaihe -180 astetta)
    static constexpr double kCrit = 22.105;    // itseoskilloinnin raja
    static constexpr int kPasses = 2;           // kaksi kierrosta riittää (kolmas ei muuta tulosta mitattavasti)
    void coreReset() { z.fill (0); a.fill (1.0); acZ = 0; gLeft = 0; }
    double tick (double x, double fmOct)
    {
        double y;
        solve (x, stepG (fmOct), std::array<double, 4> (an.mis), z, a, acZ, y);
        return y;
    }

    // Stereopari samalla kertaa. Tulos on sama kuin kahdella process-kutsulla, kun reso, drive, kello ja ylinäytteistys
    // ovat kanavilla samat (cutoff, toleranssit ja ryömintä saavat olla eri). Muuten kanavat ajetaan erikseen.
    static void processPair (Vcs3& l, Vcs3& r, float xl, float xr, float& yl, float& yr, double fmOct = 0.0)
    {
        if (l.osf != 4 || r.osf != 4 || l.res != r.res || l.drive != r.drive || l.fs != r.fs)
        {
            yl = l.process (xl, fmOct);
            yr = r.process (xr, fmOct);
            return;
        }
        double la, lb, ra, rb, lp[4], rp[4];
        l.up.upsample (xl, la, lb);
        r.up.upsample (xr, ra, rb);
        l.up4.upsample (la, lp[0], lp[1]); l.up4.upsample (lb, lp[2], lp[3]);
        r.up4.upsample (ra, rp[0], rp[1]); r.up4.upsample (rb, rp[2], rp[3]);

        std::array<an::Pair, 4> z2, a2, mis2;
        for (size_t i = 0; i < 4; ++i)
        {
            z2[i] = { l.z[i], r.z[i] };
            a2[i] = { l.a[i], r.a[i] };
            mis2[i] = { l.an.mis[i], r.an.mis[i] };
        }
        an::Pair ac2 (l.acZ, r.acZ);
        for (int i = 0; i < 4; ++i)
        {
            // kohina ennen ryömintää, kuten process():ssa (sama satunnaislukujen järjestys)
            const double xL = lp[i] + l.an.noise(), gL = l.stepG (fmOct);
            const double xR = rp[i] + r.an.noise(), gR = r.stepG (fmOct);
            an::Pair y;
            l.solve (an::Pair (xL, xR), an::Pair (gL, gR), mis2, z2, a2, ac2, y);
            y.store (lp[i], rp[i]);
        }
        for (size_t i = 0; i < 4; ++i) { z2[i].store (l.z[i], r.z[i]); a2[i].store (l.a[i], r.a[i]); }
        ac2.store (l.acZ, r.acZ);
        yl = l.finish (lp);
        yr = r.finish (rp);
    }
private:
    // Cutoffin kerroin lasketaan kerran peruskellon näytettä kohti: cutoff ja FM ovat sen ajan vakioita, ja ryömintä
    // liikkuu niin hitaasti, ettei ero kuulu. Ryömintä etenee silti joka kerralla.
    double stepG (double fmOct)
    {
        const double f = fcNow (fmOct, 4.0);
        if (--gLeft <= 0)
        {
            gLeft = osf;
            // itseoskilloidessa diodit kyllästyvät ja porras hidastuu (mitattu: -6 % täydellä resonanssilla, sama kaikilla
            // cutoffeilla): korjataan, jotta itseoskillointi soi cutoffin kohdalla
            const double tune = 1.0 + 0.7 * std::max (0.0, 1.095 * res - 1.0);
            gHeld = an::gOf (f * tune, fs2) / kRing;
        }
        return gHeld;
    }
    float finish (const double* t)
    {
        const double ra = dn4.downsample (t[0], t[1]);
        const double rb = dn4.downsample (t[2], t[3]);
        const double ya = hold4; hold4 = rb;
        return (float) dc.process (dn.downsample (ya, ra));
    }
    // T = double (yksi kanava) tai an::Pair (vasen ja oikea)
    template <class T>
    void solve (T x, T g, const std::array<T, 4>& mis, std::array<T, 4>& zs, std::array<T, 4>& as, T& ac, T& out) const
    {
        const double kfb = kCrit * 1.095 * res;              // yli kCritin: itseoskillointi (VCS3 tekee sen)
        const double vt = 1.2 + 2.0 * drive;
        const T in = x * (1.0 + 1.5 * drive) * (1.0 + 0.15 * kfb);   // osittainen bassokompensaatio
        // asteet kuormittavat toisiaan (kuten 303:ssa): y0' = g (c0 - c1), y1' = g/2 (c1 - c2), y2' = g/2 (c2 - c3), y3' = g/2 c3,
        // c_i = T(haaran jännite) ~ a_i * jännite
        const T h0 = g * mis[0], h1 = 0.5 * g * mis[1], h2 = 0.5 * g * mis[2], h3 = 0.5 * g * mis[3];
        T y[4];
        for (int pass = 0; pass < kPasses; ++pass)
        {
            // (I - A) y = z + q u, q = (h0 a0, 0, 0, 0): eliminointi alhaalta ylös, jolloin y0 ratkeaa ensin.
            // i0..i3 = lävistäjien käänteisluvut: yksi jakolasku riviä kohti
            const T i3 = 1.0 / (1.0 + h3 * as[3]);
            const T m2 = h2 * as[3] * i3;                    // rivi 2 += m2 * rivi 3
            const T i2 = 1.0 / (1.0 + h2 * (as[2] + as[3]) - m2 * h3 * as[3]), r2 = zs[2] + m2 * zs[3];
            const T m1 = h1 * as[2] * i2;
            const T i1 = 1.0 / (1.0 + h1 * (as[1] + as[2]) - m1 * h2 * as[2]), r1 = zs[1] + m1 * r2;
            const T m0 = h0 * as[1] * i1;
            const T i0 = 1.0 / (1.0 + h0 * (as[0] + as[1]) - m0 * h1 * as[1]), r0 = zs[0] + m0 * r1;
            // y0 = (r0 + h0 a0 u) i0, ja siitä alaspäin y_i = (r_i + ala_i * y_(i-1)) i_i: y3 = P + Q u
            const T e1 = h1 * as[1] * i1, e2 = h2 * as[2] * i2, e3 = h3 * as[3] * i3;
            const T P = zs[3] * i3 + e3 * (r2 * i2 + e2 * (r1 * i1 + e1 * r0 * i0));
            const T Q = e3 * e2 * e1 * h0 * as[0] * i0;
            const T u = in - kfb * (P + Q * in) / (1.0 + Q * kfb);   // viiveetön takaisinkytkentä
            y[0] = (r0 + h0 * as[0] * u) * i0;
            y[1] = r1 * i1 + e1 * y[0];
            y[2] = r2 * i2 + e2 * y[1];
            y[3] = zs[3] * i3 + e3 * y[2];
            // haarojen johtavuudet
            as[0] = an::tanhOver ((u - y[0]) * vt);
            as[1] = an::tanhOver ((y[0] - y[1]) * vt);
            as[2] = an::tanhOver ((y[1] - y[2]) * vt);
            as[3] = an::tanhOver ((y[2] - y[3]) * vt);
        }
        for (size_t i = 0; i < 4; ++i) { y[i] = an::railT (y[i], 2.5); zs[i] = 2.0 * y[i] - zs[i]; }
        // AC-kytketty lähtö (~90 Hz): VCS3:n ohut alapää
        ac = ac + (2.0 * kPi * 90.0 / fs2) * (y[3] - ac);
        out = (y[3] - 0.8 * ac) / (1.0 + 0.5 * drive);
    }
    std::array<double, 4> z {}, a { 1.0, 1.0, 1.0, 1.0 };
    double acZ = 0, gHeld = 0;
    int gLeft = 0;
};

// ---------------------------------------------------------------------------
// Serge VCFQ: kaistanpäästöpainotteinen TPT-SVF, Q hyvin korkealle, pingattava.
// setMode: 0 = BP, 1 = LP, 2 = HP, 3 = lovi
class SergeVcfq : public ClassicBase<SergeVcfq>
{
public:
    void coreReset() { s1 = s2 = 0; }
    // ping: isku suotimen tuloon (kuten Sergen gate-tulo), soi Q:n mukaan
    void ping (double amount) { pend += amount * 1.5 / std::sqrt (std::max (0.005, lastK)); }
    double tick (double x, double fmOct)
    {
        const double g = an::gOf (fcNow (fmOct), fs2) * an.mis[0];
        if (res != kRes) { kRes = res; kNow = 1.0 / (0.5 * std::pow (400.0, res)); }   // Q 0,5 .. 200
        const double k = kNow;
        lastK = k;
        // ping pehmennettynä (~1 ms), muuten isku napsahtaa laajakaistaisesti
        if (fs2 != paFs) { paFs = fs2; pa = 1.0 - std::exp (-2.0 * kPi * 700.0 / fs2); }
        const double pOut = pend * pa;
        pend -= pOut;
        const double in = x * (1.0 + 2.0 * drive) + pOut * 6.0;
        const double hp = (in - (k + g) * s1 - s2) / (1.0 + k * g + g * g);
        const double bp = g * hp + s1;
        s1 = g * hp + bp;
        const double lp = g * bp + s2;
        s2 = g * bp + lp;
        s1 = 3.0 * an::tanhF (s1 / 3.0);
        s2 = 3.0 * an::tanhF (s2 / 3.0);
        double y;
        switch (mode) { case 1: y = lp; break; case 2: y = hp; break; case 3: y = lp + hp; break; default: y = bp * std::sqrt (k); break; }
        return y / (1.0 + drive);
    }
private:
    double s1 = 0, s2 = 0, pend = 0, lastK = 1.0, kRes = -1, kNow = 1, paFs = 0, pa = 0;
};

// ---------------------------------------------------------------------------
// E-mu Z-plane -henkinen morphaava suodin (2x), versio 3.
// Seitsemän parametrista osaa (taajuus, Q, dB). Uudet mallit käyttävät myös setY(0..1).
//   morph      (setMorph 0..1)     muodosta A muotoon B (taajuus ja Q logaritmisesti)
//   taajuus    (setCutoff)         siirtää koko muotoa (1 kHz = muodon omat taajuudet); kun cutoffiksi
//                                  annetaan soitettu nuotti, "Harmoninen kampa" seuraa yläsäveliä
//   transform  (setResonance 0..1) piikkien ja lovien koko ja terävyys (E-mun Transform 2)
// Drive = osien väliin pehmeä saturaatio (E-mun sisäinen karheus). Kuutio valitaan setModella.
class ZPlane
{
public:
    static constexpr int kSections = 7;
    struct Peak { double f, q, db; };
    struct Frame { Peak p[kSections]; double lp; };
    struct Cube { const char* name; Frame a, b, c {}, d {}; };
    static constexpr int liftMode = 16;
    static constexpr Frame shape (std::array<double, 7> f, double q, std::array<double, 7> gain, double lp)
    {
        Frame r {};
        for (int i = 0; i < kSections; ++i) r.p[i] = { f[i], q, gain[i] };
        r.lp = lp;
        return r;
    }
    static constexpr Frame liftFrame (double y)
    {
        return shape ({90,180,360,720,1440,2880,5760}, 4 + 10*y, {12,12,12,12,12,12,12}, 13000);
    }
    static constexpr int numCubes() { return 30; }
    static const Cube& cube (int i)
    {
        static constexpr Peak F { 1000, 1, 0 };   // tasainen osa (ohi)
        static constexpr Cube c[numCubes()] = {
            { "Vokaali A-U", { { { 800, 6, 14 }, { 1150, 7, 10 }, { 2900, 8, 8 }, F, F, F, F }, 6000 },
                             { { { 330, 6, 14 }, { 700, 7, 10 }, { 2550, 8, 6 }, F, F, F, F }, 3500 } },
            { "Faasari", { { { 300, 4, -24 }, { 900, 4, -24 }, { 2700, 4, -24 }, F, F, F, F }, 16000 },
                         { { { 700, 4, -24 }, { 2100, 4, -24 }, { 6300, 4, -24 }, F, F, F, F }, 16000 } },
            { "Kampa-kello", { { { 400, 12, 14 }, { 800, 12, 12 }, { 1200, 12, 10 }, F, F, F, F }, 8000 },
                             { { { 400, 14, 14 }, { 1100, 14, 12 }, { 2650, 14, 10 }, F, F, F, F }, 8000 } },
            { "Puhelin-ilma", { { { 1000, 5, 16 }, { 300, 1, -14 }, { 3200, 1.2, -14 }, F, F, F, F }, 4000 },
                              { { { 120, 0.8, 4 }, { 3000, 0.8, 3 }, { 9000, 0.8, 8 }, F, F, F, F }, 18000 } },
            { "Lihava basso", { { { 80, 2.5, 12 }, { 700, 1, -12 }, { 2500, 2, 6 }, F, F, F, F }, 5000 },
                              { { { 300, 3, 15 }, { 1500, 2, -6 }, { 6000, 2, 10 }, F, F, F, F }, 12000 } },
            // --- v2: seitsemän osan muodot
            { "Vesipisara", { { { 300, 2, 10 }, { 900, 3, 6 }, { 2000, 2, 0 }, { 80, 4, 0 }, { 160, 4, 0 }, { 6000, 6, 0 }, { 10000, 6, 0 } }, 9000 },
                            { { { 320, 5, -18 }, { 2000, 9, 15 }, { 6000, 9, 14 }, { 80, 5, -18 }, { 160, 5, -18 }, { 10000, 9, 12 }, { 4000, 2, -6 } }, 18000 } },
            { "Metallikello", { { { 410, 16, 12 }, { 1130, 16, 11 }, { 1870, 16, 10 }, { 2710, 16, 9 }, { 3950, 16, 8 }, { 5300, 16, 7 }, { 7600, 16, 6 } }, 12000 },
                              { { { 520, 18, 12 }, { 1410, 18, 11 }, { 2600, 18, 10 }, { 3500, 18, 9 }, { 5900, 18, 8 }, { 8100, 18, 7 }, { 11000, 18, 6 } }, 16000 } },
            { "Dissonanssi", { { F, F, F, F, F, F, F }, 18000 },
                             { { { 1000, 12, 12 }, { 1059, 12, 12 }, { 1414, 12, 11 }, { 2120, 12, 10 }, { 2245, 12, 10 }, { 3000, 12, 9 }, { 4240, 12, 8 } }, 14000 } },
            { "Harmoninen kampa", { { { 1000, 10, 12 }, { 2000, 10, 12 }, { 3000, 10, 11 }, { 4000, 10, 11 }, { 5000, 10, 10 }, { 6000, 10, 10 }, { 7000, 10, 9 } }, 12000 },
                                  { { { 1000, 10, 12 }, { 3000, 10, 12 }, { 5000, 10, 11 }, { 7000, 10, 11 }, { 9000, 10, 10 }, { 11000, 10, 10 }, { 13000, 10, 9 } }, 16000 } },
            { "Partatera", { { { 90, 1.5, 6 }, { 700, 1, -15 }, { 2500, 14, 16 }, { 4000, 14, 14 }, { 6500, 14, 12 }, { 300, 2, -4 }, F }, 14000 },
                           { { { 90, 1.5, 4 }, { 400, 1, -15 }, { 1200, 18, 18 }, { 3000, 18, 16 }, { 5000, 18, 14 }, { 8000, 6, 6 }, F }, 16000 } },
            { "Radiokaaos", { { { 1200, 3, 18 }, { 200, 0.7, -24 }, { 5000, 0.7, -24 }, { 2400, 6, 8 }, { 700, 8, 6 }, F, F }, 4500 },
                            { { { 150, 1, 6 }, { 9000, 1.2, 8 }, { 2000, 3, -10 }, { 600, 2, 3 }, { 4500, 4, 5 }, F, F }, 18000 } },
            // 11–22. Alarivi A→B, ylärivi C→D. Taajuudet hertseinä, Q, dB, alipäästö.
            { "Kissan suu",
              shape ({310,650,990,1450,2200,3200,4600}, 3, {7,4,-9,3,-7,2,-7}, 2300),
              shape ({750,1420,2160,2750,3460,4400,6000}, 4, {9,8,-4,4,6,2,-3}, 8400),
              shape ({240,480,840,1200,1840,2600,3500}, 5, {10,6,-12,7,-6,5,-3}, 3300),
              shape ({900,1850,2600,3300,4200,6100,8300}, 6, {10,9,-7,8,7,5,3}, 12500) },
            { "Nenäontelo",
              shape ({300,550,850,1420,2100,3200,4600}, 2, {2,3,1,1,2,1,1}, 9500),
              shape ({280,510,900,1300,1880,2630,3750}, 5, {11,-18,8,-12,6,-9,5}, 5300),
              shape ({430,820,1100,1950,2470,3470,5400}, 3, {5,6,3,-4,4,2,3}, 12000),
              shape ({440,700,1190,1820,2400,3170,5200}, 8, {12,-22,10,-16,8,-14,5}, 8000) },
            { "Peltipurkki",
              shape ({560,940,1690,2440,3450,5300,7300}, 15, {11,12,10,9,10,7,6}, 13500),
              shape ({95,163,282,455,631,980,1370}, 12, {14,10,12,9,7,5,4}, 3600),
              shape ({480,1080,1520,2900,3900,6250,8800}, 6, {9,7,-9,14,6,-8,8}, 15500),
              shape ({81,185,304,378,820,1260,2170}, 5, {13,8,-11,11,8,-9,6}, 6200) },
            { "Ontto puu",
              shape ({390,721,1130,1900,2800,3800,5100}, 5, {8,9,-5,7,3,-6,2}, 5600),
              shape ({92,205,340,540,730,1150,1770}, 7, {12,10,-8,8,4,-7,3}, 2300),
              shape ({520,970,1350,2150,3130,4350,6120}, 9, {10,11,-7,9,5,-6,5}, 9300),
              shape ({132,285,510,833,1240,1680,2230}, 11, {12,9,-9,10,6,-6,4}, 4700) },
            { "Haamukuoro",
              shape ({310,341,780,843,2180,2880,4100}, 7, {9,7,8,6,-8,6,3}, 4100),
              shape ({690,742,1200,1260,1840,3090,3800}, 8, {10,7,9,6,-7,7,4}, 7000),
              shape ({280,390,1660,1910,2480,3350,5300}, 10, {7,10,6,9,-10,8,4}, 8300),
              shape ({530,810,2280,2500,3050,4130,6500}, 9, {8,10,8,9,-9,8,6}, 11000) },
            // Hississä X kiertää, Y määrää kaistojen välin ja terävyyden.
            { "Spektrihissi", liftFrame (0), liftFrame (0), liftFrame (1), liftFrame (1) },
            { "Särkyvä harmonia",
              shape ({220,440,660,880,1100,1320,1540}, 15, {10,10,10,10,9,9,9}, 5600),
              shape ({220,474,608,997,1021,1490,1960}, 16, {9,11,10,8,7,10,11}, 8500),
              shape ({220,660,1100,1540,1980,2420,2860}, 12, {9,11,10,9,9,9,8}, 7600),
              shape ({185,587,1350,1610,2350,3250,4510}, 18, {9,11,12,8,11,10,9}, 12000) },
            { "Sointupilvi",
              shape ({220,262,330,440,523,659,880}, 19, {10,11,11,9,8,9,8}, 3500),
              shape ({220,277,330,415,554,659,831}, 19, {10,11,11,9,8,9,8}, 4200),
              shape ({220,294,392,587,784,1175,1568}, 19, {10,11,11,9,8,9,8}, 6000),
              shape ({220,330,494,659,988,1319,1976}, 19, {10,11,11,9,8,9,8}, 7000) },
            { "Musta aukko",
              shape ({87,180,355,700,1410,2850,5700}, 5, {8,8,8,8,8,8,8}, 12500),
              shape ({700,700,700,700,700,700,700}, 6, {2,2,2,2,2,2,2}, 2100),
              shape ({160,290,630,1450,3070,5950,11300}, 8, {-9,-9,-9,-9,-9,-9,-9}, 15500),
              shape ({1450,1450,1450,1450,1450,1450,1450}, 4, {-4,-4,-4,-4,-4,-4,-4}, 8500) },
            { "Käänteinen vokaali",
              shape ({800,1150,2900,3600,4550,5900,7600}, 4, {-21,-16,-13,4,-6,3,-3}, 12500),
              shape ({330,700,2550,3250,4200,5100,6400}, 4, {-21,-16,-13,4,-6,3,-3}, 8200),
              shape ({480,1900,2580,3070,3940,5150,7200}, 6, {-22,-18,-16,5,-9,5,-6}, 14500),
              shape ({270,2350,3200,3880,4410,6200,8000}, 6, {-22,-18,-16,5,-9,5,-6}, 15500) },
            { "Ruostuminen",
              shape ({270,540,810,1080,1350,1620,1890}, 6, {7,6,6,5,5,4,4}, 6000),
              shape ({244,637,883,1209,1691,2750,3951}, 14, {9,-15,11,-13,11,-10,9}, 11200),
              shape ({390,780,1170,1560,1950,2340,2730}, 9, {9,7,7,6,6,5,5}, 7700),
              shape ({285,833,1503,2167,3290,5470,8710}, 18, {-17,12,-12,14,-13,12,11}, 16000) },
            { "Unikone",
              shape ({175,336,575,890,1640,2880,4550}, 1.4, {5,-8,7,-9,6,-7,4}, 4200),
              shape ({420,655,1030,1840,2710,4140,7870}, 2.2, {7,-12,8,-10,6,-6,5}, 9800),
              shape ({108,295,430,750,1420,1910,3150}, 3, {-7,8,-10,9,-8,6,-8}, 3100),
              shape ({266,770,1450,2100,3860,5630,9350}, 2, {-10,9,-10,8,-10,7,-6}, 13200) },
            { "Magneettinauha",
              shape ({85,170,380,820,2450,5300,9900}, .85, {2,0,-1,0,1,1,-1}, 15500),
              shape ({115,245,460,980,1750,3700,6900}, .95, {6,-3,2,-2,3,-4,-9}, 3900),
              shape ({130,275,620,1300,3100,5600,8100}, 2, {4,-2,1,-4,4,-5,-6}, 8900),
              shape ({175,330,580,1050,1820,2510,4800}, 2, {6,-7,4,-8,6,-13,-12}, 1950) },
            { "Kaksoiskurkku",
              shape ({340,490,810,1190,2400,2900,3900}, 5, {10,-3,9,-3,6,0,-6}, 5200),
              shape ({750,990,1320,1850,2860,3400,4250}, 5, {10,-3,9,-3,6,0,-6}, 6600),
              shape ({310,760,970,1650,2270,3340,4700}, 9, {12,10,-8,11,8,7,-8}, 6800),
              shape ({880,390,680,1190,3050,2480,4100}, 9, {12,10,-8,11,8,7,-8}, 7200) },
            { "Lasimalja",
              shape ({290,502,817,1340,1910,2630,3800}, 6, {9,-5,9,7,-4,5,4}, 6100),
              shape ({680,1150,1820,3180,4530,6100,8640}, 11, {8,-6,10,9,-5,8,6}, 12600),
              shape ({286,301,795,829,1900,2650,3830}, 19, {9,9,10,9,-7,9,7}, 8200),
              shape ({665,701,1790,1850,4430,6260,8840}, 24, {10,9,11,9,-8,10,9}, 16200) },
            { "Jää",
              shape ({105,211,335,520,1040,2060,4420}, 3, {7,4,-8,6,-9,-5,-6}, 2800),
              shape ({260,590,1120,2150,3800,5960,9120}, 9, {-6,6,-9,10,8,7,5}, 15100),
              shape ({121,184,460,705,1350,3070,5180}, 11, {9,-14,8,-14,10,-11,8}, 5200),
              shape ({420,940,1690,2610,4430,6760,10300}, 19, {-13,10,-16,13,-15,12,10}, 17000) },
            { "Putkiradio",
              shape ({65,125,225,475,940,1700,3600}, .8, {-8,-4,5,1,-3,3,-2}, 6200),
              shape ({95,185,360,660,1250,2200,3450}, .8, {-14,-10,-4,5,7,-4,-8}, 2300),
              shape ({72,140,270,480,810,1380,2640}, 1.4, {-12,-7,8,-6,6,-3,5}, 4200),
              shape ({120,250,450,780,1160,1520,2370}, 1.5, {-16,-13,-7,-4,11,-7,-12}, 1680) },
            { "Aavejouset",
              shape ({110,220,330,440,550,660,880}, 9, {5,9,6,8,5,6,4}, 7600),
              shape ({165,330,495,660,825,990,1320}, 9, {5,9,6,8,5,6,4}, 8700),
              shape ({110,220,330,440,550,660,880}, 15, {-12,11,-12,10,-12,9,9}, 4800),
              shape ({165,330,495,660,825,990,1320}, 15, {-12,11,-12,10,-12,9,9}, 5900) },
            { "Revontulet",
              shape ({185,360,620,1020,1740,3100,5300}, 2, {3,-7,8,-8,7,-6,5}, 9300),
              shape ({490,910,1560,2700,4600,7530,11400}, 3, {3,-7,8,-8,7,-6,5}, 15800),
              shape ({490,910,1560,2700,4600,7530,11400}, 5, {-6,9,-9,10,-9,10,-6}, 16500),
              shape ({185,360,620,1020,1740,3100,5300}, 5, {-6,9,-9,10,-9,10,-6}, 10500) }
        };
        return c[std::clamp (i, 0, numCubes() - 1)];
    }

    // Versio 2.1 (5.12.2026): ydin 2x-ylinäytteistettynä kuten muutkin (ennen peruskellossa, jolloin osien välinen
    // saturaatio ja lähdön pehmeä leikkaus laskostuivat: -31 dB korkealla sahalla). Viive 31 näytettä (ennen 0).
    void prepare (double sampleRate, uint32_t = 1) { fs = 2.0 * sampleRate; reset(); ctl = 0; }
    void reset() { for (auto& b : bq) b.reset(); lp.z = 0; osU.reset(); osD.reset(); }
    void setCutoff (double hz) { cutoff = hz; }
    void setResonance (double r) { res = std::clamp (r, 0.0, 1.0); }
    void setDrive (double d) { drive = std::clamp (d, 0.0, 1.0); }
    void setY (double y) { axisY = std::clamp (y, 0.0, 1.0); }
    void setMode (int c) { cubeIdx = std::clamp (c, 0, numCubes() - 1); }
    void setMorph (double m) { morph = std::clamp (m, 0.0, 1.0); }
    void setAnalog (double) {}
    static constexpr int latency() { return Oversampler2x::latency(); }

    float process (float x, double fmOct = 0.0)
    {
        if (--ctl <= 0 || fmOct != 0.0) { ctl = 16; update (fmOct); }
        double a, b;
        osU.upsample (x, a, b);
        const double ya = tick (a), yb = tick (b);
        return (float) osD.downsample (ya, yb);
    }

private:
    double tick (double x)
    {
        const double sat = 1.0 + 3.0 * drive;
        double y = x * (1.0 + 2.0 * drive);
        for (int i = 0; i < nActive; ++i)
        {
            y = bq[(size_t) i].tick (y);
            if (drive > 0.0) y = an::tanhF (y * sat * 0.5) / (sat * 0.5);   // osien välinen karheus
        }
        y = lp.lp (y);
        return 1.2 * an::tanhF (y / 1.2) / (1.0 + drive);
    }

    Oversampler2x osU, osD;
    struct Bq
    {
        double b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0, z1 = 0, z2 = 0;
        void reset() { z1 = z2 = 0; }
        double tick (double x) { const double y = b0 * x + z1; z1 = b1 * x - a1 * y + z2; z2 = b2 * x - a2 * y; return y; }
        void peak (double f, double q, double db, double fs)
        {
            const double A = std::pow (10.0, db / 40.0), w = 2 * kPi * std::clamp (f, 20.0, 0.45 * fs) / fs, al = std::sin (w) / (2 * q), c = std::cos (w);
            const double a0 = 1 + al / A;
            b0 = (1 + al * A) / a0; b1 = -2 * c / a0; b2 = (1 - al * A) / a0; a1 = -2 * c / a0; a2 = (1 - al / A) / a0;
        }
    };
    std::array<Bq, kSections> bq;
    an::Tpt1 lp;
    double fs = 48000, cutoff = 1000, res = 0.3, drive = 0, morph = 0;
    double axisY = 0;
    int cubeIdx = 0, ctl = 0, nActive = kSections;

    void update (double fmOct)
    {
        const auto& C = cube (cubeIdx);
        const double shift = std::log2 (std::max (20.0, cutoff) / 1000.0) + fmOct;
        const double qMul = 0.5 + 2.5 * res;
        const double dbMul = 0.6 + 0.8 * res;
        const bool xy = C.c.lp > 0;
        auto blend = [&] (double a, double b, double c, double d) {
            const double low = a * (1 - morph) + b * morph;
            return !xy || axisY == 0 ? low : low * (1 - axisY) + (c * (1 - morph) + d * morph) * axisY;
        };
        auto logBlend = [&] (double a, double b, double c, double d) {
            return blend (std::log2 (a), std::log2 (b), xy ? std::log2 (c) : 0, xy ? std::log2 (d) : 0);
        };
        int n = 0;
        for (int i = 0; i < kSections; ++i)
        {
            const auto& A = C.a.p[i]; const auto& B = C.b.p[i];
            const auto& U = C.c.p[i]; const auto& V = C.d.p[i];
            if (A.db == 0 && B.db == 0 && U.db == 0 && V.db == 0) continue;
            double f, db;
            const double q = std::exp2 (logBlend (A.q, B.q, U.q, V.q)) * qMul;
            if (cubeIdx == liftMode)
            {
                // Jokainen kaista kiertää itsenäisesti. Taajuuden palautus tapahtuu nollavahvistuksella.
                double t = (morph == 1 ? 0 : morph) + i / double (kSections);
                t -= std::floor (t);
                const double window = std::sin (kPi * t);
                f = 850 * std::exp2 ((t - .5) * (5 + 2 * axisY) + shift);
                db = A.db * dbMul * window * window;
            }
            else
            {
                f = std::exp2 (logBlend (A.f, B.f, U.f, V.f) + shift);
                db = blend (A.db, B.db, U.db, V.db) * dbMul;
            }
            // Nyquistin yli menevä osa vaimennetaan (ei ohiteta: osien järjestys ja tila pysyvät)
            const double fade = f > 0.4 * fs ? std::max (0.0, 1.0 - (f - 0.4 * fs) / (0.05 * fs)) : 1.0;
            bq[(size_t) n].peak (f, q, db * fade, fs);
            ++n;
        }
        if (n < nActive) for (int i = n; i < nActive; ++i) bq[(size_t) i].reset();
        nActive = n;
        const double lpf = std::exp2 (logBlend (C.a.lp, C.b.lp, C.c.lp, C.d.lp) + shift);
        lp.set (an::gOf (lpf, fs));
    }
};

// ---------------------------------------------------------------------------
// Mu-Tron-henkinen verhonseuraaja: tuloverho -> cutoffin siirto oktaaveina
class EnvFollower
{
public:
    void prepare (double sampleRate) { fs = sampleRate; env = 0; set (attackMs, releaseMs, sens, range); }
    // range: täysi verho siirtää cutoffia näin monta oktaavia (negatiivinen = alas, kuten Mu-Tronin Down)
    void set (double attMs, double relMs, double sensitivity, double rangeOct)
    {
        attackMs = attMs; releaseMs = relMs; sens = sensitivity; range = rangeOct;
        kA = 1.0 - std::exp (-1.0 / (std::max (0.1, attMs) * 0.001 * fs));
        kR = 1.0 - std::exp (-1.0 / (std::max (1.0, relMs) * 0.001 * fs));
        kS = 1.0 - std::exp (-2.0 * kPi * 25.0 / fs);
    }
    double process (double x)
    {
        const double a = std::abs (x) * (0.5 + 6.0 * sens);
        env += (a > env ? kA : kR) * (a - env);
        sm += kS * (env - sm);                               // aaltoilu pois (muuten cutoff värähtelisi ääninopeudella)
        return range * std::min (1.0, sm);
    }
    double level() const { return std::min (1.0, sm); }
private:
    double fs = 48000, env = 0, sm = 0, kS = 0.003, kA = 0.01, kR = 0.001, attackMs = 5, releaseMs = 150, sens = 0.5, range = 3.0;
};

// ---------------------------------------------------------------------------
// Kaikki klassikot yhden tyyppivalitsimen takana (järjestys pysyvä: uudet loppuun)
// cMs20 = MS-20:n vanhempi Korg35-suodin, cMs20Ota = uudempi OTA-suodin, cMrgLpfA = MRG LPF/a (lisätty loppuun: vanhat numerot pysyvät)
enum ClassicType { cMoog = 0, cSem, cMs20, cIr3109, cPolivoks, cWasp, cSteiner, cVcs3, cZPlane, cSerge, cMs20Ota, cMrgLpfA, cClassicCount };
inline const char* classicName (int t)
{
    static const char* n[] = { "Moog", "SEM", "MS-20", "IR3109", "Polivoks", "Wasp", "Steiner-Parker", "VCS3", "Z-plane", "Serge VCFQ", "MS-20 OTA", "MRG LPF/a" };
    return (t >= 0 && t < cClassicCount) ? n[t] : "?";
}

class ClassicFilter
{
public:
    void prepare (double fs, uint32_t seed = 1)
    {
        moog.prepare (fs, seed); sem.prepare (fs, seed); ms20.prepare (fs, seed); ir.prepare (fs, seed);
        pol.prepare (fs, seed); wasp.prepare (fs, seed); sp.prepare (fs, seed); vcs.prepare (fs, seed);
        zp.prepare (fs, seed); serge.prepare (fs, seed);
        ms20o.prepare (fs, seed); ms20o.setVariant (1);
        mrg.prepare (fs, seed);
    }
    void reset() { moog.reset(); sem.reset(); ms20.reset(); ir.reset(); pol.reset(); wasp.reset(); sp.reset(); vcs.reset(); zp.reset(); serge.reset(); ms20o.reset(); mrg.reset(); }
    void setType (int t) { if (t != type) { type = std::clamp (t, 0, (int) cClassicCount - 1); reset(); } }
    int getType() const { return type; }
    void setZPlaneY (double y) { zp.setY (y); }
    // kaikki asetukset kerralla; mode tulkitaan suodinkohtaisesti, morph = SEM:n LP-lovi-HP ja Z-planen morph
    void set (double cutoff, double res, double drive, int mode, double morph, double analog)
    {
        auto apply = [&] (auto& f) { f.setCutoff (cutoff); f.setResonance (res); f.setDrive (drive); f.setMode (mode); f.setAnalog (analog); };
        switch (type)
        {
            case cMoog: apply (moog); break;
            case cSem: apply (sem); sem.setMode (-1); sem.setMorph (morph); break;
            case cMs20: apply (ms20); break;
            case cIr3109: apply (ir); break;
            case cPolivoks: apply (pol); break;
            case cWasp: apply (wasp); break;
            case cSteiner: apply (sp); break;
            case cVcs3: apply (vcs); break;
            case cZPlane: apply (zp); zp.setMorph (morph); break;
            case cMs20Ota: apply (ms20o); break;
            case cMrgLpfA: apply (mrg); break;
            default: apply (serge); break;
        }
    }
    float process (float x, double fmOct = 0.0)
    {
        switch (type)
        {
            case cMoog: return moog.process (x, fmOct);
            case cSem: return sem.process (x, fmOct);
            case cMs20: return ms20.process (x, fmOct);
            case cIr3109: return ir.process (x, fmOct);
            case cPolivoks: return pol.process (x, fmOct);
            case cWasp: return wasp.process (x, fmOct);
            case cSteiner: return sp.process (x, fmOct);
            case cVcs3: return vcs.process (x, fmOct);
            case cZPlane: return zp.process (x, fmOct);
            case cMs20Ota: return ms20o.process (x, fmOct);
            case cMrgLpfA: return mrg.process (x, fmOct);
            default: return serge.process (x, fmOct);
        }
    }
    // Stereopari: VCS3 lasketaan molemmille kanaville samalla kertaa, muut kanava kerrallaan
    static void processPair (ClassicFilter& l, ClassicFilter& r, float xl, float xr, float& yl, float& yr, double fmOct = 0.0)
    {
        if (l.type == cVcs3 && r.type == cVcs3) { Vcs3::processPair (l.vcs, r.vcs, xl, xr, yl, yr, fmOct); return; }
        yl = l.process (xl, fmOct);
        yr = r.process (xr, fmOct);
    }
    // viive näytteinä: 31, paitsi 4x-ylinäytteistetyillä (VCS3 ja Polivoks oletuksena, kaikki laatutilassa) 37
    int latency() const
    {
        switch (type)
        {
            case cMoog: return moog.latency(); case cSem: return sem.latency(); case cMs20: return ms20.latency();
            case cIr3109: return ir.latency(); case cPolivoks: return pol.latency(); case cWasp: return wasp.latency();
            case cSteiner: return sp.latency(); case cVcs3: return vcs.latency(); case cZPlane: return ZPlane::latency();
            case cMs20Ota: return ms20o.latency(); case cMrgLpfA: return mrg.latency(); default: return serge.latency();
        }
    }
    // laatutila: kaikki analogimallit 4x-ylinäytteistettyinä (kuorma noin kaksinkertainen). false = oletukset
    // (2x, paitsi VCS3 ja Polivoks 4x). Z-plane on aina 2x.
    void setHq (bool hq)
    {
        const int f = hq ? 4 : 2;
        moog.setOversampling (f); sem.setOversampling (f); ms20.setOversampling (f); ir.setOversampling (f);
        wasp.setOversampling (f); sp.setOversampling (f); serge.setOversampling (f); ms20o.setOversampling (f); mrg.setOversampling (f);
        pol.setOversampling (4); vcs.setOversampling (4);
    }
    SergeVcfq& sergeFilter() { return serge; }

private:
    int type = cMoog;
    MoogLadder moog; SemSvf sem; Korg35 ms20; Ir3109 ir; Polivoks pol; Wasp wasp; SteinerParker sp; Vcs3 vcs; ZPlane zp; SergeVcfq serge; Korg35 ms20o; MrgLpfA mrg;
};
} // namespace kh
