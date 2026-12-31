#include "ui/PluginSurface.h"
#include <stdexcept>
using namespace juce;
struct Example final:AudioProcessor {
    int program=0;
    Example(){
        for(auto name:{"Cutoff","Resonance","Attack","Release"})
            addParameter(new AudioParameterFloat(ParameterID{name,1},name,0.f,1.f,0.42f));
        addParameter(new AudioParameterChoice(ParameterID{"mode",1},"Mode",StringArray{"Low pass","Band pass","High pass"},0));
        addParameter(new AudioParameterBool(ParameterID{"sync",1},"Sync",true));
        // Vaikeat tapaukset: kaksisuuntainen säädin ja pois päältä oleva kytkin
        addParameter(new AudioParameterFloat(ParameterID{"env",1},"Env to Cutoff",-1.f,1.f,0.f));
        addParameter(new AudioParameterBool(ParameterID{"hold",1},"Hold",false));
    }
    const String getName()const override{return "UI Gallery";}
    void prepareToPlay(double,int)override{}
    void releaseResources()override{}
    void processBlock(AudioBuffer<float>&,MidiBuffer&)override{}
    double getTailLengthSeconds()const override{return 0;}
    bool acceptsMidi()const override{return false;}
    bool producesMidi()const override{return false;}
    int getNumPrograms()override{return 3;}
    int getCurrentProgram()override{return program;}
    void setCurrentProgram(int i)override{program=i;}
    const String getProgramName(int i)override{return StringArray{"Init","Bass","Pad"}[i];}
    void changeProgramName(int,const String&)override{}
    void getStateInformation(MemoryBlock&)override{}
    void setStateInformation(const void*,int)override{}
    bool hasEditor()const override{return false;}
    AudioProcessorEditor* createEditor()override{return nullptr;}
};
struct Original final:Component {
    Slider slider;
    SliderParameterAttachment link;
    explicit Original(Example& p):link(*dynamic_cast<RangedAudioParameter*>(p.getParameters()[0]),slider){
        addAndMakeVisible(slider);slider.setBounds(88,148,464,38);setSize(640,268);
    }
    void paint(Graphics& g)override{
        g.fillAll(Colour(0xff362448));g.setColour(Colour(0xffffd6a0));
        g.setFont(FontOptions(24.0f));
        g.drawText("ORIGINAL  /  Cutoff",0,70,getWidth(),42,Justification::centred);
    }
};
using Surface=kh::ui::PluginSurface;
struct DynamicExample final:kh::ui::ThemedPanel {
    const kh::ui::Skin* current=nullptr;
    Rectangle<int> slot;    // tyhjä = kehyksen oma rivi
    DynamicExample(int w=700,int h=300,Rectangle<int> frame={}):slot(frame){setSize(w,h);}
    Rectangle<int> frameSlot()const override{return slot;}
    void applySkin(const kh::ui::Skin* value)override{current=value;}
};
struct Window final:DocumentWindow {
    Window(Surface& ui):DocumentWindow("Attic Workshop UI",Colours::black,closeButton){
        setUsingNativeTitleBar(true);setContentNonOwned(&ui,true);centreWithSize(getWidth(),getHeight());setVisible(true);
    }
    void closeButtonPressed()override{JUCEApplication::getInstance()->systemRequestedQuit();}
};
template<class T> static T* find(Component& root,const String& name={}){
    if(auto* t=dynamic_cast<T*>(&root);t&&(name.isEmpty()||t->getName()==name))return t;
    for(auto* child:root.getChildren())if(auto* t=find<T>(*child,name))return t;
    return nullptr;
}
struct Gallery final:JUCEApplication {
    Example example;
    std::unique_ptr<Surface> surface;
    std::unique_ptr<Window> window;
    const String getApplicationName()override{return "UiGallery";}
    const String getApplicationVersion()override{return "1.0";}
    void initialise(const String&)override{
        bool test=getCommandLineParameterArray().contains("--test");
        auto root=test?File::getSpecialLocation(File::tempDirectory).getChildFile(Uuid().toString()):
                       kh::ui::appearanceFolder().getChildFile("Gallery");
        auto factory=[this]{return std::make_unique<Original>(example);};
        surface=std::make_unique<Surface>(example,"gallery",factory,root);
        if(!test){window=std::make_unique<Window>(*surface);return;}
        try{
            using namespace kh::ui;
            auto require=[](bool ok,const char* what){if(!ok)throw std::runtime_error(what);};
            // Värit: tekstit ja korostukset 4,5:1, säätimien reunat ja nupit 3:1
            for(const auto& k:skins){
                const Colour bg(k.background),panel(k.panel);
                for(auto c:{k.text,k.secondary,k.accent})
                    require(contrast(Colour(c),panel)>=4.5f&&contrast(Colour(c),bg)>=4.5f,k.name);
                for(auto c:k.area)require(contrast(Colour(c),panel)>=4.5f,k.name);
                require(contrast(Colour(k.dial).contrasting(),Colour(k.dial))>=4.5f,k.name);
            }
            auto& ui=*surface;
            require(ui.currentTheme()=="original"&&ui.parameterCount()==8,"first view");
            require(dynamic_cast<KitLook*>(&find<TooltipWindow>(ui)->getLookAndFeel())!=nullptr,"tooltip theme");
            auto* p=example.getParameters()[0];p->setValueNotifyingHost(0.73f);
            for(int i=0;i<6;++i){
                ui.selectTheme(10+i);require(ui.currentTheme()==skins[i].id,"theme");
                auto* hold=find<ToggleButton>(ui,"Hold");
                require(contrast(hold->findColour(ToggleButton::tickDisabledColourId),Colour(skins[i].panel))>=3.0f,"toggle outline");
                for(int scale:{75,100,150,200,100}){
                    ui.selectScale(scale);
                    require(ui.selectedScale()==scale&&ui.actualScale()<=scale,"scale");
                    auto* port=find<Viewport>(ui);
                    require(port->getViewHeight()>=std::min(port->getViewedComponent()->getHeight(),4*ParameterPanel::row),"no clipped row");
                    require(std::abs(ui.getWidth()-672*ui.actualScale()/100)<=4,"shown scale is the real one");
                    auto image=ui.createComponentSnapshot(ui.getLocalBounds());
                    require(image.isValid()&&std::abs(p->getValue()-0.73f)<0.001f,"parameter");
                    if(scale==100){
                        auto file=File::getCurrentWorkingDirectory().getChildFile(ui.currentTheme()+".png");
                        FileOutputStream out(file);out.setPosition(0);out.truncate();
                        require(out.openedOk()&&PNGImageFormat().writeImageToStream(image,out),"image");
                    }
                }
            }
            // Ohjelma vaihtuu editorin ohi: valikko seuraa ajastimella
            auto* programs=find<ComboBox>(ui,texts().program);
            example.setCurrentProgram(2);
            MessageManager::getInstance()->runDispatchLoopUntil(500);
            require(programs->getText()=="Pad","program follows");
            programs->setSelectedId(2,sendNotificationSync);require(example.program==1,"program select");

            ui.useAsDefault();ui.selectTheme(2);
            require(ui.currentTheme()=="original","original");
            surface.reset();
            Surface again(example,"gallery",factory,root);
            require(again.currentTheme()=="original","remembered");
            Surface other(example,"other",{},root);
            require(other.currentTheme()=="contrast","default theme");
            other.selectTheme(2);require(other.currentTheme()=="contrast","no original");

            // Koko ja teema seuraavat oletusta erikseen
            other.selectScale(75);
            require(Appearance::read(root.getChildFile("plugin-other.xml"),true).theme=="default","scale keeps theme");
            other.selectTheme(10);other.selectScale(0);
            require(other.currentTheme()=="dark"&&other.selectedScale()==100,"theme keeps scale");
            other.selectTheme(1);require(other.currentTheme()=="contrast","back to default");

            // Vanhat asetustiedostot: koko Default-teeman vieressä ei ollut käytössä, oman teeman vieressä oli
            auto put=[&](const File& dir,const String& name,const char* xml){dir.createDirectory();dir.getChildFile(name).replaceWithText(xml);};
            put(root,"plugin-old1.xml","<Appearance1 theme=\"default\" scale=\"150\"/>");
            put(root,"plugin-old2.xml","<Appearance1 theme=\"vintage\" scale=\"75\"/>");
            {Surface old(example,"old1",{},root);require(old.selectedScale()==100&&old.currentTheme()=="contrast","old default");}
            {Surface old(example,"old2",{},root);require(old.selectedScale()==75&&old.currentTheme()=="vintage","old own");}
            // Kansion nimen vaihto: vanha tiedosto luetaan, uusi voittaa sen
            const auto vanha=root.getChildFile("vanha"),uusi=root.getChildFile("uusi");
            put(vanha,"plugin-x.xml","<Appearance1 theme=\"lab\" scale=\"90\"/>");
            require(Appearance::read(appearanceFile(uusi,"plugin-x.xml",vanha),true).theme=="lab","old folder");
            put(uusi,"plugin-x.xml","<Appearance1 rev=\"2\" theme=\"dark\" scale=\"0\"/>");
            require(Appearance::read(appearanceFile(uusi,"plugin-x.xml",vanha),true).theme=="dark","new folder");

            // Algoritmin mukaan vaihtuva paneeli, ensin kehyksen omalla rivillä ja sitten paneelin omalla
            {
                auto body=std::make_unique<DynamicExample>();
                auto* observed=body.get();
                Surface dynamic(example,"dynamic",{},root,std::move(body));
                require(dynamic.parameterCount()==0&&observed->current==&skins[5],"panel skin");
                for(int i=0;i<6;++i){
                    dynamic.selectTheme(10+i);
                    require(observed->isVisible()&&observed->current==&skins[i],"panel theme");
                }
                dynamic.selectTheme(2);
                require(observed->current==nullptr&&observed->isVisible()&&dynamic.getHeight()==356,"panel original");
            }
            {
                Surface slim(example,"slim",{},root,std::make_unique<DynamicExample>(700,300,Rectangle<int>(340,6,350,30)));
                require(slim.getHeight()==300&&slim.getWidth()==700,"no extra row");
                auto* theme=find<ComboBox>(slim,texts().theme);
                require(theme->isVisible()&&theme->getWidth()>=140&&Rectangle<int>(340,6,350,30).contains(theme->getBounds()),"controls in the slot");
            }
            // Näytölle mahtumaton ikkuna kertoo todellisen kokonsa
            {
                Surface big(example,"big",{},root,std::make_unique<DynamicExample>(4000,3000));
                require(big.selectedScale()==100&&big.actualScale()<100&&std::abs(big.getWidth()-40*big.actualScale())<=40,"real size shown");
            }
            // Avaaminen ja sulkeminen toistuvasti, ja kehyksen teksti suomeksi
            language()=Language::finnish;
            for(int i=0;i<20;++i){Surface s(example,"gallery",factory,root);require(find<ComboBox>(s,"Teema")!=nullptr,"finnish");}
            language()=Language::english;
            require(std::abs(p->getValue()-0.73f)<0.001f,"parameter at the end");
        }catch(const std::exception& e){
            File::getCurrentWorkingDirectory().getChildFile("virhe.txt").replaceWithText(e.what());
            std::fprintf(stderr,"UI test failed: %s\n",e.what());setApplicationReturnValue(1);
        }
        root.deleteRecursively();quit();
    }
    void shutdown()override{window.reset();surface.reset();}
};
START_JUCE_APPLICATION(Gallery)
