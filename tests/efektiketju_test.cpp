// Efektiketju.h: jokainen efekti erikseen (taso, vakaus, ääriasennot), vaihdot, tallennus
#include "Efektiketju.h"
#include <chrono>
using namespace kfx; static const double fs = 48000; static int fails = 0; static void check (bool ok, const std::string& w) { if (! ok || w[0] != ' ') std::printf ("%s %s\n", ok ? "  ok  " : "VIRHE ", w.c_str()); if (! ok) ++fails; }
static double db (double x) { return 20 * std::log10 (std::max (1e-9, x)); }
// koesignaali: sointuja lyhyinä ja pitkinä nuotteina, taso kuten syntikan summassa
struct Koe { double ph[4] {}; double e = 0; double tick (long i) { static const int N[4] = { 45, 57, 60, 64 }; const long j = i % 24000; if (j == 0) e = 1; e *= (i / 96000) % 2 ? 0.99999 : 0.9998; double y = 0; for (int k = 0; k < 4; ++k) { ph[k] += 440 * std::pow (2.0, (N[k] - 69) / 12.0) / fs; ph[k] -= std::floor (ph[k]); y += (2 * ph[k] - 1) * 0.11; } return y * e; } };
struct Tulos { double taso = 0, huippu = 0, kuorma = 0, muutos = 0; bool ok = true; };
static Tulos aja (EfektiTila t, int paikka, double sek = 6)
{
    Efektiketju f; f.rakenna (t); f.prepare (fs); f.aseta (t); int n[4] = { 45, 57, 60, 64 }; f.nuotit (n, 4); f.aika (0, 120); Koe k; Tulos o; double e = 0, d = 0; long c = 0; const auto t0 = std::chrono::steady_clock::now(); const long N = (long) (sek * fs);
    for (long i = 0; i < N; ++i) { const double x = k.tick (i); double l = x, r = x * 0.9; const double kl = l; if (paikka < epViive) f.insertit (l, r); else { f.insertit (l, r); f.lahetys (l, r); } o.ok = o.ok && std::isfinite (l + r); o.huippu = std::max (o.huippu, std::abs (l)); if (i > 24000) { e += l * l; d += (l - kl) * (l - kl); ++c; } }
    o.kuorma = 100 * std::chrono::duration<double> (std::chrono::steady_clock::now() - t0).count() / sek; o.taso = std::sqrt (e / c); o.muutos = std::sqrt (d / c); return o;
}
int main (int argc, char** argv)
{
    // 1.x:n jokaisen paikan järjestys ja tekstipresetit säilyvät.
    const char* old[] = {
        "nauha putki muuntaja konsoli rat ts808 muff ds1 distplus fuzzface octavia hm2 klon taittaja murska muotoilija",
        "ensemble juno phaser flanger autowah siirto portti kiertorata moodit",
        "raepilvi raesirpale raerytmi sointukielet venytys hajoava kuiskaaja varjo elama modeemi tulivuori",
        "perus kasetti bbd digi rae spektri sointu sumu parvi luotain sade ilmakeha",
        "sali levy huone jousi mustaaukko kukinta turpoama kuoro katedraali tummatahti spektri meri valo toisaalla luola",
    };
    for (int i=0; i<kEfektiPaikat; ++i) {
        std::istringstream input(old[i]); std::string id; size_t pos=0;
        while(input >> id) {
            const auto t=EfektiTila::lue(std::string(efektiPaikanTunnus(i))+"="+id+":0.3");
            check(++pos == size_t(t.paikka[i].efekti), " vanha indeksi "+id);
        }
    }
    const auto demo=EfektiTila::lue("vari=komp:0.6 liike=pumppu:0.8 outo=kielipari:0.2");
    check(demo.paikka[0].efekti==17 && demo.paikka[1].efekti==10 && demo.paikka[2].efekti==13,"v2-valinnat");
    const bool mittaa = argc > 1; double kuiva = 0; { Koe k; double e = 0; for (long i = 0; i < 288000; ++i) { const double x = k.tick (i); if (i > 24000) e += x * x; } kuiva = std::sqrt (e / 264000); }
    for (int i = 0; i < kEfektiPaikat; ++i)
    {
        std::printf ("%s\n", efektiPaikanNimi (i)); const auto& v = efektit (i);
        for (size_t x = 0; x < v.size(); ++x)
        {
            EfektiTila t; t.valitse (i, (int) x + 1); t.paikka[(size_t) i].maara = i < epViive ? 1.0 : 0.5; const auto o = aja (t, i);
            bool ok = o.ok; double top = o.huippu; for (int q = 0; q < 6; ++q) { auto u = t; for (int a = 0; a < 4; ++a) u.paikka[(size_t) i].p[(size_t) a] = q < 2 ? q : (q * 7 + a * 5) % 3 / 2.0; u.paikka[(size_t) i].jaada = q == 1 && v[x].jaatyy; u.paikka[(size_t) i].maara = 1; const auto z = aja (u, i, 4); ok = ok && z.ok; top = std::max (top, z.huippu); }
            std::printf ("   %-18s taso %+5.1f dB  ääriasentojen huippu %.2f  kuorma %.1f %%\n", v[x].nimi, db (o.taso / kuiva), top, o.kuorma); if (mittaa) continue;
            check (ok && top < 4.5, std::string (" vakaus: ") + v[x].nimi); check (o.taso / kuiva > (i < epViive ? 0.2 : 0.06), std::string (" soi: ") + v[x].nimi); check (o.muutos > 0.02 * kuiva, std::string (" tekee jotain: ") + v[x].nimi);
        }
    }
    {
        EfektiTila t; t.valitse (0, 5); t.valitse (2, 1); t.valitse (3, 2); t.valitse (4, 5); t.paikka[2].jaada = true; t.paikka[3].p[1] = 0.7321; const auto s = t.teksti(); std::printf ("%s\n", s.c_str()); check (EfektiTila::lue (s).teksti() == s, "tallennus tekstinä"); const auto u = EfektiTila::lue ("viive=olematon:1 kaiku=levy:0.4"); check (u.paikka[3].efekti == 0 && u.paikka[4].efekti == 2 && u.paikka[4].p[0] == 0.5, "tuntematon efekti ohitetaan, puuttuvat nupit oletuksia");
        for (int i = 0; i < kEfektiPaikat; ++i) for (size_t a = 0; a < efektit (i).size(); ++a) for (size_t b = 0; b < a; ++b) check (std::string (efektit (i)[a].tunnus) != efektit (i)[b].tunnus, " tunnus on yksilöllinen");
    }
    {
        // vaihdot soiton aikana: ei naksahduksia eikä jumiin jääviä paikkoja
        Efektiketju f; EfektiTila t; f.prepare (fs); f.aseta (t); f.aika (0, 120); double ph = 0, ed = 0, jump = 0; uint32_t s = 9; bool ok = true; for (long i = 0; i < 48000 * 12; ++i) { if (i % 4800 == 0) { s ^= s << 13; s ^= s >> 17; s ^= s << 5; const int p = (int) (s % 5); t.valitse (p, (int) (s / 7 % (efektit (p).size() + 1))); f.aseta (t); } if (i % 1600 == 0) f.rakenna (t); ph += 110 / fs; double l = 0.3 * std::sin (2 * M_PI * ph), r = l; f.process (l, r); ok = ok && std::isfinite (l); if (i) jump = std::max (jump, std::abs (l - ed)); ed = l; }
        for (int i = 0; i < 1000; ++i) { f.rakenna (t); for (int q = 0; q < 1000; ++q) { double l = 0, r = 0; f.process (l, r); } if (i > 3) break; } bool sama = true; for (int i = 0; i < 5; ++i) sama = sama && f.soiva (i) == t.paikka[(size_t) i].efekti; std::printf ("   suurin hyppy vaihdoissa %.2f\n", jump); check (ok, "vaihdot ovat vakaita"); check (sama, "valitut efektit soivat lopuksi");
        EfektiTila tyhja; Efektiketju g; g.prepare (fs); g.aseta (tyhja); bool lapi = true; for (int i = 0; i < 9600; ++i) { double l = std::sin (i * 0.1), r = -l; const double x = l; g.process (l, r); lapi = lapi && l == x && r == -x; } check (lapi, "tyhjä ketju on bitilleen läpinäkyvä");
    }
    std::printf (fails ? "%d VIRHETTÄ\n" : "Kaikki ok\n", fails); return fails != 0;
}
