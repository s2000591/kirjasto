// Vaihelukittu silmukka (PLL): vaihevertailija + silmukkasuodin + oma oskillaattori.
//
// Lähtötaajuus lukittuu arvoon  f_ref * Multiply / Divide.
//  - Referenssi jaetaan Divide-luvulla, PLL-oskillaattorin lähtö Multiply-luvulla,
//    ja vaihevertailija vertaa näitä kahta.
//  - Vertailija: Edge (tri-state phase/frequency detector, kuten 4046 PC2 / Expandin
//    "PC Out") tai XOR (4046 PC1, lukittuu 90 asteeseen ja kaappausalue on kapeampi).
//  - Silmukkasuodin on PI-säädin logaritmisessa taajuusalueessa. Track Speed asettaa
//    silmukan luonnollisen taajuuden ja Damping vaimennuskertoimen. Pieni damping
//    tuottaa yliheittoa ja huojuntaa, mikä on osa laitteen luonnetta.
//  - phaseDelta() on suodatettu vaihe-ero (-1..1), Synchrodynen "ΦΔ"-lähdön vastine.
#pragma once

#include "Util.h"

namespace pll {

class Pll {
public:
    enum class Comparator { Edge = 0, Xor = 1 };

    struct Output {
        float square = 0.0f;
        float triangle = 0.0f;
        bool risingEdge = false;
    };

    void prepare(float sampleRate)
    {
        sampleRate_ = sampleRate;
        reset();
    }

    void reset()
    {
        phase_ = 0.0f;
        integrator_ = std::log2(220.0f);
        logFreq_ = integrator_;
        pfdState_ = 0;
        errorLp_.reset(0.0f);
        refCount_ = fbCount_ = 0;
        samplesSinceRef_ = 0;
        refHz_ = 220.0f;
        updateGains();
    }

    void setRatio(int multiply, int divide)
    {
        multiply_ = multiply < 1 ? 1 : multiply;
        divide_ = divide < 1 ? 1 : divide;
    }

    // 0..1 -> silmukan luonnollinen taajuus 0.2 Hz .. 500 Hz (eksponentiaalinen).
    void setTrackSpeed(float t01) { trackSpeed_ = clampf(t01, 0.0f, 1.0f); }
    // 0..1 -> vaimennuskerroin zeta 0.05 .. 2.0 (eksponentiaalinen).
    void setDamping(float d01) { damping_ = clampf(d01, 0.0f, 1.0f); }
    void setComparator(Comparator c) { comparator_ = c; }
    // 0..1: 0 = vakaa silmukka. Isommilla arvoilla silmukan kaistan raja nousee
    // vakausrajan yli, vaimennus pienenee ja vertailijan rippeli pääsee läpi:
    // silmukka luistaa jaksoja ja oskillaattori sirisee ja rahisee.
    void setChaos(float c01) { chaos_ = clampf(c01, 0.0f, 1.0f); }

    // Siirtää oskillaattorin taajuuden kohti annettua taajuutta (amount 0..1).
    // Käytetään nuotin alussa, jotta PLL ei joudu liukumaan edellisestä nuotista.
    void jumpTowards(float hz, float amount)
    {
        if (amount <= 0.0f || hz <= 0.0f)
            return;
        const float target = clampf(std::log2(hz), kMinLog, maxLog());
        integrator_ = lerpf(integrator_, target, clampf(amount, 0.0f, 1.0f));
        logFreq_ = integrator_;
        if (amount >= 0.999f)
            errorLp_.reset(0.0f);
    }

    // refEdge: referenssin nouseva reuna tällä näytteellä, refHigh: referenssin taso.
    Output process(bool refEdge, bool refHigh)
    {
        // --- Referenssin jakaja ja taajuusarvio (vahvistusten skaalaukseen) ---
        ++samplesSinceRef_;
        bool divRefEdge = false;
        if (refEdge) {
            if (samplesSinceRef_ > 1)
                refHz_ = lerpf(refHz_, sampleRate_ / static_cast<float>(samplesSinceRef_), 0.5f);
            samplesSinceRef_ = 0;
            if (++refCount_ >= divide_) {
                refCount_ = 0;
                divRefEdge = true;
            }
        }
        const bool divRefHigh = divide_ == 1 ? refHigh : (refCount_ < (divide_ + 1) / 2);

        // --- PLL-oskillaattori ---
        const float hz = std::exp2(logFreq_);
        const float dt = clampf(hz / sampleRate_, 0.0f, 0.45f);
        Output out;
        const float t = phase_;
        float sq = (t < 0.5f) ? 1.0f : -1.0f;
        sq += polyBlep(t, dt);
        float t2 = t + 0.5f;
        if (t2 >= 1.0f)
            t2 -= 1.0f;
        sq -= polyBlep(t2, dt);
        out.square = sq;
        out.triangle = 1.0f - 4.0f * std::fabs(t - 0.5f);

        phase_ += dt;
        bool fbEdge = false;
        if (phase_ >= 1.0f) {
            phase_ -= 1.0f;
            out.risingEdge = true;
            if (++fbCount_ >= multiply_) {
                fbCount_ = 0;
                fbEdge = true;
            }
        }
        const bool fbHigh = multiply_ == 1 ? (phase_ < 0.5f) : (fbCount_ < (multiply_ + 1) / 2);

        // --- Vaihevertailija ---
        float error = 0.0f;
        if (comparator_ == Comparator::Edge) {
            if (divRefEdge && !fbEdge)
                pfdState_ = pfdState_ < 1 ? pfdState_ + 1 : 1;
            else if (fbEdge && !divRefEdge)
                pfdState_ = pfdState_ > -1 ? pfdState_ - 1 : -1;
            error = static_cast<float>(pfdState_);
        } else {
            // XOR: keskiarvo 0 kun signaalit ovat 90 astetta eri vaiheessa.
            // Vahvistus 1/4, jotta silmukan dynamiikka vastaa Edge-tilaa.
            error = (divRefHigh != fbHigh) ? 0.25f : -0.25f;
        }

        // --- Silmukkasuodin (PI log-taajuudessa) ---
        updateGains();
        const float e = errorLp_.process(error);
        integrator_ += ki_ * e / sampleRate_;
        integrator_ = clampf(integrator_, kMinLog, maxLog());
        logFreq_ = clampf(integrator_ + kp_ * e, kMinLog, maxLog());
        phaseDelta_ = clampf(e, -1.0f, 1.0f);
        return out;
    }

    float phaseDelta() const { return phaseDelta_; }
    float frequency() const { return std::exp2(logFreq_); }

private:
    static constexpr float kMinLog = 2.0f; // 4 Hz
    float maxLog() const { return std::log2(sampleRate_ * 0.45f); }

    void updateGains()
    {
        // Lineaarinen malli: theta'' + fc ln2 Kp theta' + fc ln2 Ki theta = 0
        //  => wn^2 = fc ln2 Ki, 2 zeta wn = fc ln2 Kp
        const float fc = std::max(refHz_ / static_cast<float>(divide_), 1.0f);
        // Epävakaus nopeuttaa silmukkaa (jopa 45-kertaisesti) Track-asetuksesta riippumatta.
        float fn = 0.2f * std::pow(2500.0f, trackSpeed_) * std::exp2(5.5f * chaos_);
        // Pidä silmukka vakaana suhteessa vertailutaajuuteen. Epävakaus nostaa rajaa
        // (jopa 64-kertaiseksi) ja vie silmukan tarkoituksella vakausalueen ulkopuolelle.
        fn = std::min(fn, fc / 6.0f * std::exp2(6.0f * chaos_));
        const float zeta = 0.05f * std::pow(40.0f, damping_) * (1.0f - 0.9f * chaos_);
        const float wn = kTwoPi * fn;
        const float g = fc * 0.69314718f;
        ki_ = wn * wn / g;
        kp_ = 2.0f * zeta * wn / g;
        // Rippelisuodin: vertailijan pulssit tasoitetaan selvästi silmukan kaistan yläpuolella.
        errorLp_.setCutoff(std::min(std::min(fn * 6.0f, fc * 0.5f) * std::exp2(5.0f * chaos_), sampleRate_ * 0.4f),
                           sampleRate_);
    }

    float sampleRate_ = 48000.0f;
    int multiply_ = 1, divide_ = 1;
    float trackSpeed_ = 0.5f, damping_ = 0.6f, chaos_ = 0.0f;
    Comparator comparator_ = Comparator::Edge;

    float phase_ = 0.0f;
    float integrator_ = 0.0f, logFreq_ = 0.0f;
    float kp_ = 0.0f, ki_ = 0.0f;
    int pfdState_ = 0;
    OnePole errorLp_;
    float phaseDelta_ = 0.0f;

    int refCount_ = 0, fbCount_ = 0;
    int samplesSinceRef_ = 0;
    float refHz_ = 220.0f;
};

} // namespace pll
