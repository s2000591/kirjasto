#pragma once
// Supersaw.h — Roland JP-8000 -henkinen supersaha (ei JUCEa, C++17), nimiavaruus kfx.
// Alun perin Juniper-syntikasta (s2000591/juniper).
//
// Seitsemän sahaa: keskimmäinen perustaajuudella ja kuusi sen ympärillä epäsymmetrisesti viritettyinä
// (Adam Szabon JP-8000-analyysin suhteet). Mix-säädin vaihtaa keskisahan ja sivusahojen tasot
// samoilla käyrillä kuin alkuperäisessä: 0 = lähes pelkkä keskisaha, 1 = sivusahat päällä.
// Detune-käyrä nousee alussa hitaasti ja lopussa jyrkästi, kuten JP:n nupissa.
//
// Kaikki sahat ovat PolyBLEP-korjattuja yhden näytteen viiveellä (siistit myös korkeilla sävelillä),
// ja niiden vaiheet ovat vapaasti juoksevia (siemen), kuten JP:ssä. Hard sync tuetaan: kaikki seitsemän
// sahaa aloittavat jakson alusta isännän pyörähtäessä.
//
// Käyttö:
//   kfx::Supersaw s; s.reset (siemen); s.set (detune 0..1, mix 0..1);
//   float y = s.tick (f / fs);            // vapaa
//   float y = s.tick (f / fs, dm);        // sync: isäntä pyörähti dm näytettä (0..1) ennen tätä näytettä
// Ulostulo noin ±1 (normalisoitu niin, ettei taso juuri muutu Mixin mukana).
//
// setAliasing(true) = JP-tila: sahat ovat naiiveja (ei BLEP-korjausta), joten ne laskostuvat kuten
// alkuperäisessä ("ilmava", kirkas lofi-kiilto), ja summa kulkee 2-napaisen ylipäästön läpi
// perustaajuudella (Szabon havainto), joka poistaa perustaajuuden alle laskostuneen karheuden.
// Oletuksena false: siisti PolyBLEP ilman ylipäästöä.
#include <algorithm>
#include <cmath>
#include <cstdint>

namespace kfx
{
class Supersaw
{
public:
    static constexpr int N = 7;

    void reset (uint32_t seed = 1)
    {
        uint32_t s = seed * 2654435761u + 0x9E3779B9u;
        if (s == 0) s = 1;
        for (auto& v : saw)
        {
            s ^= s << 13; s ^= s >> 17; s ^= s << 5;
            v.ph = (double) (s >> 8) * (1.0 / 16777216.0);
            v.y1 = 2.0 * v.ph - 1.0;
        }
        set (det, mixAmt);
    }

    void set (double detune01, double mix01)
    {
        det = std::clamp (detune01, 0.0, 1.0);
        mixAmt = std::clamp (mix01, 0.0, 1.0);
        // sivusahojen suhteelliset poikkeamat täydellä detunella (JP-8000)
        static constexpr double off[N] = { 0.0, -0.11002313, -0.06288439, -0.01952356, 0.01991221, 0.06216538, 0.10745242 };
        const double curve = 0.25 * det + 0.75 * det * det * det;
        for (int i = 0; i < N; ++i) ratio[i] = 1.0 + off[i] * curve;
        // tasot (Szabo): keski laskee ja sivut nousevat Mixin mukana
        const double c = -0.55366 * mixAmt + 0.99785;
        const double side = -0.73764 * mixAmt * mixAmt + 1.2841 * mixAmt + 0.044372;
        // normalisointi: epäkoherentti summa ~ sqrt(c^2 + 6 side^2)
        const double norm = 1.0 / std::sqrt (c * c + 6.0 * side * side);
        gain[0] = c * norm;
        for (int i = 1; i < N; ++i) gain[i] = side * norm;
    }

    void setAliasing (bool on) { if (on != raw) { raw = on; hz1 = hz2 = 0.0; } }
    bool aliasing() const { return raw; }

    float tick (double inc, double syncD = -1.0)
    {
        double out = 0.0;
        if (syncD < 0.0)
            for (int i = 0; i < N; ++i)
            {
                // tavallinen näyte ilman reunaa suoraan: sama tulos kuin Saw::tick, mutta puolet laskuista
                auto& v = saw[i];
                const double d = std::min (0.45, inc * ratio[i]), p1 = v.ph + d;
                if (p1 >= 1.0) { out += gain[i] * v.tick (d, syncD, raw); continue; }
                out += gain[i] * v.y1;
                v.ph = p1; v.y1 = 2.0 * p1 - 1.0;
            }
        else
            for (int i = 0; i < N; ++i)
                out += gain[i] * saw[i].tick (std::min (0.45, inc * ratio[i]), syncD, raw);
        if (! raw) return (float) out;
        // JP-8000:n ylipäästö perustaajuudella (TPT-SVF, Q 0,707); kerroin päivitetään vain sävelen muuttuessa
        if (std::abs (inc - incHp) > 1.0e-4 * inc)
        {
            incHp = inc;
            const double g = std::tan (3.14159265358979323846 * std::min (0.45, inc));
            const double k = 1.41421356;
            hpA1 = 1.0 / (1.0 + g * (g + k)); hpA2 = g * hpA1; hpK = k; hpG = g;
        }
        const double v1 = hpA1 * hz1 + hpA2 * (out - hz2);
        const double v2 = hz2 + hpG * v1;
        hz1 = 2.0 * v1 - hz1; hz2 = 2.0 * v2 - hz2;
        return (float) (out - hpK * v1 - v2);
    }

    double detune() const { return det; }
    double mix() const { return mixAmt; }

private:
    // PolyBLEP-saha yhden näytteen viiveellä: reunan korjaus jaetaan kahdelle näytteelle
    struct Saw
    {
        double ph = 0.0, y1 = 0.0;
        double tick (double inc, double dm, bool raw)
        {
            double bef = 0.0, aft = 0.0;
            auto edge = [&] (double h, double d)
            {
                if (raw) return;
                d = std::clamp (d, 0.0, 1.0);
                bef += 0.5 * h * d * d;
                aft -= 0.5 * h * (1.0 - d) * (1.0 - d);
            };
            double p1;
            if (dm < 0.0)
            {
                p1 = ph + inc;
                if (p1 >= 1.0) { p1 -= 1.0; edge (-2.0, p1 / inc); }
            }
            else
            {
                // jakso etenee isännän pyörähdykseen asti, hyppää alkuun ja jatkaa loput
                double pe = ph + inc * (1.0 - dm);
                if (pe >= 1.0) { pe -= 1.0; edge (-2.0, pe / inc + dm); }
                edge (-1.0 - (2.0 * pe - 1.0), dm);   // hyppy arvosta 2pe-1 arvoon -1
                p1 = inc * dm;
            }
            ph = p1;
            const double out = y1 + bef;
            y1 = 2.0 * p1 - 1.0 + aft;
            return out;
        }
    };
    Saw saw[N];
    double ratio[N] { 1, 1, 1, 1, 1, 1, 1 };
    double gain[N] { 1, 0, 0, 0, 0, 0, 0 };
    double det = 0.5, mixAmt = 0.5;
    bool raw = false;
    double incHp = -1.0, hpA1 = 0, hpA2 = 0, hpK = 1.41421356, hpG = 0, hz1 = 0.0, hz2 = 0.0;
};
} // namespace kfx
