#pragma once
// Stereo resonators and nonlinear inserts. C++17, no allocation after prepare().
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <vector>

namespace kfx {
namespace isku {
constexpr double tau = 6.283185307179586;
inline double clean(double x) { return std::isfinite(x) ? std::clamp(x,-8.,8.) : 0.; }
inline double sat(double x) { return x/std::sqrt(1.+x*x); }
struct Ring {
    std::vector<double> data;
    int pos=0, valid=0;
    void prepare(int n) { data.resize(size_t(n)); reset(); }
    void reset() { pos=valid=0; }
    void push(double x) {
        data[size_t(pos)]=x;
        if(++pos==int(data.size())) pos=0;
        valid=std::min(valid+1,int(data.size()));
    }
    double get(int d) const {
        if(d>valid||d<1) return 0;
        return data[size_t(pos>=d ? pos-d : pos+int(data.size())-d)];
    }
    double read(double d) const {
        int n=int(d); return get(n)+(d-n)*(get(n+1)-get(n));
    }
};
}

// A complete positive-going zero-crossing interval read backwards or folded twice.
struct Aaltojakso {
    isku::Ring ring;
    int age=0, length=0;
    double prev=0;
    void prepare(double fs) { ring.prepare(int(fs*.16)+4); reset(); }
    void reset() { ring.reset(); age=length=0; prev=0; }
    double process(double x,double shape) {
        int limit=int(ring.data.size()/3);
        if(prev<=0 && x>0 && age>=4) { length=age; age=0; }
        if(age>=limit) { age=length=0; }
        double y=x;
        if(length && age<length) {
            double back=ring.get(2*age+1);
            double fold=ring.get(age+length-(2*age)%length);
            y=back+shape*(fold-back);
        }
        ring.push(x); ++age; prev=x; return y;
    }
};

struct Valokaari {
    double charge=0,pulse=0;
    double process(double x,double shape,double fs) {
        charge+=std::abs(x)*(500.+22000.*shape)/fs;
        pulse*=std::max(0.,1.-6000./fs);
        if(charge>=1.) { charge-=std::floor(charge); pulse=std::copysign(1.,x); }
        return isku::sat(x*.6+pulse);
    }
};

// Orthonormal 8x8 DCT-II. One completed tile behind the write head.
class Kuvavirhe {
    double basis[8][8]{},tile[64]{},out[64]{};
    int pos=0;
    void convert(double amount) {
        double tmp[8][8]{},freq[8][8]{};
        for(int y=0;y<8;++y) for(int u=0;u<8;++u)
            for(int x=0;x<8;++x) tmp[y][u]+=tile[y*8+x]*basis[u][x];
        for(int v=0;v<8;++v) for(int u=0;u<8;++u) {
            double z=0;
            for(int y=0;y<8;++y) z+=basis[v][y]*tmp[y][u];
            double q=amount*amount*(.02+.012*(u*u+v*v));
            freq[v][u]=q>0 ? std::round(z/q)*q : z;
        }
        for(int y=0;y<8;++y) for(int u=0;u<8;++u) {
            tmp[y][u]=0;
            for(int v=0;v<8;++v) tmp[y][u]+=basis[v][y]*freq[v][u];
        }
        for(int y=0;y<8;++y) for(int x=0;x<8;++x) {
            double z=0;
            for(int u=0;u<8;++u) z+=basis[u][x]*tmp[y][u];
            out[8*y+x]=z;
        }
    }
public:
    Kuvavirhe() {
        for(int k=0;k<8;++k) for(int i=0;i<8;++i)
            basis[k][i]=(k?.5:std::sqrt(.125))*std::cos(isku::tau*(2*i+1)*k/32.);
    }
    double process(double x,double amount) {
        double y=out[pos]; tile[pos++]=x;
        if(pos==64) { convert(amount); pos=0; }
        return y;
    }
};

// Material: four allpass stages with explicit phase compensation at the fundamental.
struct Dispersio {
    double state[4]{},a=0;
    double set(double shape,double w) {
        a=.94-.89*shape;
        return 8.*std::atan((1.-a)/(1.+a)*std::tan(w*.5))/w;
    }
    double process(double x) {
        for(auto& z:state) { double y=a*x+z; z=x-a*y; x=y; } return x;
    }
};
struct ResonanssiSilmukka {
    isku::Ring delay;
    Dispersio ap;
    double time=100,damp=0,lp=0;
    void prepare(double fs) { delay.prepare(int(fs/18)+16); reset(); }
    void reset() { delay.reset(); ap={}; lp=0; }
    void set(double fs,double hz,double shape,double dark) {
        double w=isku::tau*hz/fs;
        damp=.82*dark;
        double phase=std::atan2(damp*std::sin(w),1.-damp*std::cos(w))/w;
        time=std::max(1.,fs/hz-ap.set(shape,w)-phase);
    }
    double process(double x) {
        delay.push(x);
        double y=ap.process(delay.read(time));
        lp+= (1.-damp)*(y-lp); return lp;
    }
};
struct Solukko {
    unsigned bits=0x1349;
    void step(double shape) {
        constexpr unsigned rules[]={90,150,30,110,54,184};
        unsigned rule=rules[std::clamp(int(6*shape),0,5)],next=0;
        unsigned wrap=(bits<<1)|(bits>>15)|((bits&1)<<17);
        for(unsigned j=0;j<16;++j) next|=((rule>>((wrap>>j)&7))&1)<<j;
        bits=next?next:0x1349;
    }
};
struct Elinkaari {
    double energy=0;
    double gain(double x,double rate,double strength) {
        energy+=rate*(x*x-energy);
        return (1.+.025*strength)/(1.+strength*energy);
    }
};

// A moving grain pair reads from the strongest of four input bands.
struct Hengitys {
    isku::Ring ring;
    struct Band { double re=0,im=0,c=0,s=0,level=0; } bands[4];
    double phase=0,rate=0,decay=0;
    void prepare(double fs) {
        ring.prepare(int(.15*fs)+8); rate=1./fs;
        double hz=350.;
        for(auto& b:bands) {
            b.c=std::cos(isku::tau*hz/fs); b.s=std::sin(isku::tau*hz/fs); hz*=2.;
        }
        decay=std::exp(-800./fs); reset();
    }
    void reset() { ring.reset(); phase=0; for(auto& b:bands)b.re=b.im=b.level=0; }
    double process(double x,double shape) {
        Band* best=bands;
        for(auto& b:bands) {
            double z=decay*(b.re*b.c-b.im*b.s)+(1.-decay)*x;
            b.im=decay*(b.re*b.s+b.im*b.c); b.re=z;
            b.level+=rate*45.*(z*z+b.im*b.im-b.level);
            if(b.level>best->level) best=&b;
        }
        ring.push(2.*best->re);
        double span=.024+.09*shape;
        phase+=rate/span; if(phase>=1.)phase-=1.;
        auto grain=[&](double p) {
            return ring.read(1.+p*span/rate*(.15+.7*shape))*(.5-.5*std::cos(isku::tau*p));
        };
        return grain(phase)+grain(phase<.5?phase+.5:phase-.5);
    }
};

struct Takaisku {
    enum Body { Kieli, Lasi, Solut, Kilpailu, HengitysRunko };
    enum Colour { Puhdas, Putki, Kaari, Jakso, Kuva, Rengas, Lukko };
    struct Params {
        int body=Kieli, colour=Puhdas, position=1;
        double hz=220, feed=.92, material=.35, dark=.25, drive=.24, shape=.4, orbit=0, speed=4;
        bool freeze=false;
    };
private:
    struct Insert {
        Valokaari arc;
        Aaltojakso cycle;
        Kuvavirhe image;
        double phase=0,err=0;
        void reset() { arc={}; cycle.reset(); image={}; phase=err=0; }
        double process(double x,const Params& p,double fs) {
            double y=x;
            switch(p.colour) {
                case Putki: y=isku::sat(x*(1.+6.*p.shape));break;
                case Kaari: y=arc.process(x,p.shape,fs);break;
                case Jakso: y=cycle.process(x,p.shape);break;
                case Kuva: y=image.process(x,p.shape);break;
                case Rengas: case Lukko:{
                    double ratio=1.+std::round(p.shape*3.);
                    double osc=std::sin(phase);
                    err+=std::min(1.,250./fs)*(x*std::cos(phase)-err);
                    double correction=p.colour==Lukko?std::clamp(err*.4,-.01,.01):0.;
                    phase+=isku::tau*p.hz*ratio*(1.+correction)/fs;
                    if(phase>=isku::tau)phase-=isku::tau;
                    y=p.colour==Lukko ? osc*std::min(1.,std::abs(x)*2.):x*osc;
                    break;
                }
            }
            return x+p.drive*(y-x);
        }
    };
    struct Mode { double c=0,s=0,a=0,b=0,gate=0,fatigue=0; };
    struct Channel {
        ResonanssiSilmukka loop;
        Hengitys breath;
        Insert insert;
        Elinkaari life;
        Mode modes[16]{};
        isku::Ring history;
        double last=0;
        void reset() {
            history.reset(); loop.reset(); breath.reset(); insert.reset(); life={}; last=0;
            for(auto& m:modes)m={};
        }
    } ch[2];
    int play=0;
    Params p;
    Solukko cells;
    double fs=48000,step=0,co=1,si=0,radius=.99;
    double bank(Channel& channel,double x,int side) {
        double y=0;
        for(int i=0;i<16;++i) {
            auto& m=channel.modes[i];
            if(m.c==0 && m.s==0)continue;
            double target=p.body==Solut ? double((cells.bits>>((i+side)%16))&1) :
                1./(1.+30.*m.fatigue);
            m.gate+=std::min(1.,600./fs)*(target-m.gate);
            double a=radius*(m.a*m.c-m.b*m.s)+x*.018*(.05+.95*m.gate);
            m.b=radius*(m.a*m.s+m.b*m.c); m.a=a;
            m.fatigue+=(1.+p.speed)/fs*(a*a+m.b*m.b-m.fatigue);
            y+=a*m.gate;
        }
        return isku::sat(y);
    }
public:
    void prepare(double sampleRate) {
        fs=std::clamp(sampleRate,8000.,384000.);
        for(auto& c:ch){ c.history.prepare(int(fs*.25)+4); c.loop.prepare(fs); c.breath.prepare(fs); c.insert.cycle.prepare(fs); }
        reset();
    }
    void reset() { for(auto& c:ch)c.reset(); play=0; step=0; cells={}; set(p); }
    void set(Params q) {
        if(!q.freeze)play=0;
        p=q;
        p.hz=std::clamp(isku::clean(q.hz/1000.)*1000.,20.,std::min(fs/12.,4000.));
        p.feed=std::clamp(isku::clean(q.feed),-.999,.999);
        for(double* v:{&p.material,&p.dark,&p.drive,&p.shape})*v=std::clamp(isku::clean(*v),0.,1.);
        p.speed=std::clamp(isku::clean(q.speed/10.)*10.,.1,40.);
        p.orbit=std::clamp(isku::clean(q.orbit),-1.,1.);
        co=std::cos(p.orbit*1.35); si=std::sin(p.orbit*1.35);
        radius=std::exp(-(4.+p.dark*100.)/fs);
        for(auto& c:ch) {
            c.loop.set(fs,p.hz,p.body==Kieli?0.:p.material,p.dark);
            for(int i=0;i<16;++i) {
                auto& m=c.modes[i];
                double f=p.hz*(i+1)*std::sqrt(1.+p.material*.002*i*i);
                if(f>=.46*fs){m={};continue;}
                m.c=std::cos(isku::tau*f/fs); m.s=std::sin(isku::tau*f/fs);
            }
        }
    }
    void process(double& l,double& r) {
        if(p.freeze) {
            // Loop a fixed capture. Read the older overlap at the end of each cycle.
            int len=int(fs*.2), fade=int(fs*.01);
            for(int i=0;i<2;++i){
                auto& h=ch[i].history;
                double t=std::min(1.,double(play)/fade);
                (i?r:l)=(1.-t)*h.get(std::max(1,fade-play))+t*h.get(len+fade-play);
            }
            if(++play>=len)play=0;
            return;
        }
        step+=p.speed/fs;
        if(step>=1.) { step-=1.; cells.step(p.shape); }
        double fb[]={co*ch[0].last-si*ch[1].last,si*ch[0].last+co*ch[1].last};
        for(int i=0;i<2;++i) {
            auto& c=ch[i];
            double& out=i?r:l;
            double x=isku::clean(out);
            if(p.position==0)x=c.insert.process(x,p,fs);
            if(p.position==1)fb[i]=c.insert.process(fb[i],p,fs);
            double gain=p.feed;
            if(p.body==Kilpailu)gain*=c.life.gain(fb[i],80./fs,p.material);
            double z=isku::sat(.72*x+gain*fb[i]);
            double y=c.loop.process(z);
            // The modal bank has high narrow peaks. Feed the string back separately
            // so that a single modal peak cannot drive every other mode to saturation.
            double feedback=y;
            if(p.body==Solut||p.body==Kilpailu)y=.68*y+.50*bank(c,z,i);
            if(p.body==HengitysRunko)y=.38*y+.62*c.breath.process(z,p.material);
            c.last=isku::clean(feedback);
            out=p.position==2?c.insert.process(y,p,fs):y;
            c.history.push(out);
        }
    }
};
} // namespace kfx
