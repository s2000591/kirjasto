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
| IR3109 | ei -> 9664 Hz | +22,6 / +2,3 -> +24,5 / +23,8 dB (reso 0,8) | -106 -> -107 | -32 -> -42 | 0,9 -> 1,3 |
| Polivoks | 5250 -> 8716 Hz | +19,2 / +19,0 -> +19,2 / +19,2 (reso 0,9) | -32 -> -37 | +13 -> +13 | 1,8 -> 1,3 |
| Wasp | 7426 -> 9772 Hz | +20,6 / +20,5 -> +20,6 / +20,7 (reso 0,9) | -68 -> -67 | -35 -> -35 | 2,2 -> 1,4 |
| Steiner-Parker | 9548 -> 10064 Hz | ennallaan | -73 -> -106 | -53 -> -50 | 1,8 -> 0,7 |
| VCS3 | 10836 -> 9952 Hz | +7,7 / +7,7 -> +8,0 / +8,5 (reso 0,8) | -41 -> -38 | -20 -> -17 | 4,0 -> 2,3 |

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
| Moog | -94 / -74 / -65 / -56 | -103 / -96 / -67 / -60 | -104 / -100 / -88 / -72 |
| MS-20 | -103 / -96 / -94 / -69 | -103 / -98 / -97 / -75 | -104 / -100 / -100 / -93 |
| MS-20 OTA | -103 / -83 / -75 / -55 | -103 / -97 / -84 / -55 | -105 / -100 / -91 / -62 |
| IR3109 | -80 / -67 / -56 / -46 | -83 / -75 / -62 / -52 | -101 / -88 / -71 / -61 |
| MRG LPF/a | -97 / -78 / -62 / -53 | -101 / -91 / -63 / -54 | -104 / -99 / -85 / -69 |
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
- **VCS3**: yksi ratkaisukierros 4x-kellossa ei riitä (-55 dB), kaksi tarvitaan. Kuorma on nyt sama kuin alkuperäisessä
  (4,0 %), mutta laskostuminen 15-26 dB pienempi ja viritys osuu.

Kuorma nyt (48 kHz, % yhtä instanssia kohti): Moog 0,7, SEM 0,3, MS-20 2,0, IR3109 1,4, Polivoks 2,5, Wasp 1,6,
Steiner-Parker 0,8, VCS3 4,0, Z-plane 0,4, Serge 0,5, MS-20 OTA 2,2, MRG LPF/a 1,2.
