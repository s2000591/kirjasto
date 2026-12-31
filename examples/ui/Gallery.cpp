#include "ui/PluginSurface.h"
#include <stdexcept>
using namespace juce;
struct Example final:AudioProcessor {
    Example(){
        for(auto name:{"Cutoff","Resonance","Attack","Release"})
            addParameter(new AudioParameterFloat(ParameterID{name,1},name,0.f,1.f,0.42f));
        addParameter(new AudioParameterChoice(ParameterID{"mode",1},"Mode",StringArray{"Low pass","Band pass","High pass"},0));
        addParameter(new AudioParameterBool(ParameterID{"sync",1},"Sync",true));
    }
    const String getName()const override{return "UI Gallery";}
    void prepareToPlay(double,int)override{}
    void releaseResources()override{}
    void processBlock(AudioBuffer<float>&,MidiBuffer&)override{}
    double getTailLengthSeconds()const override{return 0;}
    bool acceptsMidi()const override{return false;}
    bool producesMidi()const override{return false;}
    int getNumPrograms()override{return 1;}
    int getCurrentProgram()override{return 0;}
    void setCurrentProgram(int)override{}
    const String getProgramName(int)override{return {};}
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
    DynamicExample(){setSize(700,300);}
    void applySkin(const kh::ui::Skin* value)override{current=value;}
};
struct Window final:DocumentWindow {
    Window(Surface& ui):DocumentWindow("Vuohi UI",Colours::black,closeButton){
        setUsingNativeTitleBar(true);setContentNonOwned(&ui,true);centreWithSize(getWidth(),getHeight());setVisible(true);
    }
    void closeButtonPressed()override{JUCEApplication::getInstance()->systemRequestedQuit();}
};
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
            auto require=[](bool ok){if(!ok)throw std::runtime_error("UI test");};
            auto& ui=*surface;
            require(ui.currentTheme()=="original"&&ui.parameterCount()==6);
            auto* p=example.getParameters()[0];p->setValueNotifyingHost(0.73f);
            for(int i=0;i<6;++i){
                ui.selectTheme(10+i);require(ui.currentTheme()==kh::ui::skins[i].id);
                for(int scale:{75,100,150,200,100}){
                    ui.selectScale(scale);
                    auto image=ui.createComponentSnapshot(ui.getLocalBounds());
                    require(image.isValid()&&std::abs(p->getValue()-0.73f)<0.001f);
                    if(scale==100){
                        auto file=File::getCurrentWorkingDirectory().getChildFile(ui.currentTheme()+".png");
                        FileOutputStream out(file);out.setPosition(0);out.truncate();
                        require(out.openedOk()&&PNGImageFormat().writeImageToStream(image,out));
                    }
                }
            }
            ui.useAsDefault();ui.selectTheme(2);
            require(ui.currentTheme()=="original");
            surface.reset();
            Surface again(example,"gallery",factory,root);
            require(again.currentTheme()=="original");
            Surface other(example,"other",{},root);
            require(other.currentTheme()=="contrast");
            other.selectTheme(2);require(other.currentTheme()=="contrast");
            auto body=std::make_unique<DynamicExample>();
            auto* observed=body.get();
            Surface dynamic(example,"dynamic",{},root,std::move(body));
            require(dynamic.parameterCount()==0&&observed->current==&kh::ui::skins[5]);
            for(int i=0;i<6;++i){
                dynamic.selectTheme(10+i);
                require(observed->isVisible()&&observed->current==&kh::ui::skins[i]);
            }
            dynamic.selectTheme(2);
            require(observed->current==nullptr&&observed->isVisible());
            require(std::abs(p->getValue()-0.73f)<0.001f);
        }catch(...){setApplicationReturnValue(1);}
        root.deleteRecursively();quit();
    }
    void shutdown()override{window.reset();surface.reset();}
};
START_JUCE_APPLICATION(Gallery)
