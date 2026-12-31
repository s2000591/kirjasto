#ifdef NDEBUG
#undef NDEBUG
#endif
#include "Inspection.h"
#include <cassert>
#include <cstdio>
using namespace kfx::inspect;
int main(){
    for(double sr:{44100.,48000.,96000.,192000.}){
        History h(sr,.5);
        Spectrum fft;fft.prepare(sr);
        Isolate cut,delta;
        for(auto* a:{&cut,&delta}){a->prepare(sr);a->band.set(sr,3420,10);}
        for(int i=0;i<sr;++i){
            float x=.5f*std::sin(2*kfx::rv::kPi*3420*i/sr);
            Stereo s{x,-x};
            auto y=h.tick(s,false,false,0,.2);
            assert(y.l==x&&y.r==-x);
            auto u=cut.tick(s,2,.25f),v=delta.tick(s,3,.25f);
            if(i>sr*.2)assert(std::abs(u.l+v.l-x)<.0001 && std::abs(u.l-.25*x)<.0002);
        }
        h.publish();auto c=fft.analyse(h,h.written);
        auto j=std::max_element(c.score.begin(),c.score.end())-c.score.begin();
        assert(std::abs(c.freq[j]-3420)<1 && c.score[j]>15);
        float mx=0;
        for(int i=0;i<sr;++i)mx=std::max(mx,peak(h.tick({},true,true,c.centre,.2)));
        h.publish();assert(h.written==sr && mx>.49);
        printf("%.0f Hz: %.2f Hz, loop + null OK\n",sr,c.freq[j]);
    }
}
