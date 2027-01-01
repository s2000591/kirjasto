# Kirjaston kuorma

Mitattu 31.12.2026 työkalulla [tools/kuorma](../tools/kuorma/kuorma.cpp). Tämä on ainoa paikka, jossa koko kirjaston luvut ovat samalta koneelta. Muiden dokumenttien prosentit on mitattu eri aikoina ja eri asetuksilla, joten älä vertaa niitä tähän.

```
g++ -std=c++17 -O2 -Iinclude tools/kuorma/kuorma.cpp -o kuorma
./kuorma > kuorma.md                 # kaikki
./kuorma efektit HM-2 20             # yksi kohde, 20 toistoa
```

- Luku on osuus yhden ytimen reaaliajasta 48 kHz:llä, paras toisto, FTZ/DAZ päällä. Kone: pilvipalvelin, Xeon 2,1 GHz. Tavallinen pöytäkone on nopeampi. Suhteet ovat hyödyllisempiä kuin yksittäiset luvut.
- Pilvikoneen kohina on jopa ±25 %. Vertaa kahta versiota ajamalla niitä vuorotellen ja ota paras tulos.
- Aja mittaus ja lisää rivi, kun teet uuden palikan tai muutat vanhan laskentaa.

## Optimoinnit 31.12.2026

Ääni pysyi samana: kaikki suotimet, efektiketjun efektit ja Usva ajettiin kolmella asetuksella ennen ja jälkeen. 273 ajosta 272 on bitilleen samoja ja yksi (DS-1) eroaa −347 dB. VCS3 on erikseen alla.

| Kohde | Ennen % | Jälkeen % | Mitä tehtiin |
|---|---:|---:|---|
| Usva (6 nuottia) | 13,9 | 6,3 | HM-2 alla, verhon kertoimet lasketaan vain asetuksista |
| HM-2 | 10,3 | 3,4 | `clipGround`: polvet 2, 4, 6 ja 8 juurina pow-kutsujen sijaan |
| Klon | 2,9 | 1,5 | sama |
| Distortion+ | 2,6 | 1,2 | sama |
| RAT | 3,8 | 2,7 | sama |
| DS-1 | 4,2 | 3,5 | sama |
| Bittimurska | 1,8 | 1,0 | näytteenoton kerroin lasketaan vain asetuksista |
| Huone | 3,5 | 2,7 | kiinteiden heijastusten viiveet jaettu valmiiksi |
| Serge VCFQ | 1,1 | 0,7 | Q-käyrä vain muutoksesta |
| MRG LPF/a | 2,5 | 1,9 | tulovahvistus vain muutoksesta |

VCS3 ja Polivoks Kulmahiomakoneessa (8 ääntä, Laatu 4x): **VCS3 noin 90 → 42 %** ja **Polivoks noin 62 → 44 %**.

- `an::rail` käyttää kahta neliöjuurta pow-kutsun sijaan. Hyöty näkyy Polivoksissa ja VCS3:ssa.
- VCS3: yksi jakolasku riviä kohti, tangentti kerran peruskellon näytettä kohti ja stereo samalla kertaa (`Suodin::processPair`, SSE2).
- VCS3 eroaa vanhasta tavallisilla asetuksilla alle −110 dB. Kun reso on täysillä ja suodin värähtelee itse, aaltomuodon vaihe ajautuu erilleen, mutta taso ja spektri pysyvät. Vanha versio eroaa itsestään yhtä paljon, kun cutoff muuttuu 0,01 Hz.

## Optimoinnit 1.1.2027

273 ajon vertailussa 263 on bitilleen samoja. Suurin ero on Kukinta-kaiussa, −154 dB, ja muut ovat alle −185 dB.

| Kohde | Ennen | Jälkeen | Mitä tehtiin |
|---|---:|---:|---|
| Ylinäytteistin `HalfbandOs`, 63 kerrointa | 23,3 ns | 12,2 ns | yhtenäinen ikkuna ja SSE2 |
| sama, 23 ja 11 kerrointa | 9,8 ja 5,3 ns | 7,4 ja 4,5 ns | sama |
| `HalfbandOs`, luonti | 7,3 µs | 0,05 µs | kertoimet lasketaan kerran ja jaetaan, moniääniset pluginit avautuvat nopeammin |
| `Supersaw` | | | tavallinen näyte ilman reunaa suoraan, tulos sama |
| `WestCoast.h` | | | `lattia` korvaa floor-kutsun, `sinPh2` ja `sinFold2` laskevat kaksi näytettä kerralla |
| Sali, FDN-kaiut ja diffuusioviive | | | `rv::sinVaihe` (virhe alle 1e-12) korvaa std::sin-kutsun |

- Pluginissa mitattuna (presetti tai asetus, osuus yhdestä ytimestä): Juniper "Kaukainen tähti" 65 → noin 25 %, Rannikko 12 → 6 %.
- **Opittua:** SSE2:ssa ei ole lattiakäskyä, joten `std::floor` on kirjastokutsu. Sisimmässä silmukassa `(int64_t)`-muunnos on paljon kevyempi.
- SSE2-polut ovat käytössä kaikilla x64-kääntäjillä. Muilla (Apple Silicon) käytetään tavallista polkua.

## Seuraavat ehdokkaat (ei tehty)

1. **MS-20, MRG ja Big Muff / Octavia / TS808:** aika menee `tanh`- ja `asinh`-kutsuihin. Nopea likiarvo auttaisi, mutta muuttaa ääntä hieman, joten se vaatii kuuntelun.
2. **Stereopari muille suotimille** (IR3109, Polivoks, MS-20): VCS3:n malli kelpaa. Arviolta kolmannes pois raskaimmista, ei muutosta ääneen.
3. **Tangentti kerran peruskellon näytettä kohti** kaikissa klassikkosuotimissa: noin 5 %, ero ei kuulu.
4. **Spektriefektit:** oma FFT `std::complex`-tyypillä. Reaalisignaalin FFT puolittaisi muunnoksen työn.

Mittaamatta: RadioFx, Resonators efektiketjun ulkopuolella, rummut ja osa `syntikat/`-palikoista. Windowsin ja MSVC:n lukuja ei ole.

## Koko taulukko (optimointien jälkeen)

### Suotimet (stereo, yksi ääni, asetukset joka neljännellä näytteellä)

| Nimi | Kuorma % |
|---|---:|
| MS-20 (OTA) | 4.17 |
| MS-20 (Korg35) | 4.00 |
| VCS3 | 3.50 |
| IR3109 (Juno) | 3.20 |
| Wasp | 2.99 |
| Polivoks | 2.90 |
| Villapaita | 2.83 |
| MRG LPF/a | 2.40 |
| Kumiankka (303) | 1.74 |
| Kuikka LP | 1.69 |
| Katkarapu HP | 1.60 |
| Katkarapu BP | 1.59 |
| Katkarapu LP | 1.59 |
| Moog | 1.47 |
| Steiner-Parker | 1.27 |
| Z-plane | 1.02 |
| Serge VCFQ | 0.86 |
| Avaruusradio | 0.86 |
| SEM | 0.85 |
| Muovi Moog (2002) | 0.11 |
| Muovi 24 dB (2002) | 0.09 |
| Muovi 12 dB (2002) | 0.08 |

### Efektit (stereo, oletusnupit, määrä 0,6)

| Nimi | Kuorma % |
|---|---:|
| VÄRI: Octavia | 4.03 |
| VÄRI: Big Muff | 3.97 |
| VÄRI: DS-1 | 3.47 |
| VÄRI: HM-2 | 3.42 |
| VÄRI: Nauha | 3.36 |
| VÄRI: TS808 | 2.77 |
| VÄRI: RAT | 2.69 |
| KAIKU: Huone | 2.63 |
| KAIKU: Spektrikaiku | 2.59 |
| OUTO: Modeemi | 2.42 |
| VIIVE: Ilmakehä | 2.23 |
| KAIKU: Jousi | 2.20 |
| VIIVE: Spektriviive | 2.13 |
| KAIKU: Meri | 2.07 |
| VIIVE: Sointuviive | 1.98 |
| VÄRI: Fuzz Face | 1.97 |
| KAIKU: Tumma tähti | 1.95 |
| OUTO: Varjo | 1.77 |
| KAIKU: Katedraali | 1.71 |
| OUTO: Kuiskaaja | 1.67 |
| KAIKU: Toisaalla | 1.67 |
| KAIKU: Luola | 1.62 |
| KAIKU: Sali | 1.57 |
| KAIKU: Kuorokaiku | 1.50 |
| VÄRI: Klon | 1.45 |
| KAIKU: Valo | 1.43 |
| VÄRI: Taittaja | 1.38 |
| KAIKU: Kukinta | 1.36 |
| KAIKU: Musta aukko | 1.32 |
| VÄRI: Distortion+ | 1.23 |
| KAIKU: Turpoama | 1.10 |
| VIIVE: Diffuusioviive | 1.06 |
| OUTO: Pakkaus | 1.02 |
| VIIVE: Parviviive | 1.01 |
| LIIKE: Ensemble | 0.99 |
| VÄRI: Bittimurska | 0.96 |
| VÄRI: Muotoilija | 0.93 |
| OUTO: Elämä | 0.85 |
| VIIVE: Luotain | 0.78 |
| VIIVE: Kasetti | 0.76 |
| VÄRI: Putki | 0.74 |
| LIIKE: Kiertorata | 0.70 |
| VIIVE: BBD | 0.67 |
| VIIVE: Rakeviive | 0.61 |
| OUTO: Tulivuori | 0.56 |
| VIIVE: Sadekone | 0.55 |
| LIIKE: Taajuussiirto | 0.54 |
| VÄRI: Muuntaja | 0.52 |
| LIIKE: Phaser | 0.50 |
| LIIKE: Autowah | 0.42 |
| VÄRI: Konsoli | 0.38 |
| LIIKE: Juno-chorus | 0.35 |
| VIIVE: Ping-pong | 0.31 |
| KAIKU: Levy | 0.30 |
| LIIKE: Flanger | 0.27 |
| LIIKE: Binauraali | 0.26 |
| VIIVE: Digiviive | 0.25 |
| OUTO: Raepilvi | 0.25 |
| VÄRI: Kompressori | 0.23 |
| OUTO: Kielipari | 0.23 |
| LIIKE: Moodiresonaattori | 0.22 |
| OUTO: Sointukielet | 0.21 |
| LIIKE: Pumppu | 0.17 |
| OUTO: Venytys | 0.16 |
| OUTO: Raesirpaleet | 0.14 |
| LIIKE: Trancegate | 0.11 |
| OUTO: Raerytmi | 0.06 |
| OUTO: Hajoava silmukka | 0.04 |

### Syntikkapalikat (kuusi nuottia, oletukset)

| Nimi | Kuorma % |
|---|---:|
| Usva | 6.20 |
| Kupla | 4.31 |
| Voimala | 3.13 |
| Jaa | 2.31 |
| Skanneri | 1.49 |
| Pulsari | 1.02 |
| Putki | 0.33 |
