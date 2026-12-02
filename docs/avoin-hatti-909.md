# 909:n avoin hatti: muistiinpanot säätöä varten

Tilanne 2.12.2026 illalla: `kdrum::RomCymbal`-tyyppi `tOpen` on sovitettu oikeaan TR-909:n avoimeen hattiin viidellä
kierroksella. Kuuntelukokeessa (kännykän kaiutin) aitoa ei enää erottanut mallista; kuulokekoe on vielä tekemättä.
Tämä tiedosto kertoo, mitä malli tekee, mistä luvut tulevat, millä työkaluilla ne mitattiin ja mitä on vielä auki.
Kierrosten yksityiskohtaiset mittaustulokset ovat README:n symbaaliosiossa.

## Vertailuaineisto

- BPB Cassette 909, kansio `clean/`, tiedostot `oh01–oh04.wav` (sama ROM, neljä decay-nupin asentoa; `oh04` on pisin
  ja sitä vastaan kaikki on sovitettu).
- **Näytteitä ei saa viedä mihinkään repoon** (lisenssi kieltää kokoelman osien jakelun). Repossa on vain näytteistä
  mitattuja lukuja. A/B-vertailutiedostot, joissa aito näyte on mukana, ovat vain omaan kuunteluun.
- Tämän koneen hatti-ROMin kello on 30 550 Hz (Rob Royn koneessa 31 570 Hz, joka on mallin oletus). Vertailu tehdään
  siksi aina nopeudella `speed = 30550 / 31570`.
- ROM on 16 384 näytettä ja loppuu noin 0,53 s:n kohdalla.

## Miten 909-hatti syntyy (selkokielellä)

Oikeassa 909:ssä hatti on lyhyt 6-bittinen äänite oikeasta pellistä, joka soitetaan muistipiiriltä. Malli rakentaa
saman äänitteen laskemalla, ilman näytteitä:

1. **Tausta.** Tuhat siniääntä eri taajuuksilla soi yhtä aikaa. Jokainen huojuu hieman sekä vireessä että
   voimakkuudessa, joten summa kuulostaa metalliselta sihinältä eikä soinnulta.
2. **Hatin "sävel".** Päälle tulee 64 voimakkaampaa siniääntä, joiden taajuudet ja voimakkuudet on mitattu oikeasta
   909:stä. Niistä hatin tunnistaa 909:ksi.
3. **Vaimeneminen kaistoittain.** Jokainen taajuusalue häipyy omaa mitattua tahtiaan: matala keskialue on iskussa
   vahva ja katoaa nopeasti, diskantti soi tasaisesti loppuun.
4. **Isku.** Alku noudattaa mitattua muotoa: kevyt kosketus, napsahdus, lyhyt notkahdus, ja täysi ääni noin
   3 millisekunnin kohdalla. Diskantti on ensimmäiset 40 ms hieman koholla.
5. **Äänite muistiin.** Tulos pakataan karkeaksi 6-bittiseksi äänitteeksi noin 31 kHz:n näytetaajuudella. Tästä
   tulee 909:n rakeisuus.
6. **Soitto.** Äänite soitetaan porrastettuna ilman pehmentävää suodinta, jolloin ylimpiin taajuuksiin syntyy
   909:lle ominainen heleä "peilikuva". Vasta tämän jälkeen ääni vaimennetaan, joten rakeisuus hiljenee äänen
   mukana eikä jää suhisemaan häntään.

Vaiheet 1–5 lasketaan kerran, kun säädintä käännetään. Jokainen isku soittaa saman äänitteen, aivan kuten oikeassa
koneessa. Sama kuvaus teknisin termein on seuraavassa osiossa.

## Mitä malli tekee (signaalitie)

1. **Tausta: 1000 satunnaista osasäveltä ("moodia")** 250 Hz:stä ROMin Nyquist-taajuuteen. Jokaisella on oma taso,
   vaimeneminen ja vaihe. Taso tulee kolmasosaoktaaviprofiilista (`Prof::db`) ja kaistakohtaisesta korjauksesta
   (`Prof::lv`). Jokainen moodi huojuu: taajuus vaeltaa ja taso aaltoilee satunnaisesti kymmeniä kertoja sekunnissa.
   Avoimessa hatissa vaellus on hertseinä sama kaikilla taajuuksilla.
2. **64 kiinteää osasäveltä** (`fixedPartials`), jotka on mitattu oikeasta 909:stä: taajuus, taso ja oma
   vaimenemisnopeus. Ne erottuvat taustasta 20–27 dB ja antavat hatille sen tunnistettavan sävelen
   (ryppäät 3,8–4,1, 5,0, 5,8–6,0 ja 6,8–7,5 kHz).
3. **Kaistakohtainen vaimeneminen** (`Prof::dr`): jokainen kolmasosaoktaavi vaimenee mitatulla nopeudella. Matala
   keskialue on iskussa vahva ja häipyy nopeasti, diskantti vaimenee tasaisesti loppuun asti.
4. **Isku:** lyhyt kaistanpäästetty jysähdys ja napsahdus (`hit`, `click`), diskantin hetkellinen nousu (`bloom`).
5. **Roiske** (`splash`): ensimmäiset noin 40 ms diskantti (yli 8 kHz) on noin 4 dB ja koko kaista noin 2 dB rungon
   vaimenemiskäyrän yläpuolella. Muoto on tasanne, ei eksponentti.
6. **Alun muoto** (`Prof::onset`): mitattu murtoviiva. Heikko kosketus, napsahdus noin 0,75 ms:n kohdalla, noin 5 dB
   vaimeampi jakso, ja runko hyppää täyteen noin 3 ms:n kohdalla.
7. **ROMin loivennus** (`romFlat`, 60 dB/s): ennen kvantisointia vaimeneminen poistetaan lähes kokonaan, ja soitto
   palauttaa sen. Näin 6-bittinen kohinalattia vaimenee äänen mukana eikä jää hännässä soimaan suhinana.
8. **Kvantisointi 6 bittiin** ja tallennus "ROMiin" ROM-taajuudella.
9. **Soitto:** ROM luetaan porrastettuna (nollannen kertaluvun pito) 8-kertaisella ylinäytteistyksellä, jolloin
   Nyquistin yläpuolelle syntyy 909:lle ominaiset peilikuvat. Sen jälkeen loivennuksen palautus, VCA-verho ja ylipäästö.

Kohdat 1–8 tehdään kerran, kun säädin muuttuu (noin 60 ms). Kohta 9 on kevyt ja tehdään joka iskulla.

## Missä luvut ovat (`include/Drums.h`)

| Asia | Paikka | Arvo nyt |
|---|---|---|
| Avoimen hatin oletukset | `prof()`-taulukon toinen rivi | katso alla |
| Kolmasosaoktaaviprofiili | rivin ensimmäinen aaltosulku, 18 arvoa (400 Hz … 15 kHz) | |
| Moodien määrä | `modes` | 1000 |
| Ytimen vaimeneminen | `decay` | 0,82 s (−60 dB) |
| Huojunta, FM-osuus | `shimmer`, `fm` | 0,7 ja 1,0 |
| Nousuaika, napsahdus | `attack`, `click` | 3,2 ms ja 0,05 |
| Kiinteiden osasävelten osuus | `partials` | 1,0 |
| Roiske ja sen aika | `splash`, `splashTime` | 0,6 ja 0,045 s |
| Mitattu alun muoto | `onset` | päällä |
| ROMin loivennus | `flat` | 60 dB/s (enintään 82 % ytimen vaimenemisesta) |
| Kaistakohtainen malli | `meas`, `dr[18]`, `lv[18]` | päällä |
| Kiinteät osasävelet | `fixedPartials()`, taulukko `open[]` | 64 riviä: Hz, dB, myöhäinen ero |
| Osasävelten kokonaistaso | `kFixGain` | 0,27 |
| Alun murtoviiva | `tu[6]`, `tg[6]` nousulohkossa | |

`dr` on poikkeama perusvaimenemisesta dB/s (plus = nopeammin), `lv` on satunnaisten moodien tasokorjaus dB. Molemmat
skaalautuvat, jos CORE DECAY -säädintä pidennetään.

## Työkalut (`tools/hatfit/`)

Tarvitaan Python 3, numpy, ffmpeg ja g++. Vertailunäytteiden kansio annetaan ympäristömuuttujalla:

```
export HATFIT_DATA="/polku/BPB Cassette 909/clean/"
cd tools/hatfit
g++ -O2 -std=c++17 -I ../../include render.cpp -o render
python3 mkexp.py ../../include/Drums.h exp/Drums.h && g++ -O2 -std=c++17 -I exp render.cpp -o rexp
```

| Skripti | Mitä mittaa | Luvut nyt |
|---|---|---|
| `lowchk.py` | kolmasosaoktaavit kolmessa ikkunassa, spektrin painopiste, tekstuuri, spektriero | tex 1,36, spek 3,14 dB |
| `bt.py` | aluke: 13 aikajaksoa 0–48 ms ja 5 kaistaa × 6 ikkunaa | 0,76 / 1,53 dB |
| `tail1.py` | häntä: 17 kaistaa × 7 ikkunaa 30–500 ms, vaimenemisnopeudet kaistoittain | |
| `tfit.py` | sovittaa `dr`- ja `lv`-korjaukset (tulostaa lisättävät arvot) | jäännös 2,06 dB |
| `peaks.py` | vahvimmat kapeat osasävelet (kiinteiden osasävelten taulukko) | |
| `m.py` | yhteiset mittarit: `texture`, `profile`, `proloss`, `render` | |

Mittarien pohjataso: kahden eri siemenen välinen spektriero on noin 2,8 dB, joten 3,1 dB on lähellä sitä, mihin
tilastollinen malli pääsee.

Sudenkuopat, joihin tällä kertaa astuttiin:

- Älä aja kahta mittausta rinnakkain samaan tulostiedostoon (tulokset sekoittuvat).
- `m.py` tyhjentää `sys.argv`:n: ota komentoriviargumentit talteen ennen sen tuontia.
- Kun `Drums.h`:ta muokataan skriptillä, varmista jokainen korvaus (`assert`) ja käännä uudelleen ennen mittausta.
- WAV raakadatasta: `ffmpeg -f f32le -ar 44100 -ac 1 -i x.f32 -c:a pcm_s24le x.wav` (koodekki vasta syötteen jälkeen).
- Yhden navan suodin lähellä Nyquistia ei tee mitään: tarkista jokaisen uuden lohkon vaikutus mittaamalla.

## Mitä korjattiin ja miksi (lyhyesti)

| Kierros | Kuultu ero | Syy | Korjaus |
|---|---|---|---|
| 3 | pohjakohina väärä | ydin liian harva ja vakaa (250 siniä) | 1000 huojuvaa moodia, 64 mitattua osasäveltä |
| 4 | aluke erilainen | tasainen nousu, roiske ei toiminut | mitattu alun muoto, uusi roiske |
| 4 | isku aavistuksen korkeampi | 0,4–1,6 kHz iskussa liian hiljaa | matalat vahvemmiksi ja nopeammin vaimeneviksi |
| 5 | häntä "akustinen" | hännän diskantti oli kvantisointikohinaa | `romFlat` 60 |
| 5 | ääni ohut | 0,4–2,5 kHz:n moodit 4–12 dB liian hiljaa | kaistakohtainen sovitus `dr`, `lv` |
| 5 | ylipää sihisee | vaellus suhteessa taajuuteen | vaellus hertseinä vakio |

## Tunnetut erot ja seuraavat askeleet

- **Osasävelten huojunta:** 0,3–1,5 kHz on oikeassa noin 3 dB koholla 35–50 ms:n kohdalla, ja 630 Hz:n ja 1,6 kHz:n
  kaistat aaltoilevat ±4 dB. Syy on muutaman lähekkäisen osasävelen keskinäinen huojunta, joka riippuu vaiheista.
  Mallissa vaiheet ovat satunnaiset. Korjaus olisi mitata vahvimpien osasävelten alkuvaiheet.
- **Diskantin verhon kaarevuus:** 8–15 kHz on oikeassa 80–140 ms:n kohdalla noin 2 dB alempana ja 140–340 ms:n
  kohdalla noin 2 dB ylempänä kuin malli. Suora dB/s-malli ei tee kaarta.
- **Ylin oktaavi:** 18–22 kHz:n peilikuvat ovat mallissa 2–3 dB voimakkaammat (oikean koneen lähtösuodin tai
  äänityksen ylärajan vaikutus).
- **Alin kaista:** 400 Hz on iskussa mallissa noin 5 dB liian luja ja 0,41–0,5 s:n kohdalla liian luja.
- Kuulokekoe WAV-tiedostolla on tekemättä. Jos ero kuuluu, kirjaa missä kohdassa (aluke, runko, häntä).
- **Suljettu hatti, crash ja ride** ovat vielä vanhan mallin varassa (ei `meas`, ei `romFlat`, ei kiinteitä
  osasäveliä). Sama menetelmä sopii niihin: `peaks.py` → osasävelet, `tfit.py` → kaistat, `bt.py` → aluke. BPB:n
  paketissa on näytteet kaikille. Suljettu hatti on 909:ssä sama ROM kuin avoin, mutta lyhyemmällä verholla, joten sen
  pitäisi periä avoimen hatin ydin lähes sellaisenaan.
- Pumissa ei ole vielä säätimiä näille: `partials`, `splash`, `romFlat`. MODES-säätimen yläraja on 1000.
