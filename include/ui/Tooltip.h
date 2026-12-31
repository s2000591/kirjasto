#pragma once
// Isompi ja luettavampi tooltip kaikkiin syntikoihin (JUCE). Yksi UI-kirjaston tiedostoista
// kirjastossa: ota mukaan vasta JUCEn jälkeen ja kutsu LookAndFeelin ylikirjoituksista:
//
//   juce::Rectangle<int> getTooltipBounds (const juce::String& t, juce::Point<int> p, juce::Rectangle<int> a) override
//       { return kh::ui::tooltipBounds (t, p, a); }
//   void drawTooltip (juce::Graphics& g, const juce::String& t, int w, int h) override
//       { kh::ui::drawTooltip (*this, g, t, w, h); }
//
// Värit tulevat LookAndFeelin TooltipWindow-väreistä, joten tyyli seuraa syntikan teemaa.
namespace kh::ui
{
inline constexpr float tooltipFontSize = 17.0f;
inline constexpr float tooltipMaxWidth = 520.0f;

inline juce::TextLayout layoutTooltip (const juce::String& text, juce::Colour colour)
{
    juce::AttributedString s;
    s.setJustification (juce::Justification::centredLeft);
    s.append (text, juce::Font (juce::FontOptions (tooltipFontSize)), colour);
    juce::TextLayout tl;
    tl.createLayoutWithBalancedLineLengths (s, tooltipMaxWidth);
    return tl;
}

inline juce::Rectangle<int> tooltipBounds (const juce::String& text, juce::Point<int> pos, juce::Rectangle<int> parent)
{
    const auto tl = layoutTooltip (text, juce::Colours::black);
    const int w = (int) (tl.getWidth() + 22.0f), h = (int) (tl.getHeight() + 14.0f);
    return juce::Rectangle<int> (pos.x > parent.getCentreX() ? pos.x - (w + 12) : pos.x + 24,
                                 pos.y > parent.getCentreY() ? pos.y - (h + 6) : pos.y + 6, w, h)
        .constrainedWithin (parent);
}

inline void drawTooltip (juce::LookAndFeel& lf, juce::Graphics& g, const juce::String& text, int w, int h)
{
    const auto r = juce::Rectangle<int> (w, h).toFloat();
    g.setColour (lf.findColour (juce::TooltipWindow::backgroundColourId));
    g.fillRoundedRectangle (r, 5.0f);
    g.setColour (lf.findColour (juce::TooltipWindow::outlineColourId));
    g.drawRoundedRectangle (r.reduced (0.5f), 5.0f, 1.0f);
    layoutTooltip (text, lf.findColour (juce::TooltipWindow::textColourId)).draw (g, r.reduced (11.0f, 7.0f));
}
} // namespace kh::ui
