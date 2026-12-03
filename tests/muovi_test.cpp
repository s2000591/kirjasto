// MuoviFilter: 2000-luvun alun "muovinen" suodin — kaltevuudet, resonanssi, lohkoporrastus ja vakaus.
#include "KhFilters.h"
#include <cstdio>
#include <cmath>
#include <vector>
#include <string>
#include <cstdint>

static const double FS = 48000;
static int fails = 0;
static void check (bool ok, const std::string& what) { std::printf ("%s %s\n", ok ? "  ok  " : "VIRHE ", what.c_str()); if (! ok) ++fails; }
static double db (double x) { return 20 * std::log10 (std::max (1e-12, x)); }

// sinin vaste (dB) kun suodin on asettunut
static double resp (int mode, double fc, double reso, double f)
{
    kh::MuoviFilter m; m.prepare (FS); m.setMode (mode); m.set (fc, reso, 0);
    const int N = (int) FS; double e = 0;
    for (int i = 0; i < N; ++i)
    {
        const float y = m.process ((float) (0.1 * std::sin (2 * M_PI * f * i / FS)));
        if (i > N / 2) e += y * y;
    }
    return db (std::sqrt (e / (N / 2)) / (0.1 / std::sqrt (2.0)));
}

int main()
{
    std::printf ("MuoviFilter\n");
    for (int mode = 0; mode < kh::MuoviFilter::kModes; ++mode)
    {
        const double pass = resp (mode, 1000, 0, 100), oct = resp (mode, 1000, 0, 4000);
        const double slope = (oct - pass) / 2.0;                  // dB / okt kahden oktaavin yli
        std::printf ("  %-12s läpi %.1f dB, 4 kHz %.1f dB (%.1f dB/okt)\n", kh::MuoviFilter::modeName (mode), pass, oct, slope);
        const double want = mode == 0 ? -12 : -24;
        check (std::abs (pass) < 3.5 && slope < want * 0.7 && slope > want * 1.4, std::string (kh::MuoviFilter::modeName (mode)) + ": kaltevuus oikeaa luokkaa");
        const double pk = resp (mode, 1000, 0.8, 1000) - resp (mode, 1000, 0.8, 100);
        std::printf ("  %-12s resonanssi 0.8: piikki %+.1f dB\n", kh::MuoviFilter::modeName (mode), pk);
        check (pk > 6, std::string (kh::MuoviFilter::modeName (mode)) + ": resonanssi korostaa");
    }
    // porrastus: nopea cutoff-pyyhkäisy -> lähtö muuttuu lohkoissa (kertoimet pysyvät lohkon ajan)
    {
        kh::MuoviFilter a, b; a.prepare (FS); b.prepare (FS); a.setMode (0); b.setMode (0);
        const int B = a.blockSize(); int changesInside = 0;
        std::printf ("  lohko %d näytettä (%.2f ms)\n", B, 1000.0 * B / FS);
        for (int i = 0; i < 64 * B; ++i)
        {
            const double fc = 200 * std::pow (2.0, 6.0 * i / (64 * B));
            a.set (fc, 0.3, 0); b.set (i % B == 0 ? fc : 200 * std::pow (2.0, 6.0 * (i - i % B) / (64 * B)), 0.3, 0);
            const float x = (float) std::sin (0.05 * i);
            if (a.process (x) != b.process (x)) ++changesInside;
        }
        check (changesInside == 0 && B == 35, "kertoimet päivittyvät vain lohkon välein (≈0,73 ms)");
    }
    // vakaus: kaikki tilat, rajut pyyhkäisyt, täysi reso ja drive
    {
        bool ok = true; double pk = 0;
        for (int mode = 0; mode < kh::MuoviFilter::kModes; ++mode)
        {
            kh::MuoviFilter m; m.prepare (FS); m.setMode (mode);
            uint32_t s = 1;
            for (int i = 0; i < (int) FS * 3; ++i)
            {
                m.set (20 * std::pow (1000.0, 0.5 + 0.5 * std::sin (2 * M_PI * 7 * i / FS)), 1.0, 1.0);
                s ^= s << 13; s ^= s >> 17; s ^= s << 5;
                const float y = m.process ((float) (s * (2.0 / 4294967296.0) - 1.0));
                ok = ok && std::isfinite (y) && std::abs (y) <= 1.01f; pk = std::max (pk, (double) std::abs (y));
            }
        }
        check (ok, "vakaa kaikissa tiloissa (täysi reso ja drive, 7 Hz pyyhkäisy 20 Hz–20 kHz)");
    }
    // musicdsp-Moog: täydellä resolla itseoskillointi
    {
        kh::MuoviFilter m; m.prepare (FS); m.setMode (kh::MuoviFilter::musicdspMoog); m.set (800, 1.0, 0);
        double e = 0; m.process (0.5f);
        for (int i = 0; i < (int) FS; ++i) { const float y = m.process (0.0f); if (i > FS / 2) e += y * y; }
        std::printf ("  Moog reso 1.0, hiljainen tulo: %.1f dB\n", db (std::sqrt (e / (FS / 2))));
        check (e > 1e-3 * FS / 2, "musicdsp-Moog itseoskilloi täydellä resolla");
    }
    std::printf ("\n%s (%d virhettä)\n", fails ? "VIRHEITÄ" : "OK", fails);
    return fails ? 1 : 0;
}
