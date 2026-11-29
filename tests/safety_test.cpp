// Turvaketjun testit: NaN/inf -> hiljaisuus, katto -1 dBFS, DC-esto, kova leikkuri.
// g++ -std=c++17 -O2 -Iinclude tests/safety_test.cpp -o safety_test && ./safety_test
#include "SafetyChain.h"
#include <cmath>
#include <cstdio>
#include <limits>
#include <string>
#include <vector>

static int fails = 0;
static void check(bool ok, const std::string& what) { std::printf("%s %s\n", ok ? "  ok  " : "  FAIL", what.c_str()); if (!ok) ++fails; }

int main()
{
    const double fs = 48000.0;
    const int n = 48000;
    kh::SafetyChain sc;

    // 1) kova sini +12 dB -> huippu ei ylitä kattoa (-1 dBFS) vakiintumisen jälkeen
    {
        sc.prepare(fs);
        std::vector<float> l(n), r(n);
        for (int i = 0; i < n; ++i) l[i] = r[i] = 4.0f * (float)std::sin(2.0 * M_PI * 220.0 * i / fs);
        sc.process(l.data(), r.data(), n);
        float pk = 0, pkAll = 0;
        for (int i = 0; i < n; ++i) { pkAll = std::max(pkAll, std::abs(l[i])); if (i > n / 2) pk = std::max(pk, std::abs(l[i])); }
        check(pkAll <= 1.0f, "kova leikkuri: |x| <= 1");
        check(pk <= 0.8915f, "limitteri: huippu <= -1 dBFS (" + std::to_string(pk) + ")");
        check(pk > 0.85f, "limitteri ei vaimenna liikaa");
    }
    // 2) DC poistuu
    {
        sc.prepare(fs);
        std::vector<float> l(n, 0.5f), r(n, 0.5f);
        sc.process(l.data(), r.data(), n);
        check(std::abs(l[n - 1]) < 1e-3f, "DC-esto: tasajännite poistuu");
    }
    // 3) NaN/inf -> hiljaisuus, ketju toipuu
    {
        sc.prepare(fs);
        std::vector<float> l(1000, 0.1f), r(1000, 0.1f);
        l[500] = std::numeric_limits<float>::quiet_NaN();
        r[600] = std::numeric_limits<float>::infinity();
        sc.process(l.data(), r.data(), 1000);
        bool finite = true;
        for (int i = 0; i < 1000; ++i) finite &= std::isfinite(l[i]) && std::isfinite(r[i]);
        check(finite, "NaN/inf ei pääse ulos");
        check(l[500] == 0.0f && r[600] == 0.0f, "rikkinäinen näyte -> 0");
    }
    // 4) hiljainen signaali kulkee käytännössä muuttumattomana (paitsi DC-esto)
    {
        sc.prepare(fs);
        std::vector<float> l(n), r(n), ref(n);
        for (int i = 0; i < n; ++i) ref[i] = l[i] = r[i] = 0.3f * (float)std::sin(2.0 * M_PI * 1000.0 * i / fs);
        sc.process(l.data(), r.data(), n);
        double err = 0;
        for (int i = n / 2; i < n; ++i) err = std::max(err, (double)std::abs(l[i] - ref[i]));
        check(err < 0.002, "hiljainen ääni ei muutu");
    }
    std::printf(fails ? "\n%d testiä epäonnistui\n" : "\nkaikki ok\n", fails);
    return fails ? 1 : 0;
}
