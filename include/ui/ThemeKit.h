#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include "Tooltip.h"
#include <array>
namespace kh::ui {
struct Skin {
    const char* id;
    const char* name;
    juce::uint32 background, panel, text, secondary, accent, dial;
};
inline constexpr std::array<Skin,6> skins{{
    {"dark","Studio Dark",0xff141b22,0xff202c36,0xfff1f7fa,0xffaec2cf,0xff74e4be,0xff354855},
    {"light","Studio Light",0xffe2e8ee,0xfff8fbff,0xff142334,0xff425971,0xff075aa1,0xffcbd9e6},
    {"vintage","Vintage",0xff30241f,0xff49382b,0xfffff1d4,0xffe2c7a6,0xffffbb62,0xffe7cea3},
    {"digital","Digital",0xff081020,0xff12213a,0xffe4f9ff,0xff9ec6e3,0xff4cf3ee,0xff183c5b},
    {"lab","Laboratorio",0xffb7b6aa,0xffdfdfd3,0xff242721,0xff484b44,0xff9c2c14,0xff454841},
    {"contrast","High Contrast",0xff000000,0xff111111,0xffffffff,0xffffffff,0xffffed31,0xff000000}
}};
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
        setColour(Slider::textBoxOutlineColourId,Colours::transparentBlack);
        setColour(Slider::textBoxBackgroundColourId,Colour(s.background));
    }
    juce::Rectangle<int> getTooltipBounds(const juce::String& t,juce::Point<int> p,juce::Rectangle<int> a)override{
        return kh::ui::tooltipBounds(t,p,a);
    }
    void drawTooltip(juce::Graphics& g,const juce::String& t,int w,int h)override{
        kh::ui::drawTooltip(*this,g,t,w,h);
    }
    void drawRotarySlider(juce::Graphics& g,int x,int y,int w,int h,float value,float a,float b,juce::Slider&)override{
        using namespace juce;
        auto centre=Rectangle<int>(x,y,w,h).toFloat().getCentre();
        float r=0.5f*float(std::min(w,h))-5.0f;
        if(r<6)return;
        auto arc=[&](float end,Colour col){
            Path p;p.addCentredArc(centre.x,centre.y,r,r,0,a,end,true);
            g.setColour(col);g.strokePath(p,PathStrokeType(3.0f,PathStrokeType::curved,PathStrokeType::rounded));
        };
        float angle=a+value*(b-a);
        arc(b,Colour(s.secondary).withAlpha(0.55f));arc(angle,Colour(s.accent));
        auto disc=Rectangle<float>(2*r-10,2*r-10).withCentre(centre);
        g.setColour(Colour(s.dial));g.fillEllipse(disc);
        g.setColour(Colour(s.secondary));g.drawEllipse(disc,1.0f);
        g.setColour(Colour(s.dial).contrasting());
        g.drawLine(Line<float>(centre.getPointOnCircumference(r*0.35f,angle),
                               centre.getPointOnCircumference(r-7,angle)),2.8f);
    }
};
}
