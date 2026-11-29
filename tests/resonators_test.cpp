// Resonaattorien testit: kielen viritys, modaali- ja kieliresonaattorin vaste, vakaus, mix 0 = kuiva.
// g++ -std=c++17 -O2 -Iinclude tests/resonators_test.cpp -o resonators_test && ./resonators_test [wav-kansio]
#include "Resonators.h"
#include <complex>
#include <cstdint>
#include <cstdio>
#include <string>
#include <vector>

static int fails = 0;
static void check(bool ok, const std::string& what) { std::printf("%s %s\n", ok ? "  ok  " : "  FAIL", what.c_str()); if (!ok) ++fails; }
static const double kSr = 48000.0;

static void wav(const std::string& path, const std::vector<float>& L, const std::vector<float>& R)
{
    FILE* f = std::fopen(path.c_str(), "wb"); if (!f) return;
    auto u32 = [f](uint32_t v){ std::fwrite(&v,4,1,f); }; auto u16 = [f](uint16_t v){ std::fwrite(&v,2,1,f); };
    const uint32_t n = (uint32_t)L.size();
    std::fwrite("RIFF",1,4,f); u32(36+n*4); std::fwrite("WAVEfmt ",1,8,f); u32(16); u16(1); u16(2); u32((uint32_t)kSr); u32((uint32_t)kSr*4); u16(4); u16(16);
    std::fwrite("data",1,4,f); u32(n*4);
    for (uint32_t i = 0; i < n; ++i) for (float v : { L[i], R[i] }) { int16_t s = (int16_t)std::lround(std::clamp(v,-1.f,1.f)*32767); std::fwrite(&s,2,1,f); }
    std::fclose(f);
}

static double peakFreq(const std::vector<float>& x, size_t start, size_t len, double f0, double f1)
{
    double best = 0, bf = f0;
    for (double f = f0; f < f1; f *= 1.0005)
    {
        std::complex<double> acc = 0;
        for (size_t i = start; i < start + len; ++i) acc += (double)x[i] * std::polar(1.0, -2 * M_PI * f * i / kSr);
        if (std::abs(acc) > best) { best = std::abs(acc); bf = f; }
    }
    return bf;
}
static double rms(const std::vector<float>& x, size_t a, size_t b) { double e = 0; for (size_t i = a; i < b; ++i) e += x[i] * x[i]; return std::sqrt(e / (b - a)); }

int main(int argc, char** argv)
{
    const std::string dir = argc > 1 ? argv[1] : "";
    uint32_t rs = 12345; auto noise = [&rs]{ rs ^= rs << 13; rs ^= rs >> 17; rs ^= rs << 5; return (float)(rs >> 8) * (2.0f / 16777216.0f) - 1.0f; };

    // 1) KsString: viritys koko alueella (sentteinä)
    double worst = 0;
    for (double f : { 41.2, 110.0, 440.0, 1318.5, 3520.0 })
    {
        kfx::KsString s; s.prepare(kSr, (int)(kSr / 20) + 8); s.tuneTo(f, std::pow(10.0, -3.0 / (2.0 * f)), 0.4);
        std::vector<float> y(24000);
        for (size_t i = 0; i < y.size(); ++i) y[i] = (float)s.tick(i < (size_t)(kSr / f) ? noise() : 0.0, 0.0);
        const double pf = peakFreq(y, 4000, 16000, f * 0.97, f * 1.03);
        worst = std::max(worst, std::abs(1200 * std::log2(pf / f)));
    }
    check(worst < 3.0, "KsString: viritys 41 Hz – 3.5 kHz, pahin " + std::to_string(worst) + " senttiä");

    // 2) ModalResonator: isku -> perusmoodi oikeassa kohdassa, vaimenee, äärellinen kaikilla materiaaleilla
    for (int mat = 0; mat < 4; ++mat)
    {
        kfx::ModalResonator m; m.prepare(kSr); m.set(220.0, mat, 1.0, 0.4, 0.0, 0.0, 24, 1.0);
        std::vector<float> L(96000), R(96000);
        bool fin = true;
        for (size_t i = 0; i < L.size(); ++i) { float l = i == 10 ? 1.0f : 0.0f, r = l; m.process(l, r); L[i] = l; R[i] = r; fin &= std::isfinite(l) && std::isfinite(r); }
        const double base = mat == 2 ? 110.0 : 220.0; // kellon alin moodi (hum) on puolet perusmoodista
        const double pf = peakFreq(L, 2000, 12000, base * 0.95, base * 1.05);
        const double early = rms(L, 1000, 9000), late = rms(L, 88000, 96000);
        check(fin && std::abs(pf - base) < base * 0.01 && late < early * 0.05,
              "ModalResonator materiaali " + std::to_string(mat) + ": " + std::to_string(pf) + " Hz, vaimenee");
        if (!dir.empty()) wav(dir + "/modal_" + std::to_string(mat) + ".wav", L, R);
    }
    // 3) kohinaa sisään: taso pysyy järkevänä ja suunnilleen samana eri decay-arvoilla
    {
        double lv[2];
        for (int k = 0; k < 2; ++k)
        {
            kfx::ModalResonator m; m.prepare(kSr); m.set(330.0, 1.5, k ? 6.0 : 0.3, 0.3, 0.0, 0.0, 32, 1.0);
            std::vector<float> L(96000);
            for (size_t i = 0; i < L.size(); ++i) { float l = 0.3f * noise(), r = l; m.process(l, r); L[i] = l; }
            lv[k] = 20 * std::log10(rms(L, 48000, 96000) / 0.173);
        }
        check(std::abs(lv[0]) < 12 && std::abs(lv[1]) < 12 && std::abs(lv[0] - lv[1]) < 6,
              "ModalResonator: kohinan taso decaysta riippumaton (" + std::to_string(lv[0]) + " / " + std::to_string(lv[1]) + " dB)");
    }
    // 4) StringResonator: kohinapurske -> soi kielen taajuudella; täysi ruoste pysyy rajoissa
    {
        kfx::StringResonator s; s.prepare(kSr, 30.0); s.set(146.8, 3.0, 0.3, 7.0, 0.0, 1.0);
        std::vector<float> L(96000), R(96000);
        for (size_t i = 0; i < L.size(); ++i) { float x = i < 2000 ? noise() : 0.0f, l = x, r = x; s.process(l, r); L[i] = l; R[i] = r; }
        const double pf = peakFreq(L, 8000, 16000, 140, 154);
        check(std::abs(1200 * std::log2(pf / 146.8)) < 3, "StringResonator: soi 146.8 Hz:ssä (" + std::to_string(pf) + ")");
        check(rms(L, 48000, 56000) > 1e-4 && rms(L, 48000, 56000) < rms(L, 8000, 16000), "StringResonator: soi ja vaimenee");
        if (!dir.empty()) wav(dir + "/kieli.wav", L, R);
        kfx::StringResonator t; t.prepare(kSr, 30.0); t.set(55.0, 20.0, 0.0, 3.0, 1.0, 1.0);
        float pk = 0; bool fin = true;
        for (int i = 0; i < 96000; ++i) { float l = 0.9f * noise(), r = l; t.process(l, r); pk = std::max(pk, std::abs(l)); fin &= std::isfinite(l); }
        check(fin && pk < 4.0f, "StringResonator: jatkuva kohina + täysi ruoste pysyy rajoissa (huippu " + std::to_string(pk) + ")");
    }
    // 5) mix 0 = kuiva bittitarkasti
    {
        kfx::ModalResonator m; m.prepare(kSr); m.set(200, 2, 2, 0.4, 0, 0, 24, 0.0);
        kfx::StringResonator s; s.prepare(kSr); s.set(200, 2, 0.3, 6, 0, 0.0);
        bool same = true;
        for (int i = 0; i < 4800; ++i) { const float x = noise(); float l = x, r = x; m.process(l, r); s.process(l, r); same &= l == x && r == x; }
        check(same, "mix 0: kuiva signaali kulkee muuttumattomana");
    }
    std::printf(fails ? "\n%d testiä epäonnistui\n" : "\nkaikki ok\n", fails);
    return fails ? 1 : 0;
}
