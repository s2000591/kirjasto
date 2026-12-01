#pragma once
// Resonaattorit (ei JUCEa):
//   KsString         — Karplus–Strong-kieli (alun perin Kielestä): tarkka viritys koko alueella
//                      (allpassin murto-osaviive ratkaistaan tarkasti perustaajuudella ja
//                      silmukkasuotimen vaihe kompensoidaan), vaimennus rajoitettu niin, että
//                      korkeatkin nuotit soivat, valinnainen särö silmukassa (Ruoste).
//   materialTables / modeRatio — moodisuhteet: Kieli, Puu, Kello, Lasi (alun perin Kellosta)
//   ModalResonator   — efekti: mikä tahansa signaali materiaaliresonaattorin läpi (enint. 32 moodia)
//   StringResonator  — efekti: signaali kahden hieman eri tavoin viritetyn kielen läpi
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
} // namespace kfx
