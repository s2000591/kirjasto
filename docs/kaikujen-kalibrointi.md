# Kaikujen kalibrointi kuiva/märkä-pareista

Lähde: SampleRadarin "Obscure Drum Machines" -paketti, jossa samat iskut on sekä kuivina että efektin läpi.
Itse samplet eivät ole repossa; vain mitatut luvut ja työkalut (`tools/fxcal/`).

| Pari | Kuiva | Märkä | Kirjaston vastine |
|---|---|---|---|
| Jousikaiku | Korg Superdrums (PCM, toistuva) | Spring Verb Superdrums | `kfx::Jousi` |
| Analoginen delay | TR-505 | Moog Delay | `kfx::Bbd` |
| Faaseri | Boss DR-110 (analoginen) | Dr-110 Moog Phaser | `kfx::Phaser` (vain arvio) |

Menetelmä: kuiva ja märkä kohdistetaan ristikorrelaatiolla, kuiva skaalataan alun mukaan ja vähennetään;
jäännös = efektin märkä osa. Mallille ajetaan sama kuiva isku (`fxh`, vain märkä) ja verrataan samoja mittareita.

## Jousikaiku (Superdrums)

Märkä osa (taputus, virveli, symbaali): -5..-35 dB:n kaltevuudesta laskettu RT60 noin **3 s** (taputus 3,1,
virveli 3,2, symbaali 2,7; kick 1,8). Kaista (energian 10 / 50 / 90 %): taputuksella **0,76 / 1,41 / 3,5 kHz**
eli tyypillinen kapea jousen kaista. Matalat taajuudet tulevat hieman myöhemmin kuin korkeat (aikapainopiste
200-500 Hz ~125 ms, 2-4 kHz ~90 ms): jousen dispersio.

Sovitus `Jousi::set (length, decay, tone, chirp, drip, shake, springs, mix)`:

| length | decay | tone | chirp | jousia | mitattu RT | kaista 10/50/90 % |
|---|---|---|---|---|---|---|
| 0,5 | 3,0 | 0,6 | 0,5 | 1 | 1,9 s | 0,67 / 1,30 / 2,3 kHz |
| **0,5** | **4,5** | **1,0** | **0,3** | **1** | **3,1 s** | **0,69 / 1,34 / 2,65 kHz** |
| 0,5 | 5,5 | 1,0 | 0,3 | 1 | 3,7 s | 0,68 / 1,34 / 2,6 kHz |

Lihavoitu on lähin. Ylin kaista jää ~1 kHz alkuperäisestä, koska tone 1,0 on jo kirkkain: jos haluaa tarkemman,
Jousen silmukan alipäästön ylärajaa voisi nostaa (ei tehty, muuttaisi nykyisiä asetuksia).

## Analoginen delay (TR-505 + Moog)

Toistot **105 ms** välein (103, 211, 312, 418, 523 ms), vaimeneminen **~4,3 dB / toisto** (feedback ~0,6),
ensimmäinen toisto ~1 dB kuivan alapuolella. Toistojen painopiste pysyy vakiona (taputus ~1,25 kHz,
cowbell ~460 Hz): kaista rajautuu kerran, ei joka kierroksella. Lisäksi heikompi (~-8 dB) toisto puolessa ajassa
(52 ms, 156 ms, ...), joka vaimenee nopeammin: luultavasti stereo-/kaksoispää summattuna monoksi. Sitä kirjaston
delayt eivät tee sellaisenaan.

Sovitus `Bbd`: `set (0.104, 0.62, mix ~0.4)`, `setStages (2)`, `setAntiAlias (1)`:

| | 1. toisto | 2. | 3. | 4. | 5. |
|---|---|---|---|---|---|
| Moog (taputus), aika / dB / painopiste | 106 / -8,5 / 1241 | 211 / -12,3 / 1261 | 316 / -16,8 / 1249 | 421 / -23,4 / 1256 | 525 / -26,9 / 1242 |
| Bbd, sama | 106 / -6,8 / 1382 | 210 / -12,1 / 1317 | 315 / -16,0 / 1293 | 419 / -21,4 / 1271 | 524 / -25,0 / 1258 |

## Faaseri (DR-110 + Moog), vain arvio

DR-110 on analoginen: kohinaäänet (hatit, symbaali, taputus) ovat joka iskulla erilaisia, joten kuivan ja märän
erotus ei toimi. Märän symbaalin spektristä (kuivan keskimääräiseen spektriin suhteutettuna) näkyy alin lovi,
joka liikkuu noin **230 Hz:n ja 1 kHz:n** välillä noin **0,5 s:n** jaksolla. Luotettavuus on heikko; `kfx::Phaser`
pyyhkii 200 Hz .. 4 kHz tempoon tahdistettuna, joten vastine olisi pieni amount ja 1/4-nuotin jakso 120 BPM:ssä.
Ei kalibroitu tarkemmin.
