// 4-napainen ZDF/TPT-kaskadifiltteri napamiksauksella (Xpander-periaate).
//
// Neljä identtistä yksinapaista TPT-astetta, resonanssi takaisinkytketään 4. asteelta.
// Takaisinkytkentäsilmukka ratkaistaan suljetussa muodossa (zero-delay feedback),
// joten filtteri pysyy vakaana nopeassakin modulaatiossa. Saturaatio tehdään
// silmukan sisäänmenoon, mikä rajoittaa itseoskillaation amplitudin luonnollisesti.
//
// Moodit saadaan miksaamalla sisäänmenoa u ja asteiden lähtöjä y1..y4. Kun p = 1/(1+s):
//   LP4 = p^4, LP2 = p^2, HP2 = (1-p)^2, HP4 = (1-p)^4,
//   BP2 = 2p(1-p), BP4 = 4p^2(1-p)^2,
//   Notch2 = 1-2p+2p^2       = (s^2+1)/(s+1)^2    (todellinen lovi cutoffissa)
//   Notch4 = (1-2p+2p^2)^2   = (s^2+1)^2/(s+1)^4
//   2P-4P  = p^2 - p^4       (Synchrodyne Expandin "2P-4P" -tyylinen laaja kaistanpäästö)
//
// Grit: switched-capacitor-filtterin luonne. Filtterin sisäänmeno näytteistetään
// kellolla f_clk = cutoff * ratio (50:1 tai 100:1) ja mukaan sekoitetaan hieman
// kellovuotoa. Matalilla cutoffeilla tämä kuuluu karkeutena ja aliasointina.
#pragma once

#include "Util.h"

namespace pll {

class LadderFilter {
public:
    enum class Mode { LP4 = 0, LP2, BP4, BP2, HP4, HP2, Notch2, Notch4, BP2minus4, Count };

    void prepare(float sampleRate)
    {
        sampleRate_ = sampleRate;
        reset();
    }

    void reset()
    {
        for (float& s : s_)
            s = 0.0f;
        clockPhase_ = 0.0f;
        held_ = 0.0f;
    }

    void setCutoff(float hz)
    {
        cutoff_ = clampf(hz, 5.0f, sampleRate_ * 0.45f);
        g_ = std::tan(kPi * cutoff_ / sampleRate_);
    }
    // 0..1 (yli 1 = varma itseoskillaatio)
    void setResonance(float r) { k_ = 4.0f * clampf(r, 0.0f, 1.2f); }
    void setMode(Mode m) { mode_ = m; }
    void setDrive(float d) { drive_ = std::max(d, 0.05f); }
    void setGrit(float g01) { grit_ = clampf(g01, 0.0f, 1.0f); }
    void setClockRatio(float ratio) { ratio_ = std::max(ratio, 1.0f); }

    float cutoff() const { return cutoff_; }

    float process(float in)
    {
        // --- Grit: switched-capacitor-näytteistys ---
        if (grit_ > 0.0f) {
            const float clockHz = cutoff_ * ratio_;
            const float dt = clockHz / sampleRate_;
            clockPhase_ += dt;
            if (clockPhase_ >= 1.0f) {
                clockPhase_ -= std::floor(clockPhase_);
                held_ = in;
            } else if (dt >= 1.0f) {
                held_ = in;
            }
            const float bleed = (clockPhase_ < 0.5f ? 1.0f : -1.0f) * 0.02f;
            in = lerpf(in, held_, grit_) + bleed * grit_;
        }

        const float g = g_;
        const float G = g / (1.0f + g);
        const float inv1g = 1.0f / (1.0f + g);
        const float G2 = G * G, G3 = G2 * G, G4 = G3 * G;

        // y4 = G^4 u + S, missä S kokoaa tilojen vaikutuksen.
        const float S = (G3 * s_[0] + G2 * s_[1] + G * s_[2] + s_[3]) * inv1g;

        // Passband-kompensointi, jotta basso ei katoa kokonaan resonanssilla.
        const float comp = 1.0f + 0.35f * k_;
        float u = (in * comp * drive_ - k_ * S) / (1.0f + k_ * G4);
        u = softClip(u);

        float y[4];
        float x = u;
        for (int i = 0; i < 4; ++i) {
            const float v = (x - s_[i]) * G;
            y[i] = v + s_[i];
            s_[i] = y[i] + v;
            x = y[i];
        }

        float out = 0.0f;
        switch (mode_) {
        case Mode::LP4: out = y[3]; break;
        case Mode::LP2: out = y[1]; break;
        case Mode::BP4: out = 4.0f * (y[1] - 2.0f * y[2] + y[3]); break;
        case Mode::BP2: out = 2.0f * (y[0] - y[1]); break;
        case Mode::HP4: out = u - 4.0f * y[0] + 6.0f * y[1] - 4.0f * y[2] + y[3]; break;
        case Mode::HP2: out = u - 2.0f * y[0] + y[1]; break;
        case Mode::Notch2: out = u - 2.0f * y[0] + 2.0f * y[1]; break;
        case Mode::Notch4: out = u - 4.0f * y[0] + 8.0f * y[1] - 8.0f * y[2] + 4.0f * y[3]; break;
        case Mode::BP2minus4: out = 2.0f * (y[1] - y[3]); break;
        case Mode::Count:
        default: out = y[3]; break;
        }
        return out / std::max(drive_, 1.0f);
    }

private:
    float sampleRate_ = 48000.0f;
    float cutoff_ = 1000.0f;
    float g_ = 0.1f;
    float k_ = 0.0f;
    float drive_ = 1.0f;
    float grit_ = 0.0f;
    float ratio_ = 50.0f;
    Mode mode_ = Mode::LP4;
    float s_[4] = {0, 0, 0, 0};
    float clockPhase_ = 0.0f;
    float held_ = 0.0f;
};

} // namespace pll
