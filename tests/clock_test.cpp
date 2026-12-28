#include "sequence/Clock.h"
#include <cassert>
#include <tuple>
using namespace kh::seq;
using Hit=std::tuple<int,int,int>;
int main() {
    Clip clip(8,2);
    clip.add({0,2,60,0}); clip.add({1,1,60,0}); clip.add({0,1,62,1});
    std::array<Lane,2> lanes{};
    lanes[0].length=3; lanes[1].length=2; lanes[1].period=48;
    std::array<std::array<Step,8>,2> fx{};
    auto read=[&](int t,int r){return fx[t][r];};
    Clock<2> clock;
    std::vector<Hit> hits;
    int now=0,active[2][128]{},controls=0;
    auto emit=[&](Event e){
        auto& v=active[e.lane][e.key];
        if(e.kind==Kind::control) { controls++; assert(e.value==73); }
        else if(e.kind==Kind::on) {assert(!v); v=1;hits.emplace_back(now,e.lane,e.key);}
        else {assert(v);v=0;}
    };
    auto run=[&](int start,int end){
        clock.reset(start);hits.clear();controls=0;
        for(now=start;now<end;now++) clock.tick(now,clip,lanes,read,emit);
        clock.stop(emit);
        for(auto& line:active) for(int v:line) assert(!v);
    };
    run(0,289);
    assert((hits==std::vector<Hit>{{0,0,60},{0,1,62},{96,0,60},{96,1,62},{192,1,62},{288,0,60},{288,1,62}}));
    fx[1][0].chance=0;
    auto& a=fx[0][0]; a.repeats=3;a.slide=2;a.cut=12;a.transpose=12;a.cc=74;a.value=73;
    lanes[0].swing=10; lanes[0].groove[1]=3;fx[0][1].micro=-20;
    run(0,200);
    assert(controls==1 && (hits==std::vector<Hit>{{0,0,72},{32,0,74},{64,0,76},{89,0,60}}));
    run(96,200);assert((hits==std::vector<Hit>{{96,0,60}}));
    a.every=2; a.phase=1;fx[0][1].mute=true;
    run(0,800); assert(hits.size()==3 && std::get<0>(hits[0])==298);
    lanes[0].jitter=17; a.chance=50;
    run(0,9000); auto first=hits;run(0,9000);assert(first==hits && !hits.empty() && hits.size()<45);
}
