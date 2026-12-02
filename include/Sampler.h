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
// Ketju: lukupäät (sävel + sävelverho, Hermite-interpolointi) -> alku- ja loppuhäivytys -> amp-verho (AHD)
//        -> suodin (LP / HP / BP, verho, velocity) -> särö (soft / hard / fold) -> lo-fi (näytetaajuus, bitit)
#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>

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
    double rootHz = 0.0;           // perussävel (0 = ei löytynyt)
    double splitMs = 10.0;         // ehdotettu iskun ja rungon jakokohta
    double lengthMs() const { return length * 1000.0 / rate; }
};

// nuotti taajuudesta (A4 = 440 Hz): MIDI-nuotti ja sentit
inline void hzToNote (double hz, int& note, double& cents)
{
    const double m = 69.0 + 12.0 * std::log2 (std::max (1e-6, hz) / 440.0);
    note = (int) std::lround (m); cents = (m - note) * 100.0;
}

// --- analyysi: huippu, RMS, DC, perussävel (YIN) ja transientin loppu
inline void analyze (SampleData& s)
{
    const int n = s.length;
    if (n <= 0) return;
    auto mono = [&] (int i) { return s.channels > 1 ? 0.5f * (s.ch[0][(size_t) i] + s.ch[1][(size_t) i]) : s.ch[0][(size_t) i]; };
    double e = 0, sum = 0; float pk = 0;
    for (int c = 0; c < s.channels; ++c)
        for (int i = 0; i < n; ++i) { const float v = s.ch[c][(size_t) i]; pk = std::max (pk, std::abs (v)); e += (double) v * v; sum += v; }
    s.peak = pk; s.rms = (float) std::sqrt (e / ((double) n * s.channels)); s.dc = (float) (sum / ((double) n * s.channels));
    // transientin loppu: korkeiden taajuuksien (erotus) verho 0,5 ms:n ikkunoissa; ensimmäinen kohta huipun jälkeen,
    // jossa se on pudonnut 24 dB. Rajat 2 ms .. 80 ms ja enintään 40 % pituudesta.
    {
        const int w = std::max (4, (int) (0.0005 * s.rate));
        std::vector<double> env;
        for (int i = 1; i + w < n; i += w)
        {
            double a = 0; for (int k = i; k < i + w; ++k) { const double d = mono (k) - mono (k - 1); a += d * d; }
            env.push_back (std::sqrt (a / w));
        }
        double mx = 0; size_t at = 0;
        for (size_t i = 0; i < env.size() && i * w < (size_t) (0.05 * s.rate); ++i) if (env[i] > mx) { mx = env[i]; at = i; }
        size_t j = at;
        while (j < env.size() && env[j] > mx * 0.063) ++j;
        const double ms = (double) (j * (size_t) w) * 1000.0 / s.rate;
        s.splitMs = std::clamp (ms, 2.0, std::min (80.0, 0.4 * s.lengthMs()));
    }
    // perussävel: YIN rungosta (jakokohdan jälkeen), 30 .. 2000 Hz
    {
        const int a = std::min (n - 1, (int) (std::max (s.splitMs, 5.0) * 0.001 * s.rate));
        const int W = std::min ((int) (0.08 * s.rate), (n - a) / 2);
        const int tMin = std::max (2, (int) (s.rate / 2000.0)), tMax = std::min (W - 1, (int) (s.rate / 30.0));
        s.rootHz = 0.0;
        if (W > 64 && tMax > tMin + 2)
        {
            std::vector<double> d ((size_t) tMax + 2, 0.0);
            for (int t = 1; t <= tMax + 1; ++t)
            {
                double acc = 0;
                for (int i = 0; i < W; ++i) { const double x = mono (a + i) - mono (a + i + t); acc += x * x; }
                d[(size_t) t] = acc;
            }
            // kumulatiivinen keskiarvonormitus
            double run = 0; std::vector<double> dn (d.size(), 1.0);
            for (int t = 1; t < (int) d.size(); ++t) { run += d[(size_t) t]; dn[(size_t) t] = run > 0 ? d[(size_t) t] * t / run : 1.0; }
            int best = -1;
            for (int t = tMin; t <= tMax; ++t)
                if (dn[(size_t) t] < 0.15) { while (t + 1 <= tMax && dn[(size_t) t + 1] < dn[(size_t) t]) ++t; best = t; break; }
            if (best > 0)
            {
                // parabolinen tarkennus
                const double y0 = dn[(size_t) best - 1], y1 = dn[(size_t) best], y2 = dn[(size_t) best + 1];
                const double den = y0 - 2 * y1 + y2;
                const double tt = best + (std::abs (den) > 1e-12 ? 0.5 * (y0 - y2) / den : 0.0);
                s.rootHz = s.rate / tt;
            }
        }
    }
}

enum FilterType { fOff = 0, fLp, fHp, fBp, fCount };
enum DriveType { dOff = 0, dSoft, dHard, dFold, dCount };
enum Listen { lBoth = 0, lHit, lBody };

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
    void prepare (double sampleRate) { fs = sampleRate; on = false; }
    bool active() const { return on; }
    void release() { if (on && fadeStep == 0) fadeStep = 1.0 / (0.005 * fs); }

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
        hitWait = p.split && off > 0 ? off : 0.0; bodyWait = p.split && off < 0 ? -off : 0.0;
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
            if (pb < regLen) { alive = true; read (pb, 1.0, l, r); pb += rate; }
        }
        else
        {
            // runko: alkaa jakokohdan ristihäivytyksestä
            if (bodyWait > 0) { bodyWait -= 1.0; alive = true; }
            else if (pb < regLen)
            {
                alive = true;
                const double w = smooth ((pb - (splitAt - 0.5 * xf)) / xf);
                if (w > 0.0) read (pb, w * bodyG, l, r);
                pb += rate;
            }
            // isku: loppuu ristihäivytyksen jälkeen
            if (hitWait > 0) { hitWait -= 1.0; alive = true; }
            else if (ph < std::min ((double) regLen, splitAt + 0.5 * xf))
            {
                alive = true;
                const double w = 1.0 - smooth ((ph - (splitAt - 0.5 * xf)) / xf);
                if (w > 0.0) read (ph, w * hitG, l, r);
                ph += rate * hitMul;
            }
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
        l *= env * gain; r *= env * gain;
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
    // lukupää: paikka alueen alusta (lähdenäytteinä), Hermite, häivytykset
    void read (double pos, double w, double& l, double& r) const
    {
        double g = w;
        if (fadeIn > 0.0 && pos < fadeIn) g *= pos / fadeIn;
        if (fadeOut > 0.0 && pos > regLen - fadeOut) g *= std::max (0.0, (regLen - pos) / fadeOut);
        if (g <= 0.0) return;
        const int i = (int) pos; const double f = pos - i;
        const double vL = herm (0, i, f), vR = s->channels > 1 ? herm (1, i, f) : vL;
        l += vL * g; r += vR * g;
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
