#pragma once
// Mannerlaatta: droonisyntikka geologisella aikaskaalalla (ei JUCEa), nimiavaruus syn.
//
// 40 osasäveltä per sävel. Niiden voimakkuudet ovat maisema, joka liikkuu hitaasti ajassa: vuoristot (yläsävelryhmät)
// nousevat ja vajoavat tasaisen arvokohinan mukaan (Aikakausi = maiseman muutosnopeus). Eroosio kuluttaa
// korkeita huippuja, Venytys tekee osasävelistä epäharmonisia, Maanjäristys siirtää maisemaa äkisti (ja jyrisee).
// Sävelen muutos liukuu minuutteja. Osasävelet panoroidaan omille paikoilleen, ja ne ajelehtivat hieman.
#include "Yhteiset.h"

namespace syn
{
class Mannerlaatta
{
public:
    static constexpr int K = 40, V = 4;
    struct P
    {
        double era = 30;           // maiseman muutoksen aikaskaala s
        double relief = 0.7;       // vuoristojen korkeus (0 = tasainen spektri, 1 = jyrkät huiput)
        double erosion = 0.5;      // korkeiden osasävelten vaimeneminen
        double stretch = 0;        // epäharmonisuus (+ venyttää, − kutistaa)
        double drift = 0.2;        // osasävelten vireen ajelehtiminen (senttiä × 10)
        double quake = 0;          // maanjäristysten todennäköisyys
        double width = 0.7;
        double glideSec = 60;      // sävelen muutoksen kesto
        double a = 8, r = 20;      // verho (s)
        double volDb = -10, octave = 0;
    };

    void prepare (double sampleRate)
    {
        fs = sampleRate;
        for (int v = 0; v < V; ++v) { voices[(size_t) v] = Voice(); voices[(size_t) v].seed = 1000u * (uint32_t) (v + 1); }
        t = 0; rumble = 0; rumbleEnv = 0; rng.seedWith (3);
    }
    void reset() { for (auto& v : voices) v.amp = v.target = 0; }
    void set (const P& np) { p = np; vol = std::pow (10.0, p.volDb / 20.0); }
    void noteOn (int n, float vel)
    {
        // sama sävel = vahvistetaan; muuten vapaa tai vanhin. Legato: lähin soiva liukuu uuteen säveleen
        Voice* pick = nullptr;
        for (auto& v : voices) if (v.note == n) pick = &v;
        if (! pick) for (auto& v : voices) if (v.target < 0.5 && v.amp < 1e-3) { pick = &v; break; }
        if (! pick) { pick = &voices[0]; for (auto& v : voices) if (v.stamp < pick->stamp) pick = &v; }
        const bool wasSilent = pick->amp < 1e-3;
        pick->note = n; pick->fT = mtof (n + 12.0 * p.octave); pick->vel = 0.5 + 0.5 * vel;
        if (wasSilent) pick->f = pick->fT;
        pick->target = 1; pick->stamp = ++stampC;
    }
    void noteOff (int n) { for (auto& v : voices) if (v.note == n) v.target = 0; }
    void allOff() { for (auto& v : voices) v.target = 0; }
    void render (float* L, float* R, int n, double, double)
    {
        for (int i = 0; i < n; ++i)
        {
            if (--cc <= 0) { cc = 64; control(); }
            double l = 0, r = 0;
            for (auto& v : voices)
            {
                if (v.amp < 1e-5 && v.target < 0.5) continue;
                for (int k = 0; k < K; ++k)
                {
                    auto& o = v.osc[(size_t) k];
                    // kiertyvä osoitin (kompleksikerto) + vahvistuksen lineaarinen liuku ohjausblokin yli
                    const double re = o.re * o.cr - o.im * o.ci, im = o.re * o.ci + o.im * o.cr;
                    o.re = re; o.im = im;
                    o.g += o.dg;
                    const double s = o.im * o.g;
                    l += s * o.pl; r += s * o.pr;
                }
            }
            // jyrinä (maanjäristys)
            rumble += 0.002 * (rng.bi() - rumble);
            const double rb = rumble * rumbleEnv * 6.0;
            rumbleEnv *= 0.99997;
            L[i] = (float) ((l + rb) * vol); R[i] = (float) ((r + rb) * vol);
        }
    }
    // maisema (käyttöliittymälle): viimeksi soitetun äänen osasävelten voimakkuudet 0..1
    void landscape (std::vector<float>& out) const
    {
        out.assign (K, 0.0f);
        const Voice* best = nullptr;
        for (auto& v : voices) if (v.amp > 1e-3 && (! best || v.stamp > best->stamp)) best = &v;
        if (! best) return;
        double mx = 1e-9; for (auto& o : best->osc) mx = std::max (mx, o.land);
        for (int k = 0; k < K; ++k) out[(size_t) k] = (float) (best->osc[(size_t) k].land / mx);
    }

private:
    struct Osc { double re = 1, im = 0, cr = 1, ci = 0, g = 0, dg = 0, pl = 0.7, pr = 0.7, land = 0, drift = 0, shift = 0; };
    struct Voice
    {
        int note = -1; double f = 110, fT = 110, vel = 1, amp = 0, target = 0; uint32_t stamp = 0, seed = 1;
        std::array<Osc, K> osc {};
    };
    static double hash (uint32_t a, uint32_t b)
    {
        uint32_t h = a * 374761393u + b * 668265263u; h = (h ^ (h >> 13)) * 1274126177u; h ^= h >> 16;
        return (h & 0xFFFFFF) / 16777215.0;
    }
    static double vnoise (uint32_t seed, double x, double y)
    {
        const int ix = (int) std::floor (x), iy = (int) std::floor (y);
        double fx = x - ix, fy = y - iy;
        fx = fx * fx * (3 - 2 * fx); fy = fy * fy * (3 - 2 * fy);
        auto h = [&] (int a, int b) { return hash (seed + (uint32_t) a * 7919u, (uint32_t) b); };
        const double v00 = h (ix, iy), v10 = h (ix + 1, iy), v01 = h (ix, iy + 1), v11 = h (ix + 1, iy + 1);
        return (v00 * (1 - fx) + v10 * fx) * (1 - fy) + (v01 * (1 - fx) + v11 * fx) * (1 - fy);
    }
    void control()
    {
        const double dtc = 64.0 / fs;
        t += dtc;
        // maanjäristys
        if (p.quake > 0 && rng.uni() < p.quake * dtc / 20.0) { quakeShift += 3.0 + 4.0 * rng.uni(); rumbleEnv = 1.0; }
        for (auto& v : voices)
        {
            const double aRate = v.target > v.amp ? dtc / std::max (0.05, p.a) : dtc / std::max (0.05, p.r);
            v.amp += (v.target - v.amp) * std::min (1.0, aRate * 3.0);
            // geologinen liuku: eksponentiaalinen lähestyminen (oktaaveina)
            const double gl = 1.0 - std::exp (-dtc * 4.0 / std::max (0.1, p.glideSec));
            v.f *= std::pow (v.fT / v.f, gl);
            if (v.amp < 1e-5 && v.target < 0.5) continue;
            const double tt = t / std::max (1.0, p.era) + quakeShift;
            double sum = 0;
            for (int k = 0; k < K; ++k)
            {
                auto& o = v.osc[(size_t) k];
                const double kk = k + 1;
                // maisema: kaksi oktaavia arvokohinaa osasävelindeksin ja ajan yli
                double land = 0.65 * vnoise (v.seed, k * 0.18, tt) + 0.35 * vnoise (v.seed + 77u, k * 0.45, tt * 2.3);
                land = std::pow (std::clamp (land, 0.0, 1.0), 1.0 + 6.0 * p.relief);
                land *= std::pow (kk, -0.5 - 1.5 * p.erosion);
                o.land = land;
                sum += land;
                // vire: venytys ja ajelehtiminen
                o.drift += 0.05 * ((vnoise (v.seed + 13u, k * 0.7, t * 0.05) - 0.5) - o.drift);
                const double ratio = kk * std::pow (kk, p.stretch * 0.05) * std::pow (2.0, o.drift * p.drift * 10.0 / 1200.0);
                const double f = v.f * ratio;
                const double w = f < 0.45 * fs ? 2 * kPi * f / fs : 0.0;
                o.cr = std::cos (w); o.ci = std::sin (w);
                // normalisoi osoitin (pyöristysvirheet)
                const double m = 1.0 / std::sqrt (o.re * o.re + o.im * o.im); o.re *= m; o.im *= m;
                const double pan = std::clamp (0.5 + p.width * 0.5 * (vnoise (v.seed + 31u, k * 1.3, t * 0.02) * 2 - 1), 0.0, 1.0);
                o.pl = std::cos (pan * kPi * 0.5); o.pr = std::sin (pan * kPi * 0.5);
            }
            const double norm = v.amp * v.vel * 1.6 / std::max (1e-6, std::sqrt (sum * 0.3 + 1e-9) * 3.0);
            for (auto& o : v.osc) { const double gT = o.land * norm; o.dg = (gT - o.g) / 64.0; }
        }
    }
    double fs = 48000, vol = 0.3, t = 0, quakeShift = 0, rumble = 0, rumbleEnv = 0;
    int cc = 0;
    uint32_t stampC = 0;
    P p;
    std::array<Voice, V> voices {};
    Rng rng;
};
} // namespace syn
