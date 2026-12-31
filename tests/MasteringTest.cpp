#ifdef NDEBUG
#undef NDEBUG
#endif
#include "Mastering.h"
#include <cassert>
#include <cstdio>
using namespace kfx::inspect;
int main(){
    // Longer independent interpolation window for wideband and gated input.
    for(int factor:{4,8})for(bool noise:{false,true}){
        Ceiling c;c.prepare(48000);
        PeakKernel<16,256> meter;meter.prepare();
        unsigned seed=421;
        float maximum=0;
        for(int i=0;i<24000;i++){
            seed=1664525u*seed+1013904223u;
            double x=noise?seed/2147483648.-1:(i%2400<480?std::sin(2*kfx::rv::kPi*.4*i):0.);
            double fade=std::clamp(std::min(i,23200-i)/120.,0.,1.);
            auto y=c.tick({float(x*1.585*fade),0},amp(-1),1-std::exp(-1/(48000.*.110)),factor);
            maximum=std::max(maximum,meter.tick(y,16));
        }
        printf("%dx %s %.3f dBTP\n",factor,noise?"noise":"gated",db(maximum));
        assert(maximum<=amp(-1) && db(maximum)>-3);
    }
    for(double sr:{44100.,48000.,96000.,192000.}){
        Loudness meter;meter.prepare(sr);
        for(int i=0;i<sr*4;++i){
            float x=.1f*std::sin(2*kfx::rv::kPi*1000*i/sr);
            meter.tick({x,x});
        }
        printf("%.0f Hz: stereo 1 kHz %.3f LUFS\n",sr,meter.integrated);
        assert(std::abs(meter.integrated+20)<.12 && std::abs(meter.shortTerm-meter.integrated)<.01);
        for(int i=0;i<sr*5;i++)meter.tick({});
        assert(meter.integrated>-21 && meter.shortTerm<-90);
        for(int factor:{4,8}){
            Ceiling limiter;limiter.prepare(sr);
            TruePeak check;check.prepare();
            float limit=amp(-1),mx=0;
            for(int i=0;i<sr;++i){
                float x=1.585f*std::sin(kfx::rv::kPi*(i*.5+.25))*std::min({1.,i/(sr*.1),(sr-i)/(sr*.1)});
                auto y=limiter.tick({x,x},limit,1-std::exp(-1/(sr*.11)),factor);
                mx=std::max(mx,check.tick(y,8));
            }
            printf("%dx output %.3f dBTP\n",factor,db(mx));
            assert(mx<=limit && db(mx)>-1.4);
            // Independent amplitude estimate for steady sine waves. Include
            // phase offsets whose peaks fall halfway between detector points.
            for(double f:{1./3.,.4,.45})for(int phase=0;phase<12;phase++){
                limiter.prepare(sr);
                double sum=0;
                // Let the limiter recover from the abrupt start for the same
                // wall time at every rate, then measure 2400 samples.
                const int warmup=int(sr*.12);
                for(int i=0;i<warmup+2400;i++){
                    float x=float(1.585*std::sin(2*kfx::rv::kPi*(i*f+phase/48.)));
                    auto y=limiter.tick({0,x},limit,1-std::exp(-1/(sr*.11)),factor);
                    if(i>=warmup)sum+=y.r*y.r;
                }
                double amplitude=std::sqrt(sum/1200);
                assert(amplitude<=limit && amplitude>limit*.95);
            }
        }
    }
}
