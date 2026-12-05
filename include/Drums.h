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
//   RomCymbal  — 909-tyyppinen symbaali/hi-hat ilman näytteitä: tiheä ydin -> 6-bittinen ROM -> pito -> VCA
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
    // 909-metalli (tyyppi 8): symbaali-ROMin tasainen ydin silmukkana. Taulukko rakennetaan kerran muualla kuin
    // äänisäikeessä (ensureMetalNoise()); ilman sitä tyyppi 8 on valkoista kohinaa.
    inline static const float* romTab = nullptr; inline static int romLen = 0; inline static double romRate = 31570.0;
    double romPos = 0, romInc = 1;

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
        romPos = romLen > 2 ? (double) ((seed * 2654435761u) >> 8) / 16777216.0 * (romLen - 2) : 0.0;   // ei kuluta r:ää: muut kohinat pysyvät ennallaan romInc = std::clamp (romRate * (metalHz / 205.0) / fs, 0.05, 8.0);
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
            case 8: // 909-metalli: symbaalin ydin (METAL TUNE 205 Hz = alkuperäinen vire)
            {
                if (romTab == nullptr || romLen < 4) return r.bi() * 0.52f;
                const int i = (int) romPos; const float f = (float) (romPos - i);
                const float y = romTab[i] + f * (romTab[i + 1 < romLen ? i + 1 : 0] - romTab[i]);
                romPos += romInc; if (romPos >= romLen) romPos -= romLen;
                return y * 1.6f;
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

// ===========================================================================
// RomCymbal: 909-tyyppinen symbaali / hi-hat ilman näytteitä.
// TR-909:n hatit, crash ja ride ovat 6-bittisiä näytteitä oikeista symbaaleista. Tämä tekee saman ketjun
// synteettisesti (mitattu oikeista 909-näytteistä):
//   1. tiheä symbaaliydin renderöidään kerran "ROMiksi" ROM-näytetaajuudella: satoja vaimenevia moodeja
//      (taajuusjitter elävöittää) + kolmasosaoktaaveittain muotoiltu kohina, spektriprofiili tyypin mukaan
//   2. ROM normitetaan täyteen skaalaan ja kvantisoidaan (909: 6 bittiä) -> kohina hiljenee äänen mukana
//   3. toisto nollannen kertaluvun pidolla ilman rekonstruktiosuodinta (mitattu: hattien peilikuvat
//      peilautuvat 15,15 kHz:n ympäri eli ROM-taajuus ~30,3 kHz; crash ~35,4 kHz, ride ~37,4 kHz)
//   4. ROM loppuu kesken (avoin hatti ~245 ms, crash ~1 s) -> äkillinen loppu kuten esikuvassa
//   5. vasta sitten analoginen VCA-verho (Decay) ja ylipäästö
// Avoin hatti on kalibroitu kahta oikeaa 909:ää vasten (2.12.2026). Toinen sarja paljasti, mikä pohjakohinassa
// oli pielessä: oikea ydin on tiheämpi ja elävämpi kuin 250 vakaata moodia (hienospektrin tasaisuus -5 dB eikä
// -12 dB, osasävelten pysyvyys 0,4 eikä 0,7), mutta sen päällä on kymmeniä kapeita, voimakkaita osasäveliä
// (20–27 dB taustan yläpuolella, ryppäinä 3,8–7,5 kHz). Siksi avoimessa hatissa on nyt 1000 huojuvaa moodia
// tasaisesti hertseittäin (density 0), mitatut kiinteät osasävelet (partials) ja lievä alun roiske (splash).
// Hattien ROM on 16384 näytettä; kellotaajuus vaihtelee koneittain (mitattu 30,55 ja 31,57 kHz).
// Toisto 8× ylinäytteistettynä ja 192-tappisella FIR:llä desimoituna, joten peilikuvat pysyvät oikeassa
// paikassa eivätkä laskostu. ROMin rakentaminen vie ~10–40 ms: kutsu build() säätimiä muutettaessa
// (ei joka näytteellä), mieluiten taustasäikeessä. Soitto on kevyttä.
// ===========================================================================
class RomCymbal
{
public:
    enum Type { tClosed = 0, tOpen, tCrash, tRide, tTypeCount };
    static const char* typeName (int t)
    {
        static const char* n[] = { "Closed hat", "Open hat", "Crash", "Ride" };
        return (t >= 0 && t < tTypeCount) ? n[t] : "?";
    }
    struct Shape
    {
        int type = tClosed;
        double tone = 0.0;        // profiilin siirto oktaaveina (-1..1)
        double tilt = 0.0;        // lisäkallistus dB/oktaavi (-6..6), 5 kHz:n ympäri
        double metal = -1.0;      // 0 = pelkkä kohina, 1 = pelkät moodit (-1 = tyypin oletus)
        double coreDecay = -1.0;  // ytimen oma decay -60 dB:iin (s) (-1 = oletus)
        double romLen = -1.0;     // ROMin pituus (s) (-1 = oletus)
        double romRate = -1.0;    // ROM-näytetaajuus Hz (-1 = oletus)
        double bits = 6.0;        // kvantisointi (4..16)
        double darken = 0.0;      // korkeat moodit vaimenevat nopeammin (0..1)
        double hit = -1.0;        // isku: matala-keskialueen jysähdys iskun hetkellä (-1 = oletus)
        double bloom = -1.0;      // diskantit nousevat iskun jälkeen (energia siirtyy ylös) (-1 = oletus)
        double swing = -1.0;      // heilahdus: hidas aaltoilu kaistoittain (-1 = oletus)
        double fmShare = -1.0;    // huojunnasta taajuusvaellusta (1) vai pelkkää tason aaltoilua (0) (-1 = oletus)
        double attack = -1.0;     // nousuaika ms: pehmentää iskun alun (-1 = oletus)
        double click = -1.0;      // kapulan napsahdus 0..1 (-1 = oletus)
        int modes = -1;           // moodien määrä (-1 = tyypin oletus): vähemmän = helisevämpi, enemmän = sihisevämpi
        double shimmer = -1.0;    // moodien nopea huojunta (taajuus ja taso): elävä, sihisevä pinta (-1 = oletus)
        double bell = -1.0;       // kellon iskuosat (ride) 0..1 (-1 = oletus)
        double splash = -1.0;     // alun roiske: diskantti on iskun jälkeen hetken (splashTime) rungon käyrän yläpuolella
                                  // (kerroin 0..2; -1 = tyypin oletus)
        double partials = -1.0;   // avoimen hatin mitatut kiinteät osasävelet 0..2 (1 = mitattu taso, 0 = pois; -1 = oletus)
        double density = -9.0;
        int wave = 0;             // moodien aaltomuoto: 0 sini, 1 kolmio, 2 kantti, 3 saha (yläsävelet ROMin Nyquistiin asti)
        double romFlat = -1.0;    // dB/s: ROMiin tallennetaan näin paljon hitaammin vaimeneva ääni, ja soitto palauttaa
                                  // vaimenemisen (909: verho tehdään DA-muuntimen jälkeen, joten häntä ei rakeistu) (-1 = oletus)    // moodien tiheyden eksponentti (tiheys ~ f^density): -1 = log-tasainen, 0 = tasan
                                  // hertseittäin, yli 0 = yläpää tiheämpi ja alapää harvempi (-9 = tyypin oletus)
        uint32_t seed = 909;
        double eq[18] {};         // lisäys profiiliin (dB) kolmasosaoktaaveittain 400 Hz … 15 kHz
    };
    static Shape defaults (int type)
    {
        Shape s; s.type = type;
        return s;
    }
    // 909:ää vastaava VCA (mitattu Rob Royn 909-sarjasta, decay-nuppi 5): suljettu 0,3 s eksp. (nuppi 0..10:
    // 0,08 / 0,16 / 0,25 / 0,35 / 0,4 / 0,4 s nupeissa 0, 2, 4, 6, 8, 10), avoin 2,25 s eksp. (0,8 / 1,3 / 2 / 2,5 / 6 / 10 s;
    // ROM loppuu 519 ms:ssa), crash ja ride lineaarisesti nollaan (verho kulkee ROMin tahdissa: TUNE skaalaa myös sitä)
    static double defaultDecay (int type, bool& linear)
    {
        static const double d[tTypeCount] = { 0.3, 2.25, 0.95, 2.0 };
        linear = type >= tCrash;
        return d[std::clamp (type, 0, tTypeCount - 1)];
    }
    // 909:n TUNE-nuppi (crash, ride) puolisävelinä kalibroidusta ROM-taajuudesta: nuppi 0..10.
    // Mitattu peilitaajuudesta ja pituudesta (crash kalibroitu nupissa 4, ride nupissa 6).
    static double tuneKnobSemis (int type, double knob)
    {
        static const double cr[6] = { -3.42, -2.26, 0.0, 3.54, 6.36, 8.84 };
        static const double rd[6] = { -6.36, -5.21, -2.6, 0.0, 3.39, 6.73 };
        if (type < tCrash) return 0.0;
        const double* t = type == tCrash ? cr : rd;
        const double k = std::clamp (knob, 0.0, 10.0) / 2.0;
        const int i = std::min (4, (int) k);
        return t[i] + (k - i) * (t[i + 1] - t[i]);
    }
    void prepare (double sampleRate)
    {
        fs = sampleRate;
        // 8× ylinäytteistys, Kaiser-ikkunoitu sinc rajalla 0,45·fs (desimoitu taajuus)
        const int L = kTaps;
        const double fc = std::min (0.45 * fs, 21000.0) / (8.0 * fs);
        double sum = 0;
        for (int n = 0; n < L; ++n)
        {
            const double m = n - (L - 1) * 0.5;
            const double s = m == 0 ? 2.0 * fc : std::sin (2.0 * kPi * fc * m) / (kPi * m);
            const double r = 2.0 * n / (L - 1) - 1.0;
            const double w = bessel0 (8.0 * std::sqrt (std::max (0.0, 1.0 - r * r))) / bessel0 (8.0);
            fir[n] = s * w; sum += fir[n];
        }
        for (auto& c : fir) c /= sum;
        hp.a = 1.0 - std::exp (-2.0 * kPi * hpHz / fs);
        setDecay (vcaSec);
        reset();
    }
    void reset() { std::fill (std::begin (hist), std::end (hist), 0.0); hpos = 0; playing = false; pos = 0; vca = 0; hp.z = 0; }

    // Rakentaa ROMin (raskas). Kutsu, kun muoto muuttuu.
    void build (const Shape& sh)
    {
        shape = sh;
        const Prof& P = prof (sh.type);
        rate = sh.romRate > 0 ? sh.romRate : P.rate;
        const double len = sh.romLen > 0 ? sh.romLen : P.len;
        const double dec = sh.coreDecay > 0 ? sh.coreDecay : P.decay;
        const double metal = sh.metal >= 0 ? std::clamp (sh.metal, 0.0, 1.0) : P.metal;
        const double bell = sh.bell >= 0 ? std::clamp (sh.bell, 0.0, 1.0) : P.bell;
        const double shim = sh.shimmer >= 0 ? std::clamp (sh.shimmer, 0.0, 1.0) : P.shimmer;
        const double hit = sh.hit >= 0 ? std::clamp (sh.hit, 0.0, 1.0) : P.hit;
        const double bloom = sh.bloom >= 0 ? std::clamp (sh.bloom, 0.0, 1.0) : P.bloom;
        const double swing = sh.swing >= 0 ? std::clamp (sh.swing, 0.0, 1.0) : P.swing;
        const double fmS = sh.fmShare >= 0 ? std::clamp (sh.fmShare, 0.0, 1.0) : P.fm;
        const double atkMs = sh.attack >= 0 ? std::clamp (sh.attack, 0.0, 50.0) : P.attack;
        const double clickL = sh.click >= 0 ? std::clamp (sh.click, 0.0, 1.0) : P.click;
        const double beta = sh.density > -5.0 ? std::clamp (sh.density, -1.5, 2.0) : P.beta;
        const double tiltAll = sh.tilt + P.tilt;
        const double swDecay = std::exp (-1.0 / (0.45 * rate));
        const double bloomT = P.bloomTime;
        const int n = std::max (16, (int) (len * rate));
        std::vector<double> x ((size_t) n, 0.0);
        Rng rng (sh.seed);
        // heilahdus: puolen oktaavin ryhmät aaltoilevat yhdessä 3–8 Hz:n tahdissa, syvyys hiipuu ~0,4 s:ssa
        double swF[16], swP[16];
        for (int g = 0; g < 16; ++g) { swF[g] = 3.0 + 5.0 * rng.uni(); swP[g] = 2.0 * kPi * rng.uni(); }
        const double nyq = 0.497 * rate;
        // kaistoittain mitattu häntä (avoin hatti, Prof::meas): oikeasta 909:stä sovitettu kolmasosaoktaaveittain
        // vaimenemisnopeuden poikkeama (dr, dB/s; + = nopeammin) ja moodien tason korjaus (lv, dB). Taso koskee vain
        // satunnaisia moodeja (kiinteillä osasävelillä on omat mitatut tasonsa), vaimeneminen molempia.
        auto lowExtra = [&] (double f, double& gain) {
            gain = 1.0;
            if (! P.meas) return 0.0;
            const double ff = f / std::pow (2.0, sh.tone), fc = std::clamp (ff, kFc[0], kFc[17]);
            gain = std::pow (10.0, (interp (P.lv, fc) - (ff < 400.0 ? 18.0 * std::log2 (400.0 / ff) : 0.0)) / 20.0);
            return interp (P.dr, fc) * P.decay / dec;   // suhteessa ytimen vaimenemiseen: pidempi CORE DECAY venyttää kaikkia kaistoja
        };
        auto gainAt = [&] (double f) {   // profiili (dB) -> lineaarinen
            const double ff = f / std::pow (2.0, sh.tone);
            double raw[18], prof[18]; for (int i = 0; i < 18; ++i) raw[i] = P.db[i] + sh.eq[i];
            // alle 5 kHz:n kolmasosaoktaavien aaltoilu tasoitetaan: kiinteät kuopat ja kyttyrät kuulostavat
            // vokaaliformanteilta ("tukkoinen nenä"), vaikka oikeassa ne johtuvat satunnaisista osasävelistä
            for (int i = 0; i < 18; ++i)
                prof[i] = (kFc[i] < 5000 && i > 0 && i < 17) ? 0.25 * raw[i - 1] + 0.5 * raw[i] + 0.25 * raw[i + 1] : raw[i];
            double db = interp (prof, ff) + tiltAll * std::log2 (f / 5000.0);
            return std::pow (10.0, db / 20.0);
        };
        // --- 1a. moodit: log-tasainen jakauma 250 Hz .. ROM-taajuuden puolikas. Kompleksinen kierto näytteittäin,
        //     hidas taajuusjitter päivitetään 64 näytteen välein (symbaalin "kiehunta")
        const bool is808 = sh.wave == 4 || sh.wave == 5;   // 5 = DR-110-viritys (sama rakenne, eri oskillaattorit)   // TR-808: kuusi kanttiaaltoa ja kaistanpäästöt (ei moodeja, kohinaa eikä osasäveliä)
        const int M = is808 ? 0 : sh.modes > 0 ? std::clamp (sh.modes, 8, 4000) : P.modes;
        const double mNorm = std::sqrt (320.0 / std::max (1, M)) * 0.25;
        for (int k = 0; k < M; ++k)
        {
            // moodien tiheys ~ f^beta (levyssä moodeja on lähes tasaisesti hertseittäin, joten yläpäässä on
            // tiheämpää kuin log-jakaumassa: ilmava sihinä eikä harvoja viivoja). Amplitudi kompensoi tiheyden.
            const double u = (k + rng.uni()) / M, b1 = std::abs (beta + 1.0) < 1e-3 ? 1e-3 : beta + 1.0;
            const double f0 = std::pow (std::pow (250.0, b1) + u * (std::pow (nyq, b1) - std::pow (250.0, b1)), 1.0 / b1);
            double lowG = 1.0; const double lowE = lowExtra (f0, lowG);
            const double amp = lowG * mNorm * gainAt (f0) * std::pow (f0 / 5000.0, -0.5 * beta) * (0.35 + 1.3 * rng.uni());
            const double dk = sh.darken + P.darken;
            const double t60 = 60.0 / (60.0 / (dec * (0.7 + 0.6 * rng.uni()) * std::pow (std::max (0.2, f0 / 3000.0), -dk)) + lowE);
            const double r = std::exp (-6.9078 / (t60 * rate));
            const double ph0 = 2.0 * kPi * rng.uni();
            double re = std::cos (ph0) * amp * metal, im = std::sin (ph0) * amp * metal;
            // huojunta: taajuus vaeltaa ja taso aaltoilee satunnaisesti ~20–60 Hz:n tahtiin (kuten epälineaarisesti
            // kytkeytyneet symbaalin moodit). Mitattu: oikeiden 909-symbaalien hieno spektri vaihtuu nopeasti.
            // mitatussa mallissa vaellus on hertseinä sama kaikilla taajuuksilla (osasävelten pysyvyys ajassa täsmää
            // oikeaan joka kaistalla); muuten suhteessa taajuuteen
            const double jit = (P.meas ? 4000.0 : f0) * (0.0015 + 0.012 * shim) * fmS * (0.5 + rng.uni());
            const double amDepth = 0.85 * shim;
            double drift = 0, driftT = 0, am = 1, amT = 1, cr = 1, ci = 0;
            const double floorA = 1e-7 * amp * metal;
            const int upd = 32;
            // kukoistus: korkeat moodit alkavat hiljempaa ja nousevat (energia siirtyy iskusta ylöspäin)
            // mitattu (crash): 6–10 kHz nousee ~10 dB, ylin oktaavi vain ~4 dB -> kumpu, huippu ~7,5 kHz
            const double oc = std::log2 (f0 / 7500.0);
            const double b0 = 1.0 - bloom * std::exp (-oc * oc / (2.0 * 0.55 * 0.55));
            const double bR = std::exp (-1.0 / (std::max (0.001, bloomT) * rate));
            double bE = 1.0 - b0;
            const int grp = std::clamp ((int) (2.0 * std::log2 (f0 / 250.0)), 0, 15);
            const double swW = 2.0 * kPi * swF[grp] / rate;
            double swD = swing * 0.6, sw = 1.0;
            // aaltomuoto: yläsävelet lasketaan perusvärähtelijän vaiheesta (pysyvät harmonisina huojunnassakin) ja
            // vain ROMin Nyquist-taajuuden alapuolelle. Kantti ja kolmio: parittomat, saha: kaikki.
            int hN = 0, hStep = 2; double hW[5] = {};
            if (sh.wave > 0)
            {
                hStep = sh.wave == 3 ? 1 : 2;
                for (int h = 1 + hStep; hN < 5 && h * f0 < nyq; h += hStep)
                    hW[hN++] = sh.wave == 1 ? ((((h - 1) / 2) & 1) ? -1.0 : 1.0) / (h * h) : 1.0 / h;
            }
            for (int i = 0; i < n; ++i)
            {
                if ((i % upd) == 0)
                {
                    if (rng.uni() < 0.35) { driftT = rng.bi() * jit; amT = 1.0 - amDepth * rng.uni(); }
                    drift += 0.5 * (driftT - drift); am += 0.5 * (amT - am);
                    const double w = 2.0 * kPi * (f0 + drift) / rate;
                    cr = r * std::cos (w); ci = r * std::sin (w);
                    sw = 1.0 + swD * std::sin (swW * i + swP[grp]);
                }
                swD *= swDecay;
                bE *= bR;
                const double nr = re * cr - im * ci; im = re * ci + im * cr; re = nr;
                double y = im;
                if (hN > 0)
                {
                    const double mg = std::sqrt (re * re + im * im) + 1e-30, ur = re / mg, ui = im / mg;
                    // u^2 (saha) tai u^3 (parittomat) ja siitä eteenpäin kertomalla u^hStep:llä
                    const double sr = hStep == 1 ? ur : ur * ur - ui * ui, si = hStep == 1 ? ui : 2.0 * ur * ui;
                    double hr = ur * sr - ui * si, hi = ur * si + ui * sr;
                    for (int h = 0; h < hN; ++h)
                    {
                        y += hW[h] * mg * hi;
                        const double t = hr * sr - hi * si; hi = hr * si + hi * sr; hr = t;
                    }
                }
                x[(size_t) i] += y * am * (1.0 - bE) * sw;
                if ((i & 255) == 0 && std::abs (re) + std::abs (im) < floorA) break;
            }
        }
        // --- 1a2. kiinteät osasävelet: 909:n avoimen hatin ROMissa on kymmeniä kapeita, voimakkaita osasäveliä
        //     (3,8–7,5 kHz:n ryppäät), jotka antavat sille tunnistettavan metallisen sävelen. Taajuudet, tasot ja
        //     vaimenemiserot on mitattu oikeasta 909:stä (ROM-taajuudella 31,57 kHz); satunnaismoodit täyttävät loput.
        {
            const double lvl = is808 ? 0.0 : sh.partials >= 0 ? std::clamp (sh.partials, 0.0, 2.0) : P.partials;
            int count = 0; const Partial* tab = fixedPartials (sh.type, count);
            const double baseRate = 60.0 / dec;          // ytimen vaimeneminen dB/s
            for (int k = 0; k < count && lvl > 0; ++k)
            {
                const double f0 = tab[k].hz * std::pow (2.0, sh.tone);
                if (f0 >= nyq) continue;
                double lowG = 1.0; const double lowE = lowExtra (f0, lowG);
                const double amp = kFixGain * lvl * std::pow (10.0, tab[k].db / 20.0);
                const double dbs = std::max (15.0, baseRate - 0.6 * std::clamp (tab[k].late, -25.0, 25.0) * std::min (1.0, P.decay / dec)) + lowE;   // oma vaimeneminen dB/s
                const double r = std::pow (10.0, -dbs / (20.0 * rate));
                const double ph0 = 2.0 * kPi * rng.uni();
                double re = std::cos (ph0) * amp, im = std::sin (ph0) * amp;
                const double jit = f0 * 0.0006 * (0.5 + rng.uni()), amDepth = 0.35 * shim;
                double drift = 0, driftT = 0, am = 1, amT = 1, cr = 1, ci = 0;
                for (int i = 0; i < n; ++i)
                {
                    if ((i % 32) == 0)
                    {
                        if (rng.uni() < 0.35) { driftT = rng.bi() * jit; amT = 1.0 - amDepth * rng.uni(); }
                        drift += 0.5 * (driftT - drift); am += 0.5 * (amT - am);
                        const double w = 2.0 * kPi * (f0 + drift) / rate;
                        cr = r * std::cos (w); ci = r * std::sin (w);
                    }
                    const double nr = re * cr - im * ci; im = re * ci + im * cr; re = nr;
                    x[(size_t) i] += im * am;
                }
            }
        }
        // --- 1b. kohina kolmasosaoktaaveittain profiilin mukaan (pesu, rakeisuus)
        if (metal < 1.0 && ! is808)
        {
            std::vector<double> w ((size_t) n);
            for (auto& v : w) v = rng.bi();
            std::vector<double> acc ((size_t) n, 0.0);
            std::vector<double> centers;
            for (double fc = 250.0; fc < nyq; fc *= std::pow (2.0, 1.0 / 3.0)) centers.push_back (fc);
            if (centers.back() < 0.45 * rate) centers.push_back (0.465 * rate);   // ylin kaista aivan pidon rajaan asti
            for (double fc : centers)
            {
                const double rb = std::exp (-6.9078 / (dec * 0.8 * std::pow (std::max (0.2, fc / 3000.0), -(sh.darken + P.darken)) * rate));
                double eb = 1.0;
                double s1 = 0, s2 = 0;
                const double g = std::tan (kPi * std::min (fc, 0.49 * rate) / rate), q = 4.3, k = 1.0 / q;
                const double a1 = 1.0 / (1.0 + g * (g + k)), a2 = g * a1, a3 = g * a2;
                const double gain = gainAt (fc) * std::sqrt (fc / 5000.0) * 2.2;
                for (int i = 0; i < n; ++i)
                {
                    const double v3 = w[(size_t) i] - s2, v1 = a1 * s1 + a2 * v3, v2 = s2 + a2 * s1 + a3 * v3;
                    s1 = 2 * v1 - s1; s2 = 2 * v2 - s2;
                    acc[(size_t) i] += gain * k * v1 * eb;
                    eb *= rb;
                }
            }
            for (int i = 0; i < n; ++i) x[(size_t) i] += (1.0 - metal) * acc[(size_t) i];
        }
        // --- 1c. kellon iskuosat (ride): muutama vahva epäharmoninen osasävel
        if (bell > 0)
        {
            static const double br[5] = { 1.0, 1.51, 2.32, 3.04, 4.27 };
            const double fb = 760.0 * std::pow (2.0, sh.tone);
            for (int j = 0; j < 5; ++j)
            {
                const double f = fb * br[j]; if (f >= nyq) break;
                const double r = std::exp (-6.9078 / (dec * 1.4 * rate));
                double a = bell * 0.12 / (1 + j), ph = rng.uni() * 2 * kPi;
                for (int i = 0; i < n; ++i) { x[(size_t) i] += a * std::sin (ph); ph += 2 * kPi * f / rate; a *= r; }
            }
        }
        // --- 1e. TR-808 (WAVE = 808): kuusi suorakaideoskillaattoria (nimelliset 205,3 / 304,4 / 369,6 / 522,7 / 540 / 800 Hz;
        //     Schmitt-liipaisimen pulssisuhde ei ole 50 %, joten mukana on myös parillisia yläsäveliä: mitattu oikeasta
        //     808:sta, esim. 8 × 824 Hz). Summa kulkee kaistanpäästöjen läpi: hatit ~7 kHz + jyrkkä ylipäästö, symbaali
        //     lisäksi ~3,4 kHz:n kaista, joka soi pitkään (mitattu: 2,5-6 kHz -20 dB:iin jopa 2 s, 6-10 kHz 0,2-0,6 s).
        //     TONE siirtää oskillaattoreita oktaaveina, TILT painottaa symbaalin kaistoja (+ = yläkaista), SHIMMER = huojunta.
        if (is808)
        {
            static const double f808[6] = { 205.3, 304.4, 369.6, 522.7, 540.0, 800.0 };
            // DR-110: mitatut viivat 5571 / 6686 / 7800 Hz (= 5, 6, 7 × 1114,3 Hz), 7101 ja 7183 Hz (= 6 × 1183,5 ja 6 × 1197,2 Hz)
            // sekä symbaalin 3343 Hz (= 3 × 1114,3). Likiarvo: neljä oskillaattoria, loput kaksi oktaavia alempana hiljaa.
            static const double f110[6] = { 1114.3, 1183.5, 1197.2, 557.15, 591.7, 598.6 };
            const double* f6 = sh.wave == 5 ? f110 : f808;
            std::vector<double> src ((size_t) n, 0.0);
            const double tune = std::pow (2.0, sh.tone);
            for (int o = 0; o < 6; ++o)
            {
                const double f0 = f6[o] * tune * (1.0 + 0.004 * rng.bi());
                const double duty = 0.36 + 0.1 * rng.uni(), ph0 = rng.uni();
                const double jit = f0 * 0.002 * shim;
                // yläsävelet kompleksisella kierrolla perusvärähtelijän vaiheesta (kaistarajoitettu ROMin Nyquistiin)
                double ph = ph0, drift = 0, driftT = 0;
                const int H = std::min (160, (int) (nyq / f0));
                std::vector<double> ha ((size_t) H + 1, 0.0);
                for (int h = 1; h <= H; ++h) ha[(size_t) h] = std::sin (kPi * h * duty) / h;
                for (int i = 0; i < n; ++i)
                {
                    if ((i & 63) == 0) { if (rng.uni() < 0.3) driftT = rng.bi() * jit; drift += 0.5 * (driftT - drift); }
                    ph += (f0 + drift) / rate; if (ph >= 1.0) ph -= 1.0;
                    const double cr = std::cos (2.0 * kPi * ph), ci = std::sin (2.0 * kPi * ph);
                    double hr = cr, hi = ci, y = 0;
                    for (int h = 1; h <= H; ++h)
                    {
                        y += ha[(size_t) h] * hr;
                        const double t2 = hr * cr - hi * ci; hi = hr * ci + hi * cr; hr = t2;
                    }
                    src[(size_t) i] += y;
                }
            }
            struct Bq { double b0, b1, b2, a1, a2, z1 = 0, z2 = 0;
                        double tick (double v) { const double y = b0 * v + z1; z1 = b1 * v - a1 * y + z2; z2 = b2 * v - a2 * y; return y; } };
            auto bp = [&] (double hz, double q) { const double w = 2.0 * kPi * std::min (hz, 0.45 * rate) / rate, al = std::sin (w) / (2.0 * q), a0 = 1.0 + al;
                                                  return Bq { al / a0, 0.0, -al / a0, -2.0 * std::cos (w) / a0, (1.0 - al) / a0 }; };
            auto hpf = [&] (double hz, double q) { const double w = 2.0 * kPi * std::min (hz, 0.45 * rate) / rate, al = std::sin (w) / (2.0 * q), a0 = 1.0 + al, c = std::cos (w);
                                                   return Bq { (1.0 + c) / (2.0 * a0), -(1.0 + c) / a0, (1.0 + c) / (2.0 * a0), -2.0 * c / a0, (1.0 - al) / a0 }; };
            const bool cym = sh.type >= tCrash;
            const double bal = std::clamp (sh.tilt / 6.0, -1.0, 1.0);          // symbaalin TONE: - = alakaista, + = yläkaista
            Bq hi1 = bp (10000.0 * tune, 0.5), hi2 = hpf (cym ? 5200.0 * tune : 6200.0 * tune, 2.2), hi3 = hpf (6000.0 * tune, 1.2);
            Bq lo1 = bp (3440.0 * tune, 1.6), lo2 = hpf (2000.0 * tune, 0.8);
            const double rLo = std::exp (-6.9078 / (dec * rate)), rHiF = std::exp (-6.9078 / (0.22 * dec * rate)), rHiS = std::exp (-6.9078 / (0.75 * dec * rate));
            const double rHat = std::exp (-6.9078 / (dec * rate));
            double eLo = 1, eF = 1, eS = 1, eH = 1;
            const double gLo = cym ? 0.9 * (1.0 - 0.6 * bal) : 0.0, gHi = cym ? 1.7 * (1.0 + 0.8 * bal) : 1.0;
            for (int i = 0; i < n; ++i)
            {
                const double v = src[(size_t) i];
                const double h = hi3.tick (hi2.tick (hi1.tick (v)));
                double y;
                if (cym) { y = gHi * h * (0.65 * eF + 0.35 * eS) + gLo * lo2.tick (lo1.tick (v)) * eLo; eLo *= rLo; eF *= rHiF; eS *= rHiS; }
                else { y = h * eH; eH *= rHat; }
                x[(size_t) i] += 0.25 * y;
            }
        }
        // --- isku: kapulan napsahdus (1,5 ms kohinaa) ja matala-keskialueen jysähdys (kaista ~300 Hz – 2 kHz,
        //     hiipuu hitTime-ajassa). Oikeissa näytteissä 300–1600 Hz on iskun hetkellä lähes yhtä voimakas kuin
        //     diskantti ja painuu sitten nopeasti.
        {
            const int m = std::min (n, (int) (0.0015 * rate));
            for (int i = 0; i < m; ++i) x[(size_t) i] += clickL * rng.bi() * (1.0 - (double) i / m);
            if (hit > 0)
            {
                double s1 = 0, s2 = 0, e = 1.0;
                const double g = std::tan (kPi * 600.0 / rate), k = 1.0 / 0.6;
                const double a1 = 1.0 / (1.0 + g * (g + k)), a2 = g * a1, a3 = g * a2;
                const double rr = std::exp (-1.0 / (std::max (0.002, P.hitTime) * rate));
                for (int i = 0; i < n && e > 1e-5; ++i)
                {
                    const double v3 = rng.bi() - s2, v1 = a1 * s1 + a2 * v3, v2 = s2 + a2 * s1 + a3 * v3;
                    s1 = 2 * v1 - s1; s2 = 2 * v2 - s2;
                    x[(size_t) i] += hit * 18.0 * k * v1 * e;
                    e *= rr;
                }
            }
        }
        // --- roiske: mitattu avoimesta hatista: diskantti (yli ~8 kHz) on ensimmäiset ~40 ms noin 4 dB rungon
        //     vaimenemiskäyrän yläpuolella ja putoaa sitten nopeasti sille. Koko kaista on samalla jaksolla ~2 dB
        //     koholla, mutta vasta ~10 ms:n jälkeen (iskun jälkeen taso ei laske heti vaan pysyy hetken tasaisena).
        //     Tasanne eikä eksponentti: g(t) = 1 / (1 + (t/T)^6); diskantti 2-napaisella ylipäästöllä (8 kHz).
        {
            const double sp = sh.splash >= 0 ? std::clamp (sh.splash, 0.0, 2.0) : P.splash;
            if (sp > 0)
            {
                const double T = std::max (0.005, P.splashTime) * rate, R = 0.016 * rate;
                const double g = std::tan (kPi * std::min (8000.0, 0.45 * rate) / rate), k = 1.0 / 0.7;
                const double a1 = 1.0 / (1.0 + g * (g + k)), a2 = g * a1, a3 = g * a2;
                double s1 = 0, s2 = 0;
                const int m = std::min (n, (int) (3.0 * T));
                for (int i = 0; i < m; ++i)
                {
                    const double u = i / T, u2 = u * u, pl = 1.0 / (1.0 + u2 * u2 * u2), ur = i / R;
                    const double v0 = x[(size_t) i], v3 = v0 - s2, v1 = a1 * s1 + a2 * v3, v2 = s2 + a2 * s1 + a3 * v3;
                    s1 = 2 * v1 - s1; s2 = 2 * v2 - s2;
                    x[(size_t) i] = v0 * (1.0 + 0.5 * sp * pl * (1.0 - std::exp (-ur * ur))) + sp * pl * (v0 - k * v1 - v2);
                }
            }
        }
        // --- nousu: pehmeä alku (mitattu: oikean avoimen hatin ensimmäiset ~2,5 ms ovat runkoa hiljaisempia;
        //     liian jyrkkä alku kuulostaa säröltä ja syö 6-bittisen ROMin tarkkuuden rungolta)
        if (atkMs > 0)
        {
            const int m = std::min (n, (int) (atkMs * 0.001 * rate));
            if (P.onset)
            {
                // avoin hatti (mitattu): ääni ei ala nollasta. Ensin heikko kosketus, ~0,75 ms:n kohdalla napsahdus,
                // sitten ~5 dB vaimeampi jakso, ja runko hyppää täyteen vasta nousuajan lopussa (909:ssä ~3 ms).
                static const double tu[6] = { 0.0, 0.16, 0.24, 0.35, 0.82, 1.0 }, tg[6] = { 0.2, 0.48, 0.76, 0.45, 0.45, 1.0 };
                for (int i = 0; i < m; ++i)
                {
                    const double u = (double) i / m; int k = 0; while (k < 4 && u > tu[k + 1]) ++k;
                    x[(size_t) i] *= tg[k] + (tg[k + 1] - tg[k]) * (u - tu[k]) / (tu[k + 1] - tu[k]);
                }
            }
            else
                for (int i = 0; i < m; ++i) { const double u = (double) i / m; x[(size_t) i] *= 0.5 - 0.5 * std::cos (kPi * u); }
        }
        // --- 1c2. äänitteen oma loppuhäivytys (suljettu hatti): oikeassa ROMissa ääni vaimenee ensin tasaisesti ja
        //     painuu sitten kiihtyen nollaan ennen ROMin loppua (mitattu: suora ~85 ms asti, nolla ~175 ms:n kohdalla)
        if (P.fadeTo > P.fadeFrom)
        {
            const double k = dec / P.decay;   // CORE DECAY venyttää myös häivytystä
            const int a = (int) (P.fadeFrom * k * rate), b = (int) (P.fadeTo * k * rate);
            for (int i = a; i < n; ++i) x[(size_t) i] *= i >= b ? 0.0 : 1.0 - std::pow ((double) (i - a) / (b - a), 1.3);
        }
        // --- 1d. ROMin loivennus: 909:ssä näyte on tallennettu loivemmin vaimenevana ja verho palautetaan vasta
        //     6-bittisen muunnoksen jälkeen. Mitattu avoimesta hatista: osasävelten ja pohjakohinan suhde pysyy
        //     samana alusta loppuun, eli häntä ei muutu kvantisointikohinaksi. Soitto (tick) kertoo vastaavalla verholla.
        // enintään 82 % ytimen omasta vaimenemisesta: muuten pitkän CORE DECAYn ROM kasvaisi loppua kohti ja alku
        // jäisi kvantisoinnissa muutaman tason varaan
        flatK = std::min (sh.romFlat >= 0 ? std::clamp (sh.romFlat, 0.0, 200.0) : P.flat, 0.82 * 60.0 / dec) * 0.11512925464970229 / rate;
        if (flatK > 0)
            for (int i = 0; i < n; ++i) x[(size_t) i] *= std::exp (flatK * i);
        // --- 2. normitus täyteen skaalaan ja kvantisointi
        double pk = 1e-12;
        for (double v : x) pk = std::max (pk, std::abs (v));
        const double q = std::pow (2.0, std::clamp (sh.bits, 2.0, 16.0) - 1.0) - 0.5;
        rom.assign ((size_t) n, 0.0f);
        for (int i = 0; i < n; ++i)
        {
            const double v = x[(size_t) i] / pk;
            rom[(size_t) i] = (float) (std::clamp (std::floor (v * q + 0.5), -q - 0.5, q - 0.5) / q);
        }
        setStep();
    }
    // VCA:n decay ja ylipäästö (Hz). Eksponentiaalinen: aika -60 dB:iin. Lineaarinen: taso laskee suoraan nollaan
    // annetussa ajassa (909:n crash: hidas alku ja kiihtyvä loppu desibeleinä).
    void setDecay (double seconds, bool linear = false)
    {
        vcaSec = std::max (0.005, seconds); lin = linear;
        vr = linear ? 1.0 : std::exp (-6.9078 / (vcaSec * fs));
        linStep = 1.0 / (vcaSec * fs);
    }
    void setHighpass (double hz) { hpHz = hz; hp.a = 1.0 - std::exp (-2.0 * kPi * std::clamp (hz, 10.0, 8000.0) / fs); }
    // soittonopeus (1 = ROM-taajuus): 909:n TUNE. Ei rakenna ROMia uudelleen.
    void setSpeed (double ratio) { speed = std::clamp (ratio, 0.25, 4.0); setStep(); }
    void trigger (float velocity = 1.0f) { playing = ! rom.empty(); pos = 0; romGain = 1.0; vca = velocity; vel = velocity; setDecay (vcaSec, lin); }
    // katkaisu: taso -60 dB:iin sec sekunnissa (oletus 10 ms). Ei hidasta jo nopeampaa vaimenemista.
    void choke (double sec = 0.01) { lin = false; vr = std::min (vr, std::exp (-6.9078 / (std::max (0.001, sec) * fs))); }
    bool active() const { return playing || std::abs (last) > 1e-6; }
    double romSeconds() const { return rate > 0 ? (double) rom.size() / rate : 0.0; }
    const std::vector<float>& romData() const { return rom; }
    double romRate() const { return rate; }

    // Muoto, jossa tyypin oletukset (-1) on täytetty näkyviin arvoihin (syntetisaattorin säätimille).
    // tone, tilt ja darken ovat lisäyksiä tyypin omaan arvoon, joten ne jäävät nollaan.
    // tyypin oletukset niille säätimille, jotka Shape antaa -1:nä (isäntä voi tehdä niistä suhteelliset säätimet)
    static double typePartials (int type) { return prof (type).partials; }
    static double typeSplash (int type) { return prof (type).splash; }
    static Shape resolved (int type)
    {
        const Prof& P = prof (type);
        Shape s; s.type = type;
        s.metal = P.metal; s.coreDecay = P.decay; s.romLen = P.len; s.romRate = P.rate;
        s.hit = P.hit; s.bloom = P.bloom; s.swing = P.swing; s.fmShare = P.fm; s.attack = P.attack;
        s.click = P.click; s.modes = P.modes; s.shimmer = P.shimmer; s.bell = P.bell;
        return s;
    }
    // Reaaliaikakäyttö: rakenna ROM muualla (toinen RomCymbal) ja kopioi soittimeen ilman varausta,
    // kun tila on varattu etukäteen (reserveRom). build() on liian raskas äänisäikeelle (4–30 ms).
    void reserveRom (size_t samples) { rom.reserve (samples); }
    void copyRomFrom (const RomCymbal& o)
    {
        playing = false;
        rom.assign (o.rom.begin(), o.rom.end());
        shape = o.shape; rate = o.rate; flatK = o.flatK;
        setStep();
    }

    float tick()
    {
        // 8 alinäytettä: ROM-indeksi pyöristetään alas (nollannen kertaluvun pito)
        for (int s = 0; s < 8; ++s)
        {
            double v = 0;
            if (playing)
            {
                const size_t i = (size_t) pos;
                if (i >= rom.size()) playing = false;
                else v = rom[i] * romGain;
                pos += step; romGain *= gainStep;
            }
            hist[hpos] = v; hist[hpos + kTaps] = v;
            hpos = (hpos + 1) % kTaps;
        }
        const double* h = hist + hpos;
        double acc = 0;
        for (int k = 0; k < kTaps; ++k) acc += fir[k] * h[k];
        double y = acc * vca;
        if (lin) vca = std::max (0.0, vca - linStep * vel); else vca *= vr;
        y -= hp.tick (y);
        last = (float) y;
        if (! playing && vca < 1e-5) vca = 0;
        return last;
    }

private:
    static constexpr int kTaps = 192;
    static constexpr double kBeta = -0.35;   // moodien tiheys ~ f^beta (log-jakauma olisi -1, tasainen 0)
    struct Prof { double db[18]; double rate, len, decay, metal, bell; int modes; double darken, shimmer, hit, hitTime, bloom, bloomTime, swing, fm, tilt, attack, click; double beta = kBeta; double partials = 0.0; double splash = 0.0, splashTime = 0.04; bool onset = false; double flat = 0.0;
                  bool meas = false; double dr[18] = {}, lv[18] = {}; double fadeFrom = 0.0, fadeTo = 0.0; };   // meas: kaistoittain mitattu vaimeneminen (dr, dB/s) ja moodien taso (lv, dB)
    struct Partial { double hz, db, late; };   // taajuus (Hz), taso (dB vahvimmasta), vaimenemisero (dB/s, + = soi pidempään)
    static constexpr double kFixGain = 0.27;
    static const Partial* fixedPartials (int type, int& count)
    {
        static const Partial open[] = { { 647, -15.0, -30 }, { 1017, -13.3, -15 }, { 1462, -11.1, 20 }, { 1481, -15.2, -30 }, { 1494, -14.2, 11 }, { 1554, -9.4, -13 }, { 1731, -8.9, 28 }, { 1752, -13.6, -26 }, { 1992, -14.4, 30 }, { 2228, -13.0, 7 }, { 2321, -11.9, -30 }, { 2365, -11.9, 30 }, { 2381, -11.7, 30 }, { 2690, -14.5, 20 }, { 3245, -11.7, 30 }, { 3280, -11.1, 26 }, { 3408, -13.1, -9 }, { 3563, -12.9, -14 }, { 3728, -13.7, -12 }, { 3750, -8.8, 30 }, { 3776, -9.9, 5 }, { 3796, -9.7, 19 }, { 3816, -5.2, -28 }, { 3940, -2.3, -19 }, { 3972, -14.3, -8 }, { 4003, -6.9, -30 }, { 4027, -7.7, 14 }, { 4118, -8.3, 2 }, { 4276, -11.2, 7 }, { 4382, -6.4, 29 }, { 4406, -11.9, 30 }, { 4967, -13.6, -30 }, { 4982, -2.7, -20 }, { 5008, -6.4, 14 }, { 5020, 0.0, -30 }, { 5217, -12.3, 3 }, { 5245, -9.2, 29 }, { 5379, -8.1, 30 }, { 5803, -5.9, 9 }, { 5864, -2.3, 20 }, { 5909, -8.4, -30 }, { 5942, -11.9, -8 }, { 6017, -8.1, -30 }, { 6211, -9.7, 18 }, { 6223, -6.9, 9 }, { 6238, -13.6, 6 }, { 6434, -8.5, 22 }, { 6793, -7.1, 13 }, { 6948, -4.0, 25 }, { 7052, -11.9, -25 }, { 7152, -6.0, 22 }, { 7483, -8.1, 23 }, { 7621, -12.4, 30 }, { 7679, -12.0, -7 }, { 8046, -8.8, 20 }, { 8111, -11.6, 22 }, { 9161, -10.8, 30 }, { 9216, -11.3, -7 }, { 9702, -12.8, -19 }, { 9728, -13.7, -30 }, { 9812, -14.2, 30 }, { 10190, -10.7, 29 }, { 10354, -12.1, 4 }, { 12009, -13.3, 20 } };
        // suljettu hatti (hh04, 8–200 ms): eri äänite kuin avoin, mutta samat ryppäät (3,7–4,0, 5,0, 5,7–5,9, 6,7–6,8 kHz)
        static const Partial closed[] = { { 510, -12.8, 53 }, { 832, -8.8, -69 }, { 870, -11.7, -77 }, { 1153, -13.8, 129 }, { 2101, -11.5, -19 }, { 3265, -10.5, -81 }, { 3679, -8.2, 31 }, { 3761, -5.7, -44 }, { 3914, -5.0, -52 }, { 4015, -5.8, -22 }, { 5003, -1.4, -81 }, { 5725, -3.1, -48 }, { 5843, 0.0, 39 }, { 5909, -5.2, 95 }, { 6744, -5.9, -36 }, { 6775, -4.0, -91 }, { 6811, -3.7, -115 }, { 7556, -6.4, -22 }, { 7939, -5.4, -238 }, { 8201, -4.0, -40 }, { 8518, -1.9, -98 }, { 8935, -7.6, -40 }, { 8982, -7.4, -87 }, { 9698, -9.5, -16 }, { 9806, -10.4, -146 }, { 11368, -12.9, 149 }, { 11710, -12.9, -83 }, { 11978, -14.1, -81 }, { 12105, -13.6, -138 }, { 12167, -11.8, -52 }, { 13196, -15.7, -89 }, { 15195, -20.9, -107 } };
        if (type == tOpen) { count = (int) (sizeof (open) / sizeof (open[0])); return open; }
        if (type == tClosed) { count = (int) (sizeof (closed) / sizeof (closed[0])); return closed; }
        count = 0; return nullptr;
    }
    struct Lp { double a = 0.1, z = 0; double tick (double x) { z += a * (x - z); return z; } };
    static constexpr double kFc[18] = { 400, 500, 630, 800, 1000, 1250, 1600, 2000, 2500, 3150, 4000, 5000, 6300, 8000, 10000, 12500, 14000, 15000 };
    // ytimen spektriprofiilit (dB kolmasosaoktaaveittain ennen pitoa), kalibroitu 909-näytteitä vasten (koko ketju)
    static const Prof& prof (int t)
    {
        static const Prof P[tTypeCount] = {
            { { -3, -15, 0, -24, -8, -18, -7, -21, -12, -12, -18, -10, -7, -10, -12, -15, -14, -18 }, 31570, 0.2595, 1, 1.0, 0, 1000, 0, 0.8, 0.15, 0.008, 0.2, 0.004, 0.0, 1.0, 1.5, 0.3, 0.08, kBeta, 0.6, 0.0, 0.04, false, 45.0, true,
              { 42, 40, 36, 32, 26, 14, 2, -4, -5, -2, 5, 12, 21, 22, 18, 18, 24, 30 },
              { -2.8, 0.1, 2.3, 2.5, 3.3, 2.6, 2.0, 1.3, 0.3, -0.1, 3.8, -0.9, 0.5, -0.2, -0.4, -5.3, -3.7, -5.4 }, 0.06, 0.169 },
            { { -10, -10.8, -7.1, -35.1, 0, -35.1, -1.7, -23.9, -11.9, -24.7, -4.1, -14.9, -11.8, -12.3, -14.1, -20.4, -25.4, -26.7 }, 31570, 0.519, 0.82, 1.0, 0, 1000, 0.0, 0.7, 0.03, 0.015, 0.3, 0.008, 0.15, 1.0, 2.5, 3.2, 0.05, 0.0, 1.0, 0.6, 0.045, true, 60.0, true,
              { 1.3, 13.0, 12.5, 13.0, -10.0, -18.6, 23.8, -1.3, 5.4, 1.8, 3.4, -6.2, 3.2, -1.8, -5.7, -4.0, 4.2, -2.6 },
              { 6.42, 5.09, 12.0, 6.01, 8.32, 1.89, 12.0, 5.1, 8.63, -1.34, 5.55, -2.94, 0.1, -0.6, -1.7, 0.8, 2.0, -1.5 } },
            { { -22, -3, -26, -18, -18, -22, -38, -12, -14, -25, 0, -9, -9, -13, -6, -19, -21, -27 }, 33660, 0.9735, 10, 1.0, 0, 150, 0.45, 0.5, 0.03, 0.04, 0.5, 0.015, 0.5, 1.0, 0.0, 2.0, 0.15 },
            { { -26, -18, -24, -28, -27, -31, -13, -35, -23, -32, 0, -18, -17, -10, -10, -15, -17, -19 }, 38640, 0.848, 1.5, 0.85, 0.35, 250, 0, 0.5, 0.03, 0.02, 0.3, 0.05, 0.25, 1.0, 0.0, 0.8, 0.2 } };
        return P[std::clamp (t, 0, tTypeCount - 1)];
    }
    static double interp (const double* db, double f)
    {
        if (f <= kFc[0]) return db[0] - 12.0 * std::log2 (kFc[0] / std::max (20.0, f));
        if (f >= kFc[17]) return db[17];   // yläpää tasainen: crashin ja riden kaista ulottuu 17–19 kHz:iin
        int i = 0; while (i < 16 && f > kFc[i + 1]) ++i;
        const double u = std::log2 (f / kFc[i]) / std::log2 (kFc[i + 1] / kFc[i]);
        return db[i] + u * (db[i + 1] - db[i]);
    }
    static double bessel0 (double x) { double s = 1, t = 1; for (int k = 1; k < 30; ++k) { t *= (x / (2 * k)) * (x / (2 * k)); s += t; } return s; }

    void setStep() { step = rate * speed / (8.0 * fs); gainStep = std::exp (-flatK * step); }
    Shape shape;
    double flatK = 0.0, romGain = 1.0, gainStep = 1.0;
    std::vector<float> rom;
    double fs = 48000, rate = 31570, speed = 1.0, step = 0.08, pos = 0, vca = 0, vr = 0.999, vcaSec = 0.12, hpHz = 300, linStep = 0, vel = 1;
    bool playing = false, lin = false;
    float last = 0;
    double fir[kTaps] {};
    double hist[2 * kTaps] {};
    int hpos = 0;
    Lp hp;
};

// 909-metallikohinan taulukko NoiseGenin tyypille 8: avoimen hatin ydin ilman iskua, verhoa ja kvantisointia.
// Kutsu kerran valmisteluvaiheessa (ei äänisäikeessä: rakennus vie ~60 ms). Toistuvat kutsut eivät tee mitään.
inline void ensureMetalNoise()
{
    static const std::vector<float> tab = []
    {
        RomCymbal c; c.prepare (48000.0);
        auto sh = RomCymbal::defaults (RomCymbal::tOpen);
        sh.coreDecay = 10.0; sh.romLen = 0.6; sh.bits = 16; sh.attack = 0; sh.hit = 0; sh.click = 0; sh.bloom = 0; sh.swing = 0; sh.splash = 0; sh.romFlat = 0;
        c.build (sh);
        std::vector<float> t = c.romData();
        // tasainen taso ja saumaton silmukka: loppu ristiinhäivytetään alkuun
        const size_t n = t.size(), x = std::min<size_t> (2048, n / 4);
        double e = 0; for (float v : t) e += (double) v * v;
        const float g = (float) (0.3 / std::sqrt (e / std::max<size_t> (1, n) + 1e-20));
        for (auto& v : t) v *= g;
        for (size_t i = 0; i < x; ++i) { const float w = (float) i / (float) x; t[i] = w * t[i] + (1.0f - w) * t[n - x + i]; }
        t.resize (n - x);
        return t;
    }();
    NoiseGen::romTab = tab.data(); NoiseGen::romLen = (int) tab.size(); NoiseGen::romRate = 31570.0;
}
} // namespace kdrum
