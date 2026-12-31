#pragma once
#include "Reverbs.h"
#include <atomic>
#include <memory>

namespace kfx::inspect {
struct Stereo { float l=0,r=0; };
inline Stereo mix(Stereo a,Stereo b,float f){
    return {a.l+(b.l-a.l)*f,a.r+(b.r-a.r)*f};
}
inline float db(float x){return 20*std::log10(std::max(1e-7f,x));}
inline float amp(float x){return std::pow(10.f,.05f*x);}
inline float energy(Stereo x){return .5f*(x.l*x.l+x.r*x.r);}
inline float peak(Stereo x){return std::max(std::abs(x.l),std::abs(x.r));}

// One audio writer. Readers only copy completed frames, never lock the audio thread.
class History {
    static_assert(std::atomic<Stereo>::is_always_lock_free,"64-bit atomics required");
    std::unique_ptr<std::atomic<Stereo>[]> data;
    int64_t cursor=0,play=0,oldCentre=-1,oldLength=-1;
    float blend=0;
public:
    const int64_t capacity;
    const double sr;
    std::atomic<int64_t> written{0};
    History(double rate,double seconds):capacity((int64_t)(rate*seconds)),sr(rate){
        data.reset(new std::atomic<Stereo>[(size_t)capacity]);
        for(int64_t i=0;i<capacity;++i)data[i].store({},std::memory_order_relaxed);
    }
    Stereo at(int64_t n)const{return data[n%capacity].load(std::memory_order_relaxed);}
    void publish(){written.store(cursor,std::memory_order_release);}
    Stereo tick(Stereo x,bool hold,bool listen,int64_t centre,double seconds){
        const int64_t length=std::min({cursor,capacity,(int64_t)(seconds*sr)});
        const bool active=hold&&listen&&length>sr*.025;
        blend=std::clamp(blend+(active?1.f:-1.f)*float(200/sr),0.f,1.f);
        if(blend>0 && length>0){
            int64_t start=std::clamp(centre-length/2,std::max<int64_t>(0,cursor-capacity),cursor-length);
            if(oldCentre!=centre||oldLength!=length)play=0;
            oldCentre=centre;oldLength=length;
            float edge=std::min(1.f,float(std::min(play,length-1-play)*200/sr));
            auto y=at(start+play);play=(play+1)%length;
            return mix(x,{edge*y.l,edge*y.r},blend);
        }
        play=0;
        if(!hold){data[cursor%capacity].store(x,std::memory_order_relaxed);++cursor;}
        return x;
    }
};

// Stereo constant-peak bandpass, topology-preserving SVF. Split sums back to dry.
struct Band {
    double g=0,k=1,s1[2]{},s2[2]{};
    void set(double sr,double hz,double q){
        g=std::tan(rv::kPi*std::clamp(hz,10.,sr*.45)/sr);
        k=1/std::clamp(q,.15,40.);
    }
    float pass(float v,int ch){
        const double b=(s1[ch]+g*(v-s2[ch]))/(1+g*(g+k)),lo=s2[ch]+g*b;
        s1[ch]=2*b-s1[ch];s2[ch]=2*lo-s2[ch];
        return float(b*k);
    }
    Stereo tick(Stereo v){return {pass(v.l,0),pass(v.r,1)};}
};
struct Isolate {
    Band band;
    float direct=1,wet=0,pole=0;
    void prepare(double sr){*this={};pole=float(1-std::exp(-200/sr));}
    Stereo tick(Stereo x,int mode,float attenuation){
        auto y=band.tick(x);
        const float amount=1-attenuation;
        float target=mode==1?1.f:mode==2?-amount:mode==3?amount:mode==4?.58f:0.f;
        direct+=pole*((mode==1||mode==3?0.f:1.f)-direct);
        wet+=pole*(target-wet);
        return {direct*x.l+wet*y.l,direct*x.r+wet*y.r};
    }
};
constexpr int rows=112;
struct Column {
    int64_t centre=0;
    std::array<float,rows> level{},freq{},score{};
    Column(){level.fill(-120);}
};
inline double rowFor(double hz){return (rows-1)*std::log(hz/32)/std::log(20000./32);}
inline double freqFor(double row){return 32*std::pow(20000./32,row/(rows-1));}
struct Spectrum {
    rv::Fft fft;
    int n=0;
    std::vector<std::complex<float>> bins;
    std::vector<float> win,power;
    void prepare(double sr){
        n=4096*(sr>140000?4:sr>70000?2:1);
        fft.init(n);bins.resize(n);win.resize(n);power.resize(n/2);
        for(int i=0;i<n;++i)win[i]=float(.5-.5*std::cos(2*rv::kPi*i/n));
    }
    Column analyse(const History& history,int64_t end){
        Column c;c.centre=end-n/2;
        for(int i=0;i<n;++i){
            auto v=history.at(end-n+i);
            bins[i]={v.l*win[i],v.r*win[i]};
        }
        fft.run(bins.data(),false);
        for(int i=1;i<n/2;++i)
            power[i]=(std::norm(bins[i])+std::norm(bins[n-i]))*8.f/(n*float(n));
        for(int i=2;i<n/2-1;++i){
            double f=i*history.sr/n;if(f<32||f>20000)continue;
            int j=(int)std::round(rowFor(f));
            float level=10*std::log10(power[i]+1e-12f);
            if(level<=c.level[j])continue;
            c.level[j]=level;c.freq[j]=(float)f;
            if(power[i]>=power[i-1]&&power[i]>=power[i+1]){
                double a=std::log(power[i-1]+1e-15f),b=std::log(power[i]+1e-15f),d=std::log(power[i+1]+1e-15f);
                if(2*b-a-d>1e-8)c.freq[j]=float((i+.5*(d-a)/(2*b-a-d))*history.sr/n);
            }
        }
        for(int j=0;j<rows;++j){
            if((j>0&&c.level[j-1]>c.level[j])||(j+1<rows&&c.level[j+1]>c.level[j]))continue;
            float floor=-90;
            for(int dist=3;dist<=6;++dist)for(int k:{j-dist,j+dist})
                if(k>=0&&k<rows)floor=std::max(floor,c.level[k]);
            c.score[j]=std::clamp(c.level[j]-floor-3,0.f,36.f)*std::clamp((c.level[j]+65)/48,0.f,1.f);
        }
        return c;
    }
};
}
