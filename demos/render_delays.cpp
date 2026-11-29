// Delayden ääninäytteet (samples/dl*.mp3 tehdään näistä 48 kHz 16-bit stereo -WAVeista).
// Build: g++ -std=c++17 -O2 -I../include render_delays.cpp -o render_delays
// Run:   ./render_delays <output-dir>
// MP3:   for f in *.wav; do ffmpeg -y -loglevel error -i "$f" -b:a 160k "${f%.wav}.mp3"; done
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
    static const double bpm = 120;
    const auto dr = drums (10.0), st = stabs (10.0), pl = plucks (10.0), plL = plucks (14.0), drL = drums (14.0);
    auto dry = [] (const std::vector<float>& x) { Stereo s; s.l = x; s.r = x; return s; };
    W ("dl00_kuiva_rummut", dry (dr));
    W ("dl01_kuiva_soinnut", dry (st));
    W ("dl02_kuiva_melodia", dry (pl));

    // Luotain
    { auto lu = std::make_shared<Luotain>(); lu->prepare (FS); lu->setTime (Luotain::resolutionSeconds (bpm, 8)); lu->setSensors (0.6); lu->setDispersal (0.35);
      lu->setFeedback (0.55); lu->setFeedbackMode (Luotain::PingPong); lu->setMix (0.45);
      W ("dl10_luotain_pingpong_sensors", run (pl, [lu] (float& l, float& r) { lu->process (l, r); })); }
    { auto lu = std::make_shared<Luotain>(); lu->prepare (FS); lu->setTime (Luotain::resolutionSeconds (bpm, 5)); lu->setFeedback (0.75); lu->setDelayMode (Luotain::Shimmer); lu->setFeedbackMode (Luotain::PingPong);
      lu->setChroma (Luotain::Absorptio, 0.25); lu->setMix (0.5);
      W ("dl11_luotain_shimmer", run (plL, [lu] (float& l, float& r) { lu->process (l, r); })); }
    { auto lu = std::make_shared<Luotain>(); lu->prepare (FS); lu->setTime (Luotain::resolutionSeconds (bpm, 9)); lu->setSensors (1.0); lu->setDispersal (0.2); lu->setReversal (0.5);
      lu->setFeedback (0.6); lu->setFeedbackMode (Luotain::Adrift); lu->setMix (0.5);
      W ("dl12_luotain_adrift_reversal", run (pl, [lu] (float& l, float& r) { lu->process (l, r); })); }
    { auto lu = std::make_shared<Luotain>(); lu->prepare (FS); lu->setTime (Luotain::resolutionSeconds (bpm, 9)); lu->setFeedback (0.85); lu->setDelayMode (Luotain::Doppler);
      lu->setChroma (Luotain::Taittuminen, 0.6); lu->setMix (0.5);
      W ("dl13_luotain_doppler_murska", run (pl, [lu] (float& l, float& r) { lu->process (l, r); },
          [lu] (double t) { lu->setTime (Luotain::resolutionSeconds (bpm, t < 3 ? 9 : t < 5 ? 12 : 8)); })); }
    { auto lu = std::make_shared<Luotain>(); lu->prepare (FS); lu->setTime (Luotain::resolutionSeconds (bpm, 6)); lu->setFeedback (0.3); lu->setMix (0.8);
      W ("dl14_luotain_freeze_beatrepeat", run (drL, [lu] (float& l, float& r) { lu->process (l, r); },
          [lu] (double t) { lu->setFreeze (t > 2.0 && t < 9.0); lu->setTime (Luotain::resolutionSeconds (bpm, t < 4 ? 6 : t < 6 ? 12 : t < 7.5 ? 14 : 9)); })); }
    { auto lu = std::make_shared<Luotain>(); lu->prepare (FS); lu->setTime (Luotain::resolutionSeconds (bpm, 12)); lu->setSensors (0.4); lu->setDispersal (0.6);
      lu->setFeedback (0.7); lu->setFeedbackMode (Luotain::Cascade); lu->setChroma (Luotain::Toimintahairio, 0.5); lu->setMix (0.5);
      W ("dl15_luotain_cascade_taittaja", run (dr, [lu] (float& l, float& r) { lu->process (l, r); })); }

    // Spektriviive
    { auto s = std::make_shared<Spektriviive>(); s->prepare (FS); s->set (0.25, 0.6, 0.5); s->setTilt (0.8);
      W ("dl20_spektri_diskantit_myohassa", run (dr, [s] (float& l, float& r) { s->process (l, r); })); }
    { auto s = std::make_shared<Spektriviive>(); s->prepare (FS); s->set (0.3, 0.75, 0.5); s->setScatter (0.8); s->setShift (7);
      W ("dl21_spektri_hajonta_kvinttispiraali", run (pl, [s] (float& l, float& r) { s->process (l, r); })); }
    { auto s = std::make_shared<Spektriviive>(); s->prepare (FS); s->set (0.375, 0.5, 0.55);
      W ("dl22_spektri_jaatyminen", run (st, [s] (float& l, float& r) { s->process (l, r); }, [s] (double t) { s->setFreeze (t > 1.6 && t < 7.0); })); }

    // Rakeviive
    { auto g = std::make_shared<Rakeviive>(); g->prepare (FS); g->set (0.375, 0.12, 18, 0.45, 0.5); g->setPitch (0, 12, true); g->setSpray (0.3); g->setWidth (0.8);
      W ("dl30_rake_oktaavipilvi", run (pl, [g] (float& l, float& r) { g->process (l, r); })); }
    { auto g = std::make_shared<Rakeviive>(); g->prepare (FS); g->set (0.5, 0.2, 25, 0.5, 0.55); g->setReverse (0.8); g->setSpray (0.5); g->setPitch (-12, 0.3);
      W ("dl31_rake_takaperin_alas", run (st, [g] (float& l, float& r) { g->process (l, r); })); }
    { auto g = std::make_shared<Rakeviive>(); g->prepare (FS); g->set (0.25, 0.06, 60, 0.3, 0.6); g->setSpray (0.8); g->setPitch (0, 2);
      W ("dl32_rake_jaatyva_pilvi", run (drL, [g] (float& l, float& r) { g->process (l, r); }, [g] (double t) { g->setFreeze (t > 2.5 && t < 11.0); })); }

    // Kasetti
    { auto k = std::make_shared<Kasetti>(); k->prepare (FS); k->set (0.375, 0.6, 0.45); k->setTape (0.3, 0.3, 0.3, 0.2, 0.3, 0.05);
      W ("dl40_kasetti_perus", run (pl, [k] (float& l, float& r) { k->process (l, r); })); }
    { auto k = std::make_shared<Kasetti>(); k->prepare (FS); k->set (0.3, 0.8, 0.5); k->setTape (0.9, 0.7, 0.85, 0.6, 0.6, 0.5);
      W ("dl41_kasetti_kulunut", run (st, [k] (float& l, float& r) { k->process (l, r); })); }
    { auto k = std::make_shared<Kasetti>(); k->prepare (FS); k->set (0.45, 1.02, 0.5); k->setTape (0.4, 0.4, 0.4, 0.3, 0.6, 0.05); k->setHeads (7);
      W ("dl42_kasetti_kolme_paata_itseoskillointi", run (dr, [k] (float& l, float& r) { k->process (l, r); })); }

    // Bbd
    { auto b = std::make_shared<Bbd>(); b->prepare (FS); b->setStages (2); b->set (0.3, 0.6, 0.45); b->setMod (0.25, 0.5);
      W ("dl50_bbd_lammin", run (pl, [b] (float& l, float& r) { b->process (l, r); })); }
    { auto b = std::make_shared<Bbd>(); b->prepare (FS); b->setStages (3); b->set (0.6, 0.65, 0.5); b->setAntiAlias (0.0); b->setColor (0.6, 1.0);
      W ("dl51_bbd_laskostuva", run (pl, [b] (float& l, float& r) { b->process (l, r); })); }
    { auto b = std::make_shared<Bbd>(); b->prepare (FS); b->setStages (1); b->set (0.15, 0.7, 0.5); b->setAntiAlias (0.3);
      W ("dl52_bbd_aikaliuku", run (st, [b] (float& l, float& r) { b->process (l, r); }, [b] (double t) { b->set (0.02 + 0.45 * (0.5 - 0.5 * std::cos (t * 0.9)), 0.7, 0.5); })); }

    // Digiviive
    { auto g = std::make_shared<Digiviive>(); g->prepare (FS); g->set (0.375, 0.55, 0.45); g->setRate (12000); g->setBits (12); g->setAlias (0.0);
      W ("dl60_digi_siisti_12k", run (pl, [g] (float& l, float& r) { g->process (l, r); })); }
    { auto g = std::make_shared<Digiviive>(); g->prepare (FS); g->set (0.375, 0.55, 0.45); g->setRate (6000); g->setBits (8); g->setAlias (1.0);
      W ("dl61_digi_aliasoiva_6k", run (pl, [g] (float& l, float& r) { g->process (l, r); })); }
    { auto g = std::make_shared<Digiviive>(); g->prepare (FS); g->set (0.375, 0.6, 0.5); g->setRate (8000); g->setBits (10); g->setAlias (1.0);
      W ("dl62_digi_aliasointi_liuku", run (st, [g] (float& l, float& r) { g->process (l, r); }, [g] (double t) { g->setRate (2500 + 14000 * (0.5 + 0.5 * std::sin (t * 0.8))); })); }
    { auto g = std::make_shared<Digiviive>(); g->prepare (FS); g->set (0.25, 0.6, 0.5); g->setRate (16000); g->setBits (8); g->setMuLaw (true); g->setAlias (0.6); g->setErrors (0.7, 0.4);
      W ("dl63_digi_glitch", run (dr, [g] (float& l, float& r) { g->process (l, r); })); }

    // Sointuviive
    { auto s = std::make_shared<Sointuviive>(); s->prepare (FS); s->setNotes ((1u << 9) | (1u << 0) | (1u << 4)); s->set (0.375, 0.85, 0.85, 0.5); s->setWidth (20);
      W ("dl70_sointu_rummut_amolliin", run (dr, [s] (float& l, float& r) { s->process (l, r); })); }
    { auto s = std::make_shared<Sointuviive>(); s->prepare (FS); s->setNotes ((1u << 2) | (1u << 5) | (1u << 9) | (1u << 0)); s->set (0.5, 0.7, 0.9, 0.55);
      W ("dl71_sointu_jaatyva", run (drL, [s] (float& l, float& r) { s->process (l, r); }, [s] (double t) { s->setFreeze (t > 3.5 && t < 11.0); })); }

    // Parviviive
    { auto p = std::make_shared<Parviviive>(); p->prepare (FS); p->set (1.0, 10, 0.3, 0.5); p->setTexture (0); p->setCurve (0.8); p->setWidth (0.7);
      W ("dl80_parvi_pomppiva_pallo", run (dr, [p] (float& l, float& r) { p->process (l, r); })); }
    { auto p = std::make_shared<Parviviive>(); p->prepare (FS); p->set (1.5, 24, 0.35, 0.5); p->setTexture (6); p->setSwarm (0.6, 0.5); p->setWidth (1.0); p->setScatter (0.5);
      W ("dl81_parvi_surina", run (pl, [p] (float& l, float& r) { p->process (l, r); })); }
    return 0;
}
