#pragma once
#include "ParameterPanel.h"
#include <functional>
namespace kh::ui {
// User preferences never enter APVTS, host automation, presets or the audio callback.
struct Appearance {
    juce::String theme="default";
    int percent=100;
    static constexpr int scales[]={75,90,100,110,125,150,175,200};
    static bool validScale(int v){for(int k:scales)if(k==v)return true;return false;}
    static Appearance read(const juce::File& file){
        Appearance a;
        if(auto xml=juce::XmlDocument::parse(file);xml&&xml->hasTagName("Appearance1")){
            a.theme=xml->getStringAttribute("theme","default");
            int v=xml->getIntAttribute("scale",100);
            if(validScale(v))a.percent=v;
        }
        return a;
    }
    bool write(const juce::File& file)const{
        juce::XmlElement xml("Appearance1");
        xml.setAttribute("theme",theme);xml.setAttribute("scale",percent);
        return file.getParentDirectory().createDirectory().wasOk()&&xml.writeTo(file);
    }
};
inline juce::File appearanceFolder(){
    return juce::File::getSpecialLocation(juce::File::userApplicationDataDirectory).getChildFile("Vuohi/PluginUI");
}
// Use this body for dynamic editors whose controls depend on the algorithm.
// A null palette means the product's own Original colours.
struct ThemedPanel:juce::Component {
    virtual void applySkin(const Skin* palette)=0;
};
class PluginSurface:public juce::AudioProcessorEditor {
public:
    using Factory=std::function<std::unique_ptr<juce::Component>()>;
private:
    KitLook look;
    juce::Component canvas;
    juce::Label title;
    juce::ComboBox themes,zoom,programs;
    juce::TextButton global{"Set default"};
    juce::Viewport port;
    ParameterPanel panel;
    Factory makeOriginal;
    std::unique_ptr<juce::Component> original;
    ThemedPanel* themed=nullptr; // non-owning, held by original
    juce::File localFile,globalFile;
    Appearance local,defaults;
    juce::String active;
    juce::TooltipWindow tips{this,600};
    void save(const Appearance& a,const juce::File& f){
        if(!a.write(f))title.setText("UI save failed",juce::dontSendNotification);
    }
    void apply(){
        const bool inherit=local.theme=="default";
        active=inherit?defaults.theme:local.theme;
        if(active=="default")active=(makeOriginal||themed)?"original":"dark";
        if(active=="original"&&!makeOriginal&&!themed)active="dark";
        const bool custom=themed||active=="original";
        if(custom&&!original){
            original=makeOriginal();
            jassert(original!=nullptr);
            if(original)canvas.addAndMakeVisible(*original);
        }
        port.setVisible(!custom||!original);
        if(original)original->setVisible(custom);
        const int index=skinIndex(active);
        look.apply(index);
        if(themed)themed->applySkin(active=="original"?nullptr:&skins[index]);
        canvas.sendLookAndFeelChange();
        title.setColour(juce::Label::textColourId,juce::Colour(look.s.text));
        themes.setSelectedId(inherit?1:active=="original"?2:10+index,juce::dontSendNotification);
        themes.changeItemText(1,juce::String("Default / ")+(defaults.theme=="original"&&(makeOriginal||themed)?"Original":
            defaults.theme=="default"&&(makeOriginal||themed)?"Original":skins[skinIndex(defaults.theme)].name));
        const int percent=inherit?defaults.percent:local.percent;
        zoom.setSelectedId(percent,juce::dontSendNotification);
        auto display=juce::Desktop::getInstance().getDisplays().getPrimaryDisplay();
        const int w=custom&&original?std::max(640,original->getWidth()):std::max(640,panel.columns()*158+40);
        int h=custom&&original?original->getHeight()+56:std::min(panel.heightNeeded(),4*ParameterPanel::row)+72;
        float ratio=percent*0.01f;
        if(display)ratio=std::min({ratio,(display->userArea.getWidth()-40.0f)/w,(display->userArea.getHeight()-100.0f)/h});
        ratio=std::max(0.25f,ratio);
        canvas.setSize(w,h);
        canvas.setTransform(juce::AffineTransform::scale(ratio));
        auto bar=canvas.getLocalBounds().removeFromTop(52).reduced(12,9);
        global.setBounds(bar.removeFromRight(112));bar.removeFromRight(8);
        zoom.setBounds(bar.removeFromRight(84));bar.removeFromRight(8);
        themes.setBounds(bar.removeFromRight(210));title.setBounds(bar.reduced(3,0));
        if(original&&custom)original->setTopLeftPosition((w-original->getWidth())/2,56);
        if(programs.getNumItems()>1)programs.setSelectedId(getAudioProcessor()->getCurrentProgram()+1,juce::dontSendNotification);
        programs.setVisible(port.isVisible()&&programs.getNumItems()>1);
        int y=programs.isVisible()?98:58;
        programs.setBounds(14,56,w-28,32);
        port.setBounds(10,y,w-20,h-y-8);
        panel.setSize(port.getWidth()-port.getScrollBarThickness()-2,panel.heightNeeded());
        setSize(juce::roundToInt(w*ratio),juce::roundToInt(h*ratio));
        repaint();
    }
public:
    // The factory returns a body with its preferred size, never another host editor.
    PluginSurface(juce::AudioProcessor& p,const juce::String& stableId,Factory factory={},
                  juce::File root=appearanceFolder(),std::unique_ptr<ThemedPanel> body={})
        :AudioProcessorEditor(p),panel(p,look,!body),makeOriginal(std::move(factory)),
         localFile(root.getChildFile("plugin-"+juce::File::createLegalFileName(stableId)+".xml")),
         globalFile(root.getChildFile("default.xml")),
         local(Appearance::read(localFile)),defaults(Appearance::read(globalFile)){
        jassert(stableId.isNotEmpty());
        jassert(!body||!makeOriginal);
        if(body){
            themed=body.get();original=std::move(body);
            canvas.addAndMakeVisible(*original);
        }
        addAndMakeVisible(canvas);canvas.setLookAndFeel(&look);
        for(juce::Component* c:std::array<juce::Component*,5>{&title,&themes,&zoom,&global,&port})
            canvas.addAndMakeVisible(c);
        title.setText(p.getName(),juce::dontSendNotification);
        title.setFont(juce::Font(juce::FontOptions(20.0f,juce::Font::bold)));
        themes.setName("Theme");zoom.setName("Scale");
        themes.addItem("Default",1);
        if(makeOriginal||themed)themes.addItem("Original",2);
        for(int i=0;i<int(skins.size());++i)themes.addItem(skins[i].name,10+i);
        for(int v:Appearance::scales)zoom.addItem(juce::String(v)+"%",v);
        if(!themed&&p.getNumPrograms()>1){
            canvas.addAndMakeVisible(programs);programs.setName("Program");
            for(int i=0;i<p.getNumPrograms();++i){
                auto name=p.getProgramName(i);
                programs.addItem(name.isEmpty()?"Program "+juce::String(i+1):name,i+1);
            }
            programs.setSelectedId(p.getCurrentProgram()+1,juce::dontSendNotification);
            programs.onChange=[this,&p]{if(programs.getSelectedId()>0)p.setCurrentProgram(programs.getSelectedId()-1);};
        }
        port.setScrollBarsShown(true,false);port.setViewedComponent(&panel,false);
        themes.onChange=[this]{
            int id=themes.getSelectedId();
            if(local.theme=="default")local.percent=defaults.percent;
            local.theme=id==1?"default":id==2?"original":skins.at(size_t(id-10)).id;
            apply();save(local,localFile);
        };
        zoom.onChange=[this]{
            local.percent=zoom.getSelectedId();local.theme=active;
            apply();save(local,localFile);
        };
        global.setTooltip("Use this theme and scale as the default for all supported plugins");
        global.onClick=[this]{
            defaults={active,zoom.getSelectedId()};save(defaults,globalFile);
            local.theme="default";apply();save(local,localFile);
        };
        apply();
    }
    ~PluginSurface()override{
        port.setViewedComponent(nullptr,false);
        canvas.setLookAndFeel(nullptr);
    }
    void paint(juce::Graphics& g)override{g.fillAll(juce::Colour(look.s.background));}
    int parameterCount()const{return panel.count();}
    juce::String currentTheme()const{return active;}
    void selectTheme(int id){if(themes.indexOfItemId(id)>=0)themes.setSelectedId(id,juce::sendNotificationSync);}
    void selectScale(int percent){if(Appearance::validScale(percent))zoom.setSelectedId(percent,juce::sendNotificationSync);}
    void useAsDefault(){global.onClick();}
};
}
