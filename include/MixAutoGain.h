#pragma once
#include <algorithm>
#include <cmath>

namespace mixdsp {
// Feed time-aligned stereo pairs, before manual trim. Return a single multiplier
// for both channels. The detector never sees its own correction.
class AutoGain {
public:
    void prepare(double rate) {
        window = std::max(1, int(std::lround(rate * .01)));
        reset();
    }
    void reset() {
        count = quiet = 0;
        input = output = ref = wet = db = slope = 0;
        gain = 1;
    }
    float correctionDb() const { return float(20 * std::log10(gain)); }

    float process(float dl, float dr, float wl, float wr, bool enabled) {
        input += double(dl)*dl + double(dr)*dr;
        output += double(wl)*wl + double(wr)*wr;
        gain += slope;
        if (++count == window) {
            update(enabled);
            count = 0;
            input = output = 0;
        }
        return float(gain);
    }
private:
    int window = 480, count = 0, quiet = 0;
    double input = 0, output = 0, ref = 0, wet = 0;
    double db = 0, gain = 1, slope = 0;

    void update(bool enabled) {
        // 800 ms power estimate. Hold between drum hits, release in sustained
        // silence. Skip near-null output so cancellation cannot train a boost.
        const double a = input / (2 * window), b = output / (2 * window);
        constexpr double average = .012422199506; // 1 - exp(-10/800)
        constexpr double smooth = .019801326693;  // 1 - exp(-10/500)
        double target = db;
        if (std::isfinite(a) && std::isfinite(b) && a > 3.16228e-7 && b > 1e-9) {
            quiet = 0;
            ref += average * (a - ref);
            wet += average * (b - wet);
            target = std::clamp(10 * std::log10(ref / wet), -12., 9.);
        } else {
            quiet = std::min(quiet + 1, 26);
            if (quiet > 25) {
                ref = wet = 0;
                target = 0;
            }
        }
        if (!enabled) target = 0;
        db += (target - db) * (enabled && quiet <= 25 ? smooth : .283468689426);
        if (std::abs(db) < .00001 && target == 0) db = 0;
        // Interpolate between updates, including when automating the switch.
        slope = (std::pow(10., db / 20) - gain) / window;
    }
};
}
