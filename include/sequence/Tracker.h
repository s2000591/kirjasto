#pragma once
#include <algorithm>
#include <deque>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace kh::seq
{
struct Position { int row = 0, lane = 0; };
struct Selection
{
    Position anchor, cursor;
    int firstRow() const { return std::min(anchor.row,cursor.row); }
    int firstLane() const { return std::min(anchor.lane,cursor.lane); }
    int lastRow() const { return std::max(anchor.row,cursor.row); }
    int lastLane() const { return std::max(anchor.lane,cursor.lane); }
    bool contains(Position p) const
    {
        return firstRow()<=p.row && p.row<=lastRow() &&
               firstLane()<=p.lane && p.lane<=lastLane();
    }
    void move(Position p, int rows, int lanes, bool extend=false)
    {
        auto fit=[=](Position q) {
            return Position{std::clamp(q.row,0,std::max(1,rows)-1),
                            std::clamp(q.lane,0,std::max(1,lanes)-1)};
        };
        cursor=fit(p);
        anchor=extend ? fit(anchor) : cursor;
    }
    int scroll(int top,int visible,int rows) const
    {
        visible=std::max(1,visible);
        const int shown=std::clamp(top,cursor.row-visible+1,cursor.row);
        return std::clamp(shown,0,std::max(rows-visible,0));
    }
};

// Empty cells, OFF, effects and drum triggers belong to the host's Cell type.
template<class Cell>
class Grid
{
    int height,width;
    std::vector<Cell> cells;
    size_t index(Position p) const
    {
        if(p.row<0 || p.lane<0 || p.row>=height || p.lane>=width)
            throw std::out_of_range("Tracker cell");
        return size_t(p.row)*size_t(width)+size_t(p.lane);
    }
public:
    Grid(int rows,int lanes) : height(rows), width(lanes)
    {
        if(rows<1 || lanes<1 || size_t(rows)>cells.max_size()/size_t(lanes))
            throw std::invalid_argument("Tracker dimensions");
        cells.resize(size_t(rows)*size_t(lanes));
    }
    int rows() const { return height; }
    int lanes() const { return width; }
    Cell& at(Position p) { return cells[index(p)]; }
    const Cell& at(Position p) const { return cells[index(p)]; }
    Grid copy(Selection s) const
    {
        index(s.cursor); index(s.anchor);
        Grid out(s.lastRow()-s.firstRow()+1,s.lastLane()-s.firstLane()+1);
        for(int r=0;r<out.rows();++r) for(int c=0;c<out.lanes();++c)
            out.at({r,c})=at({s.firstRow()+r,s.firstLane()+c});
        return out;
    }
    void paste(Position dest,const Grid& clip)
    {
        index(dest);
        if(this==&clip) { paste(dest,Grid(clip)); return; }
        for(int r=0;r<std::min(height-dest.row,clip.rows());++r)
            for(int c=0;c<std::min(width-dest.lane,clip.lanes());++c)
                at({dest.row+r,dest.lane+c})=clip.at({r,c});
    }
    void clear(Selection s)
    {
        index(s.cursor); index(s.anchor);
        for(int r=s.firstRow();r<=s.lastRow();++r)
            for(int c=s.firstLane();c<=s.lastLane();++c) at({r,c})=Cell{};
    }
    void insert(Position p)
    {
        index(p);
        for(int r=height-1;r>p.row;--r) at({r,p.lane})=at({r-1,p.lane});
        at(p)=Cell{};
    }
    void erase(Position p)
    {
        index(p);
        for(int r=p.row;r<height-1;++r) at({r,p.lane})=at({r+1,p.lane});
        at({height-1,p.lane})=Cell{};
    }
};

// Store once at gesture start, not on every drag event. UI thread only.
template<class State>
class History
{
    std::deque<State> past,future;
    size_t limit;
    bool step(State& now,std::deque<State>& from,std::deque<State>& to)
    {
        if(from.empty()) return false;
        to.push_back(now);
        now=std::move(from.back());
        from.pop_back();
        return true;
    }
public:
    explicit History(size_t capacity=48) : limit(capacity) {}
    void remember(const State& now)
    {
        future.clear();
        if(!limit) return;
        if(past.size()==limit) past.pop_front();
        past.push_back(now);
    }
    bool undo(State& now) { return step(now,past,future); }
    bool redo(State& now) { return step(now,future,past); }
    void clear() { past.clear(); future.clear(); }
};

inline std::optional<int> pianoKey(char key,int octave,
    std::string_view lower="ZSXDCVGBHNJM",std::string_view upper="Q2W3ER5T6Y7UI9O0P")
{
    if(key>='a' && key<='z') key=char(key-'a'+'A');
    auto i=lower.find(key);
    bool high=i==std::string_view::npos;
    if(high) i=upper.find(key);
    if(i>=128 || octave< -1 || octave>9) return {};
    int pitch=12*(octave+1)+(high?12:0)+int(i);
    if(pitch>127) return {};
    return pitch;
}
inline std::string noteName(int key)
{
    static constexpr const char* names[]={"C-","C#","D-","D#","E-","F-","F#","G-","G#","A-","A#","B-"};
    if(key<0 || key>127) return "...";
    std::string name=names[key%12];
    if(key<12 && name.back()=='-') name.pop_back();
    return name+std::to_string(key/12-1);
}

struct TrackerView
{
    int firstRow=0, firstLane=0, rowHeight=18, laneWidth=90, gutter=38;
    std::optional<Position> hit(int x,int y,int rows,int lanes) const
    {
        if(x<gutter || y<0 || rowHeight<=0 || laneWidth<=0 || gutter<0 ||
           firstRow<0 || firstLane<0 || rows<=firstRow || lanes<=firstLane) return {};
        int r=y/rowHeight,c=(x-gutter)/laneWidth;
        if(r>=rows-firstRow || c>=lanes-firstLane) return {};
        return Position{firstRow+r,firstLane+c};
    }
    // A caller can paint directly from an existing song without copying its cells.
    template<class Paint>
    void visit(int width,int height,int rows,int lanes,Selection sel,int play,Paint paint) const
    {
        if(rowHeight<=0 || laneWidth<=0 || gutter<0 || width<=gutter || height<=0 ||
           firstRow<0 || firstLane<0) return;
        for(int r=firstRow;r<rows && r-firstRow<=(height-1)/rowHeight;++r)
            for(int c=firstLane;c<lanes && c-firstLane<=(width-gutter-1)/laneWidth;++c)
            {
                Position p{r,c};
                paint(p,gutter+(c-firstLane)*laneWidth,(r-firstRow)*rowHeight,
                      sel.contains(p),p.row==sel.cursor.row && p.lane==sel.cursor.lane,r==play);
            }
    }
};
}
