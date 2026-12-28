// POSIX, stereo float32 at 48 kHz. Usage: render_patina MODE < in.f32 > out.f32
#include "Classics.h"
#include <cstdio>
#include <cstdlib>
#include <vector>

int main (int argc, char** argv)
{
    if (argc != 2) return 1;
    const int mode = std::atoi (argv[1]);
    if (mode < 23 || mode >= kh::ZPlane::numCubes()) return 1;
    std::vector<float> input;
    float pair[2];
    while (std::fread (pair, sizeof (float), 2, stdin) == 2)
        input.insert (input.end(), pair, pair + 2);
    const auto frames = input.size() / 2;
    if (!frames || std::ferror (stdin)) return 1;
    kh::ZPlane filters[2];
    for (auto& f : filters) {
        f.prepare (48000);
        f.setMode (mode);
        f.setCutoff (1000);
        f.setResonance (.48);
    }
    for (size_t i = 0; i < frames + kh::ZPlane::latency(); ++i) {
        const double t = std::min (1., double (i) / frames);
        for (int c = 0; c < 2; ++c) {
            auto& f = filters[c];
            f.setMorph (.5 - .5 * std::cos (6.28318530718 * t));
            f.setY (.5 - .5 * std::cos (3.14159265359 * t));
            pair[c] = f.process (i < frames ? input[2*i+c] : 0.f);
        }
        if (i >= kh::ZPlane::latency() && std::fwrite (pair, sizeof (float), 2, stdout) != 2)
            return 1;
    }
}
