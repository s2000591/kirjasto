#pragma once
#include "ThemeKit.h"
#include "Texts.h"
namespace kh::ui {
class ParameterTile final:public juce::Component {
    juce::Label caption;
    juce::Slider knob;
    juce::ComboBox choice;
    juce::ToggleButton toggle;
    // Attachments must die before the controls they observe.
    std::unique_ptr<juce::SliderParameterAttachment> sliderLink;
    std::unique_ptr<juce::ComboBoxParameterAttachment> choiceLink;
    std::unique_ptr<juce::ButtonParameterAttachment> buttonLink;
    KitLook& look;
public:
    ParameterTile(juce::RangedAudioParameter& p,KitLook& theme):look(theme){
        auto name=p.getName(256);
        addAndMakeVisible(caption);caption.setText(name,juce::dontSendNotification);
        caption.setJustificationType(juce::Justification::centred);caption.setTooltip(name);
        if(auto* c=dynamic_cast<juce::AudioParameterChoice*>(&p)){
            addAndMakeVisible(choice);choice.setName(name);choice.addItemList(c->choices,1);
            choiceLink=std::make_unique<juce::ComboBoxParameterAttachment>(p,choice);
        }else if(p.isBoolean()){
            addAndMakeVisible(toggle);toggle.setName(name);toggle.setButtonText(name);
            buttonLink=std::make_unique<juce::ButtonParameterAttachment>(p,toggle);
        }else{
            addAndMakeVisible(knob);knob.setName(name);
            knob.setSliderStyle(juce::Slider::RotaryHorizontalVerticalDrag);
            knob.setTextBoxStyle(juce::Slider::TextBoxBelow,false,112,23);
            sliderLink=std::make_unique<juce::SliderParameterAttachment>(p,knob);
            knob.setDoubleClickReturnValue(true,p.convertFrom0to1(p.getDefaultValue()));
            knob.setTooltip(name+"   /   "+texts().reset);
        }
    }
    void resized()override{
        auto b=getLocalBounds().reduced(6);
        caption.setBounds(b.removeFromTop(23));knob.setBounds(b);
        choice.setBounds(b.withSizeKeepingCentre(b.getWidth(),30));toggle.setBounds(choice.getBounds());
    }
    void paint(juce::Graphics& g)override{
        g.setColour(juce::Colour(look.s.panel));g.fillRoundedRectangle(getLocalBounds().toFloat().reduced(2),7);
    }
};
class ParameterPanel final:public juce::Component {
    std::vector<std::unique_ptr<ParameterTile>> tiles;
public:
    static constexpr int row=138;
    ParameterPanel(juce::AudioProcessor& p,KitLook& theme,bool build=true){
        if(!build)return;
        for(auto* param:p.getParameters()){
            auto* ranged=dynamic_cast<juce::RangedAudioParameter*>(param);
            if(!ranged||(int(param->getCategory())>>16)==2)continue;
            auto& tile=tiles.emplace_back(std::make_unique<ParameterTile>(*ranged,theme));
            addAndMakeVisible(*tile);
        }
    }
    int count()const{return int(tiles.size());}
    int columns()const{return count()<=6?3:count()<=12?4:5;}
    int heightNeeded()const{return row*std::max(1,(count()+columns()-1)/columns());}
    void resized()override{
        const int n=columns();
        for(int i=0;i<count();++i){
            int x=i%n*getWidth()/n;
            tiles[i]->setBounds(x,i/n*row,(i%n+1)*getWidth()/n-x,row);
        }
    }
};
}
