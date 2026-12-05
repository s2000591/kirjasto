// kirjasto/Sampler.h — rumpusamplerin ääni (ksamp::Voice) ja samplen analyysi (ksamp::analyze)
//
// Ei JUCEa. SampleData ladataan ja analysoidaan muualla kuin äänisäikeessä; Voice lukee sitä vain osoittimen kautta
// eikä varaa muistia (trigger ja tick ovat turvallisia äänisäikeessä).
//
// Pääominaisuus: ISKUN JA RUNGON JAKO ajan mukaan. Sample luetaan kahdella lukupäällä: isku jakokohtaan asti ja runko
// siitä eteenpäin, ristihäivytyksellä (amplitudit summautuvat ykköseen, joten samoilla asetuksilla tulos on alkuperäinen
// sample). Kummallakin osalla on oma taso ja iskulla oma sävel ja ajoitus: kickin klikin voi virittää tai siirtää
// rungosta riippumatta, ja kummankin osan voi kuunnella erikseen.
//
// Jako tehdään ajan mukaan (TIME, kaksi lukupäätä) tai taajuuden mukaan (FREQ, Linkwitz-Riley LR4: ylä-kaista = isku,
// ala-kaista = runko, summa on tasainen). Kummallakin osalla on oma ketju (EQ -> kompressori -> clipperi), joka on
// käytössä vain jaon ollessa päällä. Neutraaleilla ketjuasetuksilla ketju ohitetaan kokonaan.
//
// Interpolointi (laatukytkin):
//   NORMAL  Hermite (4 näytettä), hyvä keskitie
//   HQ      ikkunoitu sinc (Kaiser, 32 näytettä), rajataajuus seuraa sävelsiirtoa: ylös viritettäessä ylimmät
//           taajuudet suodatetaan ennen kuin ne laskostuvat (rajoitus: suodatus ulottuu 3 oktaaviin ylös)
//   VINTAGE näytteen toisto ilman interpolointia (SP-1200 / Amiga), laskostuminen tarkoituksella mukana
//
// Ketju: lukupäät (sävel + sävelverho, interpolointi) -> alku- ja loppuhäivytys -> [jako: osien ketjut] -> amp-verho
//        (AHD) -> suodin (LP / HP / BP, verho, velocity) -> särö (soft / hard / fold) -> lo-fi (näytetaajuus, bitit)
#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>
#include "Fx.h"

namespace ksamp
{
constexpr double kPi = 3.14159265358979323846;

struct SampleData
{
    std::vector<float> ch[2];      // kanavat (mono: vain ch[0])
    int channels = 1, length = 0;
    double rate = 48000.0;
    // analyysi (analyze())
    float peak = 0.0f, rms = 0.0f, dc = 0.0f;
    double rootHz = 0.0;           // perussävel = loppusävel, johon ääni asettuu (0 = ei sävelkorkeutta)
    double startHz = 0.0;          // sävel rungon alussa (kickin ja tomin liu'un alku)
    double glide = 0.0;            // liuku alusta loppuun puolisävelinä (+ = laskee)
    double tonal = 0.0;            // 0..1: kuinka suuri osa rungosta on jaksollista
    double splitMs = 10.0;         // ehdotettu iskun ja rungon jakokohta
    bool splitFound = false;       // jakokohta löytyi (isku + runko); kohinaäänillä (hatit, symbaalit) false
    double lengthMs() const { return length * 1000.0 / rate; }
};

// nuotti taajuudesta (A4 = 440 Hz): MIDI-nuotti ja sentit
inline void hzToNote (double hz, int& note, double& cents)
{
    const double m = 69.0 + 12.0 * std::log2 (std::max (1e-6, hz) / 440.0);
    note = (int) std::lround (m); cents = (m - note) * 100.0;
}

namespace detail
{
// radix-2 FFT paikallaan (n = 2^k)
inline void fft (double* re, double* im, int n)
{
    for (int i = 1, j = 0; i < n; ++i)
    {
        int bit = n >> 1;
        for (; j & bit; bit >>= 1) j ^= bit;
        j ^= bit;
        if (i < j) { std::swap (re[i], re[j]); std::swap (im[i], im[j]); }
    }
    for (int len = 2; len <= n; len <<= 1)
    {
        const double a = -2.0 * kPi / len, wr = std::cos (a), wi = std::sin (a);
        for (int i = 0; i < n; i += len)
        {
            double cr = 1, ci = 0;
            for (int k = 0; k < len / 2; ++k)
            {
                const int p = i + k, q = p + len / 2;
                const double tr = re[q] * cr - im[q] * ci, ti = re[q] * ci + im[q] * cr;
                re[q] = re[p] - tr; im[q] = im[p] - ti; re[p] += tr; im[p] += ti;
                const double nr = cr * wr - ci * wi; ci = cr * wi + ci * wr; cr = nr;
            }
        }
    }
}
}

// --- analyysi: huippu, RMS, DC, jakokohta ja sävelen seuranta
//
// Jakokohta: korkeiden taajuuksien (erotus) verho 0,5 ms:n ikkunoissa; ensimmäinen kohta huipun jälkeen, jossa se on
// pudonnut 24 dB. Jako on "löytynyt" vain, jos koko äänen verho on samalla hetkellä vielä alle 18 dB huipusta eli
// iskun jälkeen jää runko (kick, tomi, conga, virveli). Hateilla ja symbaaleilla kohina ja runko vaimenevat yhdessä.
// Jos verho on pudonnut 12 .. 18 dB, jako hyväksytään vain sävelkorkeiselle äänelle (tomit, cowbellit).
//
// Sävel: YIN 5 ms:n välein (alipäästetty ja harvennettu kopio, ~9 kHz), 30 ms:n ikkuna, 35 .. 2000 Hz. Kehyksiä
// seurataan lopusta alkuun, ja oktaavihypyt (2x / 0,5x naapuriin) taitetaan, joten kickin 150 -> 60 Hz:n liuku pysyy
// yhtenäisenä. Loppusävel (rootHz) = kolmen viimeisen jaksollisen kehyksen mediaani (vain kehykset 30 dB:n sisällä
// voimakkaimmasta), tarkennettuna täydellä näytetaajuudella. Alkusävel = ensimmäinen jaksollinen kehys.
// Jos jaksollisia kehyksiä on energiasta alle 35 %, ääni ei ole sävelkorkeinen (rootHz = 0).
inline void analyze (SampleData& s)
{
    const int n = s.length;
    s.rootHz = s.startHz = s.glide = s.tonal = 0.0; s.splitFound = false;
    if (n <= 0) return;
    auto mono = [&] (int i) { return s.channels > 1 ? 0.5f * (s.ch[0][(size_t) i] + s.ch[1][(size_t) i]) : s.ch[0][(size_t) i]; };
    double e = 0, sum = 0; float pk = 0;
    for (int c = 0; c < s.channels; ++c)
        for (int i = 0; i < n; ++i) { const float v = s.ch[c][(size_t) i]; pk = std::max (pk, std::abs (v)); e += (double) v * v; sum += v; }
    s.peak = pk; s.rms = (float) std::sqrt (e / ((double) n * s.channels)); s.dc = (float) (sum / ((double) n * s.channels));
    // --- jakokohta
    bool splitMaybe = false; double splitRaw = 10.0;
    {
        const int w = std::max (4, (int) (0.0005 * s.rate));
        std::vector<double> env, full;
        for (int i = 1; i + w < n; i += w)
        {
            double a = 0, f = 0;
            for (int k = i; k < i + w; ++k) { const double d = mono (k) - mono (k - 1); a += d * d; f += (double) mono (k) * mono (k); }
            env.push_back (std::sqrt (a / w)); full.push_back (std::sqrt (f / w));
        }
        double mx = 0, fmx = 0; size_t at = 0;
        for (size_t i = 0; i < env.size() && i * w < (size_t) (0.05 * s.rate); ++i) if (env[i] > mx) { mx = env[i]; at = i; }
        for (double v : full) fmx = std::max (fmx, v);
        size_t j = at;
        while (j < env.size() && env[j] > mx * 0.063) ++j;
        const double ms = (double) (j * (size_t) w) * 1000.0 / s.rate;
        const double cap = std::min (80.0, 0.4 * s.lengthMs());
        s.splitMs = std::clamp (ms, 2.0, std::max (2.0, cap));
        // runko jäljellä: koko verho jakokohdan ympärillä (±2 ikkunaa) alle 18 dB huipusta
        double fr = 0;
        for (size_t k = j > 2 ? j - 2 : 0; k < std::min (full.size(), j + 3); ++k) fr = std::max (fr, full[k]);
        s.splitFound = ms < cap && fmx > 0 && fr > fmx * 0.25;
        splitMaybe = ! s.splitFound && ms < cap && fmx > 0 && fr > fmx * 0.126;
        if (! s.splitFound) s.splitMs = std::clamp (10.0, 2.0, std::max (2.0, cap));
        splitRaw = std::clamp (ms, 2.0, std::max (2.0, cap));
    }
    // --- sävelen seuranta
    {
        // alipäästö 2 kHz (2. kertaluku) + DC-esto, harvennus ~9 kHz:iin
        const int D = std::max (1, (int) (s.rate / 9000.0));
        const double r = s.rate / D;
        std::vector<double> y; y.reserve ((size_t) (n / D + 1));
        {
            const double w0 = 2.0 * kPi * std::min (2000.0, 0.2 * s.rate) / s.rate, cw = std::cos (w0), al = std::sin (w0) / (2.0 * 0.7071);
            const double b0 = (1 - cw) / 2 / (1 + al), b1 = (1 - cw) / (1 + al), a1 = -2 * cw / (1 + al), a2 = (1 - al) / (1 + al);
            double x1 = 0, x2 = 0, y1 = 0, y2 = 0, hp = 0, hx = 0;
            const double hk = std::exp (-2.0 * kPi * 20.0 / s.rate);
            for (int i = 0; i < n; ++i)
            {
                const double x = mono (i);
                hp = hk * (hp + x - hx); hx = x;
                const double o = b0 * hp + b1 * x1 + b0 * x2 - a1 * y1 - a2 * y2;
                x2 = x1; x1 = hp; y2 = y1; y1 = o;
                if (i % D == 0) y.push_back (o);
            }
        }
        const int N = (int) y.size();
        // matalan kaistan osuus koko energiasta: hatit ja symbaalit jäävät tästä pieniksi
        double eLow = 0, eFull = 0;
        for (double v : y) eLow += v * v;
        eLow *= D;
        for (int i = 0; i < n; ++i) eFull += (double) mono (i) * mono (i);
        const double lowFrac = eFull > 0 ? eLow / eFull : 0.0;
        // lyhytaikainen spektri: 50 ms Hann, nollatäyttö 4096, 5 ms välein; kehyksen voimakkain huippu 30 .. 2000 Hz
        const int L = std::max (32, (int) (0.050 * r)), hop = std::max (1, (int) (0.005 * r)), F = 4096;
        if (L > F) return;
        constexpr int kC = 4;   // ehdokashuippuja kehystä kohti
        struct Fr { double t, en; int nc; double hz[kC], m[kC]; double share, pick; };
        std::vector<Fr> fr;
        double emax = 0;
        std::vector<double> re ((size_t) F), im ((size_t) F), mag ((size_t) F / 2), win ((size_t) L);
        for (int i = 0; i < L; ++i) win[(size_t) i] = 0.5 - 0.5 * std::cos (2.0 * kPi * (i + 0.5) / L);
        const int b0 = std::max (2, (int) (30.0 * F / r)), b1 = std::min (F / 2 - 2, (int) (2000.0 * F / r));
        for (int a = 0; a + L < N && a < (int) (0.6 * r); a += hop)
        {
            double en = 0;
            for (int i = 0; i < F; ++i) { re[(size_t) i] = i < L ? y[(size_t) (a + i)] * win[(size_t) i] : 0.0; im[(size_t) i] = 0.0; }
            for (int i = 0; i < L; ++i) en += y[(size_t) (a + i)] * y[(size_t) (a + i)];
            en /= L; emax = std::max (emax, en);
            if (emax > 0 && en < emax * 1e-4) break;   // -40 dB
            detail::fft (re.data(), im.data(), F);
            double tot = 0;
            for (int k = b0 - 1; k <= b1 + 1; ++k) { mag[(size_t) k] = re[(size_t) k] * re[(size_t) k] + im[(size_t) k] * im[(size_t) k]; }
            for (int k = b0; k <= b1; ++k) tot += mag[(size_t) k];
            Fr f {}; f.t = (a + L * 0.5) / r; f.en = en;
            // paikalliset huiput voimakkuusjärjestyksessä
            std::vector<std::pair<double, int>> pk;
            for (int k = b0; k <= b1; ++k)
                if (mag[(size_t) k] > mag[(size_t) k - 1] && mag[(size_t) k] >= mag[(size_t) k + 1]) pk.push_back ({ mag[(size_t) k], k });
            std::sort (pk.begin(), pk.end(), [] (auto& p, auto& q) { return p.first > q.first; });
            const double lobe = 2.5 * F / L;   // pääkeilan puolileveys (bineinä)
            double top = 0;
            for (auto& [m, k] : pk)
            {
                if (f.nc >= kC || m < pk[0].first * 0.03) break;
                bool near = false;
                for (int c = 0; c < f.nc; ++c) if (std::abs (f.hz[c] * F / r - k) < lobe) near = true;
                if (near) continue;
                const double l0 = std::log (mag[(size_t) k - 1] + 1e-30), l1 = std::log (m + 1e-30), l2 = std::log (mag[(size_t) k + 1] + 1e-30);
                const double den = l0 - 2 * l1 + l2, dk = std::abs (den) > 1e-12 ? std::clamp (0.5 * (l0 - l2) / den, -0.5, 0.5) : 0.0;
                f.hz[f.nc] = (k + dk) * r / F; f.m[f.nc] = m; ++f.nc;
                if (top == 0)
                    for (int q = std::max (b0, (int) (k - lobe)); q <= std::min (b1, (int) (k + lobe)); ++q) top += mag[(size_t) q];
            }
            f.share = tot > 0 ? top / tot : 0.0;
            fr.push_back (f);
        }
        // ankkuri: voimakkain kehys, jossa huippu on selvä (vähintään 35 % kaistan energiasta)
        int anc = -1;
        for (int k = 0; k < (int) fr.size(); ++k)
            if (fr[(size_t) k].nc > 0 && fr[(size_t) k].share > 0.35 && (anc < 0 || fr[(size_t) k].en > fr[(size_t) anc].en)) anc = k;
        double eAll = 0, eV = 0;
        for (auto& f : fr) eAll += f.en;
        if (anc >= 0)
        {
            auto& A = fr[(size_t) anc];
            A.pick = A.hz[0];
            // alioktaavi: jos puolet (tai kolmannes) pienemmällä taajuudella on huippu enintään 6 dB heikompana, se on perustaajuus
            for (int dv : { 3, 2 })
                for (int c = 1; c < A.nc; ++c)
                    if (std::abs (std::log2 (A.hz[c] * dv / A.hz[0])) < 0.04 && A.m[c] > A.m[0] * 0.25) { A.pick = A.hz[c]; dv = 0; break; }
            // seuranta ankkurista molempiin suuntiin: ehdokas, joka on lähinnä edellistä (log-taajuus)
            auto follow = [&] (int dir)
            {
                double prev = A.pick; int gap = 0;
                for (int k = anc + dir; k >= 0 && k < (int) fr.size(); k += dir)
                {
                    auto& f = fr[(size_t) k];
                    int bc = -1; double bs = 1e9;
                    for (int c = 0; c < f.nc; ++c)
                    {
                        const double dl = std::abs (std::log2 (f.hz[c] / prev));
                        const double sc = dl - 0.1 * std::log10 (f.m[c] / f.m[0] + 1e-12);
                        if (dl < 0.25 * (1 + gap) && sc < bs) { bs = sc; bc = c; }
                    }
                    if (bc < 0 || f.share < 0.1) { if (++gap > 4) break; continue; }
                    gap = 0; f.pick = prev = f.hz[bc];
                }
            };
            follow (-1); follow (1);
            int nv = 0;
            for (auto& f : fr) if (f.pick > 0) { eV += f.en; ++nv; }
            s.tonal = (eAll > 0 ? eV / eAll : 0.0) * std::min (1.0, lowFrac / 0.6);
            if (nv >= 3 && s.tonal >= 0.5)
            {
                for (auto& f : fr) if (f.pick > 0) { s.startHz = f.pick; break; }
                std::vector<double> last; double tEnd = 0;
                for (int k = (int) fr.size() - 1; k >= 0 && last.size() < 3; --k)
                    if (fr[(size_t) k].pick > 0 && fr[(size_t) k].en > emax * 1e-3) { last.push_back (fr[(size_t) k].pick); if (tEnd == 0) tEnd = fr[(size_t) k].t; }
                if (! last.empty())
                {
                    std::sort (last.begin(), last.end());
                    double hz = last[last.size() / 2];
                    // tarkennus täydellä näytetaajuudella: YIN-erotus jakson ympäriltä viimeisten kehysten kohdalla
                    const int Wf = (int) (0.020 * s.rate), a0 = std::max (0, (int) ((tEnd - 0.01) * s.rate) - Wf / 2);
                    const int t0 = (int) (s.rate / hz * 0.94), t1 = (int) (s.rate / hz * 1.06) + 1;
                    if (a0 + Wf + t1 + 1 < n && t0 > 2)
                    {
                        std::vector<double> dd ((size_t) (t1 + 2), 0.0);
                        for (int t = t0 - 1; t <= t1 + 1; ++t)
                        {
                            double acc = 0;
                            for (int i = 0; i < Wf; ++i) { const double x = mono (a0 + i) - mono (a0 + i + t); acc += x * x; }
                            dd[(size_t) t] = acc;
                        }
                        int g = t0; for (int t = t0; t <= t1; ++t) if (dd[(size_t) t] < dd[(size_t) g]) g = t;
                        if (g > t0 && g < t1)
                        {
                            const double y0 = dd[(size_t) g - 1], y1 = dd[(size_t) g], y2 = dd[(size_t) g + 1], den = y0 - 2 * y1 + y2;
                            hz = s.rate / (g + (std::abs (den) > 1e-12 ? std::clamp (0.5 * (y0 - y2) / den, -0.5, 0.5) : 0.0));
                        }
                    }
                    s.rootHz = hz;
                    // alkusävel aika-alueessa (50 ms:n spektri levittää nopean liu'un): alipäästö 3 x loppusävel,
                    // nollakohtien välit 3 .. 12 ms:ssa
                    {
                        const double fc = std::clamp (3.0 * hz, 100.0, std::min (2000.0, 0.4 * r));
                        const double w0 = 2.0 * kPi * fc / r, cw = std::cos (w0), al = std::sin (w0) / (2.0 * 0.7071);
                        const double c0 = (1 - cw) / 2 / (1 + al), c1 = (1 - cw) / (1 + al), a1 = -2 * cw / (1 + al), a2 = (1 - al) / (1 + al);
                        double x1 = 0, x2 = 0, y1 = 0, y2 = 0, last = -1, sumP = 0; int np = 0;
                        const int iEnd = std::min (N, (int) (0.040 * r));
                        for (int i = 0; i < iEnd; ++i)
                        {
                            const double o = c0 * y[(size_t) i] + c1 * x1 + c0 * x2 - a1 * y1 - a2 * y2;
                            x2 = x1; x1 = y[(size_t) i];
                            if (i > 0 && y1 < 0 && o >= 0 && i >= (int) (0.003 * r))
                            {
                                const double tz = i - 1 + y1 / (y1 - o);   // nousevan nollakohdan tarkka paikka
                                if (last >= 0) { sumP += tz - last; ++np; }
                                last = tz;
                                if (tz > 0.012 * r && np > 0) break;
                            }
                            y2 = y1; y1 = o;
                        }
                        if (np > 0)
                        {
                            const double st = r * np / sumP;
                            if (st > 0.7 * hz && st < 4.0 * hz) s.startHz = st;
                        }
                    }
                    if (s.startHz <= 0) s.startHz = hz;
                    s.glide = 12.0 * std::log2 (s.startHz / hz);
                }
            }
        }
        else s.tonal = 0.0;
    }
    if (splitMaybe && s.rootHz > 0) { s.splitFound = true; s.splitMs = splitRaw; }
}

enum FilterType { fOff = 0, fLp, fHp, fBp, fCount };
enum DriveType { dOff = 0, dSoft, dHard, dFold, dCount };
enum Listen { lBoth = 0, lHit, lBody };
enum Interp { inNormal = 0, inHq, inVintage, inCount };
enum SplitMode { smTime = 0, smFreq };

// osan (isku tai runko) ketju: EQ (low shelf, peak, high shelf) -> kompressori -> clipperi
struct ChainParams
{
    double lowHz = 100.0, lowDb = 0.0;
    double midHz = 1000.0, midDb = 0.0, midQ = 1.0;
    double highHz = 6000.0, highDb = 0.0;
    double thrDb = 0.0, ratio = 1.0, attackMs = 2.0, releaseMs = 100.0, makeupDb = 0.0;
    double clipDb = 0.0;                 // clipperin ajo (0 = pois); katto 0 dBFS
};

class PartChain
{
public:
    void setup (const ChainParams& c, double fs)
    {
        eqOn = std::abs (c.lowDb) > 0.01 || std::abs (c.midDb) > 0.01 || std::abs (c.highDb) > 0.01;
        for (int ch = 0; ch < 2; ++ch)
        {
            lo[ch].shelf (false, std::clamp (c.lowHz, 10.0, 0.45 * fs), c.lowDb, fs);
            mid[ch].peak (std::clamp (c.midHz, 20.0, 0.45 * fs), std::clamp (c.midQ, 0.1, 20.0), c.midDb, fs);
            hi[ch].shelf (true, std::clamp (c.highHz, 20.0, 0.45 * fs), c.highDb, fs);
            lo[ch].reset(); mid[ch].reset(); hi[ch].reset();
        }
        ratio = std::max (1.0, c.ratio); thr = c.thrDb;
        compOn = ratio > 1.001 && thr < -0.01;
        aK = 1.0 - std::exp (-1.0 / (std::max (0.01, c.attackMs) * 0.001 * fs));
        rK = 1.0 - std::exp (-1.0 / (std::max (1.0, c.releaseMs) * 0.001 * fs));
        envDb = -120.0;
        makeup = std::pow (10.0, c.makeupDb / 20.0);
        clipOn = c.clipDb > 0.01; clipG = std::pow (10.0, c.clipDb / 20.0);
        active = eqOn || compOn || clipOn || std::abs (c.makeupDb) > 0.01;
    }
    bool active = false;
    double grDb = 0.0;                   // viimeisin vaimennus (mittari)

    void process (double& l, double& r)
    {
        if (eqOn) { l = hi[0].tick (mid[0].tick (lo[0].tick (l))); r = hi[1].tick (mid[1].tick (lo[1].tick (r))); }
        if (compOn)
        {
            // stereolinkattu huippuilmaisin dB-alueella, pehmeä polvi 6 dB
            const double lvl = 20.0 * std::log10 (std::max (std::abs (l), std::abs (r)) + 1e-9);
            envDb += (lvl > envDb ? aK : rK) * (lvl - envDb);
            const double over = envDb - thr, knee = 6.0, slope = 1.0 - 1.0 / ratio;
            double red = 0.0;
            if (over > 0.5 * knee) red = over * slope;
            else if (over > -0.5 * knee) { const double x = over + 0.5 * knee; red = slope * x * x / (2.0 * knee); }
            grDb = red;
            const double g = std::pow (10.0, -red / 20.0);
            l *= g; r *= g;
        }
        l *= makeup; r *= makeup;
        if (clipOn) { l = clip (l * clipG); r = clip (r * clipG); }
    }

private:
    // lähes kova leikkuri, katto 1.0 (pehmeä vain aivan katon tuntumassa)
    static double clip (double x) { const double a = std::abs (x); return x / std::pow (1.0 + std::pow (a, 8.0), 0.125); }
    kfx::Biquad lo[2], mid[2], hi[2];
    bool eqOn = false, compOn = false, clipOn = false;
    double ratio = 1, thr = 0, aK = 1, rK = 1, envDb = -120, makeup = 1, clipG = 1;
};

// Linkwitz-Riley LR4 -jakosuodin (kaksi Butterworth-2:ta sarjassa kummallekin kaistalle). LP + HP = kaikkipäästö.
class Crossover
{
public:
    void setup (double hz, double fs)
    {
        hz = std::clamp (hz, 20.0, 0.45 * fs);
        const double w = 2.0 * kPi * hz / fs, c = std::cos (w), al = std::sin (w) / (2.0 * std::sqrt (0.5)), a0 = 1.0 + al;
        for (int ch = 0; ch < 2; ++ch)
            for (int i = 0; i < 2; ++i)
            {
                auto& L = lp[ch][i]; auto& H = hp[ch][i];
                L.b0 = (1.0 - c) / 2.0 / a0; L.b1 = (1.0 - c) / a0; L.b2 = L.b0; L.a1 = -2.0 * c / a0; L.a2 = (1.0 - al) / a0;
                H.b0 = (1.0 + c) / 2.0 / a0; H.b1 = -(1.0 + c) / a0; H.b2 = H.b0; H.a1 = L.a1; H.a2 = L.a2;
                L.reset(); H.reset();
            }
    }
    void process (int ch, double x, double& low, double& high)
    {
        low = lp[ch][1].tick (lp[ch][0].tick (x));
        high = hp[ch][1].tick (hp[ch][0].tick (x));
    }

private:
    kfx::Biquad lp[2][2], hp[2][2];
};

// Ikkunoitu sinc -taulukko HQ-interpolointiin: f(u) = sinc(u) * Kaiser(u / H), u = 0..H (H = puolileveys näytteinä).
// Lasketaan kerran (prepare kutsuu, ettei äänisäie varaa muistia).
struct SincTable
{
    static constexpr int H = 16, R = 512;    // puolileveys, tarkkuus (pisteitä näytettä kohden)
    static constexpr double beta = 8.0;
    float v[H * R + 2];
    SincTable()
    {
        auto i0 = [] (double x) { double s = 1, t = 1; for (int k = 1; k < 30; ++k) { t *= (x / (2.0 * k)) * (x / (2.0 * k)); s += t; } return s; };
        const double n = i0 (beta);
        for (int i = 0; i <= H * R + 1; ++i)
        {
            const double u = (double) i / R;
            const double sn = u < 1e-12 ? 1.0 : std::sin (kPi * u) / (kPi * u);
            const double w = u >= H ? 0.0 : i0 (beta * std::sqrt (1.0 - (u / H) * (u / H))) / n;
            v[i] = (float) (sn * w);
        }
    }
    double at (double u) const   // u >= 0
    {
        const double x = u * R; const int i = (int) x;
        if (i >= H * R) return 0.0;
        const double f = x - i;
        return v[i] + (v[i + 1] - v[i]) * f;
    }
    static const SincTable& get() { static const SincTable t; return t; }
};

struct Params
{
    double start = 0.0, end = 1.0;       // osuus samplesta (0..1)
    double fadeInMs = 0.0, fadeOutMs = 2.0;
    bool reverse = false, normalize = false;
    double tune = 0.0, fine = 0.0;       // puolisävelet, sentit
    double pitchEnv = 0.0, pitchEnvMs = 30.0;   // sävelverho: alku (puolisäveliä), aika (-60 dB)
    double attackMs = 0.0, holdMs = 0.0, decayMs = 0.0;   // decay 0 = sample soi loppuun
    double curve = 0.0;                  // -1 = nopea alku, 0 = eksponentti, +1 = pitkä alku
    double velLevel = 0.6;
    // iskun ja rungon jako
    bool split = false;
    double splitMs = 10.0, xfadeMs = 2.0;
    double hitDb = 0.0, bodyDb = 0.0, hitTune = 0.0, hitOffsetMs = 0.0;
    int listen = lBoth;
    int splitMode = smTime;
    double xoverHz = 2000.0;             // FREQ-jaon raja (alle = runko, yli = isku)
    ChainParams hitChain, bodyChain;     // osien ketjut (vain jaon ollessa päällä)
    int interp = inNormal;
    // suodin
    int filter = fOff;
    double cutoff = 8000.0, reso = 0.0, fenvOct = 0.0, fenvMs = 80.0, velCutoff = 0.0;
    // särö ja lo-fi
    int drive = dOff; double driveAmt = 0.0;
    double bits = 16.0, lofiRate = 48000.0;
    double vel = 1.0;
};

class Voice
{
public:
    void prepare (double sampleRate) { fs = sampleRate; on = false; (void) SincTable::get(); }
    bool active() const { return on; }
    // häivytys ja sammutus (choke, saman äänen uusi isku). sec = häivytysaika (oletus 5 ms). Pidempi kutsu ei
    // hidasta jo alkanutta lyhyempää häivytystä, mutta lyhyempi nopeuttaa pidempää (esim. choke 300 ms + uusi isku).
    void release (double sec = 0.005) { if (on) fadeStep = std::max (fadeStep, 1.0 / (std::max (0.001, sec) * fs)); }

    void trigger (const SampleData* d, const Params& prm)
    {
        s = d; p = prm; on = false;
        if (s == nullptr || s->length < 4) return;
        const int n = s->length;
        r0 = std::clamp ((int) std::lround (std::min (p.start, p.end) * n), 0, n - 2);
        r1 = std::clamp ((int) std::lround (std::max (p.start, p.end) * n), r0 + 2, n);
        regLen = r1 - r0;
        base = s->rate / fs * std::exp2 ((p.tune + p.fine / 100.0) / 12.0);
        hitMul = std::exp2 (p.hitTune / 12.0);
        fadeIn = std::max (0.0, p.fadeInMs * 0.001 * s->rate); fadeOut = std::max (0.0, p.fadeOutMs * 0.001 * s->rate);
        const double sr = s->rate * 0.001;
        splitAt = std::clamp (p.splitMs * sr, 0.0, (double) regLen); xf = std::max (1.0, p.xfadeMs * sr);
        hitG = std::pow (10.0, p.hitDb / 20.0) * (p.listen == lBody ? 0.0 : 1.0);
        bodyG = std::pow (10.0, p.bodyDb / 20.0) * (p.listen == lHit ? 0.0 : 1.0);
        // ajoitus: positiivinen siirto viivästää iskua, negatiivinen runkoa
        const double off = p.hitOffsetMs * 0.001 * fs;
        const bool timeSplit = p.split && p.splitMode != smFreq;
        hitWait = timeSplit && off > 0 ? off : 0.0; bodyWait = timeSplit && off < 0 ? -off : 0.0;
        interp = std::clamp (p.interp, 0, (int) inCount - 1);
        if (p.split)
        {
            hitCh.setup (p.hitChain, fs); bodyCh.setup (p.bodyChain, fs);
            if (p.splitMode == smFreq) xo.setup (p.xoverHz, fs);
        }
        else hitCh.active = bodyCh.active = false;
        ph = pb = 0.0;
        pe = 1.0; peR = std::exp (-6.9078 / (std::max (1.0, p.pitchEnvMs) * 0.001 * fs));
        const double v = std::clamp (p.vel, 0.0, 1.0);
        gain = (1.0 - std::clamp (p.velLevel, 0.0, 1.0) * (1.0 - std::pow (v, 1.5)));
        if (p.normalize && s->peak > 1e-6f) gain /= s->peak;
        // verho
        t = 0; aN = p.attackMs * 0.001 * fs; hN = p.holdMs * 0.001 * fs; dN = p.decayMs * 0.001 * fs;
        curveK = std::exp2 (std::clamp (p.curve, -1.0, 1.0) * -2.5);   // potenssi: <1 pitkä alku, >1 nopea alku
        // suodin
        fe = 1.0; feR = std::exp (-6.9078 / (std::max (1.0, p.fenvMs) * 0.001 * fs));
        velOct = std::clamp (p.velCutoff, -1.0, 1.0) * 3.0 * (v - 1.0);
        for (auto& z : fz) z = { 0, 0 };
        ctl = 0;
        // lo-fi
        holdStep = std::clamp (p.lofiRate, 500.0, fs) / fs; holdPh = 1.0; held[0] = held[1] = 0;
        q = std::pow (2.0, std::clamp (p.bits, 2.0, 16.0) - 1.0); bitsOn = p.bits < 15.5;
        driveG = 1.0 + std::clamp (p.driveAmt, 0.0, 1.0) * 15.0;
        fade = 1.0; fadeStep = 0.0; tail = 0;
        on = true;
    }

    void tick (float& outL, float& outR)
    {
        if (! on) { outL = outR = 0; return; }
        // sävelverho
        const double rate = base * std::exp2 (p.pitchEnv * pe / 12.0);
        pe *= peR;
        double l = 0, r = 0;
        bool alive = false;
        if (! p.split)
        {
            if (pb < regLen) { alive = true; read (pb, 1.0, rate, l, r); pb += rate; }
            l *= gain; r *= gain;
        }
        else
        {
            double hl = 0, hr = 0, bl = 0, br = 0;
            if (p.splitMode == smFreq)
            {
                // yksi lukupää, kaistat LR4-jakosuotimella: ylä = isku, ala = runko
                double x0 = 0, x1 = 0;
                if (pb < regLen) { alive = true; read (pb, 1.0, rate, x0, x1); pb += rate; }
                xo.process (0, x0, bl, hl); xo.process (1, x1, br, hr);
                hl *= hitG; hr *= hitG; bl *= bodyG; br *= bodyG;
            }
            else
            {
                // runko: alkaa jakokohdan ristihäivytyksestä
                if (bodyWait > 0) { bodyWait -= 1.0; alive = true; }
                else if (pb < regLen)
                {
                    alive = true;
                    const double w = smooth ((pb - (splitAt - 0.5 * xf)) / xf);
                    if (w > 0.0) read (pb, w * bodyG, rate, bl, br);
                    pb += rate;
                }
                // isku: loppuu ristihäivytyksen jälkeen
                if (hitWait > 0) { hitWait -= 1.0; alive = true; }
                else if (ph < std::min ((double) regLen, splitAt + 0.5 * xf))
                {
                    alive = true;
                    const double w = 1.0 - smooth ((ph - (splitAt - 0.5 * xf)) / xf);
                    if (w > 0.0) read (ph, w * hitG, rate * hitMul, hl, hr);
                    ph += rate * hitMul;
                }
            }
            hl *= gain; hr *= gain; bl *= gain; br *= gain;
            if (hitCh.active) hitCh.process (hl, hr);
            if (bodyCh.active) bodyCh.process (bl, br);
            l = hl + bl; r = hr + br;
        }
        // amp-verho (AHD)
        double env = 1.0;
        const double tt = (double) t;
        if (tt < aN) env = tt / aN;
        else if (dN > 0.0 && tt >= aN + hN)
        {
            const double x = (tt - aN - hN) / dN;
            if (x >= 1.0) { on = false; outL = outR = 0; return; }
            env = std::pow (1.0 - x, 1.0 / curveK) * std::exp (-3.0 * x);
        }
        l *= env; r *= env;
        // suodin
        if (p.filter != fOff)
        {
            if (ctl-- <= 0) { ctl = 16; setFilter(); }
            l = svf (0, l); r = svf (1, r);
            fe *= feR;
        }
        // särö
        if (p.drive != dOff)
        {
            switch (p.drive)
            {
                case dSoft: { const double nm = 1.0 / std::tanh (std::min (3.0, driveG * 0.5)); l = std::tanh (l * driveG * 0.5) * nm; r = std::tanh (r * driveG * 0.5) * nm; break; }
                case dHard: { const double c = 1.0 / std::sqrt (driveG); l = std::clamp (l, -c, c) / c * 0.9; r = std::clamp (r, -c, c) / c * 0.9; break; }
                default: { l = std::sin (l * driveG * 0.5 * kPi * 0.5) * 0.9; r = std::sin (r * driveG * 0.5 * kPi * 0.5) * 0.9; break; }
            }
        }
        // lo-fi
        if (holdStep < 0.999 || bitsOn)
        {
            holdPh += holdStep;
            if (holdPh >= 1.0)
            {
                holdPh -= std::floor (holdPh);
                held[0] = bitsOn ? std::round (std::clamp (l, -1.0, 1.0) * q) / q : l;
                held[1] = bitsOn ? std::round (std::clamp (r, -1.0, 1.0) * q) / q : r;
            }
            l = held[0]; r = held[1];
        }
        if (fadeStep > 0) { fade -= fadeStep; if (fade <= 0) { on = false; fade = 0; } }
        outL = (float) (l * fade); outR = (float) (r * fade);
        ++t;
        if (! alive && t > (int64_t) aN + 64)
        {
            // suotimen ja lo-fi:n hännälle hetki aikaa
            if (++tail > (int) (0.02 * fs)) on = false;
        }
    }

private:
    static double smooth (double u) { u = std::clamp (u, 0.0, 1.0); return u * u * (3.0 - 2.0 * u); }
    // lukupää: paikka alueen alusta (lähdenäytteinä), interpolointi, häivytykset. rate = lähdenäytteitä / ulostulonäyte.
    void read (double pos, double w, double rate, double& l, double& r) const
    {
        double g = w;
        if (fadeIn > 0.0 && pos < fadeIn) g *= pos / fadeIn;
        if (fadeOut > 0.0 && pos > regLen - fadeOut) g *= std::max (0.0, (regLen - pos) / fadeOut);
        if (g <= 0.0) return;
        const int i = (int) pos; const double f = pos - i;
        double vL, vR;
        const bool st = s->channels > 1;
        switch (interp)
        {
            case inVintage: vL = at (0, i); vR = st ? at (1, i) : vL; break;
            case inHq: sinc (i, f, rate, vL, vR); if (! st) vR = vL; break;
            default: vL = herm (0, i, f); vR = st ? herm (1, i, f) : vL; break;
        }
        l += vL * g; r += vR * g;
    }
    // HQ: ikkunoitu sinc, rajataajuus fc = min(1, 1/rate) (suhteessa lähteen Nyquistiin). Alueen ulkopuoli = hiljaisuus.
    void sinc (int i, double f, double rate, double& vL, double& vR) const
    {
        const auto& T = SincTable::get();
        const double fc = std::max (1.0 / 8.0, std::min (1.0, 1.0 / std::max (1e-6, rate)));
        const int half = (int) std::ceil (SincTable::H / fc);
        const bool st = s->channels > 1;
        double sl = 0, sr = 0, sw = 0;
        for (int k = -half + 1; k <= half; ++k)
        {
            const double d = std::abs ((double) k - f);
            const double w = T.at (d * fc);
            if (w == 0.0) continue;
            sw += w;
            const int j = i + k;
            if (j < 0 || j >= regLen) continue;
            sl += w * at (0, j);
            if (st) sr += w * at (1, j);
        }
        const double n = sw != 0.0 ? 1.0 / sw : 0.0;   // DC-vahvistus täsmälleen 1
        vL = sl * n; vR = sr * n;
    }
    double at (int c, int i) const
    {
        i = std::clamp (i, 0, regLen - 1);
        const int k = p.reverse ? r1 - 1 - i : r0 + i;
        return s->ch[c][(size_t) k];
    }
    double herm (int c, int i, double f) const
    {
        const double y0 = at (c, i - 1), y1 = at (c, i), y2 = at (c, i + 1), y3 = at (c, i + 2);
        const double c1 = 0.5 * (y2 - y0), c2 = y0 - 2.5 * y1 + 2.0 * y2 - 0.5 * y3, c3 = 0.5 * (y3 - y0) + 1.5 * (y1 - y2);
        return ((c3 * f + c2) * f + c1) * f + y1;
    }
    void setFilter()
    {
        const double hz = std::clamp (p.cutoff * std::exp2 (p.fenvOct * fe + velOct), 20.0, 0.45 * fs);
        const double g = std::tan (kPi * hz / fs);
        k = 2.0 - 1.9 * std::clamp (p.reso, 0.0, 1.0);
        a1 = 1.0 / (1.0 + g * (g + k)); a2 = g * a1; a3 = g * a2;
    }
    double svf (int c, double x)
    {
        auto& z = fz[c];
        const double v3 = x - z.s2, v1 = a1 * z.s1 + a2 * v3, v2 = z.s2 + a2 * z.s1 + a3 * v3;
        z.s1 = 2.0 * v1 - z.s1; z.s2 = 2.0 * v2 - z.s2;
        switch (p.filter)
        {
            case fHp: return x - k * v1 - v2;
            case fBp: return v1 * k;
            default: return v2;
        }
    }

    double fs = 48000;
    const SampleData* s = nullptr;
    Params p;
    int interp = inNormal;
    PartChain hitCh, bodyCh;
    Crossover xo;
    bool on = false;
    int r0 = 0, r1 = 0, regLen = 0;
    double base = 1, hitMul = 1, fadeIn = 0, fadeOut = 0, splitAt = 0, xf = 1, hitG = 1, bodyG = 1, hitWait = 0, bodyWait = 0;
    double ph = 0, pb = 0, pe = 1, peR = 0, gain = 1;
    int64_t t = 0; double aN = 0, hN = 0, dN = 0, curveK = 1;
    double fe = 1, feR = 0, velOct = 0, k = 2, a1 = 0, a2 = 0, a3 = 0;
    struct Z { double s1, s2; } fz[2] {};
    int ctl = 0, tail = 0;
    double holdStep = 1, holdPh = 1, held[2] {}, q = 32768, driveG = 1;
    bool bitsOn = false;
    double fade = 1, fadeStep = 0;
};
} // namespace ksamp
