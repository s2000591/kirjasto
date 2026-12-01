// 909-tyyppisten symbaalien ääninäytteet (samples/hh*.mp3): kdrum::RomCymbal, ei näytteitä.
// Build: g++ -std=c++17 -O2 -I../include render_909.cpp -o render_909
// Run:   ./render_909 <output-dir>
// MP3:   for f in hh*.wav; do ffmpeg -y -loglevel error -i "$f" -b:a 160k "${f%.wav}.mp3"; done
#include "Drums.h"
#include <algorithm>
#include <array>
#include <cmath>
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


using kdrum::RomCymbal;
struct Voice { RomCymbal c; int type; };

// soittaa kuvion: (aika s, tyyppi-indeksi voices-listaan, velocity); avoin hatti kuristetaan suljetulla
static Stereo play (std::vector<Voice*> v, const std::vector<std::array<double, 3>>& hits, double seconds, int chokeOpen = -1, int chokeBy = -1)
{
    Stereo o; const int n = (int) (seconds * FS); o.l.assign ((size_t) n, 0.0f); o.r.assign ((size_t) n, 0.0f);
    size_t h = 0;
    for (int i = 0; i < n; ++i)
    {
        while (h < hits.size() && hits[h][0] * FS <= i)
        {
            const int k = (int) hits[h][1];
            if (k == chokeBy && chokeOpen >= 0) v[(size_t) chokeOpen]->c.choke();
            v[(size_t) k]->c.trigger ((float) hits[h][2]);
            ++h;
        }
        float s = 0; for (auto* x : v) s += x->c.tick();
        o.l[(size_t) i] = s; o.r[(size_t) i] = s;
    }
    return o;
}
static Voice* mk (int type, RomCymbal::Shape sh, double decay = -1, bool lin = false)
{
    auto* v = new Voice; v->type = type; v->c.prepare (FS); v->c.build (sh);
    bool l; double d = RomCymbal::defaultDecay (type, l);
    if (decay > 0) { d = decay; l = lin; }
    v->c.setDecay (d, l); v->c.setHighpass (300); return v;
}

int main (int argc, char** argv)
{
    const std::string d = argc > 1 ? argv[1] : ".";
    auto W = [&] (const char* name, const Stereo& s) { writeWav (d + "/" + name + ".wav", s); };
    const double st = 60.0 / 130.0 / 4.0; // 16-osa, 130 BPM
    auto CH = mk (0, RomCymbal::defaults (0)), OH = mk (1, RomCymbal::defaults (1));
    auto CR = mk (2, RomCymbal::defaults (2)), RD = mk (3, RomCymbal::defaults (3));
    { std::vector<std::array<double, 3>> h; for (int i = 0; i < 32; ++i) h.push_back ({ i * st, 0, (i % 4 == 2) ? 1.0 : 0.6 });
      W ("hh01_suljettu_16osat", play ({ CH }, h, 32 * st + 0.3)); }
    { std::vector<std::array<double, 3>> h; for (int i = 0; i < 32; ++i) h.push_back ({ i * st, (i % 4 == 2) ? 1.0 : 0.0, (i % 4 == 2) ? 0.9 : 0.6 });
      W ("hh02_suljettu_ja_avoin", play ({ CH, OH }, h, 32 * st + 0.5, 1, 0)); }
    W ("hh03_crash", play ({ CR }, { { 0, 0, 1.0 } }, 1.5));
    { std::vector<std::array<double, 3>> h; for (int i = 0; i < 16; ++i) h.push_back ({ i * 2 * st, 0, (i % 2 == 0) ? 1.0 : 0.7 });
      W ("hh04_ride_8osat", play ({ RD }, h, 32 * st + 1.0)); }
    { // bittisyvyys: 16, 8, 6 (909), 4
        std::vector<Voice*> v; std::vector<std::array<double, 3>> h; const double bits[4] = { 16, 8, 6, 4 };
        for (int k = 0; k < 4; ++k) { auto s = RomCymbal::defaults (1); s.bits = bits[k]; v.push_back (mk (1, s)); h.push_back ({ k * 0.6, (double) k, 1.0 }); }
        W ("hh05_avoin_bitit_16_8_6_4", play (v, h, 2.6)); }
    { // ROM-taajuus: 48 kHz, 30,3 kHz (909), 20 kHz, 12 kHz
        std::vector<Voice*> v; std::vector<std::array<double, 3>> h; const double r[4] = { 48000, 30310, 20000, 12000 };
        for (int k = 0; k < 4; ++k) { auto s = RomCymbal::defaults (1); s.romRate = r[k]; v.push_back (mk (1, s)); h.push_back ({ k * 0.6, (double) k, 1.0 }); }
        W ("hh06_avoin_rom_taajuus_48k_30k_20k_12k", play (v, h, 2.6)); }
    { // sävy: tumma, 909, kirkas, metallinen
        std::vector<Voice*> v; std::vector<std::array<double, 3>> h;
        RomCymbal::Shape s[4] = { RomCymbal::defaults (0), RomCymbal::defaults (0), RomCymbal::defaults (0), RomCymbal::defaults (0) };
        s[0].tone = -0.6; s[0].tilt = -3; s[2].tone = 0.3; s[2].tilt = 3; s[3].metal = 1.0; s[3].darken = 0.5;
        for (int k = 0; k < 4; ++k) { v.push_back (mk (0, s[k])); for (int i = 0; i < 8; ++i) h.push_back ({ k * 8 * st + i * st, (double) k, 0.8 }); }
        W ("hh07_suljettu_tumma_909_kirkas_metalli", play (v, h, 32 * st + 0.3)); }
    { // pitkä avoin hatti: ROM pidempi, VCA hidas
        auto s = RomCymbal::defaults (1); s.romLen = 1.2; s.coreDecay = 1.5;
        auto v = mk (1, s, 1.5);
        W ("hh08_avoin_pitka_rom", play ({ v }, { { 0, 0, 1.0 } }, 1.6)); }
    return 0;
}
