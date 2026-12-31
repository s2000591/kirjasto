#pragma once
#include "Inspection.h"

namespace kfx::inspect {
// Blackman-windowed sinc, 2 * half taps per phase. Not a certified meter.
template<int phases,int radius=16> struct PeakKernel {
    static constexpr int half=radius,N=2*half;
    float coefficients[phases][N]{};
    Stereo buffer[2*N]{};
    int pos=0;
    void prepare(){
        pos=0;std::fill_n(buffer,2*N,Stereo{});
        for(int p=0;p<phases;++p){
            double sum=0;
            for(int i=0;i<N;++i){
                double x=(i-(half-1))-double(p)/phases,w=rv::kPi*x/half;
                double sinc=x==0?1:std::sin(rv::kPi*x)/(rv::kPi*x);
                sum+=coefficients[p][i]=float(sinc*(.42+.5*std::cos(w)+.08*std::cos(2*w)));
            }
            for(float& v:coefficients[p])v/=float(sum);
        }
    }
    template<class Fn> float scan(Stereo v,int factor,Fn fn){
        factor=std::clamp(factor,1,phases);
        buffer[pos]=buffer[pos+N]=v;pos=(pos+1)%N;
        float maximum=0;
        for(int p=0;p<phases;p+=phases/factor){
            Stereo x=buffer[pos+half-1];
            if(p){
                x={};
                for(int i=0;i<N;++i){
                    float c=coefficients[p][i];auto s=buffer[pos+i];
                    x.l+=s.l*c;x.r+=s.r*c;
                }
            }
            maximum=std::max(maximum,peak(x));fn(x);
        }
        return maximum;
    }
    float tick(Stereo v,int factor=4){return scan(v,factor,[](Stereo){});}
};
using TruePeak=PeakKernel<8>;
// Detector runs ahead of the delayed signal. Conservatively hold the lowest
// required gain for the full lookahead plus both interpolation wings.
struct Ceiling {
    static constexpr int radius=32;
    PeakKernel<8,radius> detector;
    Stereo older{},previous{};
    int lastFactor=0;
    float nyquistWindow[2*radius]{},edge=0,decay=0;
    // Refine a sampled extremum with a parabola through adjacent phases.
    static float apex(float a,float b,float c){
        if(!((b>=a && b>c)||(b<=a && b<c)))return 0;
        const float curvature=std::abs((b-a)+(b-c));
        const float delta=a-c;
        return std::abs(b)+delta*delta/(8*std::max(1.e-20f,curvature));
    }
    std::vector<Stereo> delay;
    int pos=0,hold=0;
    float gain=1,goal=1,step=0,env=1;
    void prepare(double sr){
        delay.assign(std::max(64,int(sr*.003)),{});
        detector.prepare();lastFactor=0;pos=hold=0;gain=goal=env=1;step=0;
        edge=0;decay=float(std::exp(-1/(sr*.020)));
        for(int i=0;i<2*radius;i++)
            nyquistWindow[i]=float((i%2?-1:1)*(1-std::cos(rv::kPi*i/radius))/(2*radius));
    }
    Stereo tick(Stereo v,float limit,float release,int factor){
        int n=(int)delay.size();
        auto out=delay[pos];delay[pos]=v;pos=(pos+1)%n;
        if(factor!=lastFactor){older=previous={};lastFactor=factor;}
        float refined=0;
        float pk=detector.scan(v,factor,[&](Stereo s){
            refined=std::max({refined,apex(older.l,previous.l,s.l),apex(older.r,previous.r,s.r)});
            older=previous;previous=s;
        });
        pk=std::max(pk,refined);
        // A short sinc loses accuracy close to Nyquist. Estimate energy there
        // with a Hann-windowed alternating sum and reserve up to 1.94 dB
        // of extra headroom for abrupt edges and full-band signals.
        Stereo high{};
        for(int i=0;i<2*radius;i++){
            const Stereo sample=detector.buffer[detector.pos+i];
            high.l+=sample.l*nyquistWindow[i];
            high.r+=sample.r*nyquistWindow[i];
        }
        edge=std::max(edge*decay,peak(high));
        pk+=std::min(.25f*pk,1.65f*edge);
        float needed=std::min(1.f,.983f*limit/std::max(1e-10f,pk));
        if(needed<1 && needed<=goal){
            goal=needed;hold=n+radius;
            step=std::max(step,(gain-goal)/std::max(1,n-radius-8));
        }
        if(hold>0){
            --hold;gain=std::max(goal,gain-step);
            if(gain<=goal)step=0;
        }else{
            gain=std::min(needed,gain+(1-gain)*release);goal=gain;
        }
        env=std::min(gain,limit/std::max(1e-10f,peak(out)));
        return {out.l*env,out.r*env};
    }
};
struct Weight {
    struct Section {
        double b0=1,b1=0,b2=0,a1=0,a2=0,z1=0,z2=0;
        double run(double x){
            double y=b0*x+z1;z1=b1*x-a1*y+z2;z2=b2*x-a2*y;return y;
        }
    } shelf,hp;
    void prepare(double sr){
        double k=std::tan(rv::kPi*1681.974450955533/sr),q=.7071752369554196;
        double h=std::pow(10.,3.999843853973347/20.),b=std::pow(h,.4996667741545416);
        double d=1+k/q+k*k;
        shelf={(h+b*k/q+k*k)/d,2*(k*k-h)/d,(h-b*k/q+k*k)/d,2*(k*k-1)/d,(1-k/q+k*k)/d};
        k=std::tan(rv::kPi*38.13547087602444/sr);q=.5003270373238773;d=1+k/q+k*k;
        hp={1,-2,1,2*(k*k-1)/d,(1-k/q+k*k)/d};
    }
    double tick(double x){double v=hp.run(shelf.run(x));return v*v;}
};
// Momentary 400 ms, short-term 3 s, integrated absolute and relative gates.
// Histogram approximates the relative gate in 0.1 LU increments.
struct Loudness {
    Weight left,right;
    double sum=0,total=0,buckets[30]{},energies[1000]{};
    int counts[1000]{},frames=0,size=0,index=0,filled=0;
    int64_t accepted=0;
    float moment=-120,shortTerm=-120,integrated=-120;
    static float lu(double x){return float(-.691+10*std::log10(std::max(x,1e-12)));}
    void prepare(double sr){
        *this={};left.prepare(sr);right.prepare(sr);size=std::max(1,int(std::round(sr*.1)));
    }
    bool tick(Stereo v,bool mono=false){
        sum+=left.tick(v.l)+(mono?0:right.tick(v.r));
        if(++frames<size)return false;
        buckets[index]=sum/size;sum=0;frames=0;
        index=(index+1)%30;filled=std::min(30,filled+1);
        if(filled<4)return false;
        double e=0,st=0;
        for(int j=0;j<30;++j){
            double x=buckets[(index+29-j)%30];if(j<4)e+=x*.25;st+=x/30;
        }
        moment=lu(e);if(filled==30)shortTerm=lu(st);
        if(moment>=-70){
            int bin=std::clamp(int(10*(moment+70)),0,999);
            ++counts[bin];energies[bin]+=e;total+=e;++accepted;
            int first=std::clamp(int(std::round((lu(total/accepted)+60)*10)),0,999);
            double gated=0;int64_t n=0;
            for(int i=first;i<1000;++i){gated+=energies[i];n+=counts[i];}
            if(n)integrated=lu(gated/n);
        }
        return true;
    }
};
}
