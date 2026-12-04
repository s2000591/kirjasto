#pragma once
// Pedaalikaiut (ei JUCEa), nimiavaruus kfx. Tunnettujen kaikupedaalien ideoita, joita Reverbs.h:ssa ei vielä ollut.
// Kaikki ovat omia toteutuksia julkisten kuvausten pohjalta, eivät emulaatioita.
//
//   Turpoama        Strymon BigSky Swell: kaiku (ja halutessa kuiva) turpoaa sisään jokaisesta uudesta iskusta
//   Kukinta         Strymon BigSky Bloom: kaiun perään pitkä diffuusi takaisinkytketty silmukka, joka kasvaa ja "kukkii"
//   Kuorokaiku      Strymon BigSky Chorale: kaiun häntä laulaa vokaaliformanttien kautta (kfx::Tulivuoren Vokaalit)
//   Epalineaarinen  AMS RMX16 Nonlin / BigSky Nonlinear: tiheä hanapurske muotoillulla verholla: portti, takaperin,
//                   laskeva ja suhahdus
//   Katedraali      Meris Mercury7 Cathedra -henkinen: kaiun häntä liukuu sävelkorkeudessa joka kierroksella (vektori)
//   TummaTahti      Old Blood Noise Dark Star -henkinen: kaksi sävelsiirtoa kaiun eteen, pad-kaiku, murskain ja suodin
//   Murska          Eventide MangledVerb -henkinen: kaiku säröön, särö kaikuun tai molemmat
//
// Yhteistä: prepare(fs), setterit blokin välein, process(l, r) yksi stereonäyte paikallaan, setMix(0..1).
// Märällä on pehmeä katto (rv::WetGuard).
#include "Reverbs.h"
#include "Resonators.h"

namespace kfx
{
namespace pk
{
// Kaiun runko: tulon diffuusio (4 allpassia kanavaa kohti) + 8-linjainen FDN (rv::Fdn8)
struct Hanta
{
    void prepare (double sampleRate, uint32_t seed = 7)
    {
        fs = sampleRate;
        for (auto& c : ap) for (auto& a : c) a.allocate ((int) (0.03 * fs));
        fdn.prepare (fs, 0.2, seed);
        set (0.6, 3.0, 6000, 0.3);
        fdn.jumpToTargets();
    }
    void clear() { for (auto& c : ap) for (auto& a : c) a.clear(); fdn.clear(); }
    // size 0..1, t60 s, vaimennus Hz, modulaatio 0..1
    void set (double size, double t60, double dampHz, double mod)
    {
        const double sz = std::clamp (size, 0.0, 1.0);
        fdn.setLengthsScale (0.35 + 1.9 * sz);
        t60s = t60; damp = dampHz;
        fdn.setDecay (frozen ? 1e5 : t60, dampHz);
        fdn.setMod (mod * 0.004 * fs, 0.2 + 0.9 * mod);
        static const double ms[4] = { 4.7, 3.6, 12.7, 9.3 };
        for (int c = 0; c < 2; ++c)
            for (int i = 0; i < 4; ++i)
            {
                ap[c][i].setLen ((int) (ms[i] * (c ? 1.07 : 1.0) * (0.5 + 0.9 * sz) * 0.001 * fs));
                ap[c][i].g = 0.62f;
            }
    }
    // jäädytys: tulo kiinni, häntä ikuinen (pehmeä leikkuri pitää rajoissa)
    void setFreeze (bool f) { if (f == frozen) return; frozen = f; fdn.setSaturate (f); fdn.setDecay (f ? 1e5 : t60s, damp); }
    void process (float inL, float inR, float& oL, float& oR)
    {
        float x[2] = { frozen ? 0.0f : inL, frozen ? 0.0f : inR };
        for (int c = 0; c < 2; ++c) for (auto& a : ap[c]) x[c] = a.tick (x[c]);
        fdn.process (x[0], x[1], oL, oR);
    }
    double fs = 48000, t60s = 3, damp = 6000;
    bool frozen = false;
    rv::Allpass ap[2][4];
    rv::Fdn8 fdn;
};

inline double dampHzOf (double tone) { return 1200.0 * std::pow (14.0, std::clamp (tone, 0.0, 1.0)); }   // 1,2 – 17 kHz
} // namespace pk

// ===========================================================================
// Turpoama (Swell): jokainen uusi isku käynnistää turpoamisen. Kaiun tulo (ja halutessa kuiva ääni märän mukana)
// nousee nollasta täyteen ajassa Nousu. Kun soitto hiljenee, turpoama nollautuu seuraavaa iskua varten.
//   setSwell(nousu s 0,05–4, herkkyys 0..1, kuiva märkään 0..1)  kuiva märkään: turvonnut kuiva lisätään märkään
//                   (Mix täysin märälle = klassinen "volume swell" -soundi ilman kuivaa iskua)
//   set(koko, decay s, sävy, modulaatio), setFreeze, setMix
// ===========================================================================
class Turpoama
{
public:
    void prepare (double sampleRate)
    {
        fs = sampleRate; t.prepare (fs, 11); guard.prepare (fs);
        fastA = 1.0 - std::exp (-1.0 / (0.002 * fs)); fastR = std::exp (-1.0 / (0.03 * fs));
        slowA = 1.0 - std::exp (-1.0 / (0.25 * fs));
        reset();
    }
    void reset() { t.clear(); envF = envS = 0; g = 0; armed = true; }
    void set (double size, double decaySec, double tone, double mod) { t.set (size, decaySec, pk::dampHzOf (tone), mod); }
    void setSwell (double riseSec, double sens, double dryIntoWet)
    {
        rise = std::clamp (riseSec, 0.02, 6.0); thr = 0.25 * std::pow (10.0, -3.0 * std::clamp (sens, 0.0, 1.0));
        dryW = std::clamp (dryIntoWet, 0.0, 1.0);
    }
    void setFreeze (bool f) { t.setFreeze (f); }
    void setMix (double m) { mix = std::clamp (m, 0.0, 1.0); }
    double swellGain() const { return g; }

    void process (float& l, float& r)
    {
        const double pk = std::max (std::abs ((double) l), std::abs ((double) r));
        envF = pk > envF ? envF + fastA * (pk - envF) : envF * fastR;
        envS += slowA * (envF - envS);
        // uusi isku: nopea verho hyppää selvästi hitaan yli -> turpoama alusta
        // laukaisu vain nousevalla reunalla: aseistetaan uudelleen, kun iskun alku on ohi
        if (armed && envF > thr && envF > 2.2 * envS + 0.3 * thr) { g = 0; armed = false; }
        if (! armed && envF < 1.3 * envS + 0.1 * thr) armed = true;
        if (envF < 0.3 * thr) g = std::max (0.0, g - 1.0 / (0.08 * fs));          // hiljaisuus: vapautus
        else g = std::min (1.0, g + 1.0 / (rise * fs));
        const double sh = g * g * (3.0 - 2.0 * g);                                   // pehmeä S-käyrä
        float wl, wr;
        t.process ((float) (l * sh), (float) (r * sh), wl, wr);
        wl = (float) (wl + dryW * sh * l); wr = (float) (wr + dryW * sh * r);
        guard.process (wl, wr);
        l = (float) ((1.0 - mix) * l + mix * wl);
        r = (float) ((1.0 - mix) * r + mix * wr);
    }

private:
    double fs = 48000, rise = 0.6, thr = 0.01, dryW = 0.8, mix = 0.5;
    double envF = 0, envS = 0, fastA = 0.1, fastR = 0.999, slowA = 0.001, g = 0;
    bool armed = true;
    pk::Hanta t;
    rv::WetGuard guard;
};

// ===========================================================================
// Kukinta (Bloom): kaiun häntä syötetään pitkään diffuusiin silmukkaan (viive + 3 allpassia + sävy), joka kierrättää
// sitä itsessään kanavalta toiselle. Feedback kasvattaa ja pidentää häntää, ja kukinta-verho tuo silmukan esiin
// hitaasti, joten kaiku paisuu vasta soiton jälkeen.
//   set(koko, decay s, sävy, modulaatio)
//   setBloom(pituus 0..1 = silmukka 80–900 ms, feedback 0..1, kukinta s 0,1–6 (kuinka hitaasti silmukka nousee))
// ===========================================================================
class Kukinta
{
public:
    void prepare (double sampleRate)
    {
        fs = sampleRate; t.prepare (fs, 13); guard.prepare (fs);
        for (int c = 0; c < 2; ++c) { loop[c].allocate ((int) (1.0 * fs)); for (auto& a : ad[c]) a.allocate ((int) (0.12 * fs)); }
        envA = 1.0 - std::exp (-1.0 / (0.01 * fs)); envR = std::exp (-1.0 / (0.2 * fs));
        reset();
    }
    void reset() { t.clear(); for (int c = 0; c < 2; ++c) { loop[c].clear(); for (auto& a : ad[c]) a.clear(); lp[c] = 0; } env = 0; bloom = 0; }
    void set (double size, double decaySec, double tone, double mod)
    {
        t.set (size, decaySec, pk::dampHzOf (tone), mod);
        aLp = 1.0 - std::exp (-2.0 * rv::kPi * pk::dampHzOf (tone) * 0.7 / fs);
    }
    void setBloom (double length, double feedback, double bloomSec)
    {
        len = (0.08 + 0.82 * std::clamp (length, 0.0, 1.0)) * fs;
        fb = std::clamp (feedback, 0.0, 1.0); bloomR = 1.0 / (std::clamp (bloomSec, 0.1, 8.0) * fs);
        static const double ms[3] = { 31.0, 47.0, 71.0 };
        for (int c = 0; c < 2; ++c) for (int i = 0; i < 3; ++i) { ad[c][i].setLen ((int) (ms[i] * (c ? 1.09 : 1.0) * (0.5 + length) * 0.001 * fs)); ad[c][i].g = 0.6f; }
    }
    void setFreeze (bool f) { t.setFreeze (f); frozen = f; }
    void setMix (double m) { mix = std::clamp (m, 0.0, 1.0); }

    void process (float& l, float& r)
    {
        const double pk = std::max (std::abs ((double) l), std::abs ((double) r));
        env = pk > env ? env + envA * (pk - env) : env * envR;
        // kukinta nousee, kun soitto hiljenee, ja painuu kun uutta tulee
        bloom = env > 0.05 ? std::max (0.0, bloom - 4.0 * bloomR) : std::min (1.0, bloom + bloomR);
        // Silmukka kierrättää kaiun häntää itsessään (ei takaisin kaikuun, jonka oma vahvistus on pitkällä decaylla
        // suuri): kierrosvahvistus alle 0,95, joten täysikin feedback kukkii pitkään mutta vaimenee lopulta
        const double gLoop = 0.95 * fb * (0.35 + 0.65 * bloom);
        float wl, wr;
        t.process (l, r, wl, wr);
        const float w[2] = { wl, wr };
        double o[2];
        for (int c = 0; c < 2; ++c)
        {
            float x = loop[c].getf (len);
            for (auto& a : ad[c]) x = a.tick (x);
            lp[c] += aLp * (x - lp[c]);
            o[c] = lp[c];
        }
        // ristiin: vasemman silmukan kierto jatkuu oikealla ja päinvastoin (leveys)
        for (int c = 0; c < 2; ++c) loop[c].push ((float) (0.5 * w[c] + gLoop * std::tanh (o[1 - c])));
        const double og = (0.5 + 1.5 * bloom) * fb;
        float ol = (float) (wl + og * o[0]), orr = (float) (wr + og * o[1]);
        guard.process (ol, orr);
        l = (float) ((1.0 - mix) * l + mix * ol);
        r = (float) ((1.0 - mix) * r + mix * orr);
    }

private:
    double fs = 48000, len = 20000, fb = 0.5, bloomR = 1e-5, aLp = 0.3, mix = 0.5, env = 0, envA = 0.01, envR = 0.999, bloom = 0;
    double lp[2] {};
    bool frozen = false;
    pk::Hanta t;
    rv::Delay loop[2];
    rv::Allpass ad[2][3];
    rv::WetGuard guard;
};

// ===========================================================================
// Kuorokaiku (Chorale): kaiun häntä kulkee kolmen formanttisuotimen läpi (kfx::Tulivuori, Vokaalit a–e–i–o–u),
// joten häntä laulaa. Vokaali liikkuu LFO:lla tai soiton voimakkuuden mukaan.
//   set(koko, decay s, sävy, modulaatio)
//   setChoir(vokaali 0..1 (a → e → i → o → u), liike 0..1, nopeus Hz, kuoro 0..1 (formantit vs tavallinen häntä),
//            korkeus st −12..12 (formanttien siirto: matala = miesääni, ylös = lapsikuoro), dynaaminen 0..1)
// ===========================================================================
class Kuorokaiku
{
public:
    void prepare (double sampleRate)
    {
        fs = sampleRate; t.prepare (fs, 17); guard.prepare (fs);
        voc.prepare (fs); voc.loadBank (1); voc.setGlide (0.08); voc.setSpread (0.6); voc.setMix (1.0);
        envA = 1.0 - std::exp (-1.0 / (0.01 * fs)); envR = std::exp (-1.0 / (0.4 * fs));
        reset();
    }
    void reset() { t.clear(); voc.reset(); ph = 0; env = 0; }
    void set (double size, double decaySec, double tone, double mod) { t.set (size, decaySec, pk::dampHzOf (tone), mod); }
    void setChoir (double vowel, double motion, double rateHz, double choir, double heightSt, double dynamic)
    {
        vow = std::clamp (vowel, 0.0, 1.0); depth = std::clamp (motion, 0.0, 1.0); rate = std::clamp (rateHz, 0.01, 8.0);
        amt = std::clamp (choir, 0.0, 1.0); voc.setTranspose (std::clamp (heightSt, -12.0, 12.0)); dyn = std::clamp (dynamic, 0.0, 1.0);
    }
    void setFreeze (bool f) { t.setFreeze (f); }
    void setMix (double m) { mix = std::clamp (m, 0.0, 1.0); }

    void process (float& l, float& r)
    {
        const double pk = std::max (std::abs ((double) l), std::abs ((double) r));
        env = pk > env ? env + envA * (pk - env) : env * envR;
        if (--ctl <= 0)
        {
            ctl = 32;
            ph += 32.0 * rate / fs; ph -= std::floor (ph);
            const double v = vow + 0.5 * depth * std::sin (2.0 * rv::kPi * ph) + dyn * std::min (1.0, 4.0 * env) - 0.5 * dyn;
            voc.setMacro (std::clamp (v, 0.0, 1.0));
        }
        float wl, wr;
        t.process (l, r, wl, wr);
        float fl = wl, fr = wr;
        voc.process (fl, fr);
        float ol = (float) ((1.0 - amt) * wl + amt * 1.6 * fl), orr = (float) ((1.0 - amt) * wr + amt * 1.6 * fr);
        guard.process (ol, orr);
        l = (float) ((1.0 - mix) * l + mix * ol);
        r = (float) ((1.0 - mix) * r + mix * orr);
    }

private:
    double fs = 48000, vow = 0, depth = 0.5, rate = 0.2, amt = 0.8, dyn = 0, mix = 0.5, ph = 0, env = 0, envA = 0.01, envR = 0.999;
    int ctl = 0;
    pk::Hanta t;
    Tulivuori voc;
    rv::WetGuard guard;
};

// ===========================================================================
// Epalineaarinen (Nonlinear): tiheä hanapurske (16–96 hanaa satunnaisissa kohdissa ajassa T, kanavilla omat)
// muotoillulla verholla. Tulo sumennetaan ensin kolmella allpassilla, joten purske on tiheä eikä rakeinen.
//   setShape(0 Portti (tasainen ja jyrkkä katkaisu, 80-luvun rumpukaiku), 1 Takaperin (nouseva), 2 Laskeva, 3 Suhahdus)
//   set(aika s 0,05–1,2, tiheys 0..1, diffuusio 0..1, sävy 0..1, leveys 0..1)
// ===========================================================================
class Epalineaarinen
{
public:
    static constexpr int kMaxTaps = 96;
    void prepare (double sampleRate, uint32_t seed = 3)
    {
        fs = sampleRate; sd = seed; guard.prepare (fs);
        for (int c = 0; c < 2; ++c) { buf[c].allocate ((int) (1.3 * fs)); for (auto& a : ap[c]) a.allocate ((int) (0.02 * fs)); }
        dirty = true; reset();
    }
    void reset() { for (int c = 0; c < 2; ++c) { buf[c].clear(); for (auto& a : ap[c]) a.clear(); lp[c] = 0; } }
    void setShape (int s) { if (s != shape) { shape = std::clamp (s, 0, 3); dirty = true; } }
    void set (double timeSec, double density, double diffusion, double tone, double width)
    {
        const double tt = std::clamp (timeSec, 0.05, 1.2), dn = std::clamp (density, 0.0, 1.0), wd = std::clamp (width, 0.0, 1.0);
        if (tt != T || dn != dens || wd != wid) { T = tt; dens = dn; wid = wd; dirty = true; }
        diff = std::clamp (diffusion, 0.0, 1.0);
        aLp = 1.0 - std::exp (-2.0 * rv::kPi * pk::dampHzOf (tone) / fs);
    }
    void setMix (double m) { mix = std::clamp (m, 0.0, 1.0); }

    void process (float& l, float& r)
    {
        if (dirty) build();
        const float in[2] = { l, r };
        double o[2];
        for (int c = 0; c < 2; ++c)
        {
            float x = in[c];
            for (auto& a : ap[c]) { a.g = (float) (0.35 + 0.35 * diff); x = a.tick (x); }
            buf[c].push ((float) ((1.0 - diff) * in[c] + diff * x));
            double s = 0;
            for (int k = 0; k < K; ++k) s += tg[c][k] * buf[c].getf (td[c][k]);
            lp[c] += aLp * (s - lp[c]);
            o[c] = lp[c];
        }
        // leveys: 0 = mono
        const double m = 0.5 * (o[0] + o[1]), sdf = 0.5 * (o[0] - o[1]) * wid;
        float ol = (float) (m + sdf), orr = (float) (m - sdf);
        guard.process (ol, orr);
        l = (float) ((1.0 - mix) * l + mix * ol);
        r = (float) ((1.0 - mix) * r + mix * orr);
    }

private:
    void build()
    {
        dirty = false;
        K = 16 + (int) std::lround (dens * (kMaxTaps - 16));
        for (int c = 0; c < 2; ++c)
        {
            rv::Rng rg (sd * 31u + (uint32_t) c * 977u + 5u);
            double sum = 0;
            for (int k = 0; k < K; ++k)
            {
                const double x = (k + rg.uni()) / K;      // kerrostettu satunnainen paikka 0..1
                td[c][k] = std::max (3.0, x * T * fs);
                double env;
                switch (shape)
                {
                    default:
                    case 0: env = x < 0.85 ? 1.0 : 1.0 - (x - 0.85) / 0.15 * 0.9; break;            // portti
                    case 1: env = 0.05 + 0.95 * x * x; break;                                         // takaperin
                    case 2: env = std::pow (1.0 - x, 1.5); break;                                     // laskeva
                    case 3: env = std::sin (rv::kPi * std::pow (x, 0.6)); break;                      // suhahdus
                }
                tg[c][k] = env * (rg.uni() < 0.5 ? -1.0 : 1.0) * (0.7 + 0.3 * rg.uni());
                sum += tg[c][k] * tg[c][k];
            }
            const double n = 1.0 / std::sqrt (std::max (1e-9, sum));
            for (int k = 0; k < K; ++k) tg[c][k] *= n * 1.4;
        }
        static const double ms[3] = { 1.3, 2.9, 4.1 };
        for (int c = 0; c < 2; ++c) for (int i = 0; i < 3; ++i) ap[c][i].setLen ((int) (ms[i] * (c ? 1.13 : 1.0) * 0.001 * fs));
    }
    double fs = 48000, T = 0.35, dens = 0.6, diff = 0.6, wid = 0.8, aLp = 0.5, mix = 0.5, lp[2] {};
    double td[2][kMaxTaps] {}, tg[2][kMaxTaps] {};
    int K = 48, shape = 0;
    uint32_t sd = 3;
    bool dirty = true;
    rv::Delay buf[2];
    rv::Allpass ap[2][3];
    rv::WetGuard guard;
};

// ===========================================================================
// Katedraali: kaiun häntä kulkee sävelsiirron kautta takaisin kaikuun, joten jokainen kierros liukuu vektorin
// verran ylös tai alas. Pienet vektorit (alle puolisävel) tekevät hitaan, laulavan liukuman, isot portaita.
//   set(koko, decay s, sävy, modulaatio)
//   setVector(vektori st −12..12, määrä 0..1 (kuinka paljon siirtyvää häntää palaa), ajelehtiminen 0..1 (vektori
//             huojuu hitaasti, kuin kuoro joka ei pysy vireessä))
// ===========================================================================
class Katedraali
{
public:
    void prepare (double sampleRate)
    {
        fs = sampleRate; t.prepare (fs, 23); guard.prepare (fs);
        for (auto& p : ps) p.prepare (fs, 0.08);
        agcA = 1.0 - std::exp (-1.0 / (0.01 * fs)); agcR = std::exp (-1.0 / (0.5 * fs));
        dcA = 1.0 - std::exp (-2.0 * rv::kPi * 25.0 / fs);
        reset();
    }
    void reset() { t.clear(); for (auto& p : ps) p.clear(); fbS[0] = fbS[1] = 0; ph = 0; agcEnv = 0; dcLp[0] = dcLp[1] = 0; }
    void set (double size, double decaySec, double tone, double mod) { t.set (size, decaySec, pk::dampHzOf (tone), mod); }
    void setVector (double st, double amount, double drift) { vec = std::clamp (st, -12.0, 12.0); amt = std::clamp (amount, 0.0, 1.0); drf = std::clamp (drift, 0.0, 1.0); }
    void setFreeze (bool f) { t.setFreeze (f); }
    void setMix (double m) { mix = std::clamp (m, 0.0, 1.0); }

    void process (float& l, float& r)
    {
        if (--ctl <= 0)
        {
            ctl = 64;
            ph += 64.0 * 0.07 / fs; ph -= std::floor (ph);
            const double v = vec + drf * 0.6 * std::sin (2.0 * rv::kPi * ph);
            ps[0].setRatio (std::pow (2.0, v / 12.0));
            ps[1].setRatio (std::pow (2.0, (v + drf * 0.08) / 12.0));
        }
        float wl, wr;
        t.process ((float) (l + fbS[0]), (float) (r + fbS[1]), wl, wr);
        // Takaisinkytkentä kulkee kaiun läpi, jonka oma vahvistus voi pitkällä decaylla olla yli 1. Silmukka pidetään
        // vakaana tasonsäätimellä: kun häntä nousee yli kohdetason, takaisinkytkentä pienenee (ei jumiudu soimaan).
        const double lv = std::max (std::abs ((double) wl), std::abs ((double) wr));
        agcEnv = lv > agcEnv ? agcEnv + agcA * (lv - agcEnv) : agcEnv * agcR;
        const double agc = agcEnv > 0.25 ? 0.25 / agcEnv : 1.0;
        for (int c = 0; c < 2; ++c)
        {
            const double v = ps[c].tick (c ? wr : wl);
            dcLp[c] += dcA * (v - dcLp[c]);
            fbS[c] = (float) (0.7 * amt * agc * std::tanh (v - dcLp[c]));
        }
        float ol = (float) (wl + 0.5 * amt * fbS[0]), orr = (float) (wr + 0.5 * amt * fbS[1]);
        guard.process (ol, orr);
        l = (float) ((1.0 - mix) * l + mix * ol);
        r = (float) ((1.0 - mix) * r + mix * orr);
    }

private:
    double fs = 48000, vec = 0.3, amt = 0.6, drf = 0.3, mix = 0.5, ph = 0, agcEnv = 0, agcA = 0.01, agcR = 0.999, dcA = 0.003;
    double dcLp[2] {};
    float fbS[2] {};
    int ctl = 0;
    pk::Hanta t;
    rv::PitchShift ps[2];
    rv::WetGuard guard;
};

// ===========================================================================
// TummaTahti: kaksi sävelsiirtoa kaiun eteen (esim. −12 ja +7), iso pad-kaiku, murskain (näytetaajuus ja bitit)
// märälle ja yhden nupin suodin (vasemmalle alipäästö, oikealle ylipäästö). Pehmeä: märkä nousee hitaasti.
//   set(koko, decay s, modulaatio)
//   setPitch(sävel 1 st, sävel 2 st (−24..24), 0 = siirtämätön ääni mukana)
//   setDark(murska 0..1, suodin −1..1, pehmeä 0..1 (märän nousuaika 0–3 s))
// ===========================================================================
class TummaTahti
{
public:
    void prepare (double sampleRate)
    {
        fs = sampleRate; t.prepare (fs, 29); guard.prepare (fs);
        for (auto& p : ps1) p.prepare (fs, 0.07);
        for (auto& p : ps2) p.prepare (fs, 0.09);
        envA = 1.0 - std::exp (-1.0 / (0.005 * fs)); envR = std::exp (-1.0 / (0.15 * fs));
        reset();
    }
    void reset() { t.clear(); for (auto& p : ps1) p.clear(); for (auto& p : ps2) p.clear(); for (auto& s : svf) s.reset(); hold[0] = hold[1] = 0; hph = 0; env = 0; pad = 1; }
    void set (double size, double decaySec, double mod) { t.set (size, decaySec, 9000, mod); }
    void setPitch (double st1, double st2)
    {
        for (auto& p : ps1) p.setRatio (std::pow (2.0, std::clamp (st1, -24.0, 24.0) / 12.0));
        for (auto& p : ps2) p.setRatio (std::pow (2.0, std::clamp (st2, -24.0, 24.0) / 12.0));
    }
    void setDark (double crush, double filter, double soft)
    {
        cr = std::clamp (crush, 0.0, 1.0); flt = std::clamp (filter, -1.0, 1.0); softS = 3.0 * std::clamp (soft, 0.0, 1.0);
        const double fc = flt < 0 ? 18000.0 * std::pow (2.0, flt * 7.0) : 20.0 * std::pow (2.0, flt * 9.0);
        for (auto& s : svf) s.set (fc, 0.9, fs);
        step = 1.0 / std::max (1.0, std::pow (40.0, cr));                       // näytetaajuus /1 … /40
        q = cr < 0.01 ? 0.0 : std::pow (2.0, 15.0 - 11.0 * cr);                    // 15 → 4 bittiä
    }
    void setFreeze (bool f) { t.setFreeze (f); }
    void setMix (double m) { mix = std::clamp (m, 0.0, 1.0); }

    void process (float& l, float& r)
    {
        const double pk = std::max (std::abs ((double) l), std::abs ((double) r));
        const double prev = env;
        env = pk > env ? env + envA * (pk - env) : env * envR;
        if (softS > 0.01)
        {
            if (env > 0.02 && env > 2.0 * prev + 0.01) pad = 0;              // uusi isku: pad alusta
            pad = std::min (1.0, pad + 1.0 / (softS * fs));
        }
        else pad = 1;
        const float in[2] = { l, r };
        float x[2];
        for (int c = 0; c < 2; ++c)
        {
            const float a = (c ? ps1[1] : ps1[0]).tick (in[c]), b = (c ? ps2[1] : ps2[0]).tick (in[c]);
            x[c] = 0.6f * (a + b);
        }
        float wl, wr;
        t.process (x[0], x[1], wl, wr);
        float w[2] = { wl, wr };
        // murskain: näytteen pito ja kvantisointi
        hph += step;
        const bool take = hph >= 1.0;
        if (take) hph -= std::floor (hph);
        for (int c = 0; c < 2; ++c)
        {
            if (take || step >= 1.0) hold[c] = q > 0 ? std::round (w[c] * q) / q : w[c];
            double y = cr > 0.01 ? hold[c] : w[c];
            if (std::abs (flt) > 0.02) { double bp, hp; const double lo = svf[c].tick (y, bp, hp); y = flt < 0 ? lo : hp; }
            w[c] = (float) (y * pad);
        }
        guard.process (w[0], w[1]);
        l = (float) ((1.0 - mix) * l + mix * w[0]);
        r = (float) ((1.0 - mix) * r + mix * w[1]);
    }

private:
    double fs = 48000, cr = 0, flt = 0, softS = 0, step = 1, q = 0, hph = 0, mix = 0.5, env = 0, envA = 0.1, envR = 0.999, pad = 1;
    double hold[2] {};
    pk::Hanta t;
    rv::PitchShift ps1[2], ps2[2];
    Svf svf[2];
    rv::WetGuard guard;
};

// ===========================================================================
// Murska (MangledVerb): kaiku ja särö.
//   setMangle(drive 0..1, paikka 0 Jälkeen (kaiku säröön) / 1 Silmukassa (särö kaiun sisällä, häntä paisuu ja
//             puristuu) / 2 Molemmat, sävy 0..1 (särön jälkeinen alipäästö), portti 0..1 (häntä katkeaa, kun soitto loppuu))
//   set(koko, decay s, modulaatio)
// ===========================================================================
class Murska
{
public:
    void prepare (double sampleRate)
    {
        fs = sampleRate; t.prepare (fs, 31); guard.prepare (fs);
        envA = 1.0 - std::exp (-1.0 / (0.005 * fs)); envR = std::exp (-1.0 / (0.08 * fs));
        gateK = 1.0 - std::exp (-1.0 / (0.03 * fs));
        reset();
    }
    void reset() { t.clear(); for (auto& s : pre) s.reset(); for (auto& s : preL) s.reset(); for (auto& s : post) s.reset(); env = 0; gg = 1; fbS[0] = fbS[1] = 0; }
    void set (double size, double decaySec, double mod) { t.set (size, decaySec, 11000, mod); }
    void setMangle (double drive, int place, double tone, double gate)
    {
        drv = std::clamp (drive, 0.0, 1.0); plc = std::clamp (place, 0, 2); gt = std::clamp (gate, 0.0, 1.0);
        for (auto& s : pre) s.set (600, 0.7, fs);                                   // ylipäästö ennen säröä: ei mutaa
        for (auto& s : preL) s.set (600, 0.7, fs);
        for (auto& s : post) s.set (1500.0 * std::pow (8.0, std::clamp (tone, 0.0, 1.0)), 0.75, fs);
    }
    void setFreeze (bool f) { t.setFreeze (f); }
    void setMix (double m) { mix = std::clamp (m, 0.0, 1.0); }

    void process (float& l, float& r)
    {
        const double pk = std::max (std::abs ((double) l), std::abs ((double) r));
        env = pk > env ? env + envA * (pk - env) : env * envR;
        const double gT = gt > 0 ? (env > 0.02 * (1.0 - gt) + 0.001 ? 1.0 : 0.0) : 1.0;
        gg += gateK * (gT - gg);
        const double k = 1.0 + 40.0 * drv * drv;
        const bool inLoop = plc >= 1, after = plc != 1;
        float wl, wr;
        t.process ((float) (l + fbS[0]), (float) (r + fbS[1]), wl, wr);
        float w[2] = { wl, wr };
        for (int c = 0; c < 2; ++c)
        {
            if (inLoop)
            {
                // häntä säröön ja takaisin kaikuun: paisuu ja puristuu, ei räjähdä (tanh rajoittaa)
                double bp, hp; preL[c].tick (w[c], bp, hp);
                fbS[c] = (float) (0.35 * drv * std::tanh (k * 0.5 * hp) / std::sqrt (k));
            }
            else fbS[c] = 0;
            double y = w[c];
            if (after)
            {
                double bp, hp; pre[c].tick (y, bp, hp);
                const double d = std::tanh (k * (0.3 * y + 0.7 * hp)) / std::pow (k, 0.35);
                y = d;
            }
            double bp, hp;
            y = post[c].tick (y, bp, hp);
            w[c] = (float) (y * gg);
        }
        guard.process (w[0], w[1]);
        l = (float) ((1.0 - mix) * l + mix * w[0]);
        r = (float) ((1.0 - mix) * r + mix * w[1]);
    }

private:
    double fs = 48000, drv = 0.5, gt = 0, mix = 0.5, env = 0, envA = 0.1, envR = 0.999, gg = 1, gateK = 0.001;
    int plc = 0;
    float fbS[2] {};
    pk::Hanta t;
    Svf pre[2], preL[2], post[2];
    rv::WetGuard guard;
};
} // namespace kfx
