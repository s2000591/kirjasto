// Nopeat laskutavat antavat saman tuloksen kuin tavalliset: länsirannikon SSE2-parit bitilleen, kaikujen sini alle 1e-12.
#include "WestCoast.h"
#include "Reverbs.h"
#include <cstdio>
#include <random>
int main()
{
    std::mt19937 g (1); std::uniform_real_distribution<double> d (-20, 20), u (0, 1); int eroja = 0; double virhe = 0;
    const auto vanhaSini = [] (double ph) { double x = ph - std::floor (ph + 0.5); x *= 2.0; const double ax = std::abs (x) > 0.5 ? (x > 0 ? 1.0 - x : -1.0 - x) : x, z = ax * ax; return ax * (3.14159265358979 + z * (-5.16771278 + z * (2.55016403 + z * (-0.59926453)))); };
    for (int i = 0; i < 500000; ++i)
    {
        double a[2] = { d (g), d (g) }; if (i == 0) { a[0] = 0.5; a[1] = -0.25; } if (i == 1) { a[0] = 3; a[1] = -3; }
        for (double x : a) eroja += kfx::sinPh (x) != vanhaSini (x);
#if KFX_WC_SSE2
        const double maara = u (g) * 1.2, sym = u (g) * 2 - 1; double o[2];
        _mm_storeu_pd (o, kfx::sinPh2 (_mm_loadu_pd (a))); for (int k = 0; k < 2; ++k) eroja += o[k] != kfx::sinPh (a[k]);
        _mm_storeu_pd (o, kfx::sinFold2 (_mm_loadu_pd (a), maara, sym)); for (int k = 0; k < 2; ++k) eroja += o[k] != kfx::sinFold (a[k], maara, sym);
#endif
        const double ph = u (g); virhe = std::max (virhe, std::abs (kfx::rv::sinVaihe (ph) - std::sin (2.0 * kfx::rv::kPi * ph)));
    }
    std::printf ("länsirannikon eroja %d, sinVaihe virhe %.2g\n", eroja, virhe);
    const bool ok = eroja == 0 && virhe < 1e-12; std::puts (ok ? "kaikki ok" : "VIRHE"); return ok ? 0 : 1;
}
