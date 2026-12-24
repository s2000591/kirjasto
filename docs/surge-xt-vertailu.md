# Surge XT ja Kirjasto – suotimet ja oskillaattorit

Katselmointi 25.12.2026 · [Kirjasto 6f6e828](https://github.com/s2000591/kirjasto/tree/6f6e828525ebce8a7ec87141d5dd1d148ca9b27d) · [Surge XT d6ee07b](https://github.com/surge-synthesizer/surge/tree/d6ee07b9349ec8daa393afb79bfa502af3abc951) · [Surgen käyttämä sst-filters 36cd4d2](https://github.com/surge-synthesizer/sst-filters/tree/36cd4d23bc6ce5267477f25f6224f10361d7b654)

**Tärkein käytännön havainto** koskee Z-planea. Kirjastossa on jo kymmenen muuta
muotoparia, joita yhteinen suodinvalitsin ei tavoita. Uusista kokeiluista kiinnostavimpia
ovat epälineaarisuuden sijoittelu suotimessa sekä Surgen Alias- ja Window-oskillaattorit.

Vertailu perustuu lähdekoodiin ja neljään Kirjaston testiajoon. Surgea ei käännetty.
Äänenlaatua, laiteuskollisuutta ja CPU-kuormaa ei vertailtu rinnakkain.
Alla mainitut kokeet ovat ehdotuksia.

## Z-plane ja yhteinen valitsin

[Classics.h](../include/Classics.h#L690-L815) sisältää 11 Z-plane-kuutiota.
Kuutio määrittää kaksi muotoa, joiden välillä morph liikkuu. Kussakin muodossa
on seitsemän paikkaa parametrisille suodinosille. Cutoff siirtää muotoa
taajuusakselilla ja resonanssisäädin muuttaa piikkien ja lovien luonnetta.

[Suodin::set](../include/Suotimet.h#L60-L75) välittää ClassicFilterille
mode-arvon 0. [ClassicFilter::set](../include/Classics.h#L862-L880) vie sen
ZPlanelle kuution numeroksi. Siksi Luonne liikkuu aina ensimmäisen kuution
(Vokaali A-U) sisällä. Suoraan ZPlanea käyttävä instrumentti voi valita muutkin.

**Ehdotus.** Lisää erillinen kuution valinta, jonka oletus on 0. Säilytä vanhat
tyyppinumerot ja Luonne-säätimen merkitys. Vertaa kaikkia 11 valintaa suoraan
ZPlaneen samoilla asetuksilla ja tarkista vanhan presetin toistuminen ennallaan.

## Suodinten rakenteet

| Perhe | Surgen ratkaisu | Kirjaston ratkaisu ja vertailukohde |
|---|---|---|
| MS-20 | [K35 LP](https://github.com/surge-synthesizer/sst-filters/blob/36cd4d23bc6ce5267477f25f6224f10361d7b654/include/sst/filters/K35Filter.h#L128-L147) yhdistää puhtaan ja tanh-käsitellyn välisignaalin ennen toista alipäästöastetta. | [Korg35](../include/Classics.h#L251-L334) ratkaisee alipäästön epälineaarisen resonanssisilmukan kolmella Newton-askeleella. OTA-mallissa myös lähtö leikkaa epäsymmetrisesti. Vertaa resonanssin muutosta tulotasoa nostettaessa. |
| Moog | [VintageLadders](https://github.com/surge-synthesizer/sst-filters/blob/36cd4d23bc6ce5267477f25f6224f10361d7b654/include/sst/filters/VintageLadders.h) sisältää Runge–Kutta- ja kaksi Huovilais-toteutusta. | [MoogLadder](../include/Classics.h#L186-L220) käyttää neljää epälineaarista astetta ja puolen näytteen viivettä. Vertaa korkeaa cutoffia ja nopeaa modulaatiota. |
| Diodiporras | [DiodeLadder](https://github.com/surge-synthesizer/sst-filters/blob/36cd4d23bc6ce5267477f25f6224f10361d7b654/include/sst/filters/DiodeLadder.h) ottaa huomioon asteiden keskinäisen takaisinkytkennän. | [Kumiankka](../include/KhFilters.h#L516-L670) mallintaa toisiaan kuormittavia asteita. Resonanssia rajoitetaan etenkin matalalla cutoffilla. Villapaidassa navat ovat puskuroituja. |
| Epälineaarinen suodin | [Cutoff Warp](https://github.com/surge-synthesizer/sst-filters/blob/36cd4d23bc6ce5267477f25f6224f10361d7b654/include/sst/filters/CutoffWarp.h#L101-L122) käsittelee palautettavaa lähtöä. [Resonance Warp](https://github.com/surge-synthesizer/sst-filters/blob/36cd4d23bc6ce5267477f25f6224f10361d7b654/include/sst/filters/ResonanceWarp.h#L61-L80) käsittelee kahta sisäistä tilamuuttujaa. | [Katkarapu](../include/KhFilters.h#L312-L350) muokkaa SVF:n sisäisiä tiloja. Drive alkaa sekoittaa sinitaittoa pehmeään leikkaukseen arvon 0,4 yläpuolella. |
| Kolme napaa | [TriPole](https://github.com/surge-synthesizer/sst-filters/blob/36cd4d23bc6ce5267477f25f6224f10361d7b654/include/sst/filters/TriPoleFilter.h) mallintaa Ian Fritzin Threeleriä. LP/LP/LP, LP/HP/LP, HP/LP/HP ja HP/HP/HP sekä kolme lähtöpistettä. | Kiinnostava kokeilu olisi verrata eri lähtöpisteitä samalla resonanssisilmukalla ja tutkia napojen erillistä ohjausta. |

[Suotimet.h](../include/Suotimet.h) tarjoaa 21 valintaa toimintatilat mukaan lukien.
Kirjaston muita erikoisuuksia ovat IR3109, SEM, Polivoks, Wasp, Steiner-Parker,
VCS3, Serge VCFQ, [MRG LPF/a](mrg-lpfa.md), tarkoituksella portaittain päivittyvä
Muovi ja [Avaruusradion formantit](../include/AvaruusradioFilter.h).
[Surgen valikoimassa](https://github.com/surge-synthesizer/sst-filters/blob/36cd4d23bc6ce5267477f25f6224f10361d7b654/include/sst/filters/FilterConfiguration.h) on myös OB-Xd-malleja, kampasuotimia
ja Sample & Hold. Samankaltainen nimi tai esikuva ei takaa samaa siirtofunktiota.

Surgen suodinyksiköt käsittelevät rinnakkaisia signaaleja SIMD-laskennalla.
Kirjastossa käytetään monin paikoin double-tarkkuutta, iteraatioita ja 2× tai 4×
ylinäytteistystä. Mittaa ennen optimointia yhden ja usean äänen kuorma samalla
näytetaajuudella, lohkokoolla ja modulaatiolla. Kirjaa myös algoritminen viive.

## Kirjaston testitulokset

Katselmoinnissa käytettiin GCC:tä ja valintoja `-std=c++17 -O2 -include cstdint`.
Kaikki neljä ohjelmaa päättyivät onnistuneesti. Arvot koskevat testien omia
signaalitasoja ja asetuksia. Osa luvuista on tulostettuja havaintoja ilman hyväksymisrajaa.

| Testi | Havainto |
|---|---|
| [classics_test](../tests/classics_test.cpp) | MS-20 itseoskilloi 994 Hz:ssä 1 kHz:n asetuksella. Resonanssilla 0,95 ja 2 kHz:n cutoffilla sahan vastaavan harmonisen vahvistus oli K35:llä +25,57 dB ja OTA:lla +27,71 dB. Nelinkertaisella tulotasolla K35 antoi +5,00 dB. |
| [kumiankka_test](../tests/kumiankka_test.cpp) | Cutoff 1 kHz, pieni signaali. Kun resonanssi nousi nollasta yhteen, 40 Hz:n vahvistus muuttui +0,5 dB:stä −11,4 dB:iin. NaN-havaintoja 0. |
| [stability_test](../tests/stability_test.cpp) | Itseoskillaation huippuarvot 1,5 s jälkeen olivat Villapaita 0,367 ja Katkarapu BP 0,150. NaN-havaintoja 0. |
| [muovi_test](../tests/muovi_test.cpp) | Ohjelma raportoi 0 virhettä. |

Aiemmat mittaukset ja muutosten perustelut löytyvät [suodinten kehitysmuistiosta](suotimien-parannus.md).

## Oskillaattorit ja jatkokokeet

| Surge | Havainto | Mahdollinen käyttö |
|---|---|---|
| [Alias](https://github.com/surge-synthesizer/surge/blob/d6ee07b9349ec8daa393afb79bfa502af3abc951/src/common/dsp/oscillators/AliasOscillator.cpp#L134-L179) | Lukee valittujen tietorakenteiden tavuja 8-bittisenä aaltotaulukkona. Mukana bittimaski ja kvantisointi. | Broken Mathsissa voisi pakata valitut DSP-tilat hallitusti tavutaulukkoon. Vakioitu tavujärjestys ja tallennettu siemen helpottaisivat soundin palauttamista. |
| [Window](https://github.com/surge-synthesizer/surge/blob/d6ee07b9349ec8daa393afb79bfa502af3abc951/src/common/dsp/oscillators/WindowOscillator.cpp#L456-L492) | Ikkuna kerrotaan erillisellä aaltotaulukolla. Formant muuttaa taulukon lukunopeutta suhteessa ikkunaan. | Avaruusradiossa voisi muuttaa jakson sisäistä spektriä pitäen ikkunan toistotaajuuden paikallaan. |
| [Sample & Hold](https://github.com/surge-synthesizer/surge/blob/d6ee07b9349ec8daa393afb79bfa502af3abc951/src/common/dsp/oscillators/SampleAndHoldOscillator.cpp#L287-L304) | Uusi satunnaistaso riippuu edellisestä. Korrelaatio voi suosia samansuuntaisia tai vastakkaisia arvoja. | Sama periaate sopisi sekä hitaaksi modulaatioksi että audioalueen kohinalähteeksi. |
| [String](https://github.com/surge-synthesizer/surge/blob/d6ee07b9349ec8daa393afb79bfa502af3abc951/src/common/dsp/oscillators/StringOscillator.cpp#L25-L44) | Kaksi viivelinjaa, suodatus ja pehmeä leikkaus palautteessa. Heräte voi jatkua alun jälkeen. | Vertaa impulssia ja jatkuvaa herätettä metallisessa resonaattorissa. |
| [Modern](https://github.com/surge-synthesizer/surge/blob/d6ee07b9349ec8daa393afb79bfa502af3abc951/src/common/dsp/oscillators/ModernOscillator.cpp) ja [Classic](https://github.com/surge-synthesizer/surge/blob/d6ee07b9349ec8daa393afb79bfa502af3abc951/src/common/dsp/oscillators/ClassicOscillator.cpp) | Modern käyttää polynomien derivointia (DPW), Classic käsittelee kaistanrajattuja impulsseja. | Vertaa [Supersaw’n](../include/Supersaw.h) PolyBLEPiin yhdellä sahalla ilman detunea. Mittaa laskostuminen myös FM:llä ja synkronoinnilla. |
| [FM3](https://github.com/surge-synthesizer/surge/blob/d6ee07b9349ec8daa393afb79bfa502af3abc951/src/common/dsp/oscillators/FM3Oscillator.cpp#L162-L183) | Negatiivinen feedback-asetus käyttää palautesignaalin neliötä. Yhdessä tilassa palautteeseen keskiarvoistetaan kaksi näytettä. | Tutki erikseen palautteen muotoilua ja sen ajallista tasoitusta. |
| [Wavetable](https://github.com/surge-synthesizer/surge/blob/d6ee07b9349ec8daa393afb79bfa502af3abc951/src/common/dsp/oscillators/WavetableOscillator.cpp) | Valitsee taulukon tarkkuustason sävelkorkeuden mukaan ja sallii aaltomuodon vinouttamisen. | Tarkista etenkin ensimmäisen jakson spektri korkeilla nuoteilla. |
| [Twist](https://github.com/surge-synthesizer/surge/blob/d6ee07b9349ec8daa393afb79bfa502af3abc951/src/common/dsp/oscillators/TwistOscillator.cpp#L34-L73) | Mutable Instruments Plaitsin 16 moottoria ulottuvat puhesynteesistä modaaliseen resonanssiin ja rumpuihin. | Hyvä vertailukohde usean moottorin yhteiselle käyttöliittymälle. |

## Milloin komponenttitason mallinnus kannattaa?

Tarkka piirimalli on hyödyllinen vertailukohta, kun esimerkiksi asteiden kuormitus,
diodien johtuminen tai käyttöjänniterajat muuttavat resonanssia. Lineaariset
komponenttiverkot voi usein yhdistää laskennassa. Ratkaisevaa on säilyttää niiden
vaikutus ympäröivään piiriin. Mittauksista voi myös sovittaa piirimallin parametreja
([DAFx, Differentiable White-Box Virtual Analog Modeling](https://www.dafx.de/paper-archive/details/BuG_2piIUOi3oZvJGTn48g)).

**Ehdotettu K-2-koe.** Käytä kummallekin suodinversiolle samaa ulkoista herätettä.
Sovita ensin pienen signaalin cutoff, resonanssihuippu ja taso. Nosta sitten tulotasoa
muuttamatta mallia. Vertaa resonanssin vaimenemista, yläharmonisia, itseoskillaation
alkamista ja sammumista sekä nopeaa cutoff-pyyhkäisyä. Huomioi K-2:n tulo- ja lähtöasteet.
Tulos kertoo kyseisen laitteen käyttäytymisestä. Alkuperäisen MS-20:n vastaavuus vaatisi
oman vertailunsa.

Lisää malliin yksi ilmiö kerrallaan ja tarkista hyöty eri asetuksilla kuin sovituksessa.
Vertaa kuuntelussa tasattuja versioita ja mittaa lisäkuorma. Näin voidaan päättää,
mitkä yksityiskohdat kannattaa säilyttää reaaliaikaisessa mallissa.
