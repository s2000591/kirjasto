#include "../tools/ruutu/Project.h"
#include <cassert>
using namespace ruutu;
int main() {
    Project s;
    History<Project> history;
    s.write({2,1},60,90,false);
    s.write({2,1},64,90,true);
    assert(s.clip.notes().size()==2);
    history.remember(s);
    s.clear({2,1});
    assert(s.clip.notes().empty() && history.undo(s));
    PianoRoll roll{0,79,24,16,1};
    auto h=roll.hit(s.clip,60,15*16,1);
    assert(h && s.clip.find(h->id)->key==64);
    assert(s.cutoff[1][2]==96);
}
