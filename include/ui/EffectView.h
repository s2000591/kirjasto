#pragma once
#include "../EffectTrace.h"
#include "../Reverbs.h"
#include <juce_gui_basics/juce_gui_basics.h>

namespace kfx {
struct EffectView : juce::Component {
    using G=juce::Graphics;
    using C=juce::Colour;
    using P=juce::Point<float>;
    using R=juce::Rectangle<float>;
    using S=juce::String;
    using Frame=EffectTrace::Frame;
    C accent, white{0xffe6edf4}, grey{0xffa4b1c2}, gold{0xffffbc76}, aqua{0xff67e1cd};
    R box;
    explicit EffectView(C c):accent(c){fft.init(N);}
    static constexpr int N=4096;
    rv::Fft fft;
    std::array<Frame,N> samples{};
    std::array<std::array<float,3>,800> peaks{};
    std::array<float,3> peak{};
    int pos=0, cursor=0, partial=0;
    float rate=48000;
    void read(EffectTrace& t,double sr){
        rate=sr>0?float(sr):48000.f;
        t.drain([&](Frame f){
            samples[pos]=f; pos=(pos+1)%N;
            peak[0]=std::max(peak[0],std::abs(f.in));
            peak[1]=std::max({peak[1],std::abs(f.left),std::abs(f.right)});
            peak[2]=std::max(peak[2],std::abs(f.key));
            if(++partial>=int(rate*.005f)){
                peaks[cursor]=peak;cursor=(cursor+1)%800;peak={};partial=0;
            }
        });
    }
    void label(G& g,S word,float x,float y,C c,float w=300,float h=15){
        g.setColour(c);g.setFont(juce::FontOptions(h));
        g.drawText(word,R(x,y,w,20),juce::Justification::centredLeft);
    }
    void panel(G& g,S title,S hint){
        auto r=getLocalBounds().toFloat();
        g.setGradientFill(juce::ColourGradient(C(0xff19202c),0,0,C(0xff0a0e14),0,r.getHeight(),false));
        g.fillRoundedRectangle(r,9);
        box=r.reduced(20,0).withTrimmedTop(36).withTrimmedBottom(25);
        label(g,title,18,8,accent,r.getWidth()*.36f,16);
        label(g,hint,r.getWidth()*.4f,8,grey,r.getWidth()*.58f,14);
        g.setColour(white.withAlpha(.065f));
        for(int i=0;i<=4;++i)g.drawHorizontalLine(int(box.getY()+box.getHeight()*i/4),box.getX(),box.getRight());
    }
    static float db(float v){return 20*std::log10(std::max(1.e-6f,v));}
    static float unit(float x){return std::clamp(x,0.f,1.f);}
    static float hz(float x){return 20.f*std::pow(1000.f,x);}
    static float norm(float x){return unit(std::log10(std::max(20.f,x)/20.f)/3.f);}
    void dot(G& g,P p,C c,float r=4){
        g.setColour(c.withAlpha(.15f));g.fillEllipse(p.x-2*r,p.y-2*r,4*r,4*r);
        g.setColour(c);g.fillEllipse(p.x-r,p.y-r,2*r,2*r);
    }
    template<class F> void curve(G& g,R r,C c,int n,F value,float width=1.6f){
        juce::Path path;
        for(int i=0;i<n;++i){
            P p{r.getX()+r.getWidth()*i/(n-1),r.getBottom()-unit(value(i))*r.getHeight()};
            if(i)path.lineTo(p);else path.startNewSubPath(p);
        }
        g.setColour(c);g.strokePath(path,juce::PathStrokeType(width));
    }
    void scale(G& g){
        for(int f:{30,60,120,250,500,1000,2000,4000,8000,16000}){
            float x=box.getX()+norm(float(f))*box.getWidth();
            g.setColour(white.withAlpha(.07f));g.drawVerticalLine(int(x),box.getY(),box.getBottom());
            label(g,f<1000?S(f):S(f/1000)+"k",x-9,box.getBottom()+2,grey,40,12);
        }
    }
    void spectrum(G& g,int ch,C c){
        std::array<std::complex<float>,N> b;
        for(int i=0;i<N;i++){
            auto s=samples[(pos+i)%N];
            b[i]=(ch==0?s.in:ch==1?.5f*(s.left+s.right):s.key)*(.5f-.5f*std::cos(6.2831853f*i/N));
        }
        fft.run(b.data(),false);
        curve(g,box,c,500,[&](int i){
            float v=0;
            int k=int(std::round(hz(i/499.f)*N/rate));
            int end=std::min(N/2,int(std::round(hz((i+1)/499.f)*N/rate)));
            for(;k<=end;++k)v=std::max(v,std::abs(b[k]));
            return (db(v*(4.f/N))+90)/96;
        });
    }
    void history(G& g,int ch,C c,int n=800){
        curve(g,box,c,n,[&](int i){return (db(peaks[(cursor+800-n+i)%800][ch])+60)/66;});
    }
    void stereo(G& g,R r){
        auto p=r.getCentre();float a=.48f*std::min(r.getWidth(),r.getHeight());
        g.setColour(grey.withAlpha(.28f));
        g.drawEllipse(p.x-a,p.y-a,2*a,2*a,1);
        g.drawLine(p.x,p.y-a,p.x,p.y+a);
        g.drawLine(p.x-a,p.y,p.x+a,p.y);
        g.setColour(accent.withAlpha(.34f));
        for(auto s:samples){
            float x=std::clamp(s.left-s.right,-1.f,1.f),y=std::clamp(s.left+s.right,-1.f,1.f);
            g.fillRect(p.x+x*a,p.y-y*a,1.4f,1.4f);
        }
    }
};
}
