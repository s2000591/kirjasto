# Vuohi Plugin UI · tekijän käsikirja

Tämä ohje koskee JUCE-soittimia ja -efektejä. Käytä sitä, olitpa ihminen, Claude, GPT tai muu työkalua käyttävä tekijä. Kirjaston julkinen sisällytys on `#include "ui/PluginSurface.h"`. Esimerkit käyttävät JUCE 8.0.6:ta. DSP-käännös ei sisällä UI-otsakkeita.

**Tavoite** on saada pienelle soittimelle heti käyttökelpoinen editori sekä säilyttää ison instrumentin oma työtapa ja visuaalinen identiteetti. Pluginin koko tai valmistaja ei ratkaise, mikä toimii. Esimerkiksi sekvensserin, XY-pinnan tai monipistekäyrän toimintaa ei voi välittää pelkillä nupeilla.

![Windows-gallerian kuusi standarditeemaa kahdessa sarakkeessa](PluginUI-teemat.png)

Gallerian kuvat vasemmalta oikealle riveittäin. Studio Dark, Studio Light, Vintage, Digital, Laboratorio ja High Contrast. Original on pluginikohtainen.

## Valitse tehtävä

| Tilanne | Aloita tästä | Valmis kun |
|---|---|---|
| Uusi pieni syntikka, pelkät parametrit | Kohta 2, Ahto ja Pannu | Jokainen musiikillinen säädin löytyy ja toimii |
| Uusi oma paneeli tai vanha tärkeä editori | Kohta 3, Pöly | Alkuperäinen työtapa säilyy ja standardinäkymä toimii vaihtoehtona |
| Uusi yleissäädin | Kohta 4 ja esimerkkigalleria | Säädin toimii eri isännissä ja teemoissa ilman kopioita |
| Olemassa oleva kokoelma | [Siirtymäsuunnitelma](PluginUI-migraatio.md) | Vanhojen projektien tila, soundi ja käyttöpolut säilyvät |

## 1. Kokeile ennen muuttamista

Windowsissa tarvitset Gitin, CMake 3.22:n tai uudemman sekä Visual Studio 2022:n C++-työkalut. Aja kirjaston juuresta PowerShellissä. Ensimmäinen määritys hakee JUCEn verkosta.

```powershell
cmake -S examples/ui -B build-ui -A x64
cmake --build build-ui --config Release --parallel
$gallery = Resolve-Path ./build-ui/UiGallery_artefacts/Release/UiGallery.exe
& $gallery.Path
```

Vaihtoehtoisesti lataa [UI Gallery -työnkulun](https://github.com/s2000591/kirjasto/actions/workflows/ui-gallery.yml) viimeisin onnistunut Vuohi-UI-Gallery-paketti. Avaa UiGallery.exe. Galleria on hiljainen esimerkkisoitin. Vaihda Original-näkymässä Cutoffia ja varmista, että sama arvo näkyy standardinäkymässä. Gallerian asetukset ovat omassa Gallery-alikansiossaan.

| Valinta | Vaikutus |
|---|---|
| Default | Käytä yhteistä teemaa ja zoomausta. Avaa muut ikkunat uudelleen nähdäksesi muutoksen. |
| Original | Käytä instrumentin omaa paneelia. Näkyy vain, jos plugini tarjoaa sen. |
| Studio Dark, Studio Light | Tummat ja vaaleat perusvärit |
| Vintage, Digital, Laboratorio | Lämpimät sävyt, tumma syaani tai vaalea mittalaitetyyli |
| High Contrast | Musta pohja, vaalea teksti ja keltainen korostus |
| 75–200 % | Valitsee pluginikohtaisen koon ja kiinnittää nykyisen teeman. Kehys rajoittaa mittakaavaa tarvittaessa ensisijaisen näytön työalueelle. |
| Set default | Tallenna valittu teema ja koko yhteiseksi oletukseksi ja siirrä tämä plugini seuraamaan sitä. Muissa plugineissa tehty paikallinen valinta säilyy. |

Ilman tallennettua oletusta oma paneeli aukeaa ensin, jos se on saatavilla. Muuten käytetään Studio Darkia. Jos yhteinen oletus on Original, peruseditori käyttää Studio Darkia. Käyttäjä voi valita oman teeman pluginikohtaisesti. Yksi paikallinen valinta koskee saman pluginin kaikkia instansseja. Viimeinen tallennettu valinta otetaan käyttöön seuraavassa avauksessa.

Ulkoasu on Windowsissa polussa `%APPDATA%/Vuohi/PluginUI`. Yhteinen tiedosto on default.xml ja paikallinen plugin-<tunnus>.xml. Sulje editorit ja siirrä tiedosto talteen palauttaaksesi alkuasetukset. Kirjoitusvirhe näkyy otsikossa UI save failed. Älä tallenna asetuksia audioprosessoriin, DAW-automaatioon tai soundipankkiin.

## 2. Uuden peruseditorin lisääminen

1. Tarkista processorin createEditor, getParameters, getNumPrograms ja vanhojen projektien tila. Kirjaa alkuperäiset tunnisteet ja tee vertailutallennus.
2. Jos projekti käyttää jo alirepoa lib/kirjasto, käytä sitä. Päivitä se tarkkaan testattuun commitiin. Lisää `target_include_directories(OmaPlugin PRIVATE lib/kirjasto/include)` pluginin kohteelle ja mahdolliselle kuvatestikohteelle. Älä hae toista kirjastokopiota.
3. Ilman alirepoa käytä [Ahdon CMake-esimerkkiä](https://github.com/s2000591/ahto/blob/main/CMakeLists.txt). Pidä FetchContent-lukitus tarkassa SHA:ssa. Kehityskokeiluun voit käyttää `-DFETCHCONTENT_SOURCE_DIR_KIRJASTO=C:/dev/kirjasto`. Poista yliajo puhtaassa CI-testissä.
4. Muuta ainoastaan editorin luontia. Korvaa esimerkissä OmaProsessori omalla luokallasi ja vuohi.omaplugin pysyvällä yksilöllisellä tunnuksella. Älä käytä versionumeroa tai vaihdettavaa näyttönimeä avaimena.

```cpp
#include "ui/PluginSurface.h"

juce::AudioProcessorEditor* OmaProsessori::createEditor()
{
    return new kh::ui::PluginSurface(*this, "vuohi.omaplugin");
}
```

5. Tarkista näkyvät säätimet. RangedAudioParameter saa kiertosäätimen, AudioParameterChoice valikon ja totuusarvo kytkimen. Mittarit vaativat oman näytön. Vanhat pelkät AudioProcessorParameter-toteutukset eivät automaattisesti saa säädintä. Jos jokin oleellinen parametri jää pois, säilytä vanha editori ja toteuta yhteensopiva sidonta ensin.
6. Kokeile arvon kirjoitusta, kaksoisnapsautuksen oletusta, automaatiota, ohjelman vaihtamista ja tilan palautumista. Älä muuta parametrialuetta saadaksesi kauniimman numeron näyttöön.

## 3. Oman Original-paneelin säilyttäminen

Ota kuvakaappaukset lähtötilanteesta. Listaa ensin, miten soittaja tekee kolme tärkeintä tehtävää. Esimerkiksi Pölyssä pitää voida valita materiaali, vaihtaa ohjelmaa ja sekoittaa moottoreita. Tee jokaisesta testitapaus.

**Yksi editori, kaksi näkymää.** Erota vanhan AudioProcessorEditorin sisältö tavalliseksi juce::Component-luokaksi. Siirrä sen sisään asettelu, piirto, omat värit, säätimet ja niiden sidonnat. Aseta koko rakentajassa. Jätä isännän ikkunaa ja kokoa koskevat päätökset ulommalle PluginSurface-kehykselle. Älä kutsu createEditor-funktiota uudelleen sisältä tai tee sisäkkäistä host-editoria.

```cpp
juce::AudioProcessorEditor* OmaProsessori::createEditor()
{
    return new kh::ui::PluginSurface(*this, "vuohi.omaplugin",
        [this] { return std::make_unique<OmaPaneeli>(*this); });
}
```

- OmaPaneeli perii juce::Componentin ja antaa itselleen ensisijaisen koon setSize-kutsulla. Tehdas luo paneelin ensimmäisellä käytöllä. Paneeli säilyy ikkunan eliniän. Eri teemoilla on sama prosessori ja sama parametritila.
- Oma grafiikka, taustat, järjestys, syvyysvaikutelma, erikoisnäytöt ja soittotapa ovat sallittuja. Älä peitä luettavia arvoja koristeella. Merkitse selkeästi, kuvaako piirros ohjausarvoja vai mitattua ääntä.
- Pysäytä raskas päivitys piilotettaessa. Palauta tila suoraan prosessorista näytettäessä. Ajastin ja kutsujen kuuntelijat irrotetaan ennen kohteen tuhoamista. Jos omistat LookAndFeelin, kutsu setLookAndFeel(nullptr) purkajassa ennen sen tuhoamista.
- Standardinäkymä näyttää parametreja ja ohjelmavalinnan. Se ei toisinna omia pankkiselaimia, sekvenssereitä tai modulaatiomatriiseja. Jos erikoistoiminto on välttämätön kaikissa teemoissa, suunnittele sille yhteinen pysyvä alue ennen siirtoa. Jätä vanha toteutus käyttöön siihen asti.
- Katso [Pölyn CloudPanel](https://github.com/s2000591/poly/blob/main/Plugin.cpp) ja [gallerian minimaalinen Original](../examples/ui/Gallery.cpp).

## 4. Mihin uusi koodi kuuluu?

| Kohde | Vastuu |
|---|---|
| [ThemeKit.h](../include/ui/ThemeKit.h) | Värien roolit, vakaat teematunnukset ja yhteinen piirto |
| [ParameterPanel.h](../include/ui/ParameterPanel.h) | Säätimen valinta, parametrisidonta, asettelu |
| [PluginSurface.h](../include/ui/PluginSurface.h) | Näkymä, ohjelmat, zoomaus ja ulkoasun asetukset |
| [Tooltip.h](../include/ui/Tooltip.h) | Työkaluvihjeiden yhteinen mittaus ja piirto |
| include/ui/EfektiPaneeli.h | Aiempi valmis syntikoiden efektipaneeli. Säilytä sen ominaisuudet ja asetusmuoto. |
| Pluginin oma Source tai Plugin.cpp | Äänimallin merkitys, soittokohtainen vuorovaikutus ja Original |
| [Gallery.cpp](../examples/ui/Gallery.cpp) | Toistettava esimerkki ja automaattinen savutesti ilman DAWia |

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

Galleria tarkistaa näkymien vaihdon, kuvien luonnin, säätimien määrän, asetusten periytymisen, paikallisen valinnan palautumisen ja yhden parametrin säilymisen. Kuvat eivät yksin todista luettavuutta tai toimivaa DAW-automaatiota.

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
3. Toteuta `void applySkin(const kh::ui::Skin* s) override`. Nollaosoitin palauttaa tuotteen oman ilmeen. Muuten käytä paletin taustaa, tekstejä, korostusta ja säätimien värejä. Päivitä myös jo näkyvät otsikot, arvot ja mittarit. Kutsu voi toistua esimerkiksi zoomattaessa.
4. Älä rakenna säätimiä uudelleen värin vaihtuessa. Pidä painikkeet, sivu, A/B-tila ja automaatio ennallaan. Irrota oma LookAndFeel ennen sen tuhoamista.
5. Tarkista [Gallery.cpp](../examples/ui/Gallery.cpp) ja kokeile myös tuotteen omaa editoria. Tässä tilassa parameterCount() palauttaa nollan, koska se laskee vain yleisen ruudukon säätimet. Tarkista oikeiden säätimien määrä ja arvot erikseen.

[Windows-gallerian testi](https://github.com/s2000591/kirjasto/actions/runs/52995378069) läpäistiin kirjastoversiolla 1dc0df3. Isäntäsovelluksen ikkunan koon ja automaation tarkistus kuuluu jokaisen tuotteen omaan käsikokeeseen.
