#include "ui/ProgramBrowser.h"


#define CHECK(x) do { if(!(x)) return __LINE__; } while(false)
int main(){
 juce::ScopedJuceInitialiser_GUI gui;
 kh::ui::ProgramBrowser b;
 b.setBounds(0,0,800,400);
 int id=-1;
 b.onLoad=[&](int i){id=i;};
 b.setPrograms({{31,juce::String::fromUTF8("Yö"),"One","01","Wind",{"Pad"}},{75,"B","Two","01","Keys",{"Keys"}},{84,"C","Two","02","Air",{"Pad"}}});
 b.setCurrent(31);b.step(-1);CHECK(id==84);
 b.step(1);CHECK(id==31);
 b.toggleFavourite(75);b.clearFilters(true);CHECK(b.resultCount()==1);
 b.step(1);CHECK(id==75);b.toggleFavourite(75);
 CHECK(!b.resultCount()); b.shuffle();b.step(1);CHECK(id==75);
 b.clearFilters();CHECK(b.resultCount()==3);
 auto* types=dynamic_cast<juce::ComboBox*>(b.getChildComponent(2));
 CHECK(types);types->setSelectedId(3,juce::sendNotificationSync);
 CHECK(b.resultCount()==2);b.step(1);CHECK(id==31);b.step(1);CHECK(id==84);
 auto* search=dynamic_cast<juce::TextEditor*>(b.getChildComponent(0));
 CHECK(search);
 search->setText(juce::String::fromUTF8("YÖ"),false);
 search->onTextChange();
 CHECK(b.resultCount()==1);
 return 0;
}
