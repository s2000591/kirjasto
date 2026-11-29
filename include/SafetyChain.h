#pragma once
#include <algorithm>
#include <cmath>

// Kuulon turvaketju: aina viimeisenä processBlockissa, ei ohitusta.
//   NaN/inf-vahti -> DC-esto -> limitteri (n. -1 dBFS) -> kova leikkuri ±1.0
// Ajetaan perusnäytetaajuudella (ylinäytteistyksen jälkeen).
namespace kh
{
class SafetyChain
{
public:
    void prepare (double sampleRate)
    {
        // DC-esto: yksinapainen ylipäästö ~5 Hz
        dcR = (float) std::exp (-2.0 * 3.14159265358979 * 5.0 / sampleRate);
        // limitteri: välitön isku, ~80 ms palautuminen
        relCoef = (float) std::exp (-1.0 / (0.08 * sampleRate));
        reset();
    }

    void reset()
    {
        x1[0] = x1[1] = y1[0] = y1[1] = 0.0f;
        env = 0.0f;
    }

    void process (float* l, float* r, int n)
    {
        for (int i = 0; i < n; ++i)
        {
            float a = l[i], b = r[i];
            // 1) NaN/inf-vahti: rikkinäinen näyte -> hiljaisuus ja tilat nollaan
            if (! std::isfinite (a) || ! std::isfinite (b))
            {
                reset();
                a = b = 0.0f;
            }
            // 2) DC-esto
            a = dc (a, 0);
            b = dc (b, 1);
            // 3) limitteri: yhteinen vahvistus molemmille kanaville (stereokuva säilyy)
            const float pk = std::max (std::abs (a), std::abs (b));
            env = pk > env ? pk : env * relCoef + (1.0f - relCoef) * pk;
            const float gain = env > ceiling ? ceiling / env : 1.0f;
            a *= gain;
            b *= gain;
            // 4) kova leikkuri
            l[i] = std::clamp (a, -1.0f, 1.0f);
            r[i] = std::clamp (b, -1.0f, 1.0f);
        }
    }

private:
    float dc (float x, int ch)
    {
        const float y = x - x1[ch] + dcR * y1[ch];
        x1[ch] = x;
        y1[ch] = y;
        return y;
    }

    static constexpr float ceiling = 0.891f; // -1 dBFS
    float dcR = 0.9995f, relCoef = 0.9997f, env = 0.0f;
    float x1[2] {}, y1[2] {};
};
} // namespace kh
