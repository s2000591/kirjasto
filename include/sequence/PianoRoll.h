#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <optional>
#include <stdexcept>
#include <vector>

namespace kh::seq
{
using NoteId=std::uint64_t;
struct Note
{
    int start=0, length=1, key=60, lane=0, velocity=100;
    NoteId id=0;
    int end() const { return start+length; }
};

// Optional polyphonic UI model. Each note spans [start,end) in project ticks.
class Clip
{
    int ticks,tracks;
    NoteId next=1;
    std::vector<Note> events;
    bool valid(const Note& n) const
    {
        return n.start>=0 && n.start<ticks && n.length>=1 && n.length<=ticks-n.start &&
               n.key>=0 && n.key<=127 && n.lane>=0 && n.lane<tracks &&
               n.velocity>=1 && n.velocity<=127;
    }
public:
    Clip(int duration,int lanes) : ticks(duration),tracks(lanes)
    {
        if(ticks<1 || tracks<1) throw std::invalid_argument("Clip dimensions");
    }
    int duration() const { return ticks; }
    int lanes() const { return tracks; }
    const std::vector<Note>& notes() const { return events; }
    const Note* find(NoteId id) const
    {
        for(auto& n:events) if(n.id==id) return &n;
        return nullptr;
    }
    NoteId add(Note n)
    {
        if(!valid(n) || !next) return 0;
        n.id=next++;
        events.push_back(n);
        return n.id;
    }
    bool replace(Note n)
    {
        if(!valid(n)) return false;
        for(auto& old:events) if(old.id==n.id) { old=n; return true; }
        return false;
    }
    bool erase(NoteId id)
    {
        for(auto i=events.begin();i!=events.end();++i)
            if(i->id==id) { events.erase(i); return true; }
        return false;
    }
    // Chords keep all their voices. The tracker chooses the formatting.
    template<class Show>
    void starts(int tick,int lane,Show show) const
    {
        for(auto& n:events) if(n.start==tick && n.lane==lane) show(n);
    }
    std::vector<NoteId> select(int first,int end,int low,int high,int lane=-1) const
    {
        std::vector<NoteId> result;
        if(first>=end) return result;
        for(auto& n:events)
            if(n.start<end && n.end()>first && n.key>=low && n.key<=high &&
               (lane<0 || lane==n.lane)) result.push_back(n.id);
        return result;
    }
    // A group either moves intact or stays put. Duplicate ids move only once.
    bool move(const std::vector<NoteId>& ids,int dt,int dk)
    {
        if(ids.empty()) return false;
        for(auto id:ids)
        {
            auto* n=find(id);
            if(!n || dt< -n->start || dt>ticks-n->end() || dk< -n->key || dk>127-n->key)
                return false;
        }
        for(auto& n:events) if(std::find(ids.begin(),ids.end(),n.id)!=ids.end())
        { n.start+=dt; n.key+=dk; }
        return true;
    }
};

enum class Handle { move, left, right };
struct Box { double x,y,w,h; };
struct RollHit { NoteId id; Handle handle; };

struct PianoRoll
{
    int firstTick=0, highestKey=84;
    double pixelsPerTick=8, rowHeight=14;
    int snap=1;

    bool valid() const
    {
        return firstTick>=0 && highestKey>=0 && highestKey<=127 && snap>=1 &&
               std::isfinite(pixelsPerTick) && pixelsPerTick>=1.e-6 &&
               std::isfinite(rowHeight) && rowHeight>=1;
    }
    double x(double tick) const { return (tick-firstTick)*pixelsPerTick; }
    double y(int key) const { return (highestKey-key)*rowHeight; }
    Box box(const Note& n) const { return {x(n.start),y(n.key),n.length*pixelsPerTick,rowHeight}; }
    static bool black(int key)
    {
        return key>=0 && key<=127 && ((0x54a >> (key%12))&1);
    }
    std::optional<Note> draw(double px,double py,int lane,const Clip& clip) const
    {
        if(!valid() || !std::isfinite(px) || !std::isfinite(py) || px<0 || py<0 ||
           lane<0 || lane>=clip.lanes() || py/rowHeight>=highestKey+1 ||
           firstTick+px/pixelsPerTick>=clip.duration()) return {};
        int tick=int(firstTick+px/pixelsPerTick)/snap*snap;
        return Note{tick,std::min(snap,clip.duration()-tick),highestKey-int(py/rowHeight),lane};
    }
    template<class Paint>
    void visit(const Clip& clip,double width,double height,Paint paint,int lane=-1) const
    {
        if(!valid() || width<=0 || height<=0) return;
        for(auto& n:clip.notes())
        {
            if(lane>=0 && lane!=n.lane) continue;
            auto b=box(n);
            if(b.x<width && b.x+b.w>0 && b.y<height && b.y+b.h>0) paint(n,b);
        }
    }
    std::optional<RollHit> hit(const Clip& clip,double px,double py,int lane=-1) const
    {
        if(!valid() || !std::isfinite(px) || !std::isfinite(py) || px<0 || py<0) return {};
        // Last painted note is on top. Middle remains grabbable on short notes.
        for(auto i=clip.notes().rbegin();i!=clip.notes().rend();++i)
        {
            if(lane>=0 && lane!=i->lane) continue;
            auto b=box(*i);
            if(px<b.x || px>=b.x+b.w || py<b.y || py>=b.y+b.h) continue;
            double edge=std::min(5.,b.w*.24);
            return RollHit{i->id, px<b.x+edge ? Handle::left :
                                 px>=b.x+b.w-edge ? Handle::right : Handle::move};
        }
        return {};
    }
    // Use the note and pointer position captured at mouse-down, never the last preview.
    std::optional<Note> drag(Note n,Handle handle,double dx,double dy,int ticks) const
    {
        if(!valid() || !std::isfinite(dx) || !std::isfinite(dy) || n.start<0 ||
           n.start>=ticks || n.length<1 || n.length>ticks-n.start || n.key<0 || n.key>127)
            return {};
        const double dt=std::round(dx/pixelsPerTick/snap)*snap;
        if(handle==Handle::move)
        {
            n.start=int(std::clamp(n.start+dt,0.,double(ticks-n.length)));
            n.key=int(std::clamp(n.key-std::round(dy/rowHeight),0.,127.));
        }
        else if(handle==Handle::left)
        {
            int end=n.end();
            n.start=int(std::clamp(n.start+dt,0.,double(end-1)));
            n.length=end-n.start;
        }
        else n.length=int(std::clamp(n.length+dt,1.,double(ticks-n.start)));
        return n;
    }
};
}
