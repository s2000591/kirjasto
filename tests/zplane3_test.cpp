#include "Suotimet.h"
#include <cstdio>
#include <cstdlib>

using namespace kh;
static void check (bool ok, const char* what, int mode)
{
    if (!ok) { std::fprintf (stderr, "%s (%d)\n", what, mode); std::exit (1); }
}

static double difference (int mode, double x1, double y1, double x2, double y2)
{
    ZPlane a, b;
    for (auto* f : {&a, &b}) { f->prepare (48000); f->setMode (mode); }
    a.setMorph (x1); a.setY (y1); b.setMorph (x2); b.setY (y2);
    double e = 0;
    for (int i = 0; i < 8192; ++i)
    {
        const float input = i == 0 ? .05f : 0.f;
        const double d = a.process (input) - b.process (input);
        e += d*d;
    }
    return e;
}

int main()
{
    check (ZPlane::numCubes() == 23, "mallien lukumäärä", 0);
    for (int m = 0; m < ZPlane::numCubes(); ++m)
    {
        const double dy = difference (m, .23, 0, .23, 1);
        check (m < 11 ? dy == 0 : dy > 1e-8, "Y", m);
        if (m >= 11) check (difference (m, 0, .32, .41, .32) > 1e-8, "X", m);
        if (m == ZPlane::liftMode) check (difference (m, 0, .6, 1, .6) == 0, "hissin sauma", m);

        Suodin s;
        s.prepare (48000, 1); s.setType (Suodin::tZPlane); s.setZPlane (m, .73);
        s.set (900, .4, .12, .37, 0);
        ZPlane z;
        z.prepare (48000); z.setMode (m); z.setY (.73); z.setMorph (.37);
        z.setCutoff (900); z.setResonance (.4); z.setDrive (.12);
        for (int j = 0; j < 1024; ++j)
        {
            const float a = j == 0 ? .1f : 0.f;
            check (std::abs (s.process (a) - .53 * z.process (a)) < 1e-7, "valitsin", m);
        }
        if (m < 11) continue;
        for (double rate : {22050., 44100., 48000., 96000., 192000.})
        {
            z.prepare (rate); z.setResonance (1);
            double sum = 0;
            for (int j = 0; j < 32000; ++j)
            {
                z.setMorph (std::fmod (j / 7103., 1.));
                z.setY (.5 + .5 * std::sin (j * .001));
                z.setDrive (j / 32000.);
                const double a = z.process ((j % 100 < 50) ? .6f : -.6f);
                check (std::isfinite (a) && std::abs (a) < 2, "modulaatio", m);
                sum += a * a;
            }
            check (sum > 1, "hiljainen", m);
        }
    }
    std::puts ("Z-plane 3 OK");
}
