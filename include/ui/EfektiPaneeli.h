#pragma once
// EfektiPaneeli.h — Efektiketju JUCE-syntikkaan (vaatii JUCEn, muu kirjasto ei). Nimiavaruus kh::ui.
//
//   #include "ui/EfektiPaneeli.h"
//
//   1. Parametrit:   kh::ui::lisaaEfektit (layout);                 parametrit fx1_efe, fx1_maa, fx1_a .. fx1_d, fx1_jaa, fx2_ …
//   2. Prosessori:   kh::ui::EfektiSilta fx { apvts };              jäsen apvts:n jälkeen
//      prepareToPlay:   fx.prepare (sampleRate);
//      processBlock:    fx.alku (nuotit, n, ppq, bpm);  sitten näyte kerrallaan fx.ketju.process (l, r);
//                       tai koko puskuri: fx.process (buffer, nuotit, n, ppq, bpm);
//   3. Käyttöliittymä: kh::ui::EfektiPaneeli paneeli { apvts };     addAndMakeVisible, setBounds (vähintään 1000 × 380)
//
// Tallennus: parametrit ovat apvts:ssä, joten efektit tallentuvat projektiin ja presettiin itsestään. Tehdaspresetteihin
// teksti: kh::ui::asetaEfektit (apvts, "viive=kasetti:0.3 kaiku=levy:0.25") ja nykyinen tila tekstinä: efektitTekstina (apvts).
// Ulkoasu tulee syntikan LookAndFeelistä. Teemamoottoria varten jokaisella paikalla on ominaisuus "area" (0..4).
#include <juce_audio_processors/juce_audio_processors.h>
#include "../Efektiketju.h"

namespace kh::ui
{
inline juce::String fxId (int paikka, const char* mika) { return "fx" + juce::String (paikka + 1) + "_" + mika; }
inline juce::String fxU (const std::string& s) { return juce::String::fromUTF8 (s.c_str()); }
constexpr const char* kFxNupit[4] = { "a", "b", "c", "d" };

inline void lisaaEfektit (juce::AudioProcessorValueTreeState::ParameterLayout& l)
{
    for (int i = 0; i < kfx::kEfektiPaikat; ++i)
    {
        const auto n = fxU (kfx::efektiPaikanNimi (i)); juce::StringArray v { "Pois" }; for (auto& k : kfx::efektit (i)) v.add (fxU (k.nimi));
        l.add (std::make_unique<juce::AudioParameterChoice> (juce::ParameterID { fxId (i, "efe"), 1 }, n + " efekti", v, 0));
        auto pros = juce::AudioParameterFloatAttributes().withStringFromValueFunction ([] (float x, int) { return juce::String (juce::roundToInt (x * 100)); });
        l.add (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { fxId (i, "maa"), 1 }, n + fxU (" määrä"), juce::NormalisableRange<float> (0, 1), 0.3f, pros));
        for (int a = 0; a < 4; ++a) l.add (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { fxId (i, kFxNupit[a]), 1 }, n + " " + juce::String (a + 1), juce::NormalisableRange<float> (0, 1), 0.5f, pros));
        l.add (std::make_unique<juce::AudioParameterBool> (juce::ParameterID { fxId (i, "jaa"), 1 }, n + fxU (" jäädytä"), false));
    }
}
inline kfx::EfektiTila lueEfektit (const juce::AudioProcessorValueTreeState& s)
{
    kfx::EfektiTila t; for (int i = 0; i < kfx::kEfektiPaikat; ++i) { auto& q = t.paikka[(size_t) i]; auto v = [&] (const char* m) { return (double) s.getRawParameterValue (fxId (i, m))->load(); }; q.efekti = juce::roundToInt (v ("efe")); q.maara = v ("maa"); for (int a = 0; a < 4; ++a) q.p[(size_t) a] = v (kFxNupit[a]); q.jaada = v ("jaa") > 0.5; } return t;
}
inline void asetaEfektit (juce::AudioProcessorValueTreeState& s, const kfx::EfektiTila& t)
{
    for (int i = 0; i < kfx::kEfektiPaikat; ++i) { const auto& q = t.paikka[(size_t) i]; auto v = [&] (const char* m, double x) { auto* p = s.getParameter (fxId (i, m)); p->setValueNotifyingHost (p->convertTo0to1 ((float) x)); }; v ("efe", q.efekti); v ("maa", q.maara); for (int a = 0; a < 4; ++a) v (kFxNupit[a], q.p[(size_t) a]); v ("jaa", q.jaada ? 1 : 0); }
}
inline void asetaEfektit (juce::AudioProcessorValueTreeState& s, const std::string& teksti) { asetaEfektit (s, kfx::EfektiTila::lue (teksti)); }
inline std::string efektitTekstina (const juce::AudioProcessorValueTreeState& s) { return lueEfektit (s).teksti(); }

class EfektiSilta : private juce::Timer
{
public:
    // Toinen muoto: ketju on moottorin jäsen (moottori kutsuu silloin itse ketjun aika-, nuotti- ja ääniosuutta, ks. aseta())
    explicit EfektiSilta (juce::AudioProcessorValueTreeState& s) : EfektiSilta (s, nullptr) {}
    EfektiSilta (juce::AudioProcessorValueTreeState& s, kfx::Efektiketju* moottorin) : ketju (moottorin ? *moottorin : oma), apvts (s)
    { for (int i = 0; i < kfx::kEfektiPaikat; ++i) { size_t k = 0; for (auto m : { "efe", "maa", "a", "b", "c", "d", "jaa" }) arvo[(size_t) i][k++] = apvts.getRawParameterValue (fxId (i, m)); } startTimerHz (30); }
    ~EfektiSilta() override { stopTimer(); }
    void prepare (double fs) { stopTimer(); ketju.rakenna (tila()); ketju.prepare (fs); startTimerHz (30); }
    void paivitaNyt() { ketju.rakenna (tila()); }      // viestisäie: heti eikä ajastimella (offline-ajot, testit)
    // äänisäie, lohkon alussa. nuotit järjestettynä matalimmasta
    void alku (const int* nuotit, int n, double ppq, double bpm)
    {
        aseta();
        n = std::min (n, 8); bool uusi = n != viimeN; for (int i = 0; i < n; ++i) uusi = uusi || nuotit[i] != viimeNuotit[(size_t) i];
        if (uusi) { viimeN = n; for (int i = 0; i < n; ++i) viimeNuotit[(size_t) i] = nuotit[i]; if (n > 0) { ketju.nuotit (nuotit, n); ketju.nuottiAlkoi (nuotit[0]); } }
        ketju.aika (ppq, bpm);
    }
    void aseta() { const auto t = tila(); if (! sama (t, viime)) { viime = t; ketju.aseta (t); } }      // äänisäie: nupit
    void process (juce::AudioBuffer<float>& b, const int* nuotit, int n, double ppq, double bpm)
    { alku (nuotit, n, ppq, bpm); auto* L = b.getWritePointer (0); auto* R = b.getWritePointer (b.getNumChannels() > 1 ? 1 : 0); for (int i = 0; i < b.getNumSamples(); ++i) { double l = L[i], r = R[i]; ketju.process (l, r); L[i] = (float) l; R[i] = (float) r; } }
private:
    kfx::Efektiketju oma;
public:
    kfx::Efektiketju& ketju;

private:
    void timerCallback() override { ketju.rakenna (tila()); }
    kfx::EfektiTila tila() const { kfx::EfektiTila t; for (size_t i = 0; i < arvo.size(); ++i) { auto& q = t.paikka[i]; const auto& a = arvo[i]; q.efekti = juce::roundToInt (a[0]->load()); q.maara = a[1]->load(); for (size_t k = 0; k < 4; ++k) q.p[k] = a[2 + k]->load(); q.jaada = a[6]->load() > 0.5f; } return t; }
    static bool sama (const kfx::EfektiTila& a, const kfx::EfektiTila& b) { for (size_t i = 0; i < a.paikka.size(); ++i) { const auto &x = a.paikka[i], &y = b.paikka[i]; if (x.efekti != y.efekti || x.maara != y.maara || x.p != y.p || x.jaada != y.jaada) return false; } return true; }
    juce::AudioProcessorValueTreeState& apvts; std::array<std::array<std::atomic<float>*, 7>, kfx::kEfektiPaikat> arvo {}; kfx::EfektiTila viime; std::array<int, 8> viimeNuotit {}; int viimeN = -1;
};

class EfektiPaneeli : public juce::Component, private juce::Timer
{
public:
    void asetaFontti (const juce::Font& f) { for (auto& p : paikat) for (auto& n : p.nupit) n.l.setFont (f); }
    std::function<void()> ennenMuutosta;      // esim. peruutuspisteen tallennus ennen efektin vaihtoa
    explicit EfektiPaneeli (juce::AudioProcessorValueTreeState& s, int ekaAlue = 0) : apvts (s)
    {
        using namespace juce;
        for (int i = 0; i < kfx::kEfektiPaikat; ++i)
        {
            auto& p = paikat[(size_t) i]; const int alue = ekaAlue + i; auto lisaa = [&] (Component& c) { c.getProperties().set ("area", alue); addAndMakeVisible (c); };
            p.kehys.setText (String (i + 1) + "  " + fxU (kfx::efektiPaikanNimi (i))); lisaa (p.kehys); p.valinta.addItem ("Pois", 1); for (size_t k = 0; k < kfx::efektit (i).size(); ++k) p.valinta.addItem (fxU (kfx::efektit (i)[k].nimi), (int) k + 2);
            p.valinta.onChange = [this, i] { vaihda (i, paikat[(size_t) i].valinta.getSelectedItemIndex()); }; p.valinta.setTooltip (fxU ("Efekti. Vaihto asettaa nupit efektin lähtöasentoon.")); lisaa (p.valinta);
            p.ed.setButtonText (String::fromUTF8 ("\xe2\x97\x80")); p.se.setButtonText (String::fromUTF8 ("\xe2\x96\xb6")); auto siirra = [this, i] (int d) { const int n = (int) kfx::efektit (i).size() + 1; vaihda (i, (paikat[(size_t) i].efekti + d + n) % n); }; p.ed.onClick = [siirra] { siirra (-1); }; p.se.onClick = [siirra] { siirra (1); }; lisaa (p.ed); lisaa (p.se);
            for (int a = 0; a < 5; ++a)
            {
                auto& k = p.nupit[(size_t) a]; k.s.setSliderStyle (Slider::RotaryHorizontalVerticalDrag); k.s.setTextBoxStyle (Slider::NoTextBox, false, 0, 0); k.s.setRotaryParameters (MathConstants<float>::pi * 1.25f, MathConstants<float>::pi * 2.75f, true); lisaa (k.s); k.l.setJustificationType (Justification::centred); k.l.setInterceptsMouseClicks (false, false); k.l.setFont (Font (FontOptions (a == 0 ? 13.0f : 12.0f))); lisaa (k.l);
                k.a = std::make_unique<AudioProcessorValueTreeState::SliderAttachment> (apvts, fxId (i, a == 0 ? "maa" : kFxNupit[a - 1]), k.s);
                if (a > 0) k.s.textFromValueFunction = [this, i, a] (double v) { const auto* q = kfx::efektiKuvaus (i, paikat[(size_t) i].efekti); return q ? fxU (kfx::nupinArvo (q->nuppi[a - 1], v)) : String(); };
            }
            p.nupit[0].l.setText (fxU ("MÄÄRÄ"), dontSendNotification); p.jaa.setButtonText (fxU ("JÄÄDYTÄ")); p.jaa.setClickingTogglesState (true); p.jaa.setTooltip (fxU ("Efekti lakkaa kuuntelemasta uutta ääntä ja jää soimaan siihen, mitä siinä nyt on.")); lisaa (p.jaa); p.ja = std::make_unique<AudioProcessorValueTreeState::ButtonAttachment> (apvts, fxId (i, "jaa"), p.jaa);
        }
        paivita (true); startTimerHz (15);
    }
    void resized() override
    {
        const int n = kfx::kEfektiPaikat, w = getWidth() / n, h = getHeight();
        for (int i = 0; i < n; ++i)
        {
            auto& p = paikat[(size_t) i]; const int x = i * w; p.kehys.setBounds (x, 0, w - 4, h); p.ed.setBounds (x + 14, 26, 24, 26); p.se.setBounds (x + w - 42, 26, 24, 26); p.valinta.setBounds (x + 40, 26, w - 84, 26);
            const int iso = juce::jlimit (60, 104, h / 4), pieni = juce::jlimit (48, 76, h / 6), v = (w - 4) / 2; aseta (p.nupit[0], x + v - iso / 2, 66, iso);
            const int y = 66 + iso + 30, dy = juce::jmin (pieni + 34, (h - y - 50) / 2); for (int a = 0; a < 4; ++a) aseta (p.nupit[(size_t) a + 1], x + (a % 2 ? v + v / 2 : v / 2) - pieni / 2, y + (a / 2) * dy, pieni);
            p.jaa.setBounds (x + 24, h - 42, w - 52, 26);
        }
    }

private:
    struct Nuppi { juce::Slider s; juce::Label l; std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> a; };
    struct Paikka { juce::GroupComponent kehys; juce::ComboBox valinta; juce::TextButton ed, se, jaa; std::array<Nuppi, 5> nupit; std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> ja; int efekti = -1; };
    static void aseta (Nuppi& n, int x, int y, int k) { n.s.setBounds (x, y, k, k); n.l.setBounds (x - 24, y + k - 1, k + 48, 17); }
    void vaihda (int i, int e)
    {
        if (e < 0 || e == paikat[(size_t) i].efekti) return; if (ennenMuutosta) ennenMuutosta();
        auto t = lueEfektit (apvts); const bool ekaKerta = t.paikka[(size_t) i].efekti == 0; t.valitse (i, e); t.paikka[(size_t) i].jaada = false; if (ekaKerta && t.paikka[(size_t) i].maara < 0.01) t.paikka[(size_t) i].maara = 0.3;
        auto v = [&] (const char* m, double x) { auto* p = apvts.getParameter (fxId (i, m)); p->setValueNotifyingHost (p->convertTo0to1 ((float) x)); }; const auto& q = t.paikka[(size_t) i]; v ("efe", e); v ("maa", q.maara); v ("jaa", 0); for (int a = 0; a < 4; ++a) v (kFxNupit[a], q.p[(size_t) a]); paivita (false);
    }
    void timerCallback() override { paivita (false); }
    void paivita (bool pakko)
    {
        for (int i = 0; i < kfx::kEfektiPaikat; ++i)
        {
            auto& p = paikat[(size_t) i]; const int e = juce::roundToInt (apvts.getRawParameterValue (fxId (i, "efe"))->load()); if (e == p.efekti && ! pakko) continue;
            p.efekti = e; p.valinta.setSelectedItemIndex (e, juce::dontSendNotification); const auto* k = kfx::efektiKuvaus (i, e); p.nupit[0].s.setEnabled (k != nullptr); p.nupit[0].l.setAlpha (k ? 1.0f : 0.4f);
            for (int a = 0; a < 4; ++a) { auto& n = p.nupit[(size_t) a + 1]; const bool on = k != nullptr && k->nuppi[a].laji[0] != 0; n.s.setVisible (on); n.l.setVisible (on); if (on) { n.l.setText (fxU (k->nuppi[a].nimi), juce::dontSendNotification); n.s.setDoubleClickReturnValue (true, k->nuppi[a].oletus); n.s.updateText(); } }
            p.jaa.setVisible (k != nullptr && k->jaatyy); repaint();
        }
    }
    juce::AudioProcessorValueTreeState& apvts; std::array<Paikka, kfx::kEfektiPaikat> paikat;
};
} // namespace kh::ui
