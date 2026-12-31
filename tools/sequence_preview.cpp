// g++ -std=c++17 -Iinclude tools/sequence_preview.cpp -o preview && ./preview > preview.svg
#include "sequence/Views.h"
#include <iostream>

using namespace kh::seq;
struct Svg
{
    static const char* colour(Ink i)
    {
        constexpr const char* palette[]={"101723","172131","222F46","2B394F","8395B2",
            "27394F","304461","465877","D7E1EC","37455D","101723",
            "8BE4CE","FFBF83","BBA9FF","FBE581"};
        return palette[int(i)];
    }
    void rect(double x,double y,double w,double h,Ink i)
    {
        std::cout<<"<rect x='"<<x<<"' y='"<<y<<"' width='"<<w<<"' height='"<<h
                 <<"' fill='#"<<colour(i)<<"'/>";
    }
    void text(double x,double y,std::string s,Ink i)
    {
        std::cout<<"<text x='"<<x<<"' y='"<<y<<"' fill='#"<<colour(i)<<"'>"<<s<<"</text>";
    }
};

int main()
{
    Clip clip(16,3);
    for(Note n: {Note{0,3,60,0},Note{4,2,64,0},Note{6,2,67,0},Note{8,5,69,0},Note{14,2,67,0},
                 Note{0,6,48,1},Note{6,2,55,1},Note{8,6,53,1},Note{14,2,55,1},
                 Note{2,4,55,2},Note{6,2,59,2},Note{8,4,60,2},Note{12,4,64,2}})
        if(!clip.add(n)) return 1;
    Svg s;
    std::cout<<"<svg xmlns='http://www.w3.org/2000/svg' viewBox='0 0 1064 512' width='1064' height='512' font-family='DejaVu Sans Mono' font-size='14'>";
    s.rect(0,0,1064,512,Ink::base);
    s.text(24,33,"01   TRACKER",Ink::keyWhite);
    s.text(392,33,"02   PIANORULLA",Ink::keyWhite);
    s.text(71,66,"MELODIA",Ink::voice1);
    s.text(171,66,"BASSO",Ink::voice2);
    s.text(271,66,"VASTAÄÄNI",Ink::voice3);
    for(int i=0;i<4;i++) s.text(446+i*150,66,"0"+std::to_string(i+1),Ink::label);
    std::cout<<"<g transform='translate(24 80)'>";
    paintTracker(s,{0,0,25,100,40},340,400,16,3,{{8,0},{8,0}},8,4,[&](Position p){
        std::string name;
        clip.starts(p.row,p.lane,[&](const Note& n){ name=noteName(n.key); });
        return name;
    });
    std::cout<<"</g><g transform='translate(392 80)'>";
    paintRoll(s,{0,71,37.5,400./24,1},clip,648,400,48,4,8);
    std::cout<<"</g></svg>";
}
