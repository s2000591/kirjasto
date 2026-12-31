# Kirjasto · kehitysohje

Tämä tiedosto koskee kaikkia ihmisiä ja koodiavustajia. Sama ohje on CLAUDE.md:ssä. Pidä ne samoina. Rajaa muutokset käsillä olevaan tehtävään.

## Ennen pluginin käyttöliittymän muuttamista

1. Lue [PluginUI.md](docs/PluginUI.md) ja [siirtymäsuunnitelma](docs/PluginUI-migraatio.md). Tarkista pluginin omat ohjeet, CMake, createEditor, ohjelmat, aikaisemmat kuvat ja parametrit.
2. Selvitä, onko kyseessä ensimmäinen yleisnäkymä, räätälöity käyttöliittymä vai oma instrumenttipaneeli. Säilytä toimiva Original. Älä korvaa vanhaa erikoisnäkymää perusruudukolla.
3. Etsi vastaava toiminto ensin include/ui:sta ja kuluttajista. Yleinen ratkaisu kuuluu tänne, pluginikohtainen grafiikka ja vuorovaikutus kuluttajan repoon. Pidä DSP-otsakkeet ilman JUCEa. Älä kopioi kirjaston lähdekoodia kuluttajaan.
4. Ulkoasumuutoksessa säilytä parametri-ID:t, järjestys, alueet, oletukset, automaatio, presetit, ohjelmanumerot, tilaformaatti, pluginin tunnisteet ja ääni. Älä aja UI:ta, tiedostokäsittelyä tai asetusten hakua audioketjussa.
5. Lisää muutokselle galleriatapaus tai kohdennettu testi. Tarkista vanhat käyttäjät ja Windowsin VST3 sekä Standalone, jos käytössä. Kirjaa testit ja avoimet rajat. Päivitä vasta testatun kirjaston tarkka commit kuluttajaan.
6. Päivitä aina samaan muutokseen tätä koskeva yhteinen dokumentaatio ja tarvittaessa molemmat ohjetiedostot. Pidä projektikohtaiset ohjeet lyhyinä linkkeinä tähän sopimukseen.

Muiden kuin UI-tehtävien lähtökohta on README.md sekä kyseisen DSP-otsakkeen dokumentaatio ja testit.
