// Radioefektien ääninäytteet (samples/rx*.mp3 tehdään näistä 48 kHz 16-bit stereo -WAVeista).
// Build: g++ -std=c++17 -O2 -I../include render_radiofx.cpp -o render_radiofx
// Run:   ./render_radiofx <output-dir>
// MP3:   for f in *.wav; do ffmpeg -y -loglevel error -i "$f" -b:a 160k "${f%.wav}.mp3"; done
#include "RadioFx.h"
#include <cstdint>
#include <cstdio>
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

// Testisignaali: hidas avaruusdrone (kaksi huojuvaa sahaa) + harvat "telemetria"-piippaukset.
static double source (int i)
{
    const double t = i / FS;
    double d = 0;
    for (double f : { 110.0, 110.7 * 1.5 })
    {
        const double ph = f * t + 0.3 * std::sin (2 * PI * 0.2 * t);
        d += 0.15 * (2.0 * (ph - std::floor (ph)) - 1.0);
    }
    const double beat = std::fmod (t, 1.0);
    const double blip = beat < 0.08 ? std::sin (2 * PI * 1320.0 * t) * (1.0 - beat / 0.08) * 0.5 : 0.0;
    return d + blip;
}

int main (int argc, char** argv)
{
    const std::string dir = argc > 1 ? std::string (argv[1]) + "/" : "";
    struct Demo { const char* file; int type; double mix, a, b; };
    const Demo demos[] {
        { "rx00_dry",      kfx::rxOff,      0.0, 0.5, 0.5 },
        { "rx01_eme",      kfx::rxEme,      0.6, 0.5, 0.6 },
        { "rx02_whistler", kfx::rxWhistler, 0.8, 0.8, 0.6 },
        { "rx03_ssb",      kfx::rxSsb,      1.0, 0.62, 0.6 },
        { "rx04_agc",      kfx::rxAgc,      1.0, 0.7, 0.6 },
        { "rx05_link",     kfx::rxLink,     1.0, 0.3, 0.8 },
        { "rx06_sferics",  kfx::rxSferics,  1.0, 0.5, 0.4 },
        { "rx07_jammer",   kfx::rxJammer,   0.6, 0.4, 0.5 },
        { "rx08_dfs",      kfx::rxDfs,      1.0, 0.45, 0.4 },
        { "rx09_demux",    kfx::rxDemux,    1.0, 0.5, 0.6 },
    };
    for (const auto& d : demos)
    {
        kfx::RxSlot slot; slot.prepare (FS); slot.set (d.type, d.mix, d.a, d.b);
        Stereo out;
        const int n = (int) (8.0 * FS);
        kfx::RxContext c;
        for (int i = 0; i < n; ++i)
        {
            // DEMUXin bitit: kolme eri tahtia (kuin logiikkaportit ja rekisteri)
            c.bitA = (i / 6000) % 2; c.bitB = (i / 9000) % 2; c.bitC = (i / 24000) % 2;
            c.drift = std::sin (2 * PI * 0.07 * i / FS);
            double l = source (i), r = source (i + 37);
            slot.process (l, r, c);
            out.l.push_back ((float) l); out.r.push_back ((float) r);
        }
        writeWav (dir + d.file + ".wav", out);
    }
}
