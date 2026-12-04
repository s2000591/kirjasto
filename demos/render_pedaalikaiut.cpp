// Pedaalikaikujen ääninäytteet (samples/pk*.mp3, 48 kHz 16-bit stereo -WAVeista).
// Build: g++ -std=c++17 -O2 -I../include render_pedaalikaiut.cpp -o render_pedaalikaiut
// Run:   ./render_pedaalikaiut <output-dir>
// MP3:   for f in *.wav; do ffmpeg -y -loglevel error -i "$f" -b:a 160k "${f%.wav}.mp3"; done
#include "Pedaalikaiut.h"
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
static bool loopDrums = false;
static std::vector<float> drums (double seconds)
{
    std::vector<float> x ((size_t) (seconds * FS), 0.0f);
    std::mt19937 g (3); std::uniform_real_distribution<float> U (-1, 1);
    const double step = 60.0 / 120.0 / 4.0;
    const char* pat = "K.h.S.h.K.hKS.hhK.h.S.h.K.hKS.Sh";
    const int steps = loopDrums ? (int) (seconds / step) - 2 : 32;
    for (int s = 0; s < steps; ++s)
    {
        const int i0 = (int) (s * step * FS);
        const char c = pat[s % 32];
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


// Saha-drooni sävelessä (vokaaliresonaattorin herätteeksi), hitaasti vaihtuvat sävelet
static std::vector<float> drone (double seconds)
{
    std::vector<float> x ((size_t) (seconds * FS), 0.0f);
    const int notes[4] = { 45, 45, 48, 43 };
    double ph1 = 0, ph2 = 0;
    for (size_t i = 0; i < x.size(); ++i)
    {
        const double t = i / FS;
        const int n = notes[(int) (t / (seconds / 4)) % 4];
        const double f = 440.0 * std::pow (2.0, (n - 69) / 12.0);
        ph1 += f / FS; ph1 -= std::floor (ph1); ph2 += f * 1.004 / FS; ph2 -= std::floor (ph2);
        const double env = std::min (1.0, t / 0.3) * std::min (1.0, (seconds - t) / 0.5);
        x[i] = (float) (0.2 * (2 * ph1 - 1 + 2 * ph2 - 1) * env);
    }
    return x;
}

// Lyhyitä klikkejä tasaisesti (kellojen herätteeksi); palauttaa myös iskujen ajat
static std::vector<float> clicks (double seconds, double every, std::vector<double>& times)
{
    std::vector<float> x ((size_t) (seconds * FS), 0.0f);
    std::mt19937 g (9); std::uniform_real_distribution<float> U (-1, 1);
    for (double t = 0.05; t < seconds - 2.0; t += every)
    {
        times.push_back (t);
        const size_t i0 = (size_t) (t * FS);
        for (int i = 0; i < 96; ++i) x[i0 + (size_t) i] += (float) (U (g) * std::exp (-i / 20.0) * 0.9);
    }
    return x;
}


// Kitaramaisia sointuja 2 s välein, pitkä vaimeneminen (turpoaman herätteeksi)
static std::vector<float> slowChords (double seconds)
{
    std::vector<float> x ((size_t) (seconds * FS), 0.0f);
    const int ch[6][3] = { { 57, 64, 69 }, { 53, 60, 65 }, { 55, 62, 67 }, { 52, 59, 64 }, { 57, 64, 72 }, { 50, 57, 62 } };
    for (int c = 0; c < 6; ++c)
    {
        const size_t i0 = (size_t) (c * 2.0 * FS);
        double ph[3] {}, lp = 0;
        for (size_t i = 0; i < (size_t) (2.0 * FS) && i0 + i < x.size(); ++i)
        {
            const double t = i / FS;
            double v = 0;
            for (int k = 0; k < 3; ++k) { ph[k] += 440.0 * std::pow (2.0, (ch[c][k] - 69) / 12.0) / FS; ph[k] -= std::floor (ph[k]); v += 2 * ph[k] - 1; }
            lp += 0.15 * (v - lp);
            x[i0 + i] += (float) (0.15 * lp * std::exp (-t / 0.9) * std::min (1.0, t / 0.003));
        }
    }
    return x;
}

int main (int argc, char** argv)
{
    using namespace kfx;
    const std::string d = argc > 1 ? argv[1] : ".";
    auto W = [&] (const char* name, const Stereo& s) { writeWav (d + "/" + name + ".wav", s); };
    loopDrums = true; const auto dr = drums (12.0); loopDrums = false;
    const auto st = stabs (14.0), pl = plucks (14.0), dn = drone (16.0);
    {   auto x = std::make_shared<Turpoama>(); x->prepare (FS); x->set (0.6, 3.5, 0.6, 0.3); x->setSwell (0.9, 0.6, 1.0); x->setMix (1.0);
        W ("pk01_turpoama_soinnut", run (slowChords (14.0), [x] (float& l, float& r) { x->process (l, r); })); }
    {   auto x = std::make_shared<Kukinta>(); x->prepare (FS); x->set (0.7, 4.0, 0.55, 0.4); x->setBloom (0.6, 0.75, 2.0); x->setMix (0.6);
        W ("pk02_kukinta_melodia", run (pl, [x] (float& l, float& r) { x->process (l, r); })); }
    {   auto x = std::make_shared<Kuorokaiku>(); x->prepare (FS); x->set (0.8, 6.0, 0.6, 0.3); x->setChoir (0.2, 0.7, 0.12, 0.9, 0, 0.3); x->setMix (0.7);
        W ("pk03_kuorokaiku_soinnut", run (st, [x] (float& l, float& r) { x->process (l, r); })); }
    {   auto x = std::make_shared<Epalineaarinen>(); x->prepare (FS); x->setShape (0); x->set (0.28, 0.8, 0.7, 0.7, 0.8); x->setMix (0.45);
        auto y = std::make_shared<Epalineaarinen>(); y->prepare (FS); y->setShape (1); y->set (0.45, 0.8, 0.7, 0.6, 0.9); y->setMix (0.55);
        W ("pk04_epalineaarinen_portti_rummut", run (dr, [x] (float& l, float& r) { x->process (l, r); }));
        W ("pk05_epalineaarinen_takaperin_melodia", run (pl, [y] (float& l, float& r) { y->process (l, r); })); }
    {   auto x = std::make_shared<Katedraali>(); x->prepare (FS); x->set (0.85, 8.0, 0.55, 0.3); x->setVector (0.35, 0.8, 0.4); x->setMix (0.65);
        W ("pk06_katedraali_liukuva_soinnut", run (st, [x] (float& l, float& r) { x->process (l, r); }));
        auto y = std::make_shared<Katedraali>(); y->prepare (FS); y->set (0.8, 6.0, 0.6, 0.3); y->setVector (-5, 0.75, 0.2); y->setMix (0.6);
        W ("pk07_katedraali_portaat_melodia", run (pl, [y] (float& l, float& r) { y->process (l, r); })); }
    {   auto x = std::make_shared<TummaTahti>(); x->prepare (FS); x->set (0.9, 9.0, 0.4); x->setPitch (-12, 7); x->setDark (0.45, -0.35, 0.5); x->setMix (0.7);
        W ("pk08_tumma_tahti_drooni", run (dn, [x] (float& l, float& r) { x->process (l, r); })); }
    {   auto x = std::make_shared<Murska>(); x->prepare (FS); x->set (0.6, 3.0, 0.3); x->setMangle (0.75, 2, 0.55, 0.0); x->setMix (0.55);
        W ("pk09_murska_rummut", run (dr, [x] (float& l, float& r) { x->process (l, r); })); }
    return 0;
}
