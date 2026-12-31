#pragma once
// Resonaattorit (ei JUCEa):
//   KsString         — Karplus–Strong-kieli (alun perin Kielestä): tarkka viritys koko alueella
//                      (allpassin murto-osaviive ratkaistaan tarkasti perustaajuudella ja
//                      silmukkasuotimen vaihe kompensoidaan), vaimennus rajoitettu niin, että
//                      korkeatkin nuotit soivat, valinnainen särö silmukassa (Ruoste).
//   materialTables / modeRatio — moodisuhteet: Kieli, Puu, Kello, Lasi (alun perin Kellosta)
//   ModalResonator   — efekti: mikä tahansa signaali materiaaliresonaattorin läpi (enint. 32 moodia)
//   StringResonator  — efekti: signaali kahden hieman eri tavoin viritetyn kielen läpi
//   Tulivuori        — efekti: kolme resonanssisuodinta, makro liukuu jopa 8 tallennetun tilan läpi
//                      (Patching Panda Etna -henkinen)
#include <algorithm>
#include <array>
#include <cmath>
#include <vector>

namespace kfx
{
constexpr double kPiRes = 3.14159265358979323846;
constexpr int kModalModes = 32;

// ---------------------------------------------------------------------------
// Karplus–Strong-kieli. prepare(fs, maxLen) varaa muistin (maxLen ≈ fs / alin taajuus + 8).
// tuneTo(f, g, d): f = taajuus, g = silmukan vahvistus kierrosta kohti, d = vaimennus 0..1.
// tick(x, ruoste) syöttää herätteen ja palauttaa kielen ulostulon.
class KsString
{
public:
    void prepare (double fs_, int maxLen)
    {
        fs = fs_; buf.assign ((size_t) maxLen + 4, 0.0); pos = 0; lp = 0; ap = 0; apIn = 0;
    }
    void clear() { std::fill (buf.begin(), buf.end(), 0.0); lp = 0; ap = 0; apIn = 0; }
    // vaimentaa soivaa kieltä (esim. plektra koskettaa ennen uutta näppäystä)
    void scale (double g) { for (int i = 0; i <= len + 2 && i < (int) buf.size(); ++i) { int k = pos - i; if (k < 0) k += (int) buf.size(); buf[(size_t) k] *= g; } lp *= g; ap *= g; apIn *= g; }

    // f = taajuus, g = silmukan vahvistus, d = vaimennus (yksinapainen alipäästö: y = (1-d) x + d y1)
    void tuneTo (double f, double g, double d)
    {
        const double w = 2.0 * kPiRes * f / fs;
        auto magOf = [w] (double dd) { return (1.0 - dd) / std::sqrt (1.0 - 2.0 * dd * std::cos (w) + dd * dd); };
        // Vaimennus syö myös perustaajuutta joka kierroksella, ja korkeilla nuoteilla kierroksia on paljon.
        // Rajoitetaan vaimennusta niin, että perusääni soi vähintään neljäsosan Soimis-ajasta.
        const double minMag = std::pow (g, 3.0);
        if (magOf (d) < minMag)
        {
            double lo = 0.0, hi = d;
            for (int it = 0; it < 30; ++it) { const double mid = 0.5 * (lo + hi); if (magOf (mid) < minMag) hi = mid; else lo = mid; }
            d = lo;
        }
        damp = d;
        const double lpMag = magOf (d);
        // kompensoidaan perustaajuuden vaimennus, mutta silmukka pysyy aina alle 1 (myös tasavirralla)
        gain = std::min (0.99995, g / lpMag);
        const double lpPhase = std::atan2 (d * std::sin (w), 1.0 - d * std::cos (w)) / w;
        double total = fs / f - lpPhase;
        total = std::clamp (total, 2.5, (double) buf.size() - 3.0);
        int n = (int) std::floor (total - 0.5);
        const double frac = total - n;           // 0.5..1.5
        len = n;
        // allpassin kerroin, jolla vaiheviive on tasan frac näytettä juuri taajuudella w
        // (Thiranin kaava on tarkka vain matalilla taajuuksilla; haetaan puolitushaulla)
        auto delayOf = [w] (double c)
        {
            // H = (c + z^-1) / (1 + c z^-1)
            const double ph = std::atan2 (-std::sin (w), c + std::cos (w)) - std::atan2 (-c * std::sin (w), 1.0 + c * std::cos (w));
            return -ph / w;
        };
        double lo = -0.999, hi = 0.999;           // viive pienenee c:n kasvaessa
        for (int it = 0; it < 40; ++it)
        {
            const double mid = 0.5 * (lo + hi);
            if (delayOf (mid) > frac) lo = mid; else hi = mid;
        }
        apC = 0.5 * (lo + hi);
    }

    // x = heräte; palauttaa kielen ulostulon
    double tick (double x, double rust)
    {
        // luku: viive n näytettä taaksepäin
        int rp = pos - len; if (rp < 0) rp += (int) buf.size();
        const double d0 = buf[(size_t) rp];
        // murto-osaviive (Thiran 1. kertaluku)
        const double a = apC * d0 + apIn - apC * ap;
        apIn = d0; ap = a;
        // vaimennus ja vahvistus
        lp = (1.0 - damp) * a + damp * lp;
        double y = lp * gain;
        if (rust > 0)
        {
            // ruoste: särö silmukassa (pidetään taso samana pienillä signaaleilla)
            const double drive = 1.0 + 12.0 * rust;
            y = std::tanh (y * drive) / drive * (1.0 + 0.04 * rust);
        }
        buf[(size_t) pos] = y + x;
        if (++pos >= (int) buf.size()) pos = 0;
        return a;
    }

private:
    double fs = 48000;
    std::vector<double> buf;
    int pos = 0, len = 100;
    double apC = 0, ap = 0, apIn = 0, lp = 0, gain = 0.99, damp = 0.3;
};

// ---------------------------------------------------------------------------
// Materiaalien moodisuhteet (perusmoodi = 1)
inline const std::array<std::array<double, kModalModes>, 4>& materialTables()
{
    static const auto t = []
    {
        std::array<std::array<double, kModalModes>, 4> m {};
        for (int k = 0; k < kModalModes; ++k)
        {
            m[0][(size_t) k] = k + 1.0;                                   // kieli: harmoninen
            const double n = 2.0 * (k + 1) + 1.0;
            m[1][(size_t) k] = (n * n) / 9.0;                             // puu: vapaa sauva (1, 2.78, 5.44, 9 …)
        }
        // kello: hum, prime, tierce (molli), quint, nominal ja ylemmät (kirkonkello)
        const double bell[] = { 0.5, 1.0, 1.183, 1.506, 2.0, 2.514, 2.662, 3.011, 4.166, 5.433, 6.796, 8.215,
                                9.67, 11.17, 12.7, 14.3, 15.9 };
        // lasi/levy: pyöreän kalvon/levyn Besselin nollakohtien suhteet
        const double glass[] = { 1.0, 1.594, 2.136, 2.296, 2.653, 2.918, 3.156, 3.501, 3.600, 3.652, 4.060, 4.154,
                                 4.601, 4.832, 4.903, 5.131, 5.412, 5.977, 6.209, 6.528, 6.715, 6.961, 7.253, 7.430 };
        const int nb = (int) (sizeof (bell) / sizeof (double)), ng = (int) (sizeof (glass) / sizeof (double));
        for (int k = 0; k < kModalModes; ++k)
        {
            m[2][(size_t) k] = k < nb ? bell[k] : bell[nb - 1] * std::pow (1.1, k - nb + 1);
            m[3][(size_t) k] = k < ng ? glass[k] : glass[ng - 1] * std::pow (1.05, k - ng + 1);
        }
        return m;
    }();
    return t;
}

inline double modeRatio (double material, int k)
{
    const auto& t = materialTables();
    const double m = std::clamp (material, 0.0, 3.0);
    const int a = std::min (2, (int) m);
    const double f = m - a;
    const double ra = t[(size_t) a][(size_t) k], rb = t[(size_t) a + 1][(size_t) k];
    return std::exp (std::log (ra) * (1.0 - f) + std::log (rb) * f);
}

// ---------------------------------------------------------------------------
// Modaaliresonaattori efektinä: stereosignaali soi materiaalin moodeilla.
//   freq     perusmoodin taajuus (Hz)
//   material 0 = Kieli, 1 = Puu, 2 = Kello, 3 = Lasi (väliarvot liukuvat logaritmisesti)
//   decay    perusmoodin T60 (s); damp 0..1 lyhentää ylempiä moodeja
//   bright   -1..1 kallistaa ylempien moodien tasoa
//   stretch  -1..1 venyttää suhteita (epäharmonisemmaksi tai tiiviimmäksi)
//   modes    1..32, mix 0..1 (kuiva/märkä)
// Moodien herätevahvistus normitetaan niin, että kohina kuulostaa yhtä kovalta decaysta riippumatta.
// process(l, r) käsittelee yhden näytteen paikallaan. Kertoimet lasketaan uudelleen 32 näytteen välein.
class ModalResonator
{
public:
    void prepare (double sampleRate) { fs = sampleRate; reset(); dirty = true; }
    void reset() { zr.fill (0); zi.fill (0); ctl = 0; }

    void set (double freqHz, double material, double decayS, double dampAmt, double brightAmt,
              double stretchAmt, int modeCount, double mixAmt)
    {
        freq = freqHz; mat = material; decay = decayS; damp = dampAmt; bright = brightAmt;
        stretch = stretchAmt; modes = std::clamp (modeCount, 1, kModalModes); mix = std::clamp (mixAmt, 0.0, 1.0);
        dirty = true;
    }

    void process (float& l, float& r)
    {
        if (dirty && --ctl <= 0) { ctl = 32; dirty = false; coeffs(); }
        const double in = 0.5 * ((double) l + (double) r);
        double yl = 0, yr = 0;
        for (int k = 0; k < n; ++k)
        {
            const double x = in * inG[(size_t) k];
            const double a = zr[(size_t) k], b = zi[(size_t) k];
            const double nr = cr[(size_t) k] * a - ci[(size_t) k] * b + x;
            const double ni = ci[(size_t) k] * a + cr[(size_t) k] * b;
            zr[(size_t) k] = nr; zi[(size_t) k] = ni;
            yl += ni * gL[(size_t) k];
            yr += ni * gR[(size_t) k];
        }
        if (! std::isfinite (yl) || ! std::isfinite (yr)) { reset(); yl = yr = 0; }
        l = (float) ((1.0 - mix) * l + mix * yl);
        r = (float) ((1.0 - mix) * r + mix * yr);
    }

private:
    double fs = 48000, freq = 220, mat = 2, decay = 2, damp = 0.4, bright = 0, stretch = 0, mix = 0.5;
    int modes = 24, n = 0, ctl = 0;
    bool dirty = true;
    std::array<double, kModalModes> zr {}, zi {}, cr {}, ci {}, gL {}, gR {}, inG {};

    void coeffs()
    {
        const double se = 1.0 + 0.35 * std::clamp (stretch, -1.0, 1.0);
        const double tilt = -1.0 + std::clamp (bright, -1.0, 1.0);
        double norm = 0;
        int m = 0;
        for (int k = 0; k < modes; ++k)
        {
            const double ratio = std::pow (modeRatio (mat, k), se);
            const double f = freq * ratio;
            if (f > 0.45 * fs || f < 15.0) continue;
            const double t60 = std::max (0.01, decay) / (1.0 + 4.0 * damp * std::pow (std::max (0.0, ratio - 1.0), 0.8));
            const double rr = std::exp (-6.9078 / (t60 * fs));
            const double w = 2.0 * kPiRes * f / fs;
            cr[(size_t) m] = rr * std::cos (w);
            ci[(size_t) m] = rr * std::sin (w);
            inG[(size_t) m] = std::sqrt (std::max (1e-9, 1.0 - rr * rr));
            const double a = std::pow (ratio, tilt);
            const double pan = (m % 2 ? 1.0 : -1.0) * 0.6 * std::min (1.0, m / 6.0);
            gL[(size_t) m] = a * std::sqrt (0.5 * (1.0 - pan));
            gR[(size_t) m] = a * std::sqrt (0.5 * (1.0 + pan));
            norm += a * a;
            ++m;
        }
        for (int k = m; k < n; ++k) zr[(size_t) k] = zi[(size_t) k] = 0;
        n = m;
        // sqrt(2): yksittäisen moodin teho jakautuu re/im-osiin; pidetään taso suunnilleen kuivan tasolla
        const double s = std::sqrt (2.0) / std::sqrt (std::max (1e-9, norm));
        for (int k = 0; k < n; ++k) { gL[(size_t) k] *= s; gR[(size_t) k] *= s; }
    }
};

// ---------------------------------------------------------------------------
// Kieliresonaattori efektinä: vasen ja oikea kanava omilla kielillään, oikea hieman ylempänä (detune
// sentteinä), jolloin syntyy leveä kuoro. decay = kielen T60 (s), damp 0..1 = tummuus, rust 0..1 = särö.
class StringResonator
{
public:
    void prepare (double sampleRate, double lowestHz = 20.0)
    {
        fs = sampleRate;
        const int maxLen = (int) (fs / std::max (5.0, lowestHz)) + 8;
        s[0].prepare (fs, maxLen); s[1].prepare (fs, maxLen);
        lowHz = lowestHz; dirty = true;
    }
    void reset() { s[0].clear(); s[1].clear(); }

    void set (double freqHz, double decayS, double dampAmt, double detuneCents, double rustAmt, double mixAmt)
    {
        freq = std::max (lowHz, freqHz); decay = std::max (0.01, decayS); damp = std::clamp (dampAmt, 0.0, 1.0);
        det = detuneCents; rust = std::clamp (rustAmt, 0.0, 1.0); mix = std::clamp (mixAmt, 0.0, 1.0);
        dirty = true;
    }

    void process (float& l, float& r)
    {
        if (dirty) { dirty = false; tune(); }
        const double a = s[0].tick (0.4 * l, rust), b = s[1].tick (0.4 * r, rust);
        double yl = a, yr = b;
        if (! std::isfinite (yl) || ! std::isfinite (yr)) { reset(); yl = yr = 0; }
        l = (float) ((1.0 - mix) * l + mix * yl);
        r = (float) ((1.0 - mix) * r + mix * yr);
    }

private:
    KsString s[2];
    double fs = 48000, lowHz = 20, freq = 110, decay = 2, damp = 0.3, det = 6, rust = 0, mix = 0.5;
    bool dirty = true;
    void tune()
    {
        for (int c = 0; c < 2; ++c)
        {
            const double f = freq * std::pow (2.0, (c ? det : 0.0) / 1200.0);
            const double g = std::pow (10.0, -3.0 / (decay * f)); // T60: -60 dB ajassa decay
            s[c].tuneTo (f, std::min (0.99999, g), 0.05 + 0.85 * damp);
        }
    }
};

// ---------------------------------------------------------------------------
// Tulivuori: kolmen resonanssisuotimen resonaattori, jonka makro liukuu tallennettujen tilojen läpi
// (Patching Panda Etna -henkinen: kolme multimode-suodinta ja 8 askeleen morfaus, oma toteutus kuvauksen pohjalta).
//   Jokaisella suotimella taajuus, resonanssi (0,7 → ~400 Q, yläpäässä suodin soi kuin kello), tila 0..3 liukuen
//   LP → BP → HP → lovi ja taso. Tila = näiden arvot kaikille kolmelle. Makro 0..1 käy tilat läpi: taajuudet liukuvat
//   logaritmisesti, muut lineaarisesti. Askeltila hyppää lähimpään tilaan (liu'un pituus setGlide).
//   advance() siirtää makroa yhden tilan eteenpäin (kellolla askellus kuten esikuvassa, kiertää alkuun).
//
//   loadBank(0..4)  valmiit tilasarjat: Laava, Vokaalit (formantit a–e–i–o–u), Kellot, Sointu, Kuilu
//   setState(i, tila), setStates(n 1..8)  omat tilat
//   setMacro(0..1), setStepMode(bool), setGlide(s)
//   setTranspose(st)  kaikki taajuudet; noteOn(n) asettaa transponoinnin niin, että suodin 1 soi sävelessä
//                     (vain jos setFollow(true), muuten säveliä ei käytetä)
//   setRouting(0 rinnakkain, 1 sarjassa), setDrive(0..1) (saturaatio ennen ja jälkeen), setSpread(0..1)
//   (oikea kanava viritetään eri kohtaan, enintään 30 senttiä), setMix(0..1)
// ---------------------------------------------------------------------------
class Tulivuori
{
public:
    static constexpr int kStates = 8;
    struct Tila { double hz[3] { 200, 800, 2400 }; double res[3] { 0.8, 0.8, 0.8 }; double mode[3] { 1, 1, 1 }; double gain[3] { 1, 0.7, 0.5 }; };

    void prepare (double fs_)
    {
        fs = fs_;
        macroK = 1.0 - std::exp (-1.0 / (0.01 * fs));
        reset();
        if (nStates == 0) loadBank (0);
    }
    void reset() { for (auto& c : st) for (auto& f : c) f = {}; macroS = macro; ctl = 0; env = 0; }

    void setState (int i, const Tila& t) { if (i >= 0 && i < kStates) states[(size_t) i] = t; }
    const Tila& state (int i) const { return states[(size_t) std::clamp (i, 0, kStates - 1)]; }
    void setStates (int n) { nStates = std::clamp (n, 1, kStates); }
    int numStates() const { return nStates; }
    void setMacro (double m) { macro = std::clamp (m, 0.0, 1.0); }
    void setStepMode (bool on) { stepMode = on; }
    void setGlide (double s) { macroK = 1.0 - std::exp (-1.0 / (std::max (0.002, s) * fs)); }
    void advance() { if (nStates > 1) { const int i = ((int) std::lround (macro * (nStates - 1)) + 1) % nStates; macro = i / (double) (nStates - 1); } }
    void setTranspose (double semis) { transpose = std::clamp (semis, -48.0, 48.0); }
    void setFollow (bool on) { follow = on; }
    void noteOn (int n) { if (follow) transpose = 12.0 * std::log2 (440.0 * std::pow (2.0, (n - 69) / 12.0) / states[0].hz[0]); }
    void noteOff (int) {}
    void setRouting (int r) { routing = r ? 1 : 0; }
    void setDrive (double d) { drive = std::clamp (d, 0.0, 1.0); }
    void setSpread (double s) { spread = std::clamp (s, 0.0, 1.0); }
    void setMix (double m) { mix = std::clamp (m, 0.0, 1.0); }

    // nykyinen (liukuva) tila, esim. käyttöliittymän näyttöön
    double soundingPosition() const { return macroS; }
    Tila current() const { return blend (macroS); }

    static const char* bankName (int b)
    {
        static const char* n[] = { "Laava", "Vokaalit", "Kellot", "Sointu", "Kuilu" };
        return n[std::clamp (b, 0, 4)];
    }
    void loadBank (int b)
    {
        auto T = [] (double f1, double f2, double f3, double r1, double r2, double r3, double m1, double m2, double m3,
                     double g1, double g2, double g3) {
            Tila t; t.hz[0] = f1; t.hz[1] = f2; t.hz[2] = f3; t.res[0] = r1; t.res[1] = r2; t.res[2] = r3;
            t.mode[0] = m1; t.mode[1] = m2; t.mode[2] = m3; t.gain[0] = g1; t.gain[1] = g2; t.gain[2] = g3; return t; };
        switch (std::clamp (b, 0, 4))
        {
            default:
            case 0: // Laava: matala jyrinä kuumenee kirkkaaksi, resonanssi nousee
                nStates = 5;
                states[0] = T (60, 120, 240, 0.55, 0.5, 0.45, 0.2, 0.6, 1.0, 1.0, 0.6, 0.4);
                states[1] = T (90, 270, 540, 0.75, 0.7, 0.6, 0.6, 1.0, 1.0, 1.0, 0.7, 0.5);
                states[2] = T (140, 520, 1300, 0.86, 0.8, 0.75, 1.0, 1.0, 1.4, 0.9, 0.8, 0.6);
                states[3] = T (220, 1100, 3100, 0.92, 0.88, 0.85, 1.0, 1.4, 2.0, 0.8, 0.8, 0.7);
                states[4] = T (330, 2200, 6400, 0.96, 0.93, 0.9, 1.2, 2.0, 2.0, 0.7, 0.8, 0.8);
                break;
            case 1: // Vokaalit: formantit F1–F3 (miesääni), kaistanpäästöt
                nStates = 5;
                states[0] = T (730, 1090, 2440, 0.82, 0.8, 0.78, 1, 1, 1, 1.0, 0.5, 0.25);   // a
                states[1] = T (530, 1840, 2480, 0.82, 0.8, 0.78, 1, 1, 1, 1.0, 0.45, 0.3);   // e
                states[2] = T (270, 2290, 3010, 0.84, 0.82, 0.8, 1, 1, 1, 1.0, 0.35, 0.3);   // i
                states[3] = T (570, 840, 2410, 0.82, 0.8, 0.78, 1, 1, 1, 1.0, 0.6, 0.2);     // o
                states[4] = T (300, 870, 2240, 0.84, 0.8, 0.78, 1, 1, 1, 1.0, 0.4, 0.15);    // u
                break;
            case 2: // Kellot: epäharmoniset suhteet, korkea resonanssi
                nStates = 4;
                states[0] = T (220, 220 * 2.76, 220 * 5.40, 0.97, 0.96, 0.95, 1, 1, 1, 1.0, 0.7, 0.5);
                states[1] = T (330, 330 * 2.32, 330 * 4.25, 0.975, 0.965, 0.955, 1, 1, 1, 1.0, 0.7, 0.5);
                states[2] = T (180, 180 * 3.17, 180 * 6.13, 0.98, 0.97, 0.96, 1, 1, 1, 1.0, 0.6, 0.6);
                states[3] = T (440, 440 * 1.51, 440 * 2.98, 0.985, 0.975, 0.965, 1, 1, 1, 1.0, 0.8, 0.5);
                break;
            case 3: // Sointu: Am – F – C – G (perussävel, terssi, kvintti), soi kuin jousiresonaattori
                nStates = 4;
                states[0] = T (220.0, 261.63, 329.63, 0.95, 0.95, 0.95, 1, 1, 1, 1, 0.8, 0.8);
                states[1] = T (174.61, 220.0, 261.63, 0.95, 0.95, 0.95, 1, 1, 1, 1, 0.8, 0.8);
                states[2] = T (261.63, 329.63, 392.0, 0.95, 0.95, 0.95, 1, 1, 1, 1, 0.8, 0.8);
                states[3] = T (196.0, 246.94, 293.66, 0.95, 0.95, 0.95, 1, 1, 1, 1, 0.8, 0.8);
                break;
            case 4: // Kuilu: alipäästöstä loveen ja ylipäästöön, kampamainen ontto liike
                nStates = 6;
                states[0] = T (400, 800, 1600, 0.7, 0.7, 0.7, 0.0, 0.0, 0.0, 1.0, 0.0, 0.0);
                states[1] = T (300, 1200, 2600, 0.88, 0.7, 0.7, 0.5, 3.0, 3.0, 1.0, 0.6, 0.6);
                states[2] = T (500, 700, 3300, 0.9, 0.9, 0.85, 1.0, 3.0, 1.0, 0.8, 0.8, 0.7);
                states[3] = T (900, 1500, 4800, 0.92, 0.86, 0.9, 2.0, 1.0, 3.0, 0.7, 0.8, 0.6);
                states[4] = T (1800, 2600, 7000, 0.93, 0.9, 0.9, 2.0, 2.0, 1.0, 0.6, 0.6, 0.8);
                states[5] = T (120, 3000, 9000, 0.96, 0.6, 0.94, 1.0, 3.0, 2.0, 1.0, 0.5, 0.6);
                break;
        }
    }

    void process (float& l, float& r)
    {
        if (--ctl <= 0) { ctl = 16; update(); }
        const double in[2] = { l, r };
        double out[2];
        const double dg = 1.0 + 6.0 * drive * drive;
        for (int c = 0; c < 2; ++c)
        {
            double x = in[c];
            if (drive > 0.001) x = std::tanh (dg * x) / std::sqrt (dg);
            double y = 0;
            if (routing == 0)
            {
                for (int i = 0; i < 3; ++i) y += g[i] * tick (st[c][i], co[c][i], x, mo[i]);
            }
            else
            {
                double s = x;
                for (int i = 0; i < 3; ++i) s = tick (st[c][i], co[c][i], s, mo[i]) * (0.5 + 0.5 * g[i]);
                y = s;
            }
            y *= norm;
            // pehmeä katto: korkea resonanssi ei räjähdä
            y = y / std::sqrt (1.0 + 0.25 * y * y);
            out[c] = y;
        }
        l = (float) ((1.0 - mix) * in[0] + mix * out[0]);
        r = (float) ((1.0 - mix) * in[1] + mix * out[1]);
        if (! std::isfinite (l) || ! std::isfinite (r)) { l = r = 0; reset(); }
    }

private:
    struct S { double s1 = 0, s2 = 0; };
    struct C { double a1 = 0, a2 = 0, a3 = 0, k = 1, sq = 1; };

    // TPT-SVF, tila 0..3 liukuen LP → BP → HP → lovi; tilan s1 epälineaarisuus pitää itseoskilloinnin rajoissa.
    // Resonaattorina huippuvahvistus on Q^0,7 kaikissa tiloissa: kapea kaista ei hiljene olemattomiin (BP:n
    // huippu olisi muuten 1 ja LP/HP:n Q), ja korkea resonanssi soi selvästi mutta ei räjähdä
    static double tick (S& s, const C& c, double x, double mode)
    {
        const double v3 = x - s.s2;
        const double v1 = c.a1 * s.s1 + c.a2 * v3;
        const double v2 = s.s2 + c.a2 * s.s1 + c.a3 * v3;
        s.s1 = 2 * v1 - s.s1; s.s2 = 2 * v2 - s.s2;
        if (std::abs (s.s1) > 4.0) s.s1 = 4.0 * std::tanh (s.s1 / 4.0);
        const double lp = v2 * c.sq * c.k, bp = c.k * v1 * c.sq, hp = (x - c.k * v1 - v2) * c.sq * c.k, nt = x - c.k * v1;
        const int i = std::clamp ((int) mode, 0, 2);
        const double f = std::clamp (mode - i, 0.0, 1.0);
        const double a[4] = { lp, bp, hp, nt };
        return a[i] * (1.0 - f) + a[i + 1] * f;
    }

    Tila blend (double m) const
    {
        if (nStates <= 1) return states[0];
        const double p = m * (nStates - 1);
        const int i = std::clamp ((int) p, 0, nStates - 2);
        const double f = p - i;
        const Tila& a = states[(size_t) i];
        const Tila& b = states[(size_t) i + 1];
        Tila t;
        for (int k = 0; k < 3; ++k)
        {
            t.hz[k] = std::exp (std::log (a.hz[k]) * (1.0 - f) + std::log (b.hz[k]) * f);
            t.res[k] = a.res[k] * (1.0 - f) + b.res[k] * f;
            t.mode[k] = a.mode[k] * (1.0 - f) + b.mode[k] * f;
            t.gain[k] = a.gain[k] * (1.0 - f) + b.gain[k] * f;
        }
        return t;
    }

    void update()
    {
        double target = macro;
        if (stepMode && nStates > 1) target = std::lround (macro * (nStates - 1)) / (double) (nStates - 1);
        // ohjaus päivitetään 16 näytteen välein: silotus samassa tahdissa
        macroS += (1.0 - std::pow (1.0 - macroK, 16.0)) * (target - macroS);
        const Tila t = blend (macroS);
        const double tr = std::pow (2.0, transpose / 12.0);
        double sumG = 0;
        for (int k = 0; k < 3; ++k)
        {
            mo[k] = std::clamp (t.mode[k], 0.0, 3.0);
            g[k] = std::clamp (t.gain[k], 0.0, 2.0);
            sumG += g[k];
            const double q = 0.7 * std::pow (400.0 / 0.7, std::pow (std::clamp (t.res[k], 0.0, 1.0), 1.6));
            for (int c = 0; c < 2; ++c)
            {
                const double det = c ? std::pow (2.0, spread * (k == 1 ? -30.0 : 30.0) / 1200.0) : 1.0;
                const double fc = std::clamp (t.hz[k] * tr * det, 15.0, 0.45 * fs);
                const double gg = std::tan (kPiRes * fc / fs);
                auto& cc = co[c][k];
                cc.k = 1.0 / q; cc.sq = q < 1.0 ? q : std::pow (q, 0.7);
                cc.a1 = 1.0 / (1.0 + gg * (gg + cc.k)); cc.a2 = gg * cc.a1; cc.a3 = gg * cc.a2;
            }
        }
        norm = routing == 0 ? 1.0 / std::max (1.0, sumG) * 1.5 : 1.0;
    }

    double fs = 48000, macro = 0, macroS = 0, macroK = 0.002, transpose = 0, drive = 0, spread = 0.3, mix = 1, norm = 1, env = 0;
    double g[3] { 1, 1, 1 }, mo[3] { 1, 1, 1 };
    int nStates = 0, routing = 0, ctl = 0;
    bool stepMode = false, follow = false;
    std::array<Tila, kStates> states {};
    S st[2][3];
    C co[2][3];
};

} // namespace kfx
