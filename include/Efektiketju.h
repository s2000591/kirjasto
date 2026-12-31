#pragma once
// Efektiketju.h — valmis efektimoduuli syntikoihin (ei JUCEa, C++17), nimiavaruus kfx.
//
// Viisi paikkaa sarjassa, kustakin kategoriasta yksi efekti kerrallaan: VÄRI → LIIKE → OUTO → VIIVE → KAIKU.
// Jokaisessa paikassa on MÄÄRÄ, neljä nuppia (nimet vaihtuvat efektin mukaan) ja JÄÄDYTÄ niille, jotka osaavat sen.
//
//   Efektiketju fx;  fx.prepare (fs);
//   fx.rakenna (tila);                        viestisäie: luo valitut efektit (varaa muistia). Kutsu, kun tila muuttuu
//   fx.aseta (tila);                          äänisäie, lohkon alussa: nupit
//   fx.nuotit (lista, n);  fx.aika (ppq, bpm);   äänisäie: soitetut nuotit ja kello
//   fx.process (l, r);                        tavallinen syntikka: koko ketju
//   fx.insertit (l, r);  fx.lahetys (sl, sr);  syntikka, jossa on oma kaikulähetys: palauttaa viiveen ja kaiun märän
//
// Vain valitut efektit ovat muistissa ja kuormittavat. Vaihto häivytetään (15 ms). Tila tallentuu tekstinä tunnuksilla
// ("viive=kasetti:0.3:0.5,0.4,0.5,0.2"), joten uudet efektit eivät sotke vanhoja presettejä. Uudet lisätään listojen loppuun:
// järjestysnumero on pysyvä, koska isännän automaatio viittaa siihen.
// JUCE-syntikoille parametrit, tallennus ja valmis paneeli: ui/EfektiPaneeli.h.
#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <memory>
#include <sstream>
#include <string>
#include <vector>
#include "Delays.h"
#include "Fx.h"
#include "Dynamics.h"
#include "JunoChorus.h"
#include "Modulators.h"
#include "Muuntajat.h"
#include "Oudot.h"
#include "Pedaalikaiut.h"
#include "Rakeet.h"
#include "Resonators.h"
#include "Reverbs.h"
#include "Saturate.h"
#include "Spectral.h"
#include "Stretch.h"

namespace kfx
{
struct EfektiKello { double fs = 48000, ppq = 0, bpm = 120; int nuotti[8] {}; int n = 0; int uusin = 60; int muutos = 0; };

inline constexpr int kEfektiketjuVersio = 2;  // syntikoiden upotettava räkkiversio
class Efekti
{
public:
    virtual ~Efekti() = default;
    virtual void reset() {}
    virtual void prepare (double fs) = 0;
    virtual void aseta (double maara, const double* p, bool jaada, const EfektiKello& k) = 0;
    virtual void aja (double& l, double& r, const EfektiKello& k) = 0;
};

// Nupin laji: % = 0..100, t = tahtiosa, b = -100..100, s = puolisävelaskelia -12..12, muuten lista "a|b|c"
struct Nuppi { const char* nimi; const char* laji; double oletus; };
struct EfektiKuvaus
{
    const char* tunnus; const char* nimi; Nuppi nuppi[4]; bool jaatyy;
    double taso;            // vahvistus, jolla efektit ovat keskenään yhtä voimakkaita (mitattu, tests/efektiketju_test.cpp)
    bool taysi;             // true = efekti hoitaa itse kuivan ja määrän (särö, portti), false = palauttaa pelkän märän
    std::unique_ptr<Efekti> (*tee)();
};

namespace ek
{
constexpr int kJakoja = 13;
inline double isku (double p) { static const double b[kJakoja] = { 0.125, 1.0 / 6, 0.25, 1.0 / 3, 0.375, 0.5, 2.0 / 3, 0.75, 1, 1.5, 2, 3, 4 }; return b[std::clamp ((int) std::lround (p * (kJakoja - 1)), 0, kJakoja - 1)]; }
inline const char* jakoNimi (double p) { static const char* n[kJakoja] = { "1/32", "1/16T", "1/16", "1/8T", "1/16.", "1/8", "1/4T", "1/8.", "1/4", "1/4.", "1/2", "1/2.", "1/1" }; return n[std::clamp ((int) std::lround (p * (kJakoja - 1)), 0, kJakoja - 1)]; }
inline double jako (int i) { return i / (double) (kJakoja - 1); }
inline double sek (double p, const EfektiKello& k, double ylin = 3.9) { return std::clamp (isku (p) * 60.0 / std::max (20.0, k.bpm), 0.005, ylin); }
inline int lista (double p, int n) { return std::clamp ((int) (p * n), 0, n - 1); }
inline double lp (double p, double a, double b) { return a * std::pow (b / a, p); }      // logaritminen nuppi
inline double st (double p) { return std::round ((p - 0.5) * 24.0); }

template <class T, class P, class S, class A>
class Sovitin : public Efekti
{
public:
    Sovitin (P p_, S s_, A a_) : p (p_), s (s_), a (a_) {}
    void prepare (double fs) override { rate=fs; p (e, fs); }
    void reset() override { clearState(e,0); }
    void aseta (double m, const double* n, bool j, const EfektiKello& k) override { s (e, m, n, j, k); }
    void aja (double& l, double& r, const EfektiKello& k) override { a (e, l, r, k); }
private:
    // Prefer a dedicated reset. Stateless wrappers and fixed-size filters use prepare at the same rate.
    template<class U> auto clearState(U& value,int) -> decltype(value.reset(),void()) { value.reset(); }
    template<class U> void clearState(U& value,long) { p(value,rate); }
    double rate=48000;
    T e; P p; S s; A a;
};
template <class T, class P, class S, class A> std::unique_ptr<Efekti> sov (P p, S s, A a) { return std::make_unique<Sovitin<T, P, S, A>> (p, s, a); }
struct AjoF { template <class E> void operator() (E& e, double& l, double& r, const EfektiKello&) const { float a = (float) l, b = (float) r; e.process (a, b); l = a; r = b; } };
struct AjoD { template <class E> void operator() (E& e, double& l, double& r, const EfektiKello&) const { e.process (l, r); } };
struct Val { template <class E> void operator() (E& e, double fs) const { e.prepare (fs); } };
template <class T> struct Pari { T a[2]; void prepare (double fs) { a[0].prepare (fs); a[1].prepare (fs); } void process (float& l, float& r) { l = (float) a[0].process (l); r = (float) a[1].process (r); } };

#define KFX_ASETA [] (auto& e, double m, const double* p, bool j, const EfektiKello& k) { (void) m; (void) p; (void) j; (void) k; (void) e;
template <int T> std::unique_ptr<Efekti> saro() { return sov<Pari<Dist>> (Val(), KFX_ASETA for (auto& d : e.a) d.set (p[0], p[1], m, T, 200.0 * std::pow (20.0, p[2]), p[3]); }, AjoF()); }
template <int M> std::unique_ptr<Efekti> satu() { return sov<Saturaatio> (Val(), KFX_ASETA Saturaatio::Params q; q.model = M; q.drive = p[0]; q.tone = (p[1] - 0.5) * 2; q.character = p[2]; q.mix = m; q.outDb = (p[3] - 0.5) * 12; e.set (q); }, AjoD()); }
template <int M> std::unique_ptr<Efekti> juno() { return sov<JunoChorus> (Val(), KFX_ASETA e.setMode (M == 0 ? 1 + lista (p[0], 3) : M); }, AjoF()); }

inline const std::vector<EfektiKuvaus>& vari()
{
    static const Nuppi S0 { "Särö", "%", .5 }, S1 { "Sävy", "%", .5 }, S2 { "Kaista", "%", .4 }, S3 { "Fokus", "%", 0 };
    static const Nuppi T0 { "Ajo", "%", .5 }, T1 { "Sävy", "b", .5 }, T2 { "Luonne", "%", .5 }, T3 { "Lähtö", "b", .5 };
    static const std::vector<EfektiKuvaus> v = {
        { "nauha", "Nauha", { T0, T1, T2, T3 }, false, 0.87, true, satu<smNauha> }, { "putki", "Putki", { T0, T1, T2, T3 }, false, 1.36, true, satu<smPutki> },
        { "muuntaja", "Muuntaja", { T0, T1, T2, T3 }, false, 1.04, true, satu<smMuuntaja> }, { "konsoli", "Konsoli", { T0, T1, T2, T3 }, false, 1.02, true, satu<smKonsoli> },
        { "rat", "RAT", { S0, S1, S2, S3 }, false, 1.14, true, saro<dRat> }, { "ts808", "TS808", { S0, S1, S2, S3 }, false, 0.52, true, saro<dTs808> },
        { "muff", "Big Muff", { S0, S1, S2, S3 }, false, 0.64, true, saro<dMuff> }, { "ds1", "DS-1", { S0, S1, S2, S3 }, false, 0.58, true, saro<dDs1> },
        { "distplus", "Distortion+", { S0, S1, S2, S3 }, false, 0.92, true, saro<dDistPlus> }, { "fuzzface", "Fuzz Face", { S0, S1, S2, S3 }, false, 0.61, true, saro<dFuzzFace> },
        { "octavia", "Octavia", { S0, S1, S2, S3 }, false, 0.59, true, saro<dOctavia> }, { "hm2", "HM-2", { S0, S1, S2, S3 }, false, 0.71, true, saro<dHm2> },
        { "klon", "Klon", { S0, S1, S2, S3 }, false, 0.84, true, saro<dKlon> }, { "taittaja", "Taittaja", { S0, S1, S2, S3 }, false, 0.67, true, saro<dFold> },
        { "murska", "Bittimurska", { S0, S1, S2, S3 }, false, 0.71, true, saro<dCrush> },
        { "muotoilija", "Muotoilija", { { "Morfaus", "%", .3 }, { "Ajo", "%", .4 }, { "Epäkesko", "b", .5 }, { "Reuna", "leikkaa|taittaa|kiertää", 0 } }, false, 0.26, false,
          [] { return sov<Muotoilija> (Val(), KFX_ASETA e.set (p[0], 30.0 * p[1], (p[2] - 0.5) * 0.8, lista (p[3], 3), false); }, AjoF()); } },
        { "komp", "Kompressori", { {"Puristus","%",.55}, {"Nopeus","%",.45}, {"Luonne","%",.35}, {"Tasaus","pois|auto",.8} }, false, 1, true,
          [] { return sov<Kompressori> (Val(), KFX_ASETA
              e.setMakeup (p[3] >= .5); e.set (p[0], p[1], p[2], m);
          }, AjoF()); } },
    };
    return v;
}
inline const std::vector<EfektiKuvaus>& liike()
{
    static const std::vector<EfektiKuvaus> v = {
        { "ensemble", "Ensemble", { { "", "", 0 }, { "", "", 0 }, { "", "", 0 }, { "", "", 0 } }, false, 1, true, [] { return sov<Ensemble> (Val(), KFX_ASETA e.set (m); }, AjoF()); } },
        { "juno", "Juno-chorus", { { "Tila", "I|II|I+II", 0 }, { "", "", 0 }, { "", "", 0 }, { "", "", 0 } }, false, 1, false, juno<0> },
        { "phaser", "Phaser", { { "Nopeus", "%", .4 }, { "Kierto", "%", .5 }, { "", "", 0 }, { "", "", 0 } }, false, 1, true,
          [] { return sov<Pari<Phaser>> (Val(), KFX_ASETA for (auto& f : e.a) f.set (m, lista (p[0], 5), 0.9 * p[1]); }, [] (auto& e, double& l, double& r, const EfektiKello& k) { l = e.a[0].process (l, k.ppq); r = e.a[1].process (r, k.ppq + 0.35); }); } },
        { "flanger", "Flanger", { { "Nopeus", "%", .3 }, { "Syvyys", "%", .7 }, { "Kierto", "%", .5 }, { "Laji", "perus|nolla|jet|ylös", 0 } }, false, 1, false,
          [] { return sov<Flanger> (Val(), KFX_ASETA e.set (lista (p[3], 4), lp (p[0], 0.03, 4), p[1], 0.4, 0.92 * p[2], 0.5, 0.5); }, AjoF()); } },
        { "autowah", "Autowah", { { "Herkkyys", "%", .6 }, { "Alue", "b", .75 }, { "Resonanssi", "%", .5 }, { "Laji", "LP|BP|HP", .4 } }, false, 1, false,
          [] { return sov<Autowah> (Val(), KFX_ASETA e.set (0, lista (p[3], 3), 320, (p[1] - 0.5) * 9, p[0], 6, 180, p[2], 0.2, 1.0); }, AjoD()); } },
        { "siirto", "Taajuussiirto", { { "Siirto", "b", .56 }, { "Kierto", "%", .3 }, { "Viive", "%", .3 }, { "Laji", "ylös|alas|rengas|stereo", .8 } }, false, 1, false,
          [] { return sov<Taajuussiirto> (Val(), KFX_ASETA const double x = (p[0] - 0.5) * 2; e.set (std::copysign (1200.0 * std::pow (std::abs (x), 2.5), x), lista (p[3], 4), 0.2, 0.85 * p[1], lp (p[2], 2, 400), 0.1, 0, 1.0); }, AjoD()); } },
        { "portti", "Trancegate", { { "Askel", "t", jako (2) }, { "Pituus", "%", .5 }, { "Kuvio", "1|2|3|4|5|6|7|8|9|10|11|12", 0 }, { "Stereo", "%", .2 } }, false, 1, true,
          [] { return sov<Trancegate> (Val(), KFX_ASETA e.setPattern (lista (p[2], Trancegate::numPatterns())); e.set (isku (p[0]), 16, m, 0.1 + 0.85 * p[1], 2, 25, 0); e.setStereo (p[3]); }, [] (auto& e, double& l, double& r, const EfektiKello& k) { float a = (float) l, b = (float) r; e.process (a, b, k.ppq, k.bpm); l = a; r = b; }); } },
        { "kiertorata", "Kiertorata", { { "Kierros", "%", .5 }, { "Säde", "%", .4 }, { "Doppler", "%", .5 }, { "Kappaleita", "1|2|3|4", .3 } }, false, 1, false,
          [] { return sov<Kiertorata> (Val(), KFX_ASETA e.set (1 + lista (p[3], 4), lp (1 - p[0], 0.6, 30), 0.6 + 5 * p[1], 0.45, 20, 1.6 * p[2], 0.6); }, AjoF()); } },
        { "moodit", "Moodiresonaattori", { { "Materiaali", "%", .66 }, { "Soimis", "%", .5 }, { "Kirkkaus", "%", .5 }, { "Seuraa", "ei|nuottia", .9 } }, false, 0.38, false,
          [] { return sov<ModalResonator> (Val(), KFX_ASETA const double f = lista (p[3], 2) ? 440.0 * std::pow (2.0, (k.uusin - 69) / 12.0) : 220.0; e.set (f, 3 * p[0], lp (p[1], 0.1, 8), 0.4, (p[2] - 0.5) * 2, 0, 20, 1.0); }, AjoF()); } },
        { "pumppu", "Pumppu", { {"Jakso","t",jako(8)}, {"Palautus","%",.65}, {"Muoto","b",.5}, {"Aluke","%",.1} }, false, 1, true,
          [] { return sov<Pumppu> (Val(), KFX_ASETA
              e.set (m, .05 + .95*p[1], 2*p[2]-1, isku(p[0]), 20*p[3]);
          }, [] (auto& e, double& l, double& r, const EfektiKello& k) {
              float a = (float)l, b = (float)r; e.process(a,b,k.ppq,k.bpm); l=a; r=b;
          }); } },
        { "korvat", "Binauraali", { {"Suunta","b",.5}, {"Korkeus","b",.5}, {"Etäisyys","%",.2}, {"Kierto","b",.56} }, false, 1, false,
          [] { return sov<Binauraali> (Val(), KFX_ASETA
              e.set (360*p[0]-180, 120*p[1]-60, lp(p[2],.4,6), 2*p[3]-1, 0, .6);
          }, AjoF()); } },
    };
    return v;
}
inline const std::vector<EfektiKuvaus>& outo()
{
    static const std::vector<EfektiKuvaus> v = {
        { "raepilvi", "Raepilvi", { { "Koko", "%", .6 }, { "Tiheys", "%", .6 }, { "Hajonta", "%", .5 }, { "Sävel", "pois|oktaavit|kvintit|sointu", .3 } }, true, 1.07, false,
          [] { return sov<Raepilvi> (Val(), KFX_ASETA e.set (p[0], p[1], p[2], 0.85); e.setSavel (lista (p[3], 4)); if (k.n > 0) e.setSointu (k.nuotti, k.n); e.setKaanteinen (0.25 * p[2]); e.setLeveys (0.8); e.setJaada (j); }, AjoD()); } },
        { "raesirpale", "Raesirpaleet", { { "Koko", "%", .15 }, { "Tiheys", "%", .35 }, { "Verho", "%", .1 }, { "Takaperin", "%", .3 } }, true, 1.32, false,
          [] { return sov<Raepilvi> (Val(), KFX_ASETA e.set (0.75 * p[0], p[1], 0.6, p[2]); e.setSavel (1); e.setKaanteinen (p[3]); e.setLeveys (1.0); e.setJaada (j); }, AjoD()); } },
        { "raerytmi", "Raerytmi", { { "Viipale", "t", jako (2) }, { "Villiys", "%", .6 }, { "Arpa", "%", .1 }, { "Jakso", "1|2|4|8", .6 } }, false, 0.88, true,
          [] { return sov<Raerytmi> (Val(), KFX_ASETA const double b = isku (p[0]); e.set (m, b, p[1], 1 + (uint32_t) std::lround (p[2] * 200), (int) std::lround (4.0 * (1 << lista (p[3], 4)) / b)); }, [] (auto& e, double& l, double& r, const EfektiKello& k) { e.process (l, r, k.ppq, k.bpm); }); } },
        { "sointukielet", "Sointukielet", { { "Soimis", "%", .5 }, { "Sävy", "%", .5 }, { "Hajonta", "%", .2 }, { "Huojunta", "%", .3 } }, false, 0.28, false,
          [] { return sov<Sointukielet> (Val(), KFX_ASETA e.set (lp (p[0], 0.15, 25), p[1], p[2], p[3]); e.setSointu (k.nuotti, k.n); }, AjoD()); } },
        { "venytys", "Venytys", { { "Venytys", "%", .4 }, { "Jyvä", "%", .4 }, { "Huojunta", "%", .3 }, { "", "", 0 } }, false, 0.81, false,
          [] { return sov<Venytys> (Val(), KFX_ASETA Venytys::Params q; q.stretch = 1 + 7 * p[0]; q.grainMs = lp (p[1], 8, 180); q.jitter = p[2]; q.mix = 1; e.set (q); }, AjoD()); } },
        { "hajoava", "Hajoava silmukka", { { "Pituus", "%", .5 }, { "Kuluminen", "%", .4 }, { "Katkot", "%", .3 }, { "Kohina", "%", .1 } }, false, 0.97, false,
          [] { return sov<HajoavaSilmukka> ([] (auto& e, double fs) { e.prepare (fs, 16.0); e.setAutoCapture (true); }, KFX_ASETA e.set (lp (p[0], 0.5, 15), p[1], 0.5, p[2], p[3], 0.0); }, AjoF()); } },
        { "kuiskaaja", "Kuiskaaja", { { "Kuiskaus", "%", 1 }, { "Leveys", "%", .3 }, { "Ilma", "%", .4 }, { "Kurkku", "%", .2 } }, false, 2.14, false,
          [] { return sov<Kuiskaaja> (Val(), KFX_ASETA e.set (p[0], 0.08 + 0.9 * p[1], p[2], p[3]); }, AjoF()); } },
        { "varjo", "Varjo", { { "Leveys", "%", .3 }, { "Aika", "%", .4 }, { "Kontrasti", "%", .5 }, { "Sävyisyys", "%", .6 } }, false, 1.27, false,
          [] { return sov<Varjo> (Val(), KFX_ASETA e.set (0.08 + 0.9 * p[0], lp (p[1], 0.03, 3), p[2], p[3], 1.0); }, AjoF()); } },
        { "elama", "Elämä", { { "Askel", "t", jako (2) }, { "Kylvö", "%", .5 }, { "Laulu", "%", .4 }, { "Sääntö", "Conway|HighLife|Siemenet|Päivä ja yö|Labyrintti|Kuolematon", 0 } }, false, 1.62, false,
          [] { return sov<Elama> (Val(), KFX_ASETA e.set (isku (p[0]) * 60 / std::max (20.0, k.bpm), lista (p[3], 6), p[1], p[2], 0.9, 0.4, false); }, AjoF()); } },
        { "modeemi", "Modeemi", { { "Nopeus", "%", .7 }, { "Bitit", "1|2|3|4|5", .7 }, { "Linja", "%", .7 }, { "Kellovirhe", "%", .1 } }, false, 1.02, false,
          [] { return sov<Modeemi> (Val(), KFX_ASETA e.set (lp (p[0], 300, 14000), 1 + lista (p[1], 5), p[2], p[3], 0.2, 0.4); }, AjoF()); } },
        { "tulivuori", "Tulivuori", { { "Makro", "%", .3 }, { "Ajo", "%", .3 }, { "Leveys", "%", .4 }, { "Tilat", "laava|vokaalit|kellot|sointu|kuilu", .3 } }, false, 1.04, false,
          [] { struct T { Tulivuori t; int b = -1; void prepare (double fs) { t.prepare (fs); t.setGlide (0.05); t.setMix (1); } void process (float& l, float& r) { t.process (l, r); } };
               return sov<T> (Val(), KFX_ASETA const int b = lista (p[3], 5); if (b != e.b) { e.b = b; e.t.loadBank (b); } e.t.setMacro (p[0]); e.t.setDrive (p[1]); e.t.setSpread (p[2]); }, AjoF()); } },
        { "pakkaus", "Pakkaus", { {"Laatu","%",.55}, {"Siritys","%",.45}, {"Stereoero","%",.4}, {"","",0} }, false, 1, false,
          [] { return sov<Pakkaus> (Val(), KFX_ASETA e.set (lp(p[0],8,320),p[1],p[2]); }, AjoF()); } },
        { "kielipari", "Kielipari", { {"Soimis","%",.6}, {"Vaimennus","%",.35}, {"Ero","%",.2}, {"Ruoste","%",.1} }, false, .54, false,
          [] { return sov<StringResonator> (Val(), KFX_ASETA
              double hz=440*std::exp2((k.uusin-69)/12.);
              e.set (std::clamp(hz,25.,4000.),lp(p[0],.1,8),p[1],30*p[2],p[3],1);
          }, AjoF()); } },
    };
    return v;
}
inline const std::vector<EfektiKuvaus>& viive()
{
    static const Nuppi A { "Aika", "t", jako (7) }, F { "Toisto", "%", .42 };
    static const std::vector<EfektiKuvaus> v = {
        { "perus", "Ping-pong", { A, F, { "Sävy", "%", .5 }, { "Huojunta", "%", 0 } }, true, 1, false,
          [] { return sov<Perusviive> ([] (auto& e, double fs) { e.prepare (fs, 4.0); e.setMode (1); }, KFX_ASETA e.setFilters (170, 7500 * std::pow (2.0, (p[2] - 0.5) * 4)); e.setMod (p[3], 0.6); e.setFreeze (j); e.set (sek (p[0], k), 1.0, p[1], 1.0); }, AjoF()); } },
        { "kasetti", "Kasetti", { A, F, { "Kuluma", "%", .4 }, { "Huojunta", "%", .35 } }, false, 0.85, false,
          [] { return sov<Kasetti> (Val(), KFX_ASETA e.set (sek (p[0], k), 1.05 * p[1], 1); e.setTape (p[3], 0.7 * p[3], p[2], 0.15 * p[2], 0.35, 0.25 * p[2]); e.setHeads (4); }, AjoF()); } },
        { "bbd", "BBD", { A, F, { "Asteet", "512|1024|2048|4096", .6 }, { "Laskostus", "%", .3 } }, false, 1.26, false,
          [] { return sov<Bbd> (Val(), KFX_ASETA e.setStages (lista (p[2], 4)); e.setAntiAlias (1 - p[3]); e.setMod (0.2, 0.5); e.setColor (0.1, 0.6); e.set (sek (p[0], k, 1.9), p[1], 1); }, AjoF()); } },
        { "digi", "Digiviive", { A, F, { "Taajuus", "%", .4 }, { "Bitit", "%", .4 } }, false, 1.2, false,
          [] { return sov<Digiviive> (Val(), KFX_ASETA e.setRate (lp (p[2], 2000, 40000)); e.setBits (4 + 12 * p[3]); e.setAlias (0.7); e.set (sek (p[0], k), p[1], 1); }, AjoF()); } },
        { "rae", "Rakeviive", { A, F, { "Rae", "%", .5 }, { "Sävel", "%", .3 } }, true, 1.24, false,
          [] { return sov<Rakeviive> (Val(), KFX_ASETA const double g = lp (p[2], 0.015, 0.4); e.setPitch (0, 24 * p[3], true); e.setSpray (0.35); e.setReverse (0.2); e.setWidth (0.8); e.setFreeze (j); e.set (sek (p[0], k), g, std::clamp (3.5 / g, 4.0, 90.0), 0.9 * p[1], 1); }, AjoF()); } },
        { "spektri", "Spektriviive", { A, F, { "Kallistus", "b", .7 }, { "Hajonta", "%", .3 } }, true, 1.22, false,
          [] { return sov<Spektriviive> (Val(), KFX_ASETA e.setTilt ((p[2] - 0.5) * 2); e.setScatter (p[3]); e.setDamp (0.3); e.setFreeze (j); e.set (std::max (0.025, sek (p[0], k)), 0.95 * p[1], 1); }, AjoF()); } },
        { "sointu", "Sointuviive", { A, F, { "Kide", "%", .7 }, { "Leveys", "%", .3 } }, true, 0.95, false,
          [] { return sov<Sointuviive> (Val(), KFX_ASETA uint16_t q = 0; for (int i = 0; i < k.n; ++i) q = (uint16_t) (q | (1u << (k.nuotti[i] % 12))); if (q) e.setNotes (q); e.setWidth (lp (p[3], 4, 120)); e.setDamp (0.3); e.setFreeze (j); e.set (sek (p[0], k), p[1], p[2], 1); }, AjoF()); } },
        { "sumu", "Diffuusioviive", { A, F, { "Sumennus", "%", .6 }, { "Sävy", "%", .6 } }, true, 1.27, false,
          [] { return sov<Diffuusioviive> (Val(), KFX_ASETA e.setDiffuser (0.5, 0.3); e.setTone (p[3]); e.setPingPong (true); e.setFreeze (j); e.set (sek (p[0], k), p[1], p[2], 1); }, AjoF()); } },
        { "parvi", "Parviviive", { { "Kuvio", "t", jako (10) }, F, { "Iskuja", "%", .35 }, { "Kaari", "b", .75 } }, false, 0.84, false,
          [] { return sov<Parviviive> (Val(), KFX_ASETA e.setTexture (0); e.setCurve ((p[3] - 0.5) * 2); e.setScatter (0.15); e.setWidth (0.8); e.setSwarm (0.25, 0.4); e.setTone (0.7); e.set (sek (p[0], k), 2 + (int) (30 * p[2]), 0.9 * p[1], 1); }, AjoF()); } },
        { "luotain", "Luotain", { A, F, { "Hajaannus", "%", .3 }, { "Shimmer", "%", 0 } }, true, 1.0, false,
          [] { return sov<Luotain> ([] (auto& e, double fs) { e.prepare (fs, 5.0); e.setSensors (0.7); e.setMix (1); e.setFeedbackMode (Luotain::PingPong); }, KFX_ASETA e.setDispersal (p[2]); e.setReversal (0.2); e.setDelayMode (p[3] > 0.05 ? Luotain::Shimmer : Luotain::Fade); e.setShimmerInterval (std::max (1, (int) std::lround (12 * p[3]))); e.setFreeze (j); e.setFeedback (0.95 * p[1]); e.setTime (sek (p[0], k, 2.4)); }, AjoF()); } },
        { "sade", "Sadekone", { { "Kuvio", "t", jako (10) }, F, { "Rytmi", "tasainen|kiihtyvä|hidastuva|swing|fibonacci|3-3-2|arpa|pisarat", .7 }, { "Sävelkaari", "s", .5 } }, true, 1.33, false,
          [] { return sov<Sadekone> ([] (auto& e, double fs) { e.prepare (fs, 5.0); e.setTaps (8); e.setSpread (0.8); e.setLevels (-0.4); e.setMix (1); }, KFX_ASETA e.setPattern (lista (p[2], 8)); e.setFilter (0, 3500, 0.2, 0.3); e.setPitch (0, st (p[3])); e.setRandom (0.15, 7); e.setFeedback (0.9 * p[1], 0, 0); e.setFreeze (j); e.setTime (sek (p[0], k)); }, AjoF()); } },
        { "ilmakeha", "Ilmakehä", { A, { "Kierto", "%", .4 }, { "Tiheys", "%", .5 }, { "Laji", "puhdas|särö|shimmer", 0 } }, true, 2.24, false,
          [] { return sov<Ilmakeha> (Val(), KFX_ASETA e.setDense (p[2]); e.setRegen (0.72 * p[1]); e.setTone (0); e.setLfo (0.3, 0.12); e.setMode (lista (p[3], 3)); e.setStructure (1); e.setFreeze (j); e.setMix (1); e.setSize (sek (p[0], k, 2.0)); }, AjoF()); } },
    };
    return v;
}
inline const std::vector<EfektiKuvaus>& kaiku()
{
    static const Nuppi K { "Koko", "%", .5 }, H { "Häntä", "%", .5 }, S { "Sävy", "%", .5 }, L { "Liike", "%", .3 };
    static const std::vector<EfektiKuvaus> v = {
        { "sali", "Sali", { K, S, L, { "Diffuusio", "%", .8 } }, true, 1, false,
          [] { return sov<Sali> (Val(), KFX_ASETA e.setFreeze (j); e.set (0.35 + 0.6 * p[0], 0.6 * std::pow (16.0, p[0]), 0.30 + 0.5 * p[1], p[3], p[2], 0.75, 0.25, 1.0); }, AjoF()); } },
        { "levy", "Levy", { K, H, S, L }, true, 0.47, false, [] { return sov<Levy> (Val(), KFX_ASETA e.setFreeze (j); e.set (0.2 + 0.7 * p[0], p[1], 0.75 * (1 - p[2]), 0.6 + 0.4 * p[2], 0.85, p[3], 1); }, AjoF()); } },
        { "huone", "Huone", { K, H, S, { "Etäisyys", "%", .4 } }, false, 0.65, false, [] { return sov<Huone> (Val(), KFX_ASETA e.set (p[0], lp (p[1], 0.15, 2.5), 1 - p[2], 0.5, p[3], 0.8, 1); }, AjoF()); } },
        { "jousi", "Jousi", { { "Pituus", "%", .5 }, H, { "Piu", "%", .5 }, { "Tippa", "%", .2 } }, false, 0.63, false, [] { return sov<Jousi> (Val(), KFX_ASETA e.set (p[0], lp (p[1], 0.5, 7), 0.6, p[2], p[3], 0.3, 3, 1); }, AjoF()); } },
        { "mustaaukko", "Musta aukko", { K, { "Painovoima", "%", .6 }, S, { "Turpoaminen", "%", .4 } }, true, 0.6, false, [] { return sov<MustaAukko> (Val(), KFX_ASETA e.setFreeze (j); e.set (p[0], p[1], 0.4, 0.3, p[2], p[3], 0, 1); }, AjoF()); } },
        { "kukinta", "Kukinta", { K, { "Kukinta", "%", .6 }, S, { "Hitaus", "%", .4 } }, true, 0.67, false, [] { return sov<Kukinta> (Val(), KFX_ASETA e.setMix (1); e.setFreeze (j); e.setBloom (0.6, p[1], lp (p[3], 0.2, 6)); e.set (p[0], 4, p[2], 0.35); }, AjoF()); } },
        { "turpoama", "Turpoama", { K, H, { "Nousu", "%", .4 }, { "Herkkyys", "%", .6 } }, true, 0.72, false, [] { return sov<Turpoama> (Val(), KFX_ASETA e.setMix (1); e.setFreeze (j); e.setSwell (lp (p[2], 0.1, 4), p[3], 0); e.set (p[0], lp (p[1], 0.8, 14), 0.55, 0.3); }, AjoF()); } },
        { "kuoro", "Kuorokaiku", { H, { "Vokaali", "%", .3 }, L, { "Korkeus", "s", .5 } }, false, 0.39, false, [] { return sov<Kuorokaiku> (Val(), KFX_ASETA e.setMix (1); e.setChoir (p[1], p[2], 0.15, 0.9, st (p[3]), 0.2); e.set (0.75, lp (p[0], 1, 14), 0.6, 0.3); }, AjoF()); } },
        { "katedraali", "Katedraali", { H, { "Liuku", "s", .52 }, { "Paluu", "%", .6 }, { "Ajelu", "%", .3 } }, true, 0.56, false, [] { return sov<Katedraali> (Val(), KFX_ASETA e.setMix (1); e.setFreeze (j); e.setVector ((p[1] - 0.5) * 24, p[2], p[3]); e.set (0.8, lp (p[0], 1.5, 16), 0.55, 0.3); }, AjoF()); } },
        { "tummatahti", "Tumma tähti", { H, { "Sävel 1", "s", 0 }, { "Sävel 2", "s", .792 }, { "Murska", "%", .3 } }, true, 0.97, false, [] { return sov<TummaTahti> (Val(), KFX_ASETA e.setMix (1); e.setFreeze (j); e.setPitch (st (p[1]), st (p[2])); e.setDark (p[3], -0.2, 0.3); e.set (0.85, lp (p[0], 1.5, 16), 0.4); }, AjoF()); } },
        { "spektri", "Spektrikaiku", { H, { "Shimmer", "%", .3 }, { "Resonanssi", "%", .4 }, { "Sileys", "%", .5 } }, true, 0.32, false, [] { return sov<Spektrikaiku> (Val(), KFX_ASETA e.setShimmer (p[1], 12); e.setResonance (p[2]); e.setSmooth (p[3]); e.setFreeze (j); e.set (lp (p[0], 0.6, 20), 0, 0.1, 0.9, 1); }, AjoF()); } },
        { "meri", "Meri", { K, { "Syvyys", "%", .4 }, { "Vaahto", "%", .3 }, { "Vuorovesi", "%", .3 } }, false, 0.74, false, [] { return sov<Meri> (Val(), KFX_ASETA const int i = p[1] >= p[2] && p[1] >= p[3] ? 0 : p[2] >= p[3] ? 1 : 2; e.setMacro (i, p[1 + i]); e.set (p[0], 0.35 + 0.5 * p[0], 0.5, 10, 1); }, AjoF()); } },
        { "valo", "Valo", { K, H, { "Kaaos", "%", .4 }, { "Illuusio", "%", .2 } }, false, 0.51, false, [] { return sov<Valo> (Val(), KFX_ASETA e.setVintage (0.35); e.setMap (0.35, 0.6); e.setChaos (p[2]); e.setAutopilot (0.25 * p[2]); e.setIllusion (p[3]); e.set (p[0], p[1], 0.55, 8, 1); }, AjoF()); } },
        { "toisaalla", "Toisaalla", { { "Toisaalla", "%", .5 }, H, K, { "Sävel", "s", .5 } }, false, 0.48, false, [] { return sov<Toisaalla> (Val(), KFX_ASETA e.set (p[0], p[1], p[2], st (p[3]), 0.3, 0.0, 1.0); }, AjoF()); } },
        { "luola", "Luola", { K, H, { "Vääntö", "%", .4 }, { "Laite", "artefakti|peili|repeämä|kaskadi|parvi", .3 } }, false, 0.77, false, [] { return sov<Luola> (Val(), KFX_ASETA e.setDevices (lista (p[3], 5), -1); e.setMods (0.2, 0.3, 0.8, 0.3); e.set (p[0], p[1], 0.55, p[2], 1); }, AjoF()); } },
    };
    return v;
}
#undef KFX_ASETA
} // namespace ek

enum EfektiPaikka { epVari = 0, epLiike, epOuto, epViive, epKaiku, kEfektiPaikat };
inline const std::vector<EfektiKuvaus>& efektit (int paikka) { return paikka == epVari ? ek::vari() : paikka == epLiike ? ek::liike() : paikka == epOuto ? ek::outo() : paikka == epViive ? ek::viive() : ek::kaiku(); }
inline const char* efektiPaikanNimi (int p) { static const char* n[] = { "VÄRI", "LIIKE", "OUTO", "VIIVE", "KAIKU" }; return n[std::clamp (p, 0, 4)]; }
inline const char* efektiPaikanTunnus (int p) { static const char* n[] = { "vari", "liike", "outo", "viive", "kaiku" }; return n[std::clamp (p, 0, 4)]; }
// efekti: 0 = pois, muuten listan järjestysnumero + 1
inline const EfektiKuvaus* efektiKuvaus (int paikka, int efekti) { const auto& v = efektit (paikka); return efekti < 1 || efekti > (int) v.size() ? nullptr : &v[(size_t) efekti - 1]; }
inline std::string nupinArvo (const Nuppi& n, double v)
{
    char b[16]; const std::string l = n.laji;
    if (l.empty()) return "";
    if (l == "t") return ek::jakoNimi (v);
    if (l == "b") { std::snprintf (b, 16, "%d", (int) std::lround ((v - 0.5) * 200)); return b; }
    if (l == "s") { std::snprintf (b, 16, "%+d", (int) ek::st (v)); return b; }
    if (l == "%") { std::snprintf (b, 16, "%d", (int) std::lround (v * 100)); return b; }
    std::vector<std::string> o; std::stringstream s (l); std::string w; while (std::getline (s, w, '|')) o.push_back (w); return o[(size_t) ek::lista (v, (int) o.size())];
}

struct EfektiTila
{
    struct Paikka { int efekti = 0; double maara = 0.3; std::array<double, 4> p { .5, .5, .5, .5 }; bool jaada = false; };
    std::array<Paikka, kEfektiPaikat> paikka;
    void valitse (int i, int efekti) { auto& q = paikka[(size_t) i]; q.efekti = efekti; if (auto* k = efektiKuvaus (i, efekti)) for (size_t a = 0; a < 4; ++a) q.p[a] = k->nuppi[a].oletus; }
    std::string teksti() const
    {
        std::string o; char b[24]; for (int i = 0; i < kEfektiPaikat; ++i) { const auto& q = paikka[(size_t) i]; const auto* k = efektiKuvaus (i, q.efekti); if (k == nullptr) continue;
            o += (o.empty() ? "" : " ") + std::string (efektiPaikanTunnus (i)) + "=" + k->tunnus; std::snprintf (b, 24, ":%.4g:", q.maara); o += b; for (size_t a = 0; a < 4; ++a) { std::snprintf (b, 24, a ? ",%.4g" : "%.4g", q.p[a]); o += b; } if (q.jaada) o += ":jaa"; }
        return o;
    }
    // tuntematon efekti ohitetaan; nupit, joita ei mainita, saavat efektin oletukset
    static EfektiTila lue (const std::string& t)
    {
        EfektiTila e; std::stringstream s (t); std::string w;
        while (s >> w) for (int i = 0; i < kEfektiPaikat; ++i)
        {
            const std::string alku = std::string (efektiPaikanTunnus (i)) + "="; if (w.compare (0, alku.size(), alku) != 0) continue;
            std::stringstream q (w.substr (alku.size())); std::string id, m, n, j; std::getline (q, id, ':'); std::getline (q, m, ':'); std::getline (q, n, ':'); std::getline (q, j, ':');
            const auto& v = efektit (i); for (size_t x = 0; x < v.size(); ++x) if (id == v[x].tunnus)
            { e.valitse (i, (int) x + 1); auto& c = e.paikka[(size_t) i]; if (! m.empty()) c.maara = std::clamp (std::atof (m.c_str()), 0.0, 1.0); std::stringstream y (n); std::string z; for (size_t a = 0; a < 4 && std::getline (y, z, ','); ++a) if (! z.empty()) c.p[a] = std::clamp (std::atof (z.c_str()), 0.0, 1.0); c.jaada = j == "jaa"; }
        }
        return e;
    }
};

class Efektiketju
{
public:
    ~Efektiketju() { for (auto& p : paikka) { delete p.tuleva.exchange (nullptr); delete p.roska.exchange (nullptr); delete p.nyt; } }
    // viestisäie, ääni pysäytettynä
    void prepare (double sampleRate)
    {
        kello.fs = fs = sampleRate; for (auto& p : paikka) { delete p.tuleva.exchange (nullptr); delete p.roska.exchange (nullptr); delete p.nyt; p.nyt = nullptr; p.rakennettu = 0; p.g = 0; p.m = 0; }
        rakenna (viimeisin); for (auto& p : paikka) { p.nyt = p.tuleva.exchange (nullptr); p.g = 1; }
    }
    // viestisäie: luo efektit, jotka ovat vaihtuneet. Kutsu usein (ajastin); halpa, kun mikään ei muutu
    void rakenna (const EfektiTila& t)
    {
        viimeisin = t;
        for (int i = 0; i < kEfektiPaikat; ++i)
        {
            auto& p = paikka[(size_t) i]; delete p.roska.exchange (nullptr); const int e = efektiKuvaus (i, t.paikka[(size_t) i].efekti) ? t.paikka[(size_t) i].efekti : 0;
            if (e == p.rakennettu) continue;
            auto* n = new Olio; n->efekti = e; if (auto* k = efektiKuvaus (i, e)) { n->kuvaus = k; n->e = k->tee(); n->e->prepare (fs); }
            p.rakennettu = e; delete p.tuleva.exchange (n);
        }
    }
    void aseta (const EfektiTila& t) { tila = t; pakko = true; }
    void nuotit (const int* n, int c) { kello.n = std::min (c, 8); for (int i = 0; i < kello.n; ++i) kello.nuotti[i] = n[i]; ++kello.muutos; pakko = true; }      // järjestettynä matalimmasta
    void nuottiAlkoi (int n) { kello.uusin = n; ++kello.muutos; pakko = true; }
    void aika (double ppq, double bpm) { kello.ppq = ppq; if (bpm != kello.bpm) { kello.bpm = bpm; pakko = true; } inc = bpm / 60.0 / fs; }

    void insertit (double& l, double& r) { paivita(); for (int i = 0; i < epViive; ++i) { auto& p = paikka[(size_t) i]; if (! soi (p)) continue; double a = l, b = r; p.nyt->e->aja (a, b, kello); sekoita (p, l, r, a, b); } kello.ppq += inc; }
    // lähetys sisään, viiveen ja kaiun märkä ulos (viive syöttää myös kaikua)
    void lahetys (double& l, double& r)
    {
        double vl = 0, vr = 0, kl = l, kr = r; auto &v = paikka[epViive], &k = paikka[epKaiku];
        if (soi (v)) { double a = l, b = r; v.nyt->e->aja (a, b, kello); const double g = v.g * v.m * v.nyt->kuvaus->taso; vl = a * g; vr = b * g; siisti (vl, vr); kl += 0.35 * vl; kr += 0.35 * vr; }
        l = 1.3 * vl; r = 1.3 * vr;
        if (soi (k)) { double a = kl, b = kr; k.nyt->e->aja (a, b, kello); const double g = 1.5 * k.g * k.m * k.nyt->kuvaus->taso; a *= g; b *= g; siisti (a, b); l += a; r += b; }
    }
    void process (double& l, double& r) { insertit (l, r); double a = l, b = r; lahetys (a, b); l += a; r += b; }
    int soiva (int i) const { const auto* n = paikka[(size_t) i].nyt; return n ? n->efekti : 0; }

private:
    struct Olio { int efekti = 0; const EfektiKuvaus* kuvaus = nullptr; std::unique_ptr<Efekti> e; };
    struct Paikka { std::atomic<Olio*> tuleva { nullptr }, roska { nullptr }; Olio* nyt = nullptr; int rakennettu = 0; double g = 0, m = 0; };
    bool soi (const Paikka& p) const { return p.nyt != nullptr && p.nyt->e != nullptr; }
    static double katto (double x) { const double a = std::abs (x); return a < 1 ? x : std::copysign (1 + std::tanh (a - 1), x); }     // resonaattorit voivat soida kovaa
    static void siisti (double& a, double& b) { if (! std::isfinite (a) || ! std::isfinite (b)) a = b = 0; }
    static void sekoita (const Paikka& p, double& l, double& r, double a, double b)
    {
        siisti (a, b); const double t = p.nyt->kuvaus->taso;
        if (p.nyt->kuvaus->taysi) { const double u = 1 + (t - 1) * p.m; l += p.g * (a * u - l); r += p.g * (b * u - r); return; }
        const double k = 1 - p.g * std::max (0.0, 2 * p.m - 1), v = p.g * std::min (1.0, 2 * p.m); l = l * k + katto (a * t) * v; r = r * k + katto (b * t) * v;      // 50 % = molemmat täysillä
    }
    void paivita()
    {
        for (size_t i = 0; i < paikka.size(); ++i)
        {
            auto& p = paikka[i]; const bool vaihto = p.tuleva.load (std::memory_order_relaxed) != nullptr;
            if (vaihto) { p.g -= askel(); if (p.g <= 0 || ! soi (p)) { p.g = 0; if (p.roska.load() == nullptr) { p.roska = p.nyt; p.nyt = p.tuleva.exchange (nullptr); pakko = true; } } }
            else if (p.g < 1) p.g = std::min (1.0, p.g + askel());
            p.m += 0.002 * (tila.paikka[i].maara - p.m);
        }
        if (--ctl < 0 || pakko)
        {
            ctl = 63; const bool kaikki = pakko; pakko = false;
            for (size_t i = 0; i < paikka.size(); ++i) { auto& p = paikka[i]; if (soi (p) && (kaikki || (p.nyt->kuvaus->taysi && std::abs (p.m - tila.paikka[i].maara) > 1e-4))) p.nyt->e->aseta (p.nyt->kuvaus->taysi ? p.m : 1.0, tila.paikka[i].p.data(), tila.paikka[i].jaada, kello); }
        }
    }
    double askel() const { return 1.0 / (0.015 * fs); }
    double fs = 48000, inc = 0; int ctl = 0; bool pakko = true; EfektiKello kello; EfektiTila tila, viimeisin; std::array<Paikka, kEfektiPaikat> paikka;
};
} // namespace kfx
