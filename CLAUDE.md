# Kirjasto · kehitysohje

Tämä tiedosto koskee kaikkia ihmisiä ja koodiavustajia. AGENTS.md ja CLAUDE.md ovat samat. Muuta aina molemmat. Rajaa muutokset käsillä olevaan tehtävään.

## Ennen pluginin käyttöliittymän muuttamista

1. Lue [PluginUI.md](docs/PluginUI.md) ja [siirtymäsuunnitelma](docs/PluginUI-migraatio.md). Tarkista pluginin omat ohjeet, CMake, createEditor, ohjelmat, aikaisemmat kuvat ja parametrit.
2. Selvitä, onko kyseessä ensimmäinen yleisnäkymä, räätälöity käyttöliittymä vai oma instrumenttipaneeli. Säilytä toimiva Original. Älä korvaa vanhaa erikoisnäkymää perusruudukolla. Jos käyttäjä on tilannut uuden ulkoasun, siitä tulee Original ([Tilattu uudistus](docs/PluginUI.md#tilattu-uudistus)).
3. Etsi vastaava toiminto ensin include/ui:sta ja kuluttajista. Yleinen ratkaisu kuuluu tänne, pluginikohtainen grafiikka ja vuorovaikutus kuluttajan repoon. Pidä DSP-otsakkeet ilman JUCEa. Älä kopioi kirjaston lähdekoodia kuluttajaan.
4. Ulkoasumuutoksessa säilytä parametri-ID:t, järjestys, alueet, oletukset, automaatio, presetit, ohjelmanumerot, tilaformaatti, pluginin tunnisteet ja ääni. Älä aja UI:ta, tiedostokäsittelyä tai asetusten hakua audioketjussa.
5. Lisää muutokselle galleriatapaus tai kohdennettu testi. Tarkista vanhat käyttäjät ja Windowsin VST3 sekä Standalone, jos käytössä. Galleria toimii myös Linuxissa (PluginUI.md, kohta 1), mutta ei korvaa Windows-koetta. Kirjaa testit ja avoimet rajat. Päivitä vasta testatun kirjaston tarkka commit kuluttajaan.
6. Päivitä aina samaan muutokseen tätä koskeva yhteinen dokumentaatio ja tarvittaessa molemmat ohjetiedostot. Pidä projektikohtaiset ohjeet lyhyinä linkkeinä tähän sopimukseen.

## Ennen laskennan muuttamista

Mittaa kuorma ennen ja jälkeen ja vertaa ääntä ([Kuorma.md](docs/Kuorma.md)). Säästötilan lisäämisessä noudata [laatutilojen ohjetta](docs/Laatutilat.md): renderöinti on aina täyttä laatua, ja tarkoituksella karkea soundi jätetään rauhaan.

## Nimet

Julkaisija on Attic Workshop. Vaihda näkyvä nimi, mutta älä koskaan jo käytössä olevaa asetustunnusta, valmistajakoodia tai pluginikoodia. Kysy käyttäjältä ennen uuden tuote- tai julkaisijanimen keksimistä.

Muiden kuin UI-tehtävien lähtökohta on README.md sekä kyseisen DSP-otsakkeen dokumentaatio ja testit.
