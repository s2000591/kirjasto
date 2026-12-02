// render open hat: render out.f32 fs decaySec [key=val ...]
#include "Drums.h"
#include <cstdio>
#include <cstring>
#include <cstdlib>
#include <string>
using namespace kdrum;
int main (int argc, char** argv)
{
    const double fs = atof (argv[2]); const double dec = atof (argv[3]);
    int type = RomCymbal::tOpen;
    for (int i = 4; i < argc; ++i) if (! strncmp (argv[i], "type=", 5)) type = atoi (argv[i] + 5);
    auto sh = RomCymbal::defaults (type);
    double hp = 300, speed = 1;
    for (int i = 4; i < argc; ++i)
    {
        std::string a (argv[i]); auto p = a.find ('='); std::string k = a.substr (0, p); double v = atof (a.substr (p + 1).c_str());
        if (k == "tone") sh.tone = v; else if (k == "tilt") sh.tilt = v; else if (k == "metal") sh.metal = v;
        else if (k == "coreDecay") sh.coreDecay = v; else if (k == "romLen") sh.romLen = v; else if (k == "romRate") sh.romRate = v;
        else if (k == "bits") sh.bits = v; else if (k == "darken") sh.darken = v; else if (k == "hit") sh.hit = v;
        else if (k == "bloom") sh.bloom = v; else if (k == "swing") sh.swing = v; else if (k == "fmShare") sh.fmShare = v;
        else if (k == "attack") sh.attack = v; else if (k == "click") sh.click = v; else if (k == "modes") sh.modes = (int) v;
        else if (k == "shimmer") sh.shimmer = v; else if (k == "seed") sh.seed = (uint32_t) v; else if (k == "hp") hp = v;
        else if (k == "speed") speed = v; else if (k == "density") sh.density = v; else if (k == "partials") sh.partials = v; else if (k == "splash") sh.splash = v; else if (k == "romFlat") sh.romFlat = v; else if (k == "wave") sh.wave = (int) v;
        else if (k.rfind ("eq", 0) == 0) sh.eq[atoi (k.c_str() + 2)] = v;
#ifdef EXTRA_KEYS
        EXTRA_KEYS
#endif
    }
    RomCymbal c; c.prepare (fs); c.build (sh); c.setDecay (dec, false); c.setHighpass (hp); c.setSpeed (speed); c.trigger (1.0f);
    FILE* f = fopen (argv[1], "wb");
    const int n = (int) (fs * 0.75);
    for (int i = 0; i < n; ++i) { float y = c.tick(); fwrite (&y, 4, 1, f); }
    fclose (f);
    if (argc > 4 && std::string (argv[argc - 1]) == "rom=1")
    { FILE* g = fopen ((std::string (argv[1]) + ".rom").c_str(), "wb"); fwrite (c.romData().data(), 4, c.romData().size(), g); fclose (g); }
    return 0;
}
