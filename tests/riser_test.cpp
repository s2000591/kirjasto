// Ikuisen nousijan testit: suunta, nopeus, jatkuvuus (ei naksahduksia), äärellisyys.
// g++ -std=c++17 -O2 -Iinclude tests/riser_test.cpp -o riser_test && ./riser_test [wav-kansio]
#include "Riser.h"
#include <algorithm>
#include <complex>
#include <cstdio>
#include <string>
#include <vector>

static int fails = 0;
static void check(bool ok, const std::string& what) { std::printf("%s %s\n", ok ? "  ok  " : "  FAIL", what.c_str()); if (!ok) ++fails; }

static void wav(const std::string& path, const std::vector<float>& L, const std::vector<float>& R, int sr)
{
    FILE* f = std::fopen(path.c_str(), "wb"); if (!f) return;
    auto u32 = [f](uint32_t v){ std::fwrite(&v,4,1,f); }; auto u16 = [f](uint16_t v){ std::fwrite(&v,2,1,f); };
    const uint32_t n = (uint32_t)L.size();
    std::fwrite("RIFF",1,4,f); u32(36+n*4); std::fwrite("WAVEfmt ",1,8,f); u32(16); u16(1); u16(2); u32(sr); u32(sr*4); u16(4); u16(16);
    std::fwrite("data",1,4,f); u32(n*4);
    for (uint32_t i = 0; i < n; ++i) for (float v : { L[i], R[i] }) { int16_t s = (int16_t)std::lround(std::clamp(v,-1.f,1.f)*32767); std::fwrite(&s,2,1,f); }
    std::fclose(f);
}

// voimakkain taajuus ikkunassa (hienojakoinen DFT annetulla välillä)
static double peakFreq(const std::vector<float>& x, int start, int len, double fs, double f0, double f1)
{
    double best = 0, bf = f0;
    for (double f = f0; f < f1; f *= 1.002)
    {
        std::complex<double> acc = 0;
        for (int i = 0; i < len; ++i) { const double w = 0.5 - 0.5 * std::cos(2 * 3.14159265358979 * i / len); acc += w * x[start + i] * std::polar(1.0, -2 * 3.14159265358979 * f * i / fs); }
        if (std::abs(acc) > best) { best = std::abs(acc); bf = f; }
    }
    return bf;
}

int main(int argc, char** argv)
{
    const std::string dir = argc > 1 ? argv[1] : "";
    const double fs = 48000;
    auto run = [&](double rate, double tone, double noise, double input, double q, double bright, double secs,
                   std::vector<float>& L, std::vector<float>& R, bool chordIn = false)
    {
        kfx::Riser r; r.prepare(fs); r.set(rate, 600, 1.4, tone, noise, input, q, bright);
        const int N = (int)(secs * fs); L.assign(N, 0); R.assign(N, 0);
        double p1 = 0, p2 = 0, p3 = 0;
        for (int i = 0; i < N; ++i)
        {
            float in = 0;
            if (chordIn) // sahasointu tuloksi
            {
                for (double f : { 110.0, 164.8, 220.0, 277.2 }) { double& p = f < 120 ? p1 : f < 200 ? p2 : p3; (void)p; }
                in = (float)(0.25 * (std::fmod(i * 110.0 / fs, 1.0) + std::fmod(i * 164.8 / fs, 1.0) + std::fmod(i * 220.0 / fs, 1.0) + std::fmod(i * 277.2 / fs, 1.0) - 2.0));
            }
            r.process(in, in, L[i], R[i]);
        }
    };
    std::vector<float> L, R;

    // 1) sävy ylös 0.5 okt/s: voimakkaimman kerroksen taajuus nousee oikeassa suhteessa
    run(0.5, 1, 0, 0, 0, 0, 1.2, L, R);
    {
        const int len = 4096;
        const double fa = peakFreq(L, 24000, len, fs, 300, 1300);
        const double fb = peakFreq(L, 24000 + 4800, len, fs, fa * 1.01, fa * 1.12); // 0.1 s myöhemmin sama kerros
        const double got = std::log2(fb / fa) / 0.1;
        char b[128]; std::snprintf(b, 128, "nousee: kerros %.0f -> %.0f Hz, %.2f okt/s (tavoite 0.50)", fa, fb, got);
        check(got > 0.4 && got < 0.6, b);
    }
    // 2) jatkuvuus: pitkä ajo, ei hyppäyksiä kun kerros palaa pohjalle (8 okt = 16 s nopeudella 0.5)
    for (double rate : { 0.5, -0.5, 4.0 })
    {
        run(rate, 1, 0, 0, 0, 1, 18, L, R);
        // naksahdus = yksittäinen askel, joka on selvästi suurempi kuin muut (99,9 %:n persentiili)
        std::vector<double> d; double rms = 0;
        for (size_t i = 2; i < L.size(); ++i) { d.push_back(std::abs((double)L[i] - 2.0 * L[i - 1] + L[i - 2])); rms += L[i] * L[i]; }
        rms = std::sqrt(rms / L.size());
        const double mx = *std::max_element(d.begin(), d.end());
        std::nth_element(d.begin(), d.begin() + (long)(d.size() * 0.999), d.end());
        const double p999 = d[(size_t)(d.size() * 0.999)];
        char b[128]; std::snprintf(b, 128, "jatkuva %+.1f okt/s: rms %.3f, suurin/persentiili %.2f", rate, rms, mx / p999);
        check(rms > 0.05 && mx / p999 < 1.5, b);
    }
    // 3) kohina ja tulo: äärellinen ja ei hiljainen
    for (int mode = 0; mode < 2; ++mode)
    {
        run(0.25, 0, mode == 0 ? 1 : 0, mode == 1 ? 1 : 0, 0.6, 0, 6, L, R, mode == 1);
        double rms = 0; bool fin = true; float pk = 0;
        for (float v : L) { rms += v * v; fin &= std::isfinite(v); pk = std::max(pk, std::abs(v)); }
        rms = std::sqrt(rms / L.size());
        char b[128]; std::snprintf(b, 128, "%s: rms %.3f huippu %.2f", mode == 0 ? "kohina" : "tulo (sahasointu)", rms, pk);
        check(fin && rms > 0.02 && pk < 1.5, b);
    }
    // 4) tempo-apu
    check(std::abs(kfx::Riser::octavesPerSecond(120, 1.0) - 0.5) < 1e-9, "octavesPerSecond(120 BPM, 1 tahti) = 0.5");

    if (!dir.empty())
    {
        run(0.125, 1, 0, 0, 0, 0.6, 16, L, R);        wav(dir + "/n01_savy_ylos.wav", L, R, (int)fs);
        run(-0.125, 1, 0, 0, 0, 0.6, 16, L, R);       wav(dir + "/n02_savy_alas.wav", L, R, (int)fs);
        run(0.25, 0, 1, 0, 0.5, 0, 16, L, R);         wav(dir + "/n03_kohina_ylos.wav", L, R, (int)fs);
        run(0.25, 0, 0, 1, 0.7, 0, 16, L, R, true);   wav(dir + "/n04_sointu_pyyhkaisy.wav", L, R, (int)fs);
        run(0.4, 0.6, 0.6, 0, 0.8, 1, 16, L, R);      wav(dir + "/n05_goa_nousu.wav", L, R, (int)fs);
    }
    std::printf(fails ? "%d VIRHETTÄ\n" : "KAIKKI OK\n", fails);
    return fails ? 1 : 0;
}
