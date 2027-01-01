#pragma once
#include <juce_gui_basics/juce_gui_basics.h>
#include <vector>
#include <functional>
#include <algorithm>

namespace kh::ui {
// Stable IDs belong to the instrument. A row is only a temporary view index.
struct ProgramEntry {
    int id;
    juce::String name, bank, code, group;
    juce::StringArray types;
    bool favourite = false;
};

class ProgramBrowser final : public juce::Component, private juce::ListBoxModel,
                             private juce::KeyListener {
    using String = juce::String;
    using Button = juce::TextButton;
    std::vector<ProgramEntry> entries;
    std::vector<int> rows;
    juce::TextEditor search;
    juce::ComboBox banks, types;
    Button stars{"Favourites"}, reset{"Reset"}, close{"Close"}, random{"Random"};
    juce::Label count;
    juce::ListBox list{"Programs", this};
    int current = -1;
    juce::Colour accent;

    int getNumRows() override { return int(rows.size()); }
    int currentRow() const {
        auto it = std::find_if(rows.begin(), rows.end(), [this](int i){ return entries[i].id == current; });
        return it == rows.end() ? -1 : int(it - rows.begin());
    }
    // Keep Nordic case matching independent of the host's C locale.
    static String fold(String s) {
        return s.replaceCharacters(String::fromUTF8("ÄÖÅÆØ"),String::fromUTF8("äöåæø"));
    }
    void rebuild() {
        rows.clear();
        auto words = juce::StringArray::fromTokens(fold(search.getText().trim()), false);
        for (int i = 0; i < int(entries.size()); ++i) {
            const auto& p = entries[i];
            if (stars.getToggleState() && !p.favourite) continue;
            if (banks.getSelectedId() > 1 && banks.getText() != p.bank) continue;
            if (types.getSelectedId() > 1 && !p.types.contains(types.getText())) continue;
            auto text = p.name + " " + p.bank + " " + p.code + " " + p.group + " " + p.types.joinIntoString(" ");
            text = fold(text);
            if (std::all_of(words.begin(), words.end(), [&](const String& w){ return text.containsIgnoreCase(w); }))
                rows.push_back(i);
        }
        count.setText(String(getNumRows()) + " / " + String(int(entries.size())), juce::dontSendNotification);
        random.setEnabled(!rows.empty());
        list.updateContent();
        list.deselectAllRows();
        list.scrollToEnsureRowIsOnscreen(std::max(0, currentRow()));
        list.repaint();
        repaint();
    }
    void paintListBoxItem(int row, juce::Graphics& g, int w, int h, bool) override {
        if (!juce::isPositiveAndBelow(row, getNumRows())) return;
        const auto& p = entries[rows[row]];
        bool active = current == p.id;
        g.fillAll(active ? accent.withAlpha(.22f) : juce::Colour(row%2 ? 0xff242832 : 0xff20242c));
        if (active) { g.setColour(accent); g.fillRect(0,0,3,h); }
        g.setColour(p.favourite ? juce::Colour(0xffffcc74) : juce::Colour(0xff97a1ac));
        juce::Path star;
        star.addStar({22.f,h*.5f},5,4.6f,10.f);
        if (p.favourite) g.fillPath(star);
        else g.strokePath(star,juce::PathStrokeType(1.2f));
        auto cell = [&](String s,int x,int end,juce::Colour c) {
            g.setColour(c);
            g.drawFittedText(s,x,0,end-x-8,h,juce::Justification::centredLeft,1);
        };
        auto grey = juce::Colour(0xffbdc6d1);
        g.setFont(16.f);
        cell(p.code,44,100,accent);
        g.setFont(18.f);
        cell(p.name,100,w*44/100,juce::Colours::white);
        g.setFont(15.f);
        cell(p.bank,w*44/100,w*62/100,grey);
        cell(p.group,w*62/100,w*79/100,grey);
        cell(p.types.joinIntoString(" / "),w*79/100,w,accent);
    }
    void listBoxItemClicked(int row,const juce::MouseEvent& e) override {
        if (!juce::isPositiveAndBelow(row,getNumRows())) return;
        if (e.x < 42) toggleFavourite(entries[rows[row]].id);
        else choose(row);
    }
    void listBoxItemDoubleClicked(int,const juce::MouseEvent& e) override {
        if (e.x >= 42 && onClose) onClose();
    }
    void choose(int row) {
        if (!juce::isPositiveAndBelow(row,getNumRows())) return;
        setCurrent(entries[rows[row]].id);
        if (onLoad) onLoad(current);
    }
    bool keyPressed(const juce::KeyPress& k,juce::Component*) override {
        if (k == juce::KeyPress::escapeKey) { if (onClose) onClose(); }
        else if (k == juce::KeyPress::downKey) step(1);
        else if (k == juce::KeyPress::upKey) step(-1);
        else if (k == juce::KeyPress::returnKey) {
            if (!rows.empty() && currentRow()<0) choose(0);
            if (!rows.empty() && onClose) onClose();
        } else return false;
        return true;
    }
public:
    std::function<void(int)> onLoad;
    std::function<void(int,bool)> onFavourite;
    std::function<void()> onClose;
    explicit ProgramBrowser(juce::Colour highlight = juce::Colour(0xff72dfcf)) : accent(highlight) {
        for (juce::Component* c : std::initializer_list<juce::Component*>{&search,&banks,&types,&stars,&reset,&random,&close,&count,&list})
            addAndMakeVisible(c);
        search.setTextToShowWhenEmpty("Search programs, banks, tags...",juce::Colours::lightgrey);
        search.onTextChange = [this]{ rebuild(); };
        banks.onChange = types.onChange = [this]{ rebuild(); };
        stars.setClickingTogglesState(true);
        stars.onClick = [this]{ rebuild(); };
        stars.setColour(Button::buttonOnColourId,juce::Colour(0xff397368));
        reset.onClick = [this]{ clearFilters(); };
        random.onClick = [this]{ shuffle(); };
        close.onClick = [this]{ if (onClose) onClose(); };
        list.setRowHeight(34);
        list.setColour(juce::ListBox::backgroundColourId,juce::Colours::transparentBlack);
        list.setMultipleSelectionEnabled(false);
        list.addKeyListener(this); search.addKeyListener(this); addKeyListener(this);
    }
    ~ProgramBrowser() override { list.removeKeyListener(this); search.removeKeyListener(this); removeKeyListener(this); list.setModel(nullptr); }
    void setPrograms(std::vector<ProgramEntry> items) {
        entries = std::move(items);
        juce::StringArray b,t;
        for (auto& p : entries) { b.addIfNotAlreadyThere(p.bank); t.addArray(p.types); }
        b.removeEmptyStrings(); t.removeDuplicates(false); t.removeEmptyStrings(); t.sort(true);
        banks.clear(juce::dontSendNotification); types.clear(juce::dontSendNotification);
        banks.addItem("All banks",1); banks.addItemList(b,2);
        types.addItem("All types",1); types.addItemList(t,2);
        clearFilters();
    }
    void clearFilters(bool favouritesOnly=false) {
        search.setText({},false);
        banks.setSelectedId(1,juce::dontSendNotification);
        types.setSelectedId(1,juce::dontSendNotification);
        stars.setToggleState(favouritesOnly,juce::dontSendNotification);
        rebuild();
    }
    void focusSearch() { search.grabKeyboardFocus(); search.selectAll(); }
    void setCurrent(int id) {
        current = id;
        if (int r=currentRow(); r>=0) list.scrollToEnsureRowIsOnscreen(r);
        list.repaint();
    }
    void step(int direction) {
        int n=getNumRows(),r=currentRow();
        if (n) choose(r<0 ? (direction>0?0:n-1) : (r+n+(direction>0?1:-1))%n);
    }
    void shuffle() {
        int n=getNumRows(),r=currentRow();
        if (!n) return;
        int i=juce::Random::getSystemRandom().nextInt(std::max(1,n-(r>=0)));
        choose(n>1 && r>=0 && i>=r ? i+1 : i);
    }
    bool favourite(int id) const {
        for (auto& p:entries) if (p.id==id) return p.favourite;
        return false;
    }
    void toggleFavourite(int id) {
        for (auto& p:entries) if (p.id==id) {
            bool value=p.favourite=!p.favourite;
            rebuild();
            if (onFavourite) onFavourite(id,value);
            return;
        }
    }
    int resultCount() const { return int(rows.size()); }
    void paint(juce::Graphics& g) override {
        g.fillAll(juce::Colour(0xff191c24));
        g.setColour(accent); g.setFont(19.f);
        g.drawText("PROGRAM BROWSER",20,8,240,34,juce::Justification::centredLeft);
        if (rows.empty()) g.drawText("No matches. Reset filters to see all programs.",list.getBounds(),juce::Justification::centred);
    }
    void resized() override {
        auto r=getLocalBounds().reduced(18,10);
        auto top=r.removeFromTop(32);
        close.setBounds(top.removeFromRight(76));
        random.setBounds(top.removeFromRight(94).reduced(4,0));
        count.setBounds(top.removeFromRight(110));
        r.removeFromTop(10);
        auto bar=r.removeFromTop(34);
        reset.setBounds(bar.removeFromRight(70));
        stars.setBounds(bar.removeFromRight(108).reduced(4,0));
        types.setBounds(bar.removeFromRight(getWidth()/6).reduced(3,0));
        banks.setBounds(bar.removeFromRight(getWidth()/5).reduced(3,0));
        search.setBounds(bar.reduced(2,0));
        r.removeFromTop(10); list.setBounds(r);
    }
};
}
