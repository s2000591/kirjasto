#pragma once
#include "sequence/PianoRoll.h"
#include "sequence/Tracker.h"
#include "sequence/Clock.h"
namespace ruutu {
using namespace kh::seq;
constexpr int rows=32, tracks=4;
struct Project {
    std::array<Lane,tracks> lanes{};
    std::array<std::array<Step,rows>,tracks> steps{};
    Clip clip{rows,tracks};
    std::array<std::array<int,rows>,tracks> cutoff{};
    Project() { for(auto& l:lanes) l.length=rows; for(auto& line:cutoff) line.fill(96); }
    void clear(Position p) {
        auto ids=clip.select(p.row,p.row+1,0,127,p.lane);
        for(auto id:ids) if(clip.find(id)->start==p.row) clip.erase(id);
    }
    void write(Position p,int key,int velocity,bool chord) {
        if(!chord) clear(p);
        clip.add({p.row,1,key,p.lane,velocity});
    }
};
}
