#pragma once
// Kaistat.h — polymetrinen kaistasekvensseri, joka tietää, milloin soittajat kohtaavat (ei JUCEa, C++17), kseq.
//
// Soittajia on enintään kolme. Jokaisella on viisi kaistaa (isku, sävel, ääni, sävy, pituus), ja jokaisella kaistalla
// on oma pituutensa: 7 iskua ja 5 säveltä toistuvat yhdessä vasta 35 askeleen päästä.
//
// Kaikki on paikan funktiota: askel (p, t) antaa samalla tikillä aina saman vastauksen, myös satunnaisuuden osalta.
// Siksi sama kohta biisiä kuulostaa aina samalta, ja soiton voi aloittaa mistä vain. Jakso (cycle) alkaa alusta
// valitun tahtimäärän välein. Aika on tikkejä, 24 tikkiä neljäsosassa (1/32 = 3, 1/16-trioli = 4).
//
//   Kaistat k;  k.soittaja[0].isku ...           kuvio
//   k.tiheys / vaihe / villiys / pituusKerroin   makrot, ks. alla
//   Askel a; if (k.askel (p, t, a)) ...          alkaako tällä tikillä nuotti
//   k.soi (p, t)                                 onko soittajan nuotti päällä
//   Kohtaamiset m; m.tick (k, suhteet, n, t)     kohtaamisen portti, alku ja muisti (kertymä)
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>

namespace kseq
{
constexpr int kTikit = 24, kTahti = 96, kSoittajat = 3, kAskeleet = 16, kSidottu = 1 << 20;

struct Rivi { std::array<int8_t, kAskeleet> v {}; int n = 16; int at (long k) const { return v[(size_t) (((k % n) + n) % n)]; } };

struct Soittaja
{
    Rivi isku;      // 0 = tauko, 1 = hiljainen, 2 = tavallinen, 3 = aksentti
    Rivi savel;     // asteita soitetusta nuotista (-14 .. 14)
    Rivi aani;      // -1 = soittajan oma ääni, muuten äänilähteen numero (aaltosekvenssi)
    Rivi savy;      // -4 .. 4
    Rivi pituus;    // 0 = 1/4 askelta, 1 = 1/2, 2 = 1, 3 = 2, 4 = 4 askelta
    int jako = 6;   // askeleen pituus tikkeinä
    Rivi muoto;     // -4 .. 4: aaltomuodon siirto (aaltosekvenssi saman äänen sisällä)
    bool sidottu = false;   // nuotti kestää seuraavaan iskuun asti (ristihäivytettävät sekvenssit), pituus-rivi ohitetaan
};

struct Askel
{
    int aste = 0, aani = -1, savy = 0, voima = 2, pituus = 6, muoto = 0;   // pituus tikkeinä
    bool haamu = false;       // tiheysmakron lisäämä
    double vahvuus = 1;       // morfauksessa juuri saapuva tai lähtevä isku on hiljaisempi (0,45 .. 1)
    double arpa = 0, arpa2 = 0;   // 0..1, aina samat samassa kohdassa (villiys käyttää)
    long k = 0;               // askeleen järjestysnumero jaksossa
};

struct Kaistat
{
    std::array<Soittaja, kSoittajat> soittaja;
    // Morfaus toiseen kuvioon. Iskut vaihtavat puolta yksi kerrallaan: heikot tahdinosat ensin, ykkönen viimeisenä.
    // Vaihtojärjestys on joka tahdissa sama, joten välitilatkin ovat toistuvia rytmejä. Kaistojen pituudet saavat erota.
    std::array<Soittaja, kSoittajat> toinen;
    double morfaus = 0;          // 0 = soittaja, 1 = toinen
    double tiheys = 0.5;         // 0 = vain tärkeimmät iskut, 0,5 = kirjoitettu kuvio, 1 = tauotkin täyttyvät hiljaisilla
    double vaihe = 0.7;          // ks. palautus()
    double pituusKerroin = 1.0;
    int jakso = 8 * kTahti;      // tikkejä
    uint32_t siemen = 1;

    // Vaihe: kuinka pitkään kaistat saavat ajautua erilleen, ennen kuin ne palaavat yhteen
    static int palautus (double v) { return v < 0.17 ? 1 : v < 0.34 ? 2 : v < 0.5 ? 4 : 0; }          // tahtia, 0 = koko jakso
    static int kierto (double v) { return v < 0.67 ? 0 : v < 0.84 ? 1 : 2; }                           // lisäaskelia tahdissa

    static double arpa (uint32_t s, uint32_t a, uint32_t b, uint32_t c)
    {
        uint32_t h = s * 2654435761u ^ (a + 1) * 3266489917u ^ (b + 7) * 668265263u ^ (c + 3) * 374761393u;
        h ^= h >> 15; h *= 2246822519u; h ^= h >> 13; h *= 3266489917u; h ^= h >> 16;
        return h * (1.0 / 4294967296.0);
    }
    long paikka (long t) const { const long j = std::max (kTahti, jakso); return ((t % j) + j) % j; }

    // monesko askel soittajalla on menossa (kaistan r kohta on kohta (p, t) % r.n), esimerkiksi näyttöä varten
    long kohta (int p, long t) const { return kohta (soittaja[(size_t) p], p, t); }
    long kohta (const Soittaja& s, int p, long t) const
    {
        const long c = paikka (t); const int reset = palautus (vaihe) * kTahti;
        return (reset > 0 ? c % reset : c) / s.jako + (p == 0 ? 0 : (p == 1 ? 1 : -1) * kierto (vaihe) * (c / kTahti));
    }
    // alkaako soittajan p nuotti tikillä t
    bool askel (int p, long t, Askel& a) const
    {
        const auto &x = soittaja[(size_t) p], &y = toinen[(size_t) p];
        if (morfaus <= 0.001) return askel (x, p, t, a);
        if (morfaus >= 0.999) return askel (y, p, t, a);
        const double d = morfaus - kynnys (p, paikka (t));
        if (! askel (d < 0 ? x : y, p, t, a)) return false;
        Askel b; if (std::abs (d) < 0.12 && ! askel (d < 0 ? y : x, p, t, b)) a.vahvuus = 0.45 + 0.55 * std::abs (d) / 0.12;
        return true;
    }
    // kohta 0..1, jossa tikin c isku vaihtuu kuviosta toiseen
    double kynnys (int p, long c) const
    {
        const int m = (int) (c % kTahti); const double w = m == 0 ? 1.0 : m % 48 == 0 ? 0.8 : m % 24 == 0 ? 0.62 : m % 12 == 0 ? 0.36 : 0.12;
        return m == 0 ? 0.93 : 0.04 + 0.86 * (0.55 * w + 0.45 * arpa (siemen, (uint32_t) p, (uint32_t) m, 21));
    }
    bool askel (const Soittaja& s, int p, long t, Askel& a) const
    {
        const long c = paikka (t);
        const int reset = palautus (vaihe) * kTahti;
        const long r = reset > 0 ? c % reset : c;
        if (r % s.jako != 0) return false;
        const long k = r / s.jako, bar = c / kTahti;
        const long rot = k + (p == 0 ? 0 : (p == 1 ? 1 : -1) * kierto (vaihe) * bar);
        const uint32_t q = (uint32_t) (c / s.jako);
        int v = s.isku.at (rot);
        a.haamu = false; a.vahvuus = 1;
        if (v > 0 && tiheys < 0.499)
        {
            const int m = (int) (c % kTahti);
            double w = m == 0 ? 1.2 : m % 48 == 0 ? 0.85 : m % 24 == 0 ? 0.7 : m % 12 == 0 ? 0.45 : 0.25;    // tahdin painot
            w = 0.6 * w + 0.4 * arpa (siemen, (uint32_t) p, q, 11) + (v == 3 ? 0.25 : 0.0);
            if (m != 0 && w < (0.5 - tiheys) * 2.0) return false;
        }
        else if (v == 0)
        {
            if (tiheys <= 0.501 || arpa (siemen, (uint32_t) p, q, 12) > (tiheys - 0.5) * 1.7) return false;
            v = 1; a.haamu = true;
        }
        a.voima = v; a.k = q;
        a.aste = s.savel.at (rot); a.aani = s.aani.at (rot); a.savy = s.savy.at (rot); a.muoto = s.muoto.at (rot);
        static const double L[5] = { 0.25, 0.5, 1.0, 2.0, 4.0 };
        const double len = (a.haamu ? 0.5 : L[std::clamp (s.pituus.at (rot), 0, 4)]) * s.jako * pituusKerroin;
        a.pituus = s.sidottu ? kSidottu : std::max (1, (int) std::lround (len));
        a.arpa = arpa (siemen, (uint32_t) p, q, 13); a.arpa2 = arpa (siemen, (uint32_t) p, q, 14);
        return true;
    }
    bool soi (int p, long t) const
    {
        const auto& s = soittaja[(size_t) p];
        const long c = paikka (t);
        const int far = s.sidottu ? kSidottu : (int) std::ceil (4.0 * s.jako * std::max (1.0, pituusKerroin));
        Askel a;
        for (int d = 0; d <= std::min ((long) far, c); ++d)
            if (askel (p, c - d, a)) return d < a.pituus;      // uusin nuotti ratkaisee
        return false;
    }
    // tikkejä seuraavaan iskuun (enintään raja)
    int seuraavaan (int p, long t, int raja = 8 * kTahti) const { Askel a; for (int d = 1; d < raja; ++d) if (askel (p, t + d, a)) return d; return raja; }
    // monesko nuotti jaksossa (arpeggion paikka)
    int jarjestys (int p, long t) const
    {
        const long c = paikka (t); Askel a; int n = 0;
        for (long i = 0; i < c; ++i) if (askel (p, i, a)) ++n;
        return n;
    }
};

struct Suhde { int kun = 0, kohde = 1; };   // "kun soittaja kun soi, kohde muuttuu"

template <int N>
class Kohtaamiset
{
public:
    void reset() { last = -2; }
    // kutsu jokaisella tikillä; jos paikka hyppää, muisti lasketaan jakson alusta, joten tulos on aina sama
    void tick (const Kaistat& k, const std::array<Suhde, N>& r, long t)
    {
        const long c = k.paikka (t);
        if (c == 0) clear();
        else if (c != last + 1) { clear(); for (long i = 0; i < c; ++i) step (k, r, i); }
        step (k, r, c); last = c;
    }
    bool portti (int i) const { return on[(size_t) i]; }
    bool alkoi (int i) const { return rise[(size_t) i]; }
    double muisti (int i) const { return mem[(size_t) i]; }     // 0 .. 12, palautuu hitaasti (puoliintuu noin 11 tahdissa)

private:
    void clear() { on.fill (false); rise.fill (false); mem.fill (0); left.fill (0); }
    void step (const Kaistat& k, const std::array<Suhde, N>& r, long t)
    {
        // sama tulos kuin Kaistat::soi (), mutta jäljellä oleva kesto kuljetetaan mukana: 16 tahdin kertaus maksaa alle 0,2 ms
        bool s[kSoittajat], uusi[kSoittajat]; Askel a;
        for (int p = 0; p < kSoittajat; ++p)
        {
            uusi[p] = k.askel (p, t, a); if (uusi[p]) left[(size_t) p] = a.pituus;
            s[p] = left[(size_t) p] > 0; if (s[p]) --left[(size_t) p];
        }
        for (size_t i = 0; i < N; ++i)
        {
            const bool g = s[r[i].kun] && s[r[i].kohde];
            rise[i] = g && (! on[i] || uusi[r[i].kohde]);       // myös kohteen uusi nuotti pitkän äänen päällä on kohtaaminen
            on[i] = g;
            mem[i] = std::min (12.0, mem[i] * 0.99935 + (rise[i] ? 1.0 : 0.0));
        }
    }
    std::array<bool, N> on {}, rise {};
    std::array<double, N> mem {};
    std::array<int, kSoittajat> left {};
    long last = -2;
};
} // namespace kseq
