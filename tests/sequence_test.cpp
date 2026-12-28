#include "sequence/Views.h"
#include "sequence/Tracker.h"
#include <cassert>
#include <iostream>

using namespace kh::seq;
struct Cell { int note=0, fx=0; };

int main()
{
    Selection sel;
    sel.move({3,2},8,3);
    sel.move({1,1},8,3,true);
    assert(sel.contains({2,1}) && !sel.contains({3,0}));
    Grid<Cell> g(8,3);
    g.at({1,1})={128,6};
    g.at({2,1})={129,5};
    auto block=g.copy(sel);
    g.clear(sel);
    assert(!g.at({1,1}).note);
    g.paste({6,2},block);
    assert(g.at({6,2}).fx==6 && g.at({7,2}).note==129);
    g.insert({6,2});
    assert(g.at({7,2}).note==128 && !g.at({6,2}).note);
    g.erase({6,2});
    assert(!g.at({7,2}).fx && g.at({6,2}).note==128);
    g.paste({1,0},g);
    assert(g.at({7,2}).note==128);
    sel.move({55,10},5,2,true);
    assert(sel.lastLane()==1 && sel.scroll(0,3,5)==2);
    TrackerView grid{2,1,18,80,40};
    assert(!grid.hit(39,1,8,3) && !grid.hit(200,2,8,3));
    int count=0;
    grid.visit(200,54,8,3,sel,3,[&](Position p,int x,int y,bool selected,bool cursor,bool play){
        auto q=grid.hit(x,y,8,3);
        assert(q && q->row==p.row && q->lane==p.lane);
        assert(selected==sel.contains(p) && play==(p.row==3));
        if(cursor) assert(p.row==4 && p.lane==1);
        ++count;
    });
    assert(count==6 && pianoKey('z',3)==48 && pianoKey('Q',3)==60);
    assert(!pianoKey('P',9) && !pianoKey('-',4) && pianoKey('A',4,"ASD")==60);
    assert(noteName(0)=="C-1" && noteName(60)=="C-4" && noteName(127)=="G-9");

    Clip clip(32,3);
    PianoRoll roll{4,72,8,12,4};
    assert(roll.black(61) && !roll.black(60));
    auto n=roll.draw(35,12,1,clip);
    assert(n && n->start==8 && n->key==71);
    auto id=clip.add(*n);
    auto chord=clip.add({8,8,67,1});
    auto above=clip.add({8,8,71,2});
    assert(id && chord && above && !clip.add({31,2,127,0}));
    assert(roll.hit(clip,35,13,1)->handle==Handle::left);
    assert(roll.hit(clip,62,13,1)->handle==Handle::right);
    assert(roll.hit(clip,48,13)->id==above && !roll.hit(clip,64,13,1));
    assert(!roll.hit(clip,48,24) && !roll.draw(-1,0,1,clip));
    assert(roll.drag(*n,Handle::right,-999,0,32)->length==1);
    auto grow=roll.drag(*n,Handle::left,-32,0,32);
    assert(grow->start==4 && grow->end()==12);
    auto move=roll.drag(*n,Handle::move,33,12,32);
    assert(move->start==12 && move->key==70);
    int voices=0;
    clip.starts(8,1,[&](const Note&){++voices;});
    assert(voices==2);
    auto ids=clip.select(11,12,60,72,1);
    assert(ids.size()==2 && clip.select(16,18,0,127).empty());
    assert(!clip.move(ids,20,1) && clip.find(id)->start==8);
    History<Clip> edits(2);
    edits.remember(clip);
    assert(clip.move(ids,4,2) && clip.find(chord)->start==12);
    assert(edits.undo(clip) && clip.find(id)->key==71);
    assert(edits.redo(clip) && clip.find(id)->key==73);
    assert(edits.undo(clip));
    edits.remember(clip);
    assert(clip.erase(id) && !edits.redo(clip));
    int visible=0;
    roll.visit(clip,120,72,[&](const Note&,Box){ ++visible; });
    assert(visible==2);
    struct Canvas
    {
        int count=0, notes=0, heads=0;
        void rect(double,double,double w,double h,Ink ink)
        {
            assert(w>=0 && h>=0);
            if(ink==Ink::play) ++heads;
            if(ink==Ink::voice2 || ink==Ink::voice3) ++notes;
        }
        void text(double,double,const std::string&,Ink) { ++count; }
    } canvas;
    paintTracker(canvas,grid,200,54,8,3,sel,3,4,[](Position){return std::string{};});
    assert(canvas.count==9);
    paintRoll(canvas,roll,clip,160,72,40,4,8);
    assert(canvas.notes==2 && canvas.heads==1);
    std::cout<<"Tracker, piano roll and history OK\n";
}
