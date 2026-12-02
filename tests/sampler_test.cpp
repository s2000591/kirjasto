// ksamp: analyysi (perussävel, jakokohta), soitto (sävel, takaperin, alue, häivytys), iskun ja rungon jako
// (rekonstruktio, kuuntelu erikseen, iskun sävel ja ajoitus), verho, suodin, release
//   g++ -std=c++17 -O2 -Iinclude tests/sampler_test.cpp -o sampler_test && ./sampler_test
#include <cstdio>
#include <vector>
#include "Sampler.h"
using namespace ksamp;

static int fails = 0;
static void check (bool ok, const char* what, double v) { std::printf ("%s %s (%.4f)\n", ok ? "  ok  " : "  FAIL", what, v); if (! ok) ++fails; }

// testisample: 5 ms kohinaklikki + 110 Hz vaimeneva sini, 48 kHz, 600 ms
static SampleData makeKick (double hz = 110.0)
{
    SampleData s; s.rate = 48000; s.length = (int) (0.6 * s.rate); s.channels = 1; s.ch[0].resize ((size_t) s.length);
    uint32_t r = 1;
    for (int i = 0; i < s.length; ++i)
    {
        const double t = i / s.rate;
        r = r * 1664525u + 1013904223u;
        const double noise = t < 0.005 ? ((r >> 8) / 8388608.0 - 1.0) * 0.8 * (1.0 - t / 0.005) : 0.0;
        s.ch[0][(size_t) i] = (float) (0.7 * std::sin (2 * kPi * hz * t) * std::exp (-t * 6.0) + noise);
    }
    analyze (s);
    return s;
}
static std::vector<float> play (const SampleData& s, Params p, double fs = 48000, int maxN = 96000)
{
    Voice v; v.prepare (fs); v.trigger (&s, p);
    std::vector<float> y;
    while (v.active() && (int) y.size() < maxN) { float l, r; v.tick (l, r); y.push_back (l); }
    return y;
}
static double zeroHz (const std::vector<float>& y, double fs, double t0, double t1)
{
    std::vector<double> z;
    for (size_t i = (size_t) (t0 * fs); i + 1 < std::min (y.size(), (size_t) (t1 * fs)); ++i)
        if (y[i] < 0 && y[i + 1] >= 0) z.push_back ((double) i - y[i] / (y[i + 1] - y[i]));
    return z.size() < 2 ? 0 : fs * (double) (z.size() - 1) / (z.back() - z.front());
}
static double rms (const std::vector<float>& y, size_t a, size_t b)
{
    double e = 0; b = std::min (b, y.size()); if (b <= a) return 0;
    for (size_t i = a; i < b; ++i) e += (double) y[i] * y[i];
    return std::sqrt (e / (double) (b - a));
}

int main()
{
    const double fs = 48000;
    const auto s = makeKick();
    check (std::abs (s.rootHz - 110.0) < 2.0, "analyysi: perussävel 110 Hz", s.rootHz);
    check (s.splitMs > 2.0 && s.splitMs < 12.0, "analyysi: jakokohta klikin lopussa (ms)", s.splitMs);
    check (s.peak > 0.7f && s.peak < 1.6f, "analyysi: huippu", s.peak);
    check (s.splitFound, "analyysi: jako löytyi (isku + runko)", s.splitFound);
    check (s.tonal > 0.8, "analyysi: sävelkorkeinen", s.tonal);
    check (std::abs (s.glide) < 1.0, "analyysi: ei liukua (puolisäveliä)", s.glide);
    for (double hz : { 45.0, 330.0, 880.0 })
    {
        const auto q = makeKick (hz);
        check (std::abs (12.0 * std::log2 (q.rootHz / hz)) < 0.1, "analyysi: perussävel 45 / 330 / 880 Hz (Hz)", q.rootHz);
    }
    { // liukuva kick 160 -> 55 Hz (30 ms) + harmoninen: loppusävel, alkusävel ja liuku
        SampleData k; k.rate = 44100; k.length = (int) (0.5 * k.rate); k.channels = 1; k.ch[0].resize ((size_t) k.length);
        double ph = 0;
        for (int i = 0; i < k.length; ++i)
        {
            const double t = i / k.rate, f = 55.0 + 105.0 * std::exp (-t / 0.012);
            ph += 2 * kPi * f / k.rate;
            k.ch[0][(size_t) i] = (float) ((0.8 * std::sin (ph) + 0.25 * std::sin (2 * ph)) * std::exp (-t * 7.0));
        }
        analyze (k);
        check (std::abs (12.0 * std::log2 (k.rootHz / 55.0)) < 0.5, "analyysi: liukuvan kickin loppusävel 55 Hz", k.rootHz);
        check (k.startHz > 90.0, "analyysi: liukuvan kickin alkusävel yli 90 Hz", k.startHz);
        check (k.glide > 6.0, "analyysi: liuku yli 6 puolisäveltä", k.glide);
    }
    { // vaimeneva kohina (hatti): ei säveltä eikä jakoa
        SampleData h; h.rate = 48000; h.length = (int) (0.3 * h.rate); h.channels = 1; h.ch[0].resize ((size_t) h.length);
        uint32_t r = 7; double hp = 0, prev = 0;
        for (int i = 0; i < h.length; ++i)
        {
            r = r * 1664525u + 1013904223u;
            const double x = (r >> 8) / 8388608.0 - 1.0; hp = 0.9 * (hp + x - prev); prev = x;
            h.ch[0][(size_t) i] = (float) (hp * std::exp (-i / h.rate * 20.0));
        }
        analyze (h);
        check (h.rootHz == 0.0, "analyysi: kohinalla ei perussäveltä", h.rootHz);
        check (! h.splitFound, "analyysi: kohinalla ei jakoa", h.splitFound);
    }
    {
        int n; double c; hzToNote (110.0, n, c);
        check (n == 45 && std::abs (c) < 0.5, "nuotti: 110 Hz = A2 (45)", n);
    }
    { // perussoitto ja sävel
        Params p; auto y = play (s, p);
        check (std::abs ((double) y.size() - 0.6 * fs) < 0.03 * fs, "soi samplen pituuden (s)", y.size() / fs);
        check (std::abs (zeroHz (y, fs, 0.05, 0.3) - 110.0) < 2.0, "sävel 0: 110 Hz", zeroHz (y, fs, 0.05, 0.3));
        p.tune = 12; auto y2 = play (s, p);
        check (std::abs (zeroHz (y2, fs, 0.03, 0.15) - 220.0) < 4.0, "sävel +12: 220 Hz", zeroHz (y2, fs, 0.03, 0.15));
        check (std::abs ((double) y2.size() - 0.3 * fs) < 0.03 * fs, "sävel +12: puolet pituudesta (s)", y2.size() / fs);
        p.tune = 0; p.fine = 100; check (std::abs (zeroHz (play (s, p), fs, 0.05, 0.3) - 116.54) < 2.0, "hienoviritys +100 senttiä", zeroHz (play (s, p), fs, 0.05, 0.3));
    }
    { // alue, takaperin, häivytys
        Params p; p.start = 0.5; auto y = play (s, p);
        check (std::abs ((double) y.size() - 0.3 * fs) < 0.03 * fs, "alku 50 %: puolet (s)", y.size() / fs);
        p.start = 0; p.reverse = true; auto yr = play (s, p);
        check (rms (yr, 0, 2400) < 0.25 * rms (yr, yr.size() - 4800, yr.size()), "takaperin: hiljainen alku, voimakas loppu", rms (yr, 0, 2400));
        p.reverse = false; p.fadeInMs = 20; auto yf = play (s, p);
        check (std::abs (yf[10]) < 0.05f, "alkuhäivytys", std::abs (yf[10]));
    }
    { // jako: samoilla asetuksilla tulos = alkuperäinen
        Params p; const auto a = play (s, p);
        p.split = true; p.splitMs = s.splitMs; p.xfadeMs = 3; const auto b = play (s, p);
        double d = 0; for (size_t i = 0; i < std::min (a.size(), b.size()); ++i) d = std::max (d, (double) std::abs (a[i] - b[i]));
        check (d < 1e-4, "jako: rekonstruktio (suurin ero)", d);
        p.listen = lHit; auto h = play (s, p);
        check (rms (h, 0, 200) > 0.1 && rms (h, 4800, 9600) < 1e-6, "kuuntele isku: vain alku", rms (h, 4800, 9600));
        p.listen = lBody; auto bo = play (s, p);
        check (rms (bo, 0, 100) < 1e-6 && rms (bo, 4800, 9600) > 0.1, "kuuntele runko: ei alkua", rms (bo, 0, 100));
        p.listen = lBoth; p.hitDb = -60; auto q = play (s, p);
        check (rms (q, 0, 150) < 0.05 * rms (a, 0, 150), "iskun taso -60 dB", rms (q, 0, 150));
        p.hitDb = 0; p.hitOffsetMs = 10; auto o = play (s, p);
        check (rms (o, 0, 150) < 1e-6 && rms (o, 480, 700) > 0.05, "iskun siirto +10 ms: alku hiljaa, isku 10 ms:n kohdalla", rms (o, 480, 700));
        p.hitOffsetMs = 0; p.hitTune = 12; p.listen = lHit; auto ht = play (s, p);
        check (ht.size() > 0 && rms (ht, 0, 200) > 0.05, "iskun sävel +12 soi", rms (ht, 0, 200));
    }
    { // verho: decay lyhentää, attack pehmentää
        Params p; p.decayMs = 100; auto y = play (s, p);
        check (std::abs ((double) y.size() - 0.1 * fs) < 0.01 * fs, "decay 100 ms (s)", y.size() / fs);
        p.decayMs = 0; p.attackMs = 10; auto ya = play (s, p);
        check (rms (ya, 0, 48) < 0.2 * rms (ya, 480, 600), "attack 10 ms", rms (ya, 0, 48));
    }
    { // suodin: alipäästö vaimentaa klikin
        auto hf = [] (const std::vector<float>& y) { double e = 0; for (size_t i = 1; i < 200; ++i) e += (double) (y[i] - y[i - 1]) * (y[i] - y[i - 1]); return std::sqrt (e); };
        Params p; const double a = hf (play (s, p));
        p.filter = fLp; p.cutoff = 300; const double b = hf (play (s, p));
        check (b < 0.5 * a, "alipäästö 300 Hz vaimentaa iskun", b / a);
    }
    { // lo-fi ja särö: äärellinen ja rajattu
        Params p; p.bits = 4; p.lofiRate = 8000; p.drive = dHard; p.driveAmt = 0.8;
        auto y = play (s, p); bool fin = true; float pk = 0; for (float v : y) { fin &= std::isfinite (v); pk = std::max (pk, std::abs (v)); }
        check (fin && pk < 1.5f, "särö + lo-fi: äärellinen (huippu)", pk);
    }
    { // release ja tyhjä sample
        Voice v; v.prepare (fs); Params p; v.trigger (&s, p);
        float l, r; for (int i = 0; i < 1000; ++i) v.tick (l, r);
        v.release(); int n = 0; while (v.active() && n < 48000) { v.tick (l, r); ++n; }
        check (n < 400, "release 5 ms (näytteitä)", n);
        Voice e; e.prepare (fs); e.trigger (nullptr, p);
        check (! e.active(), "ei samplea: ei soi", 0);
    }
    std::printf (fails ? "%d VIRHETTÄ\n" : "KAIKKI OK\n", fails);
    return fails ? 1 : 0;
}
