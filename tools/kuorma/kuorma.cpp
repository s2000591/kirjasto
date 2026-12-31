// Kuormamittari: kirjaston suotimet, efektiketjun efektit ja syntikkapalikat yhdellä koneella, taulukkona (Markdown).
//   g++ -std=c++17 -O2 -Iinclude tools/kuorma/kuorma.cpp -o kuorma && ./kuorma > kuorma.md
//   ./kuorma suotimet|efektit|syntikat [nimen osa] [toistoja]
// Luku = osuus yhden ytimen reaaliajasta, paras toisto. FTZ/DAZ on päällä kuten plugineissa. Vertaa vain samalla koneella
// ajettuja lukuja toisiinsa: viiterivi (Moog) kertoo, paljonko koneet eroavat.
#include "Efektiketju.h"
#include "Suotimet.h"
#include "syntikat/Kupla.h"
#include "syntikat/Usva.h"
#include "syntikat/Jaa.h"
#include "syntikat/Pulsari.h"
#include "syntikat/Skanneri.h"
#include "syntikat/Putki.h"
#include "syntikat/Voimala.h"
#include <algorithm>
#include <chrono>
#include <cstdio>
#include <string>
#include <vector>

static constexpr double fs = 48000;
static int toistoja = 5;
static std::string haku;
static volatile double sink = 0;

template <class F> static double mittaa (double sekunteja, F&& f)
{
    double paras = 1e9;
    for (int i = 0; i < toistoja; ++i)
    {
        const auto t0 = std::chrono::steady_clock::now();
        sink = f();
        paras = std::min (paras, std::chrono::duration<double> (std::chrono::steady_clock::now() - t0).count());
    }
    return 100.0 * paras / sekunteja;
}
struct Rivi { double k; std::string nimi; };
static void tulosta (const char* otsikko, std::vector<Rivi>& r)
{
    std::sort (r.begin(), r.end(), [] (const Rivi& a, const Rivi& b) { return a.k > b.k; });
    std::printf ("## %s\n\n| Nimi | Kuorma %% |\n|---|---:|\n", otsikko);
    for (const auto& x : r) std::printf ("| %s | %.2f |\n", x.nimi.c_str(), x.k);
    std::printf ("\n");
}
static bool mukana (const std::string& n) { return haku.empty() || n.find (haku) != std::string::npos; }
// kaksi epävireistä sahaa: laajakaistainen, jatkuva
struct Tulo { double a = 0, b = 0; void tick (double& l, double& r) { a += 110.0 / fs; b += 164.9 / fs; a -= a >= 1; b -= b >= 1; l = 0.35 * (a + b - 1.0); r = 0.9 * l; } };

template <class S> static void syntikka (std::vector<Rivi>& r, const char* nimi)
{
    if (! mukana (nimi)) return;
    auto s = std::make_unique<S>();
    s->prepare (fs); s->set (typename S::P());
    for (int n : { 45, 52, 57, 60, 64, 69 }) s->noteOn (n, 0.9f);
    std::vector<float> L (512), R (512);
    double ppq = 0;
    r.push_back ({ mittaa (0.512, [&] { double acc = 0; for (int b = 0; b < 48; ++b) { std::fill (L.begin(), L.end(), 0.0f); std::fill (R.begin(), R.end(), 0.0f); s->render (L.data(), R.data(), 512, 120.0, ppq); ppq += 512 / fs * 2; acc += L[0]; } return acc; }), nimi });
}

int main (int argc, char** argv)
{
#if KH_PAIR_SSE2
    _mm_setcsr (_mm_getcsr() | 0x8040);   // FTZ + DAZ
#endif
    const std::string osa = argc > 1 ? argv[1] : "";
    if (argc > 2) haku = argv[2];
    if (argc > 3) toistoja = std::atoi (argv[3]);
    const int N = 24000;

    if (osa.empty() || osa == "suotimet")
    {
        std::vector<Rivi> r;
        for (int t = 0; t < kh::Suodin::tCount; ++t)
        {
            if (! mukana (kh::Suodin::name (t))) continue;
            auto a = std::make_unique<kh::Suodin>(), b = std::make_unique<kh::Suodin>();
            a->prepare (fs, 11u); b->prepare (fs, 23u); a->setType (t); b->setType (t);
            Tulo in;
            r.push_back ({ mittaa (N / fs, [&] { double acc = 0; for (int n = 0; n < N; ++n) {
                if ((n & 3) == 0) { const double c = 300.0 * std::exp2 (4.0 * ((n % 12000) / 12000.0)); a->set (c, 0.4, 0.3, 0.3, 0.2); b->set (c, 0.4, 0.3, 0.3, 0.2); }
                double l, rr, yl, yr; in.tick (l, rr); kh::Suodin::processPair (*a, *b, (float) l, (float) rr, yl, yr); acc += yl + yr; } return acc; }), kh::Suodin::name (t) });
        }
        tulosta ("Suotimet (stereo, yksi ääni, asetukset joka neljännellä näytteellä)", r);
    }
    if (osa.empty() || osa == "efektit")
    {
        std::vector<Rivi> r;
        for (int p = 0; p < kfx::kEfektiPaikat; ++p)
            for (const auto& k : kfx::efektit (p))
            {
                const std::string nimi = std::string (kfx::efektiPaikanNimi (p)) + ": " + k.nimi;
                if (! mukana (nimi)) continue;
                auto e = k.tee(); e->prepare (fs);
                kfx::EfektiKello kello; kello.n = 4; const int nn[4] = { 45, 57, 60, 64 }; for (int i = 0; i < 4; ++i) kello.nuotti[i] = nn[i];
                kello.uusin = 64; kello.muutos = 1;
                double o[4]; for (int i = 0; i < 4; ++i) o[i] = k.nuppi[i].oletus;
                Tulo in;
                auto ajo = [&] { double acc = 0; for (int n = 0; n < N; ++n) {
                    if ((n & 255) == 0) e->aseta (0.6, o, false, kello);
                    double l, rr; in.tick (l, rr); e->aja (l, rr, kello); acc += l + rr; kello.ppq += kello.bpm / 60.0 / fs; } return acc; };
                ajo(); ajo();   // viivelinjat ja hännät täyteen
                r.push_back ({ mittaa (N / fs, ajo), nimi });
            }
        tulosta ("Efektit (stereo, oletusnupit, määrä 0,6)", r);
    }
    if (osa.empty() || osa == "syntikat")
    {
        std::vector<Rivi> r;
        syntikka<syn::Kupla> (r, "Kupla"); syntikka<syn::Usva> (r, "Usva"); syntikka<syn::Jaa> (r, "Jaa"); syntikka<syn::Pulsari> (r, "Pulsari");
        syntikka<syn::Skanneri> (r, "Skanneri"); syntikka<syn::Putki> (r, "Putki"); syntikka<syn::Voimala> (r, "Voimala");
        tulosta ("Syntikkapalikat (kuusi nuottia, oletukset)", r);
    }
}
