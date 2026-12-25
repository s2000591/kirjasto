#include "Kuikka.h"
#include "SafetyChain.h"
#include <iostream>
#include <limits>
#include <random>
#include <cstdlib>
#include <vector>
#include <cmath>

static void check(bool passed,const char* why) {
    if (!passed) {std::cerr<<"FAIL "<<why<<'\n';std::exit(1);}
}
// Dokumentin (docs/kuikka.md) mitatut väitteet, 48 kHz.
static double toneDb(const std::vector<double>& y,double f){
    const double pi=3.14159265358979323846;
    double re=0,im=0,w=0;
    const int a=int(y.size()/2), b=int(y.size());
    for(int i=a;i<b;++i){
        const double h=.5-.5*std::cos(2*pi*(i-a)/(b-a));
        re+=h*y[i]*std::cos(2*pi*f*i/48000.); im+=h*y[i]*std::sin(2*pi*f*i/48000.); w+=h;
    }
    return 20*std::log10(2*std::sqrt(re*re+im*im)/w+1e-12);
}
template <class In> static std::vector<double> render(kh::KuikkaParams p,In in){
    kh::KuikkaFilter f; f.prepare(48000);
    std::vector<double> y(96000);
    for(int i=0;i<96000;++i) y[i]=f.process(float(in(i)),p);
    return y;
}
static void claims(){
    const double pi=3.14159265358979323846;
    auto sine=[pi](double f,double amp){return [=](int i){return amp*std::sin(2*pi*f*i/48000.);};};
    // 1) Ilman resonanssia ja säröä: neljännen asteen Butterworth, cutoff 440 Hz.
    const kh::KuikkaParams flat{440,0,0,0,0,0};
    const double g100=toneDb(render(flat,sine(100,.1)),100)+20, g440=toneDb(render(flat,sine(440,.1)),440)+20,
                 g880=toneDb(render(flat,sine(880,.1)),880)+20, g1760=toneDb(render(flat,sine(1760,.1)),1760)+20;
    std::cout<<"Butterworth: 100 Hz "<<g100<<", 440 Hz "<<g440<<", 880 Hz "<<g880<<", 1760 Hz "<<g1760<<" dB\n";
    check(std::abs(g100)<.05 && std::abs(g440+3.01)<.05 && std::abs(g880+24.11)<.1 && std::abs(g1760+48.2)<.1,"butterworth");
    // 2) D + A: Varjo tuo erotusäänen 146,3 Hz, summaääni 733,7 Hz ei nouse.
    auto two=[pi](int i){return .1*(std::sin(2*pi*293.665*i/48000.)+std::sin(2*pi*440.*i/48000.));};
    const auto off=render({440,.81,1,0,0,0},two), on=render({440,.81,1,1,0,0},two);
    const double d0=toneDb(off,146.335), d1=toneDb(on,146.335), s1=toneDb(on,733.665), a1=toneDb(on,440);
    std::cout<<"Varjo: erotus "<<d0<<" -> "<<d1<<" dB, summa "<<s1<<" dB, 440 Hz "<<a1<<" dB\n";
    check(d1>d0+35 && d1>a1-6,"difference tone");
    check(s1<d1-60,"sum tone suppressed");
    check(std::abs(toneDb(on,293.665)-toneDb(off,293.665))<.5,"shadow leaves the lower tone alone");
    // 3) Yksi sävel ei synnytä Varjoa.
    check(toneDb(render({440,.81,1,1,0,0},sine(440,.3)),146.667)<-100,"single tone makes no shadow");
}
int main(){
    claims();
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
