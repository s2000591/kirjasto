#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include "Tooltip.h"
#include <array>
#include <cmath>
namespace kh::ui {
// Alueiden sävyt, kun yksi korostusväri ei riitä: ison instrumentin osat erottuvat toisistaan joka teemassa.
// Järjestys on pysyvä. Pieni plugini käyttää pelkkää accent-väriä.
enum class Area { source, filter, output, modulation };
struct Skin {
    const char* id;
    const char* name;
    juce::uint32 background, panel, text, secondary, accent, dial;
    std::array<juce::uint32,4> area;
    juce::Colour colour(Area a)const{return juce::Colour(area[size_t(a)]);}
};
// Galleriatesti vaatii: tekstit ja korostukset vähintään 4,5:1 pohjaansa vasten, säätimien reunat vähintään 3:1.
inline constexpr std::array<Skin,6> skins{{
    {"dark","Studio Dark",0xff141b22,0xff202c36,0xfff1f7fa,0xffaec2cf,0xff74e4be,0xff354855,{0xffffb45e,0xff5cc8f2,0xff74e4be,0xffc3a6ff}},
    {"light","Studio Light",0xffe2e8ee,0xfff8fbff,0xff142334,0xff425971,0xff075aa1,0xffcbd9e6,{0xff994400,0xff075aa1,0xff17663a,0xff6a3fb0}},
    {"vintage","Vintage",0xff30241f,0xff49382b,0xfffff1d4,0xffe2c7a6,0xffffbb62,0xffe7cea3,{0xffffbb62,0xff8fd3e6,0xffb8d67c,0xffe0b6f2}},
    {"digital","Digital",0xff081020,0xff12213a,0xffe4f9ff,0xff9ec6e3,0xff4cf3ee,0xff183c5b,{0xffffb067,0xff4cf3ee,0xff8be98b,0xffc2a8ff}},
    {"lab","Laboratorio",0xffb7b6aa,0xffdfdfd3,0xff242721,0xff41443d,0xff7f200c,0xff454841,{0xff7f200c,0xff0c4a66,0xff30500c,0xff55307c}},
    {"contrast","High Contrast",0xff000000,0xff111111,0xffffffff,0xffffffff,0xffffed31,0xff000000,{0xffffa640,0xff5fd8ff,0xff7dff8a,0xffff9de6}}
}};
// WCAG-kontrasti 1-21
inline float contrast(juce::Colour a,juce::Colour b){
    auto lum=[](juce::Colour c){
        auto k=[](float v){return v<=0.03928f?v/12.92f:std::pow((v+0.055f)/1.055f,2.4f);};
        return 0.2126f*k(c.getFloatRed())+0.7152f*k(c.getFloatGreen())+0.0722f*k(c.getFloatBlue());
    };
    const float x=lum(a),y=lum(b);
    return (std::max(x,y)+0.05f)/(std::min(x,y)+0.05f);
}
inline int skinIndex(const juce::String& id){
    for(int i=0;i<int(skins.size());++i)if(id==skins[i].id)return i;
    return 0;
}
struct KitLook final:juce::LookAndFeel_V4 {
    Skin s=skins[0];
    void apply(int index){
        using namespace juce;
        s=skins.at(size_t(index));
        for(auto id:{int(ComboBox::backgroundColourId),int(PopupMenu::backgroundColourId),
            int(TextButton::buttonColourId),int(TooltipWindow::backgroundColourId),
            int(TextEditor::backgroundColourId)})setColour(id,Colour(s.panel));
        for(auto id:{int(ComboBox::textColourId),int(PopupMenu::textColourId),int(Label::textColourId),
            int(TextButton::textColourOffId),int(TextEditor::textColourId),int(TooltipWindow::textColourId),
            int(ToggleButton::textColourId),int(ComboBox::arrowColourId)})setColour(id,Colour(s.text));
        for(auto id:{int(ComboBox::outlineColourId),int(TooltipWindow::outlineColourId),
            int(PopupMenu::highlightedBackgroundColourId),int(ToggleButton::tickColourId),
            int(ScrollBar::thumbColourId),int(Slider::textBoxTextColourId)})setColour(id,Colour(s.accent));
        setColour(PopupMenu::highlightedTextColourId,Colour(s.background));
        // Pois päältä olevan kytkimen reuna. JUCEn oletus on vaalea ja katoaa vaalealla pohjalla.
        setColour(ToggleButton::tickDisabledColourId,Colour(s.secondary));
        setColour(Slider::textBoxOutlineColourId,Colours::transparentBlack);
        setColour(Slider::textBoxBackgroundColourId,Colour(s.background));
    }
    juce::Rectangle<int> getTooltipBounds(const juce::String& t,juce::Point<int> p,juce::Rectangle<int> a)override{
        return kh::ui::tooltipBounds(t,p,a);
    }
    void drawTooltip(juce::Graphics& g,const juce::String& t,int w,int h)override{
        kh::ui::drawTooltip(*this,g,t,w,h);
    }
    void drawRotarySlider(juce::Graphics& g,int x,int y,int w,int h,float value,float a,float b,juce::Slider& slider)override{
        using namespace juce;
        auto centre=Rectangle<int>(x,y,w,h).toFloat().getCentre();
        float r=0.5f*float(std::min(w,h))-5.0f;
        if(r<6)return;
        auto arc=[&](float from,float to,Colour col){
            if(std::abs(to-from)<0.001f)return;
            Path p;p.addCentredArc(centre.x,centre.y,r,r,0,std::min(from,to),std::max(from,to),true);
            g.setColour(col);g.strokePath(p,PathStrokeType(3.0f,PathStrokeType::curved,PathStrokeType::rounded));
        };
        float angle=a+value*(b-a);
        // Kaksisuuntaisen säätimen kaari alkaa nollasta eikä asteikon alusta
        const bool bipolar=slider.getMinimum()<0&&slider.getMaximum()>0;
        const float zero=bipolar?a+float(slider.valueToProportionOfLength(0.0))*(b-a):a;
        arc(a,b,Colour(s.secondary).withAlpha(0.55f));arc(zero,angle,Colour(s.accent));
        auto disc=Rectangle<float>(2*r-10,2*r-10).withCentre(centre);
        g.setColour(Colour(s.dial));g.fillEllipse(disc);
        g.setColour(Colour(s.secondary));g.drawEllipse(disc,1.0f);
        g.setColour(Colour(s.dial).contrasting());
        g.drawLine(Line<float>(centre.getPointOnCircumference(r*0.35f,angle),
                               centre.getPointOnCircumference(r-7,angle)),2.8f);
    }
};
}
