#include "Kuikka.h"
#include "SafetyChain.h"
#include <iostream>
#include <limits>
#include <random>
#include <cstdlib>

static void check(bool passed,const char* why) {
    if (!passed) {std::cerr<<"FAIL "<<why<<'\n';std::exit(1);}
}
int main(){
    kh::KuikkaFilter left, right;
    kh::SafetyChain safety;
    left.prepare(48000);
    right.prepare(48000);
    safety.prepare(48000);
    kh::KuikkaParams p0{440, .81, 1, 0, 0, 0};
    auto p1=p0;
    p1.shadow=1;
    double delta=0;
    for(int i=0;i<48000;++i) {
        float impulse=i==0 ? 0.8f : 0.f;
        float a=left.process(impulse,p0), b=right.process(impulse,p1);
        delta+=std::abs(a-b);
        safety.process(&a,&b,1);
        check(std::abs(a)<=1 && std::abs(b)<=1,"safety");
    }
    check(delta>1e-4,"shadow path");
    std::mt19937 rng(228);
    std::uniform_real_distribution<double> rand01(0.,1.);
    for (double fs : {8000.,32000.,44100.,48000.,88200.,96000.,192000.,384000.}){
        kuikka::LP f;
        f.prepare(fs);
        kuikka::Params p;
        for(int i=0;i<500;++i) check(f.process(0,p)==0, "silence");
        const auto bad=std::numeric_limits<float>::quiet_NaN();
        check(std::isfinite(f.process(bad,{bad,bad,bad,bad,bad,bad})),"invalid input");
        f.reset();
        double top=0,after=0;
        for(int i=0;i<120000;++i) {
            if (i%113==0) p={30.*std::exp2(12*rand01(rng)),rand01(rng),rand01(rng),rand01(rng),rand01(rng),rand01(rng)};
            if(i%257==0)p={fs,1.,1.,1.,1.,1.};
            const double v=f.process(float(2*rand01(rng)-1),p);
            check(std::isfinite(v),"finite");
            top=std::max(top,std::abs(v));
        }
        check(top<4.,"unexpected clamp during stress test");
        p={36,1,1,1,1,1};
        for(int i=0;i<int(fs*10);++i){
            const double v=f.process(0,p);
            if(i>fs*9.5)after=std::max(after,std::abs(v));
        }
        check(after<1.e-5,"decay");
        f.reset();
        check(f.process(0,p)==0,"reset");
        std::cout<<fs<<" Hz: peak "<<top<<" tail "<<after<<'\n';
    }
}
