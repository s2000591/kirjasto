// Standalone signal checks. Re-prepare the same EQ without touching the 300 Hz setting.
#include "ParamEq.h"
#include "MixAutoGain.h"
#include "MixTools.h"
#include <iostream>
#include <cstdlib>

static void check(bool valid,const char* msg){
    if(!valid){std::cerr<<msg<<"\n";std::exit(1);}
}
constexpr double tau=6.283185307179586;
int main(){
    kfx::ParamEq eq;
    eq.prepare(48000);
    eq.set(0,{kfx::eqPeak,300,6,3});
    for(int sr:{44100,48000,88200,96000,192000}){
        double best=-999;int peak=0;
        for(int hz=280;hz<=320;hz++){
            eq.prepare(sr);
            double in=0,out=0;
            for(int i=0;i<sr/5;i++){
                double x=.1*std::sin(tau*hz*i/sr),l=x,r=0;
                eq.process(l,r);
                check(std::isfinite(l)&&r==0,"EQ stereo or nonfinite");
                if(i>=sr/10){in+=x*x;out+=l*l;}
            }
            double gain=10*std::log10(out/in);
            // Non-integral cycles: allow small window bias off centre.
            check(std::abs(gain-eq.magnitudeDb(hz))<.05,"EQ curve mismatch");
            if(gain>best){best=gain;peak=hz;}
        }
        check(std::abs(peak-300)<=1&&std::abs(best-6)<.02,"EQ rate drift");
        mixdsp::AutoGain ag;ag.prepare(sr);
        float g=1;
        for(int i=0;i<5*sr;i++)g=ag.process(.2f,-.2f,.1f,-.1f,true);
        check(std::abs(g-2)<.002,"Auto gain mismatch");
        std::cout<<sr<<" Hz: EQ "<<peak<<" Hz "<<best<<" dB, gain "<<g<<"\n";
    }
    using namespace kfx::inspect;
    for(int mode=0;mode<4;mode++){
        Clip clip;clip.prepare();
        double fund=0,alias=0,quadrature=0,qf=0;
        for(int i=0;i<48000;i++){
            float x=float(.8*std::sin(tau*6300*i/48000));
            auto y=clip.tick({x,0},mode,float(std::pow(10.,.9)),1);
            check(std::isfinite(y.l)&&y.r==0&&std::abs(y.l)<2,"Clip stability");
            if(i<24000)continue;
            double t=tau*i/48000;
            fund+=y.l*std::sin(t*6300); qf+=y.l*std::cos(t*6300);
            // 31st harmonic of 6.3 kHz folds to 3.3 kHz at 4x48 kHz.
            alias+=y.l*std::sin(t*3300);quadrature+=y.l*std::cos(t*3300);
        }
        check(std::hypot(fund,qf)>5000,"Missing fundamental");
        check(std::hypot(alias,quadrature)<.00031623*std::hypot(fund,qf),"Clip spur exceeds -70 dBc");
        std::cout<<"Clip "<<mode<<" 3300 Hz spur vs 6300 Hz fundamental "
                 <<20*std::log10(std::max(1.e-12,std::hypot(alias,quadrature)/std::hypot(fund,qf)))<<" dBc\n";
    }
}
