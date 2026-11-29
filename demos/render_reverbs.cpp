// Kaikujen ääninäytteet (samples/rv*.mp3 tehdään näistä 48 kHz 16-bit stereo -WAVeista).
// Build: g++ -std=c++17 -O2 -I../include render_reverbs.cpp -o render_reverbs
// Run:   ./render_reverbs <output-dir>
// MP3:   for f in *.wav; do ffmpeg -y -loglevel error -i "$f" -b:a 160k "${f%.wav}.mp3"; done
#include "Reverbs.h"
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

// Ajaa monon materiaalin stereokaiun läpi; ctl(t) kutsutaan 64 näytteen välein (parametrien liikkeet)
static Stereo run (const std::vector<float>& in, std::function<void (float&, float&)> p,
                   std::function<void (double)> ctl = nullptr)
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
    const auto dr = drums (10.0), st = stabs (10.0), drLong = drums (14.0), stLong = stabs (14.0);
    auto dry = [] (const std::vector<float>& x) { Stereo s; s.l = x; s.r = x; return s; };
    W ("rv00_kuiva_rummut", dry (dr));
    W ("rv01_kuiva_soinnut", dry (st));

    // Toisaalla
    { auto t = std::make_shared<Toisaalla>(); t->prepare (FS); t->set (0.0, 0.45, 0.5, 0, 0.2, 0.8, 0.5);
      W ("rv10_toisaalla_huone", run (st, [t] (float& l, float& r) { t->process (l, r); })); }
    { auto t = std::make_shared<Toisaalla>(); t->prepare (FS); t->set (0.65, 0.55, 0.5, 0, 0.3, 0.8, 0.6);
      W ("rv11_toisaalla_resonoiva", run (st, [t] (float& l, float& r) { t->process (l, r); })); }
    { auto t = std::make_shared<Toisaalla>(); t->prepare (FS); t->set (1.0, 0.6, 0.55, 0, 0.25, 0.6, 0.8);
      W ("rv12_toisaalla_droone", run (drLong, [t] (float& l, float& r) { t->process (l, r); })); }
    { auto t = std::make_shared<Toisaalla>(); t->prepare (FS);
      W ("rv13_toisaalla_liuku", run (drLong, [t] (float& l, float& r) { t->process (l, r); },
          [t] (double tt) { t->set (std::min (1.0, tt / 10.0), 0.6, 0.5 + 0.2 * std::sin (tt * 0.5), 0, 0.3, 0.7, 0.7); })); }
    { auto t = std::make_shared<Toisaalla>(); t->prepare (FS); t->set (0.78, 0.6, 0.6, 12, 0.5, 0.7, 0.7);
      W ("rv14_toisaalla_oktaavispiraali", run (st, [t] (float& l, float& r) { t->process (l, r); })); }

    // Luola
    { auto lu = std::make_shared<Luola>(); lu->prepare (FS); lu->setDevices (Luola::Artefakti, -1); lu->set (0.5, 0.45, 0.6, 0.6, 0.45); lu->setMods (0.3, 0.4, 1.0, 0.3);
      W ("rv20_luola_artefakti", run (dr, [lu] (float& l, float& r) { lu->process (l, r); })); }
    { auto lu = std::make_shared<Luola>(); lu->prepare (FS); lu->setDevices (Luola::Peili, -1); lu->set (0.6, 0.6, 0.7, 0.7, 0.5); lu->setMods (0.2, 0.3, 0.5, 0.5);
      W ("rv21_luola_peili", run (st, [lu] (float& l, float& r) { lu->process (l, r); })); }
    { auto lu = std::make_shared<Luola>(); lu->prepare (FS); lu->setDevices (Luola::Repeama, Luola::Parvi); lu->set (0.7, 0.65, 0.6, 0.7, 0.55); lu->setMods (0.15, 0.6, 2.0, 0.6);
      lu->setSlot (1, 0.7, 1.4);
      W ("rv22_luola_repeama_parvi", run (st, [lu] (float& l, float& r) { lu->process (l, r); })); }
    { auto lu = std::make_shared<Luola>(); lu->prepare (FS); lu->setDevices (Luola::Kaskadi, -1); lu->set (0.45, 0.5, 0.55, 0.45, 0.45); lu->setMods (0.5, 0.3, 1.0, 0.3);
      W ("rv23_luola_kaskadi", run (dr, [lu] (float& l, float& r) { lu->process (l, r); })); }

    // Spektrikaiku
    { auto s = std::make_shared<Spektrikaiku>(); s->prepare (FS); s->set (2.5, 20, 0.0, 0.8, 0.45);
      W ("rv30_spektri_hall", run (st, [s] (float& l, float& r) { s->process (l, r); })); }
    { auto s = std::make_shared<Spektrikaiku>(); s->prepare (FS); s->set (5.0, 30, 0.2, 0.9, 0.55); s->setShimmer (0.6, 12); s->setSmooth (0.6); s->setBlur (0.3);
      W ("rv31_spektri_shimmer", run (st, [s] (float& l, float& r) { s->process (l, r); })); }
    { auto s = std::make_shared<Spektrikaiku>(); s->prepare (FS); s->set (2.0, 10, 0.0, 0.9, 0.5); s->setDecayMap (0.2, 1.0, 4.0); s->setWidthMap (0.0, 0.7, 1.0);
      W ("rv32_spektri_kartta_korkeat_soivat", run (dr, [s] (float& l, float& r) { s->process (l, r); })); }
    { auto s = std::make_shared<Spektrikaiku>(); s->prepare (FS); s->set (3.0, 0, 0.3, 1.0, 0.6); s->setResonance (0.8); s->setSmooth (0.9);
      W ("rv33_spektri_jaatyva_resonanssi", run (st, [s] (float& l, float& r) { s->process (l, r); },
          [s] (double tt) { s->setFreeze (tt > 2.2 && tt < 7.0); })); }

    // Meri
    const char* meri[3] = { "rv40_meri_syvyys", "rv41_meri_vaahto", "rv42_meri_vuorovesi" };
    for (int m = 0; m < 3; ++m)
    { auto me = std::make_shared<Meri>(); me->prepare (FS); me->set (0.65, 0.65, 0.55, 20, 0.5); me->setMacro (m, 0.8);
      W (meri[m], run (m == 1 ? dr : st, [me] (float& l, float& r) { me->process (l, r); })); }

    // Viritetty: rummut sointuun (A-molli: A C E)
    { auto v = std::make_shared<Viritetty>(); v->prepare (FS); v->setNotes ((1u << 9) | (1u << 0) | (1u << 4)); v->set (0.55, 0.6, 0.6, 1.0, 12, 0.6);
      W ("rv50_viritetty_temper_plus", run (dr, [v] (float& l, float& r) { v->process (l, r); })); }
    { auto v = std::make_shared<Viritetty>(); v->prepare (FS); v->setNotes ((1u << 9) | (1u << 0) | (1u << 4)); v->set (0.55, 0.6, 0.6, -1.0, 60, 0.6);
      W ("rv51_viritetty_temper_miinus", run (st, [v] (float& l, float& r) { v->process (l, r); })); }

    // Valo
    { auto v = std::make_shared<Valo>(); v->prepare (FS); v->set (0.55, 0.55, 0.5, 15, 0.45); v->setVintage (0.5); v->setChaos (0.3);
      W ("rv60_valo_perus", run (st, [v] (float& l, float& r) { v->process (l, r); })); }
    { auto v = std::make_shared<Valo>(); v->prepare (FS); v->set (0.6, 0.65, 0.5, 15, 0.5); v->setChaos (0.9); v->setAutopilot (0.8);
      W ("rv61_valo_autopilotti", run (stLong, [v] (float& l, float& r) { v->process (l, r); })); }
    { auto v = std::make_shared<Valo>(); v->prepare (FS); v->set (0.55, 0.6, 0.5, 0, 0.55); v->setIllusion (0.6);
      W ("rv62_valo_illuusio", run (dr, [v] (float& l, float& r) { v->process (l, r); })); }
    { auto v = std::make_shared<Valo>(); v->prepare (FS); v->set (0.5, 0.55, 0.5, 15, 0.5); double ax, ay; Valo::anomalyPos (2, ax, ay); v->setMap (ax, ay); v->setVintage (0.8);
      W ("rv63_valo_anomalia_kipina", run (st, [v] (float& l, float& r) { v->process (l, r); })); }

    // Parvikaiku
    { auto p = std::make_shared<Parvikaiku>(); p->prepare (FS, 60); p->set (2.0, Parvikaiku::Pulssi, 0.6, 0.2, 0.6, 0.5);
      W ("rv70_parvi_pulssi", run (st, [p] (float& l, float& r) { p->process (l, r); })); }
    { auto p = std::make_shared<Parvikaiku>(); p->prepare (FS, 60); p->set (0.35, Parvikaiku::Portti, 0.7, 0.0, 0.8, 0.45);
      W ("rv71_parvi_portti_rummut", run (dr, [p] (float& l, float& r) { p->process (l, r); })); }
    { auto p = std::make_shared<Parvikaiku>(); p->prepare (FS, 60); p->set (3.0, Parvikaiku::Turpoaminen, 0.6, 0.4, 0.6, 0.55);
      W ("rv72_parvi_turpoaminen", run (st, [p] (float& l, float& r) { p->process (l, r); })); }
    { auto p = std::make_shared<Parvikaiku>(); p->prepare (FS, 60); p->set (9.0, Parvikaiku::Sirpaleet, 0.5, 0.5, 0.2, 0.55);
      W ("rv73_parvi_sirpaleet_pitka", run (drLong, [p] (float& l, float& r) { p->process (l, r); })); }
    return 0;
}
