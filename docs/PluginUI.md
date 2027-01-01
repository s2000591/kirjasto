# Attic Workshop Plugin UI · tekijän käsikirja

Tämä ohje koskee JUCE-soittimia ja -efektejä. Käytä sitä, olitpa ihminen, Claude, GPT tai muu työkalua käyttävä tekijä. Kirjaston julkinen sisällytys on `#include "ui/PluginSurface.h"`. Uudet pluginit ja galleria käyttävät JUCE 8.0.17-securityä. Kehys kääntyy myös 8.0.6:lla (Ahto, Pannu ja Pöly). DSP-käännös ei sisällä UI-otsakkeita.

**Tavoite** on saada pienelle soittimelle heti käyttökelpoinen editori sekä säilyttää ison instrumentin oma työtapa ja visuaalinen identiteetti. Pluginin koko tai valmistaja ei ratkaise, mikä toimii. Esimerkiksi sekvensserin, XY-pinnan tai monipistekäyrän toimintaa ei voi välittää pelkillä nupeilla.

![Gallerian kuusi standarditeemaa kahdessa sarakkeessa](PluginUI-teemat.png)

Gallerian kuvat vasemmalta oikealle riveittäin. Studio Dark, Studio Light, Vintage, Digital, Laboratorio ja High Contrast. Original on pluginikohtainen.

## Valitse tehtävä

| Tilanne | Aloita tästä | Valmis kun |
|---|---|---|
| Uusi pieni syntikka, pelkät parametrit | Kohta 2, Ahto ja Pannu | Jokainen musiikillinen säädin löytyy ja toimii |
| Uusi oma paneeli tai vanha tärkeä editori | Kohta 3, Pöly | Alkuperäinen työtapa säilyy ja standardinäkymä toimii vaihtoehtona |
| Uusi yleissäädin | Kohta 4 ja esimerkkigalleria | Säädin toimii eri isännissä ja teemoissa ilman kopioita |
| Käyttäjä tilaa uuden ulkoasun vanhalle pluginille | Kohta 3, Tilattu uudistus | Uusi näkymä on Original ja pyydetyt asiat on kokeiltu |
| Olemassa oleva kokoelma | [Siirtymäsuunnitelma](PluginUI-migraatio.md) | Vanhojen projektien tila, soundi ja käyttöpolut säilyvät |

## 1. Kokeile ennen muuttamista

Windowsissa tarvitset Gitin, CMake 3.22:n tai uudemman sekä Visual Studio 2022:n C++-työkalut. Aja kirjaston juuresta PowerShellissä. Ensimmäinen määritys hakee JUCEn verkosta.

```powershell
cmake -S examples/ui -B build-ui -A x64
cmake --build build-ui --config Release --parallel
$gallery = Resolve-Path ./build-ui/UiGallery_artefacts/Release/UiGallery.exe
& $gallery.Path
```

Linuxissa (myös pilvessä työskentelevä koodiavustaja) sama galleria toimii virtuaalinäytöllä. Tarvitset JUCEn tavalliset Linux-paketit, Ninjan ja xvfb:n.

```sh
cmake -S examples/ui -B build-ui -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build-ui
gallery=$(find "$PWD/build-ui" -type f -name UiGallery -perm -u+x | head -1)
out=$(mktemp -d) && cd "$out"
xvfb-run -a -s "-screen 0 1920x1080x24" "$gallery" --test && ls "$out"
```

Jos JUCE on jo levyllä, lisää määritykseen `-DFETCHCONTENT_SOURCE_DIR_JUCE=/polku/juce`. Linux ei korvaa Windowsin VST3:n kokeilua: fontit, ikkunan koko ja isäntä ovat erilaiset.

Vaihtoehtoisesti lataa [UI Gallery -työnkulun](https://github.com/s2000591/kirjasto/actions/workflows/ui-gallery.yml) viimeisin onnistunut Attic-Workshop-UI-Gallery-paketti. Avaa UiGallery.exe. Galleria on hiljainen esimerkkisoitin. Vaihda Original-näkymässä Cutoffia ja varmista, että sama arvo näkyy standardinäkymässä. Gallerian asetukset ovat omassa Gallery-alikansiossaan.

| Valinta | Vaikutus |
|---|---|
| Default (teemavalikossa) | Seuraa yhteistä teemaa. Avaa muut ikkunat uudelleen nähdäksesi muutoksen. |
| Default (kokovalikossa) | Seuraa yhteistä kokoa. Koko ja teema ovat erillisiä valintoja. |
| Original | Käytä instrumentin omaa paneelia. Näkyy vain, jos plugini tarjoaa sen. |
| Studio Dark, Studio Light | Tummat ja vaaleat perusvärit |
| Vintage, Digital, Laboratorio | Lämpimät sävyt, tumma syaani tai vaalea mittalaitetyyli |
| High Contrast | Musta pohja, vaalea teksti ja keltainen korostus |
| 75–200 % | Valitsee pluginikohtaisen koon. Teemavalinta ei muutu. Jos ikkuna ei mahdu näytölle, kehys pienentää sen ja näyttää todellisen koon, esimerkiksi 87 %. Työkaluvihje kertoo valitun. |
| Set default | Tallenna valittu teema ja koko yhteiseksi oletukseksi ja siirrä tämä plugini seuraamaan sitä. Muissa plugineissa tehty paikallinen valinta säilyy. |

Ilman tallennettua oletusta oma paneeli aukeaa ensin, jos se on saatavilla. Muuten käytetään Studio Darkia. Jos yhteinen oletus on Original, peruseditori käyttää Studio Darkia. Käyttäjä voi valita oman teeman pluginikohtaisesti. Yksi paikallinen valinta koskee saman pluginin kaikkia instansseja. Viimeinen tallennettu valinta otetaan käyttöön seuraavassa avauksessa.

Ulkoasu on Windowsissa polussa `%APPDATA%/Attic Workshop/PluginUI`. Yhteinen tiedosto on default.xml ja paikallinen plugin-<tunnus>.xml. Sulje editorit ja siirrä tiedosto talteen palauttaaksesi alkuasetukset. Kirjoitusvirhe näkyy otsikossa UI save failed. Älä tallenna asetuksia audioprosessoriin, DAW-automaatioon tai soundipankkiin.

**Vanha kansio.** 31.12.2026 asti kansio oli `%APPDATA%/Vuohi/PluginUI`. Kun uutta tiedostoa ei ole, kehys lukee valinnan vanhasta. Uudet valinnat tallentuvat aina uuteen. Vanhaa kansiota ei muuteta eikä poisteta, joten aiempi pluginiversio toimii ennallaan. Kaksi eri versiolla käännettyä pluginia ei siis jaa samaa oletusta ennen kuin molemmat on päivitetty.

### Nimet ja tunnisteet

- Julkaisijan nimi on **Attic Workshop**. Käytä sitä uuden pluginin `COMPANY_NAME`-kohdassa.
- Asetustunnus (esimerkeissä `atticworkshop.omaplugin`) on pysyvä. Älä vaihda jo käytössä olevaa tunnusta, vaikka siinä lukisi vanha nimi (`vuohi.ahto`, `vuohi.pannu`, `vuohi.poly`): vaihto hukkaisi käyttäjän valinnat.
- `PLUGIN_MANUFACTURER_CODE` ja `PLUGIN_CODE` ovat osa pluginin tunnistetta. Vanhat projektit etsivät pluginia niillä, joten niitä ei vaihdeta nimen mukana.

## 2. Uuden peruseditorin lisääminen

1. Tarkista processorin createEditor, getParameters, getNumPrograms ja vanhojen projektien tila. Kirjaa alkuperäiset tunnisteet ja tee vertailutallennus.
2. Jos projekti käyttää jo alirepoa lib/kirjasto, käytä sitä. Päivitä se tarkkaan testattuun commitiin. Lisää `target_include_directories(OmaPlugin PRIVATE lib/kirjasto/include)` pluginin kohteelle ja mahdolliselle kuvatestikohteelle. Älä hae toista kirjastokopiota.
3. Ilman alirepoa käytä [Ahdon CMake-esimerkkiä](https://github.com/s2000591/ahto/blob/main/CMakeLists.txt). Pidä FetchContent-lukitus tarkassa SHA:ssa. Kehityskokeiluun voit käyttää `-DFETCHCONTENT_SOURCE_DIR_KIRJASTO=C:/dev/kirjasto`. Poista yliajo puhtaassa CI-testissä.
4. Muuta ainoastaan editorin luontia. Korvaa esimerkissä OmaProsessori omalla luokallasi ja atticworkshop.omaplugin pysyvällä yksilöllisellä tunnuksella. Älä käytä versionumeroa tai vaihdettavaa näyttönimeä avaimena.

```cpp
#include "ui/PluginSurface.h"

juce::AudioProcessorEditor* OmaProsessori::createEditor()
{
    return new kh::ui::PluginSurface(*this, "atticworkshop.omaplugin");
}
```

5. Tarkista näkyvät säätimet. RangedAudioParameter saa kiertosäätimen, AudioParameterChoice valikon ja totuusarvo kytkimen. Mittarit vaativat oman näytön. Vanhat pelkät AudioProcessorParameter-toteutukset eivät automaattisesti saa säädintä. Jos jokin oleellinen parametri jää pois, säilytä vanha editori ja toteuta yhteensopiva sidonta ensin.
6. Valitse kehyksen tekstien kieli ennen editorin luontia, jos plugini on suomenkielinen: `kh::ui::language() = kh::ui::Language::finnish;`. Oletus on englanti. Pidä yhden pluginin tekstit yhdellä kielellä.
7. Kokeile arvon kirjoitusta, kaksoisnapsautuksen oletusta, automaatiota, ohjelman vaihtamista ja tilan palautumista. Älä muuta parametrialuetta saadaksesi kauniimman numeron näyttöön.

## 3. Oman Original-paneelin säilyttäminen

Ota kuvakaappaukset lähtötilanteesta. Listaa ensin, miten soittaja tekee kolme tärkeintä tehtävää. Esimerkiksi Pölyssä pitää voida valita materiaali, vaihtaa ohjelmaa ja sekoittaa moottoreita. Tee jokaisesta testitapaus.

**Yksi editori, kaksi näkymää.** Erota vanhan AudioProcessorEditorin sisältö tavalliseksi juce::Component-luokaksi. Siirrä sen sisään asettelu, piirto, omat värit, säätimet ja niiden sidonnat. Aseta koko rakentajassa. Jätä isännän ikkunaa ja kokoa koskevat päätökset ulommalle PluginSurface-kehykselle. Älä kutsu createEditor-funktiota uudelleen sisältä tai tee sisäkkäistä host-editoria.

```cpp
juce::AudioProcessorEditor* OmaProsessori::createEditor()
{
    return new kh::ui::PluginSurface(*this, "atticworkshop.omaplugin",
        [this] { return std::make_unique<OmaPaneeli>(*this); });
}
```

- OmaPaneeli perii juce::Componentin ja antaa itselleen ensisijaisen koon setSize-kutsulla. Tehdas luo paneelin ensimmäisellä käytöllä. Paneeli säilyy ikkunan eliniän. Eri teemoilla on sama prosessori ja sama parametritila.
- Oma grafiikka, taustat, järjestys, syvyysvaikutelma, erikoisnäytöt ja soittotapa ovat sallittuja. Älä peitä luettavia arvoja koristeella. Merkitse selkeästi, kuvaako piirros ohjausarvoja vai mitattua ääntä.
- Pysäytä raskas päivitys piilotettaessa. Palauta tila suoraan prosessorista näytettäessä. Ajastin ja kutsujen kuuntelijat irrotetaan ennen kohteen tuhoamista. Jos omistat LookAndFeelin, kutsu setLookAndFeel(nullptr) purkajassa ennen sen tuhoamista.
- Standardinäkymä näyttää parametreja ja ohjelmavalinnan. Se ei toisinna omia pankkiselaimia, sekvenssereitä tai modulaatiomatriiseja. Jos erikoistoiminto on välttämätön kaikissa teemoissa, suunnittele sille yhteinen pysyvä alue ennen siirtoa. Jätä vanha toteutus käyttöön siihen asti.
- Originalilla voi olla omia värivaihtoehtoja, esimerkiksi Pumin teemat (`ui/Teemat.h`). Ne valitaan paneelin omasta valikosta, ja valinta tallennetaan pluginin omiin asetuksiin, ei presettiin. Kuusi standarditeemaa ovat kaikille plugineille yhteiset.
- Ota Originalin fontti mukaan binääriin, jos asettelu on tiukka. Järjestelmän oletusfontti on eri levyinen Windowsissa, Linuxissa ja macOS:ssä. Lisää fontin lisenssi repoon.
- Katso [Pölyn CloudPanel](https://github.com/s2000591/poly/blob/main/Plugin.cpp) ja [gallerian minimaalinen Original](../examples/ui/Gallery.cpp).

### Tilattu uudistus

Ohje säilyttää Original suojaa toimivaa näkymää vahingossa tehdyltä korvaamiselta. Se ei estä muutosta, jonka käyttäjä on itse pyytänyt. Silloin:

1. Näytä ehdotus ennen toteutusta, ellei käyttäjä ole jo päättänyt asettelua.
2. Tee uudesta näkymästä Original. Vanhaa ei tarvitse pitää rinnalla, ellei käyttäjä pyydä. Palautuspolku on edellinen julkaistu versio.
3. Tarkista, että jokaisella parametrilla on yhä säädin, ja vertaa ääntä bitilleen edelliseen versioon.
4. Merkitse uudet osat käyttäjän testausta varten, jos hän on pyytänyt sitä (NEW-merkit). Poista merkit vasta hänen luvallaan.

Esimerkki: [Kulmahiomakone 0.12.0](https://github.com/s2000591/kulmahiomkone/blob/main/docs/PALAUTE.md), kohta 3.

## 4. Mihin uusi koodi kuuluu?

| Kohde | Vastuu |
|---|---|
| [ThemeKit.h](../include/ui/ThemeKit.h) | Kuusi standarditeemaa, alueiden sävyt, kontrastin laskenta, vakaat teematunnukset ja yhteinen piirto |
| [ParameterPanel.h](../include/ui/ParameterPanel.h) | Säätimen valinta, parametrisidonta, asettelu |
| [PluginSurface.h](../include/ui/PluginSurface.h) | Näkymä, ohjelmat, zoomaus ja ulkoasun asetukset |
| [Texts.h](../include/ui/Texts.h) | Kehyksen omat tekstit suomeksi ja englanniksi |
| [Tooltip.h](../include/ui/Tooltip.h) | Työkaluvihjeiden yhteinen mittaus ja piirto |
| [Teemat.h](../include/ui/Teemat.h) | Pumin 17 päätetyylistä teemaa. Original-näkymän värivaihtoehtoja, eivät standarditeemoja. Tallenna teeman nimi, sillä lista voi kasvaa. |
| [EffectTrace.h](../include/EffectTrace.h), [Inspection.h](../include/Inspection.h) | Äänen siirto näytölle ilman lukkoja ja spektrin laskenta. Ei JUCEa. |
| [EffectView.h](../include/ui/EffectView.h) | Efektien spektri, historia ja stereokuva. Katso nämä ennen uuden näytön tekemistä. |
| [EfektiPaneeli.h](../include/ui/EfektiPaneeli.h) | Aiempi valmis syntikoiden efektipaneeli. Säilytä sen ominaisuudet ja asetusmuoto. |
| Pluginin oma Source tai Plugin.cpp | Äänimallin merkitys, soittokohtainen vuorovaikutus ja Original |
| [Gallery.cpp](../examples/ui/Gallery.cpp) | Toistettava esimerkki ja automaattinen savutesti ilman DAWia |

### Värit ja luettavuus

- Teksti, arvo ja korostus: kontrasti vähintään **4,5:1** omaa pohjaansa vasten. Säätimen reuna ja muu tarpeellinen grafiikka: vähintään **3:1**. Laske `kh::ui::contrast (väri, pohja)` -funktiolla. Galleria tarkistaa standarditeemat, Original kuuluu pluginin omaan testiin.
- Pieni plugini käyttää yhtä korostusväriä. Kun säätimiä on paljon, erota alueet teeman sävyillä: `skin.colour (Area::source)`, `filter`, `output` ja `modulation`. Näin esimerkiksi suodin löytyy myös standarditeemoissa.
- Älä kerro asiaa pelkällä värillä. Alueella on aina myös otsikko, ja kytkimen tila näkyy merkistä tai tekstistä.
- Kaksisuuntaisen säätimen kaari alkaa nollasta. `KitLook` tekee tämän itse, oma LookAndFeel ei.

### Näytöt ja mittarit

- Laske kuva samasta funktiosta, jota ääni käyttää. Älä kopioi taulukoita tai kaavoja käyttöliittymään: kopio jää jälkeen.
- Yksi ajastin riittää (noin 30 kertaa sekunnissa). Piirrä näyttö uudelleen vain, kun jokin sen arvoista on muuttunut, äläkä päivitä piilossa olevaa.
- Merkitse, näyttääkö kuva mitattua ääntä vai asetuksista laskettua mallia.

Kun sama osa tarvitaan toisen kerran, vertaa ensin molempien toimintaa. Erota yleinen toiminta teemaväreistä ja piirrosta. Lisää se kirjastoon ilman riippuvuutta yksittäisestä prosessorista. Käytä yhteisiä värirooleja. Uuden teeman tunnus on pysyvä. Lisää se taulukon loppuun, päivitä galleriatestin ja työnkulun odottama määrä sekä tämä ohje.

Sidonta omistaa parametrikuuntelun elinkaaren. Käytä JUCE-attachmentia aina kun mahdollista. Luo säätimet ennen sidontoja ja tuhoa sidonnat ensin. Älä lähetä arvoa takaisin isäntään pelkän piirron tai teeman vaihdon vuoksi. Äänen visualisointia varten siirrä tarvittavat näytteet rajatulla puskurilla tai atomisella mittarilla. Piirrä käyttöliittymäsäikeessä.

## 5. Hyväksyminen ja luovutus

Käynnistä automaattinen testi tyhjässä tuloskansiossa. Se kirjoittaa kuuden teeman PNG-tiedostot nykyiseen hakemistoon.

```powershell
$gallery = (Resolve-Path ./build-ui/UiGallery_artefacts/Release/UiGallery.exe).Path
$out = New-Item -ItemType Directory -Path ("ui-check-" + [guid]::NewGuid())
$job = Start-Process -FilePath $gallery -WorkingDirectory $out.FullName -ArgumentList '--test' -PassThru -Wait
if ($job.ExitCode -ne 0 -or (Get-ChildItem $out.FullName -Filter *.png).Count -ne 6) { throw 'UI-testi epäonnistui' }
```

Galleria tarkistaa teemojen kontrastit, kytkimen reunan, näkymien vaihdon, kuvien luonnin, säätimien määrän, ohjelmavalikon seurannan, koon ja teeman periytymisen erikseen, vanhat asetustiedostot ja kansion, todellisen koon näyttämisen, paneelin oman otsikkorivin, tekstien kielen, toistuvan avaamisen ja yhden parametrin säilymisen. Epäonnistunut kohta kirjoitetaan tiedostoon virhe.txt. Kuvat eivät yksin todista luettavuutta tai toimivaa DAW-automaatiota.

Oman paneelin testiin kuuluu lisäksi, että jokaisella parametrilla on säädin, osat pysyvät vanhempansa rajojen sisällä ja vetäminen liikuttaa oikeaa parametria. Valmis malli on [Kulmahiomakoneen testaaUi](https://github.com/s2000591/kulmahiomkone/blob/main/tests/RenderTest.cpp).

- [ ] Käännä käyttöliittymätön DSP-testi, VST3 ja Standalone. Tarkista myös aiemmat yhteiskäyttäjät.
- [ ] Avaa vanha projekti, vertaa presetin parametreja ja ääntä. Tallenna erikseen ja avaa uudestaan.
- [ ] Vaihda teemoja toiston aikana. Tarkista, ettei DAW tallenna uusia säätöjä. Kokeile automaatiota molempiin suuntiin.
- [ ] Kokeile 75, 100, 125 ja 200 %, pientä näyttöä, eri DPI-näyttöjä ja kahta instanssia. Tarkista tekstit, vieritys, kohdistus ja hiiren osumakohdat.
- [ ] Tarkista Originalin tärkeimmät työtavat. Kokeile editorin sulkemista ja avaamista sekä pluginin poistamista toistuvasti.
- [ ] Kirjaa commitit, testit, käsin tarkistamatta jääneet kohdat ja palautuspolku. Palautuksessa palauta aiempi UI-toteutus sekä sen kirjastolukitus yhdessä. Älä muuta tilaformaattia.
- [ ] Päivitä pluginin README, yhteinen siirtotaulukko ja molemmat tekijäohjeet. Tee kuvavertailu ennen seuraavaa migraatiota.

## Kun säätimet riippuvat algoritmista

Valitse tämä polku, jos perusruudukko näyttäisi samalla kertaa myös muiden algoritmien tai sivujen parametrit. Tavalliselle pienelle pluginille riittää edelleen perusruudukko. Jos vain Original tarvitsee oman paneelin, käytä yllä kuvattua tehdasta.

1. Peri paneeli luokasta `kh::ui::ThemedPanel`. Aseta koko konstruktorissa ja luo sidonnat vain kerran. Paneeli vastaa myös ohjelmavalinnasta, jos tuotteessa on ohjelmia.
2. Anna valmiin paneelin omistus kuorelle viidentenä argumenttina. Esimerkiksi `PluginSurface(p, "effects.kaiku", {}, appearanceFolder(), std::make_unique<MacroPanel>(p))` nimiavaruudessa kh::ui. Jätä Original-tehdas tyhjäksi. Kuori ohittaa yleiset ohjelmavalinnat ja parametriruudukon sidonnat.
3. Jos paneeli on korkea tai siinä on jo otsikkorivi, varaa kehyksen valinnoille paikka siltä: `juce::Rectangle<int> frameSlot() const override`, vähintään 330 × 28 pikseliä paneelin koordinaateissa. Muuten kehys lisää 56 pikselin rivin paneelin yläpuolelle. Full HD -näytöllä ja 125 %:n skaalauksella yli noin 710 pikselin korkuinen ikkuna pienenee.
4. Toteuta `void applySkin(const kh::ui::Skin* s) override`. Nollaosoitin palauttaa tuotteen oman ilmeen. Muuten käytä paletin taustaa, tekstejä, korostusta ja säätimien värejä. Päivitä myös jo näkyvät otsikot, arvot ja mittarit. Kutsu voi toistua esimerkiksi zoomattaessa.
5. Älä rakenna säätimiä uudelleen värin vaihtuessa. Pidä painikkeet, sivu, A/B-tila ja automaatio ennallaan. Irrota oma LookAndFeel ennen sen tuhoamista.
6. Tarkista [Gallery.cpp](../examples/ui/Gallery.cpp) ja kokeile myös tuotteen omaa editoria. Tässä tilassa parameterCount() palauttaa nollan, koska se laskee vain yleisen ruudukon säätimet. Tarkista oikeiden säätimien määrä ja arvot erikseen.

## Testattu 31.12.2026

- [Windows-galleria](https://github.com/s2000591/kirjasto/actions/runs/53008554528) versiolla 7f18a61: kaikki yllä luetellut kohdat läpi. Sama testi läpäistiin Linuxissa.
- Ahto, Pannu ja Pöly kääntyvät tällä kehyksellä muuttamatta (Linux, VST3 ja Standalone).
- Effectsin molemmat kuvakokeet läpäistiin tällä kehyksellä Linuxissa: 187 kuvaa.
- Vanhasta `Vuohi/PluginUI`-kansiosta luettu teema ja koko säilyivät, ja uusi valinta tallentui uuteen kansioon vanhaa muuttamatta (Linux).

**Kokeilematta:** toiminta DAWissa, ikkunan koko useammalla näytöllä ja vanhan kansion lukeminen oikeassa Windows-asennuksessa. Isäntäsovelluksen ikkunan koon ja automaation tarkistus kuuluu jokaisen tuotteen omaan käsikokeeseen.


## Ohjelmaselain omaan paneeliin

[ProgramBrowser.h](../include/ui/ProgramBrowser.h) tarvitsee vain juce_gui_basics-moduulin.
Luo kh::ui::ProgramBrowser editorin jäsenenä ja lisää se lapsikomponentiksi (suositus vähintään 700 × 320).
Käytä yksilöllistä, pysyvää kokonaislukua ohjelmatunnisteena. Pankki, näytettävä koodi, ryhmä ja useampi yhteinen äänityyppi ovat erillisiä kenttiä.

```cpp
browser.setPrograms({{12, "Aamu", "Factory", "A01", "Soft", {"Strings","Pad"}, false}});
browser.onLoad = [this](int id){ processor.setCurrentProgram(id); };
browser.onClose = [this]{ browser.setVisible(false); };
browser.setCurrent(processor.getCurrentProgram());
```

Kutsu setCurrent myös DAW:n vaihtaessa ohjelmaa viestisäikeellä. Se ei laukaise onLoadia.
Kytke onFavourite(int id, bool enabled) omiin asetuksiin ja anna tallennettu arvo viimeisenä kenttänä.
step(±1) ja shuffle() toimivat suodatetussa listassa, clearFilters(true) näyttää kaikki suosikit.
Soitin hoitaa kuuntelun ja projektitilan. Selain ei käsittele MIDIä eikä tiedostoja.
[Kohdennettu testi](../tests/ProgramBrowser.cpp) käännetään JUCE 8:n GUI-sovelluksena omalla main-funktiolla ja include-hakupolulla.
