// Offline stereo VST3 probe. One process per bundle. Raw files contain L/R input, L/R output.
#include <juce_audio_processors/juce_audio_processors.h>
#include <chrono>
#include <cmath>
#include <fstream>
#include <iostream>
#include <stdexcept>
using namespace juce;
using namespace std;
namespace {
constexpr double tau=6.283185307179586;
enum class Signal { music, pulse, tone, hot, edge, inter, steps, noise, high, quiet };
struct Probe {
    VST3PluginFormat vst;
    OwnedArray<PluginDescription> types;
    string name;
    ofstream stats{"runs.csv"};
    Probe(const File& file) : name(file.getFileNameWithoutExtension().toStdString()) {
        vst.findAllTypesForFile(types,file.getFullPathName());
        if(types.size()!=1) throw runtime_error("Expected one VST3 class");
        stats<<"test,hz,block,latency,cpu_pct,max_us,parameter\n";
    }
    void render(string id,Signal sig,int hz=48000,int block=256,bool offline=false,
                bool bypass=false,String param={},float value=0) {
        cout<<id<<endl;
        String error;
        auto fx=vst.createInstanceFromDescription(*types[0],hz,abs(block),error);
        if(!fx) throw runtime_error(error.toStdString());
        if(fx->getMainBusNumInputChannels()!=2||fx->getMainBusNumOutputChannels()!=2)
            throw runtime_error("Stereo required");
        fx->setNonRealtime(offline);
        fx->setRateAndBufferSizeDetails(hz,abs(block));
        string selected="-";
        if(id.rfind("drive18_",0)==0){
            bool set=false;
            for(auto* p:fx->getParameters())if(p->getName(128)==String::fromUTF8("Sisään")){
                p->setValueNotifyingHost(.6f);
                set=true;
            }
            if(!set) throw runtime_error("Drive not found");
        }
        if(param.isNotEmpty()){
            bool found=false;
            for(auto* p:fx->getParameters())if(p->getName(128).equalsIgnoreCase(param)
                    || (name=="Isku" && param=="Auto Gain" && p->getName(128).equalsIgnoreCase("Transientti: Auto Gain"))){
                p->setValueNotifyingHost(value);
                selected=p->getText(p->getValue(),64).replaceCharacter(',', '.').toStdString();
                found=true;break;
            }
            if(!found) throw runtime_error("Missing parameter "+param.toStdString());
        }
        fx->prepareToPlay(hz,abs(block));
        const int n=hz*(sig==Signal::steps?5:param=="Auto Gain"?6:1);
        vector<float> out(size_t(n)*4);
        AudioBuffer<float> b(max(fx->getTotalNumInputChannels(),fx->getTotalNumOutputChannels()),abs(block));
        MidiBuffer midi;
        unsigned seed=163;
        int k=0;
        double cpu=0,maximum=0;
        constexpr int sizes[]={1,7,63,127,17,256,3,111};
        for(int pos=0;pos<n;){
            int count=min(n-pos,block>0?block:sizes[k++%8]);
            b.setSize(b.getNumChannels(),count,false,false,true);
            b.clear();midi.clear();
            for(int j=0;j<count;++j){
                int i=j+pos;
                double t=double(i)/hz;
                float l=0,r=0;
                switch(sig){
                case Signal::music:
                    l=float(.18*sin(tau*113*t)+.06*cos(tau*999*t)+.04*sin(tau*6101*t));
                    r=float(.14*sin(tau*389*t)-.04*cos(tau*999*t));
                    break;
                case Signal::pulse: l=i==hz/4?.25f:0.f; break;
                case Signal::edge: l=r=float(1.585*sin(tau*.4*i)*min({1.,t*20,(1-t)*20}));break;
                case Signal::hot: l=r=float(1.585*sin(tau*(.25*i+.125))*min({1.,t*20,(1-t)*20}));break;
                case Signal::tone: l=r=float(.125*sin(tau*1000*t));break;
                case Signal::inter: l=r=float(.32*(sin(tau*19000*t)+sin(tau*20000*t)));break;
                case Signal::high: l=r=float(.8*sin(tau*6300*t));break;
                case Signal::steps: l=r=float(pow(10.,(-36.+min(4,i/hz)*9)/20)*sin(tau*1000*t));break;
                case Signal::quiet: break;
                case Signal::noise:
                    seed=1664525u*seed+1013904223u;
                    l=r=float(.06*(seed/2147483648.-1.));
                    for(double freq:{350.,1250.,2500.,6300.}) l+=float(.07*sin(tau*freq*t));
                    r=l;break;
                }
                b.setSample(0,j,l);b.setSample(1,j,r);
                out[4*i]=l;out[4*i+1]=r;
            }
            auto start=chrono::steady_clock::now();
            if(bypass) fx->processBlockBypassed(b,midi); else fx->processBlock(b,midi);
            double us=chrono::duration<double,micro>(chrono::steady_clock::now()-start).count();
            cpu+=us;maximum=max(maximum,us);
            for(int j=0;j<count;++j)for(int ch=0;ch<2;ch++){
                float v=b.getSample(ch,j);
                if(!isfinite(v))throw runtime_error("Non-finite output at "+to_string(pos+j));
                out[4*(pos+j)+2+ch]=v;
            }
            pos+=count;
        }
        stats<<id<<','<<hz<<','<<block<<','<<fx->getLatencySamples()<<','<<cpu*.0001*hz/n<<','<<maximum<<','<<selected<<endl;
        fx->releaseResources();
        ofstream raw(id+".f32",ios::binary);
        raw.write(reinterpret_cast<const char*>(out.data()),out.size()*sizeof(float));
        if(!raw||!stats) throw runtime_error("Write error");
    }
    void run(){
        using S=Signal;
        render("normal",S::music);
        render("repeat",S::music);
        render("odd",S::music,48000,-256);
        render("bounce",S::music,48000,256,true);
        render("large",S::music,48000,2048);
        render("quiet",S::quiet);
        render("bypass",S::pulse,48000,256,false,true);
        for(int rate:{44100,48000,96000}){
            render("pulse"+to_string(rate),S::pulse,rate);
            render("tone"+to_string(rate),S::tone,rate);
            render("mix"+to_string(rate),S::music,rate);
        }
        render("imd",S::inter);
        render("hf",S::high);
        render("levels",S::steps);
        render("resonance",S::noise);
        if(name=="Katto") for(int i=0;i<3;i++){
            render("limit"+to_string(i),S::hot,48000,256,false,false,"Mittaus",i*.5f);
            render("edge"+to_string(i),S::edge,48000,256,false,false,"Mittaus",i*.5f);
        }
        if(name=="Leikkuri") for(int i=0;i<4;i++)
            render("drive18_"+to_string(i),S::high,48000,256,false,false,"Muoto",float(i)/3.f);
        if(name=="Isku"||name=="Puristin"||name=="Punnus"||name=="Vaakataso"||name=="Spektriprassi")
            for(int i=0;i<2;i++) render("auto"+to_string(i),S::music,48000,256,false,false,"Auto Gain",float(i));
    }
};
}
int main(int argc,char** argv){
    if(argc!=2) return 2;
    ScopedJuceInitialiser_GUI gui;
    try{Probe p{File(String::fromUTF8(argv[1]))};p.run();}
    catch(const exception& e){cerr<<e.what()<<endl;return 1;}
    return 0;
}
