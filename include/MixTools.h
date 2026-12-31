#pragma once
#include "Mastering.h"
namespace kfx::inspect {
struct Duck {
    Band detector,split;
    float env=0,attack=0,release=0,reduction=0;
    void configure(double sr,float hz,float q,float ms){
        detector.set(sr,hz,q);split.set(sr,hz,q);
        attack=float(1-std::exp(-500/sr));release=float(1-std::exp(-1000/(ms*sr)));
    }
    Stereo tick(Stereo x,Stereo side,float threshold,float depth){
        auto y=split.tick(x);
        float key=peak(detector.tick(side));
        env+=(key-env)*(key>env?attack:release);
        reduction=std::clamp((db(env)-threshold)*.8f,0.f,depth);
        float k=1-amp(-reduction);
        return {x.l-y.l*k,x.r-y.r*k};
    }
};
inline float overlap(float a,float b){
    return std::clamp((std::min(a,b)+70.f)/55.f,0.f,1.f)
          *std::clamp(1-std::abs(a-b)/24,0.f,1.f);
}
// 16x interpolation -> transfer function -> windowed lowpass -> decimation.
struct Clip {
    // 16 samples of group delay each way, independent of oversampling.
    static constexpr int factor=16,taps=32*factor;
    static_assert((taps&(taps-1))==0);
    PeakKernel<factor> up;
    std::array<Stereo,taps> memory{};
    std::array<float,taps> fir{};
    int index=0;
    void prepare(){
        up.prepare();memory={};index=0;
        double sum=0;
        for(int i=0;i<taps;++i){
            double t=i-taps/2.,w=t*rv::kPi/(taps/2),x=t*(.92/factor)*rv::kPi;
            sum+=fir[i]=float((x==0?1:std::sin(x)/x)*(.42+.5*std::cos(w)+.08*std::cos(2*w)));
        }
        for(float& v:fir)v/=float(sum);
    }
    static float shape(float x,int mode){
        switch(mode){
            case 1:return std::tanh(x);
            case 2:return std::sin(std::clamp(x,-1.5707963f,1.5707963f));
            case 3:return x<0?.85f*std::tanh(x/.85f):std::tanh(x);
            default:return std::clamp(x,-1.f,1.f);
        }
    }
    Stereo tick(Stereo x,int mode,float drive,float ceiling){
        int start=index;
        up.scan(x,factor,[&](Stereo s){
            memory[index]={shape(s.l*drive,mode),shape(s.r*drive,mode)};
            index=(index+1)&(taps-1);
        });
        Stereo out{};
        for(int i=0;i<taps;++i){
            auto v=memory[(start-i+taps)&(taps-1)];out.l+=fir[i]*v.l;out.r+=fir[i]*v.r;
        }
        return {out.l*ceiling,out.r*ceiling};
    }
};
struct Match {
    double a=0,b=0,speed=0;
    float gain=1;
    void prepare(double sr){a=b=0;speed=1-std::exp(-1/sr);gain=1;}
    float tick(Stereo main,Stereo ref){
        a+=speed*(energy(main)-a);b+=speed*(energy(ref)-b);
        float goal=(a>1.e-7&&b>1.e-7)?float(std::sqrt(std::clamp(a/b,.0630957,15.84893))):1.f;
        gain+=float(4*speed)*(goal-gain);return gain;
    }
};
}
