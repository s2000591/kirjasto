// Klassikkosuodinten ääninäytteet (samples/c*.mp3:t tehdään näistä WAVeista).
// g++ -std=c++17 -O2 -I../include render_classics.cpp -o render_classics && ./render_classics <kansio>
#include "Classics.h"
#include <cstdio>
#include <cstdint>
#include <vector>
#include <random>
#include <string>
#include <functional>
#include <memory>

static const double FS = 48000.0;
using Buf = std::vector<float>;

static void writeWav(const std::string& path, Buf x)
{
    float pk = 0; for (float s : x) pk = std::max(pk, std::abs(s));
    const float norm = pk > 0 ? 0.8f / pk : 1.f;   // every example normalised to -2 dBFS
    FILE* f = std::fopen(path.c_str(), "wb");
    if (!f) { std::perror(path.c_str()); return; }
    auto w32 = [&](uint32_t v) { std::fwrite(&v, 4, 1, f); };
    auto w16 = [&](uint16_t v) { std::fwrite(&v, 2, 1, f); };
    uint32_t n = (uint32_t)x.size();
    std::fwrite("RIFF", 1, 4, f); w32(36 + n * 2); std::fwrite("WAVEfmt ", 1, 8, f);
    w32(16); w16(1); w16(1); w32((uint32_t)FS); w32((uint32_t)FS * 2); w16(2); w16(16);
    std::fwrite("data", 1, 4, f); w32(n * 2);
    for (float s : x) { int v = (int)std::lround(std::clamp(s * norm, -1.f, 1.f) * 32767.f); w16((uint16_t)(int16_t)v); }
    std::fclose(f);
    std::printf("wrote %s (peak before normalise %.2f)\n", path.c_str(), pk);
}

struct Saw {
    double ph = 0, inc = 0;
    void setFreq(double f) { inc = f / FS; }
    static double blep(double t, double dt) {
        if (t < dt) { t /= dt; return t + t - t * t - 1.0; }
        if (t > 1.0 - dt) { t = (t - 1.0) / dt; return t * t + t + t + 1.0; }
        return 0.0;
    }
    double next() { double v = 2.0 * ph - 1.0 - blep(ph, inc); ph += inc; if (ph >= 1) ph -= 1; return v; }
};

// (input sample, cutoff Hz, time s) -> output
using Proc = std::function<float(float, double, double)>;

// 16th-note goa bassline at 145 BPM, per-note cutoff envelope + slow sweep up & down.
static Buf goaBass(Proc p, double seconds = 6.0, double baseCut = 150, double envAmt = 2.5)
{
    const int notes[16] = { 0, 0, 12, 0, 0, 7, 0, 12, 0, 0, 10, 0, 0, 12, 3, 0 };
    const double step = 60.0 / 145.0 / 4.0;
    Saw saw; Buf out;
    for (int i = 0; i < (int)(seconds * FS); ++i) {
        double t = i / FS; int st = (int)(t / step); double tin = t - st * step;
        saw.setFreq(43.65 * std::pow(2.0, notes[st % 16] / 12.0));
        double amp = tin < step * 0.85 ? 1.0 : 0.0;
        double sweep = 0.5 - 0.5 * std::cos(2 * kh::kPi * t / seconds);
        double cut = baseCut * std::pow(2.0, 3.5 * sweep + envAmt * std::exp(-tin / 0.06));
        out.push_back(p((float)(0.5 * amp * saw.next()), cut, t));
    }
    return out;
}

// 303-tyylinen acid-linja: 16 askelta, aksentit ja slidet. Aksentti = kovempi
// ja lyhyempi, korkeampi suodinpyyhkäisy, joka kasautuu peräkkäisillä
// aksenteilla (accent sweep). Slide = gate auki seuraavaan + sävelliuku.
static Buf acidLine(Proc p, double seconds = 8.0, double baseCut = 180, double envOct = 3.0)
{
    const int    note[16]   = { 0, 12, 0, 3, 0, 15, 12, 0, 7, 0, 10, 12, 0, 3, 5, 0 };
    const bool   acc[16]    = { 1, 0, 0, 1, 0, 1, 1, 0, 0, 0, 1, 1, 1, 0, 0, 0 };
    const bool   slide[16]  = { 0, 1, 0, 0, 0, 1, 0, 0, 1, 0, 0, 1, 0, 0, 1, 0 };
    const double step = 60.0 / 138.0 / 4.0;
    Saw saw; Buf out; double pitch = note[0], env = 0, accCap = 0;
    int last = -1;
    for (int i = 0; i < (int)(seconds * FS); ++i) {
        double t = i / FS; int st = (int)(t / step); double tin = t - st * step; int s16 = st % 16;
        if (st != last) {
            const bool tied = slide[(st + 15) % 16];
            if (!tied) env = 1.0;
            if (acc[s16]) accCap += 0.5 * (1.0 - accCap);
            last = st;
        }
        pitch += (note[s16] - pitch) * (slide[(st + 15) % 16] ? 0.0012 : 1.0);
        saw.setFreq(43.65 * std::pow(2.0, pitch / 12.0));
        const double dec = acc[s16] ? 0.2 : 0.5;
        env *= std::exp(-1.0 / (dec * 0.25 * FS));
        accCap *= std::exp(-1.0 / (0.35 * FS));
        const bool gate = tin < step * 0.6 || slide[s16];
        const double amp = gate ? (acc[s16] ? 1.0 : 0.65) : 0.0;
        const double sweep = 0.5 - 0.5 * std::cos(2 * kh::kPi * t / seconds);
        const double cut = baseCut * std::pow(2.0, 2.5 * sweep + envOct * env + (acc[s16] ? 1.8 * accCap : 0.0));
        out.push_back(p((float)(0.5 * amp * saw.next()), cut, t));
    }
    return out;
}

// Slow pad: detuned saws playing a minor chord, cutoff sweeps slowly.
static Buf pad(Proc p, double seconds = 8.0)
{
    const double freqs[] = { 110.0, 130.81, 164.81, 220.0 };
    std::vector<Saw> saws;
    for (double f : freqs) for (double d : { -0.12, 0.0, 0.13 }) { Saw s; s.setFreq(f * std::pow(2.0, d / 12.0)); s.ph = (saws.size() * 0.37); s.ph -= std::floor(s.ph); saws.push_back(s); }
    Buf out;
    for (int i = 0; i < (int)(seconds * FS); ++i) {
        double t = i / FS, x = 0;
        for (auto& s : saws) x += s.next();
        double env = std::min(1.0, t / 1.0) * std::min(1.0, (seconds - t) / 1.0);
        double cut = 200.0 * std::pow(2.0, 4.0 * (0.5 - 0.5 * std::cos(2 * kh::kPi * t / seconds)));
        out.push_back(p((float)(0.12 * env * x), cut, t));
    }
    return out;
}


int main(int argc, char** argv)
{
    const std::string dir = argc > 1 ? argv[1] : ".";
    using namespace kh;
    // 1) acid-linja jokaisen suotimen läpi (reso 0.8, drive 0.35)
    const char* file[] = { "c01_moog", "c02_sem", "c03_ms20", "c04_ir3109", "c05_polivoks", "c06_wasp", "c07_steiner_parker", "c08_vcs3", "c09_zplane", "c10_serge" };
    for (int t = 0; t <= cSerge; ++t)   // c01-c10; uudemmat tyypit (MS-20 OTA, MRG LPF/a) ovat erikoisdemoissa
    {
        auto f = std::make_shared<ClassicFilter>(); f->prepare(FS, 11); f->setType(t);
        const int mode = t == cSerge ? 1 : 0;
        auto b = acidLine([f, t, mode](float x, double cut, double tt) {
            const double morph = 0.5 - 0.5 * std::cos(2 * kPi * tt / 8.0);
            f->set(t == cZPlane ? cut * 2.0 : cut, t == cSem ? 0.85 : (t == cSerge ? 0.6 : 0.8), 0.35, mode, t == cSem ? 0.0 : morph, 0.6);
            return f->process(x); }, 8.0);
        writeWav(dir + "/" + file[t] + "_acid.wav", b);
    }
    // 2) erikoisdemot
    {   // MS-20 kirkuu: resonanssi nousee itseoskillointiin asti
        auto f = std::make_shared<Korg35>(); f->prepare(FS, 3);
        auto b = acidLine([f](float x, double cut, double tt) { f->setCutoff(cut); f->setResonance(0.6 + 0.42 * tt / 8.0); f->setDrive(0.6); return f->process(x); }, 8.0);
        writeWav(dir + "/c11_ms20_kirkuu.wav", b);
    }
    {   // MRG LPF/a: sama acid-linja kuin c01-c10 (reso 0,8, GAIN 0,35)
        auto f = std::make_shared<MrgLpfA>(); f->prepare(FS, 11); f->setAnalog(0.6);
        auto b = acidLine([f](float x, double cut, double) { f->setCutoff(cut); f->setResonance(0.8); f->setDrive(0.35); return f->process(2.0f * x); }, 8.0);
        writeWav(dir + "/c19_mrg_lpfa_acid.wav", b);
    }
    {   // MRG LPF/a: GAIN nousee nollasta täysille: ohut ja piikikäs -> basso palaa, taso lukittuu, resonanssi loivenee
        auto f = std::make_shared<MrgLpfA>(); f->prepare(FS, 11); f->setAnalog(0.6);
        Buf b = acidLine([f](float x, double cut, double tt) { f->setCutoff(cut); f->setResonance(0.85); f->setDrive(std::min(1.0, tt / 10.0)); return f->process(2.0f * x); }, 12.0);
        writeWav(dir + "/c20_mrg_lpfa_gain.wav", b);
    }
    {   // Polivoks: ryskäävä resonanssi ja kova drive
        auto f = std::make_shared<Polivoks>(); f->prepare(FS, 5);
        auto b = acidLine([f](float x, double cut, double) { f->setCutoff(cut); f->setResonance(0.97); f->setDrive(0.8); return f->process(x); }, 8.0);
        writeWav(dir + "/c12_polivoks_rysky.wav", b);
    }
    {   // SEM: LP -> lovi -> HP -pyyhkäisy padilla
        auto f = std::make_shared<SemSvf>(); f->prepare(FS, 2);
        auto b = pad([f](float x, double, double tt) { f->setCutoff(900); f->setResonance(0.75); f->setMode(-1); f->setMorph(0.5 - 0.5 * std::cos(2 * kPi * tt / 8.0)); return f->process(x); }, 8.0);
        writeWav(dir + "/c13_sem_lovipyyhkaisy.wav", b);
    }
    {   // Z-plane: vokaalikuutio morphaa padilla
        auto f = std::make_shared<ZPlane>(); f->prepare(FS); f->setMode(0);
        auto b = pad([f](float x, double, double tt) { f->setCutoff(1000); f->setResonance(0.6); f->setMorph(0.5 - 0.5 * std::cos(2 * kPi * tt / 4.0)); return f->process(x); }, 8.0);
        writeWav(dir + "/c14_zplane_vokaalimorph.wav", b);
    }
    {   // Serge VCFQ pingattuna: suodin soi kuin resonaattori
        auto f = std::make_shared<SergeVcfq>(); f->prepare(FS, 9); f->setResonance(0.85); f->setMode(0);
        const double step = 60.0 / 138.0 / 4.0; const double nts[8] = { 0, 7, 12, 3, 10, 7, 15, 5 };
        Buf b; for (int i = 0; i < (int)(8 * FS); ++i) { const double t = i / FS; const int st = (int)(t / step);
            f->setCutoff(220.0 * std::pow(2.0, nts[st % 8] / 12.0)); if (i == (int)std::lround(st * step * FS)) f->ping(st % 4 == 0 ? 1.0 : 0.5);
            b.push_back(f->process(0.0f)); }
        writeWav(dir + "/c15_serge_ping.wav", b);
    }
    {   // Mu-Tron: verhonseuraaja avaa Steiner-Parkerin BP-tilaa (autowah)
        auto f = std::make_shared<SteinerParker>(); f->prepare(FS, 4); f->setMode(1);
        auto e = std::make_shared<EnvFollower>(); e->prepare(FS); e->set(3, 180, 0.6, 3.5);
        auto b = goaBass([f, e](float x, double, double) { f->setCutoff(250); f->setResonance(0.75); return f->process(0.3f * x, e->process(x)) * 2.0f; }, 6.0);
        writeWav(dir + "/c16_mutron_autowah.wav", b);
    }
    {   // audio-FM: Moogin cutoffia moduloidaan nuotin taajuudella (metallinen)
        auto f = std::make_shared<MoogLadder>(); f->prepare(FS, 8);
        auto ph = std::make_shared<double>(0.0);
        auto b = acidLine([f, ph](float x, double cut, double tt) { *ph += 87.3 / FS; f->setCutoff(cut); f->setResonance(0.6);
            const double depth = 2.5 * (0.5 - 0.5 * std::cos(2 * kPi * tt / 8.0)); return f->process(x, depth * std::sin(2 * kPi * *ph)); }, 8.0);
        writeWav(dir + "/c17_moog_audio_fm.wav", b);
    }
    {   // VCS3 itseoskilloi ja ajelehtii: avaruusääni
        auto f = std::make_shared<Vcs3>(); f->prepare(FS, 6); f->setResonance(1.0); f->setAnalog(1.0);
        Buf b; for (int i = 0; i < (int)(8 * FS); ++i) { const double t = i / FS; f->setCutoff(300.0 * std::pow(2.0, 3.0 * (0.5 - 0.5 * std::cos(2 * kPi * t / 8.0)) + 0.15 * std::sin(2 * kPi * 0.3 * t)));
            b.push_back(f->process(i < 20 ? 0.3f : 0.0f)); }
        writeWav(dir + "/c18_vcs3_avaruus.wav", b);
    }
    // 3) Z-plane 2: uudet kuutiot liikkeessä
    {   // Vesipisara: kohinaiskut, morph laskee jokaisella iskulla (BroadRes-henkinen pisara)
        auto z = std::make_shared<ZPlane>(); z->prepare(FS); z->setMode(5); z->setResonance(0.8);
        std::mt19937 rng(3); std::uniform_real_distribution<double> U(-1, 1);
        const double step = 60.0 / 140.0 / 4.0; const double cuts[8] = { 1000, 0, 1500, 700, 0, 2000, 1000, 0 };
        Buf b; for (int i = 0; i < (int)(8 * FS); ++i) { const double t = i / FS; const int st = (int)(t / step); const double tin = t - st * step;
            const double c = cuts[st % 8]; const double x = c > 0 ? U(rng) * std::exp(-tin / 0.006) : 0.0;
            z->setCutoff(c > 0 ? c : 1000); z->setMorph(std::exp(-tin / 0.05)); b.push_back(z->process((float)x)); }
        writeWav(dir + "/z01_vesipisara.wav", b);
    }
    {   // Metallikello: padi, morph liikkuu hitaasti
        auto z = std::make_shared<ZPlane>(); z->prepare(FS); z->setMode(6); z->setResonance(0.7); z->setDrive(0.2);
        auto b = pad([z](float x, double, double tt) { z->setCutoff(700); z->setMorph(0.5 - 0.5 * std::cos(2 * kPi * tt / 4.0)); return z->process(x); }, 8.0);
        writeWav(dir + "/z02_metallikello.wav", b);
    }
    {   // Dissonanssi: tasaisesta riitasointuun ja takaisin
        auto z = std::make_shared<ZPlane>(); z->prepare(FS); z->setMode(7); z->setResonance(0.8);
        auto b = pad([z](float x, double, double tt) { z->setCutoff(600); z->setMorph(0.5 - 0.5 * std::cos(2 * kPi * tt / 8.0)); return z->process(x); }, 8.0);
        writeWav(dir + "/z03_dissonanssi.wav", b);
    }
    {   // Harmoninen kampa: cutoff seuraa nuottia, morph kaikista yläsävelistä parittomiin
        auto z = std::make_shared<ZPlane>(); z->prepare(FS); z->setMode(8); z->setResonance(0.8);
        const double step = 1.0; const double nts[8] = { 0, 3, 7, 5, 0, -2, 3, 0 };
        Saw saw; Buf b; for (int i = 0; i < (int)(8 * FS); ++i) { const double t = i / FS; const int st = (int)(t / step);
            const double f = 110.0 * std::pow(2.0, nts[st % 8] / 12.0); saw.setFreq(f); z->setCutoff(f);
            z->setMorph(0.5 - 0.5 * std::cos(2 * kPi * t / 2.0)); b.push_back(z->process((float)(0.3 * saw.next()))); }
        writeWav(dir + "/z04_harmoninen_kampa.wav", b);
    }
    {   // Partaterä: acid-linja, suodinverho ohjaa morphia, drive
        auto z = std::make_shared<ZPlane>(); z->prepare(FS); z->setMode(9); z->setResonance(0.75); z->setDrive(0.4);
        auto b = acidLine([z](float x, double cut, double) { z->setCutoff(600); z->setMorph(std::clamp(std::log2(cut / 180.0) / 6.0, 0.0, 1.0)); return z->process(x); }, 8.0);
        writeWav(dir + "/z05_partatera.wav", b);
    }
    {   // Radiokaaos: padi, morph nopeasti edestakaisin
        auto z = std::make_shared<ZPlane>(); z->prepare(FS); z->setMode(10); z->setResonance(0.7); z->setDrive(0.3);
        auto b = pad([z](float x, double, double tt) { z->setCutoff(1000); z->setMorph(0.5 + 0.5 * std::sin(2 * kPi * 0.7 * tt)); return z->process(x); }, 8.0);
        writeWav(dir + "/z06_radiokaaos.wav", b);
    }
    return 0;
}
