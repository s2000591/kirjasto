#pragma once
#include "PianoRoll.h"
#include <array>
namespace kh::seq {
// One sixteenth = 96 pulses. Emit the next row up to 48 pulses early.
// The caller supplies monotonically increasing pulse numbers.
struct Step {
    int chance=100, every=1, phase=0, repeats=1, micro=0;
    int cc=-1, value=0, transpose=0, slide=0, cut=0;
    bool mute=false;
};
struct Lane {
    int length=16, period=96, swing=0, jitter=0;
    std::array<int,16> groove{};
};
enum class Kind { off, control, on };
struct Event {Kind kind; int lane,key,value;};
inline unsigned scatter(unsigned x) {
    x^=x>>16; x*=0x7feb352du; x^=x>>15; x*=0x846ca68bu; return x^(x>>16);
}
inline int timing(const Lane& l,const Step& s,long long index,int lane,unsigned seed) {
    int j=std::clamp(l.jitter,0,24);
    int noise=int(scatter(seed+unsigned(index)*31u+unsigned(lane))%unsigned(2*j+1))-j;
    int offset=std::clamp(s.micro,-48,48)+std::clamp(l.groove[index%16],-48,48)
        +(index%2?std::clamp(l.swing,-48,48):0)+noise;
    int limit=(std::clamp(l.period,2,384)-1)/2;
    return std::clamp(offset,-limit,limit);
}
template<int Tracks>
class Clock {
    std::array<std::array<long long,128>,Tracks> ends{};
    long long first=0;
public:
    void reset(long long pulse) { first=std::max(0LL,pulse); ends={}; }
    template<class Emit> void stop(Emit emit) {
        for(int t=0;t<Tracks;t++) for(int k=0;k<128;k++) if(ends[t][k]) {
            emit(Event{Kind::off,t,k,0}); ends[t][k]=0;
        }
    }
    template<class Read,class Emit>
    void tick(long long now,const Clip& clip,const std::array<Lane,Tracks>& lanes,
              Read read,Emit emit,unsigned seed=1) {
        if(now<first) return;
        for(int t=0;t<Tracks && t<clip.lanes();++t) {
            for(int k=0;k<128;k++) if(ends[t][k] && ends[t][k]<=now) {
                emit(Event{Kind::off,t,k,0}); ends[t][k]=0;
            }
            auto& l=lanes[t];
            int len=std::clamp(l.length,1,clip.duration()), period=std::clamp(l.period,2,384);
            for(auto i=std::max(0LL,now/period-1);i<=now/period+1;++i) {
                int row=int(i%len);
                Step s=read(t,row);
                if(s.mute || (i/len)%std::max(1,s.every)!=s.phase) continue;
                if(int(scatter(unsigned(i)*101u+unsigned(t)*17u+seed+991u)%100)>=s.chance) continue;
                auto base=i*period;
                if(base<first) continue;
                auto start=std::max(first,base+timing(l,s,i,t,seed));
                int count=std::clamp(s.repeats,1,std::min(period,16));
                if(now==start && s.cc>=0 && s.cc<128)
                    emit(Event{Kind::control,t,s.cc,std::clamp(s.value,0,127)});
                if(now<start || now>=start+period) continue;
                int hit=int(((now-start+1)*count-1)/period);
                if(start+hit*period/count!=now) continue;
                clip.starts(row,t,[&](const Note& n){
                    int key=std::clamp(n.key+std::clamp(s.transpose,-127,127)+hit*std::clamp(s.slide,-127,127),0,127);
                    auto& end=ends[t][key];
                    if(end) emit(Event{Kind::off,t,key,0});
                    long long duration=count==1?1LL*n.length*period:period/count;
                    end=now+(s.cut>0?std::min<long long>(duration,s.cut):duration);
                    emit(Event{Kind::on,t,key,n.velocity});
                });
            }
        }
    }
};
}
