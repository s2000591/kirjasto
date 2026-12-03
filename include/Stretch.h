#pragma once
// Vanhan samplerin aikavenytys (ei JUCEa), nimiavaruus kfx: jungle-virvelin "time stretch" -sointi.
//
//   Venytys  Rakeinen aikavenytys: tulo kirjoitetaan rengaspuskuriin, lukukohta etenee nopeudella 1 / STRETCH, ja siitä
//            soitetaan Hann-ikkunoituja jyviä (GRAIN ms, 2 limittäin, jyvä alkaa GRAIN / 2 välein). Sävelkorkeus ei muutu.
//            Jyvien toisto tekee hännästä sointuvan surinan, jonka perussävel on noin 2000 / GRAIN Hz (esim. 40 ms ->
//            50 Hz:n "pörinä" ja sen harmoniset), kuten Akai S-sarjan ja Cubase-aikojen time stretch -virveleissä.
//            Iskun tunnistus: nopea verho ylittää hitaan selvästi -> lukukohta palaa iskuun (jokainen isku venytetään
//            alusta). JITTER hajottaa jyvien paikkaa (pehmeämpi, vähemmän sointuva).
// Neutraali (STRETCH 1, MIX 0) ohitetaan.
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>

namespace kfx
{
class Venytys
{
public:
    struct Params { double stretch = 1.0, grainMs = 40.0, mix = 1.0, jitter = 0.0; };

    void prepare (double sampleRate, double maxSec = 4.0)
    {
        fs = sampleRate;
        buf.assign ((size_t) std::max (1024.0, maxSec * fs), 0.0f);
        reset();
        set (p);
    }
    void reset()
    {
        std::fill (buf.begin(), buf.end(), 0.0f);
        w = 0; rd = 0.0; phase = 0.0; envF = envS = 0.0; hold = 0; g[0] = g[1] = {};
    }
    void set (const Params& np)
    {
        p = np;
        speed = 1.0 / std::clamp (p.stretch, 1.0, 16.0);
        grain = std::clamp (p.grainMs, 5.0, 200.0) * 0.001 * fs;
        on = p.stretch > 1.001 && p.mix > 0.001;
    }
    bool active() const { return on; }

    // mono-ydin kahdelle kanavalle: sama lukukohta (stereokuva säilyy)
    void process (double& l, double& r)
    {
        if (! on) return;
        const size_t n = buf.size() / 2;
        const double x = 0.5 * (l + r);
        // iskun tunnistus
        const double a = std::abs (x);
        envF += (a - envF) * (a > envF ? 0.3 : 0.002);
        envS += (a - envS) * 0.0005;
        if (hold > 0) --hold;
        else if (envF > 4.0 * envS + 1e-3)
        {
            rd = (double) w - 0.002 * fs; if (rd < 0) rd += (double) n;   // 2 ms ennen iskua
            hold = (int) (0.06 * fs);
            phase = 0.0; g[0] = { rd, 0.0, true }; g[1] = {};
        }
        buf[(size_t) w] = (float) l; buf[(size_t) w + n] = (float) r;
        // uusi jyvä puolen jyvän välein
        phase += 1.0;
        if (phase >= 0.5 * grain)
        {
            phase -= 0.5 * grain;
            auto& gg = g[g[0].age > g[1].age ? 0 : 1];   // vanhempi tilalle
            const double jit = p.jitter > 0.0 ? p.jitter * 0.5 * grain * (rnd() - 0.5) : 0.0;
            double s = rd + jit; while (s < 0) s += (double) n; while (s >= (double) n) s -= (double) n;
            gg = { s, 0.0, true };
        }
        double ol = 0.0, orr = 0.0;
        for (auto& gr : g)
        {
            if (! gr.live) continue;
            const double t = gr.age / grain;
            if (t >= 1.0) { gr.live = false; continue; }
            const double win = 0.5 - 0.5 * std::cos (2.0 * 3.14159265358979323846 * t);
            double pos = gr.start + gr.age; if (pos >= (double) n) pos -= (double) n;
            const size_t i0 = (size_t) pos, i1 = (i0 + 1) % n; const double f = pos - (double) i0;
            ol += win * (buf[i0] + f * (buf[i1] - buf[i0]));
            orr += win * (buf[i0 + n] + f * (buf[i1 + n] - buf[i0 + n]));
            gr.age += 1.0;
        }
        // lukukohta etenee hitaasti; ei koskaan kirjoituskohdan ohi
        rd += speed; if (rd >= (double) n) rd -= (double) n;
        if (++w >= n) w = 0;
        l = l * (1.0 - p.mix) + ol * p.mix;
        r = r * (1.0 - p.mix) + orr * p.mix;
    }

private:
    struct Grain { double start = 0, age = 1e9; bool live = false; };
    double rnd() { s = s * 1664525u + 1013904223u; return (double) (s >> 8) * (1.0 / 16777216.0); }
    double fs = 48000, speed = 1, grain = 1920, rd = 0, phase = 0, envF = 0, envS = 0;
    size_t w = 0;
    int hold = 0;
    bool on = false;
    uint32_t s = 12345;
    Params p;
    std::vector<float> buf;   // L ja R peräkkäin
    Grain g[2];
};
} // namespace kfx
