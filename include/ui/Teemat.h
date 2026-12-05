#pragma once
// Teemat.h — Pumin päätetyyliset väriteemat yhteiseen käyttöön (JUCE). Ota mukaan JUCEn jälkeen.
// Tumma = rajat ja otsikot, keski = tekstit, kirkas = arvot. Väriteemoissa acc = alueiden korostusvärit (6 kpl):
// jokainen alue (sarake, näkymä) saa oman värinsä tummalla. Uudet teemat aina loppuun (tallennettu indeksi).
// Fontit (IBM Plex Mono, VT323) tulevat käyttäjän BinaryDatasta, eivät tästä.
#include <array>
namespace kh::ui
{
struct Pal
{
    juce::Colour bg, dim, mid, bright, name;
    std::array<juce::Colour, 6> acc {};
    bool colored = false;
};
inline juce::Colour C (uint32_t v) { return juce::Colour (v); }
inline const Pal* themes()
{
    static const Pal t[] = {
    { C (0xff0b0906), C (0xff6e4d1c), C (0xffe0a040), C (0xffffcf7a), juce::Colour() },  // meripihka (VT220)
    { C (0xff050a06), C (0xff22603a), C (0xff4fd36a), C (0xffb4ffc0), juce::Colour() },  // vihreä fosfori
    { C (0xff0a0a0a), C (0xff5a5a5a), C (0xffc8c8c8), C (0xffffffff), juce::Colour() },  // valkoinen
    { C (0xff2a2170), C (0xff5b4fb8), C (0xff9d93f0), C (0xffd8d2ff), juce::Colour() },  // C64
    // 80-luvun neon: pinkki, syaani, violetti, keltainen, vihreä, oranssi mustanvioletilla
    { C (0xff0c0614), C (0xff3a2a58), C (0xffd9ccf2), C (0xffffffff), juce::Colour(),
      { C (0xffff2fa8), C (0xff22e6ff), C (0xffb066ff), C (0xffffe14d), C (0xff3dff9a), C (0xffff8a3d) }, true },
    // Miami / vaporwave: pastellit tummalla turkoosilla
    { C (0xff071418), C (0xff1f4650), C (0xffcfeef0), C (0xffffffff), juce::Colour(),
      { C (0xffff71ce), C (0xff01cdfe), C (0xff05ffa1), C (0xffb967ff), C (0xfffffb96), C (0xffff9e7a) }, true },
    // vektorinäyttö: kylmä valkosininen, voimakas hehku
    { C (0xff020308), C (0xff1c2a44), C (0xffc8dcff), C (0xffffffff), juce::Colour(),
      { C (0xff9fd0ff), C (0xffffffff), C (0xff8cffd8), C (0xffffa0a0), C (0xffffe28a), C (0xffd0a8ff) }, true },
    // VGA / DOS: sininen pohja, 16-värin paletti
    { C (0xff0000a8), C (0xff5454fc), C (0xffa8a8a8), C (0xffffffff), juce::Colour(),
      { C (0xff54fcfc), C (0xfffcfc54), C (0xfffc54fc), C (0xff54fc54), C (0xfffc5454), C (0xffffffff) }, true },
    // Amiga Workbench 1.3: sininen, valkoinen, oranssi
    { C (0xff0055aa), C (0xff3a7fc4), C (0xffe8eef6), C (0xffffffff), juce::Colour(),
      { C (0xffff8800), C (0xffffffff), C (0xffffcc66), C (0xffa8d8ff), C (0xffff8800), C (0xffffffff) }, true },
    // Game Boy (DMG): neljä vihreää
    { C (0xff0f380f), C (0xff306230), C (0xff8bac0f), C (0xffc4dc5a), juce::Colour() },
    // Windows 3.1 "Hot Dog Stand": punainen, keltainen, musta, valkoinen (vitsi, kuten alkuperäinenkin)
    { C (0xffff0000), C (0xff000000), C (0xffffff00), C (0xffffffff), juce::Colour() },
    // CGA paletti 1: musta, syaani, magenta, valkoinen
    { C (0xff000000), C (0xff555555), C (0xffaaaaaa), C (0xffffffff), juce::Colour(),
      { C (0xffff55ff), C (0xff55ffff), C (0xffffffff), C (0xffff55ff), C (0xff55ffff), C (0xffffffff) }, true },
    // ZX Spectrum: musta pohja, kirkkaat perusvärit
    { C (0xff000000), C (0xff3a3a3a), C (0xffd7d7d7), C (0xffffffff), juce::Colour(),
      { C (0xffff3030), C (0xff00d7d7), C (0xffffff00), C (0xff00ff00), C (0xffff40ff), C (0xff4060ff) }, true },
    // TR-808: tumma harmaa paneeli, näppäinten punainen, oranssi, keltainen ja kermanvalkoinen
    { C (0xff1a1a1c), C (0xff4a4a4e), C (0xffd8d2c4), C (0xfffff8e8), juce::Colour(),
      { C (0xffe03a22), C (0xffef7a1a), C (0xfff2c81a), C (0xfff1ead8), C (0xffe03a22), C (0xffef7a1a) }, true },
    // LCD: vanhan samplerin vihertävänharmaa nestekidenäyttö, tumma teksti (vaalea teema)
    { C (0xffb4c2a0), C (0xff7f8e6c), C (0xff2c3a20), C (0xff0c1406), juce::Colour() },
    // Solarized dark: silmille lempeä, hillityt korostusvärit
    { C (0xff002b36), C (0xff2f5560), C (0xff93a1a1), C (0xfffdf6e3), juce::Colour(),
      { C (0xffd33682), C (0xff2aa198), C (0xff6c71c4), C (0xffb58900), C (0xff859900), C (0xffcb4b16) }, true },
    // Nord: viileä siniharmaa, pastellit
    { C (0xff2e3440), C (0xff4c566a), C (0xffd8dee9), C (0xffeceff4), juce::Colour(),
      { C (0xffb48ead), C (0xff88c0d0), C (0xff81a1c1), C (0xffebcb8b), C (0xffa3be8c), C (0xffd08770) }, true },
    };
    return t;
}
inline const char* const* themeNames()
{
    static const char* n[] = { "AMBER", "GREEN", "WHITE", "C64", "NEON", "MIAMI", "VECTOR", "VGA", "AMIGA", "GAME BOY",
                                     "HOT DOG", "CGA", "SPECTRUM", "TR-808", "LCD", "SOLAR", "NORD" };
    return n;
}
inline int numThemes() { return 17; }

// alueen paletti: väriteemoissa alueen korostusväri (keski), sen tumma ja kirkas sävy; yksiväriteemoissa perusvärit
inline Pal areaPal (int theme, int area)
{
    const Pal& b = themes()[std::clamp (theme, 0, numThemes() - 1)];
    if (area < 0 || ! b.colored) return b;
    Pal t = b;
    const auto ac = b.acc[(size_t) (area % 6)];
    t.mid = ac; t.dim = ac.interpolatedWith (b.bg, 0.55f); t.bright = ac.interpolatedWith (juce::Colours::white, 0.55f);
    return t;
}
inline void glowFrame (juce::Graphics& g, juce::Rectangle<float> r, juce::Colour col, bool glow, float radius = 4.0f)
{
    if (glow)
        for (int i = 3; i >= 1; --i) { g.setColour (col.withAlpha (0.07f * (float) (4 - i))); g.drawRoundedRectangle (r, radius, 1.0f + 2.5f * (float) i); }
    g.setColour (col); g.drawRoundedRectangle (r, radius, 1.2f);
}
// NEW-merkki (uusi ominaisuus testattavaksi): oikeaan yläkulmaan, frame = reunaviiva vasemmalle
inline void newBadge (juce::Graphics& g, const Pal& p, juce::Rectangle<float> r, const juce::Font& f, bool frame)
{
    const auto col = p.colored ? p.acc[5].interpolatedWith (p.bright, 0.3f) : p.bright;
    if (frame) { g.setColour (col.withAlpha (0.85f)); g.fillRect (juce::Rectangle<float> (r.getX(), r.getY() + 1.0f, 2.0f, r.getHeight() - 2.0f)); }
    const auto b = juce::Rectangle<float> (r.getRight() - 26.0f, r.getY(), 26.0f, 9.0f);
    g.setColour (col); g.fillRect (b);
    g.setColour (p.bg); g.setFont (f);
    g.drawText ("NEW", b, juce::Justification::centred, false);
}
} // namespace kh::ui
