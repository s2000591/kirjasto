#pragma once
#include <juce_core/juce_core.h>
namespace kh::ui {
// Kehyksen omat tekstit. Valitse kieli createEditorissa ennen PluginSurfacen luontia:
//     kh::ui::language()=kh::ui::Language::finnish;
// Asetus koskee yhtä pluginia (binaaria). Parametrien ja ohjelmien nimet tulevat pluginilta.
enum class Language { english, finnish };
inline Language& language(){static Language l=Language::english;return l;}
struct Texts {
    juce::String standard,setDefault,setDefaultHelp,saveFailed,reset,limited,theme,scale,program;
};
inline const Texts& texts(){
    using juce::String;
    static const Texts en{"Default","Set default","Use this theme and scale as the default for all supported plugins",
        "UI save failed","double click: reset","% selected, reduced to fit the screen","Theme","Scale","Program"};
    static const Texts fi{"Oletus","Aseta oletukseksi",String::fromUTF8("Käytä tätä teemaa ja kokoa oletuksena kaikissa plugineissa, jotka tukevat yhteisiä teemoja"),
        String::fromUTF8("Ulkoasun tallennus epäonnistui"),"kaksoisnapsautus palauttaa oletuksen",
        String::fromUTF8(" % valittu, pienennetty näytölle sopivaksi"),"Teema","Koko","Ohjelma"};
    return language()==Language::finnish?fi:en;
}
}
