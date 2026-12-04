// Sadekoneen ja Tulivuoren ääninäytteet (samples/sk*.mp3 ja tv*.mp3, 48 kHz 16-bit stereo -WAVeista).
// Build: g++ -std=c++17 -O2 -I../include render_sadekone.cpp -o render_sadekone
// Run:   ./render_sadekone <output-dir>
// MP3:   for f in *.wav; do ffmpeg -y -loglevel error -i "$f" -b:a 160k "${f%.wav}.mp3"; done
#include "Delays.h"
#include "Resonators.h"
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

int main (int argc, char** argv)
{
    using namespace kfx;
    const std::string d = argc > 1 ? argv[1] : ".";
    auto W = [&] (const char* name, const Stereo& s) { writeWav (d + "/" + name + ".wav", s); };
    const double bpm = 120, bar = 4 * 60.0 / bpm;

    // ---- Sadekone
    {   // 1: pisarat. Näppäilymelodia, Pisarat-kuvio, BP-suotimet tummasta kirkkaaseen, satunnaisuus
        auto s = std::make_shared<Sadekone>(); s->prepare (FS, 10.0);
        s->setTime (2 * bar); s->setTaps (14); s->setPattern (7); s->setLevels (-0.5); s->setSpread (0.9);
        s->setFilter (2, 1400, 0.75, 0.8); s->setPitch (0, 0); s->setRandom (0.35, 4); s->setFeedback (0.35, 0.2, 0);
        s->setMix (0.6); s->reset();
        W ("sk01_sadekone_pisarat", run (plucks (16.0), [s] (float& l, float& r) { s->process (l, r); }));
    }
    {   // 2: arpeggio. Soinnut, Kiihtyvä 16 hanaa, sävelkaari +12, feedback +7 spiraali
        auto s = std::make_shared<Sadekone>(); s->prepare (FS, 10.0);
        s->setTime (bar * 1.5); s->setTaps (16); s->setPattern (1); s->setLevels (-0.3); s->setSpread (0.8);
        s->setFilter (1, 5000, 0.3, 0.4); s->setPitch (0, 12, 0.09); s->setRandom (0.1, 2); s->setFeedback (0.55, -0.25, 7);
        s->setMix (0.65); s->reset();
        W ("sk02_sadekone_arpeggio", run (stabs (18.0), [s] (float& l, float& r) { s->process (l, r); }));
    }
    {   // 3: kampa. Rumpukomppi, 3-3-2-kuvio, rinnakkainen Fibonacci-kampa, jonka sävel vaihtuu kuin MIDIstä
        loopDrums = true;
        auto dr = drums (16.0);
        loopDrums = false;
        auto s = std::make_shared<Sadekone>(); s->prepare (FS, 10.0);
        s->setTime (bar); s->setTaps (6); s->setPattern (5); s->setLevels (-0.4); s->setSpread (0.7);
        s->setFilter (3, 900, 0.5, 0.6); s->setPitch (0, -12, 0.06); s->setRandom (0.0, 1); s->setFeedback (0.3, 0.0, 0);
        s->setComb (1, 110, 0.97, 0.35, 5, 1, 1.1); s->setCombFollow (true); s->setMix (0.55); s->reset();
        const int mel[8] = { 45, 45, 48, 52, 50, 48, 43, 47 };
        W ("sk03_sadekone_kampa", run (dr, [s] (float& l, float& r) { s->process (l, r); },
            [s, &mel, bar] (double t) { s->noteOn (mel[(int) (t / (bar / 2)) % 8]); }));
    }
    {   // 4: jäätyvä sade. Soinnut sarjassa olevan kamman läpi, Satunnainen-kuvio, sävel −5 ja kaari +10
        auto s = std::make_shared<Sadekone>(); s->prepare (FS, 10.0);
        s->setTime (2.6); s->setTaps (12); s->setPattern (6); s->setLevels (0.3); s->setSpread (1.0);
        s->setFilter (2, 2500, 0.9, -0.6); s->setPitch (-5, 10, 0.12); s->setRandom (0.5, 11); s->setFeedback (0.7, -0.4, 0);
        s->setComb (2, 220, 0.9, 0.6, 3, 0, 0.6); s->setMix (0.75); s->reset();
        W ("sk04_sadekone_jaatyva", run (stabs (20.0), [s] (float& l, float& r) { s->process (l, r); },
            [s] (double t) { s->setFreeze (t > 5.0 && t < 12.0); }));
    }

    // ---- Tulivuori
    {   // 1: vokaalit. Saha-drooni, makro a → e → i → o → u ja takaisin
        auto v = std::make_shared<Tulivuori>(); v->prepare (FS); v->loadBank (1); v->setSpread (0.5); v->setDrive (0.2); v->setMix (1.0);
        W ("tv01_tulivuori_vokaalit", run (drone (16.0), [v] (float& l, float& r) { v->process (l, r); },
            [v] (double t) { v->setMacro (0.5 - 0.5 * std::cos (2 * PI * t / 8.0)); }));
    }
    {   // 2: laava. Rumpukomppi, makro nousee hitaasti 0 → 1, drive
        loopDrums = true;
        auto dr = drums (16.0);
        loopDrums = false;
        auto v = std::make_shared<Tulivuori>(); v->prepare (FS); v->loadBank (0); v->setSpread (0.6); v->setDrive (0.6); v->setMix (0.85);
        W ("tv02_tulivuori_laava", run (dr, [v] (float& l, float& r) { v->process (l, r); },
            [v] (double t) { v->setMacro (std::min (1.0, t / 13.0)); }));
    }
    {   // 3: kellot askeltilassa. Klikit herättävät, jokainen isku siirtää seuraavaan tilaan
        std::vector<double> times;
        auto in = clicks (14.0, 0.375, times);
        auto v = std::make_shared<Tulivuori>(); v->prepare (FS); v->loadBank (2); v->setStepMode (true); v->setGlide (0.004);
        v->setSpread (0.7); v->setMix (1.0);
        auto next = std::make_shared<size_t> (0);
        W ("tv03_tulivuori_kellot", run (in, [v] (float& l, float& r) { v->process (l, r); },
            [v, next, &times] (double t) { while (*next < times.size() && times[*next] <= t + 0.0005) { v->advance(); ++*next; } }));
    }
    {   // 4: sointuresonaattori. Kohinapulssit soivat Am–F–C–G, makro liukuu
        std::vector<float> x ((size_t) (16.0 * FS), 0.0f);
        std::mt19937 g (5); std::uniform_real_distribution<float> U (-1, 1);
        for (size_t i = 0; i < x.size() - (size_t) (1.5 * FS); ++i) { const double t = i / FS; x[i] = (float) (U (g) * 0.5 * (0.3 + 0.7 * std::exp (-std::fmod (t, 0.25) / 0.03))); }
        auto v = std::make_shared<Tulivuori>(); v->prepare (FS); v->loadBank (3); v->setGlide (0.25); v->setSpread (0.4); v->setMix (1.0);
        W ("tv04_tulivuori_sointu", run (x, [v] (float& l, float& r) { v->process (l, r); },
            [v] (double t) { v->setMacro (std::fmod (t / 12.0, 1.0)); }));
    }
    return 0;
}
