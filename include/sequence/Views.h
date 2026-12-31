#pragma once
#include "Tracker.h"
#include "PianoRoll.h"

namespace kh::seq
{
// Supply rect(x,y,w,h,ink) and text(x,baseline,string,ink). Clip to the viewport
// before painting. The application chooses fonts, theme and cell contents.
enum class Ink { base, stripe, beat, divider, label, active, selected, cursor,
                 keyWhite, keyBlack, keyLabel, voice1, voice2, voice3, play };

template<class Canvas,class Format>
void paintTracker(Canvas& c,TrackerView v,int w,int h,int rows,int lanes,
                  Selection s,int play,int beat,Format format)
{
    c.rect(0,0,w,h,Ink::base);
    v.visit(w,h,rows,lanes,s,play,[&](Position p,int x,int y,bool selected,bool cursor,bool active){
        int baseline=y+v.rowHeight*7/10;
        if(p.lane==v.firstLane)
            c.text(6,baseline,(p.row<10?"0":"")+std::to_string(p.row),active?Ink::play:Ink::label);
        auto bg=cursor?Ink::cursor:selected?Ink::selected:active?Ink::active:
                beat>0 && p.row%beat==0?Ink::beat:Ink::stripe;
        c.rect(x,y,std::max(0,v.laneWidth-2),std::max(0,v.rowHeight-1),bg);
        auto value=format(p);
        c.text(x+7,baseline,value.empty()?"...":value,
               value.empty()?Ink::label:Ink(int(Ink::voice1)+p.lane%3));
    });
}

template<class Canvas>
void paintRoll(Canvas& c,const PianoRoll& v,const Clip& clip,int w,int h,int keys,
               int beat,double play,int lane=-1,NoteId selected=0)
{
    if(!v.valid() || w<=keys || h<=0 || keys<0) return;
    c.rect(0,0,w,h,Ink::base);
    for(int key=v.highestKey;key>=0 && v.y(key)<h;--key)
    {
        double y=v.y(key);
        bool black=PianoRoll::black(key);
        c.rect(0,y,keys,v.rowHeight-1,black?Ink::keyBlack:Ink::keyWhite);
        if(key%12==0 && keys>=34) c.text(5,y+v.rowHeight*.72,noteName(key),Ink::keyLabel);
        c.rect(keys,y,w-keys,v.rowHeight-1,black?Ink::base:Ink::stripe);
    }
    // Skip fine divisions at distant zoom rather than looping over every tick.
    auto divisions=[&](int step,Ink ink){
        if(step<1 || step*v.pixelsPerTick<3) return;
        std::int64_t tick=v.firstTick;
        tick+= (step-tick%step)%step;
        for(;tick<clip.duration() && v.x(double(tick))<w-keys;tick+=step)
            c.rect(keys+v.x(double(tick)),0,1,h,ink);
    };
    divisions(v.snap,Ink::divider);
    divisions(beat,Ink::label);
    v.visit(clip,w-keys,h,[&](const Note& n,Box b){
        double start=std::max(0.,b.x),end=std::min(double(w-keys),b.x+b.w);
        double width=std::max(0.,end-start-std::min(2.,(end-start)*.1));
        auto ink=Ink(int(Ink::voice1)+n.lane%3);
        if(n.id==selected) c.rect(keys+start,b.y,end-start,b.h,Ink::play);
        c.rect(keys+start,b.y+1,width,std::max(0.,b.h-2),ink);
        if(width>=38 && b.h>=15) c.text(keys+start+5,b.y+b.h*.71,noteName(n.key),Ink::keyLabel);
    },lane);
    if(play>=0 && play<clip.duration() && v.x(play)>=0 && v.x(play)<w-keys)
        c.rect(keys+v.x(play),0,2,h,Ink::play);
}
}
