// Uusien perusalgoritmien ääninäytteet (samples/pk*.mp3), 48 kHz 16-bit stereo -WAV.
// Build: g++ -std=c++17 -O2 -I../include render_perus.cpp -o render_perus
// Run:   ./render_perus <output-dir>
// MP3:   for f in pk*.wav; do ffmpeg -y -loglevel error -i "$f" -b:a 160k "${f%.wav}.mp3"; done
#include "Delays.h"
#include <cstdint>
#include <cstdio>
#include <functional>
#include <memory>
#include <random>
#include <string>
#include <vector>

static const double FS = 48000.0;
static const double PI = 3.14159265358979323846;
struct Stereo { std::vector<float> l, r; };

static void writeWav (const std::string& path, const Stereo& x)
{
    float pk = 0;
    for (size_t i = 0; i < x.l.size(); ++i) pk = std::max (pk, std::max (std::abs (x.l[i]), std::abs (x.r[i])));
    const float norm = pk > 0 ? 0.8f / pk : 1.0f; // -2 dBFS kuten muut näytteet
    FILE* f = std::fopen (path.c_str(), "wb");
    if (! f) { std::perror (path.c_str()); return; }
    auto w32 = [&] (uint32_t v) { std::fwrite (&v, 4, 1, f); };
    auto w16 = [&] (uint16_t v) { std::fwrite (&v, 2, 1, f); };
    const uint32_t n = (uint32_t) x.l.size();
    std::fwrite ("RIFF", 1, 4, f); w32 (36 + n * 4); std::fwrite ("WAVEfmt ", 1, 8, f);
    w32 (16); w16 (1); w16 (2); w32 ((uint32_t) FS); w32 ((uint32_t) FS * 4); w16 (4); w16 (16);
    std::fwrite ("data", 1, 4, f); w32 (n * 4);
    for (size_t i = 0; i < x.l.size(); ++i)
        for (float s : { x.l[i], x.r[i] })
            w16 ((uint16_t) (int16_t) std::lround (std::clamp (s * norm, -1.0f, 1.0f) * 32767.0f));
    std::fclose (f);
    std::printf ("wrote %s (peak %.2f)\n", path.c_str(), pk);
}

// Kaksi tahtia rumpuja (120 BPM), sitten hiljaisuutta: kick, virveli, hi-hat
static std::vector<float> drums (double seconds)
{
    std::vector<float> x ((size_t) (seconds * FS), 0.0f);
    std::mt19937 g (3); std::uniform_real_distribution<float> U (-1, 1);
    const double step = 60.0 / 120.0 / 4.0;
    const char* pat = "K.h.S.h.K.hKS.hhK.h.S.h.K.hKS.Sh";
    for (int s = 0; s < 32; ++s)
    {
        const int i0 = (int) (s * step * FS);
        const char c = pat[s];
        if (c == '.') continue;
        double ph = 0, lp = 0;
        for (int i = 0; i < (int) (0.4 * FS) && i0 + i < (int) x.size(); ++i)
        {
            const double t = i / FS;
            double v = 0;
            if (c == 'K') { const double f = 45 + 120 * std::exp (-t / 0.03); ph += f / FS; v = std::sin (2 * PI * ph) * std::exp (-t / 0.18) * 0.9; }
            if (c == 'S') { ph += 190 / FS; v = (0.35 * std::sin (2 * PI * ph) * std::exp (-t / 0.05) + 0.5 * U (g) * std::exp (-t / 0.09)); }
            if (c == 'h') { const double n = U (g); lp += 0.5 * (n - lp); v = (n - lp) * std::exp (-t / 0.025) * 0.35; }
            x[(size_t) (i0 + i)] += (float) v;
        }
    }
    return x;
}

// Sointuiskuja: neljä soitua (saha, hieman epävireessä, alipäästö), sitten hiljaisuutta
static std::vector<float> stabs (double seconds)
{
    std::vector<float> x ((size_t) (seconds * FS), 0.0f);
    const int chords[4][3] = { { 57, 60, 64 }, { 53, 57, 60 }, { 55, 59, 62 }, { 52, 55, 59 } };
    for (int c = 0; c < 4; ++c)
    {
        const int i0 = (int) (c * 0.75 * FS);
        double ph[6] {}, lp1 = 0, lp2 = 0;
        for (int i = 0; i < (int) (0.6 * FS); ++i)
        {
            const double t = i / FS;
            double v = 0;
            for (int k = 0; k < 6; ++k)
            {
                const double f = 440.0 * std::pow (2.0, (chords[c][k % 3] - 69 + (k >= 3 ? 0.08 : -0.06)) / 12.0);
                ph[k] += f / FS; ph[k] -= std::floor (ph[k]);
                v += 2 * ph[k] - 1;
            }
            const double cut = 400 + 3000 * std::exp (-t / 0.12);
            const double a = 1 - std::exp (-2 * PI * cut / FS);
            lp1 += a * (v - lp1); lp2 += a * (lp1 - lp2);
            const double env = std::min (1.0, t / 0.004) * std::exp (-t / 0.25);
            x[(size_t) (i0 + i)] += (float) (0.08 * lp2 * env);
        }
    }
    return x;
}

// Lyhyt näppäilymelodia (kahdeksasosat 120 BPM, sitten hiljaisuutta)
static std::vector<float> plucks (double seconds)
{
    std::vector<float> x ((size_t) (seconds * FS), 0.0f);
    const int notes[8] = { 69, 72, 76, 74, 72, 79, 76, 81 };
    for (int k = 0; k < 8; ++k)
    {
        const int i0 = (int) (k * 0.25 * FS);
        double ph = 0;
        const double f = 440.0 * std::pow (2.0, (notes[k] - 69) / 12.0);
        for (int i = 0; i < (int) (0.24 * FS); ++i)
        {
            const double t = i / FS;
            ph += f / FS;
            const double v = (std::sin (2 * PI * ph) + 0.4 * std::sin (4 * PI * ph) * std::exp (-t / 0.03)) * std::exp (-t / 0.09) * std::min (1.0, t / 0.002);
            x[(size_t) (i0 + i)] += (float) (0.3 * v);
        }
    }
    return x;
}

static Stereo run (const std::vector<float>& in, std::function<void (float&, float&)> p, std::function<void (double)> ctl = nullptr)
{
    Stereo o; o.l.resize (in.size()); o.r.resize (in.size());
    for (size_t i = 0; i < in.size(); ++i)
    {
        if (ctl && i % 64 == 0) ctl (i / FS);
        float l = in[i], r = in[i];
        p (l, r);
        o.l[i] = l; o.r[i] = r;
    }
    return o;
}

int main (int argc, char** argv)
{
    using namespace kfx;
    const std::string d = argc > 1 ? argv[1] : ".";
    auto W = [&] (const char* name, const Stereo& s) { writeWav (d + "/" + name + ".wav", s); };
    const auto dr = drums (8.0), st = stabs (8.0), pl = plucks (8.0), stL = stabs (16.0), plL = plucks (14.0);
    const auto stXL = stabs (24.0);
    const double beat = 0.5; // 120 BPM

    // ---- kaiut (kuivat vertailut: rv00_kuiva_rummut, rv01_kuiva_soinnut)
    { auto s = std::make_shared<Sali>(); s->prepare (FS); s->set (0.6, 2.5, 0.6, 0.75, 0.3, 1.2, 0.35, 0.35);
      W ("pk01_sali_soinnut", run (st, [s] (float& l, float& r) { s->process (l, r); })); }
    { auto s = std::make_shared<Sali>(); s->prepare (FS); s->set (1.0, 12.0, 0.45, 0.9, 0.6, 1.6, 0.2, 0.5);
      W ("pk02_sali_iso_pitka", run (stL, [s] (float& l, float& r) { s->process (l, r); })); }
    { auto s = std::make_shared<Levy>(); s->prepare (FS); s->set (0.5, 0.55, 0.25, 0.9, 0.8, 0.35, 0.3);
      W ("pk03_levy_rummut", run (dr, [s] (float& l, float& r) { s->process (l, r); })); }
    { auto s = std::make_shared<Levy>(); s->prepare (FS); s->set (0.8, 0.85, 0.4, 0.8, 0.8, 0.5, 0.4);
      W ("pk04_levy_soinnut", run (st, [s] (float& l, float& r) { s->process (l, r); })); }
    { auto s = std::make_shared<Huone>(); s->prepare (FS); s->set (0.3, 0.5, 0.4, 0.35, 0.3, 0.6, 0.4);
      W ("pk05_huone_pieni_rummut", run (dr, [s] (float& l, float& r) { s->process (l, r); })); }
    { auto s = std::make_shared<Huone>(); s->prepare (FS); s->set (0.9, 1.4, 0.15, 0.5, 0.8, 0.8, 0.45);
      W ("pk06_huone_iso_kova_rummut", run (dr, [s] (float& l, float& r) { s->process (l, r); })); }
    { auto s = std::make_shared<Jousi>(); s->prepare (FS); s->set (0.5, 2.5, 0.5, 0.7, 0.5, 0.5, 3, 0.4);
      W ("pk07_jousi_rummut", run (dr, [s] (float& l, float& r) { s->process (l, r); })); }
    { auto s = std::make_shared<Jousi>(); s->prepare (FS); s->set (0.6, 3.0, 0.6, 1.0, 0.8, 0.3, 2, 0.45);
      W ("pk08_jousi_tippa_melodia", run (pl, [s] (float& l, float& r) { s->process (l, r); })); }
    { auto s = std::make_shared<MustaAukko>(); s->prepare (FS); s->set (0.8, 0.85, 0.5, 0.25, 0.45, 0.6, 0.0, 0.55);
      W ("pk09_musta_aukko_soinnut", run (stXL, [s] (float& l, float& r) { s->process (l, r); })); }
    { auto s = std::make_shared<MustaAukko>(); s->prepare (FS); s->set (1.0, 1.0, 0.7, 0.15, 0.4, 0.8, 0.6, 0.6);
      W ("pk10_musta_aukko_ikuinen_takaisinkytkenta", run (stXL, [s] (float& l, float& r) { s->process (l, r); })); }

    // ---- delayt (kuivat vertailut: dl00–dl02)
    { auto s = std::make_shared<Perusviive>(); s->prepare (FS); s->set (0.75 * beat, 1.0, 0.45, 0.35); s->setFilters (120, 6000); s->setMode (1); s->setWarmth (0.3);
      W ("pk20_perus_pingpong_melodia", run (pl, [s] (float& l, float& r) { s->process (l, r); })); }
    { auto s = std::make_shared<Perusviive>(); s->prepare (FS); s->set (beat, 1.5, 0.6, 0.4); s->setFilters (300, 3000); s->setMod (0.3, 0.5); s->setWarmth (0.6);
      W ("pk21_perus_dub_soinnut", run (st, [s] (float& l, float& r) { s->process (l, r); },
                                        [s] (double t) { if (t > 3.0 && t < 3.1) s->set (0.25, 1.5, 0.6, 0.4); })); }
    { auto s = std::make_shared<Diffuusioviive>(); s->prepare (FS); s->set (0.75 * beat, 0.7, 0.75, 0.45); s->setDiffuser (0.5, 0.4); s->setTone (0.6);
      W ("pk22_diffuusio_melodia", run (plL, [s] (float& l, float& r) { s->process (l, r); })); }
    { auto s = std::make_shared<Diffuusioviive>(); s->prepare (FS); s->set (beat, 0.8, 1.0, 0.5); s->setDiffuser (0.9, 0.6); s->setPingPong (true);
      W ("pk23_diffuusio_pilvi_rummut", run (dr, [s] (float& l, float& r) { s->process (l, r); })); }
    { auto s = std::make_shared<Aikakone>(); s->prepare (FS); s->setTime (2 * beat); s->setFeedback (0.35);
      const double lv[8] = { 0.8, 0, 0.6, 0, 0.45, 0, 0.3, 0.2 }, bl[8] = { -0.6, 0.6, 0.6, -0.6, -0.6, 0.6, 0.6, 0 };
      for (int i = 0; i < 8; ++i) s->setTap (i, lv[i], bl[i]);
      s->setDry (1.0, 0.0);
      W ("pk24_aikakone_hanat_rummut", run (dr, [s] (float& l, float& r) { s->process (l, r); })); }
    { auto s = std::make_shared<Aikakone>(); s->prepare (FS); s->setTime (2 * beat); s->setFeedback (0.5); s->setDry (1.0, 0.0);
      for (int i = 0; i < 8; ++i) s->setTap (i, 0.5, (i & 1) ? 0.8 : -0.8);
      W ("pk25_aikakone_spread_liuku", run (dr, [s] (float& l, float& r) { s->process (l, r); },
                                            [s] (double t) { s->setSpread (std::clamp (-1.0 + t / 3.0, -1.0, 1.0)); })); }
    { auto s = std::make_shared<Aikakone>(); s->prepare (FS); s->setTime (beat); s->setFeedback (1.1); s->setFeedbackSource (1); s->setDry (1.0, 0.0);
      for (int i = 0; i < 8; ++i) s->setTap (i, i == 7 ? 0.7 : 0.0, 0.0);
      s->setFilters (150, 5000, 0.4, 0);
      W ("pk26_aikakone_kaaos_blur", run (st, [s] (float& l, float& r) { s->process (l, r); })); }
    { auto s = std::make_shared<Ilmakeha>(); s->prepare (FS); s->setSize (0.75 * beat); s->setDense (0.0); s->setRegen (0.45); s->setStructure (0); s->setMix (0.45);
      W ("pk27_ilmakeha_kaiut_melodia", run (pl, [s] (float& l, float& r) { s->process (l, r); })); }
    { auto s = std::make_shared<Ilmakeha>(); s->prepare (FS); s->setSize (beat); s->setDense (0.0); s->setRegen (0.5); s->setStructure (1); s->setMix (0.5);
      W ("pk28_ilmakeha_dense_liuku", run (stL, [s] (float& l, float& r) { s->process (l, r); },
                                           [s] (double t) { s->setDense (std::min (1.0, t / 10.0)); })); }
    { auto s = std::make_shared<Ilmakeha>(); s->prepare (FS); s->setSize (0.5 * beat); s->setDense (0.4); s->setRegen (0.7); s->setMode (1); s->setTone (-0.35); s->setMix (0.5);
      W ("pk29_ilmakeha_dst_kasvaa", run (dr, [s] (float& l, float& r) { s->process (l, r); })); }
    { auto s = std::make_shared<Ilmakeha>(); s->prepare (FS); s->setSize (beat); s->setDense (0.8); s->setRegen (0.6); s->setMode (2); s->setLfo (0.3, 0.3); s->setMix (0.5);
      W ("pk30_ilmakeha_shm_soinnut", run (stL, [s] (float& l, float& r) { s->process (l, r); })); }
    { auto s = std::make_shared<Ilmakeha>(); s->prepare (FS); s->setSize (0.5 * beat); s->setDense (0.6); s->setRegen (0.95); s->setStructure (2); s->setLfo (2.0, -0.4); s->setMix (0.55);
      W ("pk31_ilmakeha_duckaus_rummut", run (dr, [s] (float& l, float& r) { s->process (l, r); })); }
    return 0;
}
