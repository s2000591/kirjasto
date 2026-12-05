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
