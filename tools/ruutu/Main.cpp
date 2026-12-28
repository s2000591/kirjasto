#include <juce_audio_utils/juce_audio_utils.h>
#include "Project.h"
using namespace juce;
using namespace ruutu;
using kh::seq::Position;

class Editor final : public AudioAppComponent, private Timer, private MidiInputCallback {
    kh::seq::Clock<tracks> clockwork;
    long long pulse=0;
    double due=0;
    std::array<std::array<int,128>,tracks> levels{};
    Project song;
    History<Project> history;
    kh::seq::Position pos{};
    PianoRoll roll{0,79,24,16,1};
    TrackerView grid{0,0,16,192,48};
    std::optional<Note> original;
    Handle handle{};
    int previous=-1;
    bool automation=false, eraseTool=false, piano=false;
    int octave=3, play=-1;
    std::array<int,tracks> heads{-1,-1,-1,-1};
    int head() const { return heads[pos.lane]; }
    void updateHeads() {
        for(int t=0;t<tracks;t++) {
            const auto& l=song.lanes[t];
            int current=int((pulse/l.period)%l.length);
            if(heads[t]!=current) {heads[t]=current; repaint();}
        }
    }
    TextButton view{"Pianorulla"}, transport{"F6  Soita"}, back{"Kumoa"}, forward{"Tee uudelleen"};
    ComboBox input,output;
    Slider tempo;
    std::unique_ptr<MidiInput> source;
    std::unique_ptr<MidiOutput> target;
    std::array<std::atomic<int>,128> held{};
    double phases[128]{}, amps[128]{}, rate=44100;
    void focus() { grabKeyboardFocus(); repaint(); }
    void record(int key,int velocity,bool chord) {
        history.remember(song);
        song.write(pos,key,velocity,chord);
        if(!chord) pos.row=(pos.row+1)%rows;
        repaint();
    }
    void handleIncomingMidiMessage(MidiInput*,const MidiMessage& msg) override {
        if(!msg.isNoteOn()) return;
        Component::SafePointer<Editor> safe(this);
        MessageManager::callAsync([safe,msg]{
            if(safe) safe->record(msg.getNoteNumber(),msg.getVelocity(),false);
        });
    }
    void stop() {
        stopTimer(); levels={};
        for(auto& h:held) h.store(0);
        clockwork.stop([this](Event e){
            if(target) target->sendMessageNow(MidiMessage::noteOff(e.lane+1,e.key));
        });
        heads.fill(-1);
        play=-1;
        transport.setButtonText("F6  Soita");
        repaint();
    }
    void start(int at) {
        stop();
        play=at; pulse=at*song.lanes[pos.lane].period; clockwork.reset(pulse); updateHeads();
        due=Time::getMillisecondCounterHiRes();
        transport.setButtonText("F8  Seis");
        startTimerHz(200);
    }
    void timerCallback() override;
public:
    Editor() {
        setWantsKeyboardFocus(true);
        int x=16;
        for(auto* b:{&view,&transport,&back,&forward}) {
            addAndMakeVisible(b);
            b->setBounds(x,12,105,30); x+=110;
        }
        view.onClick=[this]{piano=!piano; view.setButtonText(piano?"Tracker":"Pianorulla"); focus();};
        transport.onClick=[this]{if(play<0) start(pos.row); else stop(); focus();};
        back.onClick=[this]{history.undo(song); focus();};
        forward.onClick=[this]{history.redo(song); focus();};
        addAndMakeVisible(tempo);
        tempo.setRange(40,240,1); tempo.setValue(120); tempo.setTextValueSuffix(" BPM");
        tempo.setBounds(x,12,215,30);
        addAndMakeVisible(input); addAndMakeVisible(output);
        input.setBounds(16,50,300,26); output.setBounds(325,50,300,26);
        auto ins=MidiInput::getAvailableDevices(), outs=MidiOutput::getAvailableDevices();
        input.addItem("MIDI IN  /  pois",1); output.addItem("OUT  /  oma testiääni",1);
        for(auto d:ins) input.addItem(d.name,input.getNumItems()+1);
        for(auto d:outs) output.addItem(d.name,output.getNumItems()+1);
        input.setSelectedId(1,dontSendNotification); output.setSelectedId(1,dontSendNotification);
        input.onChange=[this,ins]{
            source.reset();
            if(input.getSelectedId()>1) source=MidiInput::openDevice(ins[input.getSelectedId()-2].identifier,this);
            if(source) source->start(); else input.setSelectedId(1,dontSendNotification);
            focus();
        };
        output.onChange=[this,outs]{
            stop(); target.reset();
            if(output.getSelectedId()>1) target=MidiOutput::openDevice(outs[output.getSelectedId()-2].identifier);
            if(!target) output.setSelectedId(1,dontSendNotification);
            focus();
        };
        for(auto& h:held) h.store(0);
        setSize(836,820); setAudioChannels(0,2);
    }
    ~Editor() override { source.reset(); stop(); shutdownAudio(); }
    void prepareToPlay(int,double sr) override {rate=sr;}
    void releaseResources() override {}
    void getNextAudioBlock(const AudioSourceChannelInfo& b) override {
        b.clearActiveBufferRegion();
        for(int k=0;k<128;k++) {
            double gain=held[k].load()/127.0;
            if(!gain && amps[k]<1.e-6) continue;
            double delta=MathConstants<double>::twoPi*MidiMessage::getMidiNoteInHertz(k)/rate;
            for(int i=0;i<b.numSamples;i++) {
                amps[k]+=.01*(gain-amps[k]);
                float y=float(.065*amps[k]*std::sin(phases[k]));
                phases[k]=std::fmod(phases[k]+delta,MathConstants<double>::twoPi);
                for(int ch=0;ch<b.buffer->getNumChannels();ch++) b.buffer->addSample(ch,b.startSample+i,y);
            }
        }
        b.buffer->applyGain(b.startSample,b.numSamples,1.f/std::max(1.f,b.buffer->getMagnitude(b.startSample,b.numSamples)*1.5f));
    }
    void paint(Graphics& g) override {
        g.fillAll(Colour(0xff111823));
        auto label=[&](String s,int x,int y,int w){g.setColour(Colour(0xffdee7ee));g.drawText(s,x,y,w,16,Justification::centredLeft);};
        g.setFont(FontOptions(14));
        label("Raita "+String(pos.lane+1)+"   /   Okt "+String(octave),655,55,170);
        label("F5 alku   F6 kursori   F8 seis   Tab näkymä   Nuolilla rivi ja raita   +/- oktaavi   Shift + nuotti sointuun",16,83,813);
        g.setOrigin(12,110);
        auto bar=[&](int x,int y,int w,int h,uint32 c){g.setColour(Colour(c));g.fillRect(x,y,w,h);};
        for(int r=0;r<rows;r++) {
            auto c=r==pos.row?0xff354a68u:r%4?0xff182331u:0xff223044u;
            if(!piano) {
                bar(0,r*16,816,15,c);
                label(String(r).paddedLeft('0',2),6,r*16,40);
                for(int t=0;t<tracks;t++) {
                    int x=48+192*t;
                    if(r>=song.lanes[t].length) bar(x,r*16,190,15,0xff10151c);
                    if(r==heads[t]) bar(x,r*16,190,15,0xff285f56);
                    if(r==pos.row && t==pos.lane) bar(x,r*16,190,15,0xff376591);
                    if(r==heads[t]) bar(x,r*16,3,15,0xffffbd6c);
                    String s;
                    song.clip.starts(r,t,[&](const Note& n){s+=String(noteName(n.key))+" ";});
                    const auto& fx=song.steps[t][r];
                    String detail;
                    if(fx.repeats>1) detail+=" x"+String(fx.repeats);
                    if(fx.chance<100) detail+=" "+String(fx.chance)+"%";
                    if(fx.every>1) detail+=" /"+String(fx.every);
                    if(fx.micro || fx.slide || fx.cut) detail+=" *";
                    label(s.isEmpty()?"...":s,x+6,r*16,detail.isEmpty()?182:102);
                    label(detail,x+111,r*16,78);
                }
            } else {
                int key=roll.highestKey-r;
                bar(48,r*16,768,15,roll.black(key)?0xff16202bu:0xff223044u);
                label(String(noteName(key)),3,r*16,45);
            }
        }
        if(piano) {
            for(int r=0;r<rows;r++) bar(48+r*24,0,r%4?1:2,512,0xff344457);
            roll.visit(song.clip,768,512,[&](const Note&,Box b){
                bar(48+int(b.x),int(b.y),int(b.w)-1,15,0xff78dac3);
            },pos.lane);
            bar(48+pos.row*24,0,2,512,0xff8cbfff);
            if(head()>=0) bar(48+head()*24,0,3,512,0xffffbd6c);
        }
        label("CC 74   /   Piirrä hiirellä     •     Oikea painike avaa työkalut     •     Rulla vierittää sävelkorkeutta",4,521,810);
        for(int r=0;r<rows;r++) {
            int h=song.cutoff[pos.lane][r];
            bar(48+r*24,544,22,128,0xff233040);
            bar(48+r*24,672-h,22,h,r==head()?0xffffbd6cu:0xff68baadu);
        }
        const auto& l=song.lanes[pos.lane];
        label("Rivi "+String(pos.row)+"   /   Pituus "+String(l.length)+"   /   Nopeus "+String(96.0/l.period,2)+"x",480,680,330);
        label(eraseTool?"Pyyhekumi":"Kynä   /   Siirrä keskeltä, venytä reunasta",4,680,600);
    }
    void mouseDown(const MouseEvent& e) override {
        focus(); original.reset(); automation=false;
        if(e.mods.isPopupMenu()) {
            int x=e.x-60, y=e.y-110;
            if(x>=0 && x<768 && y>=0 && y<512) {
                if(piano) pos.row=x/24;
                else pos={y/16,x/192};
            }
            PopupMenu m;
            m.addItem(1,"Kynä / siirto / venytys"); m.addItem(2,"Pyyhekumi"); m.addItem(3,"Soita kursorista");
            auto p=pos;
            auto& lane=song.lanes[p.lane];
            auto& step=song.steps[p.lane][p.row];
            auto choices=[&](String title,int base,int value,std::initializer_list<int> values) {
                PopupMenu sub;
                int id=base;
                for(int v:values) sub.addItem(++id,String(v),true,value==v);
                m.addSubMenu(title,sub);
            };
            m.addSectionHeader("Raita "+String(p.lane+1));
            choices("Pituus",10,lane.length,{3,5,7,8,12,16,24,32});
            choices("Pulssia / askel",20,lane.period,{48,64,96,144,192});
            choices("Swing",30,lane.swing,{0,8,16,24,32});
            choices("Hajonta",40,lane.jitter,{0,2,4,8,16});
            m.addSectionHeader("Rivi "+String(p.row));
            choices("Todennäköisyys %",50,step.chance,{0,25,50,75,100});
            choices("Joka N. kierros",60,step.every,{1,2,3,4});
            choices("Iskuja",70,step.repeats,{1,2,3,4,6,8});
            choices("Ajoitus",80,step.micro,{-24,-12,-6,0,6,12,24});
            choices("Sävelaskel / isku",90,step.slide,{-12,-2,-1,0,1,2,12});
            choices("Katkaisu (0 = pois)",100,step.cut,{0,6,12,24,48});
            m.showMenuAsync(PopupMenu::Options(),[s=Component::SafePointer<Editor>(this),p](int id){
                if(!s || !id) return;
                if(id==3) s->start(p.row);
                else if(id<3) s->eraseTool=id==2;
                else {
                    s->history.remember(s->song);
                    auto& l=s->song.lanes[p.lane];
                    auto& a=s->song.steps[p.lane][p.row];
                    int i=id%10-1;
                    switch(id/10) {
                        case 1: l.length=std::array{3,5,7,8,12,16,24,32}[i];break;
                        case 2: l.period=std::array{48,64,96,144,192}[i];break;
                        case 3: l.swing=i*8;break;
                        case 4: l.jitter=std::array{0,2,4,8,16}[i];break;
                        case 5: a.chance=i*25;break;
                        case 6: a.every=i+1; a.phase=i;break;
                        case 7: a.repeats=std::array{1,2,3,4,6,8}[i];break;
                        case 8: a.micro=std::array{-24,-12,-6,0,6,12,24}[i];break;
                        case 9: a.slide=std::array{-12,-2,-1,0,1,2,12}[i];break;
                        case 10: a.cut=std::array{0,6,12,24,48}[i];break;
                    }
                }
                s->repaint();
            });
            return;
        }
        int x=e.x-60,y=e.y-110;
        if(x<0 || x>=768 || y<0) return;
        if(y>=544 && y<672) {automation=true; previous=-1; history.remember(song); mouseDrag(e);return;}
        if(y>=512) return;
        if(!piano) {
            if(auto p=grid.hit(x+48,y,rows,tracks)) pos=*p;
            if(eraseTool) {history.remember(song);song.clear(pos);}
        } else {
            pos.row=x/24;
            auto hit=roll.hit(song.clip,x,y,pos.lane);
            history.remember(song);
            if(hit && eraseTool) song.clip.erase(hit->id);
            else if(hit) {original=*song.clip.find(hit->id);handle=hit->handle;}
            else if(!eraseTool) {
                original=roll.draw(x,y,pos.lane,song.clip);
                if(original) {original->id=song.clip.add(*original);handle=Handle::right;}
            }
        }
        repaint();
    }
    void mouseDrag(const MouseEvent& e) override {
        if(automation) {
            auto& line=song.cutoff[pos.lane];
            int r=std::clamp((e.x-60)/24,0,31), value=std::clamp(781-e.y,0,127);
            if(previous>=0 && previous!=r) {
                for(int i=std::min(previous,r)+1;i<std::max(previous,r);i++)
                    line[i]=line[previous]+(value-line[previous])*(i-previous)/(r-previous);
            }
            line[r]=value; previous=r;
        }
        else if(original) {
            auto n=roll.drag(*original,handle,e.getDistanceFromDragStartX(),e.getDistanceFromDragStartY(),rows);
            if(n) song.clip.replace(*n);
        }
        repaint();
    }
    void mouseWheelMove(const MouseEvent&,const MouseWheelDetails& w) override {
        roll.highestKey=std::clamp(roll.highestKey+(w.deltaY>0?3:-3),31,127);repaint();
    }
    bool keyPressed(const KeyPress& k) override {
        auto code=k.getKeyCode();
        if(k.getModifiers().isCommandDown() && code=='Z') back.triggerClick();
        else if(k.getModifiers().isCommandDown() && code=='Y') forward.triggerClick();
        else if(code==KeyPress::tabKey) view.triggerClick();
        else if(code==KeyPress::F5Key) start(0);
        else if(code==KeyPress::F6Key) start(pos.row);
        else if(code==KeyPress::F8Key) stop();
        else if(code==KeyPress::upKey) pos.row=(pos.row+31)%32;
        else if(code==KeyPress::downKey) pos.row=(pos.row+1)%32;
        else if(code==KeyPress::leftKey) pos.lane=(pos.lane+3)%4;
        else if(code==KeyPress::rightKey) pos.lane=(pos.lane+1)%4;
        else if(code==KeyPress::deleteKey) {history.remember(song);song.clear(pos);}
        else if(k.getTextCharacter()=='+') octave=std::min(9,octave+1);
        else if(k.getTextCharacter()=='-') octave=std::max(-1,octave-1);
        else if(auto key=pianoKey(char(code),octave)) record(*key,100,k.getModifiers().isShiftDown());
        else return false;
        repaint();return true;
    }
};

void Editor::timerCallback() {
    auto now=Time::getMillisecondCounterHiRes();
    double ms=15000.0/(tempo.getValue()*96);
    if(now-due>250) {stop();return;}
    while(now>=due) {
        updateHeads();
        clockwork.tick(pulse++,song.clip,song.lanes,[this](int t,int r){
            auto s=song.steps[t][r];
            s.cc=74; s.value=song.cutoff[t][r];
            return s;
        },[this](Event e){
            int ch=e.lane+1;
            if(target) {
                if(e.kind==Kind::control) target->sendMessageNow(MidiMessage::controllerEvent(ch,e.key,e.value));
                else if(e.kind==Kind::on) target->sendMessageNow(MidiMessage::noteOn(ch,e.key,uint8(e.value)));
                else target->sendMessageNow(MidiMessage::noteOff(ch,e.key));
            } else if(e.kind!=Kind::control) {
                levels[e.lane][e.key]=e.value;
                int v=0;
                for(auto& line:levels) v=std::max(v,line[e.key]);
                held[e.key].store(v);
            }
        });
        due+=ms;
    }
}

class App final : public JUCEApplication {
    std::unique_ptr<DocumentWindow> window;
    struct Window : DocumentWindow {
        Window():DocumentWindow("Ruutu",Colours::black,allButtons) {
            setUsingNativeTitleBar(true);
            auto* editor=new Editor;
            setContentOwned(editor,true);
            centreWithSize(getWidth(),getHeight());
            setVisible(true); editor->grabKeyboardFocus();
        }
        void closeButtonPressed() override {JUCEApplication::quit();}
    };
public:
    const String getApplicationName() override {return "Ruutu";}
    const String getApplicationVersion() override {return "0.1.0";}
    void initialise(const String&) override {window=std::make_unique<Window>();}
    void shutdown() override {window.reset();}
};
START_JUCE_APPLICATION(App)
