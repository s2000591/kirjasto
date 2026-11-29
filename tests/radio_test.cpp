// Kopio radio-repon tests/core_test.cpp:stä (InterstellarRadio.h on kopio radio-reposta).
// DSP-ytimen testit: ei NaN:ia, lähtö pysyy rajoissa kaikilla silmukkatyypeillä,
// samoilla kelloilla lähtö muistuttaa tuloa ja kellojen erottaminen muuttaa ääntä.
// Valinnaisesti (argumentti: hakemisto) kirjoittaa demo-WAVit.
#include <cmath>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

#include "radio/InterstellarRadio.h"

namespace {

constexpr double kSr = 48000.0;
constexpr float kPi2 = 6.2831853f;

float testSignal(int n)
{
    // Sahamelodia + potku, vähän kuin bassolinja.
    const double t = n / kSr;
    const double beat = 60.0 / 140.0;
    const double tb = std::fmod(t, beat);
    const float kick = static_cast<float>(std::sin(kPi2 * (50.0 * tb + 3.0 * (1.0 - std::exp(-tb / 0.03)))) * std::exp(-tb / 0.2));
    const int step = static_cast<int>(t / (beat / 4.0));
    static const int notes[8] = {0, 0, 12, 0, 7, 0, 10, 3};
    const double f = 55.0 * std::pow(2.0, notes[step % 8] / 12.0);
    const float saw = static_cast<float>(2.0 * std::fmod(f * t, 1.0) - 1.0);
    return 0.5f * kick + 0.35f * saw;
}

struct Stats {
    double rms = 0, peak = 0, corr = 0;
    bool finite = true;
};

template <typename Setup>
Stats run(Setup setup, int seconds, std::vector<float>* capture, bool sine = false)
{
    radio::InterstellarRadio r;
    r.prepare(kSr, 8);
    setup(r);
    Stats s;
    double sxy = 0, sxx = 0, syy = 0;
    const int n = static_cast<int>(seconds * kSr);
    // Ylinäytteistyksen viive: verrataan viivästettyyn tuloon.
    constexpr int kLag = 4;
    std::vector<float> hist(kLag + 1, 0.0f);
    for (int i = 0; i < n; ++i) {
        const float x = sine ? 0.5f * std::sin(kPi2 * 220.0f * static_cast<float>(i / kSr)) : testSignal(i);
        const float y = r.process(x);
        s.finite = s.finite && std::isfinite(y);
        s.peak = std::max(s.peak, static_cast<double>(std::fabs(y)));
        s.rms += y * y;
        for (int k = kLag; k > 0; --k)
            hist[k] = hist[k - 1];
        hist[0] = x;
        if (i > 4800) {
            sxy += hist[kLag] * y;
            sxx += hist[kLag] * hist[kLag];
            syy += y * y;
        }
        if (capture)
            capture->push_back(y);
    }
    s.rms = std::sqrt(s.rms / n);
    s.corr = sxy / std::sqrt(sxx * syy + 1e-12);
    return s;
}

void writeWav(const std::string& path, const std::vector<float>& data)
{
    FILE* f = std::fopen(path.c_str(), "wb");
    if (!f)
        return;
    float peak = 1e-6f;
    for (float v : data)
        peak = std::max(peak, std::fabs(v));
    const float g = 0.89f / peak;
    const uint32_t n = static_cast<uint32_t>(data.size());
    const uint32_t bytes = n * 2;
    auto w32 = [&](uint32_t v) { std::fwrite(&v, 4, 1, f); };
    auto w16 = [&](uint16_t v) { std::fwrite(&v, 2, 1, f); };
    std::fwrite("RIFF", 1, 4, f);
    w32(36 + bytes);
    std::fwrite("WAVEfmt ", 1, 8, f);
    w32(16);
    w16(1);
    w16(1);
    w32(48000);
    w32(96000);
    w16(2);
    w16(16);
    std::fwrite("data", 1, 4, f);
    w32(bytes);
    for (float v : data) {
        const int16_t s = static_cast<int16_t>(std::lround(std::clamp(v * g, -1.0f, 1.0f) * 32767.0f));
        std::fwrite(&s, 2, 1, f);
    }
    std::fclose(f);
}

} // namespace

int main(int argc, char** argv)
{
    bool ok = true;
    auto check = [&](const char* name, bool cond, const Stats& s) {
        std::printf("%-34s rms %.3f peak %.3f corr %+.3f  %s\n", name, s.rms, s.peak, s.corr, cond ? "ok" : "FAIL");
        ok = ok && cond;
    };

    // 1) Samat kellot, Delta: lähdön pitää muistuttaa tuloa.
    {
        const Stats s = run([](auto& r) { r.setCarrierHz(80000); r.setDemodHz(80000); r.setTone(1.0f); }, 2, nullptr, true);
        check("matched clocks sine (delta)", s.finite && s.corr > 0.8, s);
    }
    // 2) Kaikki tyypit, rajut asetukset: ei NaN:ia eikä räjähdystä.
    for (int t = 0; t < radio::kNumLoopTypes; ++t)
        for (float fb : {-1.0f, 0.0f, 1.0f}) {
            const Stats s = run(
                [&](auto& r) {
                    r.setLoopType(static_cast<radio::LoopType>(t));
                    r.setCarrierHz(12000);
                    r.setDemodHz(3100);
                    r.setCarrierFm(2.0f);
                    r.setDemodFm(-3.0f);
                    r.setFeedback(fb);
                    r.setNoise(0.4f);
                    r.setInputGain(2.0f);
                },
                2, nullptr);
            char name[64];
            std::snprintf(name, sizeof name, "%s fb %+.0f", radio::kLoopTypeNames[t], fb);
            check(name, s.finite && s.peak < 4.0 && s.rms > 0.005, s);
        }
    // 3) Oskillaattoritila: ei tuloa, vain Bias.
    {
        radio::InterstellarRadio r;
        r.prepare(kSr, 8);
        r.setBias(0.37f);
        r.setCarrierHz(900);
        r.setDemodHz(1300);
        double e = 0;
        bool fin = true;
        for (int i = 0; i < 48000; ++i) {
            const auto f = r.processFrame(0.0f);
            fin = fin && std::isfinite(f.out) && std::isfinite(f.error);
            e += f.out * f.out + f.error * f.error;
        }
        Stats s;
        s.rms = std::sqrt(e / 48000);
        check("oscillator mode (bias only)", fin && s.rms > 0.01, s);
    }

    // Demot
    if (argc > 1) {
        const std::string dir = argv[1];
        struct Demo {
            const char* name;
            void (*setup)(radio::InterstellarRadio&);
        };
        const Demo demos[] = {
            {"01_clean", [](auto& r) { r.setCarrierHz(90000); r.setDemodHz(90000); }},
            {"02_detuned", [](auto& r) { r.setCarrierHz(9000); r.setDemodHz(6100); }},
            {"03_low_carrier_alias", [](auto& r) { r.setCarrierHz(2400); r.setDemodHz(2400); }},
            {"04_adaptive_pump", [](auto& r) { r.setLoopType(radio::LoopType::Adaptive); r.setCarrierHz(14000); r.setDemodHz(11000); }},
            {"05_direct_crackle", [](auto& r) { r.setLoopType(radio::LoopType::Direct); r.setCarrierHz(20000); r.setDemodHz(17000); r.setTone(0.6f); }},
            {"06_resonant_fm", [](auto& r) { r.setLoopType(radio::LoopType::Resonant); r.setCarrierHz(16000); r.setDemodHz(9000); r.setDemodFm(2.0f); r.setFeedback(0.5f); }},
            {"07_bad_reception", [](auto& r) { r.setCarrierHz(30000); r.setDemodHz(29000); r.setNoise(0.6f); r.setTone(0.55f); }},
            {"08_feedback_scream", [](auto& r) { r.setCarrierHz(8000); r.setDemodHz(5000); r.setFeedback(0.9f); r.setCarrierFm(1.5f); }},
        };
        for (const auto& d : demos) {
            std::vector<float> cap;
            run(d.setup, 8, &cap);
            writeWav(dir + "/" + d.name + ".wav", cap);
        }
        // Oskillaattoritila: Bias liukuu hitaasti.
        {
            radio::InterstellarRadio r;
            r.prepare(kSr, 8);
            r.setCarrierHz(1200);
            r.setDemodHz(1700);
            r.setCarrierFm(2.5f);
            r.setDemodFm(1.0f);
            r.setFeedback(0.3f);
            std::vector<float> cap;
            for (int i = 0; i < 8 * 48000; ++i) {
                r.setBias(0.05f + 0.6f * static_cast<float>(i) / (8 * 48000));
                cap.push_back(r.process(0.0f, 0.7f, 0.3f));
            }
            writeWav(dir + "/09_oscillator_bias_sweep.wav", cap);
        }
    }

    std::printf("%s\n", ok ? "CORE OK" : "CORE FAIL");
    return ok ? 0 : 1;
}
