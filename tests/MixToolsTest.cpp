#ifdef NDEBUG
#undef NDEBUG
#endif
#include "MixTools.h"
#include <cassert>
#include <cstdio>
using namespace kfx::inspect;
int main(){
    for(double sr:{44100.,48000.,96000.,192000.}){
        Duck d;d.configure(sr,80,2,100);
        Match m;m.prepare(sr);
        double lo=0,hi=0;
        for(int i=0;i<sr*2;++i){
            float a=.5f*std::sin(2*kfx::rv::kPi*80*i/sr);
            float b=.5f*std::sin(2*kfx::rv::kPi*4000*i/sr);
            auto v=d.tick({a,b},{a,a},-32,12);
            if(i>sr){lo+=v.l*v.l;hi+=v.r*v.r;}
            m.tick({a,b},{.5f*a,.5f*b});
        }
        assert(lo/hi<.08 && hi/sr>.12 && std::abs(m.gain-2)<.01);
        Clip c;c.prepare();float top=0;int pos=0;
        for(int i=0;i<256;++i){auto y=c.tick({float(i==0),0},0,1,1);if(y.l>top){top=y.l;pos=i;}}
        assert(pos==32 && top>.8f);
        assert(overlap(-10,-10)>overlap(-10,-34));
    }
    puts("Duck, match, overlap, clip latency OK");
}
