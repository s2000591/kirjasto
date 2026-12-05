# Suodinten läpikäynti ja parannukset (5.12.2026)

Mittaukset: 48 kHz, analogisuus 0. Itseoskillointi: resonanssi 1, mitattu nollakohdista. Laskostuminen: kova sini
(amplitudi 0,9, drive 0,8, reso 0,5, cutoff 1,6 x taajuus), epäharmonisen energian suhde harmoniseen: pienempi = parempi.
Luvut ovat mittauksia, ei kuuntelua.

## Mitä muutettiin

| Kohde | Ennen | Nyt |
|---|---|---|
| `Oversampler2x` | 31 tappia (Blackman), estokaista 28-34 kHz vain -21...-35 dB, viive 14,5 (ilmoitettu 15), 0,32 % | 63-tappinen puolikaista (Kaiser), polyphase, estokaista >= -78 dB, viive tasan 31, 0,22 % |
| `Ir3109` | eksplisiittiset asteet + näytteen viive silmukassa | TPT-asteet, asteen tanh ja silmukka Newtonilla |
| `Polivoks`, `Wasp`, `SteinerParker` | Chamberlin-SVF, 4x sisäisesti | TPT-SVF 2x-kellossa; Waspin CMOS-käyrät implisiittisesti; itseoskilloinnin taso vakautettu |
| `Vcs3` | eksplisiittinen 8x, viritys kokeellisilla kertoimilla | implisiittinen kolmidiagonaalinen ratkaisu, 2 kierrosta, 2x-kellossa |

## Tulokset

| Suodin | Itseoskillointi, cutoff 10 kHz | Resonanssin huippu 300 Hz / 8 kHz | Laskostuminen 2,5 kHz | Laskostuminen 7 kHz | Kuorma % |
|---|---|---|---|---|---|
| IR3109 | ei -> 9664 Hz | -83 / -75 / -62 / -52 | -103 / -98 / -95 / -93 | -32 -> -42 | 0,9 -> 1,3 |
| Polivoks | 5250 -> 8716 Hz | -104 / -75 / -56 / -35 | sama (aina 4x) | +13 -> +13 | 1,8 -> 1,3 |
| Wasp | 7426 -> 9772 Hz | -82 / -67 / -68 / -60 | -94 / -75 / -76 / -74 | -35 -> -35 | 2,2 -> 1,4 |
| Steiner-Parker | 9548 -> 10064 Hz | -103 / -98 / -91 / -66 | -104 / -101 / -102 / -96 | -53 -> -50 | 1,8 -> 0,7 |
| VCS3 | 10836 -> 9952 Hz | -95 / -81 / -60 / -53 | sama (aina 4x) | -20 -> -17 | 4,0 -> 2,3 |

Muut suotimet: ylinäytteistin paransi Katkarapua (7 kHz: -62 -> -78 dB) ja muutamaa muuta 3-6 dB (MS-20 OTA, Villapaita, Serge).

## Mikä ei parantunut

- **Ylinäytteistimen hyöty oli arvioitua pienempi.** Pahin laskostuminen syntyy 2x-kellon sisällä (yläsävelet yli 48 kHz),
  eikä estokaista vaikuta siihen. Siihen auttaisi vain korkeampi kerroin tai ADAA.
- **Polivoks** laskostuu yhä pahasti kovalla tulolla korkealla taajuudella: nopeusrajoitus (kova epälineaarisuus silmukassa)
  ei toimi 96 kHz:n kellolla siististi. 384 kHz:n kellolla sama testi antaa -55 dB, eli vika on diskretoinnissa. Kokeiltu:
  rajoituksen implisiittinen ratkaisu (Newton): ei auttanut, kaksinkertaisti kuorman, peruttu. Itseoskillointi jää
  yli 6 kHz:n alavireiseksi (nopeusrajoitus jarruttaa), mikä kuuluu malliin.
- **VCS3**: laskostuminen noin 3 dB heikompi kuin vanhassa 8x-versiossa; vastineeksi kuorma puolittui ja viritys osuu.
- **Z-plane** (driven saturaatio peruskellossa) ja `ClassicFilter`in muistinkäyttö (kaikki suotimet varattuna): ei tehty.

## Yhteensopivuus

- Matalilla cutoffeilla (alle ~500 Hz) tasot ja resonanssin käyrät ovat 0,3-1 dB:n sisällä vanhasta.
- IR3109 soi korkeilla cutoffeilla selvästi resonoivampana kuin ennen (vanha hiipui): presetit, joissa on korkea
  cutoff ja paljon resonanssia, muuttuvat.
- `Oversampler2x::latency()` on nyt 31 (ennen 15). Kaikki käyttäjät lukevat arvon funktiosta. Kickin (Kicks.h) lähtö
  myöhästyy 8 näytettä (0,17 ms) aiempaan verrattuna.
- Vanhat versiot: commit 600dde8.

## Toinen kierros (5.12.2026, myöhemmin): mikä pelasti loput

Ensimmäisen kierroksen laskostumistesti (täysi 7 kHz:n sini kovalla drivella) oli epärealistinen ja johti osin harhaan.
Realistisempi testi: kaistarajoitettu saha (amplitudi 0,5), cutoff 4 x perustaajuus, reso 0,7; epäharmonisen energian
suhde harmoniseen alle 20 kHz:ssä (dB, pienempi = parempi). Sarakkeet: 277 Hz drive 0,3 / 1245 Hz drive 0,3 /
1245 Hz drive 0,8 / 2489 Hz drive 0,8.

| Suodin | Alkuperäinen | Nyt | Laatutila (4x kaikille) |
|---|---|---|---|
| Moog | -94 / -74 / -65 / -56 | -103 / -96 / -67 / -60 | -104 / -100 / -100 / -98 |
| MS-20 | -103 / -96 / -94 / -69 | -103 / -98 / -97 / -75 | -104 / -100 / -100 / -97 |
| MS-20 OTA | -103 / -83 / -75 / -55 | -103 / -97 / -84 / -55 | -105 / -100 / -99 / -89 |
| IR3109 | -80 / -67 / -56 / -46 | -83 / -75 / -62 / -52 | -101 / -88 / -71 / -61 |
| MRG LPF/a | -97 / -78 / -62 / -53 | -101 / -91 / -63 / -54 | -104 / -100 / -96 / -91 |
| Polivoks | -68 / -42 / -38 / -24 | -104 / -69 / -53 / -34 | sama (aina 4x) |
| Wasp | -78 / -65 / -63 / -56 | -82 / -67 / -68 / -60 | -93 / -72 / -75 / -66 |
| Steiner-Parker | -103 / -86 / -82 / -63 | -103 / -98 / -91 / -66 | -104 / -101 / -94 / -67 |
| VCS3 | -60 / -49 / -34 / -33 | -86 / -63 / -53 / -44 | sama (aina 4x) |
| Z-plane | -47 / -31 / -24 / -21 | -80 / -64 / -39 / -35 | sama (aina 2x) |

Mitä tehtiin:

- **Ylinäytteistin** auttoi realistisella signaalilla selvästi enemmän kuin ensimmäinen testi näytti (Moog -74 -> -96,
  MS-20 OTA -83 -> -97, MRG -78 -> -91 dB korkealla sahalla).
- **4x-ylinäytteistys** (`ClassicBase::setOversampling(4)`, toinen aste 23-tappinen puolikaista): oletuksena VCS3:lle ja
  Polivoksille, joiden epälineaarisuus on jyrkin. `ClassicFilter::setHq(true)` kytkee sen kaikille (kuorma noin 2x).
  Viive 4x-tilassa 37 näytettä (2x: 31); `latency()` palauttaa oikean arvon tyypin mukaan.
- **Z-plane** ajetaan nyt 2x-ylinäytteistettynä (ennen peruskellossa), viive 31 (ennen 0).
- **Polivoks**: kokeiltu myös nopeusrajoituksen tarkka paloittain lineaarinen ratkaisu kovalla leikkauksella: huonompi
  (-68 dB matalalla sahalla, kun pehmeä polvi antaa -98), peruttu. 7 kHz:n sinitestin roska ei ollut laskostumista vaan
  rele-silmukan aliharmoninen lukkiutuminen (1 kHz = 7 kHz / 7), joka heikkenee vasta hyvin korkealla kellolla; sellaista
  tuloa ei musiikissa ole.
- **VCS3**: yksi ratkaisukierros 4x-kellossa on kovalla drivella 8-13 dB huonompi, joten kierroksia on kaksi. Kuorma on nyt sama kuin alkuperäisessä
  (4,0 %), mutta laskostuminen 20-35 dB pienempi ja viritys osuu.

Kuorma nyt (48 kHz, % yhtä instanssia kohti): Moog 0,7, SEM 0,3, MS-20 2,0, IR3109 1,4, Polivoks 2,5, Wasp 1,6,
Steiner-Parker 0,8, VCS3 4,0, Z-plane 0,4, Serge 0,5, MS-20 OTA 2,2, MRG LPF/a 1,2.

Huom: commitissa 3717c5a 4x-polussa oli virhe (kaksi tick-kutsua funktion argumentteina, jolloin laskentajärjestys ei
ollut määrätty ja näytteet menivät ytimeen väärässä järjestyksessä). Korjattu seuraavassa commitissa; yllä olevat luvut
ovat korjatusta versiosta.

## Efektit (5.12.2026)

Sama sahatesti (amplitudi 0,5), epäharmoninen / harmoninen dB. Sarakkeet: 277 Hz määrä 0,4 / 1245 Hz määrä 0,4 /
1245 Hz määrä 0,8.

| Efekti | Ennen | Nyt | Muutos |
|---|---|---|---|
| `Dist` RAT | -61 / -53 / -31 | -104 / -104 / -45 | 2x -> 8x |
| `Dist` Overdrive | -40 / -36 / -34 | -76 / -62 / -48 | |
| `Dist` Fuzz | -28 / -26 / -25 | -43 / -39 / -38 | |
| `Dist` Taittaja | -79 / -72 / -19 | -105 / -110 / -102 | |
| `Dist` TS808 | -44 / -38 / -36 | -77 / -66 / -58 | |
| `Dist` Big Muff | -34 / -31 / -29 | -47 / -45 / -43 | |
| `Dist` DS-1 | -30 / -28 / -26 | -43 / -42 / -40 | |
| `Dist` Distortion+ | -47 / -41 / -35 | -99 / -93 / -65 | |
| `Dist` Fuzz Face | -39 / -32 / -30 | -56 / -48 / -46 | |
| `Dist` Octavia | -41 / -35 / -34 | -62 / -56 / -45 | |
| `Dist` HM-2 | -39 / -36 / -34 | -53 / -51 / -49 | |
| `Dist` Klon | -41 / -35 / -29 | -64 / -57 / -44 | |
| `Saturaatio` Nauha | -28 / -19 / -10 | -52 / -43 / -36 | hystereesin osa-askeleet |
| `Exciter` | -41 / -34 / -29 | -105 / -105 / -81 | epälineaarisuus 4x, kuiva viivästetty |

- **`Dist`**: 8x-ylinäytteistys (`OversamplerX<8>`), viive 38 näytettä (ennen 15). Kuorma 0,2-1,2 % -> 0,5-4,6 % (HM-2 raskain);
  yksi instanssi pluginia kohti. Kovat leikkurit (Fuzz, Big Muff, DS-1) jäävät -40 dB:n tuntumaan: lähes kanttiaallon
  yläsävelet vaimenevat hitaasti, ja siihen auttaisi vain ADAA tai vielä korkeampi kerroin. Bittimurska laskostuu tarkoituksella.
- **Nauha** (Jiles-Atherton): iso H:n muutos yhdellä näytteellä (sahan reuna) jaetaan osa-askeliin (enintään 16). Ennen
  virhe riippui reunan kohdasta näytteiden välissä ja kuului aliharmonisena rahinana (89 Hz 277 Hz:n sahalla).
  Kuorma 2,7 -> 3,8 % (stereo).
- **Exciter**: viive 37 näytettä (ennen 0).
- Putki, Muuntaja ja Konsoli olivat kunnossa (-65...-108 dB).
- Ei käyty läpi: viiveet ja kaiut (pääosin lineaarisia), modulaatioefektit, kompressorit, Muotoilija, spektriefektit.

## Loput efektit (5.12.2026): viiveet, kaiut, modulaatiot, dynamiikka, spektriefektit

Kaikille 54 efektille sama perussarja (kohinapurske 0,3 s + 8 s hiljaisuutta; 44,1 / 48 / 96 kHz): äärellisyys, huippu,
tasavirta, häntä, vaimenemisaika, energia eri näytetaajuuksilla (heräte kaistarajoitettu 8 kHz:iin, jotta vertailu on
reilu), kuorma äänen aikana ja hiljaisessa hännässä. Lisäksi kompressorien särö matalalla sinillä ja moduloitujen
viiveiden interpolointi.

Kunnossa: kaikki olivat äärellisiä ja rajattuja, ja 50 / 54 antoi saman energian (±0,5 dB) ja vaimenemisajan kaikilla
näytetaajuuksilla. Kompressorien särö 50 Hz:n sinillä 0,0-1,3 % (Transientti suurin). Viiveet ja kaiut lukevat
Hermite-interpoloinnilla.

Korjattu:

| Kohde | Vika | Korjaus |
|---|---|---|
| Spektriefektit (`Pakkaus`, `Elama`, `Varjo`, `Kuiskaaja`, `Spektrimorph`) | FFT-koko kiinteä: 96 kHz:llä kehys puolet lyhyempi, ääni erilainen | `fftSizeFor`: koko 2x / 4x näytetaajuuden mukaan |
| `Pakkaus` | 96 kHz:llä 24 kHz:n yläpuoli kulki käsittelemättä (+18 dB täyskaistaisella kohinalla) | viimeinen kaista Nyquistiin asti |
| `Modeemi` | oletusasetuksilla kertoimet eivät seuranneet näytetaajuutta (-11 dB 96 kHz:llä), häiriötapahtumat näytettä kohti, hiljaisuudessa tasavirtaa (0,0016) | `prepare` laskee kertoimet, tapahtumat sekuntia kohti, DC-esto |
| `Luola` | satunnaiskävely eteni 96 kHz:llä kaksi kertaa nopeammin | ohjauslohko ajan mukaan |
| `Digiviive` (bittivirheet), `Aikakone` (sumennus) | todennäköisyys näytettä kohti | sekuntia kohti |
| `Muotoilija` | 2x: leikkaus -41, taitto -29, kierto -20 dB (277 Hz:n saha) | 8x: -65 / -54 / -31 dB, viive 38 |
| `Ensemble` | lineaarinen interpolointi | Hermite (ero pieni: 0,3 dB 14 kHz:ssä) |

Havaittu, ei korjattu:

- **Denormaalit:** hiljaisessa hännässä kuorma kasvaa ilman FTZ/DAZ-tilaa (Digiviive 28x, Sadekone 10x, Flanger 9x,
  Binauraali 7x, useimmat kaiut 2-4x). Pluginit käyttävät `juce::ScopedNoDenormals`-suojaa, joten käytännössä tämä näkyy
  vain taustasäikeissä ja testeissä, joissa suojaa ei ole. FTZ/DAZ päällä kaikki ovat 1,0x.
- **`Spektrikaiku` ja `Spektriviive`:** FFT-koko on käännösaikainen vakio. Ajat ovat oikein kaikilla näytetaajuuksilla,
  mutta taajuuserottelu puolittuu 96 kHz:llä.
- **EQ:t (`Eq3`, `ParamEq`):** RBJ-biquadit kapenevat lähellä Nyquistia 44,1 / 48 kHz:llä (tunnettu ominaisuus).
- **Kuorma:** Parvikaiku 6,8 %, Huone 3,1 %, Epälineaarinen 2,9 % (stereo, 48 kHz); muut alle 2,5 %.
- Aikavaihtelevien efektien (Kasetti, BBD) kyllästyksen laskostumista ei voi mitata samalla sahatestillä; ei mitattu.
- RadioFx, Resonators, rumpugeneraattorit ja `syntikat/` eivät kuuluneet tähän läpikäyntiin.
