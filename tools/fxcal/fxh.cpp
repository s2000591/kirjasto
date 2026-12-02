// kaikujen kalibrointiapu: lukee mono f32 (44,1 kHz), ajaa efektin (vain märkä), kirjoittaa f32
//   fxh spring in out pituus decay sävy chirp jousia
//   fxh bbd in out aika fb asteindeksi(0..3) antialias
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>
#include "Reverbs.h"
#include "Delays.h"
int main (int argc, char** argv)
{
    FILE* f = fopen (argv[2], "rb"); std::vector<float> x; float v; while (fread (&v, 4, 1, f) == 1) x.push_back (v); fclose (f);
    const double fs = 44100; const int tail = (int) (5.0 * fs); x.resize (x.size() + tail, 0.0f);
    std::vector<float> y (x.size());
    if (! strcmp (argv[1], "spring"))
    {
        kfx::Jousi j; j.prepare (fs); j.set (atof (argv[4]), atof (argv[5]), atof (argv[6]), atof (argv[7]), 0, 0, atoi (argv[8]), 1.0);
        for (size_t i = 0; i < x.size(); ++i) { float l = x[i], r = x[i]; j.process (l, r); y[i] = 0.5f * (l + r); }
    }
    else
    {
        kfx::Bbd b; b.prepare (fs); b.set (atof (argv[4]), atof (argv[5]), 1.0); b.setStages (atoi (argv[6])); b.setAntiAlias (atof (argv[7])); b.setColor (0, 0);
        for (size_t i = 0; i < x.size(); ++i) { float l = x[i], r = x[i]; b.process (l, r); y[i] = 0.5f * (l + r); }
    }
    f = fopen (argv[3], "wb"); fwrite (y.data(), 4, y.size(), f); fclose (f);
}
