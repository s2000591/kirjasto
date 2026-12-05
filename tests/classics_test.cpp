// Klassikkosuodinten testit: vakaus ääriasetuksilla ja audio-FM:llä, alipäästön vaste,
// itseoskilloinnin viritys, analogisuus (hajonta), Z-planen morph, verhonseuraaja ja FM-sivukaistat.
// g++ -std=c++17 -O2 -Iinclude tests/classics_test.cpp -o classics_test && ./classics_test
#include "Classics.h"
#include <complex>
#include <cstdio>
#include <string>
#include <vector>
using namespace kh;

static int fails = 0;
static void check(bool ok, const std::string& what) { std::printf("%s %s\n", ok ? "  ok  " : "  FAIL", what.c_str()); if (!ok) ++fails; }
static const double FS = 48000.0;

static double sineGain(ClassicFilter& f, double freq, double amp = 0.1)
{
    f.reset(); double e = 0; const int N = 24000;
    for (int i = 0; i < N; ++i) { const float y = f.process((float)(amp * std::sin(2 * kPi * freq * i / FS))); if (i > N / 2) e += y * y; }
    return 10 * std::log10(e / (N / 2) / (amp * amp / 2) + 1e-20);
}

static void selfOsc(ClassicFilter& f, double& freq, double& rms)
{
    f.reset(); const int N = 48000; std::vector<float> y(N);
    for (int i = 0; i < N; ++i) y[(size_t)i] = f.process(i == 0 ? 0.5f : 0.0f);
    double e = 0; int z = 0;
    for (int i = N / 2; i < N; ++i) { e += y[(size_t)i] * y[(size_t)i]; if (y[(size_t)i - 1] < 0 && y[(size_t)i] >= 0) ++z; }
    rms = std::sqrt(e / (N / 2)); freq = z * FS / (N / 2);
}

int main()
{
    for (int t = 0; t < cClassicCount; ++t)
    {
        const std::string nm = classicName(t);
        ClassicFilter f; f.prepare(FS, 7); f.setType(t);
        const int lpMode = t == cSerge ? 1 : 0;
        // 1) ääriasetukset + nopea ääninopeuksinen cutoff-FM: äärellinen ja rajattu
        f.set(1000, 1.0, 1.0, lpMode, 0.5, 1.0);
        bool fin = true; double pk = 0;
        for (int i = 0; i < 96000; ++i)
        {
            const double fm = 3.0 * std::sin(i * 0.05);
            const float y = f.process((float)(0.9 * ((i % 300) < 150 ? 1 : -1)), fm);
            fin &= std::isfinite(y); pk = std::max(pk, (double)std::abs(y));
        }
        check(fin && pk < 3.0, nm + ": vakaa ääriasetuksilla ja audio-FM:llä (huippu " + std::to_string(pk) + ")");
        if (t == cZPlane) continue;
        // 2) alipäästö: basso läpi, diskantti vaimenee
        f.set(1000, 0.0, 0.0, lpMode, 0.0, 0.5);
        const double g100 = sineGain(f, 100), g4k = sineGain(f, 4000);
        const double passTol = t == cVcs3 ? 8.0 : 2.0;   // VCS3: AC-kytketty, tarkoituksella ohut
        check(std::abs(g100) < passTol && g4k < g100 - 15.0, nm + ": alipäästö (100 Hz " + std::to_string(g100) + " dB, 4 kHz " + std::to_string(g4k) + " dB)");
        // 3) itseoskillointi (SEM ja Serge eivät itseoskilloi)
        if (t != cSem && t != cSerge)
        {
            f.set(1000, 1.0, 0.0, lpMode, 0.0, 0.5);
            double fr, rms; selfOsc(f, fr, rms);
            const double tol = t == cWasp ? 0.12 : 0.05;
            check(rms > 0.02 && std::abs(fr / 1000.0 - 1.0) < tol, nm + ": itseoskilloi " + std::to_string(fr) + " Hz (cutoff 1000)");
        }
    }
    { // MS-20 (4.12.2026, viritetty äänitteestä): resonanssi säilyy nimellistasolla (saha, huippu 1), kyllästyy
      // isolla harmonisella, OTA on voimakkaampi ja rosoisempi, K35 kohisee enemmän
        auto run = [] (int variant, double res, double amp, double cut, double f0, double& peakDb, double& hfDb)
        {
            Korg35 f; f.prepare(FS, 5); f.setVariant(variant); f.setAnalog(0.0); f.setResonance(res); f.setCutoff(cut);
            const int N = 48000; std::vector<double> y((size_t)N); double ph = 0;
            for (int i = 0; i < N; ++i)
            {
                double x = 0; for (int k = 1; k * f0 < 20000; ++k) x += std::sin(2 * kPi * k * ph) / k;
                ph += f0 / FS; ph -= std::floor(ph);
                y[(size_t)i] = f.process((float)(amp * 2.0 / kPi * x)) / amp;
            }
            auto tone = [&](double fr) { double re = 0, im = 0; for (int i = N / 2; i < N; ++i) { re += y[(size_t)i] * std::cos(2 * kPi * fr * i / FS); im += y[(size_t)i] * std::sin(2 * kPi * fr * i / FS); } return 2.0 * std::sqrt(re * re + im * im) / (N / 2); };
            const int kh = (int)std::lround(cut / f0);
            // resonoivan harmonisen vahvistus suhteessa sahan samaan harmoniseen
            peakDb = 20 * std::log10(tone(kh * f0) / (2.0 / kPi / kh) + 1e-12);
            double hf = 0; int n = 0; for (int k = 10 * kh; k <= 14 * kh; ++k) { hf += tone(k * f0); ++n; }
            hfDb = 20 * std::log10(hf / n + 1e-12);
        };
        double pk, hf, pkO, hfO, pkLoud, pkBig, hfBigK, pkBigO, hfBigO;
        run(0, 0.95, 1.0, 2000, 100, pk, hf); run(1, 0.95, 1.0, 2000, 100, pkO, hfO);
        check(pk > 12.0 && pkO > pk, "MS-20: resonanssi säilyy nimellistasolla (K35 " + std::to_string(pk) + " dB, OTA " + std::to_string(pkO) + " dB)");
        run(0, 0.95, 4.0, 2000, 100, pkLoud, hf);
        check(pkLoud < pk - 4.0 && pkLoud > 0.0, "MS-20 K35: kova tulo painaa resonanssia mutta ei tapa sitä (" + std::to_string(pkLoud) + " dB)");
        run(0, 0.95, 1.0, 200, 100, pkBig, hfBigK); run(1, 0.95, 1.0, 200, 100, pkBigO, hfBigO);
        check(pkBig < pk - 4.0 && pkBigO > pkBig + 2.0 && hfBigO > hfBigK + 10.0,
              "MS-20: iso harmoninen kyllästyy (K35 " + std::to_string(pkBig) + " dB, OTA " + std::to_string(pkBigO) + " dB), OTA rosoisempi (yläharmoniset "
              + std::to_string(hfBigK) + " / " + std::to_string(hfBigO) + " dB)");
        auto noise = [] (int variant) { Korg35 f; f.prepare(FS, 5); f.setVariant(variant); f.setAnalog(0.5); f.setResonance(0.2); f.setCutoff(100);
            double e = 0; for (int i = 0; i < 48000; ++i) { const float v = f.process(0.0f); if (i > 4800) e += v * v; } return 10 * std::log10(e / 43200 + 1e-20); };
        check(noise(0) > noise(1) + 5.0 && noise(0) < -60.0, "MS-20: K35 kohisee enemmän kuin OTA (" + std::to_string(noise(0)) + " / " + std::to_string(noise(1)) + " dB)");
    }
    { // MRG LPF/a (5.12.2026, mitattu demovideosta): loiva polvi (yksi napa kauempana), ei bassokompensaatiota,
      // GAIN kyllästää tuloasteen (taso lukittuu, basso palaa), epäsymmetrinen kyllästys
        auto sine = [] (double freq, double res, double drive, double amp, double& h2Db)
        {
            MrgLpfA f; f.prepare(FS, 5); f.setAnalog(0.0); f.setCutoff(1000); f.setResonance(res); f.setDrive(drive);
            const int N = 48000; std::vector<double> y((size_t)N);
            for (int i = 0; i < N; ++i) y[(size_t)i] = f.process((float)(amp * std::sin(2 * kPi * freq * i / FS)));
            auto tone = [&](double fr) { double re = 0, im = 0; for (int i = N / 2; i < N; ++i) { re += y[(size_t)i] * std::cos(2 * kPi * fr * i / FS); im += y[(size_t)i] * std::sin(2 * kPi * fr * i / FS); } return 2.0 * std::sqrt(re * re + im * im) / (N / 2); };
            h2Db = 20 * std::log10(tone(2 * freq) / (tone(freq) + 1e-12) + 1e-12);
            return 20 * std::log10(tone(freq) / amp + 1e-12);
        };
        double h2;
        // navat 1000 / 1,183 = 845 Hz (x3) ja 1690 Hz: cutoffin kohdalla -12,7 dB, oktaavi ylempänä -28,4 dB
        const double g1k = sine(1000, 0.0, 0.0, 0.05, h2), g2k = sine(2000, 0.0, 0.0, 0.05, h2), g420 = sine(422.5, 0.0, 0.0, 0.05, h2);
        check(std::abs(g1k + 12.7) < 0.7 && std::abs(g2k + 28.4) < 1.0 && std::abs(g420 + 3.0) < 0.6,
              "MRG LPF/a: 3 + 1 napaa (1 kHz " + std::to_string(g1k) + ", 2 kHz " + std::to_string(g2k) + ", 422 Hz " + std::to_string(g420) + " dB)");
        const double b0 = sine(60, 0.0, 0.0, 0.3, h2), bR = sine(60, 0.76, 0.0, 0.3, h2), bRD = sine(60, 0.76, 1.0, 1.0, h2);
        check(std::abs(b0) < 0.5 && std::abs(bR + 13.0) < 1.5, "MRG LPF/a: resonanssi laskee päästökaistaa, ei kompensaatiota (" + std::to_string(bR) + " dB, mitattu noin -13)");
        // nimellistasolla (huippu 1) suhteessa samaan GAINiin ilman resonanssia: basso palaa, kun tuloaste kyllästyy
        const double bD = sine(60, 0.0, 1.0, 1.0, h2);
        check(bRD - bD > -6.0, "MRG LPF/a: GAIN tuo basson takaisin (resonanssin häviö " + std::to_string(bRD - bD) + " dB, mitattu noin -4)");
        double h2c, h2d; sine(100, 0.0, 0.0, 0.5, h2c); sine(100, 0.0, 1.0, 0.5, h2d);
        check(h2d > -30.0 && h2d > h2c + 6.0, "MRG LPF/a: epäsymmetrinen kyllästys tekee parillisia harmonisia (2. harmoninen " + std::to_string(h2c) + " -> " + std::to_string(h2d) + " dB)");
        auto sawRms = [] (double res, double drive, double cut)
        {
            MrgLpfA f; f.prepare(FS, 5); f.setAnalog(0.0); f.setCutoff(cut); f.setResonance(res); f.setDrive(drive);
            const int N = 48000; double ph = 0, e = 0; const double f0 = 141.0;
            for (int i = 0; i < N; ++i)
            {
                double x = 0; for (int k = 1; k * f0 < 20000; ++k) x += std::sin(2 * kPi * k * ph) / k;
                ph += f0 / FS; ph -= std::floor(ph);
                const double y = f.process((float)(2.0 / kPi * x)); if (i >= N / 2) e += y * y;
            }
            return 10 * std::log10(e / (N / 2) + 1e-20);
        };
        const double clean = sawRms(0.0, 0.0, 3500), hot = sawRms(0.0, 1.0, 3500), hotRes = sawRms(0.8, 1.0, 3500), cleanRes = sawRms(0.76, 0.0, 3500);
        check(hot - clean > 2.0 && hot - clean < 8.0 && hotRes - clean > -3.0 && cleanRes - clean < -7.0,
              "MRG LPF/a: taso lukittuu kovalla GAINilla (saha: +" + std::to_string(hot - clean) + " dB, resonanssilla " + std::to_string(hotRes - clean)
              + " dB; ilman GAINia resonanssilla " + std::to_string(cleanRes - clean) + " dB, mitattu noin -9)");
    }
    { // 5.12.2026: viiveettömät versiot (IR3109, Polivoks, Wasp, Steiner-Parker, VCS3): viritys ja resonanssi pysyvät ylhäällä
        for (int t : { (int) cIr3109, (int) cWasp, (int) cSteiner, (int) cVcs3, (int) cMrgLpfA })
        {
            ClassicFilter f; f.prepare(FS, 7); f.setType(t);
            f.set(8000, 1.0, 0.0, 0, 0.0, 0.0);
            double fr, rms; selfOsc(f, fr, rms);
            check(rms > 0.01 && std::abs(fr / 8000.0 - 1.0) < 0.04, std::string(classicName(t)) + ": itseoskilloi 8 kHz:n cutoffilla " + std::to_string(fr) + " Hz");
        }
        auto peak = [] (double cut) {
            ClassicFilter f; f.prepare(FS, 7); f.setType(cIr3109); f.set(cut, 0.8, 0.0, 0, 0.0, 0.0);
            double best = -200; for (double fr = cut * 0.8; fr < cut * 1.25; fr *= 1.02) best = std::max(best, sineGain(f, fr, 0.003)); return best; };
        const double p300 = peak(300), p8k = peak(8000);
        check(p300 > 20.0 && std::abs(p300 - p8k) < 2.0, "IR3109: resonanssi sama 300 Hz:ssä ja 8 kHz:ssä (" + std::to_string(p300) + " / " + std::to_string(p8k) + " dB)");
    }
    { // ylinäytteistin: estokaista, läpäisykaista ja tasan 31 näytteen viive
        Oversampler2x u; std::vector<double> h;
        for (int i = 0; i < 80; ++i) { double a, b; u.upsample(i == 0 ? 1.0 : 0.0, a, b); h.push_back(a); h.push_back(b); }
        auto mag = [&](double fr) { std::complex<double> H = 0; for (size_t n = 0; n < h.size(); ++n) H += h[n] * std::polar(1.0, -2 * kPi * fr / (2 * FS) * (double) n); return 20 * std::log10(std::abs(H) / 2 + 1e-15); };
        double stop = -300; for (double fr = 28000; fr <= 48000; fr += 100) stop = std::max(stop, mag(fr));
        check(stop < -75.0 && std::abs(mag(20000)) < 0.05, "Oversampler2x: estokaista 28 kHz:stä " + std::to_string(stop) + " dB, 20 kHz " + std::to_string(mag(20000)) + " dB");
        Oversampler2x a, d; double err = 0;
        for (int i = 0; i < 4000; ++i) { double p, q; a.upsample(std::sin(2 * kPi * 1000 * i / FS), p, q); const double y = d.downsample(p, q);
            if (i > 200) err = std::max(err, std::abs(y - std::sin(2 * kPi * 1000 * (i - Oversampler2x::latency()) / FS))); }
        check(err < 1e-4, "Oversampler2x: viive tasan latency() näytettä (virhe " + std::to_string(err) + ")");
    }
    { // 4x-ylinäytteistys: viive on tasan latency() (37) ja 2x-tilassa 31; VCS3 ja Polivoks ovat oletuksena 4x
        for (int hq = 0; hq < 2; ++hq)
        {
            SemSvf f; f.setOversampling(hq ? 4 : 2); f.prepare(FS, 3); f.setAnalog(0.0); f.setCutoff(20000); f.setResonance(0.0); f.setMode(0);
            double err = 0; const int lat = f.latency();
            for (int i = 0; i < 6000; ++i) { const float y = f.process((float)(0.2 * std::sin(2 * kPi * 300 * i / FS)));
                if (i > 3000) err = std::max(err, std::abs(y - 0.2 * std::sin(2 * kPi * 300 * (i - lat) / FS))); }
            check(lat == (hq ? 37 : 31) && err < 2e-3, std::string(hq ? "4x" : "2x") + ": viive " + std::to_string(lat) + " näytettä (virhe " + std::to_string(err) + ")");
        }
        Vcs3 v; Polivoks pv;
        check(v.oversampling() == 4 && pv.oversampling() == 4 && MoogLadder().oversampling() == 2, "VCS3 ja Polivoks 4x oletuksena, muut 2x");
        ClassicFilter c; c.prepare(FS, 3); c.setType(cVcs3); const int lv = c.latency(); c.setType(cMoog); const int lm = c.latency(); c.setHq(true); const int lh = c.latency();
        check(lv == 37 && lm == 31 && lh == 37, "ClassicFilter: viive tyypin ja laatutilan mukaan (" + std::to_string(lv) + ", " + std::to_string(lm) + ", " + std::to_string(lh) + ")");
    }
    { // analogisuus: eri siemenet = eri yksilöt; analogisuus 0 = käytännössä samat
        auto diff = [](double analog) {
            MoogLadder a, b; a.prepare(FS, 1); b.prepare(FS, 2);
            for (auto* f : { &a, &b }) { f->setCutoff(800); f->setResonance(0.8); f->setAnalog(analog); }
            double d = 0, e = 0;
            for (int i = 0; i < 48000; ++i) { const float x = (float)(0.3 * std::sin(2 * kPi * 700 * i / FS)); const float ya = a.process(x), yb = b.process(x); d += (ya - yb) * (ya - yb); e += ya * ya; }
            return 10 * std::log10(d / e + 1e-20); };
        const double d1 = diff(1.0), d0 = diff(0.0);
        check(d1 > -40 && d0 < d1 - 20, "analogisuus: yksilöt eroavat (" + std::to_string(d1) + " dB), ideaalisina samat (" + std::to_string(d0) + " dB)");
    }
    { // Z-plane: morph muuttaa muotoa (vokaalikuutio: 800 Hz:n piikki A:ssa, ei U:ssa)
        auto at = [](double morph, double freq) {
            ZPlane z; z.prepare(FS); z.setMode(0); z.setCutoff(1000); z.setResonance(0.5); z.setMorph(morph);
            double e = 0; for (int i = 0; i < 24000; ++i) { const float y = z.process((float)(0.05 * std::sin(2 * kPi * freq * i / FS))); if (i > 12000) e += y * y; }
            return 10 * std::log10(e + 1e-20); };
        const double a = at(0.0, 800) - at(1.0, 800);
        check(a > 6, "Z-plane: morph A -> U siirtää 800 Hz:n formanttia (" + std::to_string(a) + " dB)");
    }
    { // Z-plane 2: kaikki kuutiot vakaita (morph ja drive liikkuvat), Dissonanssi A tasainen, Harmoninen kampa seuraa nuottia
        bool ok = true; double worst = 0;
        for (int c = 0; c < ZPlane::numCubes(); ++c)
        {
            ZPlane z; z.prepare(FS); z.setMode(c); z.setResonance(1.0); z.setDrive(1.0); z.setCutoff(500);
            for (int i = 0; i < 48000; ++i)
            {
                z.setMorph(0.5 + 0.5 * std::sin(i * 0.0005));
                const float y = z.process((float)(0.9 * ((i % 200) < 100 ? 1 : -1)), 2.0 * std::sin(i * 0.001));
                ok &= std::isfinite(y); worst = std::max(worst, (double)std::abs(y));
            }
        }
        check(ok && worst < 2.0, "Z-plane 2: kaikki " + std::to_string(ZPlane::numCubes()) + " kuutiota vakaita (huippu " + std::to_string(worst) + ")");
        auto gainAt = [](int cube, double morph, double cut, double freq) {
            ZPlane z; z.prepare(FS); z.setMode(cube); z.setResonance(0.5); z.setCutoff(cut); z.setMorph(morph);
            double e = 0; for (int i = 0; i < 24000; ++i) { const float y = z.process((float)(0.05 * std::sin(2 * kPi * freq * i / FS))); if (i > 12000) e += y * y; }
            return 10 * std::log10(e / 12000 / (0.05 * 0.05 / 2) + 1e-20); };
        double flat = 0; for (double f : { 200.0, 1000.0, 3000.0 }) flat = std::max(flat, std::abs(gainAt(7, 0.0, 1000, f)));
        check(flat < 1.0, "Z-plane Dissonanssi: morph 0 on tasainen (poikkeama " + std::to_string(flat) + " dB)");
        const double onH = gainAt(8, 0.0, 220, 660), offH = gainAt(8, 0.0, 220, 550);
        check(onH > offH + 10, "Z-plane Harmoninen kampa: cutoff = nuotti 220 Hz korostaa 3. yläsäveltä (" + std::to_string(onH) + " vs " + std::to_string(offH) + " dB)");
    }
    { // verhonseuraaja: kova tulo -> iso siirto, hiljaisuus -> palaa
        EnvFollower e; e.prepare(FS); e.set(3, 100, 0.8, 4.0);
        double loud = 0; for (int i = 0; i < 9600; ++i) loud = e.process(0.8 * std::sin(i * 0.05));
        double quiet = 0; for (int i = 0; i < 48000; ++i) quiet = e.process(0.0);
        check(loud > 2.0 && quiet < 0.1, "verhonseuraaja: " + std::to_string(loud) + " okt kovalla, " + std::to_string(quiet) + " hiljaa");
    }
    { // audio-FM: cutoffin modulointi 300 Hz:llä tuottaa sivukaistat 500 ± 300 Hz
        MoogLadder m; m.prepare(FS, 3); m.setCutoff(700); m.setResonance(0.3); m.setAnalog(0);
        std::complex<double> s = 0, c = 0;
        for (int i = 0; i < 48000; ++i)
        {
            const float y = m.process((float)(0.2 * std::sin(2 * kPi * 500 * i / FS)), 1.5 * std::sin(2 * kPi * 300 * i / FS));
            if (i > 24000) { s += (double)y * std::polar(1.0, -2 * kPi * 800 * i / FS); c += (double)y * std::polar(1.0, -2 * kPi * 500 * i / FS); }
        }
        const double side = 20 * std::log10(std::abs(s) / std::abs(c));
        check(side > -30, "audio-FM: sivukaista 800 Hz " + std::to_string(side) + " dB kantajasta");
    }
    { // Serge: ping soi cutoffin taajuudella
        SergeVcfq s; s.prepare(FS, 1); s.setCutoff(440); s.setResonance(0.85); s.setMode(0);
        s.ping(1.0);
        std::vector<float> y(24000); for (auto& v : y) v = s.process(0.0f);
        int z = 0; for (size_t i = 4800; i < y.size(); ++i) if (y[i - 1] < 0 && y[i] >= 0) ++z;
        const double fr = z * FS / (y.size() - 4800);
        double e = 0; for (size_t i = 12000; i < y.size(); ++i) e += y[i] * y[i];
        check(std::abs(fr - 440) < 15 && e > 1e-6, "Serge: ping soi " + std::to_string(fr) + " Hz");
    }
    std::printf(fails ? "\n%d testiä epäonnistui\n" : "\nkaikki ok\n", fails);
    return fails ? 1 : 0;
}
