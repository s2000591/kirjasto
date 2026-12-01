// kdrum::Kick: mallit äärellisiä, loppusävel oikea, 909:n pitch-verho mitattua vastaava, decay, choke, snap
//   g++ -std=c++17 -O2 -Iinclude tests/kicks_test.cpp -o kicks_test && ./kicks_test
#include <cstdio>
#include <vector>
#include "Kicks.h"
using namespace kdrum;

static int fails = 0;
static void check (bool ok, const char* what, double v) { std::printf ("%s %s (%.4f)\n", ok ? "  ok  " : "  FAIL", what, v); if (! ok) ++fails; }

static std::vector<float> render (Kick& k, const Kick::Params& p, double fs, double maxSec = 3.0)
{
    k.trigger (p, 3);
    std::vector<float> y;
    while (k.active() && y.size() < (size_t) (maxSec * fs)) { float l, r; k.tick (l, r); y.push_back (0.5f * (l + r)); }
    return y;
}
// nollakohdista taajuus ikkunassa (s)
static double freqAt (const std::vector<float>& y, double fs, double t0, double t1)
{
    std::vector<double> z;
    for (size_t i = (size_t) (t0 * fs); i + 1 < std::min (y.size(), (size_t) (t1 * fs)); ++i)
        if (y[i] < 0 && y[i + 1] >= 0) z.push_back ((double) i - y[i] / (y[i + 1] - y[i]));
    if (z.size() < 2) return 0;
    return fs * (double) (z.size() - 1) / (z.back() - z.front());
}

int main()
{
    const double fs = 48000;
    Kick k; k.prepare (fs);
    for (int m = 0; m < Kick::mModelCount; ++m)
    {
        Kick::Params p; p.model = m; p.tune = 55; p.decay = 600; p.click = 0.2; p.pitch = 18;
        if (m == Kick::mHard) { p.driveType = Kick::dHard; p.bodyDrive = 0.5; }
        auto y = render (k, p, fs);
        bool fin = true; float pk = 0;
        for (float v : y) { fin &= std::isfinite (v); pk = std::max (pk, std::abs (v)); }
        char b[160]; std::snprintf (b, sizeof b, "%s: äärellinen, huippu 0,3..3", Kick::modelName (m));
        check (fin && pk > 0.3f && pk < 3.0f, b, pk);
        // loppusävel (alipäästetty mittaus ei tarpeen: perustaajuus hallitsee nollakohtia mallista riippumatta)
        if (m != Kick::mHard && m != Kick::mGb && m != Kick::mFm)
        {
            const double want = m == Kick::mNes ? Kick::nesHz (55) : 55.0;
            const double f = freqAt (y, fs, 0.2, 0.45);
            std::snprintf (b, sizeof b, "%s: loppusävel %.1f Hz (mitattu)", Kick::modelName (m), want);
            check (std::abs (f - want) < 1.5, b, f);
        }
        int last = 0; for (int i = 0; i < (int) y.size(); ++i) if (std::abs (y[(size_t) i]) > 1e-3f * pk) last = i;
        std::snprintf (b, sizeof b, "%s: soi decayn mukaan (-60 dB ~ 0,6 s)", Kick::modelName (m));
        check (last / fs > 0.4 && last / fs < 0.8, b, last / fs);
    }
    { // 909: pitch-verho mitattu (TUNE 10: ~140 Hz 25 ms:ssa, ~73 Hz 66 ms:ssa), loppu 49,4 Hz
        Kick::Params p; p.model = Kick::m909; p.tune = 49.4; p.pitch = 29.4; p.pitchTime = Kick::tr909PitchTime (10); p.decay = Kick::tr909Decay (10);
        p.click = 0; p.shape = 0.15;
        auto y = render (k, p, fs);
        const double f25 = freqAt (y, fs, 0.018, 0.032), f66 = freqAt (y, fs, 0.055, 0.08), fe = freqAt (y, fs, 0.25, 0.45);
        check (std::abs (f25 - 143) < 15, "909 TUNE 10: 25 ms:n kohdalla ~143 Hz", f25);
        check (std::abs (f66 - 73) < 8, "909 TUNE 10: 66 ms:n kohdalla ~73 Hz", f66);
        check (std::abs (fe - 49.4) < 1.0, "909: loppusävel 49,4 Hz", fe);
    }
    { // TICK: sävelletty tikki alussa; OFFSET siirtää runkoa / iskua
        Kick::Params p; p.click = 0.0; p.clickOffset = -3.0; p.phase = 90;
        auto y = render (k, p, fs);
        int first = 0; while (first < (int) y.size() && std::abs (y[(size_t) first]) < 0.05f) ++first;
        check (std::abs (first / fs * 1000.0 - 3.0) < 0.5, "OFFSET -3 ms: runko alkaa 3 ms myöhemmin (ms)", first / fs * 1000.0);
        Kick::Params q; q.clickType = Kick::cTick; q.click = 0.6; q.clickLen = 2; q.clickHz = 1500; q.tickDrop = 3; q.pitch = 0; q.tune = 50;
        auto z = render (k, q, fs);
        // ensimmäisen 1 ms:n nollakohtien tiheys: tikin sävel kHz-luokkaa
        int zc = 0; for (int i = 1; i < (int) (0.001 * fs); ++i) if ((z[(size_t) i - 1] < 0) != (z[(size_t) i] < 0)) ++zc;
        check (zc >= 6, "TICK: nopea sävel alussa (nollakohtia 1 ms:ssa)", zc);
    }
    { // choke: 5 ms:ssa hiljaa
        Kick::Params p; p.decay = 2000;
        k.trigger (p, 1);
        for (int i = 0; i < 4800; ++i) { float l, r; k.tick (l, r); }
        k.release();
        int n = 0; while (k.active() && n < 48000) { float l, r; k.tick (l, r); ++n; }
        check (n < (int) (0.006 * fs), "choke: hiljaa 6 ms:ssa (ms)", n * 1000.0 / fs);
    }
    { // snap ja NES/GB-portaat
        check (std::abs (Kick::snapHz (44.0) - 43.65) < 0.05, "snap: 44 Hz -> F1 43,65 Hz", Kick::snapHz (44.0));
        check (std::abs (Kick::nesHz (55.0) - 55.0) < 0.5 && Kick::nesHz (55.0) != 55.0, "NES: 55 Hz jaksorekisterin portaissa", Kick::nesHz (55.0));
        check (std::abs (Kick::gbHz (55.0) - 55.0) < 0.2, "GB: 55 Hz", Kick::gbHz (55.0));
    }
    { // rumble: häntä jatkuu kickin jälkeen, duckaus painaa sen alas kickin aikana
        Kick::Params p; p.decay = 250; p.rumble = 0.6; p.rumbleSize = 0.8; p.click = 0;
        auto y = render (k, p, fs);
        Kick::Params q = p; q.rumble = 0;
        auto z = render (k, q, fs);
        double eY = 0, eZ = 0;
        for (size_t i = (size_t) (0.3 * fs); i < (size_t) (0.6 * fs); ++i) { if (i < y.size()) eY += y[i] * y[i]; if (i < z.size()) eZ += z[i] * z[i]; }
        check (eY > 100.0 * (eZ + 1e-9), "rumble: häntä kickin jälkeen (energia 0,3–0,6 s)", eY);
    }
    std::printf (fails ? "%d VIRHETTÄ\n" : "KAIKKI OK\n", fails);
    return fails ? 1 : 0;
}
