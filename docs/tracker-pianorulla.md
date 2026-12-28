# Tracker ja pianorulla

SID-X käyttää JUCEa ja Pimputtimen Työpaja Qt:ta. Molemmissa on rivejä, nuotteja ja kohdistin. SIDin rumpukäskyt ja Työpajan sointusarakkeet tulkitaan eri tavoin. Siksi yhteinen C++17-osa ei määritä tiedostomuotoa, äänenmuodostusta, ikkunoita tai näppäinoikoteitä. Kaikki osat ovat nimiavaruudessa `kh::seq`. Niitä voi käyttää erikseen.

| Osa | Vastuu |
|---|---|
| sequence/Tracker.h | Selection, TrackerView, Grid<Cell>, History<T>, pianoKey ja noteName |
| sequence/PianoRoll.h | Clip, Note, PianoRoll, osumat, ruudukkoon napsautus ja veto |
| sequence/Views.h | paintTracker ja paintRoll piirtävät sovelluksen antamalle pinnalle |
| tools/sequence_preview.cpp | Käännettävä esimerkki kahdesta samanaikaisesta näkymästä |

## Sovitus olemassa olevaan ohjelmaan

- SID-X voi käyttää pelkkää Selection- ja TrackerView-osaa nykyisen Pattern-olion kanssa. Siirrä valinta move-kutsulla, anna Shiftin tila viimeisenä argumenttina ja päivitä ensimmäinen näkyvä rivi scroll-kutsulla. Anna solun teksti paintTrackerille omalla funktiolla. Näin SID7-leikepöytä, tyhjä solu, OFF, rumpunumerot ja efektit säilyvät. Uudessa sovelluksessa Grid<Cell> tarjoaa lisäksi suorakulmion kopioinnin, rajatun liittämisen ja sarakekohtaisen rivin lisäyksen ja poiston. Solutyypin oletusarvo tarkoittaa tyhjää.
- Työpajassa anna trackerille melodian ja versioiden tekstit suoraan kappaleesta. Pianorullassa voi käyttää PianoRoll::box-metodia yksittäisille nuoteille ilman erillistä Clip-tilaa. Säilytä sovelluksen oma historia ja toisto. Jos käytät Clip-mallia molemmissa näkymissä, hae trackerin rivin alut starts-kutsulla. Se käy läpi kaikki samalla hetkellä alkavat nuotit. Valitse sointujen esitystapa itse.
- Trackerin rivi ja pianorullan tikki ovat nollapohjaisia. Jos rivillä on esimerkiksi 24 tikkiä, käytä tick = row * 24 ja row = tick / 24. Esimerkissä yksi rivi vastaa yhtä tikkiä. Piirrä molemmat samasta toistopaikasta. Esimerkin värit seuraavat sarakkeita.
- pianoKey tulkitsee oletuksena ZSXDCVGBHNJM- ja Q2W3ER5T6Y7UI9O0P-rivit, C4 = MIDI 60. Kirjaimet voi korvata. Ohjaa Ctrl+C ja Ctrl+V ennen nuottinäppäimiä. Tyhjä vastaus tarkoittaa käsittelemätöntä näppäintä tai äänialan ylitystä. MIDI 0 on nuotti. SIDin tyhjä solu on muunnettava erikseen.

## Hiiri ja historia

TrackerView::hit käyttää näkymän omia koordinaatteja reunus mukaan lukien. Pianorullassa vähennä koskettimiston leveys hiiren x-koordinaatista. Rajaa hiiri ja piirto ohjelman näkymään. Aika on puoliavoin väli, joten päättyvän nuotin oikea reuna ei peitä seuraavaa nuottia.

1. Kysy hit-metodilla nuotin tunniste ja tartuntakohta. Tyhjään kohtaan saat nuottiehdotuksen draw-kutsulla. Clip::add palauttaa nollan, jos ehdotus on virheellinen.
2. Kopioi vedon alussa nuotti arvona. Säilytä tunniste, koska Clip::find-osoitin voi vanhentua muokkauksessa. Käytä drag-kutsussa aina alkuperäistä nuottia ja koko siirtymää. Molempia reunoja voi venyttää. Siirto säilyttää nuotin pituuden.
3. Hyväksy muutos yhdellä replace-kutsulla. Kutsu History::remember ennen muutosta kerran elettä kohden, jos sovelluksella ei ole omaa historiaa. Käytä soinnulle select ja move. Jos yksikin nuotti ylittäisi rajan, koko siirto hylätään.
4. Näkymät eivät varaa näppäimistöfokusta, koske järjestelmän leikepöytään tai lähetä MIDIä. Nämä ovat isäntäohjelman tehtäviä. Uuden kappaleen latauksen yhteydessä tyhjennä historia ja vanhat valinnat.

## Piirtäminen ja testit

Pinnan metodit ovat rect(x,y,w,h,Ink) ja text(x,baseline,string,Ink). Käytä JUCEssa esimerkiksi Graphics::fillRect- ja drawSingleLineText-kutsuja, Qt:ssa QPainterin fillRect- ja drawText-kutsuja. Aseta leikkaus näkymän reunoihin. Ink määrittelee värin roolin. Piirto on erotettu muokkauksesta, joten myös ohjelman oma ulkoasu voi käyttää pelkkää visit-rajapintaa.

Kaikki muokkaus ja piirto kuuluvat käyttöliittymäsäikeeseen. Clip käyttää vektoria, History kopioi tilan ja starts etsii alut lineaarisesti. Pitkiä kappaleita varten indeksoi tapahtumat erikseen. Siirrä äänisäikeelle vain sovelluksen oma valmis toistodata.

```sh
g++ -std=c++17 -Iinclude tests/sequence_test.cpp -o sequence_test && ./sequence_test
g++ -std=c++17 -Iinclude tools/sequence_preview.cpp -o preview && ./preview > preview.svg
```

Esimerkki on staattinen SVG. Komponentit eivät edellytä SVG:tä. Sovellusten submodule-viitteitä ei päivitetä tässä muutoksessa.
