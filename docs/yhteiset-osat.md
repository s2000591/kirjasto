# Yhteisten osien katselmus 28.12.2026

Kohteena ovat oletushaarojen README- ja CMake-tiedostot sekä alla nimetyt
lähdekoodiotokset. SID:n osalta tarkastin haaran koe/sid-x (0.11.1).
Tämä on riippuvuuksien ja uudelleenkäytön kartoitus. En verrannut
äänimoottoreita näyte näytteeltä. Pelkkä nimi CMake-tiedostossa ei kerro
käytössä olevaa kirjastoversiota.

## Mitä irrotetaan ensin

1. **Ajoitus ja nuottien muokkaus.** Pumin Source/SeqView.cpp piirtää
   askelten korostukset, todennäköisyydet ja rollit. SID:n Source/Engine.h
   ajaa 50 Hz:n taulukoita ja Patternia. Pimputin tarvitsee myös polyfoniaa.
   Yhteinen Clip sopii nuoteille. Pumin askelpakkaus, SID:n komennot ja
   Työpajan tiedostomuoto säilyvät sovittimien takana. Testaa erikseen
   nuotin loppu samalla hetkellä kuin seuraava alku, kesken alkava toisto
   ja eri pituiset raidat. Pumin rollin voimakkuuskäyrä vaatii oman sovituksen.
2. **JUCE:n MIDI-lohkon käsittely.** Ahto, Muuntamo, Siilo, Reaktori,
   Pöly (poly), Luotain, Pannu, Linja ja Rata toistavat Plugin.cpp:ssä
   tapahtumien läpikäyntiä ja stereoulostulon käsittelyä.
   Kokeile ensin Ahdossa ja Radassa renderöintikutsua kahden MIDI-tapahtuman
   välille. Vertaa lohkoja 1, 64 ja 511 sekä samanaikaisia note-off/on-pareja.
   Pidä tilan luku paikallisena. Esimerkiksi Ahto lukee myös 20 tavun tilan.
3. **Pluginin runko.** Kellon ja Kielen Source/PluginProcessor.cpp toistavat
   stereoväylän, APVTS:n ja prepareToPlay-kutsut. Juniper on vertailukohde.
   Erota pienet apufunktiot ja CMake-asetukset omaan valinnaiseen JUCE-osaan.
   Tarkista parametrien tunnukset ja järjestys vanhalla projektilla.

## Muut ryhmät

- Avaruusradio, kulmahiomkone, 303, miau, wc, spektri, pikkufm,
  mehilaispesa, taikina, effects ja newstuff viittaavat jo kirjastoon
  CMake-tiedostossa kuten pum, kello, kieli, juniper ja sid.
  Filtteri on kirjaston edeltäjä. Tarkista alirepon versio ennen siirtoja.
- Endless, pll, peltikatto, radio, broken_maths, suo ja jousi ovat
  erillisiä toteutuksia. Yhteinen offline-testirajapinta olisi pieni
  ensimmäinen muutos. Säilytä soittimien resonanssit, suojaus, satunnaisuus
  ja äänten jako paikallisina.
- Sightread ohjaa Pimputtimeen. Sateesta (sade) ei löytynyt oletushaaran
  juuresta README.md- tai CMakeLists.txt-tiedostoa, joten sen sisältö jää avoimeksi.

Pidä C++17-otsakkeet käyttöliittymästä riippumattomina. Kokeile yhteistä
editoria erillisessä ohjelmassa ennen tuotantoprojektin muuttamista.
