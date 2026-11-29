#pragma once
// Rumpupalikat (ei JUCEa), alun perin Pum-rumpusyntikasta:
//   Rng        — nopea xorshift-satunnaisluku (siemen -> toistettava)
//   EnvPts     — piirrettävä murtoviivaverho: enintään 16 pistettä (aika 0..1, taso 0..1, käyrä -1..1)
//                evalEnv(e, x); curveShape: c > 0 = nopea muutos alussa (eksponenttimainen), c < 0 = hidas
//   EnvTable   — verho taulukoituna (256 askelta) äänisäikeen nopeaan lukuun
//   NoiseGen   — kohinalähteet, tehollisarvo ~0,3 kaikilla:
//                valkoinen, vaaleanpunainen, ruskea, velvet (harvat satunnaiset impulssit), rätinä (pöly),
//                metalli (808-hatin kuusi polyBLEP-kanttiaaltoa), NES-LFSR pitkä ja lyhyt (93 askeleen jakso)
//   Crush      — bittimurska + näytetaajuuden pudotus
//   SmallRoom  — lyhyt neljän viiveen FDN-huone (koko, tummuus)
//   DelayLine  — lyhyt viivelinja
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>

namespace kdrum
{
constexpr double kPi = 3.14159265358979323846;
constexpr int kBpMax = 16;
enum NoiseType { nWhite = 0, nPink, nBrown, nVelvet, nCrackle, nMetal, nNesLong, nNesShort, nNoiseCount };
inline const char* noiseName (int t)
{
    static const char* n[] = { "White", "Pink", "Brown", "Velvet", "Crackle", "Metal", "NES long", "NES short" };
    return (t >= 0 && t < nNoiseCount) ? n[t] : "?";
}

// --- Verhot: pisteet (aika 0..1 nouseva, taso 0..1, käyrä -1..1 segmentille, joka päättyy pisteeseen)
struct EnvPts
{
    int n = 2;
    float t[kBpMax] {}, v[kBpMax] {}, c[kBpMax] {};
};
// käyrä: c > 0 = nopea muutos alussa (eksponenttimainen), c < 0 = hidas alussa
inline float curveShape (float u, float c)
{
    if (c > 0.001f) return 1.0f - std::pow (1.0f - u, 1.0f + 6.0f * c);
    if (c < -0.001f) return std::pow (u, 1.0f - 6.0f * c);
    return u;
}
inline float evalEnv (const EnvPts& e, float x)
{
    if (e.n <= 0) return 0.0f;
    if (x <= e.t[0]) return e.v[0];
    for (int i = 1; i < e.n; ++i)
        if (x <= e.t[i])
        {
            const float span = e.t[i] - e.t[i - 1];
            const float u = span > 1e-6f ? (x - e.t[i - 1]) / span : 1.0f;
            return e.v[i - 1] + (e.v[i] - e.v[i - 1]) * curveShape (u, e.c[i]);
        }
    return e.v[e.n - 1];
}

struct Rng
{
    uint32_t s = 1;
    explicit Rng (uint32_t seed = 1) : s (seed * 2654435761u + 0x9E3779B9u) { if (s == 0) s = 1; next(); next(); }
    uint32_t next() { s ^= s << 13; s ^= s >> 17; s ^= s << 5; return s; }
    float uni() { return (float) (next() >> 8) * (1.0f / 16777216.0f); }   // 0..1
    float bi() { return uni() * 2.0f - 1.0f; }                              // -1..1
};

// Taulukoitu verho (256 askelta) nopeaan lukuun äänisäikeessä
struct EnvTable
{
    static constexpr int N = 256;
    float v[N + 1] {};
    void build (const EnvPts& e) { for (int i = 0; i <= N; ++i) v[i] = evalEnv (e, (float) i / N); }
    float at (double x) const
    {
        if (x <= 0.0) return v[0];
        if (x >= 1.0) return v[N];
        const double p = x * N; const int i = (int) p; const float f = (float) (p - i);
        return v[i] + (v[i + 1] - v[i]) * f;
    }
};

// Kohinalähteet. Tasot on kalibroitu niin, että tehollisarvo on noin 0,3 kaikilla tyypeillä.
struct NoiseGen
{
    int type = 0;
    double fs = 48000;
    Rng r;
    float pb[7] {};
    float brown = 0;
    // velvet
    double velP = 16, velCnt = 0; int velK = 0; float velAmp = 1;
    // rätinä
    float crProb = 0.01f, crZ = 0, crZ2 = 0;
    // metalli: kuusi kanttiaaltoa (808-hatin suhteet)
    double ph[6] {}, inc[6] {};
    // NES-LFSR
    uint32_t reg = 1; double lph = 0, linc = 0.5; bool shortMode = false; float lout = 1;

    void init (int t, double sampleRate, uint32_t seed, float velvetHz, float crackleHz, float metalHz, float lfsrHz)
    {
        type = t; fs = sampleRate; r = Rng (seed);
        for (auto& b : pb) b = 0; brown = 0;
        velP = std::max (1.5, fs / velvetHz); velCnt = 0; velK = (int) (r.uni() * velP); velAmp = 0.3f * (float) std::sqrt (velP);
        crProb = (float) (crackleHz / fs); crZ = crZ2 = 0;
        static const double ratio[6] = { 1.0, 1.4827, 1.8003, 2.5460, 2.6303, 3.8968 };
        for (int i = 0; i < 6; ++i)
        {
            ph[i] = r.uni(); inc[i] = std::min (0.45, metalHz * ratio[i] / fs);
        }
        reg = 1 + (r.next() & 0x7ffe); lph = 0; linc = lfsrHz / fs; shortMode = (t == 7); lout = 1;
    }
    static float blep (double t, double dt)
    {
        if (t < dt) { t /= dt; return (float) (t + t - t * t - 1.0); }
        if (t > 1.0 - dt) { t = (t - 1.0) / dt; return (float) (t * t + t + t + 1.0); }
        return 0.0f;
    }
    float tick()
    {
        switch (type)
        {
            case 1: // vaaleanpunainen (Kellet)
            {
                const float w = r.bi();
                pb[0] = 0.99886f * pb[0] + w * 0.0555179f; pb[1] = 0.99332f * pb[1] + w * 0.0750759f;
                pb[2] = 0.96900f * pb[2] + w * 0.1538520f; pb[3] = 0.86650f * pb[3] + w * 0.3104856f;
                pb[4] = 0.55000f * pb[4] + w * 0.5329522f; pb[5] = -0.7616f * pb[5] - w * 0.0168980f;
                const float y = pb[0] + pb[1] + pb[2] + pb[3] + pb[4] + pb[5] + pb[6] + w * 0.5362f;
                pb[6] = w * 0.115926f;
                return y * 0.166f;
            }
            case 2: // ruskea
                brown = 0.995f * brown + 0.06f * r.bi();
                return brown * 0.82f;
            case 3: // velvet: yksi satunnaismerkkinen impulssi satunnaisessa kohdassa jokaista jaksoa
            {
                float y = 0.0f;
                if ((int) velCnt == velK) y = (r.next() & 1) ? velAmp : -velAmp;
                velCnt += 1.0;
                if (velCnt >= velP) { velCnt -= velP; velK = (int) (r.uni() * velP); }
                return y;
            }
            case 4: // rätinä: harvoja eri kokoisia napsuja, lyhyt soiva häntä + ohut pohja
            {
                if (r.uni() < crProb) crZ += (r.next() & 1 ? 1.0f : -1.0f) * (0.4f + 1.6f * r.uni() * r.uni());
                crZ2 = 0.55f * crZ2 + crZ; crZ *= 0.35f;
                return crZ2 * 0.55f * (float) std::sqrt (0.0125 / std::max (1e-4, (double) crProb)) * 2.0f + 0.03f * r.bi();
            }
            case 5: // metalli
            {
                float y = 0.0f;
                for (int i = 0; i < 6; ++i)
                {
                    double& p = ph[i];
                    float sq = p < 0.5 ? 1.0f : -1.0f;
                    sq += blep (p, inc[i]);
                    double p2 = p + 0.5; if (p2 >= 1.0) p2 -= 1.0;
                    sq -= blep (p2, inc[i]);
                    y += sq;
                    p += inc[i]; if (p >= 1.0) p -= 1.0;
                }
                return y * 0.125f;
            }
            case 6: case 7: // NES: 15-bittinen siirtorekisteri, lyhyt tila = 93 askeleen jakso (sävyllinen)
            {
                lph += linc;
                int guard = 0;
                while (lph >= 1.0 && guard++ < 8)
                {
                    lph -= 1.0;
                    const uint32_t fb = (reg ^ (reg >> (shortMode ? 6 : 1))) & 1u;
                    reg = (reg >> 1) | (fb << 14);
                    lout = (reg & 1u) ? -1.0f : 1.0f;
                }
                if (lph >= 1.0) lph -= std::floor (lph);
                return lout * 0.3f;
            }
            default: return r.bi() * 0.52f; // valkoinen
        }
    }
};

// bittimurska + näytetaajuuden pudotus
struct Crush
{
    double ph = 0, inc = 1; float hold = 0, q = 0; bool on = false;
    void set (float bits, float rate, double fs)
    {
        inc = std::min (1.0, rate / fs);
        q = bits < 15.5f ? std::pow (2.0f, bits - 1.0f) : 0.0f;
        on = inc < 0.999 || q > 0.0f;
        ph = 1.0; hold = 0;
    }
    float process (float x)
    {
        if (! on) return x;
        ph += inc;
        if (ph >= 1.0)
        {
            ph -= 1.0;
            hold = q > 0.0f ? std::round (std::clamp (x, -2.0f, 2.0f) * q) / q : x;
        }
        return hold;
    }
};

// ---------------------------------------------------------------------------
// SmallRoom: lyhyt huone, neljän viiveen FDN (Hadamard), vaimennus silmukassa.
// allocate(fs) kerran, set(koko 0..1, tummuus 0..1, fs) nollaa ja asettaa, process(mono, L, R).
struct SmallRoom
{
    std::vector<float> buf[4];
    int len[4] {}, pos[4] {};
    float g[4] {}, lp[4] {}, a = 0.5f;
    void allocate (double fs) { for (auto& b : buf) b.assign ((size_t) (fs * 0.12) + 8, 0.0f); }
    void set (float size, float damp, double fs)
    {
        static const float base[4] = { 23.1f, 29.3f, 33.7f, 41.9f };
        const float rt = 0.1f + 0.9f * size;
        for (int i = 0; i < 4; ++i)
        {
            const float ms = base[i] * (0.35f + 1.3f * size);
            len[i] = std::clamp ((int) (ms * 0.001 * fs), 8, (int) buf[i].size() - 2);
            g[i] = std::pow (10.0f, -3.0f * (ms * 0.001f) / rt);
            pos[i] = 0; lp[i] = 0;
            std::fill (buf[i].begin(), buf[i].end(), 0.0f);
        }
        const float fc = 16000.0f * (1.0f - damp) + 1500.0f * damp;
        a = 1.0f - std::exp (-2.0f * (float) kPi * std::min (fc, 0.45f * (float) fs) / (float) fs);
    }
    void process (float in, float& outL, float& outR)
    {
        float d[4];
        for (int i = 0; i < 4; ++i)
        {
            int rp = pos[i] - len[i]; if (rp < 0) rp += (int) buf[i].size();
            d[i] = buf[i][(size_t) rp];
            lp[i] += a * (d[i] - lp[i]);
            d[i] = lp[i];
        }
        const float h0 = 0.5f * (d[0] + d[1] + d[2] + d[3]), h1 = 0.5f * (d[0] - d[1] + d[2] - d[3]);
        const float h2 = 0.5f * (d[0] + d[1] - d[2] - d[3]), h3 = 0.5f * (d[0] - d[1] - d[2] + d[3]);
        const float h[4] = { h0, h1, h2, h3 };
        static const float sgn[4] = { 1, -1, 1, -1 };
        for (int i = 0; i < 4; ++i)
        {
            buf[i][(size_t) pos[i]] = in * sgn[i] * 0.5f + h[i] * g[i];
            if (++pos[i] >= (int) buf[i].size()) pos[i] = 0;
        }
        outL = 0.7f * (d[0] + d[2]); outR = 0.7f * (d[1] + d[3]);
    }
};

// DelayLine: lyhyt viivelinja (kampa, Haas, viivekompensointi). allocate(n), push(x), read(viive).
struct DelayLine
{
    std::vector<float> b; int w = 0;
    void allocate (int n) { b.assign ((size_t) std::max (4, n), 0.0f); w = 0; }
    void clear() { std::fill (b.begin(), b.end(), 0.0f); w = 0; }
    float read (int d) const { int r = w - d; while (r < 0) r += (int) b.size(); return b[(size_t) r]; }
    void push (float x) { b[(size_t) w] = x; if (++w >= (int) b.size()) w = 0; }
};

} // namespace kdrum
