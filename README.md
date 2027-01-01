# Kirjasto

[Pluginien UI-ohje](docs/PluginUI.md) · [Siirtymäsuunnitelma](docs/PluginUI-migraatio.md) · [Galleria](examples/ui/) · [Ohje tekijöille](AGENTS.md)

[Miksauksen yhteiset mittarit, dynamiikka ja kuuntelu](docs/Miksaus.md)

Yhteiset suotimet, efektit ja rakennuspalikat omiin VST-syntikoihin (Kulmahiomakone, Happo, Rannikko …).
DSP on C++17-otsakkeissa ilman JUCE-riippuvuutta. Käyttöliittymä on erikseen hakemistossa `include/ui/`. Kirjasto yhdistää aiemman
`filtteri`-repon ja Happon efektiketjun.

## Käyttö plugineissa

Lisää kirjasto syntikkarepoon git-submodulena ja `include/` hakupolkuun:

```sh
git submodule add https://github.com/s2000591/kirjasto lib/kirjasto
```

```cmake
target_include_directories(Plugin PRIVATE lib/kirjasto/include)
```

Lisää GitHub Actionsin checkout-vaiheeseen `submodules: true`. Kirjaston päivitys syntikkaan:
`git submodule update --remote lib/kirjasto`, minkä jälkeen commit.

## Kuorma ja laatutilat

- [Kuorma](docs/Kuorma.md): kaikkien suotimien ja efektien mitattu kuorma, tehdyt optimoinnit ja seuraavat ehdokkaat.
- [Säästötila soitossa, täysi laatu renderöinnissä](docs/Laatutilat.md): ohje kaikille plugineille, ja milloin huono laatu on osa soundia.
- Mittaukset ja vertailut: [suotimien parannus](docs/suotimien-parannus.md), [MRG LPF/a demovideosta](docs/mrg-lpfa.md), [kaikujen kalibrointi](docs/kaikujen-kalibrointi.md) ja [Surge XT -vertailu](docs/surge-xt-vertailu.md).
- `Suodin::processPair` laskee vasemman ja oikean samalla kertaa. Käytä sitä stereossa kahden `process`-kutsun sijaan.

## Turvaketju (`SafetyChain.h`, nimiavaruus `kh`)

`kh::SafetyChain` ajetaan aina viimeisenä `processBlock`issa, eikä sitä voi ohittaa:
NaN/inf-vahti (rikkinäinen näyte → hiljaisuus ja tilat nollaan) → DC-esto (~5 Hz) →
limitteri (katto −1 dBFS, välitön isku, ~80 ms palautuminen, yhteinen vahvistus molemmille
kanaville) → kova leikkuri ±1.0. Käyttö: `prepare(fs)`, `process(l, r, n)`.

## Käyttöliittymä (`include/ui`, nimiavaruus `kh::ui`, vaatii JUCEn)

Uusiin plugineihin [PluginSurface, standarditeemat ja Original](docs/PluginUI.md). Vanhojen pluginien siirto tehdään yksi kerrallaan.

| Tiedosto | Mitä |
|---|---|
| `PluginSurface.h` | Kehys: teema, koko, ohjelmavalikko ja asetukset (`Attic Workshop/PluginUI`) |
| `ThemeKit.h` | Kuusi standarditeemaa, alueiden sävyt ja kontrastin laskenta |
| `Teemat.h` | Pumin 17 teemaa Original-näkymien värivaihtoehdoiksi |
| `Texts.h` | Kehyksen tekstit suomeksi ja englanniksi |
| `EffectView.h`, `EfektiPaneeli.h` | Efektien näytöt ja syntikoiden efektimoduulin paneeli |

Isompi tooltip (17 pt, enintään 520 px leveä, vasemmalle tasattu). JUCEa käyttävät vain `ui/`-kansion tiedostot: LookAndFeel kutsuu `kh::ui::tooltipBounds` ja `kh::ui::drawTooltip`
(ohje tiedoston alussa).

## Suotimet (`KhFilters.h`, `AvaruusradioFilter.h`, nimiavaruus `kh`)

| Luokka | Esikuva | Luonne |
|---|---|---|
| `kh::KatkarapuFilter` | Crazy Chicken **Shrimpy** | Multimode SVF (LP/BP/HP yhtä aikaa), resonanssi painottuu kevyesti keskitaajuuksille ja itseoskilloi koko alueella, särö suodattimen *sisällä*; Driven yläpäässä (yli ~0.4) taittuva, rahiseva reuna |
| `kh::VillapaitaFilter` | Dwyfor Tech **Pas-Isel** | 4-napainen alipäästö, jokaisella navalla oma diodimainen epälineaarisuus ja pieni virityspoikkeama, soft-clip-diodit resonanssisilmukassa (Korg MS -tyyliin); pieni tulovahvistus = siisti, iso = pureva (herää noin 0.75:stä). Basso säilyy resonanssin alla ja resonanssi laulaa myös täydellä vahvistuksella |
| `kh::KumiankkaFilter` | Roland **TB-303** | Diodiporras: neljä toisiaan kuormittavaa napaa (ei puskureita), pyöreä ja kumimainen leikkaus. Basso ohenee resonanssin noustessa, resonanssi soi pitkään mutta ei itseoskilloi, ja matalilla cutoffeilla se on heikompi. Drive (ei 303:ssa) kuumentaa diodeja |
| `kh::MuoviFilter` | 2000-luvun alun **SynthEdit- ja freeware-suotimet** | Tahallisesti "muovinen" aikakauden suodin vertailukohdaksi ja omaksi soundikseen: float-tarkkuus, ei ylinäytteistystä, kertoimet vain 32 näytteen välein 44,1 kHz:llä eli ≈0,73 ms (sama aika myös ylinäytteistettynä; porrastus kuuluu modulaatiossa), ei epälineaarisuutta ytimessä ja kova digitaalinen leikkaus lopussa. Tilat: RBJ-biquad 12 dB (suora muoto, Q-nuppi 0,7–12,7), kaksi samaa biquadia 24 dB:ksi (kapea, lasinen piikki) ja musicdsp.org:n kuuluisa "Moog VCF" (yksikköviive takaisinkytkennässä, kuutiollinen leikkaus vain lopussa). Testi `tests/muovi_test.cpp` |
| `kh::AvaruusradioFilter` | "Avaruusradio" (Paratek, Oxymoron) | Formanttisuodatin (suomen vokaalit a–ä–e–i–y–ö–o–u), satunnainen tavu-/sanagenerointi "mutinaksi" ja huonosti kuuluva radio: SSB-virityksen ryömintä, kaistanrajaus, häipymät, rätinä, vihellys |

| `kh::KuikkaFilter` | oma kokeilu (ei esikuvaa) | 4-napainen alipäästö, jonka resonanssi on kaksi huippua kvintin päässä toisistaan (cutoff ja 2/3 siitä). **Varjo** tuo niiden erotusäänen (cutoff / 3): ohut ääni saa pohjan takaisin, kun cutoff on 3 × nuotin taajuus. Ei itseoskilloi. Omassa headerissaan `Kuikka.h`, ohje [docs/kuikka.md](docs/kuikka.md) |

`AvaruusradioFilter` on omassa headerissaan: `include/AvaruusradioFilter.h`.

**Suodinvalitsin** (`Suotimet.h`, `kh::Suodin`): kaikki suotimet yhden `setType` / `set (cutoff, reso, drive, luonne, analog)` /
`process` -rajapinnan takana, tasot sovitettuina (saha, reso 0,3, cutoff 1,2 kHz: −15…−17 dB rms; testi `tests/suotimet_test.cpp`).
Tyyppien järjestys on pysyvä, uudet lisätään loppuun. Kuikka LP on tyyppi 21: LUONNE = Varjo, ja
`kh::Suodin::kuikkaCutoff (nuottiHz)` antaa cutoffin, jolla Varjo syttyy.

Shrimpy- ja Pas-Isel-moduleista ei ole julkista kytkentäkaaviota, joten nämä ovat
valmistajien kuvauksiin perustuvia luonnemalleja, eivät piiriemulaatioita. Myös Kumiankka on
luonnemalli (kytketty diodiporras), ei 303:n piiriemulaatio.

**Villapaidan acid-tila** (`setAcid(0..1)`): 0 = Pas-Isel-luonne bittitarkasti ennallaan,
1 = 303-henkinen: basso ohenee resolla, resonanssi jää juuri itseoskilloinnin alle ja yksi
napa laskee muita alemmas (loivempi, pyöreämpi leikkaus). Väliarvot liukuvat.

Katkarapu, Villapaita ja Kumiankka ajetaan sisäisesti 2× ylinäytteistettynä. Viive: `latencySamples()` (15 näytettä).

**Lo-fi suotimen ytimessä** (`setLofi(bitit, taajuus, aliasointi)`, kaikki 0..1, Katkarapu, Villapaita ja Kumiankka):
ydin lasketaan alennetulla näytetaajuudella (taajuus 1 = 1/64) ja sen tilat kvantisoidaan (bitit 1 = 3 bittiä),
joten itse resonanssi särkyy ja porrastuu digitaalisesti. Aliasointi 0 = tulo suodatetaan ennen harvennusta
(4-napainen Butterworth), 1 = paljas laskostuminen (mitattu: 9 kHz → 3 kHz, kun ydin on 1/8). Kaikki nollassa =
bittitarkasti alkuperäinen suodin. Testi `tests/chip_lofi_test.cpp`.

## Efektit (`Fx.h`, nimiavaruus `kfx`)

| Luokka | Mitä | Säätimet |
|---|---|---|
| `kfx::Dist` | Särö, 2× ylinäytteistetty: **RAT**, **Overdrive** (Tube Screamer: vain 720 Hz:n yläpuoli säröytyy), **Fuzz** (Big Muff: kaksi astetta ja keskikuoppa), **Taittaja** (sinitaittaja), **Bittimurska** (näytetaajuus ja bitit alas) sekä pedaalimallit (alla). Lisäksi **säröä ajava kaista**: Fokus ohjaa vain kaistan (korostettuna) säröön, ja loppu kulkee puhtaana rinnalla | `set(särö, sävy, mix, tyyppi, kaistaHz, fokus)`, viive `Dist::latency()`, nimet `distTypeName(t)` |
| `kfx::Eq3` | Low shelf 120 Hz, keski 800 Hz, high shelf 3,5 kHz. Täysin ohi, kun kaikki ovat 0 dB | `set(basso, keski, kirkkaus)` (dB) |
| `kfx::Phaser` | 6 allpass-vaihetta, pyyhkäisy 200 Hz – 4 kHz, LFO isännän neljäsosista | `set(määrä, nopeusIndeksi, feedback)`, `process(x, ppq)` |
| `kfx::Multiband` | 3 kaistaa (LR4, 150 Hz / 2,5 kHz, summautuu tasaiseksi), OTT-tyyppinen alas- ja ylöspäin kompressio kahdella nupilla | `set(puristus 0..1, kiljunta -1..1)` |
| `kfx::Spring` | Jousikaiku (Easelin henkeen): dispersio-allpassit viiveen silmukassa, stereo | `process(l, r, määrä)`: lisää kaiun, kuiva säilyy |
| `kfx::Exciter` | 80-luvun Korg/Aphex-henkinen exciter: ylä-äänet (oletus yli 3 kHz) säröytetään epäsymmetrisesti ja lisätään ohueksi kiilloksi ("sihinä"). 0 = täysin ohi | `set(määrä, Hz)`, `process(l, r)` |
| `kfx::Ensemble` | Kolmen moduloidun viiveen kuoro kanavaa kohti, hidas + nopea LFO (string machine -henkinen): leveys ja massiivisuus. 0 = täysin ohi | `set(määrä)`, `process(l, r)` |
| `kfx::Svf`, `kfx::Biquad`, `kfx::Lp1` | Rakennuspalikat: TPT-SVF (LP/BP/HP), RBJ-hylly ja -piikki, yksinapainen alipäästö | |

### Pedaalimallit (`kfx::Dist`)

Kytkentöjen suotimet (kulmataajuudet komponenttiarvoista) ja leikkaustapa, tasot säädetty korvalla
noin RATin tasolle. Uudet tyypit lisätään aina listan loppuun, joten vanhat numerot pysyvät.

| Tyyppi | Esikuva | Mitä mallissa on | Sävy-nuppi |
|---|---|---|---|
| `dTs808` | Ibanez TS808 | Diodit op-ampin takaisinkytkennässä (pehmeä, kompressoiva), vahvistus vain 720 Hz:n yläpuolella eli basso kulkee puhtaana, 51 pF tummentaa drivea nostettaessa | 723 Hz:n sävyverkko → diskantti |
| `dMuff` | EHX Big Muff Pi | Kaksi transistorileikkuria peräkkäin, 470 pF:n tummennus | 400 Hz LP / 1,2 kHz HP ristiin: keskellä syvä keskikuoppa |
| `dDs1` | Boss DS-1 | Diskanttia korostava transistoriesiaste, kovat diodit maahan | 234 Hz / 1 kHz ristiin |
| `dDistPlus` | MXR Distortion+ | 741 (kaista kapenee vahvistuksella), vahvistus 720 Hz:n yläpuolella, germaniumdiodit maahan | alipäästö |
| `dFuzzFace` | Dallas Arbiter Fuzz Face | Valtava vahvistus, epäsymmetrinen leikkaus (parilliset yläsävelet) | **Bias**: alhaalla hiljaiset kohdat pätkivät ja rätisevät |
| `dOctavia` | Tycobrahe Octavia | Tasasuuntaus nostaa oktaavin, perään fuzz | alipäästö |
| `dHm2` | Boss HM-2 | Kaksi kovaa leikkausastetta | nostaa yhtä aikaa 100 Hz:n ja 1,4 kHz:n aluetta ("moottorisaha") |
| `dKlon` | Klon Centaur | Puhdas signaali sekoitetaan germaniumleikattuun; särön kasvaessa puhdasta vähemmän | diskantti |

## Oskillaattorit ja Juno-chorus (`Supersaw.h`, `JunoChorus.h`, nimiavaruus `kfx`)

Alun perin [Juniperistä](https://github.com/s2000591/juniper).

| Palikka | Mitä |
|---|---|
| `kfx::Supersaw` | Roland JP-8000 -henkinen supersaha: 7 PolyBLEP-sahaa (yhden näytteen viive), JP:n epäsymmetriset virityssuhteet ja Szabon tasokäyrät keskisahalle ja sivuille. Detune-käyrä on alussa loiva ja lopussa jyrkkä, vaiheet juoksevat vapaasti, ja hard sync tuetaan. `reset(siemen)`, `set(detune, mix)`, `tick(f/fs [, syncD])`. `setAliasing(true)` = JP-tila: naiivit, laskostuvat sahat ja JP:n ylipäästö perustaajuudella (alkuperäisen "ilmava" kirkkaus) |
| `kfx::JunoChorus` | Juno-60:n chorus: BBD-viive, kolmio-LFO, kanavat vastakkaisissa vaiheissa, kaistarajattu ja kevyesti kyllästetty märkä haara. Tilat 0 pois, 1 = I (0,51 Hz), 2 = II (0,86 Hz), 3 = I+II (9,75 Hz:n värinä). `prepare(fs)`, `setMode(m)`, `process(l, r)` |

Testi: `tests/supersaw_test.cpp`.

## West Coast -palikat (`WestCoast.h`, nimiavaruus `kfx`)

Alun perin [Rannikko](https://github.com/s2000591/wc)-syntikasta.

| Palikka | Mitä |
|---|---|
| `kfx::VactrolLpg` | Lowpass gate: vaktroolimalli (syttyy noin 0,4 ms:ssa ja palautuu sitä hitaammin, mitä pimeämpi se on). Ohjaa samaan aikaan 2-napaista alipäästöä ja voimakkuutta, tilat Combi/LP/VCA. `control(fs, decay, tila)` ohjausnopeudella, `process(x, ohjaus 0..1, tila, reso)`. Tulon pehmeä kyllästys toimii peruskellolla ja laskostaa kirkkaalla tulolla: ylinäytteistävä käyttäjä asettaa `inputSat = false` ja kutsuu `softSat()` ylinäytteistettynä ennen desimointia (Rannikko v0.3) |
| `kfx::sinFold(x, määrä, symmetria)` | Buchla 259 -henkinen sinitaittaja. Määrä 0 palauttaa x:n sellaisenaan |
| `kfx::Decim2` | 2×-desimaattori, sama halfband kuin `kh::Oversampler2x` mutta laskee vain nollasta poikkeavat kertoimet (noin 2× nopeampi). 4× = kaksi peräkkäin |
| `kfx::sinPh(vaihe)` | Nopea sini vaiheesta 0..1 (virhe < 2e-4) |

## Resonaattorit (`Resonators.h`, nimiavaruus `kfx`)

Alun perin [Kielestä](https://github.com/s2000591/kieli) ja [Kellosta](https://github.com/s2000591/kello).

| Palikka | Mitä |
|---|---|
| `kfx::KsString` | Karplus–Strong-kieli. Viritys tarkka koko alueella (testissä 41 Hz – 3,5 kHz alle 0,1 senttiä): allpassin murto-osaviive ratkaistaan tarkasti perustaajuudella ja silmukkasuotimen vaihe kompensoidaan. Vaimennus rajoitetaan niin, että korkeatkin nuotit soivat. `tuneTo(f, g, vaimennus)`, `tick(heräte, ruoste)` |
| `kfx::materialTables()`, `kfx::modeRatio(materiaali, k)` | 32 moodin suhteet: Kieli (harmoninen), Puu (vapaa sauva), Kello (kirkonkello), Lasi (pyöreä levy). Väliarvot liukuvat logaritmisesti |
| `kfx::ModalResonator` | **Efekti**: mikä tahansa ääni materiaalin moodien läpi (rummut, plingit, padit). `set(taajuus, materiaali 0..3, decay s, vaimennus, kirkkaus, venytys, moodeja, mix)`, `process(l, r)` |
| `kfx::StringResonator` | **Efekti**: ääni kahden kielen läpi (oikea hieman ylempänä = leveä kuoro), valinnainen ruoste silmukassa. `prepare(fs, alin Hz)`, `set(taajuus, decay s, vaimennus, detune senttiä, ruoste, mix)`, `process(l, r)` |
| `kfx::Tulivuori` | **Efekti**, Patching Panda **Etna** -henkinen (4.12.2026): kolme resonanssisuodinta (resonanssi 0,7 → ~400 Q, yläpäässä soi kuin kello), tila liukuen LP → BP → HP → lovi. **Makro** liukuu jopa 8 tallennetun tilan läpi (taajuudet logaritmisesti), **askeltila** hyppää tilasta toiseen säädettävällä liu'ulla, `advance()` askeltaa kellolla. Valmiit tilasarjat `loadBank`: **Laava**, **Vokaalit** (a–e–i–o–u-formantit), **Kellot**, **Sointu** (Am–F–C–G) ja **Kuilu**. Rinnakkain tai sarjassa, drive, stereoleveys (viritysero), MIDI-seuranta (`setFollow`) |

```cpp
kfx::Tulivuori etna; etna.prepare (fs); etna.loadBank (1);   // Vokaalit
etna.setMacro (m);            // 0..1: a → e → i → o → u
etna.setStepMode (false); etna.setGlide (0.05); etna.setDrive (0.3); etna.setSpread (0.4); etna.setMix (1.0);
kfx::Tulivuori::Tila t = etna.state (0); t.hz[1] = 1300; etna.setState (0, t);   // omat tilat, setStates(n)
etna.process (l, r);
```

## PLL-palikat (`pll/`, nimiavaruus `pll`)

Kopio [pll](https://github.com/s2000591/pll)-repon tiedostoista `core/pll/Util.h`, `Filter.h` ja `Pll.h`
(commit 412ab81), samoilla include-poluilla (`#include "pll/Filter.h"`). Muutokset tehdään ensin
pll-repoon ja kopioidaan tänne.

| Palikka | Mitä |
|---|---|
| `pll::LadderFilter` | 4-napainen ZDF-porrassuodin, Xpander-tyylinen napojen miksaus: LP4, LP2, BP4, BP2, HP4, HP2, Notch2, Notch4, 2P–4P. Saturaatio silmukassa, Grit = kytkinkondensaattorisuotimen näytteistys ja kellovuoto (karheus matalilla cutoffeilla) |
| `pll::Pll` | Vaihelukittu silmukka: lukittuu taajuuteen ref × Multiply / Divide, vertailijana Edge (4046 PC2) tai XOR (PC1). Track Speed, Damping ja Chaos (silmukka luistaa ja sirisee) |

## Radio (`radio/InterstellarRadio.h`, nimiavaruus `radio`)

Kopio [radio](https://github.com/s2000591/radio)-repon DSP-ytimestä (commit 246300a). Schlappi
Interstellar Radio -henkinen "rikkinäinen siirtolinja": deltamodulaattori → 1-bittinen pulssijono
(Häiriö kääntää bittejä) → vastaanotin omalla kellollaan (Delta / Adaptiivinen / Suora / Resonoiva).
Kun kellot eroavat, syntyy laskostumista, bittimurskaa ja FM:ää; ilman tuloa Bias tekee siitä
oskillaattorin. Muutokset tehdään ensin radio-repoon ja kopioidaan tänne.

## Klassikkosuotimet (`Classics.h`, nimiavaruus `kh`)

Tunnettujen ja persoonallisten analogisuotimien mallit. Ne seuraavat piirien rakennetta: epälineaarisuus on
piirin omissa kohdissa (asteissa, takaisinkytkennässä, integraattoreissa, kiskoissa), ei pelkkää säröä perään.

| Luokka | Esikuva | Luonne |
|---|---|---|
| `kh::MoogLadder` | Moog-transistoriporras | Huovilaisen epälineaarinen malli: 24 dB/okt, tanh jokaisessa asteessa, puolen näytteen takaisinkytkentä. Basso ohenee resolla, lämmin ja tukeva |
| `kh::SemSvf` | Oberheim SEM | 12 dB tilamuuttuja, jatkuva LP → lovi → HP (`setMorph`), BP (`setMode(200)`). Pehmeä, ei kirku eikä itseoskilloi |
| `kh::Korg35` | Korg MS-20 | Sallen–Key, rajoitin takaisinkytkennässä (signaalitie lineaarinen, joten resonanssi säilyy kovallakin tulolla). LP (0) ja HP (1). `setVariant(0)` = vanhempi Korg35 (pehmeä rajoitus, kohisee), `setVariant(1)` = uudempi OTA (resonanssi noin 5 dB kovempi, lähtöaste leikkaa rosoisesti, kun resonanssi osuu mataliin harmonisiin). `ClassicFilter`issa tyypit `cMs20` ja `cMs20Ota`. Viritetty 4.12.2026 äänitteestä, jossa samat nuotit soivat kummallakin suotimella: resonoivan harmonisen vahvistus ja kyllästystaso osuvat muutaman dB:n sisään. Nimellistaso: tulon huippu noin 1 |
| `kh::Ir3109` | Roland Jupiter-8 / Juno-106 | OTA-porras (tanh erotuksesta), osittainen bassokompensaatio: silkkinen, basso säilyy paremmin kuin Moogissa. Versio 2 (5.12.2026): viiveetön rakenne, joten resonanssi ja viritys pysyvät koko alueella ja suodin itseoskilloi 16 kHz:iin asti (ennen resonanssi hiipui cutoffin noustessa) |
| `kh::MrgLpfA` | MRG Synthesizers MRG LPF/a (AS3320) | "18 dB + 6 dB": kolme napaa samassa kohdassa ja neljäs oktaavin ylempänä, joten polvi on loivempi kuin 24 dB:n portaassa. Ei bassokompensaatiota: resonanssi laskee päästökaistaa (noin −13 dB demon asetuksella). `setDrive` = moduulin GAIN: tuloaste kyllästyy nopeasti ja epäsymmetrisesti, jolloin lähtötaso lukittuu, basso palaa ja resonanssi loivenee. `setCutoff` = resonanssin taajuus, itseoskilloi noin resonanssista 0,93 ylöspäin. `ClassicFilter`issa tyyppi `cMrgLpfA`. Mitattu 5.12.2026 demovideon äänestä (saha-bassolinja, sovitus nuotti kerrallaan, virhe noin 1 dB). Neljännen navan etäisyyttä ei voinut mitata äänitteestä (sovitusvirhe sama suhteilla 1–30), joten oktaavi on perusteltu arvaus: vakio `kFar`. Nimellistaso: tulon huippu noin 1 |
| `kh::Polivoks` | Polivoks (1982) | Operaatiovahvistinintegraattorit, joiden nopeus on rajallinen ja jotka törmäävät kiskoihin: resonanssi rämisee ja ryskää. LP (0), BP (1). Versio 2: TPT-tilamuuttuja, nopeusrajoitus pehmeällä polvella |
| `kh::Wasp` | EDP Wasp | CMOS-invertterit (CD4069) integraattoreina, epäsymmetrinen siirtokäyrä: hapan, ohut, surisevan ilkeä. LP/BP/HP/lovi. Versio 2: TPT-tilamuuttuja, käyrät ratkaistaan implisiittisesti, itseoskillointi osuu cutoffiin (ennen 10 kHz soi 7,4 kHz:ssä) |
| `kh::SteinerParker` | Steiner-Parker Synthacon | Diodit resonanssisilmukassa, takaisinkytkentä yli ykkösen: aggressiivinen, kirkuva itseoskillointi. LP/BP/HP. Versio 2: TPT-tilamuuttuja |
| `kh::Vcs3` | EMS VCS3 | Kytketty diodiporras, AC-kytketty ohut lähtö, tavallista suurempi ajelehtiminen, itseoskilloi siniä. Versio 2: implisiittinen kolmidiagonaalinen ratkaisu 2x-kellossa (ennen eksplisiittinen 8x), kuorma noin puolet |
| `kh::ZPlane` | E-mu Z-plane (Morpheus) -henkinen | [Z-plane 3](docs/zplane.md) sisältää 30 mallia. Alkuperäiset 0–10 säilyvät (Vokaali A-U, Faasari, Kampa-kello, Puhelin-ilma, Lihava basso, Vesipisara, Metallikello, Dissonanssi, Harmoninen kampa, Partaterä, Radiokaaos). Mallit 11–29 lisäävät Y-akselin, mm. Spektrihissi, Sointupilvi, Kissan suu ja Peltipurkki. Valitse `Suodin::setZPlane(malli, y)` ennen `set`-kutsua. Luonne ohjaa X-akselia. Seitsemän osaa, taajuussiirto, resonanssi, drive ja 2× ylinäytteistys. |
| `kh::SergeVcfq` | Serge Variable Q VCF | Kaistanpäästöpainotteinen, Q 0,5–200, `ping()` soittaa suodinta kuin resonaattoria. BP/LP/HP/lovi |
| `kh::EnvFollower` | Mu-Tron III | Verhonseuraaja, joka antaa cutoffin siirron oktaaveina (myös alaspäin) |
| `kh::ClassicFilter` | kaikki yllä | Tyyppivalitsin (`setType`, järjestys pysyvä) ja `set(cutoff, reso, drive, tila, morph, analogisuus)` |

**Aito analoginen:**
- jokaisella instanssilla on oma komponenttihajonta (siemen `prepare(fs, siemen)`): napojen virityserot ±3 % ja hidas lämpöajelehtiminen
- `setAnalog(0..1)`: 0 = ideaalinen, 1 = vanha laite (VCS3 ajelehtii tarkoituksella muita enemmän)
- pieni kohinapohja, jotta itseoskillointi käynnistyy kuten oikeassa laitteessa
- 2x ylinäytteistys puolikaistasuotimella (estokaista vähintään 78 dB 28 kHz:stä ylöspäin), viive `latency()` = 31 näytettä (ennen 5.12.2026: 15). VCS3 ja Polivoks ovat oletuksena 4x (viive 37); `setOversampling(4)` tai `ClassicFilter::setHq(true)` kytkee 4x:n muillekin (kuorma noin kaksinkertainen). Z-plane on 2x (ennen peruskellossa, viive 0)

**Audio-FM:** `process(x, fmOkt)` moduloi cutoffia oktaaveina näyte kerrallaan, eli ääninopeuksinen
cutoff-FM toimii kaikissa.

Mitattu (testi `tests/classics_test.cpp`): itseoskillointi osuu cutofflin 1000 Hz:ssä Moog 1000,
MS-20 1000, IR3109 962, MRG LPF/a 1000, Polivoks 998, Steiner-Parker 984, VCS3 998 ja Wasp 980 Hz, ja 8 kHz:n
cutoffilla IR3109, Wasp, Steiner-Parker, VCS3 ja MRG LPF/a soivat 4 %:n sisällä. Suoritinkuorma on 0,3–4,0 %
instanssia kohti (48 kHz). Suodinten läpikäynti 5.12.2026 (mittaukset ennen ja jälkeen): `docs/suotimien-parannus.md`.

## Ikuinen nousija (`Riser.h`, nimiavaruus `kfx`)

`kfx::Riser` on Shepard–Risset-nousija: kahdeksan oktaavin välein olevaa kerrosta liukuu tasaisesti ylös tai alas. Niiden voimakkuus on Gaussin kello logaritmisella taajuusakselilla, joten kerros syntyy hiljaa alhaalta ja häipyy ylhäällä kuulumatta, ja korva kuulee loputtoman nousun. Lähteitä on kolme, ja niitä voi sekoittaa:

- **sävy**: kerrosten sinit. Kirkkaus lisää kolmannen yläsävelen, jolloin väri on sahamaisempi.
- **kohina**: kohina kerrosten kaistanpäästöjen läpi, eli loputon suhina ylös.
- **tulo**: mikä tahansa ääni samojen kaistanpäästöjen läpi, eli loputon suodinpyyhkäisy esimerkiksi syntikkamattoon.

```cpp
#include "Riser.h"
kfx::Riser r;
r.prepare(sampleRate);
//     nopeus (okt/s, − = alas)                   keskikohta Hz, leveys okt, sävy, kohina, tulo, Q, kirkkaus
r.set(kfx::Riser::octavesPerSecond(bpm, 4.0), 600.0, 1.4, 0.0, 1.0, 0.0, 0.5, 0.0); // 1 oktaavi / 4 tahtia
r.process(inL, inR, outL, outR); // ulos tulee pelkkä nousija; kuivan kanssa sekoitetaan itse
```

Testi (`tests/riser_test.cpp`) tarkistaa, että nousunopeus on oikea, ettei kerroksen palatessa pohjalle synny naksahdusta (ylös, alas ja 4 okt/s) ja että kohina- ja tulolähteet toimivat. Sävyn voimakkuus pysyy kierroksen ajan ±0,1 dB:n sisällä.

## Rumpupalikat (`Drums.h`, nimiavaruus `kdrum`)

Alun perin Pum-rumpusyntikasta. Ei JUCEa.

| Palikka | Mitä tekee |
|---|---|
| `NoiseGen` | kahdeksan kohinatyyppiä samalla tasolla (tehollisarvo ~0,3): valkoinen, vaaleanpunainen, ruskea, **velvet** (yksi satunnaismerkkinen impulssi jaksoa kohti, terävä ja rapiseva), **rätinä** (pöly), **metalli** (808-hatin kuusi polyBLEP-kanttiaaltoa epäharmonisin suhtein), **NES-LFSR** pitkä ja lyhyt (lyhyt = 93 askeleen jakso, sävyllinen). `init(tyyppi, fs, siemen, velvetHz, rätinäHz, metalliHz, lfsrHz)`, `tick()` |
| `EnvPts`, `evalEnv`, `EnvTable` | piirrettävä murtoviivaverho: enintään 16 pistettä, jokaisella segmentillä käyrä (c > 0 = nopea muutos alussa, c < 0 = hidas). `EnvTable` = 256 askeleen taulukko äänisäikeeseen |
| `Crush` | bittimurska + näytetaajuuden pudotus (16 bittiä ja täysi taajuus = ohi) |
| `SmallRoom` | lyhyt neljän viiveen FDN-huone (koko, tummuus), portitettavaksi tai sellaisenaan |
| `DelayLine` | lyhyt viivelinja (kampa, Haas, viivekompensointi) |
| `Rng` | toistettava xorshift-satunnaisluku |

### Bassorummut (`Kicks.h`, `kdrum::Kick`)

Yksi bassorumpuääni, kahdeksan rungon mallia ja yhteinen ketju. Lasketaan 2× ylinäytteistettynä.

- **Mallit**: SINE, **909** (kolmio → muotoilu, mitattu Rob Royn 909-sarjasta: loppusävel ~49,4 Hz, alku ~270 Hz,
  TUNE-nuppi muuttaa vain pudotuksen aikavakiota 8–30 ms, DECAY-nuppi 80–635 ms; harmoniset H2 −28, H3 −20 dB,
  runko alkaa ~1,3 ms:n iskupulssin jälkeen; `tr909PitchTime()`, `tr909Decay()`), **808** (bridged-T: resonaattori,
  jota isketään), FM, **MEMBRANE** (ympyräkalvon moodit, aukollisen kalvon boom), **NES** (kolmiokanava, taajuus
  jaksorekisterin portain: `nesHz`), **GB** (aaltokanava, 4-bittiset taulukot, `gbHz`), **HARD** (polyBLEP-saha,
  kova särö: hardstyle, gabber).
- **Pitch**: kaksi pudotusta (Hz-lineaarinen eksponentti kuten 909:ssä) ja **FOLLOW**: sävel seuraa tasoa kuten
  kalvon jännitys, jolloin velocity muuttaa pudotusta luonnostaan. `snapHz` pyöristää tasavireiseen.
- **Isku** (PULSE, NOISE, IMPULSE, BEATER, **TICK** = sävelletty putoava tikki kuten 2010-luvun klikkikerros;
  `clickOffset` siirtää iskua rungon suhteen ±ms), **knock** (iskettävä resonanssi), **sub-häntä**, särö rungolle ja
  lähtöön (SOFT, TUBE, TAPE, FOLD, HARD), ylipäästö ja alipäästö, **rumble** (kaiku → alipäästö → duckaus).
- Testit: `tests/kicks_test.cpp` (loppusävel, 909:n pitch-verho mitattua vastaan, decay, choke, NES/GB-portaat, rumble).

### Percs.h: oheisrummut (`kdrum::Perc`)

Modaalisynteesi: isku herättää 1-16 vaimenevaa moodia, lisäksi kaistanpäästetty kohinapurske ja sävelverho.
14 mallia: KLOP (puupalikka), KLIP (klaavit), KLUP (vesipisara, sävel nousee), KLONK (peltipurkki), TOM, CONGA,
BONGO, TABLA (sävel liukuu ylös), COWBELL (808: kanttiaaltojen parittomat harmoniset moodeina kaistanpäästön läpi),
BELL (agogo), MARIMBA, TRIANGLE, SHAKER (hiukkaskohina) ja KELLO (Kello-syntikan modaalitaulukot
`kfx::modeRatio`: `Params::material` liukuu kielestä 0 puuhun 1, kirkonkelloon 2 ja lasiin 3; 16 moodia, SPREAD venyttää
suhteita, lyöntikohta kuten Kellossa). Yhteiset säätimet: sävel, decay, sävy, hajonta
(epäharmonisuus), materiaali, kapulan kovuus (rajataajuus ja iskun pituus), lyöntikohta, kohina, rulla (2-5 iskua,
lisätään moodeihin, joten edellinen soi yhä), elävyys (vaihtelu joka iskulla), leveys, särö, suotimet ja velocity.
`Perc::def(model)` antaa mallin oletukset isännälle. Testit: `tests/percs_test.cpp`.

### Sampler.h: rumpusamplerin ääni ja analyysi (`ksamp`)

`ksamp::Voice` soittaa `SampleData`a: alue, häivytykset, takaperin, sävel ja sävelverho, AHD-verho,
suodin (LP / HP / BP, verho, velocity), särö (soft, hard, fold) ja lo-fi. Pääominaisuus on **iskun ja rungon jako**
ajan mukaan kahdella lukupäällä (TIME: kummallakin oma taso, iskulla oma sävel ja ajoitus, kuuntelu erikseen; samoilla
asetuksilla tulos on täsmälleen alkuperäinen) tai taajuuden mukaan (FREQ: LR4-jakosuodin, ylä = isku, ala = runko).
Kummallakin osalla on oma ketju `ksamp::PartChain`: EQ (low shelf, peak, high shelf) → kompressori (kynnys, suhde,
attack, release, makeup; stereolinkki, pehmeä polvi) → clipperi (ajo, katto 0 dBFS). Neutraali ketju ohitetaan.

**Interpoloinnin laatukytkin** (`Params::interp`): `inNormal` = Hermite, `inHq` = ikkunoitu sinc (Kaiser β 8,
32 näytettä), jonka rajataajuus seuraa sävelsiirtoa, joten ylös viritetty kirkas sample ei laskostu (suodatus 3 oktaaviin
asti; laskenta noin 6× NORMAL sävel 0:lla ja kasvaa ylös viritettäessä), `inVintage` = näytteen toisto ilman
interpolointia (SP-1200- / Amiga-henkinen laskostuminen tarkoituksella). `ksamp::analyze` laskee huipun, RMS:n, DC:n, perussävelen (YIN) ja
transientin lopun (jakokohdan ehdotus). Ei JUCEa, ei varauksia äänisäikeessä. Käyttö: Pumin SAMPLE-generaattori.
Testit: `tests/sampler_test.cpp`.

### LogicRhythm.h: rytmejä Boolen logiikalla (`klogic::Machine`)

Biopower Audio Cerebellumin ja Xaoc Devicesin Leibniz-järjestelmän ideoista (ei kopio): kahdeksanbittinen laskuri
(lisäys, suunta, kierto, kääntö- ja säilytysmaskit), 3 × 4 -matriisi (rivit lukevat sarakkeet edelliseltä
askeleelta, sarakkeessa AND / XOR / OR, jakaja BIN / DIV / LATCH, NOT, FREE), toistuva kohina (LFSR 3–16 bittiä) ja
kahdeksan kaistaa (A op B, taso tai nouseva reuna, aksentti). Deterministinen, ei varauksia; `Machine::preview`
laskee kuvion etukäteen näyttöä varten. Käyttö: Pumin LOGIC-sivu (`docs/LOGIIKKA.md` Pumissa).
Testit: `tests/logic_test.cpp` (jakajat, matriisin viive ja logiikka, sana, reuna, LENGTH, LFSR:n jakso, preview = soitto).

### Snares.h: virveli (`kdrum::Snare`)

Virveli ilman näytteitä, reaaliaikaturvallinen (`prepare` → `trigger (Params)` → `tick`). Kuusi pyöreän kalvon moodia
(suhteet 1, 1,593, 2,136, 2,296, 2,653, 3,598), sävelen pudotus iskussa, matto suodatetusta kohinasta. Viisi
tavallisesta poikkeavaa ominaisuutta:

- **Ehdollinen matto** (`rattle`, `thresh`, `buzz`): matto rämisee vain, kun kalvon liike ylittää kynnyksen. Kova isku
  rämisee pitkään, hiljainen tuskin lainkaan. `buzz` sykkii räminää kalvon taajuudella.
- **ROM-virveli** (`bits`, `romRate`): koko ääni pidon ja kvantisoinnin läpi ilman jälkisuodinta.
- **Taputusvirveli** (`bursts`, `burstMs`): maton kohina 1–4 purskeena.
- **Viritetty virveli** (`semis`): rungon sävel puolisävelinä, matto pysyy paikallaan.
- **Lyöntikohta** (`position`, `rim`): keskellä ympyräsymmetriset moodit (tumma, kuiva), kehällä epäsymmetriset
  (soiva, ohut); `rim` lisää kanttilyönnin kolme korkeaa osasäveltä.

Testit: `tests/snares_test.cpp` (äärellisyys, ehdollisen maton riippuvuus iskun voimasta, viritys, lyöntikohta,
purskeet, ROM-pito, stereoleveys, release).

`Drums.h`: `NoiseGen`-tyyppi 8 on **909-metalli**: avoimen hatin ydin ilman iskua ja verhoa silmukkana
(`ensureMetalNoise()` rakentaa taulukon kerran, ei äänisäikeessä). Käyttö: taputus, jonka purskeet ovat metallia.

### 909-symbaalit ilman näytteitä (`kdrum::RomCymbal`)

TR-909:n hatit, crash ja ride ovat 6-bittisiä näytteitä oikeista symbaaleista, minkä takia useimmat
rumpusyntikat eivät saa niitä aikaan. `RomCymbal` tekee saman ketjun synteettisesti. Ketju on mitattu ja
kalibroitu oikeista 909-näytteistä, ja sävyä on säädetty kuuntelupalautteen mukaan (näytteitä ei ole repossa):

1. **Tiheä ydin** renderöidään kerran "ROMiksi":
   - 150–1000 vaimenevaa osasäveltä (avoin hatti 1000). Niitä on yläpäässä tiheämmin kuin alapäässä, kuten metallilevyssä,
     joten diskantti on ilmavaa eikä harvoja viivoja.
   - **Huojunta**: osasävelten voimakkuus aaltoilee, ja tarvittaessa myös taajuus vaeltaa. Mitattu: oikeiden
     909-symbaalien hieno spektri vaihtuu ~30 ms:n välein.
   - **Isku**: matala-keskialueen jysähdys ja kapulan napsahdus.
   - **Kukoistus**: 6–10 kHz nousee iskun jälkeen.
   - **Heilahdus**: kaistat aaltoilevat 3–8 Hz:n tahdissa.
   - Pehmeä **nousu**. Oikean avoimen hatin ensimmäiset ~2,5 ms ovat runkoa hiljaisempia.
2. **6-bittinen kvantisointi** täyteen skaalaan normitettuna, joten kohina hiljenee äänen mukana.
3. **Nollannen kertaluvun pito ilman rekonstruktiosuodinta.** Mitattu: hattien peilikuvat peilautuvat 15,79 kHz:n
   ympäri, eli ROM-taajuus on 31,57 kHz. Crash on 33,66 kHz TUNE-nupissa 4 ja ride 38,64 kHz nupissa 6.
   Peilikuvien taso vastaa pelkkää sinc-vaimennusta, eli 909:ssä ei ole suodinta niiden edessä.
4. **ROM loppuu**: avoin hatti 16 K näytettä = 519 ms, suljettu 8 K = 260 ms, crash ja ride 32 K
   (0,97 s ja 0,85 s kalibrointipisteissä).
5. Vasta sitten **VCA**. Hatit eksponentiaalisesti (decay-nupin mukaan, ks. `defaultDecay`), crash ja ride
   lineaarisesti nollaan. Crashin ja riden verho skaalautuu TUNE-nupin mukana täsmälleen kuten ROM, eli se kulkee
   samassa tahdissa.
6. **TUNE** (`setSpeed`, `tuneKnobSemis`): crash ja ride soitetaan nopeammin tai hitaammin, kuten 909:ssä. Nupin
   asento 0–10 → puolisävelet mitattu jokaisesta asennosta (crash −3,4 … +8,8, ride −6,4 … +6,7).

Toisto on 8× ylinäytteistetty ja desimoitu 192-tappisella FIR:llä, joten peilikuvat ovat oikeassa paikassa
eivätkä laskostu.

**Avoimen hatin pohjakohina (2.12.2026, kolmas kierros):** toinen, riippumaton 909-sarja (eri kone, neljä
decay-asentoa) paljasti, että spektrin verhokäyrä oli kohdallaan mutta kohinan *rakenne* ei. Mitattuna 60–460 ms:n
jaksolta, verho tasoitettuna:

| | oikea 909 | vanha malli | uusi malli | valkoinen kohina |
|---|---|---|---|---|
| hienospektrin tasaisuus 6–14 kHz (dB) | −5…−6 | −12…−13 | −4…−8 | −2,5 |
| osasävelten pysyvyys alle 7 kHz (korrelaatio jakson puoliskojen välillä) | 0,4 | 0,65–0,7 | 0,4–0,5 | 0 |
| sama 7–15 kHz | 0,2 | 0,6–0,7 | 0,05–0,2 | 0 |
| kaistojen verhon huojunta (dB) | 1,5–2,0 | 1,1–1,4 | 1,5–2,0 | 1,2–1,4 |

Vanha ydin oli siis liian harva ja liian vakaa: 250 tasaista siniä kuulostaa kellomaiselta urulta eikä sihinältä.
Oikeassa on tiheä, huojuva pohja ja sen päällä kymmeniä kapeita, voimakkaita osasäveliä (20–27 dB taustan
yläpuolella, ryppäinä 3,8–4,1, 5,0, 5,8–6,0 ja 6,8–7,5 kHz), jotka antavat hatille sen tunnistettavan sävelen.
Avoimessa hatissa on siksi nyt:

- **1000 moodia tasaisesti hertseittäin** (`density` 0; ennen 250, yläpää harvempi), huojunta 0,7 ja siitä puolet
  taajuusvaellusta, joten yläpään viivat eivät pysy paikallaan.
- **64 mitattua kiinteää osasäveltä** (`partials`, 1 = mitattu taso, 0 = pois): taajuus, taso ja oma vaimeneminen.
  Vain mitatut luvut, ei näytteitä.
- **Roiske** (`splash`): diskantti (yli 8 kHz) on ensimmäiset ~40 ms noin 4 dB rungon käyrän yläpuolella ja koko
  kaista ~2 dB (tasanne, ei eksponentti); katso neljäs kierros alla.
- Ytimen decay 0,82 s ja lievä `darken` (alle 3 kHz soi vähän pidempään), profiili sovitettu uudelleen.

Tekstuurivirhe (yllä olevien tunnuslukujen painotettu ero) putosi 15,5 → 1,2 ja spektriero kuudesosaoktaaveittain
viidessä aikaikkunassa 5,3 → 4,1 dB (kahden satunnaissiemenen välinen ero samalla mittarilla on 2,8 dB, eli
lähemmäs ei pääse kopioimatta yksittäistä näytettä). Hattien ROM-kello vaihtelee koneittain: tämä kone 30,55 kHz,
edellinen 31,57 kHz (0,57 puolisävelen ero); oletus on yhä 31,57 kHz, ja toisen saa `setSpeed (30550.0 / 31570.0)`.
Muut tyypit (suljettu, crash, ride) ovat ennallaan. ROMin rakennus kestää avoimelle hatille nyt ~50 ms.

**Avoimen hatin aluke ja häntä (2.12.2026, neljäs kierros):** kuulokekuuntelussa ero oikeaan kuului vielä alukkeessa,
ja malli kuulosti aavistuksen "akustisemmalta". Mitattu ja korjattu:

- **Alun muoto** (`Prof::onset`): oikea ei ala nollasta eikä nouse tasaisesti. Ensin heikko kosketus, ~0,75 ms:n
  kohdalla napsahdus, sitten ~5 dB vaimeampi jakso, ja runko hyppää täyteen ~3 ms:n kohdalla. Nousu on nyt tämä
  mitattu murtoviiva (ennen korotettu kosini 4 ms).
- **Roiske uusiksi:** edellinen yhden navan ylipäästö ei käytännössä tehnyt mitään (raja liian lähellä ROMin
  Nyquistia). Nyt 2-napainen ylipäästö 8 kHz ja tasanne `1 / (1 + (t/T)^6)`, T = 45 ms, sekä koko kaistan ~2 dB:n
  kohouma, joka alkaa vasta ~10 ms:n jälkeen (oikeassa taso pysyy iskun jälkeen hetken tasaisena 4–30 ms).
- **ROMin loivennus** (`romFlat`, dB/s; avoin hatti 12): oikeassa osasävelten ja pohjakohinan suhde pysyy samana
  alusta loppuun, mutta mallissa häntä muuttui kvantisointikohinaksi (hienospektrin tasaisuus 340–480 ms: oikea
  −5…−6 dB, malli −3 dB; 13–18 kHz:n taso hännässä 6–8 dB liikaa). 909:ssä verho tehdään 6-bittisen muunnoksen
  jälkeen, joten ROMiin tallennetaan loivemmin vaimeneva ääni ja soitto (`tick`) palauttaa vaimenemisen. Kokonaisverho
  ei muutu. Tämä on todennäköisin syy "akustiseen" vaikutelmaan: häntä oli kohinaisempi kuin oikeassa.
- **Matalien nopeampi vaimeneminen** (`Prof::lowFast`; korvattu viidennellä kierroksella kaistoittaisella sovituksella): 0,4–1,6 kHz oli mallissa iskun aikana
  4–8 dB liian hiljaa ja hännässä 3–6 dB liian lujaa, minkä takia isku kuulosti aavistuksen korkeammalta kuin oikea.
  Alle 1,8 kHz:n moodit ja osasävelet alkavat nyt voimakkaampina ja vaimenevat nopeammin (ero nolla 0,25 s:n
  kohdalla). Spektriero 3,85 → 3,15 dB (siementen välinen ero 2,8 dB).
- Taajuusvaelluksen osuus 0,5 → 0,8 (korvaa loivennuksen poistaman kohinan osasävelten välistä).

Alukkeen virhe (13 aikajaksoa 0–48 ms / 5 kaistaa × 6 aikaikkunaa, rms): 3,4 / – → 0,8 / 1,5 dB. Huipun ja rungon
suhde 14,5–15,5 → 16,5–18 dB (oikea 18,2). Spektriero 4,1 → 3,85 dB (viimeinen ikkuna 3,3 → 2,6), tekstuuri ~1,6.
Yksi tunnettu ero jää: 0,3–1,5 kHz on oikeassa 35–50 ms:n kohdalla ~3 dB koholla (muutaman matalan osasävelen
huojunta, joka riippuu vaiheista; mallissa vaiheet ovat satunnaiset).

Kooste, signaalitien kuvaus, työkalut ja avoimet kohdat: [docs/avoin-hatti-909.md](docs/avoin-hatti-909.md).

**Avoimen hatin häntä (2.12.2026, viides kierros):** kuuntelussa häntä toi vielä mieleen akustisen hatin ja ääni oli
aavistuksen ohut. Mitattu kolmasosaoktaaveittain seitsemässä aikaikkunassa (30–500 ms) ja korjattu:

- **Hännän diskantti oli kvantisointikohinaa.** Mallissa 12–16 kHz vaimeni hännässä vain 27–39 dB/s (oikeassa
  77–81 dB/s): 6-bittisen ROMin kohinalattia jäi soimaan tasaisena suhinana, kun itse ääni oli jo vaimennut sen alle.
  Loivennus `romFlat` 12 → 60 dB/s (ROM on lähes tasainen ja verho tehdään soitossa), jolloin lattia vaimenee äänen
  mukana. Loivennuksella 12 mittausta ei saatu sovitettua lainkaan, 35:llä ja 60:llä yhtä hyvin.
- **Kaistoittain mitattu vaimeneminen ja taso** (`Prof::meas`, `dr[18]`, `lv[18]`): yhden `darken`-eksponentin ja
  `lowFast`-korjauksen tilalla on kolmasosaoktaaveittain sovitettu vaimenemisnopeuden poikkeama ja satunnaisten moodien
  tasokorjaus (iteratiivinen sovitus oikeaan, 6 siementä). 0,4–2,5 kHz:n moodit nousivat 4–12 dB: tämä oli se ohuus.
  Ero oikeaan (17 kaistaa × 7 ikkunaa, rms) 3,0 → 2,0 dB; loppu on yksittäisten osasävelten huojuntaa.
- **Vaellus hertseinä vakio:** aiemmin moodien taajuusvaellus oli suhteessa taajuuteen, jolloin ylimmät kaistat olivat
  liian epävakaita ja alimmat liian vakaita. Nyt osasävelten pysyvyys täsmää joka kaistalla
  (0,33 0,38 0,50 0,25 0,19; oikea 0,37 0,37 0,45 0,25 0,18). FM-osuus 0,8 → 1,0, `darken` 0,15 → 0.

Spektrin painopiste ±250 Hz oikeasta kaikissa ikkunoissa, tekstuuri 1,3, spektriero 3,1 dB, aluke ennallaan (0,7 / 1,5 dB).

**Kalibrointi (1.12.2026, toinen kierros):** Rob Royn 909-sarja (1995, kuiva, 44,1 kHz, koko kaista 22 kHz:iin asti;
decay-nupin sarjat hateille, TUNE-sarjat crashille ja ridelle). Ensimmäisen kierroksen näytteet olivat 16 kHz:n
yläpuolelta 8–16 dB liian tummia, minkä takia heleys jäi vajaaksi. Mitattu ero (kolmasosaoktaavispektri 0,4–21 kHz /
4–30 ms:n verho, rms): suljettu 1,7 / 2,2 dB, avoin 2,9 / 1,3 dB, crash 2,5 / 0,7 dB, ride 3,0 / 1,4 dB. TUNE-nupin
muilla asennoilla crash 1,9–2,5 / 1,1–1,6 dB ja ride 2,5–3,8 / 2,0–2,2 dB, eli malli yleistyy.

```cpp
kdrum::RomCymbal hh;
hh.prepare (sampleRate);
auto s = kdrum::RomCymbal::defaults (kdrum::RomCymbal::tOpen);
s.tilt = 0.0; s.metal = -1; s.fmShare = -1;  // -1 = tyypin oletus
hh.build (s);                    // raskas (~10–100 ms): vain kun muoto muuttuu, mieluiten taustasäikeessä
bool lin; hh.setDecay (kdrum::RomCymbal::defaultDecay (s.type, lin), lin);
hh.setHighpass (300);
hh.setSpeed (std::exp2 (kdrum::RomCymbal::tuneKnobSemis (s.type, 5.0) / 12.0));  // TUNE (crash, ride)
hh.trigger (velocity);           // suljettu hatti: avoin.choke()
float y = hh.tick();
```

Reaaliaikainen käyttö: `RomCymbal::resolved (type)` antaa muodon, jossa tyypin oletukset ovat näkyvinä arvoina
(syntikan säätimiin). Rakenna ROM taustasäikeessä toiseen `RomCymbal`-olioon ja kopioi soittimeen
`copyRomFrom()`-kutsulla; `reserveRom()` varaa tilan etukäteen, jolloin kopiointi ei varaa muistia äänisäikeessä.

Muodon säätimet (kaikki `-1` = tyypin oletus):

| Säädin | Mitä |
|---|---|
| `tone`, `tilt`, `eq[18]` | profiilin siirto oktaaveina, kallistus dB/okt, lisä-EQ kolmasosaoktaaveittain |
| `metal` | osasävelet (1) vai kohina (0) |
| `modes` | osasävelten määrä: vähemmän = helisevämpi, enemmän = sihisevämpi |
| `shimmer`, `fmShare` | huojunnan määrä ja kuinka paljon siitä on taajuusvaellusta. 0,1 = vakaat, kirkkaat osasävelet, 1 = sihisevämpi |
| `hit`, `click`, `attack` | jysähdys, kapulan napsahdus, nousuaika (ms) |
| `bloom`, `swing`, `darken` | kukoistus, heilahdus, korkeat vaimenevat nopeammin |
| `coreDecay`, `romLen`, `romRate`, `bits` | ytimen decay, ROMin pituus, ROM-taajuus, bittisyvyys |
| `bell`, `seed` | riden kellon osasävelet, eri symbaali |

Kuuntelun perusteella kaikki nämä suunnat ovat käyttökelpoisia, ja ne saa säätimillä aikaan:
- kohinaisempi (`metal` 0,85, `fmShare` 1)
- puhtaat osasävelet (`metal` 1)
- vakaat ja kirkkaat (`fmShare` 0,1)
- helisevä (`modes` 100)
- kirkas (`tilt` +2,5)

Huom. toisen kalibrointikierroksen jälkeen oletukset ovat jo kirkkaammat, joten `tilt` 0 vastaa nyt oikeaa 909:ää.

## Kaiut (`Reverbs.h`, nimiavaruus `kfx`)

Seitsemän "outoa" kaikua ja viisi perusalgoritmia (alla). Oudot on tehty MusicRadarin jutun [*We tested 7 of the weirdest reverb plugins*](https://www.musicradar.com/music-tech/we-werent-going-to-make-just-another-reverb-that-would-be-boring-we-tested-7-of-the-weirdest-reverb-plugins)
ja Artists in DSP:n MYONin julkisten kuvausten pohjalta. **Ne ovat omia algoritmeja, eivät kopioita.**
Alkuperäisten koodia tai sisäistä toteutusta ei ole nähty, joten ääni on samaa henkeä, ei sama. Ei JUCEa.

| Luokka | Esikuva | Mitä tekee |
|---|---|---|
| `kfx::Toisaalla` | Artists in DSP **MYON** | Rekursiivinen kaiku: märkä palaa omaan sisääntuloonsa. **Somewhere Else** (`somewhere`) siirtää 8-linjaisen FDN:n pituudet puolikkaaseen perusjaksoon. Silloin Hadamard-verkon moodit asettuvat täsmälleen harmoniseen sarjaan, ja rekursio ylläpitää niitä: 0 = puhdas huone, ~0,6 = soiva, 0,85+ = itseään ylläpitävä droone, joka paljastaa materiaalin resonanssit. Koko = perussävel (40–320 Hz), pitch kasaantuu rekursiossa (shimmer-spiraali) |
| `kfx::Luola` | AberrantDSP **Lair** | Viisi laitetta, joista kaksi rinnakkain omilla tasoillaan ja leveyksillään: **Artefakti** (vääntynyt jousi, rämisevä), **Peili** (levy, jonka häntä peilataan takaperin), **Repeämä** (luola, jonka linjat taipuvat satunnaisesti), **Kaskadi** (diffusoituvat ping-pong-kaiut), **Parvi** (16 surisevaa viivettä). Warp, sävy ja koko vaikuttavat jokaisessa laitteessa eri asioihin, samoin kaksi modulaattoria (sini-LFO ja liukuva satunnainen) |
| `kfx::Spektrikaiku` | ADPTR **Utopia** + BLEASS **Spectral Reverb** | STFT-kaiku: jokaisen taajuuskaistan energia vaimenee rekursiivisesti omaa tahtiaan, ja ääni syntetisoidaan uudelleen satunnaisilla vaiheilla. **Kartat**: decay ja leveys taajuuden mukaan. Lisäksi shimmer (energia siirtyy oktaavin/kvintin päähän), sumennus, spektrinen portti, resonanssi (huiput korostuvat), sileys (kohinamaisesta laulavaan) ja jäädytys. Taso pysyy samana decaysta riippumatta |
| `kfx::Meri` | Arturia **REV Ocean** | Yksinkertainen hall ja kolme makroa yhdellä määrä-nupilla: **Syvyys** (käänteinen kaiku ja oktaavi alas, joka kiertää takaisin kaikuun), **Vaahto** (kuusi laajenevaa, resonoivaa "kuplakampaa"), **Vuorovesi** (8-vaiheinen faaseri puolisatunnaisella pyyhkäisyllä). Kaiun koko ja decay muokkaavat makroja |
| `kfx::Viritetty` | Eventide **Temperance** | Kaiku, jonka sävy määräytyy valituista sävelistä: moodit kaikissa oktaaveissa (30 Hz – 12 kHz). **Temper** +1 soittaa moodit kaiun päällä, −1 loveaa ne pois (mitattu A:lle +16 dB / −30 dB). **Nuotin leveys** 1–200 senttiä. Sävelet maskina tai MIDI:nä (`noteOn`/`noteOff`) |
| `kfx::Valo` | Lese **Hikari** | 90-luvun digitaalinen levykaiku (Dattorron hahmo, vintage = liukulukumantissa 15 → 9 bittiä ja kaistanrajaus) ja satunnaisuus. **Kartta** (x, y) määrää satunnaisgeneraattorien luonteen, ja sama paikka antaa aina saman luonteen. **Autopilotti** kuljettaa paikkaa. Neljä **anomaliaa**: Jää (jäätyy), Pudotus (oktaavi alas tankissa), Kipinä (näytteistys ja bitit alas), Kuilu (tankki venyy). Läheisyys on luettavissa käyttöliittymää varten (`anomalyProximity`). **Illuusio** syöttää käännettyjä graineja kaikuun ja kuristaa sen yläpäässä kokonaan |
| `kfx::Parvikaiku` | Soundtoys **SpaceBlender** | Tekstuuri (0,1–60 s) muotoilee velvet-kohinaimpulssin, jonka läpi tulo konvoloituu. Kaiku seuraa tekstuurin rytmiä ja loppuu tarkasti tekstuurin lopussa. Tekstuurit: Hajoava, Portti, Pulssi, Turpoaminen, Käänteinen, Sirpaleet, Aalto ja Oma (piirretty taulukko). Myöhemmät iskut tummuvat, ja pitkillä tekstuureilla parvi harvenee kuuluviksi iskuiksi |

### Perusalgoritmit (1.12.2026)

Siistit "työjuhta"-kaiut oudompien rinnalle. Omia toteutuksia tunnetuista menetelmistä.

| Luokka | Mitä | Säätimet |
|---|---|---|
| `kfx::Sali` | 8-linjainen FDN-halli: tulodiffuusio, kahdeksan varhaista heijastusta ja **kaksikaistainen vaimennus** (bassolle oma decay-kerroin, raja ~250 Hz), hidas modulaatio. Mitattu: decay 2 s → 31,6 dB/s | `set(koko, decay s, sävy, diffuusio, modulaatio, basso ×, heijastukset, mix)`, `setFreeze` |
| `kfx::Levy` | Dattorron levykaiku (1997) koko rakenteella: neljä tulodiffuusoria, moduloidut tankin allpassit ja seitsemän lähtöhanaa kanavaa kohti. Kanavien korrelaatio ~0 | `set(koko, decay, vaimennus, kaista, diffuusio, modulaatio, mix)`, `setFreeze` |
| `kfx::Huone` | Laatikkohuoneen **kuvalähdemalli**: heijastukset kolmanteen kertalukuun asti (46 kpl), korvat erillään (aidot aikaerot), jokainen kimmahdus tummentaa. Perään lyhyt FDN-häntä | `set(koko, decay s, absorptio, heijastukset/häntä, etäisyys, leveys, mix)` |
| `kfx::Jousi` | 1–3 jousta kanavaa kohti. Silmukassa **venytetyt allpassit** (z⁻¹ → z⁻ᴷ), jolloin isku venyy "piu"-chirpiksi. Drip = kuuma muunnin, heilunta = kova isku venyttää jousta | `set(pituus, decay s, sävy, chirp, drip, heilunta, jousia, mix)` |
| `kfx::MustaAukko` | Valtava moduloitu tila: kuusi pitkää diffuusoria, linjat jopa 0,5 s, **painovoima** 1 s – ääretön, **turpoaminen** (kaiku nousee hitaasti) ja **takaisinkytkentä** märästä takaisin sisään | `set(koko, painovoima, modulaatio, nopeus Hz, sävy, turpoaminen, takaisinkytkentä, mix)`, `setFreeze` |

```cpp
kfx::Sali hall;  hall.prepare (sampleRate);  hall.set (0.6, 2.5, 0.6, 0.75, 0.3, 1.2, 0.35, 0.3);
kfx::Levy plate; plate.prepare (sampleRate); plate.set (0.5, 0.6, 0.3, 0.85, 0.8, 0.35, 0.3);
kfx::Huone room; room.prepare (sampleRate);  room.set (0.35, 0.6, 0.4, 0.4, 0.3, 0.6, 0.3);
kfx::Jousi spr;  spr.prepare (sampleRate);   spr.set (0.5, 2.5, 0.5, 0.6, 0.25, 0.3, 3, 0.3);
kfx::MustaAukko bh; bh.prepare (sampleRate); bh.set (0.75, 0.65, 0.4, 0.3, 0.5, 0.3, 0.0, 0.4); bh.setFreeze (false);
```

Kaikki kaiut ovat stereo sisään ja ulos: `process(l, r)` käsittelee yhden näytteen paikallaan. Märällä on pehmeä katto
(huippu ≤ 0,9), joten feedback-tilat eivät räjähdä. Setterit lasketaan blokin välein.

```cpp
#include "Reverbs.h"

kfx::Toisaalla myon;
myon.prepare(sampleRate);
//       somewhere, decay, size, pitch (st), mod, dry, wet
myon.set(0.7,       0.6,   0.5,  0.0,       0.3, 1.0, 0.6);
myon.process(l, r);

kfx::Luola lair;
lair.prepare(sampleRate);
lair.setDevices(kfx::Luola::Peili, kfx::Luola::Parvi); // B = -1 -> vain A
lair.setSlot(1, 0.7, 1.3);                              // paikka B: taso, leveys
lair.set(0.6, 0.5, 0.6, 0.4, 0.5);                      // koko, decay, sävy, warp, mix
lair.setMods(0.3, 0.4, 1.5, 0.5);                       // LFO Hz, syvyys, satunnainen Hz, syvyys

kfx::Spektrikaiku spec;
spec.prepare(sampleRate);
spec.set(4.0, 20.0, 0.1, 0.9, 0.5);  // decay s, predelay ms, attack, width, mix
spec.setDecayMap(0.3, 1.0, 3.0);     // 100 Hz / 1 kHz / 10 kHz
spec.setShimmer(0.5, 12.0); spec.setResonance(0.4); spec.setSmooth(0.5);
// märkä on latency() = 1536 näytettä myöhässä

kfx::Meri ocean;
ocean.prepare(sampleRate);
ocean.set(0.6, 0.6, 0.5, 20.0, 0.4); // koko, decay, sävy, predelay ms, mix
ocean.setMacro(kfx::Meri::Vaahto, 0.7);

kfx::Viritetty temp;
temp.prepare(sampleRate);
temp.setNotes(0x091);                // C, E, G (bitti = sävelluokka, C = 0)
temp.set(0.5, 0.6, 0.6, 0.8, 20.0, 0.5); // koko, decay, sävy, temper −1..1, leveys senttiä, mix

kfx::Valo hikari;
hikari.prepare(sampleRate, seed);
hikari.set(0.5, 0.55, 0.5, 15.0, 0.45); // koko, decay, sävy, predelay ms, mix
hikari.setMap(x, y); hikari.setChaos(0.5); hikari.setAutopilot(0.0); hikari.setIllusion(0.2); hikari.setVintage(0.4);

kfx::Parvikaiku blender;
blender.prepare(sampleRate, 60.0);   // suurin tekstuurin pituus (muisti: 60 s ≈ 11 Mt)
blender.set(2.0, kfx::Parvikaiku::Pulssi, 0.6, 0.2, 0.6, 0.5); // pituus s, tekstuuri, sävy, mod, tiheys, mix
```

Mitattu suoritinkuorma (`tests/reverbs_test.cpp`, 48 kHz, yksi ydin): Toisaalla, Luola, Spektrikaiku, Meri,
Viritetty ja Valo 1,5–2 %, Parvikaiku ~10 % (512 iskua kanavaa kohti; pitkä 60 s:n tekstuuri ~15 %, koska
lukeminen hyppii isossa puskurissa).

## Pedaalikaiut (`Pedaalikaiut.h`, nimiavaruus `kfx`, 4.12.2026)

Tunnettujen kaikupedaalien ideoita, joita Reverbs.h:ssa ei vielä ollut. Omia toteutuksia julkisten kuvausten pohjalta.
Kaikilla yhteinen runko `kfx::pk::Hanta` (tulon diffuusio + `rv::Fdn8`). Kaiku-pluginissa nimillä alla.

| Luokka | Esikuva | Mitä tekee |
|---|---|---|
| `kfx::Turpoama` | Strymon BigSky **Swell** | Jokainen uusi isku käynnistää turpoamisen: kaiku (ja halutessa kuiva märän mukana) nousee nollasta ajassa Nousu. Laukeaa kerran iskua kohti, nollautuu hiljaisuudessa |
| `kfx::Kukinta` | BigSky **Bloom** | Kaiun häntä pitkään diffuusiin silmukkaan (80–900 ms + 3 allpassia + sävy), joka kierrättää sitä kanavalta toiselle. Kukinta-verho tuo silmukan esiin soiton jälkeen. Kierrosvahvistus < 0,95: täysikin feedback kukkii pitkään mutta vaimenee |
| `kfx::Kuorokaiku` | BigSky **Chorale** | Häntä laulaa vokaaliformanttien kautta (`Tulivuori`, Vokaalit). Vokaali, liike (LFO), dynaaminen (soiton voimakkuus vaihtaa vokaalia), korkeus (mies → lapsikuoro) |
| `kfx::Epalineaarinen` | AMS RMX16 **Nonlin** / BigSky **Nonlinear** | 16–96 hanan purske muotoillulla verholla: **Portti** (80-luvun rumpukaiku), **Takaperin**, **Laskeva**, **Suhahdus**. Portin jälkeen alle −50 dB |
| `kfx::Katedraali` | Meris Mercury7 **Cathedra** | Häntä kulkee sävelsiirron kautta takaisin kaikuun: jokainen kierros liukuu vektorin verran (pienet = laulava liukuma, isot = portaat). Tasonsäädin pitää silmukan vakaana. Ajelehtiminen huojuttaa vektoria |
| `kfx::TummaTahti` | Old Blood Noise **Dark Star** | Kaksi sävelsiirtoa kaiun eteen, iso pad-kaiku, murskain (näytetaajuus /1…/40, 15 → 4 bittiä), yhden nupin LP/HP-suodin ja pehmeä nousu |
| `kfx::Murska` | Eventide **MangledVerb** | Kaiku säröön, särö kaiun sisällä (häntä paisuu ja puristuu) tai molemmat. Sävy ja portti |

```cpp
#include "Pedaalikaiut.h"
kfx::Turpoama sw;  sw.prepare (fs); sw.set (0.6, 3.5, 0.6, 0.3); sw.setSwell (0.9, 0.6, 1.0); sw.setMix (1.0);
kfx::Kukinta bl;   bl.prepare (fs); bl.set (0.7, 4.0, 0.55, 0.4); bl.setBloom (0.6, 0.75, 2.0);
kfx::Kuorokaiku ch; ch.prepare (fs); ch.set (0.8, 6.0, 0.6, 0.3); ch.setChoir (0.2, 0.7, 0.12, 0.9, 0, 0.3);
kfx::Epalineaarinen nl; nl.prepare (fs); nl.setShape (0); nl.set (0.28, 0.8, 0.7, 0.7, 0.8);
kfx::Katedraali ca; ca.prepare (fs); ca.set (0.85, 8.0, 0.55, 0.3); ca.setVector (0.35, 0.8, 0.4);
kfx::TummaTahti ds; ds.prepare (fs); ds.set (0.9, 9.0, 0.4); ds.setPitch (-12, 7); ds.setDark (0.45, -0.35, 0.5);
kfx::Murska mv;    mv.prepare (fs); mv.set (0.6, 3.0, 0.3); mv.setMangle (0.75, 2, 0.55, 0.0);
// kaikilla: setMix (0..1), process (l, r); jäädytys (setFreeze) kaikilla paitsi Epälineaarisella ja Kuorokaiulla
```

Testi `tests/pedaalikaiut_test.cpp`. Kuorma 48 kHz: 1,2–2,5 %, Epälineaarinen 96 hanalla ~4 %.

## Delayt (`Delays.h`, nimiavaruus `kfx`)

Kaksitoista delayta. **Luotain** on Qu-Bit Nautiluksen manuaalin pohjalta tehty oma toteutus, ei emulaatio.
Muut jatkavat kaikujen ideoita (spektrinen jäädytys, moodit, parvi) ja lo-fi-suuntaa (nauha, BBD,
aliasoiva digitaalinen). Vaatii `Reverbs.h`:n (yhteiset palikat). Ei JUCEa.

| Luokka | Esikuva / idea | Mitä tekee |
|---|---|---|
| `kfx::Luotain` | Qu-Bit **Nautilus** | 4 linjaa kanavaa kohti. **Sensors** (aktiiviset parit 1–4), **Dispersal** (linja i ajassa t·(1+i·d)), **Reversal** (0–8 takaperin soivaa linjaa järjestyksessä 1L…4R), **Resolution** (2 tahtia … 1/512, pisteelliset ja triolit: `resolutionSeconds(bpm, i)`). Viivetilat **Fade / Doppler / Shimmer / De-Shimmer** (väli 1–12 puolisävelaskelta), feedback-tilat **Normal / Ping Pong / Cascade / Adrift**. **Chroma** feedbackissa: Absorptio (LP4), Kuohu (HP4), Taittuminen (bittimurska, kiinteät asetukset), Pulssi (saturaatio), Toimintahäiriö (taittaja), SOS (särö). **Freeze** = beat repeat (jäätyneestä puskurista uusia rytmejä aikaa vaihtamalla), **Purge**, **Sonar** (porrastettu CV `sonarCv()` ja portti `sonarGate()`) |
| `kfx::Spektriviive` | spektrinen delay | Jokaisella taajuuskaistalla oma viive: **kallistus** (diskantit tai bassot myöhemmin) ja **hajonta** (sirisevä, hajoava kaiku). Kaistakohtainen feedback ja vaimennus, **sävelsiirto feedbackissa** (spiraali ylös/alas) ja **spektrin jäädytys** |
| `kfx::Rakeviive` | granulaarinen delay | Grainit (10–500 ms, 1–100 / s) luetaan puskurista viiveen ympäriltä: **sävel** ja hajonta (myös kvantisoitu oktaaveihin, kvintteihin ja kvartteihin), **spray**, **takaperin**-todennäköisyys, leveys, feedback pilveen ja **jäädytys** |
| `kfx::Kasetti` | nauhakaiku | Wow (hidas + ajelehtiva), flutter, **kuluminen** (kaista 14 kHz → ~2 kHz, basso ohenee), nauhakohina, saturaatio, katkot, kolme lukupäätä (1/3, 2/3, 1). Itseoskilloi, kun feedback > 1 |
| `kfx::Bbd` | bucket brigade | Oikeasti kellotettu: 512–4096 astetta, kello = asteet / (2 · aika). Pitkillä ajoilla kello laskee ja kaista kapenee, ja **ilman anti-alias-suodinta signaali laskostuu** kellon ympäri (mitattu: 6 kHz → 2,2 kHz, +54 dB). Kompanderi (2:1 / 1:2, hengittää), kohina, kellomodulaatio |
| `kfx::Digiviive` | varhainen digitaalinen delay | Sisäinen taajuus 1–48 kHz ja bitit 4–16 (+ μ-law). **Aliasointi** 0..1: 0 = 8-napaiset suotimet, 1 = paljas laskostuminen ja porrasmainen lähtö eli peilikuvat (mitattu +43 dB / +57 dB). **Kiinteä muisti**: pitkä aika laskee taajuutta kuten vanhoissa laitteissa. Bittivirheet ja glitch-hypyt |
| `kfx::Sointuviive` | Viritetty-kaiun idea | Feedback kulkee valittujen sävelten moodien läpi (pankki normitettu ykköseen), joten jokainen toisto **kiteytyy sointua kohti** (mitattu A vs vierussävelet −1,5 → +52 dB). MIDI-sävelet ja jäädytys |
| `kfx::Parviviive` | Parvikaiun idea | 2–32 iskua, joiden voimakkuus seuraa **tekstuuria** ja ajoitus **kaarta** (tasaväli, kiihtyvä "pomppiva pallo", hidastuva). Hajonta, leveys ja **parvi**: jokainen isku ajelehtii omaa polkuaan (surina, kuoro). Feedback pisimmästä iskusta |

```cpp
#include "Delays.h"

kfx::Luotain nautilus;
nautilus.prepare(sampleRate, 10.0);                       // suurin aika linjaa kohti (s)
nautilus.setTime(kfx::Luotain::resolutionSeconds(bpm, 9)); // 1/8
nautilus.setSensors(0.6); nautilus.setDispersal(0.3); nautilus.setReversal(0.25);
nautilus.setFeedback(0.6); nautilus.setMix(0.4);
nautilus.setDelayMode(kfx::Luotain::Shimmer); nautilus.setShimmerInterval(12);
nautilus.setFeedbackMode(kfx::Luotain::PingPong);
nautilus.setChroma(kfx::Luotain::Absorptio, 0.3);
nautilus.setFreeze(gate);                                 // beat repeat

kfx::Spektriviive spd;  spd.prepare(sampleRate);  spd.set(0.3, 0.6, 0.4); spd.setTilt(0.5); spd.setScatter(0.3); spd.setShift(7);
kfx::Rakeviive grain;   grain.prepare(sampleRate); grain.set(0.4, 0.12, 20, 0.4, 0.5); grain.setPitch(0, 12, true); grain.setReverse(0.3);
kfx::Kasetti tape;      tape.prepare(sampleRate);  tape.set(0.35, 0.5, 0.4); tape.setTape(0.3, 0.3, 0.4, 0.2, 0.3, 0.05); tape.setHeads(4);
kfx::Bbd bbd;           bbd.prepare(sampleRate);   bbd.setStages(3); bbd.set(0.5, 0.5, 0.4); bbd.setAntiAlias(0.0); bbd.setColor(0.3, 0.7);
kfx::Digiviive digi;    digi.prepare(sampleRate);  digi.set(0.3, 0.5, 0.4); digi.setRate(8000); digi.setBits(8); digi.setAlias(1.0);
kfx::Sointuviive chord; chord.prepare(sampleRate); chord.setNotes(0x091); chord.set(0.375, 0.8, 0.8, 0.5);
kfx::Parviviive swarm;  swarm.prepare(sampleRate); swarm.set(1.0, 12, 0.3, 0.5); swarm.setTexture(0); swarm.setCurve(0.7); swarm.setSwarm(0.4, 0.5);
// kaikilla: process(l, r) näyte kerrallaan
```

Mitattu suoritinkuorma (`tests/delays_test.cpp`, raskaat asetukset, 48 kHz): 0,4–2,3 % kukin.
Muisti: Luotain 2 × aika × 8 linjaa (10 s → ~30 Mt), muut muutamia megatavuja.

### Lisäykset 1.12.2026

| Luokka | Esikuva / idea | Mitä tekee |
|---|---|---|
| `kfx::Perusviive` | perusdelay | Stereo, **ping-pong** tai ristiin. Feedbackissa HP/LP (12 dB/okt, kertautuvat) ja **lämpö** (pehmeä saturaatio, piensignaalivahvistus 1). Modulaatio, oikean kanavan aikasuhde, **aikaliuku** (sävel taipuu kuin nauhalla) tai liuku 0 = hyppy ristiinhäivyttäen. Jäädytys |
| `kfx::Diffuusioviive` | diffuusiodelay | Feedback kulkee neljän moduloidun allpassin läpi, joten jokainen toisto sumenee lisää (mitattu: 4. toiston huippukerroin 82 → 7,5). Diffuusion yläpäässä jo tulo sumennetaan. Ping-pong, sävy, jäädytys |
| `kfx::Aikakone` | OAM **Time Machine** / **Tap-O-Matic** | 8 hanaa + kuiva "hana 0": jokaisella taso ja **balanssi**. **Spread** kasaa hanat nykyhetkeen tai pisimmän ajan päähän. Feedback kaikista hanoista tai vain hanasta 8, ~100 % = **sound on sound**, yli = vahvistinmainen kaaos ja **blur**. HP/LP yhteisellä resonanssilla **feedbackissa** (1. kierros puhdas) tai **tulossa**. Ajan muutos siirtää hanoja ristiinhäivyttäen (~200 ms), ei taivuta säveltä |
| `kfx::Ilmakeha` | Noise Engineering **Electus Versio** | "Ei aivan kaiku, ei aivan delay": 16 linjaa. **Dense** 0 = selkeät kaiut (kaksi tasoa), 1 = linjat hajaantuvat ja diffusoituvat kaiuksi. **Regen**: puoliväliin kesyt hännät, sen yli 100 % (ikuinen), yli 3/4 uusi tulo **duckaa** hännän. **Sävy** = DJ-suodin silmukassa. LFO satunnainen/sini (Index −/+). Tilat **LIM** (rajoitin), **DST** (epäsymmetrinen leikkuri), **SHM** (oktaavi ylös silmukkaan). Rakenne **L** (rinnakkaiset kammat), **C** (Householder, kaikumainen), **R** (ketju kanavalta toiselle). Tahdistukseen `sizeRatio(i)`: 2/1 … 1/2 |

### Sadekone ja sen palat (4.12.2026)

| Luokka | Esikuva / idea | Mitä tekee |
|---|---|---|
| `kfx::Sadekone` | Intellijel/Cylonix **Rainmaker** (yksinkertaistettu) | 16 hanan stereo-rytmiviive ja kampa-resonaattori. Esikuvassa jokainen hana säädetään erikseen, tässä **kaarilla**: kuvio antaa hanojen paikat, ja taso, panorointi, suotimen taajuus (±3 okt) ja sävel liukuvat ensimmäisestä hanasta viimeiseen. Jokaisella hanalla oma resonoiva SVF (LP/BP/HP) ja rakeinen sävelsiirto suoraan viivelinjasta (4 raetta). **Satunnaisuus + siemen** heittää jokaista hanaa toistettavasti. Feedback viimeisestä hanasta: DJ-sävy ja sävelsiirto (spiraali). Kampa **rinnakkain** tai **sarjassa** ennen viivettä, sävel MIDIstä. Jäädytys |
| `kfx::Monikampa` | Rainmakerin kampaosa | Kampa-resonaattori, jonka silmukasta luetaan 1–16 hanaa: **Tasainen**, **Fibonacci** tai **Karplus** (vain pisin hana = puhdas kieli). Vaimennus ja pehmeä epälineaarisuus silmukassa, tulo pienenee feedbackin kasvaessa (taso pysyy). Viritys alle 15 senttiä 55–880 Hz |
| `kfx::rytmiKuvio` | Rainmakerin groove-kuviot | n ≤ 16 iskun paikat 0..1: Tasainen, Kiihtyvä, Hidastuva, Swing, Fibonacci, 3-3-2, Satunnainen, Pisarat (ryppäitä). Sopii mihin tahansa monihanaiseen tai rytmiseen (esim. Pum). `rytmiKuvioNimi(k)` |

```cpp
kfx::Sadekone rain; rain.prepare (fs, 10.0);
rain.setTime (2.0); rain.setTaps (12); rain.setPattern (1);           // kiihtyvä
rain.setLevels (-0.4); rain.setSpread (0.7);
rain.setFilter (2, 1500, 0.6, 0.7);                                   // BP, kaari tummasta kirkkaaseen
rain.setPitch (0, 12, 0.07);                                           // arpeggio oktaavin ylös
rain.setRandom (0.2, 7); rain.setFeedback (0.5, -0.2, 0);
rain.setComb (1, 110, 0.95, 0.3, 4, 1, 0.8); rain.setCombFollow (true); // kampa rinnakkain, sävel MIDIstä
rain.setMix (0.5); rain.process (l, r);

kfx::Monikampa comb; comb.prepare (fs); comb.setPitch (220); comb.setFeedback (0.97); comb.setDamp (0.3); comb.setTaps (6, 1);
double y = comb.tick (x);

double pos[16]; kfx::rv::Rng rng (seed); kfx::rytmiKuvio (7, 10, rng, pos);   // 10 pisaraa
```

Testi `tests/sadekone_test.cpp` (myös Tulivuori). Kuorma 48 kHz: Sadekone 16 hanaa + sävel + kampa ~6–10 %
(sävelsiirto on raskain osa, ilman sitä selvästi kevyempi), Tulivuori ~0,5 %. Rakeinen sävelsiirto tekee ikkunan
tahdissa pienet sivukaistat (kuten esikuvassakin), pitkä Rae pehmentää.

Esikuvista on käytetty vain julkisia kuvauksia (manuaalit, tuotesivut). Tap-O-Maticin lähdekoodi on CC BY-NC-SA, eikä
sitä ole kopioitu. Electuksen L/C/R-asentojen tarkkaa toimintaa ei ole julkisesti kuvattu, joten ne ovat oma tulkinta.

```cpp
kfx::Perusviive d;  d.prepare (sampleRate, 4.0);  d.set (0.375, 1.5, 0.4, 0.35); d.setMode (1); d.setFilters (80, 9000); d.setWarmth (0.2);
kfx::Diffuusioviive dd; dd.prepare (sampleRate); dd.set (0.4, 0.55, 0.6, 0.35); dd.setDiffuser (0.4, 0.3); dd.setTone (0.7);
kfx::Aikakone tm;   tm.prepare (sampleRate, 8.0); tm.setTime (1.0); tm.setSpread (0.0); tm.setFeedback (0.35);
for (int i = 0; i < 8; ++i) tm.setTap (i, level[i], balance[i]);
tm.setFilters (20, 20000, 0.0, 0); tm.setDry (1.0, 0.0);   // Aikakone sisältää kuivan omalla tasollaan
kfx::Ilmakeha ev;   ev.prepare (sampleRate, 4.0); ev.setSize (beat / kfx::Ilmakeha::sizeRatio (4)); ev.setDense (0.5);
ev.setRegen (0.42); ev.setTone (0.0); ev.setLfo (0.4, 0.15); ev.setMode (0); ev.setStructure (1); ev.setMix (0.4);
```

Mitattu suoritinkuorma (`tests/perus_test.cpp`, 48 kHz, yksi ydin): Sali 1,5 %, Levy 0,4 %, Huone 3–4,5 %, Jousi 2,4 %,
Musta aukko 1,2 %, Perusviive 0,6 %, Diffuusioviive 1,0 %, Aikakone 0,7 %, Ilmakehä 2,4 %.

## Radioefektit (`RadioFx.h`, nimiavaruus `kfx`)

Avaruus- ja radioteemaiset efektit, tehty Avaruusradion RX-efektipaikkoihin (v4). Yhteinen rajapinta:
`prepare(fs)`, `reset()`, `set(a, b)` (molemmat 0..1), `process(l, r, ctx)` yksi stereonäyte paikallaan
(palauttaa käsitellyn signaalin kuiva mukaan lukien). `kfx::RxContext` tuo ulkoiset ohjaukset: bitit
`bitA`, `bitB`, `bitC` (esim. logiikkaportit ja rekisterin bitti) ja hitaan kaaoksen `drift` (-1..1).

`kfx::RxSlot` = yksi efektipaikka: `set(tyyppi, mix, a, b)`, tyypin vaihto ristihäivyttää 30 ms, märällä
pehmeä katto (≤ 0,9) ja NaN-suoja. Tyypit `kfx::RxType` (uudet aina loppuun), nimet `rxTypeName(t)`,
nuppien nimet `rxKnobName(t, 0/1)`. Muistia varataan vain `prepare`ssa.

| Tyyppi | Mitä | A | B |
|---|---|---|---|
| `rxEme` (`kfx::Eme`) | Kuukaiku (Earth–Moon–Earth): kaistanrajattu kaiku, hidas QSB-häipyminen, Doppler-huojunta, pieni uudelleenkierto | Time 0,8–4 s | Fade (häipyminen + huojunta) |
| `rxWhistler` (`kfx::Whistler`) | 48 asteen allpass-dispersio: iskut venyvät laskeviksi vihellyksiksi (VLF-whistlerit) | Disp | Tone (1,5–12 kHz) |
| `rxSsb` (`kfx::Ssb`) | Taajuussiirto Hilbert-muuntimella (Niemitalon allpass-parit), "väärin viritetty SSB" | Shift −400…+400 Hz | Wobble (satunnainen ryömintä + `drift`) |
| `rxAgc` (`kfx::Agc`) | Vastaanottimen AGC: hiljaiset kohdat nousevat ja kohina niiden mukana, äänekkäät pumppaavat | Speed | Noise |
| `rxLink` (`kfx::Link`) | DEEP SPACE LINK: bittisyvyys 4–14, satunnaiset katkot (liukumilla), näytetaajuuden pudotukset, bittivirheet | Signal (laatu) | Events (tiheys) |
| `rxSferics` (`kfx::Sferics`) | Ilmastolliset napsahdukset kerroksena: Poisson-ajoitus, raskashäntäiset voimakkuudet, satunnainen stereopaikka | Rate 0,5–40 / s | Tone 1–7 kHz |
| `rxJammer` (`kfx::Jammer`) | Häirintälähetin ("bubble jammer"): pyyhkäisevä, kupliva sävy kerroksena | Sweep 0,2–12 Hz | Height |
| `rxDfs` (`kfx::Dfs`) | Digital Filter Simulator -henkinen kellotettu suodin: 4-tasoinen kvantisointi → 4-vaiheinen viive → hanojen painot | Clock 100 Hz – 20 kHz | Taps (LP → BP → HP → kampa) |
| `rxDemux` (`kfx::Demux`) | Demux Phaser -henkinen: 6 allpassia, 3 bittiä valitsevat yhden 8 taajuussarjasta (liuku 4 ms) | Freq (¼× … 4×) | Feedback |

**`kfx::PllTuner`** (mono, ei RxSlot-tyyppi vaan suodinmoodi; Avaruusradiossa Tunerin PLL-tila):
`process(x, keskitaajuusHz, reso, mode)`. Esivalinta (kaistanpäästö) virittää "aseman", komparaattori
hystereesillä antaa reunat `pll::Pll`ille, joka lukittuu niihin. Reso: pieni = kapea ja vakaa lukko,
suuri = leveä, nopea, vähän vaimennettu ja lopulta luistava silmukka (ulina). Mode: 0 = asema,
0,5 = heterodyni (asema × PLL, vihellys ja erotussävelet), 1 = pelkkä lukittu oskillaattori aseman
voimakkuudella. Ilman asemaa PLL palaa hitaasti virityskohtaan.

Omia toteutuksia yleisistä menetelmistä (ei valmistajien piirejä tai firmwarea).

## Modulaatio ja modulaattorit (`Modulators.h`, nimiavaruus `kfx`)

| Luokka | Mitä |
|---|---|
| `kfx::Flanger` | Tilat **Perus**, **Through-zero** (kuiva viivästetään, märkä kulkee sen molemmin puolin: käännetyllä märällä täysi nolla), **Jet** (eksponentiaalinen pyyhkäisy, raju feedback) ja **Barberpole** (kaksi ääntä sin²-ikkunoin, loputtomasti ylös tai alas; nopeuden etumerkki = suunta). `set(tila, Hz, syvyys, manual, feedback, mix, stereo)`, `setInvert`, `setPhase` (tahdistus) |
| `kfx::Trancegate` | 16 askelta, 12 kuviota + oma maski, askelpituus iskuina, portin pituus, attack/release, swing, stereo-ping-pong. Isännän ppq tai vapaa juoksu. `process(l, r, ppq, bpm)` |
| `kfx::Ketjuverho` | Neljä ketjutettua decay-verhoa (A-143-1 / Verbos -henkinen): kun vaihe laskee kynnyksen alle, seuraava herää. Skew (myöhemmät hitaampia/nopeampia), tilt (summalähdön painotus), silmukka (vaihe 4 herättää 1:n → LFO). `trigger()`, `tick()`, `stage(i)` |
| `kfx::Kaikuverho` | Mehr Music Machines Oneshot / Oneshot+ -henkinen modulaatiotapahtuma verhon ja LFO:n välimaastosta: yksi liipaisu soittaa pingin (8 muotoa: sini, kolmio, isku, nousu, kantti, laskeva, aalto, porras; 50 ms–2,6 s) ja 0–36 vaimenevaa kaikua (viive ≤ 2,2 s). Omat lisät: kiihdytys (±1 oktaavi per kaiku: välit lyhenevät → pomppiva pallo, joka pysähtyy kun väli < 6 ms; tai pitenevät), tummuminen (jokainen kaiku lyhyempi), pingin seuranta (ping lyhenee välien mukana) ja ajoituksen hajonta. Päällekkäiset kaiut summautuvat (8 ääntä). Lähdöt: pää, käänteinen, pulssi (vertailija päälähdöstä, hystereesi) ja käänteinen pulssi: purskeita rumpujen liipaisuun. `set(ping s, muoto, viive s, kaiut, vaimeneminen, kiihdytys, tummuminen, hajonta, kynnys, pingin seuranta)`, `trigger(voima)`, `tick()` → `Out{main, inv, pulse, pulseInv}` |
| `kfx::Heiluri` | Kaksoisheiluri (RK4): nopeus, vaimennus, potku (energian ylläpito), massa- ja pituussuhde. Lähdöt `out1/out2/tipX/tipY` |
| `kfx::Lorenz` | Lorenzin attraktori, nopeus LFO:sta äänitaajuuteen, rho. Lähdöt x/y/z ≈ -1..1 |
| `kfx::Rungler` | Hordijkin Rungler: A kellottaa 8-bittistä rekisteriä, data = B:n pulssi XOR viimeinen bitti, 3-bittinen DAC moduloi molempia. Silmukka lukitsee kuvion. Lähdöt `cv()` (8 tasoa), `triA/triB`, `pwm()` |
| `kfx::KolmeKappaletta` | Kolmen kappaleen painovoima LFO:na (velocity Verlet, pehmennys, keskusjousi). Kaaos 0 = vakaa kahdeksikkorata, 1 = massat eroavat ja joku sinkoutuu välillä ulos. Lähdöt `x(i)`, `y(i)`, `dist(i, j)` |
| `kfx::Morph` | Nuppitilojen A/B/C-morph: jatkuvat liukuvat (valinnaisesti logaritmisesti), valinnat vaihtuvat puolivälissä. `init(n, 3)`, `store(s, arvot)`, `get(morph, ulos)` |
| `kfx::Logiikkakohina` | Neljä CMOS-kanttioskillaattoria, XOR-portit, 4040-jakaja ja 4015-siirtorekisteri, kahdeksan kytkentäkuviota, ristimodulaatio ja rekisterin DAC. 4× ylinäytteistetty. `set(Hz, hajonta, xmod, kuvio, rekisteri, sävy)`, `tick()` |

## Dynamiikka (`Dynamics.h`, nimiavaruus `kfx`)

| Luokka | Mitä | Säätimet |
|---|---|---|
| `kfx::Kompressori` | Määrä yhdistää kynnyksen (−6 → −40 dB) ja suhteen (1,5:1 → 10:1). Luonne 0 = puhdas VCA, 1 = opto (pehmeä polvi, palautuminen hidastuu pitkässä kompressiossa). Automaattinen tasonkorjaus, ulkoinen sivuketju `processSc` | `set(määrä, nopeus, luonne, mix)` |
| `kfx::Pumppu` | Sidechain-pumppu ilman sivuketjua: tempoon tahdistettu käyrä, tai **Kuuntele**: tulon iskut laukaisevat | `set(syvyys, palautus, muoto, jakso iskuina, isku ms)`, `setListen` |
| `kfx::Transientti` | Differentiaaliverho (SPL-henkinen): isku ja sustain −1..1 | `set(isku, sustain, ulos dB)` |

## Kompressorimallit, monikaista ja parametrinen EQ (`Comps.h`, `ParamEq.h`, nimiavaruus `kfx`)

`kfx::KompMalli`: yksi runko, kuusi luonnetta, samat nupit kaikissa (THRESHOLD, RATIO, ATTACK, RELEASE, MAKEUP, MIX).
Ei kopioita laitteista vaan niiden käytös: topologia, tunnistin, polvi, aikavakioiden riippuvuus soitosta ja
hienovarainen väri. RATIO tarkoittaa kaikissa samaa (feedback-mallien silmukka on kalibroitu siihen).

| Malli | Esikuva | Käytös |
|---|---|---|
| CLEAN | puhdas VCA | feed-forward, huippu, 2 dB:n polvi, ajat sellaisinaan |
| FET | 1176 | feedback, isku 20–800 µs, parittomia harmonisia vaimennuksen mukana |
| FET ALL | 1176 "all buttons" | lähes ääretön suhde, polvi ylittää, herkkä tunnistin, selvä väri ja pumppaus |
| OPTO | LA-2A | feedback, RMS, hyvin pehmeä, isku ~10 ms, kaksivaiheinen palautuminen ja muisti |
| VCA BUS | SSL-väylä | feed-forward, kova polvi, auto-release (piikki nopeasti, pitkä hitaasti) |
| VARI-MU | Fairchild | suhde kasvaa tason mukana, erittäin pehmeä, parilliset harmoniset |

`kfx::Monikaista`: kolme kaistaa (LR4, summa tasainen), kullakin KompMalli. Nupit LOW, MID, HIGH (kaistan määrä,
automaattinen tasonkorjaus), SPEED ja MIX sekä jakotaajuudet ja malli. Rinnakkainen sekoitus vaihekorjattuna.

`kfx::ParamEq`: enintään 3 kaistaa (LOW CUT, LOW SHELF, PEAK, HIGH SHELF, HIGH CUT), `magnitudeDb(hz)` laskee
vasteen suoraan kertoimista käyrän piirtämiseen. Säätö ei nollaa suotimen tilaa (ei napsua).

Lähteet ja tausta: Giannoulis, Massberg & Reiss, *Digital Dynamic Range Compressor Design – A Tutorial and Analysis*
(JAES 2012). Testit: `tests/comps_test.cpp`.

## Vaiheenkiertäjä (`Phase.h`, `kfx::Vaihekierto`)

Kickin ja basson yhteensovitukseen (psytrance-tyyli: kickin häntä ja basso samalla taajuusalueella).

- **ROTATE 0–360°**: sama vaihekierto kaikilla taajuuksilla, taajuusvaste ei muutu (PEQ979-tyyppinen). Hilbertin
  all-pass-pari (Olli Niemitalo, 2 × 4 2. asteen osaa), 90° ± 1° välillä 40 Hz – 8 kHz 48 kHz:llä.
  Lähtö = A cos θ + B sin θ. Käyttö: kiertämällä basson vaihetta kickin hännän suhteen summa voi vahvistua tai
  sammua; myös epäsymmetrisen aaltomuodon huippujen tasaamiseen ennen kompressoria.
- **DISPERSE** (`stages` 0–32, `dispHz`, `dispQ`): ketju samanlaisia 2. asteen all-pass-suotimia (Disperser-tyyppinen),
  ryhmäviive kasautuu taajuudelle, isku venyy chirpiksi.
- **BAND** (`bandHz`, 0 = koko signaali): käsitellään vain LR4-jaon alapuoli, yläpää koskematon.
- Neutraali (0° tai 360°, ei dispersiota) ohitetaan kokonaan. Kulmat 1–359° kulkevat Hilbert-parin läpi, joten 0 → 1°
  on pieni vaihehyppy (pari on itsessään all-pass).

Testit: `tests/phase_test.cpp`.

## Saturaatio (`Saturate.h`, `kfx::Saturaatio`)

Neljä studiosaturaatiota samoilla nupeilla (DRIVE, TONE, MIX, OUTPUT, CHARACTER; nauhalla myös SPEED). Pienen
signaalin vahvistus pysyy noin 0 dB:ssä, DRIVE lisää vain säröä. 2x ylinäytteistys, viive `latency()` näytettä
(kuiva signaali viivästetään samoin). Neutraali ohitetaan; `setFixedLatency (true)` viivästää ohitetunkin signaalin
samalla, jolloin pluginin ilmoittama viive ei muutu, kun saturaatio kytketään päälle.

| Malli | Mitä se tekee | CHARACTER |
|---|---|---|
| NAUHA | esikorostus → Jiles–Atherton-hystereesi (Chowdhury, DAFx 2019) → jälkikorostus → bassokumpu ja diskantin vaimeneminen (SPEED 7,5 / 15 / 30 ips) | alibias: palautumaton magnetointi, rakeisempi |
| PUTKI | triodikäyrä (parilliset harmoniset), biasin siirtymä ja syöttöjännitteen notkahdus tason mukana | siirtymän ja notkahduksen määrä |
| MUUNTAJA | vain jakotaajuuden alapuoli kyllästyy (rauta), diskantti puhdas | jakotaajuus 60–300 Hz |
| KONSOLI | hyvin lievä sinikäyrä summaukseen | – |

Testit (`tests/saturate_test.cpp`): ohitus, 0 dB pienellä signaalilla, särö kasvaa DRIVElla, vakaus täydellä
tasolla ja kohinalla, putki H2 > H3, nauha ja muuntaja parittomat, muuntajan THD 50 Hz / 3 kHz > 5, nauhan diskantti
puristuu enemmän kuin basso, bassokumpu ja nopeuden vaikutus diskanttiin, alibias lisää säröä, konsoli lievin,
MIX ilman kampaa, TONE-kallistus. Kuorma (48 kHz stereo, yksi ydin): nauha noin 2,8 %, muut noin 1 %.
Huom: nauhan AC-biasia ei simuloida signaalina, vaan sen vaikutus mallin palautuvan osuuden ja koersiivisuuden kautta.

## Aikavenytys (`Stretch.h`, `kfx::Venytys`)

Vanhan samplerin rakeinen time stretch (jungle-virvelin venytetty, surisevan sointuva häntä). Tulo rengaspuskuriin,
lukukohta etenee nopeudella 1 / STRETCH (1–16), siitä soitetaan Hann-jyviä (GRAIN 5–200 ms, 2 limittäin).
Sävel säilyy; jyvien toisto antaa hännälle noin 2000 / GRAIN Hz:n sointuvan pörinän. Isku tunnistetaan verhosta, ja
jokainen isku venytetään alusta. JITTER hajottaa jyvien paikkaa. STRETCH 1 tai MIX 0 = ohitus.
Testit: `tests/stretch_test.cpp`.

## Spektriefektit (`Spectral.h`, nimiavaruus `kfx`)

Yhteinen runko `kfx::Stft2` (stereo, √Hann-ikkunat, 75 % limitys, täydellinen rekonstruktio, viive = ikkunan pituus).

| Luokka | Mitä | Säätimet |
|---|---|---|
| `kfx::Pakkaus` | Huono MP3: kaista katoaa bittinopeuden mukaan (320 kbps → 20 kHz, 8 kbps → 2,8 kHz), kerroinkaistojen karkea kvantisointi maskauskynnykseen suhteutettuna (vedenalainen kurlaus, aukot), **linnut** (korkeat binit vilkkuvat), esikaiku (2048 näytteen ikkuna) ja joint stereo -romahdus | `set(kbps, linnut, stereo)` |
| `kfx::Elama` | Game of Life 48 taajuuskaistan × 16 askeleen ruudukossa. Tulo kylvää soluja, kuusi sääntöä (Conway, HighLife, Siemenet, Päivä ja yö, Labyrintti, Kuolematon). Elävät solut avaavat kaistan (portti) ja laulavat sitä (synteesi) | `set(askel s, sääntö, kylvö, laulu, portti, pehmeys, joka askel)` |
| `kfx::Varjo` | Äänen negatiivi: kohina (tai koherentti sävyllinen täyte) tulon spektrin aukkoihin. Mitattu: tulon taajuudella −51 dB muuhun verrattuna | `set(leveys okt, aika s, kontrasti, sävy, seuraa)` |
| `kfx::Kuiskaaja` | Hienorakenne kohinaksi, vakio-Q-silotettu verho säilyy (jaksollisuus 0,95 → 0,15). Kurkku pitää alimmat yläsävelet sointuvina | `set(määrä, leveys okt, ilma, kurkku)` |
| `kfx::Spektrimorph` | Kaksi signaalia: **Vokooderi** (B:n hienorakenne, A:n verho), **Ristiin** (A:n voimakkuus, B:n vaihe), **Morph** (log-magnitudi ja vaihe), **Ristiin käänteinen**. Formanttisiirto ja kirkkaus | `set(tila, määrä, leveys, formantti st, kirkkaus)`, `process(al, ar, bl, br)` |

## Oudot efektit (`Oudot.h`, nimiavaruus `kfx`)

| Luokka | Mitä | Säätimet |
|---|---|---|
| `kfx::HajoavaSilmukka` | Nauhasilmukka, joka kuluu joka kierroksella (Disintegration Loops): kulunut ääni kirjoitetaan takaisin, joten diskantti katoaa kertautuen, oksidin vauriokartta kasvaa ja leviää (katkot) ja kohina kasvaa. `capture()`, `restore()` (alkuperäinen takaisin), automaattinen kaappaus | `set(pituus s, kuluminen, diskantti, katkot, kohina, läpi)` |
| `kfx::Modeemi` | Monitaajuus-FSK: yksi μ-law-näyte per symboli (2–32 sävyä, 50–16000 baudia), vastaanotin korreloi jokaisen sävyn. Linjan laatu (kohina, vaihehypyt, häipymät) ja kellovirhe rikkovat purun | `set(baud, bitit, laatu, kellovirhe, linja, silotus)` |
| `kfx::Binauraali`, `kfx::BinauralSource` | Lähde pään ympärille: ITD (Woodworth), pään varjo, takaa tummempi, korvalehden lovi korkeudelle, etäisyys (taso, ilma, lattiaheijastus). Kierto ja vaeltelu (Mehiläispesän "pään ympärillä") | `set(atsimuutti, korkeus, etäisyys m, kierto Hz, vaeltelu, leveys)` |
| `kfx::Kiertorata` | 1–4 kopiota kiertää kuulijaa Keplerin ellipsiradoilla (kuulija polttopisteessä, nopeus vaihtelee radalla): Doppler viiveen muutoksesta, taso ja ilma etäisyydestä, binauraalinen suunta | `set(kappaleet, kierrosaika s, säde m, eksentrisyys, kallistus °, Doppler, hajonta)`, `setPhase` |
| `kfx::Pakkovire` | Resonaattoripankki (6 ääntä × 12 yläsäveltä) seuraa MIDI-säveliä: rummut, puhe tai kohina laulavat sävelmän. Mono-legato liu'ulla, drooni, automaattinen taso | `set(q, yläsävelet, kirkkaus, liuku s, release s, mix, mono)`, `noteOn/noteOff`, `setDrone` |
| `kfx::Muotoilija` | Piirrettävä waveshaper: kaksi 9 pisteen käyrää (Catmull–Rom), morph, drive, bias, ylitys Leikkaa/Taita/Kierrä, symmetria, 2× ylinäytteistys | `setPoint(käyrä, i, y)`, `set(morph, drive dB, bias, ylitys, symmetrinen)`, `setTone` |

## Muuntajat: vokooderi, autowah ja taajuussiirto (`Muuntajat.h`, nimiavaruus `kfx`, 3.12.2026)

| Luokka | Mitä | Säätimet |
|---|---|---|
| `kfx::Vokooderi` | Kanavavokooderi (Roland VP-330 / SVC-350 -henkinen): 8–24 kaistaa 100 Hz–8 kHz, 4. kertaluvun kaistanpäästöt sekä modulaattorille että stereokantoaallolle. Formanttisiirto siirtää kantoaallon kaistoja (+ = pieni ääni, − = iso). Sibilanssi päästää modulaattorin yli 5 kHz:n suhinan suoraan läpi, ja soinnittomien äänteiden tunnistus (s, t, k) lisää kantoaaltoon kohinaa, jolloin konsonantit erottuvat. Hidas tasonsäätö: modulaattorin voimakkuus ei juuri vaikuta lähtötasoon. Jäädytys pysäyttää kaistojen tasot (soiva "vokaali"), levitys jakaa kaistat vuorotellen vasemmalle ja oikealle | `set(kaistat, leveys, attack ms, release ms, formantti st, sibilanssi, soinniton, jäädytys, levitys, mix)`, `process(mod, carL, carR, outL, outR)`, `bandLevel(i)` |
| `kfx::Autowah` | Verhonseurantasuodin (Mu-Tron III -henkinen): soittovoimakkuus siirtää cutoffia ylös tai alas (`range` oktaaveina, negatiivinen = alas). Malli 0 = pehmeästi saturoiva tilamuuttujasuodin (LP/BP/HP), mallit 1–10 = `Classics.h`:n suotimet (Moog, SEM, MS-20, IR3109, Polivoks, Wasp, Steiner-Parker, VCS3, Z-plane, Serge) audio-FM-tulon kautta. Kuiva viivästetään suotimen latenssin verran | `set(malli, tila, lepotaajuus Hz, alue okt, herkkyys, attack ms, release ms, reso, drive, mix)`, `latency()` |
| `kfx::Taajuussiirto` | Bode-henkinen taajuudensiirto (Hilbert-muunnos, väärä sivunauha −49 dB). Tilat: ylös, alas, rengas (molemmat sivunauhat = rengasmodulaatio) ja stereo (vasen ylös, oikea alas, kuten Boden kaksi lähtöä). Levitys siirtää oikeaa kanavaa vastakkaiseen suuntaan. Takaisinkytkentä viiveen kautta: jokainen kaiku siirtyy lisää (spiraalit, barberpole). LFO siirtoon | `set(siirto Hz, tila, levitys, takaisinkytkentä, viive ms, LFO Hz, LFO-syvyys Hz, mix)` |

Testi `tests/muuntajat_test.cpp`: vokooderi seuraa modulaattorin spektriä ja hiljenee sen mukana, formantti ja
levitys toimivat; autowah avaa tai sulkee kaikilla malleilla; siirtäjän sivunauhat ja takaisinkytkennän vakaus.

## Syntikoiden efektimoduuli v2

**Valitse rajapinta käyttökohteen mukaan.** Syntikka voi käyttää `Efektiketju.h`-luokkaa ja valmista `ui/EfektiPaneeli.h`-näkymää.
Erillinen VST3-efekti tehdään [effects-repossa](https://github.com/s2000591/effects) suoraan DSP-luokista.
Esimerkiksi Tulivuoren VST3 käyttää `Resonators.h`-tiedoston Tulivuorta. Räkin neljä nuppia on vain syntikan pikakäyttöliittymä.
[Newstuff](https://github.com/s2000591/newstuff) sisältää soittimia.

Paikat ja niiden tekstimuotoiset tunnukset säilyvät. V2 lisää pankkien loppuun seuraavat valinnat.

| Paikka | Uudet tunnukset | Käyttö |
|---|---|---|
| Väri (17) | `komp` | Puristus, nopeus, luonne ja automaattinen tasonsovitus. Määrä säätää rinnakkaissekoitusta. |
| Liike (11) | `pumppu`, `korvat` | Tempoon lukittu pumppaus tai kuulokepanorointi. Kierto pysähtyy keskellä. |
| Outo (13) | `pakkaus`, `kielipari` | Häviöllisen pakkauksen jäljittely tai kaksi viimeisen MIDI-nuotin mukaan virittyvää kieltä. |
| Viive (12), Kaiku (15) | Ennallaan | Viiveen paluu syöttää myös kaikua. |

Esimerkkipresetti on `vari=komp:0.6 liike=pumppu:0.8 outo=kielipari:0.2`. Välitä viimeinen sävel kutsulla `nuottiAlkoi` ja isännän sijainti kutsulla `aika`.
Pakkaus on spektriefekti, jonka märkä haara viivästyy. Tarkista vanhat DAW-automaatiot ennen soitinpäivitystä.
Tekstimuoto ja indeksit säilyvät, mutta normalisoidun valintaparametrin skaala muuttuu listan kasvaessa.
Päivitä soittimen alirepoviite harkitusti. Päivitys ei muuta jo asennettuja soittimia.


Valmis efektiosasto syntikkaan: viisi paikkaa sarjassa (**Väri → Liike → Outo → Viive → Kaiku**), kustakin yksi efekti
kerrallaan. Yhteensä 68 valintaa tästä kirjastosta, tasot sovitettu. Jokaisessa paikassa Määrä, neljä nuppia ja
Jäädytä. Vain valitut efektit ovat muistissa ja kuormittavat. Vaihto on häivytetty. Ensimmäinen käyttäjä: Kohtaus v0.4.0.

JUCE-syntikkaan:

```cpp
#include "ui/EfektiPaneeli.h"
kh::ui::lisaaEfektit (layout);                         // parametrit fx1_… fx5_… (tallentuvat apvts:n mukana)
kh::ui::EfektiSilta fx { apvts };                      // prosessorin jäsen apvts:n jälkeen
fx.prepare (sampleRate);                               // prepareToPlay
fx.process (buffer, nuotit, n, ppq, bpm);              // processBlock, synan äänen jälkeen; nuotit matalimmasta ylös
kh::ui::EfektiPaneeli paneeli { apvts };               // editori: addAndMakeVisible, vähintään 1000 × 380
kh::ui::asetaEfektit (apvts, "outo=raepilvi:0.4 kaiku=levy:0.25");   // tehdaspresetti tekstinä
```

Ilman JUCEa ja omalla kaikulähetyksellä: ohje `Efektiketju.h`:n alussa. **Uudet efektit lisätään aina listan loppuun**:
järjestysnumero on pysyvä. Tekstinä efekteillä on tunnus, ja tuntematon tunnus ohitetaan.
Spektriefektien (Kuiskaaja, Varjo, Elämä) märkä tulee noin 40 ms myöhässä. Testi `tests/efektiketju_test.cpp`.

### Rakeiset ja soivat efektit (`Rakeet.h`)

| Luokka | Mitä |
|---|---|
| `kfx::Raepilvi` | Rakeita viimeisistä neljästä sekunnista: 8–600 ms, harvasta rapinasta pilveen, verho kantista kelloon. Rakeet voivat hyppiä oktaaveja, kvinttejä tai soitetun soinnun välejä. Jäädytys |
| `kfx::Raerytmi` | Pilkkoo äänen tahdissa: toisto, takaperin, tiheä toisto, puolinopeus, vanha pala, oktaavi. Päätökset lasketaan biisin kohdasta, joten sama kohta kuulostaa aina samalta |
| `kfx::Sointukielet` | Kahdeksan myötäsoivaa kieltä, jotka virittyvät soitettuun sointuun |

Ideoita on otettu avoimien Mutable Instruments -moduulien vaihtofirmiksistä (Parasites, Kammerl Beat-Repeat). Koodi on omaa.
Testi `tests/rakeet_test.cpp`.

## Kohtaus-palikat (`Aaltotaulu.h`, `Haukku.h`, `Kaistat.h`, `Kohtaaminen.h`, 29.12.2026)

Alun perin [Kohtaus](https://github.com/s2000591/kohtaus)-syntikasta. Testi `tests/kohtaus_test.cpp`.

| Palikka | Mitä |
|---|---|
| `kfx::Aaltopankki`, `kfx::AaltoOsk` | Kaistarajatut liukuvat aaltotaulut: 6 pankkia (Analoginen, Kurkku, Lasi, Digi, Urku, Myrkky) × 8 kehystä, jokainen yhtä voimakas. Yhteinen kopio noin 4 Mt: kutsu `Aaltopankki::get()` kerran prepare-vaiheessa. `set(pankki, kehys 0..1)`, `tick(f / fs)` |
| `kfx::Haukku` | Koiran haukahdus soitettavana äänenä: glottispulssi, karheus, hengitys ja suun mukana liikkuvat formantit. `set(koko, rähinä, avoimuus, sävelisyys)`, `trigger(hz, kesto s, voima)`, `setPitch(hz)`. Sävelisyys 1 pysyy nuotissa (mitattu alle 5 senttiä) |
| `kseq::Kaistat`, `kseq::Kohtaamiset` | Polymetrinen kaistasekvensseri kolmelle soittajalle. Kaikki on paikan funktiota: sama tikki antaa aina saman vastauksen, myös satunnaisuuden osalta. Makrot tiheys, vaihe ja pituus. `Kohtaamiset` kertoo, milloin kaksi soittajaa soi yhtä aikaa, ja laskee siitä kertymän, joka on sama, vaikka soitto alkaisi keskeltä |
| `kfx::Kohtaaminen` | Kaksi ääntä, joista toinen muuttaa toista portin ollessa auki: murisee (vaihemodulaatio), puhuu (vokooderi), jäätyy (silmukka muuttajan sävelessä), väistää, soi (viritetyt kielet), taittuu, kaikuu, murenee. Tarttuu ja kimpoaa jäävät soittimen hoidettaviksi (`tarttuma()`, `kimmot()`). Portin ulkopuolella täysin läpinäkyvä, ristikytkentä pysyy vakaana. `set(teko, määrä)`, `setPitch(hz)`, `setEcho(s)`, `process(l, r, muuttaja, portti)` |

## Chip-palikat (`Chip.h`, nimiavaruus `kchip`)

| Luokka | Mitä |
|---|---|
| `kchip::SidOsc` | SID-henkinen: kolmio, saha, pulssi, kohina (23-bittinen LFSR) ja niiden bittitason AND-yhdistelmät, kova synkka ja rengasmodulaatio toisesta oskillaattorista |
| `kchip::NesPulse`, `NesTri`, `NesNoise` | NES: pulssi neljällä pulssisuhteella ja 4-bittisellä voimakkuudella, 32-askelinen kolmio, 15-bittinen kohina (pitkä / lyhyt 93 askeleen sävyllinen tila, 16 jaksoa) |
| `kchip::GbWave` | Game Boy -aaltokanava: 32 × 4-bittinen taulukko, voimakkuus 100/50/25 %, kuusi valmista aaltoa |
| `kchip::Arp` | Trackerin nopea arpeggio (50/60 Hz tai vapaa), enintään 8 intervallia |

## Syntikat (`include/syntikat/`, nimiavaruus `syn`)

Newstuff-repon syntikoiden äänimoottorit ilman JUCEa. Yhteiset palikat `syntikat/Yhteiset.h`: `syn::Adsr`, `syn::Lfo`,
`syn::Poly<Ääni, N>` (polyfoninen äänenjako tai mono/legato sävelpinolla), polyBLEP-saha ja -kantti, `syn::Rng`.
Jokaisella syntikalla on `P`-rakenne (parametrit), `set(P)`, `noteOn/noteOff/allOff`, `pitchBend` ja
`render(L, R, n, bpm, ppq)`. Testi `tests/syntikat_test.cpp`.

| Syntikka | Mitä |
|---|---|
| `syn::Kupla` | Fysikaalinen kuplamalli (Minnaert, van den Doel): kuplavirta nuottia kohti, sävel nousee pintaa kohti. Sävel-tila (pulputtava goa-basso, tempoon tahdistettu), Luonnollinen (kiehuva kattila), Pisara. Runko, resonoiva alipäästö ja särö |
| `syn::Usva` | Tremolokitaraseinä: tuplatut KsString-kielet (+ kvintti ja oktaavi) tremolona (Hz tai tahti), plektra vaimentaa ja raapaisee, HM-2-särö, vahvistimen EQ ja kaappi, FDN-halli, Kellari (kaista, kohina, huojunta, puristus) |
| `syn::Jaa` | Dispersiivinen jää: heräte (napsahdus/halkeama) → venytettyjen allpassien ketju (laskeva tai nouseva vihellys) → säveleen viritetty silmukka (ketjun vaiheviive vähennetty). Toisto tekee zapeja |
| `syn::Skanneri` | Scanned synthesis: 64 massan jousiketju (rengas tai päät kiinni), fysiikka ohjausnopeudella, lukupää säveltaajuudella (polut: suora, edestakainen, hyppivä, satunnainen), tönäisyt (vasara, sini, kohina, näppäys, kaksi vasaraa), jatkuva tönäisy / modulaatiopyörä |
| `syn::Putki` | Puhaltimet: Huilu ja Ruoko (suljetun putken silmukka, ruoko-/suihkutaulukko, ylipuhallus sekoittaa rekisterihanan: oktaavi tai duodesimi ja moniäänet), Didgeridoo (huulten Rosenberg-surina, viritetty putki, kaksi formanttia vokaalille ja wow-liikkeelle) |
| `syn::Pulsari` | Pulsarisynteesi: sävel- tai rytmitila, formantti, pulsaretin aalto ja ikkuna, pudotus (potku → basso), 8 askeleen maski ja todennäköisyys. **Pultsari**-tila (Promillet): sammaltava vire, hoipertelu, kompastuvat pulssit, hikka ja tahdista harhaileva kotimatka |
| `syn::Mannerlaatta` | Drooni geologisella aikaskaalalla: 40 osasävelen arvokohinamaisema (vuoristot, eroosio, venytys, ajelehdinta), maanjäristykset, minuuttien liu'ut |
| `syn::Korva` | Korvassa syntyvät äänet: erotussävel (kaksi korkeaa siniä), binauraalinen huojunta ja Shepard-äänet (saumaton loputon liuku) |
| `syn::Myrsky` | Tuuli (viheltävä kohina), sade (pisarat → arpeggio) ja ukkonen (jyrinä + basso), Sää ↔ Soitin -morph |
| `syn::Voimala` | Muuntajan hurina sävelessä (kuorma), valokaari, releet tahtiin ja Geiger |
| `syn::KolmeKappalettaSyna` | Kolme painovoimalla toisiaan kiertävää oskillaattoria: etäisyydet = FM, paikat = panorointi |
| `syn::Sauna` | Löyly (kohinapyyhkäisy säveleen + kivien sihinä), lauteiden kitkanarina sävelessä, vihta (lehtien läpsäykset), kiuas, lämpötila |
| `syn::Lumi` | Askel = kiteiden murtumien parvi (kantapää, rulla, varvas), pakkasen narina sävelessä, kävely vapaasti tai tahtiin |
| `syn::Ruoste` | Vanheneva vähentävä syntikka: kuluma kasvaa nuoteista (vire ajelehtii, suodin takertelee, kontaktit rätisevät), tallennettava, huolto |
| `syn::Sanelukone` | Äänittää tulosta muutaman sekunnin ja soittaa sitä koskettimilta varispeedinä kuluneelta nauhalta (wow, flutter, kuluminen, kohina, saturaatio) |
| `syn::Puhe`, `syn::Puhuja1`, `syn::Puhuja` | Suomenkielinen formanttipuhe (kirjain → foneemi, pitkät äänteet, ng/nk, numerot suomeksi), Rosenbergin glottispulssi, Klattin kaskadiformantit, kitkaäänteet ja klusiilit. Puhuja laulaa tekstin sävelellä; Numeroasema-tila lukee viiden numeron ryhmiä tunnusmelodian, radiokelin ja häirintälähettimen kanssa. Kokeellinen |
| `syn::Morse` | Teksti (UTF-8, myös Ä Ö Å) morsena nuotin korkeudella, yksikkö wpm:stä tai tahdista, sirkutus, kohina, häipyminen |

## Käyttö

```cpp
#include "KhFilters.h"

kh::KatkarapuFilter kat;
kat.prepare(sampleRate);
kat.setCutoff(800.0);    // Hz
kat.setResonance(0.8);   // 0..1 (itseoskilloi lähellä maksimia)
kat.setDrive(0.5);       // 0..1 (yli ~0.4 alkaa taittuminen)
kat.setFlatHighs(true);  // valinnainen: resonanssi ei laimene ~900 Hz:n yläpuolella
auto o = kat.process(x); // o.lp, o.bp, o.hp

kh::VillapaitaFilter vil;
vil.prepare(sampleRate);
vil.setCutoff(800.0);
vil.setResonance(0.8);   // 0..1 (~0.7+ itseoskilloi)
vil.setInputGain(0.5);   // 0 = kohtelias, 0.5 ≈ yksikkövahvistus, 1 = pureva
vil.setAcid(1.0);        // 0 = Pas-Isel, 1 = 303-henkinen
float y = vil.process(x);

kh::KumiankkaFilter kum;
kum.prepare(sampleRate);
kum.set(800.0, 0.85, 0.0); // cutoff Hz, reso 0..1 (ei itseoskilloi), drive 0..1
float z = kum.process(x);
```

```cpp
#include "AvaruusradioFilter.h"

kh::AvaruusradioFilter radio;
radio.prepare(sampleRate);
radio.setBabble(0.8);    // Mutina: 0 = staattinen vokaali, 1 = satunnaista "puhetta"
radio.setRadio(0.6);     // Kuuluvuus: 0 = puhdas, 1 = kaukainen ryömivä asema
radio.setVowel(0.0);     // käsin valittu vokaali kun Mutina = 0 (a ... u)
radio.setRate(5.0);      // tavuja sekunnissa
radio.setSharpness(0.6); // formanttien terävyys
radio.setSeed(42);       // eri "puhuja"
float y = radio.process(x); // syötä jotain surisevaa: saha, pulssi, kohina
```

Jos isäntäkoodi pyörii jo ylinäytteistettynä (esim. Kulmahiomakone 4x), ohita
suotimien oma ylinäytteistys: `kat.prepare(fs, false)` / `vil.prepare(fs, false)` / `kum.prepare(fs, false)`.
Silloin viivettä ei ole. `set(cutoff, reso, drive)` päivittää kaiken yhdellä
kerroinlaskulla.

Setterit laskevat kertoimet (sisältää `tan`-kutsuja), joten kutsu niitä
blokin välein tai esim. joka 16. näyte, ja silota parametrit itse.
Yksi instanssi per ääni (polyfonisessa syntikassa).

## Muutokset 29.12.2026
- `Efektiketju.h` ja `ui/EfektiPaneeli.h`: efektimoduuli syntikoihin. `Rakeet.h`: Raepilvi, Raerytmi ja Sointukielet.
- `Kaistat.h`: morfaus kahden kuvion välillä (`toinen`, `morfaus`): iskut vaihtuvat yksi kerrallaan, ykkönen viimeisenä.
- `Kohtaaminen.h`: taittuu ei enää puuroudu kohinaksi soinnuissa (maltillisempi taitto, laskostumisen vaimennus ADAA:lla).
- `Kaistat.h`: muoto-rivi, `sidottu` (nuotti kestää seuraavaan iskuun, ristihäivytettäviin sekvensseihin) ja `seuraavaan()`.
- `Aaltotaulu.h`, `Haukku.h`, `Kaistat.h` ja `Kohtaaminen.h`: Kohtaus-syntikan palikat. Vanhoihin tiedostoihin ei koskettu.

## Muutokset 25.12.2026
- `Kuikka.h`: Kuikka LP (kvinttiresonanssi ja erotusääni), ohje `docs/kuikka.md`, näyte `samples/kuikka_demo.mp3`.
- `Suotimet.h`: Kuikka LP valitsimeen (tyyppi 21, loppuun), taso sovitettu muihin myös täydellä resonanssilla.
  Vanhat tyypit ja niiden tasot ennallaan. Uusi testi `tests/suotimet_test.cpp`; `tests/kuikka_test.cpp` tarkistaa nyt myös
  dokumentin mitatut väitteet.

## Muutokset 4.12.2026
- `Pedaalikaiut.h`: Turpoama, Kukinta, Kuorokaiku, Epälineaarinen, Katedraali, Tumma tähti ja Murska.
- `Delays.h`: Sadekone (Rainmaker-henkinen), siitä irrotetut `Monikampa` ja `rytmiKuvio`.
- `Resonators.h`: Tulivuori (Etna-henkinen resonaattori, makro tilojen läpi).

## Muutokset 3.12.2026
- `Saturate.h`: saturaatio, mallit NAUHA (Jiles–Atherton), PUTKI, MUUNTAJA ja KONSOLI.
- `Snares.h`: `wireDamp` (maton häntä tummenee, 12 dB / okt alipäästö 16 kHz → 700 Hz verhon mukana) ja `holdMs` (runko ja matto pysyvät täydellä tasolla ennen vaimenemista: tiivis virveli). Oletukset 0 = ennallaan.
- `Stretch.h`: rakeinen aikavenytys (jungle-virvelin time stretch).
- `Phase.h`: vaiheenkiertäjä (ROTATE, DISPERSE, BAND) kickin ja basson yhteensovitukseen.

- `Comps.h`: kompressorimallit (CLEAN, FET, FET ALL, OPTO, VCA BUS, VARI-MU) ja tarkka monikaista.
- `ParamEq.h`: 3-kaistainen parametrinen EQ vastekäyrineen.
- `Sampler.h`: interpoloinnin laatukytkin, taajuusjako ja iskun ja rungon ketjut.

## Muutokset 2.12.2026

- Uusi `Kicks.h`: `kdrum::Kick`, kahdeksan bassorummun mallia (909 mitattu oikeasta), knock, sub, särö, rumble.
- `Kick`: iskutyyppi TICK (`tickDrop`) ja `clickOffset`; runko ja isku omilla kelloillaan.

## Muutokset 1.12.2026 (myöhäisilta)

- `RomCymbal` kalibroitu uudelleen täysikaistaista 909-sarjaa vasten: oikeat ROM-taajuudet ja -pituudet, uudet
  profiilit, decay-nupin vaste hateille, `setSpeed()` ja `tuneKnobSemis()` (909:n TUNE crashille ja ridelle),
  `resolved()`, `reserveRom()` ja `copyRomFrom()` reaaliaikakäyttöön. Profiili on 15 kHz:n yläpuolella tasainen.

## Muutokset 1.12.2026 (ilta)

- Uudet palikat: `Modulators.h`, `Dynamics.h`, `Spectral.h`, `Oudot.h` ja `Chip.h` (IDEAT.md:n kirjastoideat Ulvontaa lukuun ottamatta).
  Lo-fi suotimien ytimeen (`setLofi`). Testit `modulators_test`, `oudot_test` ja `chip_lofi_test`.
- Käytössä [newstuff](https://github.com/s2000591/newstuff)-repon plugineissa.

## Muutokset 1.12.2026

- **`kdrum::RomCymbal`** (`Drums.h`): 909-tyyppiset hatit, crash ja ride ilman näytteitä, ketju mitattu oikeista
  909-näytteistä ja sävy hiottu kuuntelupalautteella (heleys, isku, heilahdus, ei "tukkoista nenää").
  Testit `tests/drums_test.cpp`, näytteet `samples/hh*.mp3`.

- **Kaiut** (`Reverbs.h`): perusalgoritmit Sali, Levy (Dattorro), Huone (kuvalähdemalli), Jousi ja MustaAukko.
- **Delayt** (`Delays.h`): Perusviive, Diffuusioviive, Aikakone (Time Machine / Tap-O-Matic -henkinen) ja Ilmakeha
  (Electus Versio -henkinen). Testit `tests/perus_test.cpp`, näytteet `samples/pk*.mp3` (`demos/render_perus.cpp`).
- Nämä ja kaikki aiemmat kaiut ja delayt ovat käytössä [effects](https://github.com/s2000591/effects)-repon Kaiku- ja Viive-plugineissa.

## Muutokset 30.11.2026

- **Radioefektit** (`RadioFx.h`): EME, WHISTLER, SSB, AGC, LINK, SFERICS, JAMMER, DFS ja DEMUX sekä
  `RxSlot`-efektipaikka ja PLL-radiovirittin `PllTuner`. Tehty Avaruusradion v4:n RX-paikkoihin. Testit `tests/radiofx_test.cpp`,
  näytteet `samples/rx*.mp3` (`demos/render_radiofx.cpp`).

- `Delays.h` (uusi): kahdeksan delayta: Luotain (Qu-Bit Nautilus -henkinen), Spektriviive, Rakeviive, Kasetti,
  Bbd, Digiviive, Sointuviive ja Parviviive. Lisäksi testit (`tests/delays_test.cpp`) ja näytteet `dl*`.

## Muutokset 29.11.2026

- `Reverbs.h` (uusi): seitsemän kaikua, MYON- ja MusicRadarin "oudoimmat kaiut" -henkiset: Toisaalla, Luola,
  Spektrikaiku, Meri, Viritetty, Valo ja Parvikaiku. Lisäksi testit (`tests/reverbs_test.cpp`) ja näytteet `rv*`.
- `Drums.h` (uusi): Pumin kohinalähteet, piirrettävä verho, murska, pieni huone ja viivelinja.

- **Z-plane 2**: seitsemän osaa, kolme akselia, sisäinen saturaatio ja kuusi uutta kuutiota (näytteet `z*`).
- **Klassikkosuotimet** (`Classics.h`): Moog, SEM, MS-20, IR3109, Polivoks, Wasp, Steiner-Parker, VCS3, Z-plane,
  Serge VCFQ + Mu-Tron-verhonseuraaja ja audio-FM kaikille. Näytteet `c*`.
- Uudet efektit `kfx::Exciter` (sihinä) ja `kfx::Ensemble` (kuoro, massiivisuus).
- **Pedaalimallit** `kfx::Dist`iin: TS808, Big Muff, DS-1, Distortion+, Fuzz Face, Octavia, HM-2, Klon.
  Vanhat tyypit tavu tavulta ennallaan.
- Uudet: `SafetyChain.h` (syntikoiden yhteinen turvaketju), `Resonators.h` (kielimalli, moodisuhteet,
  modaali- ja kieliresonaattori efekteinä), `pll/` (porrassuodin ja PLL-ydin, kopio pll-reposta),
  `radio/InterstellarRadio.h` (kopio radio-reposta). Testit jokaiselle.
- Happo, Kulmahiomakone, Rannikko, Miau, Kello, Spektri, Pikkufm ja Kieli käyttävät nyt kirjastoa
  omien kopioiden sijaan (ääni tavu tavulta ennallaan).

## Muutokset 28.11.2026

- **Katkarapu:** uusi valinnainen `setFlatHighs(true)`. Oletuksena resonanssi on vahvimmillaan noin 900 Hz:n kohdalla ja laimenee sen yläpuolella. Resolla 0.89 piikki on 1 kHz:llä noin 26 dB, 2,5 kHz:llä 17 dB ja 6 kHz:llä 11 dB. Kun Env Mod ja aksentit veivät cutoffin ylös, kiljunta lakkasi (Happo, kuuntelupalaute). `setFlatHighs(true)` pitää resonanssin täytenä keskialueen yläpuolella, noin 26 dB 1–6 kHz:llä, eikä muuta alapäätä. Oletus (`false`) tuottaa täsmälleen saman äänen kuin ennen, joten Kulmahiomakone ei muutu. Happo käyttää tätä.

## Muutokset 27.11.2026

- Uusi **Kumiankka** (303-tyyppinen diodiporras) ja testi `tests/kumiankka_test.cpp`.
- **Villapaita:** `setAcid()`. Oletus 0 tuottaa täsmälleen saman äänen kuin ennen.
- Uusi demolinja `acidLine` (aksentit, slidet, kasautuva accent sweep) ja näytteet `00_dry_acidline`, `u*`, `v08`, `v09`.

## Muutokset 26.11.2026 (Kulmahiomakoneen kanssa yhteiset)

Mitattu ja viritetty Kulmahiomakoneessa (kohina- ja sahatestit, Pas-Isel-demovideon ääni):

- **Katkarapu:** resonanssi hukkui sisäiseen säröön, kun tulo oli kuuma. Nyt säröraja kasvaa
  resonanssin mukana ja tuloa lasketaan resonanssin noustessa, joten resonanssi soi
  (piikki 900 Hz:ssä reso 1:llä noin 4 dB → noin 19 dB). Leveämpi resonanssialue (reunoilla 80 %),
  vahvempi itseoskillointi, taittuminen alkaa Drivesta 0.4, kevyempi tasokompensaatio
  (Drive kuuluu luonteena, ei tason pudotuksena), pehmeä katto lähdöissä (~±3).
- **Villapaita:** resonanssi max 4.25 → 6.5, takaisinkytkennän diodien kynnys seuraa
  tulovahvistusta ja suurella resolla + vahvistuksella tuloa hellitetään, joten resonanssi ei
  tukehdu kuumaan tuloon (100/100: resonanssi noin −3 dB basson perustaajuudesta, ennen −23 dB).
  Basso palautetaan rinnakkain, joten se säilyy resonanssin alla kuten oikeassa modulissa.
- Näytteet `k*` ja `v*` renderöity uudelleen.

## Ääninäytteet (`samples/`)

Bassolinja: 145 BPM, F1, 16-osat, cutoff-envelope per nuotti + hidas nousu ja lasku.
Kaikki on normalisoitu –2 dBFS:n huippuun, joten äänenvoimakkuudet eivät ole vertailukelpoisia.

| Tiedosto | Mitä |
|---|---|
| `00_dry_bassline.mp3` | Suodattamaton saha (vertailu) |
| `kuikka_demo.mp3` | Kuikka LP, kuusi pätkää: tavallinen alipäästö pyyhkäisten, Kuikka pyyhkäisten, ohut basso cutoff = 3 × nuotti ilman Varjoa ja Varjolla, D + A ilman Varjoa ja Varjolla (ks. docs/kuikka.md) |
| `k01_lp_clean.mp3` | Katkarapu LP, res 0.6, drive 0.1 |
| `k02_lp_crunch.mp3` | Katkarapu LP, res 0.8, drive 0.5 |
| `k03_lp_rustle.mp3` | Katkarapu LP, res 0.9, drive 0.9 (taittuminen) |
| `k04_bp.mp3` | Katkarapu BP, res 0.85, drive 0.6 |
| `k05_hp.mp3` | Katkarapu HP, res 0.7, drive 0.4 |
| `k06_drive_ramp.mp3` | Drive nousee 0 → 1 kahdeksassa sekunnissa |
| `k07_percussion_bp.mp3` | Kohinapurskeet BP-lähtöön, korkea resonanssi: rumpuääni |
| `k08_pad_lp.mp3` | Molli-padi, hidas sweep |
| `v01_polite.mp3` | Villapaita, gain 0.15, res 0.6 |
| `v02_medium.mp3` | Villapaita, gain 0.6, res 0.8 |
| `v03_bite.mp3` | Villapaita, gain 1.0, res 0.9 |
| `v04_gain_ramp.mp3` | Tulovahvistus nousee 0 → 1 kahdeksassa sekunnissa |
| `v05_self_oscillation.mp3` | Ei tuloa, itseoskillointi, cutoff liukuu kuin siniosk. |
| `v06_pad.mp3` | Molli-padi, hidas sweep |
| `v07_percussion.mp3` | Kohinapurskeet, korkea resonanssi |
| `v08_acidline_acid0.mp3` | Acid-linja Villapaidan läpi, acid 0 |
| `v09_acidline_acid1.mp3` | Sama, acid 1 |

### Kumiankka

Acid-linja: 138 BPM, aksentit ja slidet, accent sweep kasautuu peräkkäisillä aksenteilla.

| Tiedosto | Mitä |
|---|---|
| `00_dry_acidline.mp3` | Suodattamaton acid-linja (vertailu) |
| `u01_acid_mid.mp3` | Reso 0.6 |
| `u02_acid_squelch.mp3` | Reso 0.9 |
| `u03_acid_hot.mp3` | Reso 0.9, drive 0.8 |
| `u04_goabass.mp3` | Goa-bassolinja, reso 0.75 |
| `u05_pad.mp3` | Molli-padi, hidas sweep |

### Avaruusradio

| Tiedosto | Mitä |
|---|---|
| `r01_vowel_sweep.mp3` | Vokaalit a → u → a käsin, ei mutinaa |
| `r02_mumble.mp3` | Mutina 0.6, radio 0 |
| `r03_fast_chatter.mp3` | Mutina 1.0, 9 tavua/s |
| `r04_mumble_radio_half.mp3` | Mutina 0.8, radio 0.5 |
| `r05_distant_station.mp3` | Mutina 0.85, radio 1.0: kaukainen asema |
| `r06_radio_ramp.mp3` | Radio nousee 0 → 1 kahdessatoista sekunnissa |
| `r07_talking_bassline.mp3` | Goa-basso puhuu (tavut 16-osien tahdissa) |
| `r08_pad_radio.mp3` | Padi radion läpi |
| `r09_whisper_station.mp3` | Kohinatulo: kuiskaava asema |

### Klassikkosuotimet

`c01`–`c10`: sama acid-linja (reso 0,8, drive 0,35) jokaisen suotimen läpi: Moog, SEM, MS-20, IR3109,
Polivoks, Wasp, Steiner-Parker, VCS3, Z-plane (morph liukuu), Serge (LP).

| Tiedosto | Mitä |
|---|---|
| `c11_ms20_kirkuu.mp3` | MS-20, resonanssi nousee itseoskillointiin asti |
| `c12_polivoks_rysky.mp3` | Polivoks, reso 0,97 ja kova drive |
| `c13_sem_lovipyyhkaisy.mp3` | SEM, padi, LP → lovi → HP |
| `c14_zplane_vokaalimorph.mp3` | Z-plane, vokaalikuutio morphaa padilla |
| `c15_serge_ping.mp3` | Serge pingattuna: suodin soi melodian ilman tuloa |
| `c16_mutron_autowah.mp3` | Verhonseuraaja + Steiner-Parker BP: autowah |
| `c17_moog_audio_fm.mp3` | Moogin cutoffia moduloidaan nuotin taajuudella |
| `c18_vcs3_avaruus.mp3` | VCS3 itseoskilloi ja ajelehtii |
| `c19_mrg_lpfa_acid.mp3` | MRG LPF/a, sama acid-linja kuin `c01`–`c10` (reso 0,8, GAIN 0,35) |
| `c20_mrg_lpfa_gain.mp3` | MRG LPF/a, reso 0,85, GAIN nousee nollasta täysille 10 sekunnissa: ohut ja piikikäs → basso palaa ja taso lukittuu |
| `z01_vesipisara.mp3` | Z-plane Vesipisara: kohinaiskut, morph laskee jokaisella iskulla |
| `z02_metallikello.mp3` | Z-plane Metallikello: epäharmoniset piikit liukuvat padilla |
| `z03_dissonanssi.mp3` | Z-plane Dissonanssi: tasaisesta riitasointuun ja takaisin |
| `z04_harmoninen_kampa.mp3` | Z-plane Harmoninen kampa: cutoff seuraa nuottia, morph kaikista yläsävelistä parittomiin |
| `z05_partatera.mp3` | Z-plane Partaterä: acid-linja, suodinverho ohjaa morphia |
| `z06_radiokaaos.mp3` | Z-plane Radiokaaos: kapeasta radiosta leveään ja takaisin |

### Ikuinen nousija

| Tiedosto | Mitä |
|---|---|
| `n01_savy_ylos.mp3` | sävy ylös, 1 oktaavi / 8 s, kirkkaus 0,6 |
| `n02_savy_alas.mp3` | sama alas |
| `n03_kohina_ylos.mp3` | kohina ylös, 1 oktaavi / 4 s |
| `n04_sointu_pyyhkaisy.mp3` | sahasointu tulona: loputon suodinpyyhkäisy |
| `n05_goa_nousu.mp3` | sävy + kohina, kapea Q, nopeampi |

### Resonaattorit

Rumpukuvio 140 BPM (potku, hihat, virveli) resonaattorin läpi, mix 0,6 (kielet 0,7).

| Tiedosto | Mitä |
|---|---|
| `m00_kuiva.mp3` | Rumpukuvio sellaisenaan |
| `m01_modaali_kieli.mp3` … `m04_modaali_lasi.mp3` | ModalResonator: Kieli, Puu, Kello, Lasi |
| `m05_modaali_materiaalimorph.mp3` | Materiaali liukuu Kieli → Lasi → Kieli kahdeksassa sekunnissa |
| `m06_kieli_soinnut.mp3` | StringResonator, sävel vaihtuu kahden sekunnin välein |
| `m07_kieli_ruoste.mp3` | StringResonator 55 Hz, ruoste 0,6 |

### Kaiut

Kuivat lähteet: `rv00_kuiva_rummut.mp3` (kaksi tahtia, 120 BPM) ja `rv01_kuiva_soinnut.mp3` (neljä sointuiskua). Molempien perässä on hiljaisuutta, jotta häntä kuuluu. Stereo.

| Tiedosto | Mitä |
|---|---|
| `rv10_toisaalla_huone.mp3` | Toisaalla, Somewhere Else 0: tavallinen huone |
| `rv11_toisaalla_resonoiva.mp3` | Somewhere Else 0,65: moodit alkavat soida |
| `rv12_toisaalla_droone.mp3` | Somewhere Else 1: rummut synnyttävät itseään ylläpitävän harmonisen droonin |
| `rv13_toisaalla_liuku.mp3` | Somewhere Else liukuu 0 → 1 kymmenessä sekunnissa, koko huojuu |
| `rv14_toisaalla_oktaavispiraali.mp3` | Pitch +12 ja rekursio: jokainen kierros oktaavia ylempänä |
| `rv20_luola_artefakti.mp3` | Luola, Artefakti rummuilla |
| `rv21_luola_peili.mp3` | Peili: levyn häntä takaperin |
| `rv22_luola_repeama_parvi.mp3` | Repeämä ja Parvi rinnakkain |
| `rv23_luola_kaskadi.mp3` | Kaskadi rummuilla |
| `rv30_spektri_hall.mp3` | Spektrikaiku, perushall |
| `rv31_spektri_shimmer.mp3` | Shimmer +12, sileys 0,6, sumennus |
| `rv32_spektri_kartta_korkeat_soivat.mp3` | Decay-kartta: bassot lyhyitä, diskantit pitkiä (rummut) |
| `rv33_spektri_jaatyva_resonanssi.mp3` | Resonanssi 0,8 ja jäädytys 2,2–7 s |
| `rv40_meri_syvyys.mp3` … `rv42_meri_vuorovesi.mp3` | Meri: Syvyys, Vaahto (rummut), Vuorovesi, määrä 0,8 |
| `rv50_viritetty_temper_plus.mp3` | Viritetty: rummut soivat A-mollisointua (Temper +1) |
| `rv51_viritetty_temper_miinus.mp3` | Temper −1: A, C ja E lovettu pois kaiusta |
| `rv60_valo_perus.mp3` | Valo, vintage 0,5 |
| `rv61_valo_autopilotti.mp3` | Kaaos 0,9, autopilotti |
| `rv62_valo_illuusio.mp3` | Illuusio 0,6: käännetyt grainit kaiussa |
| `rv63_valo_anomalia_kipina.mp3` | Kipinä-anomalian päällä |
| `rv70_parvi_pulssi.mp3` | Parvikaiku, Pulssi 2 s |
| `rv71_parvi_portti_rummut.mp3` | Portti 0,35 s: portitettu 80-luvun rumpukaiku |
| `rv72_parvi_turpoaminen.mp3` | Turpoaminen 3 s: kaiku paisuu ja katkeaa |
| `rv73_parvi_sirpaleet_pitka.mp3` | Sirpaleet 9 s, harva parvi |

### Delayt

Kuivat lähteet: `dl00_kuiva_rummut.mp3`, `dl01_kuiva_soinnut.mp3` ja `dl02_kuiva_melodia.mp3` (120 BPM). Stereo.

| Tiedosto | Mitä |
|---|---|
| `dl10_luotain_pingpong_sensors.mp3` | Luotain: 1/8, Sensors 3 paria, Dispersal, Ping Pong |
| `dl11_luotain_shimmer.mp3` | Shimmer +12: jokainen toisto oktaavia ylempänä |
| `dl12_luotain_adrift_reversal.mp3` | Adrift, kaikki 4 paria, puolet linjoista takaperin |
| `dl13_luotain_doppler_murska.mp3` | Doppler: aika vaihtuu kesken (sävel taipuu), Chromana bittimurska |
| `dl14_luotain_freeze_beatrepeat.mp3` | Freeze 2–9 s rummuilla, Resolution vaihtuu jäätyneenä (beat repeat) |
| `dl15_luotain_cascade_taittaja.mp3` | Cascade ja taittaja feedbackissa |
| `dl20_spektri_diskantit_myohassa.mp3` | Spektriviive, kallistus +0,8: rumpujen diskantit kaikuvat myöhemmin |
| `dl21_spektri_hajonta_kvinttispiraali.mp3` | Hajonta 0,8 ja +7 puolisävelaskeleen siirto feedbackissa |
| `dl22_spektri_jaatyminen.mp3` | Spektrin jäädytys soinnuilla 1,6–7 s |
| `dl30_rake_oktaavipilvi.mp3` | Rakeviive: kvantisoitu hajonta (oktaavit, kvintit), spray |
| `dl31_rake_takaperin_alas.mp3` | 80 % takaperin, oktaavi alas |
| `dl32_rake_jaatyva_pilvi.mp3` | Pienet grainit rummuista, jäädytys 2,5–11 s |
| `dl40_kasetti_perus.mp3` | Kasetti, maltillinen nauha |
| `dl41_kasetti_kulunut.mp3` | Kulunut nauha: wow, kohina, katkot, tumma |
| `dl42_kasetti_kolme_paata_itseoskillointi.mp3` | Kolme lukupäätä ja feedback 1,02 |
| `dl50_bbd_lammin.mp3` | BBD 2048 astetta, kevyt modulaatio |
| `dl51_bbd_laskostuva.mp3` | BBD 4096 astetta, 0,6 s ilman anti-aliasia: laskostuu |
| `dl52_bbd_aikaliuku.mp3` | Aika liukuu: kellon mukana kaista ja sävel |
| `dl60_digi_siisti_12k.mp3` | Digiviive 12 kHz / 12 bittiä, aliasointi 0 |
| `dl61_digi_aliasoiva_6k.mp3` | 6 kHz / 8 bittiä, aliasointi 1 (peilikuvat) |
| `dl62_digi_aliasointi_liuku.mp3` | Sisäinen taajuus liukuu 2,5–16,5 kHz, aliasointi 1 |
| `dl63_digi_glitch.mp3` | μ-law, glitch-hypyt ja bittivirheet rummuilla |
| `dl70_sointu_rummut_amolliin.mp3` | Sointuviive: rumpujen toistot kiteytyvät A-mollisoinnuksi |
| `dl71_sointu_jaatyva.mp3` | Dm7-sointu jäädytettynä 3,5–11 s |
| `dl80_parvi_pomppiva_pallo.mp3` | Parviviive: 10 iskua, kiihtyvä kaari |
| `dl81_parvi_surina.mp3` | 24 iskua, Aalto-tekstuuri, parvi ja leveys |

### Radioefektit

Testisignaali: hidas kahden huojuvan sahan drone ja kerran sekunnissa "telemetria"-piippaus, 8 s.
DEMUXin bitit vaihtuvat kolmella eri tahdilla, `drift` on hidas sini.

| Tiedosto | Mitä |
|---|---|
| `rx00_dry.mp3` | Kuiva testisignaali (vertailu) |
| `rx01_eme.mp3` | EME, Mix 0,6, Time 0,5 (2,4 s), Fade 0,6 |
| `rx02_whistler.mp3` | WHISTLER, Mix 0,8, Disp 0,8, Tone 0,6 |
| `rx03_ssb.mp3` | SSB, siirto n. +23 Hz (Shift 0,62), Wobble 0,6 |
| `rx04_agc.mp3` | AGC, Speed 0,7, Noise 0,6 |
| `rx05_link.mp3` | LINK, Signal 0,3, Events 0,8 |
| `rx06_sferics.mp3` | SFERICS, Rate 0,5, Tone 0,4 |
| `rx07_jammer.mp3` | JAMMER, Mix 0,6, Sweep 0,4, Height 0,5 |
| `rx08_dfs.mp3` | DFS, Clock 0,45, Taps 0,4 |
| `rx09_demux.mp3` | DEMUX, Freq 0,5, Feedback 0,6, bitit vaihtuvat |

### 909-symbaalit (`demos/render_909.cpp`)

| Tiedosto | Mitä |
|---|---|
| `hh01_suljettu_16osat.mp3` | Suljettu hatti, 16-osat 130 BPM, aksentit |
| `hh02_suljettu_ja_avoin.mp3` | Suljettu ja avoin (avoin kuristuu suljetulla) |
| `hh03_crash.mp3` | Crash |
| `hh04_ride_8osat.mp3` | Ride 8-osina |
| `hh05_avoin_bitit_16_8_6_4.mp3` | Avoin hatti 16, 8, 6 (909) ja 4 bitillä |
| `hh06_avoin_rom_taajuus_48k_30k_20k_12k.mp3` | ROM-taajuus 48 kHz, 30,3 kHz (909), 20 kHz ja 12 kHz |
| `hh07_suljettu_tumma_909_kirkas_metalli.mp3` | Muodon säädöt: tumma, 909, kirkas, metallinen |
| `hh08_avoin_pitka_rom.mp3` | Avoin hatti pitkällä ROMilla (ei 909:n katkaisua) |

### Perusalgoritmit (`demos/render_perus.cpp`)

Kuivat vertailut: kaiuille `rv00`/`rv01`, delayille `dl00`–`dl02` (sama rumpukuvio, soinnut ja melodia).

| Tiedosto | Mitä |
|---|---|
| `pk01_sali_soinnut.mp3` | Sali, decay 2,5 s |
| `pk02_sali_iso_pitka.mp3` | Sali, koko 1, decay 12 s, basso ×1,6 |
| `pk03_levy_rummut.mp3` | Levy rummuilla |
| `pk04_levy_soinnut.mp3` | Levy, pitkä decay |
| `pk05_huone_pieni_rummut.mp3` | Pieni huone |
| `pk06_huone_iso_kova_rummut.mp3` | Iso huone, kovat seinät, lähde kaukana |
| `pk07_jousi_rummut.mp3` | Kolme jousta, drip ja heilunta |
| `pk08_jousi_tippa_melodia.mp3` | Chirp 1, kova drip (surffitippa) |
| `pk09_musta_aukko_soinnut.mp3` | Painovoima 0,85, turpoaminen |
| `pk10_musta_aukko_ikuinen_takaisinkytkenta.mp3` | Ääretön painovoima ja takaisinkytkentä: paisuu |
| `pk20_perus_pingpong_melodia.mp3` | Perusviive, ping-pong 1/8., lämpö |
| `pk21_perus_dub_soinnut.mp3` | Dub: kaistanrajattu feedback, aika vaihtuu kesken (sävel taipuu) |
| `pk22_diffuusio_melodia.mp3` | Diffuusioviive: toistot sumenevat kaiuksi |
| `pk23_diffuusio_pilvi_rummut.mp3` | Diffuusio 1, ping-pong: jo ensimmäinen toisto on pilvi |
| `pk24_aikakone_hanat_rummut.mp3` | Aikakone: hanat 1, 3, 5, 7 ja 8 vuorotellen vasemmalle ja oikealle |
| `pk25_aikakone_spread_liuku.mp3` | Spread liukuu −1 → +1 |
| `pk26_aikakone_kaaos_blur.mp3` | Feedback 1,1 hanasta 8, suodin feedbackissa: kaaos ja blur |
| `pk27_ilmakeha_kaiut_melodia.mp3` | Ilmakehä, Dense 0, rakenne L: selkeät kaiut |
| `pk28_ilmakeha_dense_liuku.mp3` | Dense 0 → 1 kymmenessä sekunnissa: kaiuista kaiuksi |
| `pk29_ilmakeha_dst_kasvaa.mp3` | DST, Regen 0,7, tumma sävy |
| `pk30_ilmakeha_shm_soinnut.mp3` | SHM, ikuinen shimmer-häntä |
| `pk31_ilmakeha_duckaus_rummut.mp3` | Regen 0,95: rummut duckaavat hännän, rakenne R |

### Sadekone ja Tulivuori (`demos/render_sadekone.cpp`)

| Tiedosto | Mitä |
|---|---|
| `sk01_sadekone_pisarat.mp3` | Näppäilymelodia, Pisarat-kuvio 14 hanaa, BP-suotimet tummasta kirkkaaseen, satunnaisuus 0,35 |
| `sk02_sadekone_arpeggio.mp3` | Soinnut, Kiihtyvä 16 hanaa, sävelkaari +12, feedbackissa +7 (spiraali ylös) |
| `sk03_sadekone_kampa.mp3` | Rumpukomppi, 3-3-2-kuvio ja sävelkaari −12, rinnakkainen Fibonacci-kampa, jonka sävel vaihtuu kuin MIDIstä |
| `sk04_sadekone_jaatyva.mp3` | Soinnut sarjassa olevan kamman läpi, Satunnainen-kuvio, sävel −5 ja kaari +10, jäädytys 5–12 s |
| `sk05_sadekone_makro.mp3` | Sadekone-pluginin makro tihkusta myrskyyn (16 s) ja takaisin (effects-repon `tools/MacroDemo.cpp`) |
| `tv01_tulivuori_vokaalit.mp3` | Saha-drooni, Vokaalit-pankki: makro a → e → i → o → u ja takaisin |
| `tv02_tulivuori_laava.mp3` | Rumpukomppi, Laava-pankki: makro nousee 0 → 1, drive 0,6 |
| `tv03_tulivuori_kellot.mp3` | Klikit, Kellot-pankki askeltilassa: jokainen isku siirtää seuraavaan tilaan (`advance()`) |
| `tv04_tulivuori_sointu.mp3` | Kohinapulssit, Sointu-pankki: Am–F–C–G liukuen |

### Pedaalikaiut (`demos/render_pedaalikaiut.cpp`)

| Tiedosto | Mitä |
|---|---|
| `pk01_turpoama_soinnut.mp3` | Soinnut 2 s välein, nousu 0,9 s, kuiva turpoaa märän mukana (täysin märkä) |
| `pk02_kukinta_melodia.mp3` | Näppäilymelodia, silmukka 0,6, feedback 0,75, kukinta 2 s |
| `pk03_kuorokaiku_soinnut.mp3` | Soinnut, vokaali liikkuu hitaasti, dynaaminen 0,3 |
| `pk04_epalineaarinen_portti_rummut.mp3` | Rumpukomppi, portti 280 ms |
| `pk05_epalineaarinen_takaperin_melodia.mp3` | Melodia, takaperin 450 ms |
| `pk06_katedraali_liukuva_soinnut.mp3` | Soinnut, vektori +0,35 st, ajelehtiminen 0,4: hitaasti nouseva häntä |
| `pk07_katedraali_portaat_melodia.mp3` | Melodia, vektori −5 st: häntä laskeutuu kvartteina |
| `pk08_tumma_tahti_drooni.mp3` | Saha-drooni, sävelet −12 ja +7, murska 0,45, suodin tummalle, pehmeä |
| `pk09_murska_rummut.mp3` | Rumpukomppi, drive 0,75, särö sekä silmukassa että jälkeen |

## Rakentaminen

```sh
# testit (vakaus, taajuusvaste, itseoskillointi, efektit)
g++ -std=c++17 -O2 -Iinclude tests/stability_test.cpp -o stability_test && ./stability_test
g++ -std=c++17 -O2 -Iinclude tests/fx_test.cpp -o fx_test && ./fx_test
g++ -std=c++17 -O2 -Iinclude tests/riser_test.cpp -o riser_test && ./riser_test samples   # + nousijan WAV-demot
g++ -std=c++17 -O2 -Iinclude tests/avaruusradio_test.cpp -o avaruusradio_test && ./avaruusradio_test
g++ -std=c++17 -O2 -Iinclude tests/kumiankka_test.cpp -o kumiankka_test && ./kumiankka_test
g++ -std=c++17 -O2 -Iinclude tests/kuikka_test.cpp -o kuikka_test && ./kuikka_test
g++ -std=c++17 -O2 -Iinclude tests/suotimet_test.cpp -o suotimet_test && ./suotimet_test       # valitsin: vakaus ja tasot
g++ -std=c++17 -O2 -Iinclude tests/safety_test.cpp -o safety_test && ./safety_test
g++ -std=c++17 -O2 -Iinclude tests/resonators_test.cpp -o resonators_test && ./resonators_test
g++ -std=c++17 -O2 -Iinclude tests/pll_test.cpp -o pll_test && ./pll_test
g++ -std=c++17 -O2 -Iinclude tests/radio_test.cpp -o radio_test && ./radio_test
g++ -std=c++17 -O2 -Iinclude tests/classics_test.cpp -o classics_test && ./classics_test
g++ -std=c++17 -O2 -Iinclude tests/reverbs_test.cpp -o reverbs_test && ./reverbs_test
g++ -std=c++17 -O2 -Iinclude tests/delays_test.cpp -o delays_test && ./delays_test
g++ -std=c++17 -O2 -Iinclude tests/perus_test.cpp -o perus_test && ./perus_test
g++ -std=c++17 -O2 -Iinclude tests/modulators_test.cpp -o modulators_test && ./modulators_test   # modulaatio + dynamiikka
g++ -std=c++17 -O2 -Iinclude tests/oudot_test.cpp -o oudot_test && ./oudot_test                  # spektri + oudot
g++ -std=c++17 -O2 -Iinclude tests/chip_lofi_test.cpp -o chip_lofi_test && ./chip_lofi_test      # chip + suodinten lo-fi
g++ -std=c++17 -O2 -Iinclude tests/syntikat_test.cpp -o syntikat_test && ./syntikat_test         # syntikoiden moottorit

# näytteiden renderöinti (WAV)
g++ -std=c++17 -O2 -Iinclude demos/render_demos.cpp -o render_demos && ./render_demos samples
g++ -std=c++17 -O2 -Iinclude demos/render_reverbs.cpp -o render_reverbs && ./render_reverbs samples   # kaiut (stereo)
g++ -std=c++17 -O2 -Iinclude demos/render_delays.cpp -o render_delays && ./render_delays samples      # delayt (stereo)
g++ -std=c++17 -O2 -Iinclude demos/render_perus.cpp -o render_perus && ./render_perus samples        # perusalgoritmit
g++ -std=c++17 -O2 -Iinclude demos/render_909.cpp -o render_909 && ./render_909 samples              # 909-symbaalit
```

## Ideoita myöhemmäksi

Kaikki ideat (kirjaston palikat ja uudet syntikat) ovat tiedostossa [IDEAT.md](IDEAT.md).

## Takaisku

[Viisi stereoresonaattoria ja siirrettävä muunnosaste](docs/takaisku.md) tiedostossa `include/Takaisku.h`. Efektiketjun sovittimilla on myös reset() algoritminvaihtoa varten.

## Automaattinen äänenlaadun testaus

[AudioProbe, pluginval ja DSP-mittaukset](tools/qa/README.md)
