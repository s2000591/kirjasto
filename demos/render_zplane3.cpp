// g++ -std=c++17 -O3 -Iinclude demos/render_zplane3.cpp -o render_z3
// ./render_z3 15 > 15.f32  (48 kHz stereo float32, POSIX)
// 10–12 lukevat Miaun 9,6 sekunnin pehmeän mourun stdinistä.
#include "Classics.h"
#include <cstdio>
#include <cstdlib>

int main (int argc, char** argv)
{
    if (argc != 2) return 1;
    const int mode = std::atoi (argv[1]);
    if (mode < 10 || mode > 22) return 1;
    constexpr int fs = 48000;
    const int count = mode <= 12 ? 460800 : 16 * fs;
    kh::ZPlane z[2];
    for (auto& f : z)
    {
        f.prepare (fs);
        f.setMode (mode);
        f.setResonance (mode == 18 ? .83 : .48);
        f.setDrive (0);
    }
    uint32_t seed = 1207;
    double brown[2] {};
    for (int i = 0; i < count; ++i)
    {
        const double t = i / double (fs);
        const double phase = mode <= 12 ? std::fmod (t, 3.2) / 3.2 : t / 16;
        const double x = mode == 16 ? std::fmod (t / 8, 1.) : .5 - .5 * std::cos (4 * kh::kPi * phase);
        const double y = mode <= 12 ? std::floor (t / 3.2) / 2 : .5 - .5 * std::cos (2 * kh::kPi * phase);
        float out[2] {};
        if (mode <= 12 && std::fread (out, sizeof (float), 2, stdin) != 2) return 2;
        for (int c = 0; c < 2; ++c)
        {
            seed = 1664525u * seed + 1013904223u;
            const double n = seed / 2147483648. - 1.;
            brown[c] += .046 * (n - brown[c]);
            double input = out[c];
            if (mode == 13 || mode == 14)
            {
                const double u = std::fmod (t, .5);
                input = (.20 * n + .40 * brown[c]) * std::exp (-u * 62)
                      + .09 * std::sin (2 * kh::kPi * 145 * u) * std::exp (-u * 27);
            }
            if (mode >= 15)
            {
                // Sama leveä kohina ja yksi kiinteä, lievästi huojuva sahasointiväri.
                const double ph = t * (109.84 + .32 * c) + .038 * std::sin (2 * kh::kPi * .27 * t);
                input = .26 * brown[c] + .026 * n + .029 * (2 * (ph - std::floor (ph)) - 1);
            }
            if (!(i % 16)) { z[c].setMorph (x); z[c].setY (y); }
            const double wet = mode == 10 ? input : z[c].process ((float) input);
            const double fade = std::min ({1., (count - i) / (.18 * fs), mode >= 15 ? t / .15 : 1.});
            if (!std::isfinite (wet)) return 3;
            out[c] = (float) (wet * fade);
        }
        if (std::fwrite (out, sizeof (float), 2, stdout) != 2) return 4;
    }
}
