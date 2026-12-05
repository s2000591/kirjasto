// Spektriefektien testit: äärellisyys ja näytetaajuudesta riippumattomuus (FFT-koko skaalautuu).
// g++ -std=c++17 -O2 -Iinclude tests/spectral_test.cpp -o spectral_test && ./spectral_test
#include "Spectral.h"
#include <cstdio>
#include <string>
#include <vector>
using namespace kfx;

static int fails = 0;
static void check (bool ok, const std::string& what) { std::printf ("%s %s\n", ok ? "  ok  " : "  FAIL", what.c_str()); if (! ok) ++fails; }

template <class T, class S>
static void basics (const char* name, S setup)
{
    double lat[2] {}; bool fin = true; double pk = 0;
    int k = 0;
    for (double fs : { 48000.0, 96000.0 })
    {
        T fx; fx.prepare (fs); setup (fx);
        lat[k++] = fx.latency() / fs;
        uint32_t s = 777;
        for (int i = 0; i < (int) (1.5 * fs); ++i)
        {
            s ^= s << 13; s ^= s >> 17; s ^= s << 5;
            float l = i < (int) (0.5 * fs) ? 0.4f * ((float) (s >> 8) / 8388608.0f - 1.0f) : 0.0f, r = l;
            fx.process (l, r);
            fin &= std::isfinite (l) && std::isfinite (r); pk = std::max (pk, (double) std::abs (l));
        }
    }
    check (fin && pk < 4.0, std::string (name) + ": äärellinen ja rajattu (huippu " + std::to_string (pk) + ")");
    check (std::abs (lat[0] - lat[1]) < 1e-9, std::string (name) + ": kehyksen kesto sama 48 ja 96 kHz:llä (" + std::to_string (lat[0] * 1000) + " ms)");
}

int main()
{
    basics<Pakkaus> ("Pakkaus", [] (Pakkaus& p) { p.set (64, 0.3, 0.5); });
    basics<Elama> ("Elama", [] (Elama&) {});
    basics<Varjo> ("Varjo", [] (Varjo&) {});
    basics<Kuiskaaja> ("Kuiskaaja", [] (Kuiskaaja& p) { p.set (0.6, 0.5, 0.5, 0.5); });
    check (fftSizeFor (1024, 44100) == 1024 && fftSizeFor (1024, 48000) == 1024 && fftSizeFor (1024, 88200) == 2048 && fftSizeFor (1024, 96000) == 2048 && fftSizeFor (1024, 192000) == 4096, "fftSizeFor: 1x / 2x / 4x");
    { // Pakkaus 96 kHz:llä: 30 kHz:n sini ei saa päästä läpi (ennen 24 kHz:n yläpuoli kulki käsittelemättä)
        Pakkaus p; p.prepare (96000); p.set (128, 0.0, 0.0);
        double e = 0;
        for (int i = 0; i < 96000; ++i) { float l = (float) (0.5 * std::sin (2 * 3.14159265358979 * 30000.0 * i / 96000.0)), r = l; p.process (l, r); if (i > 48000) e += l * l; }
        const double db = 10 * std::log10 (e / 48000 + 1e-20);
        check (db < -80.0, "Pakkaus 96 kHz: 30 kHz:n sini leikataan (" + std::to_string (db) + " dB)");
    }
    std::printf (fails ? "%d VIRHETTÄ\n" : "KAIKKI OK\n", fails);
    return fails ? 1 : 0;
}
