#pragma once
// Suotimet.h — kaikki kirjaston suotimet yhden valitsimen takana (ei JUCEa, C++17). Juniperin VoiceFilterin
// yleistys yhteiseen käyttöön (Taikina ja tulevat syntikat). Yksi olio = yksi kanava.
//
// Tyypit (järjestys pysyvä, uudet loppuun): IR3109, Moog, SEM, MS-20 (Korg35), Polivoks, Wasp, Steiner-Parker,
// VCS3, Z-plane, Serge, Kumiankka, Villapaita, Katkarapu LP / BP / HP, Avaruusradio, Muovi 12 / 24 / Moog,
// MS-20 (OTA), MRG LPF/a, Kuikka LP.
//
// set (cutoff Hz, reso 0..1, drive 0..1, luonne 0..1, analog 0..1): LUONNE vaikuttaa vain SEM (LP-lovi-HP),
// Z-plane (morph), Villapaita (acid), Avaruusradio (mutina) ja Kuikka (Varjo) -tyyppeihin (usesLuonne()).
// Kuikka LP (Kuikka.h, docs/kuikka.md): pari aina päällä, kaarto 0,5, LUONNE = Varjo. Taso sovitettu muihin
// resonanssin mukaan (kuikkaMakeup), koska sen resonanssi vahvistaa paljon. Varjo kuuluu, kun cutoff on
// 3 × nuotin taajuus (kuikkaCutoff (nuottiHz)). Viive 31 näytettä kuten klassikoilla.
// Tasot karkeasti samoiksi (gain(); mitattu sahalla, reso 0,3, cutoff 1,2 kHz, Juniperin testeissä).
#include <algorithm>
#include <cmath>
#include <cstdint>
#include "KhFilters.h"
#include "Classics.h"
#include "AvaruusradioFilter.h"
#include "Kuikka.h"

namespace kh
{
class Suodin
{
public:
    enum Type { tIr3109 = 0, tMoog, tSem, tMs20, tPolivoks, tWasp, tSteiner, tVcs3, tZPlane, tSerge,
                tKumiankka, tVillapaita, tKatkarapuLP, tKatkarapuBP, tKatkarapuHP, tAvaruusradio,
                tMuovi12, tMuovi24, tMuoviMoog, tMs20Ota, tMrgLpfA, tKuikka, tCount };

    static const char* name (int t)
    {
        static const char* n[tCount] = { "IR3109 (Juno)", "Moog", "SEM", "MS-20 (Korg35)", "Polivoks", "Wasp", "Steiner-Parker", "VCS3",
                                         "Z-plane", "Serge VCFQ", "Kumiankka (303)", "Villapaita", "Katkarapu LP", "Katkarapu BP",
                                         "Katkarapu HP", "Avaruusradio", "Muovi 12 dB (2002)", "Muovi 24 dB (2002)", "Muovi Moog (2002)",
                                         "MS-20 (OTA)", "MRG LPF/a", "Kuikka LP" };
        return n[std::clamp (t, 0, (int) tCount - 1)];
    }
    static bool usesLuonne (int t) { return t == tSem || t == tZPlane || t == tVillapaita || t == tAvaruusradio || t == tKuikka; }
    // Kuikan Varjo (matala erotusääni) syttyy, kun cutoff seuraa nuottia tällä kertoimella (keytrack 100 %).
    static double kuikkaCutoff (double noteHz) { return 3.0 * noteHz; }
    // Kuikan tasonsovitus: reso 0,3 = sama taso kuin muilla (saha, cutoff 1,2 kHz); täydellä resonanssilla
    // osumakohdan huippu jää muiden suodinten luokkaan (mitattu tests/suotimet_test.cpp).
    static double kuikkaMakeup (double reso) { const double r = std::clamp (reso, 0.0, 1.0); return 0.58 / (1.0 + 0.9 * r * r); }


    void prepare (double fs, uint32_t seed)
    {
        cls.prepare (fs, seed);
        kum.prepare (fs); vil.prepare (fs); kat.prepare (fs);
        ar.prepare (fs); ar.setSeed (seed); ar.setRadio (0.0); ar.setRate (5.0);
        muo.prepare (fs);
        kui.prepare (fs);
        kuiSmooth = 1.0 - std::exp (-1.0 / (0.006 * std::max (8000.0, fs)));   // sama 6 ms kuin Kuikan omilla säätimillä
        kuiGain = kuiTarget = kuikkaMakeup (0.0);
        type = -1;
    }
    void setType (int t)
    {
        t = std::clamp (t, 0, (int) tCount - 1);
        if (t == type) return;
        type = t;
        if (classicOf (t) >= 0) { cls.setType (classicOf (t)); cls.reset(); }
        else if (t == tKumiankka) kum.reset();
        else if (t == tVillapaita) vil.reset();
        else if (t == tAvaruusradio) ar.reset();
        else if (t == tKuikka) { kui.reset(); kuiGain = kuiTarget; }
        else if (t >= tMuovi12 && t <= tMuoviMoog) { muo.setMode (t - tMuovi12); muo.reset(); }
        else kat.reset();
    }
    // Aseta ennen set()-kutsua. Luonne ohjaa X-akselia. Oletus on vanha Vokaali A-U.
    void setZPlane (int model, double y = 0)
    {
        zModel = std::clamp (model, 0, ZPlane::numCubes() - 1);
        cls.setZPlaneY (y);
    }
    int getType() const { return type; }
    void reset() { const int t = type; type = -1; setType (t < 0 ? 0 : t); }
    void set (double c, double reso, double drive, double luonne, double analog)
    {
        switch (type)
        {
            case tKumiankka: kum.set (c, reso, drive); break;
            case tKuikka:
                kuiParams = { c, reso, 1.0, luonne, drive, 0.5 };
                kuiTarget = kuikkaMakeup (std::isfinite (reso) ? reso : 0.0);
                break;
            case tVillapaita: vil.setAcid (luonne); vil.set (c, reso, 0.35 + 0.65 * drive); break;
            case tKatkarapuLP: case tKatkarapuBP: case tKatkarapuHP: kat.set (c, reso, drive); break;
            case tMuovi12: case tMuovi24: case tMuoviMoog: muo.set (c, reso, drive); break;
            case tAvaruusradio:
            {
                const double v = std::clamp (std::log2 (c / 150.0) / std::log2 (8000.0 / 150.0), 0.0, 1.0);
                ar.setVowel (1.0 - v); ar.setSharpness (reso); ar.setBabble (luonne); ar.setRadio (drive);
                break;
            }
            default: cls.set (c, type == tSerge ? 0.7 * reso : reso, drive, type == tZPlane ? zModel : 0, luonne, analog); break;
        }
    }
    // Kuivan rinnakkaissignaalin kohdistus. Vain valitun mallin prosessointiviive.
    int latency() const
    {
        if (classicOf (type) >= 0) return cls.latency();
        if (type == tKuikka) return kui.latencySamples();
        if (type == tKumiankka) return kum.latencySamples();
        if (type == tVillapaita) return vil.latencySamples();
        if (type >= tKatkarapuLP && type <= tKatkarapuHP) return kat.latencySamples();
        return 0;
    }
    double process (float x)
    {
        const double g = gain (type);
        switch (type)
        {
            case tKumiankka: return g * kum.process (x);
            case tKuikka: kuiGain += kuiSmooth * (kuiTarget - kuiGain); return kuiGain * kui.process (x, kuiParams);
            case tVillapaita: return g * vil.process (x);
            case tKatkarapuLP: return g * kat.process (x).lp;
            case tKatkarapuBP: return g * kat.process (x).bp;
            case tKatkarapuHP: return g * kat.process (x).hp;
            case tAvaruusradio: return g * ar.process (x);
            case tMuovi12: case tMuovi24: case tMuoviMoog: return g * muo.process (x);
            // MS-20: resonanssin rajoitus riippuu tasosta; mallin nimellistaso on tulon huippu 1 (yksi saha 0,5)
            case tMs20: case tMs20Ota: return g * 0.5 * cls.process (2.0f * x);
            default: return g * cls.process (x);
        }
    }

    // Vasen ja oikea samalla kertaa. Tulos on sama kuin kahdella process-kutsulla, mutta VCS3 on noin puolet kevyempi.
    static void processPair (Suodin& l, Suodin& r, float xl, float xr, double& yl, double& yr)
    {
        if (l.type == tVcs3 && r.type == tVcs3)
        {
            float a, b;
            ClassicFilter::processPair (l.cls, r.cls, xl, xr, a, b);
            yl = gain (tVcs3) * a;
            yr = gain (tVcs3) * b;
            return;
        }
        yl = l.process (xl);
        yr = r.process (xr);
    }

private:
    static int classicOf (int t)
    {
        static const int m[] = { cIr3109, cMoog, cSem, cMs20, cPolivoks, cWasp, cSteiner, cVcs3, cZPlane, cSerge };
        if (t == tMs20Ota) return cMs20Ota;
        if (t == tMrgLpfA) return cMrgLpfA;
        return t >= 0 && t <= tSerge ? m[t] : -1;
    }
    static double gain (int t)
    {
        static const double g[tCount] = { 1.0, 1.0, 0.63, 0.6, 0.6, 0.575, 0.575, 2.3, 0.53, 2.0,
                                          0.97, 0.82, 0.75, 2.7, 1.8, 1.0, 0.51, 0.46, 1.11, 0.6, 1.0, 1.0 };
        return g[std::clamp (t, 0, (int) tCount - 1)];
    }
    int zModel = 0;
    ClassicFilter cls;
    KumiankkaFilter kum;
    VillapaitaFilter vil;
    KatkarapuFilter kat;
    AvaruusradioFilter ar;
    MuoviFilter muo;
    KuikkaFilter kui;
    KuikkaParams kuiParams;
    double kuiGain = 0.58, kuiTarget = 0.58, kuiSmooth = 1.0;
    int type = -1;
};
} // namespace kh
