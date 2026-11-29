// Radio: viallinen siirtolinja, Schlappi Engineering Interstellar Radio -moduulin innoittama.
//
// Header-only C++17, ei riippuvuuksia (ei JUCEa). Kopioi tämä tiedosto toiseen projektiin
// tai lisää repo CMakella (target radio::core), ks. README.
//
// Signaalitie, kaikki sisäisesti ylinäytteistettynä (oletus 8x):
//
//   tulo ─► LÄHETIN (deltamodulaattori, kellona CARRIER) ─► 1-bittinen pulssijono
//            │                                                  │  (Häiriö kääntää bittejä)
//            │                                                  ▼
//            │           VASTAANOTIN (kellona DEMODULATOR, silmukkatyyppi TYPE)
//            │                    │  ▲ takaisinkytkentä: lähtö taajuusmoduloi demodulaattoria
//            │                    ▼  │
//            │                 TONE (alipäästö, osa silmukkaa) ─► OUT
//            └──────────────► vertailija (ERROR THRESHOLD) ─────► ERROR
//
// Kun kellot ovat samat ja selvästi yli kaksi kertaa signaalin taajuuden, lähtö muistuttaa
// tuloa. Kellojen erottaminen toisistaan tuottaa laskostumista, säröä, bittimurskaa ja
// taajuusmodulaatiota. Ilman tuloa Bias (tasajännite) saa lähettimen värähtelemään, jolloin
// laite toimii kompleksina oskillaattorina.
#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>

namespace radio {

// Vastaanottimen seurantasilmukan tyyppi (moduulin TYPE).
enum class LoopType : int {
    Delta = 0,    // tasainen askel: lähin "puhdasta" siirtoa
    Adaptive = 1, // CVSD-tyylinen kasvava askel: pumppaa ja ylireagoi
    Direct = 2,   // pulssijono suoraan alipäästön läpi: ohut, rätisevä, derivoitu
    Resonant = 3, // toisen kertaluvun silmukka: soi ja heittää yli
};
inline constexpr int kNumLoopTypes = 4;
inline constexpr const char* kLoopTypeNames[kNumLoopTypes] = {"Delta", "Adaptiivinen", "Suora", "Resonoiva"};

// Kaikki lähdöt yhdeltä näytteeltä (isäntäohjelman näytetaajuudella).
struct Frame {
    float out = 0.0f;     // palautettu ja runneltu ääni
    float error = 0.0f;   // vertailijan neliöaalto (epäsymmetrinen, bipolaarinen)
    float carrier = 0.0f; // CARRIER OUT -kello (kanttiaalto)
    float rxClock = 0.0f; // RX CLOCK OUT -kello (kanttiaalto)
};

class InterstellarRadio {
public:
    // oversample: sisäinen ylinäytteistyskerroin (1..16). Kellot voivat olla enintään
    // noin 0.45 * hostSampleRate * oversample.
    void prepare(double hostSampleRate, int oversample = 8)
    {
        hostRate_ = static_cast<float>(hostSampleRate);
        os_ = std::clamp(oversample, 1, 16);
        rate_ = hostRate_ * static_cast<float>(os_);
        // Desimointisuodin: 6. kertaluvun Butterworth noin 0.45 * hostRate.
        const float fc = std::min(0.45f * hostRate_, 20000.0f);
        static constexpr float kQ[3] = {0.5176381f, 0.7071068f, 1.9318517f};
        for (int i = 0; i < 3; ++i)
            for (auto& b : decim_[i])
                b.setLowpass(fc, kQ[i], rate_);
        reset();
    }

    void reset()
    {
        carPhase_ = rxPhase_ = 0.0f;
        txAcc_ = rxAcc_ = rxVel_ = 0.0f;
        txBit_ = rxBit_ = 1.0f;
        lineBit_ = 1.0f;
        adaptStep_ = 1.0f;
        history_ = 0;
        toneState_ = 0.0f;
        prevIn_ = 0.0f;
        dcX_ = dcY_ = 0.0f;
        for (auto& stage : decim_)
            for (auto& b : stage)
                b.reset();
        rng_ = 0x9E3779B9u ^ seed_;
    }

    // --- Säätimet ---
    // Kellojen perustaajuudet hertseinä (CARRIER FREQ, DEMODULATOR FREQ).
    void setCarrierHz(float hz) { carrierHz_ = std::max(hz, 1.0f); }
    void setDemodHz(float hz) { demodHz_ = std::max(hz, 1.0f); }
    // Tulon audiotaajuinen FM kelloihin oktaaveina tulon yksikkötasoa kohti (-4..4).
    // Moduulissa tulo on normalisoitu CV-tuloihin, kun niihin ei ole kytketty mitään.
    void setCarrierFm(float oct) { carrierFm_ = oct; }
    void setDemodFm(float oct) { demodFm_ = oct; }
    // Tulovahvistus (SIGNAL IN) ja tasajännite, joka lisätään tuloon (oskillaattoritila).
    void setInputGain(float g) { inGain_ = g; }
    void setBias(float b) { bias_ = std::clamp(b, -1.0f, 1.0f); }
    void setLoopType(LoopType t) { type_ = t; }
    // 0..1: TONE-alipäästö 150 Hz .. 20 kHz (eksponentiaalinen). Vaikuttaa myös silmukkaan.
    void setTone(float t01) { tone_ = std::clamp(t01, 0.0f, 1.0f); }
    // -1..1: ERROR-vertailijan kynnys. 0 = kohinaisin, ääripäät lähempänä tuloa.
    void setErrorThreshold(float t) { threshold_ = std::clamp(t, -1.0f, 1.0f); }
    // -1..1: lähdön takaisinkytkentä demodulaattorin taajuuteen (oktaaveja).
    // Tämä tekee vastaanottimesta oikean seurantasilmukan, ja isoilla arvoilla se karkaa.
    void setFeedback(float f) { feedback_ = std::clamp(f, -1.0f, 1.0f); }
    // 0..1: huono kuuluvuus. Kääntää satunnaisesti bittejä siirtolinjalla.
    void setNoise(float n01) { noise_ = std::clamp(n01, 0.0f, 1.0f); }
    // 0..1: lähettimen askelkoko. Pieni = hidas, nykivä seuranta (slope overload),
    // iso = karkea, rakeinen. 0.5 on "normaali".
    void setStep(float s01) { step_ = std::clamp(s01, 0.0f, 1.0f); }
    void setSeed(uint32_t s) { seed_ = s; }

    // Ulkoinen kello (moduulin CARRIER IN / DEMODULATOR IN): kun käytössä, kellon taajuus
    // ei enää riipu FM:stä. Esim. MIDI-nuotti voi ohjata kantoaaltoa melodisesti.
    void setExternalCarrier(bool on, float hz = 0.0f) { extCarrier_ = on; extCarrierHz_ = hz; }
    void setExternalDemod(bool on, float hz = 0.0f) { extDemod_ = on; extDemodHz_ = hz; }

    float currentCarrierHz() const { return lastCarHz_; }
    float currentDemodHz() const { return lastRxHz_; }

    // Käsittelee yhden näytteen isännän näytetaajuudella ja palauttaa kaikki lähdöt.
    Frame processFrame(float in)
    {
        if (!std::isfinite(in))
            in = 0.0f;
        const float x1 = in * inGain_ + bias_;
        const float x0 = prevIn_;
        prevIn_ = x1;
        const float invOs = 1.0f / static_cast<float>(os_);
        const float maxHz = 0.45f * rate_;
        const float toneHz = 150.0f * std::pow(20000.0f / 150.0f, tone_);
        const float toneA = 1.0f - std::exp(-6.2831853f * std::min(toneHz, 0.45f * rate_) / rate_);
        const float flipProb = noise_ * noise_ * 0.25f;
        // Lähettimen jyrkkyysraja: taajuusvaste noin 300 Hz .. 12 kHz täydellä tasolla.
        const float slope = 6.2831853f * 300.0f * std::pow(40.0f, step_);

        Frame acc;
        for (int k = 0; k < os_; ++k) {
            const float t = static_cast<float>(k + 1) * invOs;
            const float x = x0 + (x1 - x0) * t;

            // --- Kellot ---
            float carHz = extCarrier_ ? extCarrierHz_ : carrierHz_ * fastExp2(clampf(carrierFm_ * x, -8.0f, 8.0f));
            carHz = clampf(carHz, 1.0f, maxHz);
            float rxHz = extDemod_ ? extDemodHz_
                                   : demodHz_ * fastExp2(clampf(demodFm_ * x + 3.0f * feedback_ * toneState_, -8.0f, 8.0f));
            rxHz = clampf(rxHz, 1.0f, maxHz);
            lastCarHz_ = carHz;
            lastRxHz_ = rxHz;

            // --- Lähetin: deltamodulaattori ---
            carPhase_ += carHz / rate_;
            if (carPhase_ >= 1.0f) {
                carPhase_ -= std::floor(carPhase_);
                txBit_ = (x >= txAcc_) ? 1.0f : -1.0f;
                const float txStep = std::min(slope / carHz, 1.0f);
                txAcc_ = clampf(txAcc_ * leakFor(carHz, 8.0f) + txBit_ * txStep, -2.0f, 2.0f);
                lineBit_ = txBit_;
                if (flipProb > 0.0f && nextRandom() < flipProb)
                    lineBit_ = -lineBit_;
            }

            // --- Vastaanotin ---
            rxPhase_ += rxHz / rate_;
            if (rxPhase_ >= 1.0f) {
                rxPhase_ -= std::floor(rxPhase_);
                rxBit_ = lineBit_;
                // Askel on mitoitettu lähettimen kellon mukaan: jos demodulaattori käy eri
                // tahtia, signaali venyy, kutistuu ja leikkautuu kiskoihin.
                const float base = std::min(slope / carrierHz_, 1.0f);
                switch (type_) {
                case LoopType::Delta:
                    rxAcc_ = rxAcc_ * leakFor(rxHz, 25.0f) + rxBit_ * base;
                    break;
                case LoopType::Adaptive: {
                    history_ = ((history_ << 1) | (rxBit_ > 0.0f ? 1u : 0u)) & 7u;
                    const bool run = history_ == 0u || history_ == 7u;
                    adaptStep_ = clampf(run ? adaptStep_ * 1.6f : adaptStep_ * 0.85f, 0.25f, 12.0f);
                    rxAcc_ = rxAcc_ * leakFor(rxHz, 40.0f) + rxBit_ * base * adaptStep_;
                    break;
                }
                case LoopType::Direct:
                    rxAcc_ = rxBit_ * 0.6f;
                    break;
                case LoopType::Resonant: {
                    // Kiihtyvyys bitistä, vaimennus TONE-suodatetusta lähdöstä: TONE on osa silmukkaa.
                    const float w = clampf(rxHz / carrierHz_, 0.05f, 4.0f);
                    rxVel_ = rxVel_ * 0.97f + rxBit_ * base * 0.35f * w - (toneState_ - rxAcc_) * 0.02f;
                    rxAcc_ = (rxAcc_ + rxVel_) * leakFor(rxHz, 25.0f);
                    break;
                }
                }
                rxAcc_ = clampf(rxAcc_, -1.6f, 1.6f); // kiskot
            }

            // --- TONE ---
            toneState_ += toneA * (rxAcc_ - toneState_);
            if (!std::isfinite(toneState_))
                toneState_ = 0.0f;

            // --- ERROR-vertailija ---
            const float cmp = (1.0f - std::fabs(threshold_)) * (toneState_ - x) + threshold_ * x;
            const float err = cmp > 0.0f ? 1.0f : -0.6f;

            float out = toneState_, e = err;
            float c = carPhase_ < 0.5f ? 1.0f : -1.0f;
            float r = rxPhase_ < 0.5f ? 1.0f : -1.0f;
            out = decimate(0, out);
            e = decimate(1, e);
            c = decimate(2, c);
            r = decimate(3, r);
            if (k == os_ - 1) {
                acc.out = out;
                acc.error = e;
                acc.carrier = c;
                acc.rxClock = r;
            }
        }
        // Tasajännitteen poisto pääulostulosta (Bias jättäisi muuten DC:tä).
        const float y = acc.out - dcX_ + 0.9985f * dcY_;
        dcX_ = acc.out;
        dcY_ = std::isfinite(y) ? y : 0.0f;
        acc.out = dcY_;
        return acc;
    }

    // Kätevä yksikanavainen käsittely: lähtöjen summa annetuilla tasoilla.
    float process(float in, float outLevel = 1.0f, float errorLevel = 0.0f, float carrierLevel = 0.0f,
                  float rxClockLevel = 0.0f)
    {
        const Frame f = processFrame(in);
        return f.out * outLevel + f.error * errorLevel + f.carrier * carrierLevel + f.rxClock * rxClockLevel;
    }

private:
    struct Biquad {
        float b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0, z1 = 0, z2 = 0;
        void setLowpass(float fc, float q, float fs)
        {
            const float w = 6.2831853f * fc / fs;
            const float cw = std::cos(w), alpha = std::sin(w) / (2.0f * q);
            const float a0 = 1.0f + alpha;
            b0 = (1.0f - cw) * 0.5f / a0;
            b1 = (1.0f - cw) / a0;
            b2 = b0;
            a1 = -2.0f * cw / a0;
            a2 = (1.0f - alpha) / a0;
        }
        void reset() { z1 = z2 = 0.0f; }
        float process(float x)
        {
            const float y = b0 * x + z1;
            z1 = b1 * x - a1 * y + z2;
            z2 = b2 * x - a2 * y;
            return y;
        }
    };

    float decimate(int ch, float v)
    {
        if (os_ == 1)
            return v;
        for (int i = 0; i < 3; ++i)
            v = decim_[i][ch].process(v);
        return v;
    }

    static float clampf(float v, float lo, float hi) { return v < lo ? lo : (v > hi ? hi : v); }
    static float fastExp2(float v) { return std::exp2(v); }
    // Integraattorin vuoto kellojaksoa kohti, jotta vuodon aikavakio (hertseinä) ei riipu kellosta.
    static float leakFor(float clockHz, float cornerHz) { return 1.0f - std::min(6.2831853f * cornerHz / clockHz, 0.5f); }
    float nextRandom()
    {
        rng_ ^= rng_ << 13;
        rng_ ^= rng_ >> 17;
        rng_ ^= rng_ << 5;
        return static_cast<float>(rng_ & 0xFFFFFF) / 16777216.0f;
    }

    float hostRate_ = 48000.0f, rate_ = 384000.0f;
    int os_ = 8;

    float carrierHz_ = 40000.0f, demodHz_ = 40000.0f;
    float carrierFm_ = 0.0f, demodFm_ = 0.0f;
    float inGain_ = 1.0f, bias_ = 0.0f;
    LoopType type_ = LoopType::Delta;
    float tone_ = 0.8f, threshold_ = 0.0f, feedback_ = 0.0f, noise_ = 0.0f, step_ = 0.5f;
    bool extCarrier_ = false, extDemod_ = false;
    float extCarrierHz_ = 0.0f, extDemodHz_ = 0.0f;
    uint32_t seed_ = 1;

    float carPhase_ = 0, rxPhase_ = 0;
    float txAcc_ = 0, rxAcc_ = 0, rxVel_ = 0;
    float txBit_ = 1, rxBit_ = 1, lineBit_ = 1;
    float adaptStep_ = 1;
    unsigned history_ = 0;
    float toneState_ = 0;
    float prevIn_ = 0;
    float dcX_ = 0, dcY_ = 0;
    float lastCarHz_ = 0, lastRxHz_ = 0;
    uint32_t rng_ = 1;
    Biquad decim_[3][4];
};

} // namespace radio
