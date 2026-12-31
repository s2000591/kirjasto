# Pluginien UI-siirtymä

Tässä on työjärjestys, ei luettelo valmiiksi siirretyistä plugineista. Lue ensin [tekijän käsikirja](PluginUI.md). Kokeile seuraavaa perhettä vasta, kun pilottien käyttöliittymät on kokeiltu DAWissa. Loimi on erillinen sovellus.

## Ensimmäinen kierros

| Repo | Polku | Säilytettävä ominaisuus | Käsikoe |
|---|---|---|---|
| [Ahto](https://github.com/s2000591/ahto) 0.2.0 | Perus, 6 parametria | Vanha 5 arvon tila täydentyy Fractures-oletuksella | Vertaa vanhaa tilaa ja kokeile jääkentän painetta sekä oletuspalautusta |
| [Pannu](https://github.com/s2000591/pannu) 0.3.0 | Perus, 9 parametria | Kahdeksan arvon vanha tila ja Maze | Tarkista vanha ja uusi putkisto, vaihda teemaa kesken säädön |
| [Pöly](https://github.com/s2000591/poly) 0.3.0 | Original ja Standard, 13 parametria | Ohjelmat, materiaalijärjestys, 32 tavun vanha tila | Vaihda ohjelma molemmissa näkymissä. Tarkista Cloud, Turbulence ja materiaalit. |

Gallerian [Windows-ajo](https://github.com/s2000591/kirjasto/actions/runs/52993509042) testasi kuusi teemaa ja alkuperäisen tilan palautumisen. Pilottien käyttö DAWissa on erillinen tarkistus. Älä siirrä alempia ryhmiä automaattisesti pelkän gallerian perusteella.

## Seuraavat vaiheet

1. **Effects.** Vertaa Source/Common/FxEditor- ja Source/Fx/FxEditor-toteutusten säätöjä, sidontoja, mittareita ja presettilogiikkaa ennen yhdistämistä. Molemmissa on FxLook, mutta samannimisyys ei takaa yhteistä sopimusta. Aloita yhdestä edustajasta kummastakin ryhmästä. Käsittele miksaustyökalujen omat editorit erikseen. Säilytä kompressoreissa vaimennusmittarit, siirtokäyrät ja mahdolliset vertailutilat.
2. **Newstuff ja pienet syntikat.** Tarkista, mitä SynthEditor jo hoitaa koko perheelle. Muuta yhteistä tehdasta ensin yhden tuotteen koontivalinnalla. Tarkista pisimmät parametrinimet ja eniten säätimiä sisältävä instrumentti.
3. **Yksilölliset syntikat.** Juniperin paneelit ja esiasetusten selaus, SID:n nykyinen teemajärjestelmä ja taulukot, Avaruusradion viritysnäkymä ja opas sekä Miaun omat säätimet käsitellään yksi kerrallaan. Tallenna lähtökuvat ja kysy suunnittelupäätös, jos toiminto pitäisi poistaa. Original säilyy ensisijaisena ilman käyttäjän muuta valintaa.
4. **Muut repot.** Tee inventaario aina aktiivisesta kehityshaarasta. Etsi createEditor, GenericAudioProcessorEditor, LookAndFeel, APVTS, piirtoajastimet, ohjelmat, tiedostopudotus, skaalaus ja editorikohtaiset asetukset. Pelkkä DSP-moottori ei tarvitse JUCE-riippuvuutta.

## Siirtokortti seuraavalle tekijälle

Kopioi tämä osio seuraavan pluginin omaan kehitysdokumenttiin. Täytä puuttuvat kohdat ennen päähaaraan yhdistämistä.

- Tuote, repo, haara, lähtöcommit ja UI-kirjaston lukitus
- Käyttäjän kolme tärkeintä toimintoa ja lähtökuvat
- Taso ja syy valintaan. Oletusnäkymä, ohjelmat ja omat erikoistoiminnot
- Parametrimäärä, tunnisteet, järjestys, oletukset, automaatio ja vanha testitila
- Mitä jää pluginiin, mitä jaetaan ja miten edelliseen versioon palataan
- Galleria, käännökset, käsikokeet, vertailukuvat ja jäljellä olevat riskit
- Päivitetyt README, AGENTS.md ja CLAUDE.md sekä testitulosten linkit

Ohjeen lyhyt aloitus uuden pluginin AGENTS.md- ja CLAUDE.md-tiedostoihin:

> Lue [yhteinen UI-sopimus](https://github.com/s2000591/kirjasto/blob/main/docs/PluginUI.md) sekä tämän projektin käyttämän kirjasto-commitin ohje. Tarkista nykyinen käyttöliittymä ja ohjelmat. Säilytä Original ja käytä yhteisiä osia. Älä muuta ääntä, parametritunnisteita, järjestystä tai tallennusmuotoa ulkoasun takia. Kirjaa testit ja avoimet kohdat. Pidä molemmat ohjetiedostot samoina.
