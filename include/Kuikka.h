#pragma once
// Kuikka 1.0 | C++17 | mono. Use one instance per channel.
// All parameters are smoothed internally. No allocation, locks, or external dependencies.
#include <algorithm>
#include <array>
#include <cmath>

namespace kuikka {
struct Params {
    double hz = 900;        // top mode, Hz
    double resonance = .72; // 0..1
    double pair = .76;      // 0..1 lower mode
    double shadow = .66;    // 0..1 difference path
    double drive = .25;     // 0..1
    double glide = .50;     // 0..1 sweep-dependent exchange
};

class LP {
    static constexpr double pi = 3.14159265358979323846;
    // Trapezoidal state variable filter. bp has peak Q, lp has DC gain 1.
    struct SVF {
        double s=0, t=0;
        struct Out { double lp, bp; };
        Out run(double x, double g, double k) noexcept {
            double b=(s+g*(x-t))/(1+g*(g+k)), l=t+g*b;
            s=tiny(2*b-s); t=tiny(2*l-t);
            return {l,b};
        }
    };
    struct Phasor {double x,y;};
    struct Mode {
        SVF v;
        double ap=0;
        Phasor run(double x,double g,double k,double scale) noexcept {
            const double b=v.run(x,g,k).bp*scale;
            // First order allpass, -90 degrees exactly at this mode's tuning.
            const double a=(g-1)/(g+1), h=a*b+ap;
            ap=tiny(b-a*h);
            // Joint amplitude compression preserves relative phase.
            const double z=1/std::sqrt(1+2.25*(b*b+h*h));
            return {z*b,z*h};
        }
    };
    static double tiny(double x) noexcept {return std::abs(x)<1.e-24 ? 0 : x;}
    static double safe(double v, double lo, double hi) noexcept {
        return std::isfinite(v) ? std::clamp(v,lo,hi) : lo;
    }
    static double unit(double v) noexcept {return safe(v,0,1);}
    // 63-tap halfband Blackman, even side tap indices. Ring size 64.
    struct History {
        std::array<double,64> x{};
        unsigned at=0;
        void push(double v) noexcept {at=(at+1)&63u;x[at]=v;}
        double get(unsigned n) const noexcept {return x[(at-n)&63u];}
        double side(const std::array<double,16>& taps) const noexcept {
            double y=0;
            for(unsigned i=0;i<16;++i)
                y+=taps[i]*(get(2*i)+get(62-2*i));
            return y;
        }
    };
    std::array<double,16> taps{};
    History up,down;
    SVF head, tail, ghost;
    Mode hi,lo;
    double rate=48000, fast=0, slow=0, follow=0, lag=0, lastHz=0, logTarget=0;
    Params cur;
    bool initial=true;
    double tick(double x,double g3,double g2,double g1,double k,double scale,
                double tilt,double gain,double comp) noexcept {
        // Clear drive=0 path. Slight asymmetry supplies even partials on hollow inputs.
        const double r=cur.resonance, p=cur.pair, d=cur.drive;
        const double v=x*gain;
        const double v2=v*v;
        const double src=(v/std::sqrt(1+d*v2) + .18*d*v2/(1+v2))*comp;
        const double u=head.run(src,g3,1.847759065022574).lp;
        const auto a=hi.run(u,g3,k,scale);
        const auto b=lo.run(u,g2,k,scale);
        // Dot product = real part of a * conj(b). Difference, not a free oscillator.
        const double beat=a.x*b.x+a.y*b.y;
        const double kg=.30-.235*r;
        const double body=ghost.run(beat,g1,kg).bp*kg;
        const double upper=(1-.24*p+tilt)*a.x;
        const double lower=p*(.73-tilt)*b.x;
        const double blend = u + r*(1.15*(upper+lower) + 2.15*p*cur.shadow*body);
        return tail.run(blend,g3,.7653668647301796).lp;
    }
public:
    static constexpr int latencySamples() noexcept {return 31;}
    LP() noexcept {prepare(48000);}
    void prepare(double sampleRate) noexcept {
        rate=safe(sampleRate,8000.,384000.);
        fast=-std::expm1(-1/(.002*rate)); slow=-std::expm1(-1/(.055*rate));
        follow=-std::expm1(-1/(.006*rate));
        double sum=0;
        for(int i=0;i<16;++i) {
            double j=2.*i-31, w=.42+.5*std::cos(pi*j/31)+.08*std::cos(2*pi*j/31);
            taps[i]=w*std::sin(pi*.5*j)/(pi*j);
            sum+=taps[i];
        }
        for(auto& c:taps)c*=.25/sum;
        reset();
    }
    void reset() noexcept {
        up={};down={};head={};tail={};ghost={};hi={};lo={};initial=true;lastHz=0;
    }
    float process(float input,const Params& target) noexcept {
        const double hz=safe(target.hz,36.,.40*rate);
        if(hz!=lastHz){logTarget=std::log2(hz);lastHz=hz;}
        const double m=initial?1.:follow;
        auto smooth=[m](double& v,double s){v+=m*(unit(s)-v);};
        smooth(cur.resonance,target.resonance);smooth(cur.pair,target.pair);
        smooth(cur.shadow,target.shadow);smooth(cur.drive,target.drive);
        smooth(cur.glide,target.glide);
        if(initial){cur.hz=lag=logTarget;initial=false;}
        cur.hz+=fast*(logTarget-cur.hz); // internal hz field is in octaves
        lag+=slow*(cur.hz-lag);
        const double tilt=.43*cur.glide*cur.pair*std::tanh(3.2*(cur.hz-lag));
        const double r=cur.resonance;
        const double k=1/(1.6+37*r*r*r);
        const double scale=std::sqrt(std::sqrt(k));
        const double gain=1+9*cur.drive*cur.drive, comp=1/std::sqrt(gain);
        const double angle=pi*std::exp2(cur.hz)/(6*rate);
        const double g1=std::tan(angle),g2=std::tan(2*angle),g3=std::tan(3*angle);
        const auto run=[&](double v){return tick(v,g3,g2,g1,k,scale,tilt,gain,comp);};
        up.push(std::isfinite(input) ? 2*std::clamp(double(input),-8.,8.) : 0.);
        down.push(run(up.side(taps)));
        const double y=down.side(taps)+.5*down.get(31);
        up.push(0);down.push(run(.5*up.get(31)));
        if(!std::isfinite(y)){reset();return 0;}
        // Emergency bound only. Leave headroom in the host, especially under modulation.
        return static_cast<float>(std::clamp(y,-4.,4.));
    }
};
}

namespace kh {
using KuikkaFilter = kuikka::LP;
using KuikkaParams = kuikka::Params;
}
