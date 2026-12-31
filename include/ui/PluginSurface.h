#pragma once
#include "ParameterPanel.h"
#include <functional>
namespace kh::ui {
// User preferences never enter APVTS, host automation, presets or the audio callback.
struct Appearance {
    juce::String theme="default";
    int percent=100;                    // 0 = seuraa yhteistä oletusta (vain pluginin omassa tiedostossa)
    static constexpr int scales[]={75,90,100,110,125,150,175,200};
    static bool validScale(int v){for(int k:scales)if(k==v)return true;return false;}
    // inherit: pluginin oma tiedosto, jossa puuttuva koko tarkoittaa oletuksen seuraamista
    static Appearance read(const juce::File& file,bool inherit=false){
        Appearance a;
        a.percent=inherit?0:100;
        if(auto xml=juce::XmlDocument::parse(file);xml&&xml->hasTagName("Appearance1")){
            a.theme=xml->getStringAttribute("theme","default");
            const int v=xml->getIntAttribute("scale",0);
            // Ennen koko ja teema seurasivat oletusta yhdessä. Silloin Default-teeman viereen tallennettua kokoa ei käytetty.
            const bool old=xml->getIntAttribute("rev",1)<2;
            if(validScale(v)&&!(inherit&&old&&a.theme=="default"))a.percent=v;
        }
        return a;
    }
    bool write(const juce::File& file)const{
        juce::XmlElement xml("Appearance1");
        xml.setAttribute("rev",2);xml.setAttribute("theme",theme);xml.setAttribute("scale",percent);
        return file.getParentDirectory().createDirectory().wasOk()&&xml.writeTo(file);
    }
};
inline juce::File appearanceFolder(){
    return juce::File::getSpecialLocation(juce::File::userApplicationDataDirectory).getChildFile("Attic Workshop/PluginUI");
}
// 31.12.2026 asti kansio oli Vuohi/PluginUI. Vanha valinta luetaan sieltä, kunnes uusi tallennetaan uuteen kansioon.
// Vanhaa kansiota ei muuteta eikä poisteta, joten pluginin aiempi versio löytää yhä omansa.
inline juce::File appearanceFile(const juce::File& root,const juce::String& name,juce::File old={}){
    const auto file=root.getChildFile(name);
    if(old==juce::File()&&root==appearanceFolder())old=root.getParentDirectory().getSiblingFile("Vuohi/PluginUI");
    if(!file.existsAsFile()&&old!=juce::File())
        if(const auto previous=old.getChildFile(name);previous.existsAsFile())return previous;
    return file;
}
// Use this body for dynamic editors whose controls depend on the algorithm.
// A null palette means the product's own Original colours.
struct ThemedPanel:juce::Component {
    virtual void applySkin(const Skin* palette)=0;
    // Paikka kehyksen valinnoille paneelin omalla otsikkorivillä (paneelin koordinaatit, vähintään 330 x 28).
    // Tyhjä = kehys lisää oman 56 pikselin rivinsä paneelin yläpuolelle.
    virtual juce::Rectangle<int> frameSlot()const{return {};}
};
class PluginSurface:public juce::AudioProcessorEditor {
public:
    using Factory=std::function<std::unique_ptr<juce::Component>()>;
private:
    KitLook look;
    juce::Component canvas;
    juce::Label title;
    juce::ComboBox themes,zoom,programs;
    juce::TextButton global{texts().setDefault};
    juce::Viewport port;
    ParameterPanel panel;
    Factory makeOriginal;
    std::unique_ptr<juce::Component> original;
    ThemedPanel* themed=nullptr; // non-owning, held by original
    juce::File localFile,globalFile;
    Appearance local,defaults;
    juce::String active;
    juce::TooltipWindow tips{this,600};
    // Isäntä tai esiasetusselain voi vaihtaa ohjelman editorin ohi. Oma olio, jotta perivä luokka saa olla itsekin Timer.
    struct Watch:juce::Timer {
        std::function<void()> tick;
        void timerCallback()override{tick();}
    } watch;
    void showProgram(){
        if(programs.getNumItems()>1&&!programs.isPopupActive())
            programs.setSelectedId(getAudioProcessor()->getCurrentProgram()+1,juce::dontSendNotification);
    }
    void save(const Appearance& a,const juce::File& f){
        if(!a.write(f)){title.setText(texts().saveFailed,juce::dontSendNotification);title.setVisible(true);}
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
        themes.changeItemText(1,texts().standard+" / "+(defaults.theme=="original"&&(makeOriginal||themed)?"Original":
            defaults.theme=="default"&&(makeOriginal||themed)?"Original":skins[skinIndex(defaults.theme)].name));
        const int percent=wantedScale();
        zoom.changeItemText(1,texts().standard+" / "+juce::String(defaults.percent)+"%");
        const auto& screens=juce::Desktop::getInstance().getDisplays();
        const auto* display=isShowing()?screens.getDisplayForRect(getScreenBounds()):nullptr;
        if(!display)display=screens.getPrimaryDisplay();
        const auto slot=themed?themed->frameSlot():juce::Rectangle<int>();
        const int top=slot.isEmpty()?56:0;
        const int w=custom&&original?std::max(640,original->getWidth()):std::max(640,panel.columns()*158+40);
        int h=custom&&original?original->getHeight()+top:std::min(panel.heightNeeded(),4*ParameterPanel::row)+(programs.getNumItems()>1?112:72);
        float ratio=percent*0.01f;
        JUCE_BEGIN_IGNORE_DEPRECATION_WARNINGS // userBounds puuttuu JUCE 8.0.6:sta, jota osa käyttäjistä vielä käyttää
        if(display)ratio=std::min({ratio,(display->userArea.getWidth()-40.0f)/w,(display->userArea.getHeight()-100.0f)/h});
        JUCE_END_IGNORE_DEPRECATION_WARNINGS
        ratio=std::max(0.25f,ratio);
        canvas.setSize(w,h);
        canvas.setTransform(juce::AffineTransform::scale(ratio));
        // Näytetään todellinen koko, myös kun valittu ei mahdu näytölle
        const int shown=juce::roundToInt(ratio*100);
        zoom.setText(juce::String(shown)+"%",juce::dontSendNotification);
        zoom.setTooltip(shown<percent?juce::String(percent)+texts().limited:texts().scale);
        if(original&&custom)original->setTopLeftPosition((w-original->getWidth())/2,top);
        auto bar=slot.isEmpty()?canvas.getLocalBounds().removeFromTop(52).reduced(12,9):slot+original->getPosition();
        global.setBounds(bar.removeFromRight(slot.isEmpty()?126:112));bar.removeFromRight(8);
        zoom.setBounds(bar.removeFromRight(slot.isEmpty()?84:72));bar.removeFromRight(8);
        themes.setBounds(slot.isEmpty()?bar.removeFromRight(210):bar);
        title.setVisible(slot.isEmpty());title.setBounds(bar.reduced(3,0));
        showProgram();
        programs.setVisible(port.isVisible()&&programs.getNumItems()>1);
        int y=programs.isVisible()?98:58;
        programs.setBounds(14,56,w-28,32);
        port.setBounds(10,y,w-20,h-y-8);
        panel.setSize(port.getWidth()-port.getScrollBarThickness()-2,panel.heightNeeded());
        setSize(juce::roundToInt(w*ratio),juce::roundToInt(h*ratio));
        repaint();
    }
    int wantedScale()const{return local.percent>0?local.percent:defaults.percent;}
public:
    // The factory returns a body with its preferred size, never another host editor.
    PluginSurface(juce::AudioProcessor& p,const juce::String& stableId,Factory factory={},
                  juce::File root=appearanceFolder(),std::unique_ptr<ThemedPanel> body={})
        :AudioProcessorEditor(p),panel(p,look,!body),makeOriginal(std::move(factory)),
         localFile(root.getChildFile("plugin-"+juce::File::createLegalFileName(stableId)+".xml")),
         globalFile(root.getChildFile("default.xml")),
         local(Appearance::read(appearanceFile(root,localFile.getFileName()),true)),
         defaults(Appearance::read(appearanceFile(root,globalFile.getFileName()))){
        jassert(stableId.isNotEmpty());
        jassert(!body||!makeOriginal);
        if(body){
            themed=body.get();original=std::move(body);
            canvas.addAndMakeVisible(*original);
        }
        addAndMakeVisible(canvas);canvas.setLookAndFeel(&look);tips.setLookAndFeel(&look);
        for(juce::Component* c:std::array<juce::Component*,5>{&title,&themes,&zoom,&global,&port})
            canvas.addAndMakeVisible(c);
        title.setText(p.getName(),juce::dontSendNotification);
        title.setFont(juce::Font(juce::FontOptions(20.0f,juce::Font::bold)));
        themes.setName(texts().theme);zoom.setName(texts().scale);
        themes.addItem(texts().standard,1);zoom.addItem(texts().standard,1);
        if(makeOriginal||themed)themes.addItem("Original",2);
        for(int i=0;i<int(skins.size());++i)themes.addItem(skins[i].name,10+i);
        for(int v:Appearance::scales)zoom.addItem(juce::String(v)+"%",v);
        if(!themed&&p.getNumPrograms()>1){
            canvas.addAndMakeVisible(programs);programs.setName(texts().program);
            for(int i=0;i<p.getNumPrograms();++i){
                auto name=p.getProgramName(i);
                programs.addItem(name.isEmpty()?texts().program+" "+juce::String(i+1):name,i+1);
            }
            programs.onChange=[this,&p]{if(programs.getSelectedId()>0)p.setCurrentProgram(programs.getSelectedId()-1);};
            watch.tick=[this]{showProgram();};watch.startTimerHz(5);
        }
        port.setScrollBarsShown(true,false);port.setViewedComponent(&panel,false);
        themes.onChange=[this]{
            int id=themes.getSelectedId();
            local.theme=id==1?"default":id==2?"original":skins.at(size_t(id-10)).id;
            apply();save(local,localFile);
        };
        zoom.onChange=[this]{
            // Koko ja teema ovat erillisiä valintoja: koon vaihto ei irrota pluginia yhteisestä teemasta
            const int id=zoom.getSelectedId();
            local.percent=id==1?0:id;
            apply();save(local,localFile);
        };
        global.setTooltip(texts().setDefaultHelp);
        global.onClick=[this]{
            defaults={active,wantedScale()};save(defaults,globalFile);
            local={"default",0};apply();save(local,localFile);
        };
        apply();
    }
    ~PluginSurface()override{
        port.setViewedComponent(nullptr,false);
        canvas.setLookAndFeel(nullptr);tips.setLookAndFeel(nullptr);
    }
    void paint(juce::Graphics& g)override{g.fillAll(juce::Colour(look.s.background));}
    int parameterCount()const{return panel.count();}
    juce::String currentTheme()const{return active;}
    int selectedScale()const{return wantedScale();}
    int actualScale()const{return zoom.getText().getIntValue();}
    void selectTheme(int id){if(themes.indexOfItemId(id)>=0)themes.setSelectedId(id,juce::sendNotificationSync);}
    void selectScale(int percent){if(percent==0)zoom.setSelectedId(1,juce::sendNotificationSync);
        else if(Appearance::validScale(percent))zoom.setSelectedId(percent,juce::sendNotificationSync);}
    void useAsDefault(){global.onClick();}
};
}
