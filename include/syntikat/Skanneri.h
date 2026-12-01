#pragma once
// Skanneri: scanned synthesis (Verplank, Mathews, Shaw 2000) (ei JUCEa), nimiavaruus syn.
//
// Jousi-massa-ketju (64 massaa) heiluu hitaasti omaa tahtiaan (päivitys ohjausnopeudella, "haptinen" aikaskaala).
// Äänitaajuinen lukupää kiertää ketjua soitetun sävelen tahdissa ja lukee massojen paikat aaltomuodoksi.
// Nuotin alussa ketju tönäistään valitulla muodolla, ja sitä voi tönäistä kesken nuotin (Tönäisy, modulaatiopyörä).
// Sointi elää, kun ketju värähtelee, vaimenee ja palaa keskelle.
#include "Yhteiset.h"
#include "../Fx.h"

namespace syn
{
class Skanneri
{
public:
    static constexpr int N = 64;
    struct P
    {
        double stiff = 0.3, centre = 0.05, damp = 0.1, mass = 1.0, speed = 1.0;
        int shape = 0;            // 0 vasara, 1 sini, 2 kohina, 3 näppäys (kolmio), 4 kaksi vasaraa
        double hammerPos = 0.3, hammerWidth = 0.15;
        int path = 0;             // 0 suora (rengas), 1 edestakainen, 2 hyppivä (parilliset ensin), 3 satunnainen (kiinteä)
        bool loopString = true;   // ketju renkaana (muuten päät kiinni)
        double push = 0, pushRate = 4;   // jatkuva tönäisy (määrä, kertaa/s)
        double cutoff = 12000, reso = 0.1;
        double a = 0.005, d = 0.5, s = 0.8, r = 0.4;
        double volDb = -6, bendRange = 2, glide = 0, octave = 0;
        bool mono = false;
    };

    void prepare (double sampleRate)
    {
        fs = sampleRate;
        poly.prepare (fs);
        poly.forEach ([this] (Voice& v) { v.owner = this; });
        buildPaths();
        reset();
    }
    void reset() { poly.reset(); }
    void set (const P& np)
    {
        p = np;
        poly.setMono (p.mono);
        poly.forEach ([this] (Voice& v) { v.update(); });
        vol = std::pow (10.0, p.volDb / 20.0);
    }
    void noteOn (int n, float v) { poly.noteOn (n, v); }
    void noteOff (int n) { poly.noteOff (n); }
    void allOff() { poly.allOff(); }
    void pitchBend (double v) { bend = v * p.bendRange; }
    void modWheel (double v) { wheel = v; }
    void render (float* L, float* R, int n, double, double)
    {
        for (int i = 0; i < n; ++i)
        {
            float l = 0, r = 0;
            poly.render (l, r);
            L[i] = (float) (l * vol); R[i] = (float) (r * vol);
        }
    }
    // viimeksi soitetun äänen ketju (käyttöliittymälle)
    void shapeOf (std::vector<float>& out) const
    {
        out.assign (N, 0.0f);
        const Voice* best = nullptr;
        for (int i = 0; i < 8; ++i) { auto& v = const_cast<Poly<Voice, 8>&> (poly).voice (i); if (v.active() && (! best || v.stamp > best->stamp)) best = &v; }
        if (! best) return;
        for (int i = 0; i < N; ++i) out[(size_t) i] = (float) best->x[(size_t) i];
    }

private:
    void buildPaths()
    {
        for (int i = 0; i < N; ++i) paths[0][(size_t) i] = i;
        for (int i = 0; i < N; ++i) paths[1][(size_t) i] = i < N / 2 ? 2 * i : 2 * (N - 1 - i) + 1;
        for (int i = 0; i < N; ++i) paths[2][(size_t) i] = i < N / 2 ? 2 * i : 2 * (i - N / 2) + 1;
        Rng g (77);
        for (int i = 0; i < N; ++i) paths[3][(size_t) i] = i;
        for (int i = N - 1; i > 0; --i) std::swap (paths[3][(size_t) i], paths[3][(size_t) (g.next() % (uint32_t) (i + 1))]);
    }

    struct Voice
    {
        Skanneri* owner = nullptr;
        double fs = 48000, f0 = 220, fT = 220, vel = 1, ph = 0, pushT = 0, dc = 0, rms = 0;
        uint32_t stamp = 0;
        int cc = 0;
        std::array<double, N> x {}, v {}, x0 {};
        Adsr env;
        kfx::Svf flt;
        Rng rng { 3 };

        void prepare (double s) { fs = s; env.prepare (fs); static uint32_t seedCounter = 1; rng.seedWith (seedCounter++); }
        void reset() { x.fill (0); v.fill (0); env.kill(); flt.reset(); }
        bool active() const { return env.active(); }
        void update() { const auto& p = owner->p; env.set (p.a, p.d, p.s, p.r); flt.set (std::min (p.cutoff, 0.45 * fs), 0.6 + 8.0 * p.reso * p.reso, fs); }
        void hammer (double amount)
        {
            const auto& p = owner->p;
            for (int i = 0; i < N; ++i)
            {
                const double u = (double) i / N;
                double s;
                switch (p.shape)
                {
                    case 1: s = std::sin (2 * kPi * u); break;
                    case 2: s = rng.bi(); break;
                    case 3: { const double d = u < p.hammerPos ? u / std::max (0.01, p.hammerPos) : (1 - u) / std::max (0.01, 1 - p.hammerPos); s = 2 * d - 1; break; }
                    case 4:
                    {
                        auto bump = [&] (double c) { const double d = std::abs (std::remainder (u - c, 1.0)) / std::max (0.01, p.hammerWidth); return d < 1 ? 0.5 + 0.5 * std::cos (kPi * d) : 0.0; };
                        s = bump (p.hammerPos) - bump (p.hammerPos + 0.5); break;
                    }
                    default:
                    {
                        const double d = std::abs (std::remainder (u - p.hammerPos, 1.0)) / std::max (0.01, p.hammerWidth);
                        s = d < 1 ? 0.5 + 0.5 * std::cos (kPi * d) : 0.0; break;
                    }
                }
                x[(size_t) i] += amount * s;
            }
        }
        void start (int n, float vv, bool legato)
        {
            const auto& p = owner->p;
            vel = 0.3 + 0.7 * vv; fT = mtof (n + 12.0 * p.octave);
            if (! legato || p.glide <= 0.0005) f0 = fT;
            stamp = ++owner->stampC;
            if (! legato) { x.fill (0); v.fill (0); hammer (1.0); }
            else hammer (0.5);
            env.gate (true, ! legato);
        }
        void release() { env.gate (false); }

        void physics()
        {
            const auto& p = owner->p;
            // ohjausnopeus: kutsutaan joka 8. näyte; aika-askel skaalataan Nopeudella
            const double dt = 8.0 / fs * 60.0 * p.speed;   // ketjun omat värähtelyt muutamia Hz (haptinen aikaskaala)
            const double k = 0.05 + 3.0 * p.stiff * p.stiff, c = p.centre * 0.5, d = 0.4 * p.damp * p.damp, m = std::max (0.05, p.mass);
            const int sub = std::max (1, (int) std::ceil (dt * std::sqrt (k / m) * 2.5));
            const double h = dt / sub;
            for (int s = 0; s < sub; ++s)
            {
                for (int i = 0; i < N; ++i)
                {
                    const bool ring = p.loopString;
                    const double xl = (i > 0) ? x[(size_t) i - 1] : (ring ? x[N - 1] : 0.0);
                    const double xr = (i < N - 1) ? x[(size_t) i + 1] : (ring ? x[0] : 0.0);
                    const double f = k * (xl + xr - 2 * x[(size_t) i]) - c * x[(size_t) i] - d * v[(size_t) i];
                    v[(size_t) i] += h * f / m;
                }
                for (int i = 0; i < N; ++i) x[(size_t) i] += h * v[(size_t) i];
            }
            double e2 = 0;
            for (auto& q : x) { q = std::clamp (q, -3.0, 3.0); e2 += q * q; }
            rms = std::sqrt (e2 / N);
            // jatkuva tönäisy ja modulaatiopyörä
            const double pushAmt = p.push + owner->wheel;
            if (pushAmt > 0)
            {
                pushT -= 8.0 / fs * std::max (0.1, p.pushRate);
                if (pushT <= 0) { pushT += 1.0; hammer (0.4 * pushAmt * (0.5 + rng.uni())); }
            }
        }

        void render (float& l, float& r)
        {
            const auto& p = owner->p;
            const double e = env.tick();
            if (++cc >= 8) { cc = 0; physics(); }
            if (p.glide > 0.0005) f0 += (fT - f0) * (1.0 - std::exp (-1.0 / (p.glide * fs)));
            ph += f0 * std::pow (2.0, owner->bend / 12.0) / fs;
            ph -= std::floor (ph);
            // lukupää polkua pitkin (kuutiollinen interpolointi)
            const auto& path = owner->paths[(size_t) std::clamp (p.path, 0, 3)];
            const double u = ph * N;
            const int i1 = (int) u; const double t = u - i1;
            auto at = [&] (int k) { return x[(size_t) path[(size_t) ((k % N + N) % N)]]; };
            const double y0 = at (i1 - 1), y1 = at (i1), y2 = at (i1 + 1), y3 = at (i1 + 2);
            double y = y1 + 0.5 * t * (y2 - y0 + t * (2 * y0 - 5 * y1 + 4 * y2 - y3 + t * (3 * (y1 - y2) + y3 - y0)));
            dc += 0.003 * (y - dc);   // ~25 Hz ylipäästö: ketjun hidas liike ei tule lähtöön
            y -= dc;
            double bp, hp;
            y = flt.tick (y, bp, hp);
            y = softclip (y * vel / (0.12 + rms)) * e;   // osittainen tasonkorjaus: hiipuva ketju ei katoa kokonaan
            l += (float) y; r += (float) y;
        }
    };
    friend struct Voice;

    double fs = 48000, bend = 0, vol = 0.5, wheel = 0;
    uint32_t stampC = 0;
    P p;
    std::array<std::array<int, N>, 4> paths {};
    Poly<Voice, 8> poly;
};
} // namespace syn
