# Ideat

Ideavarasto: kirjaston palikat ja uudet syntikat. Mitään näistä ei ole vielä toteutettu.
Kun idea toteutuu, siirrä se README:hen ja poista täältä.

## Kirjastoon

- [Z-plane 3:n jatkoideat](docs/zplane.md) sisältävät 14 vielä kokeilematonta suodatinmallia, kahdeksan kulman moottorin, ääninäytteistä sovitettavat vasteet ja oman efektipluginin.

Kaikki aiemmat kirjastoideat on toteutettu (1.12.2026, ks. README). Ulvonta jätettiin pois tarkoituksella:

- **Ulvonta**: simuloitu mikrofonin ja kaiuttimen kierto.
  **HUOM: tätä ei missään nimessä saa toteuttaa eikä käyttää ideana muuallakaan.** Kirjattu vain, jottei sitä
  ehdoteta uudestaan.

## Efektityypit, joita ei tehdä (3.12.2026)

Käyttäjä päätti: vokooderi, autowah ja taajuussiirto tehtiin (`Muuntajat.h`). Seuraavia **ei tehdä omina
efekteinään**, koska ilmaiset pluginit riittävät; ne lisätään vain, jos jollekin syntikalle tulee selvä tarve:
portti/ekspanderi ja gated reverb, säädettävä limitteri/clipperi, dynaaminen EQ ja de-esseri, Leslie,
konvoluutiokaiku, tape stop, autopan ja stereotyökalut (M/S, Haas), harmonisoija ja oktaaveri.

## Efekteiksi Renoiseen (2.12.2026)

Käyttäjä siirtyy pääosin Renoiseen. Renoisen instrumenteissa on omat efektiketjut ja modulaatio, joten kirjaston
efektit kannattaa tuoda sinne **erillisinä VST3-efekteinä** (effects-repo, sama runko kuin Viive ja Kaiku), eikä
rakentaa Renoisen sampleria uudelleen. Ryhmittely:

- **Spektri** (yksi plugin, vaihdettavat algoritmit): Pakkaus, Elämä, Varjo, Kuiskaaja, Spektrimorph (sivuketju B),
  **jäädytys** (kohta, liuku, leveys, harvennus; hännän jatko -tila).
- **Oudot**: Hajoava silmukka, Muotoilija, Pakkovire (MIDI), Kiertorata, Binauraali.
- **Rumpuketju**: iskun ja rungon jako (aika ja/tai taajuus) omilla EQ-, kompressori-, clipperi- ja särömoduuleilla
  sekä transienttimuokkain. Toimii minkä tahansa rumpusamplen päällä Renoisen instrumenttiketjussa.
- **Lo-fi**: SP-1200-, MPC60- ja S950-värit, Crush.
- **Vertailu ja sovitus**: referenssinäyte sivuketjuun, tasojen sovitus, spektrit päällekkäin, EQ-sovitus
  yhdellä napilla.

## Uusia syntikoita

Kaikki 18 syntikkaideaa (Kupla, Jää, Usva, Myrsky, Puhuja, Voimala, Skanneri, Putki, Numeroasema, Korva, Sauna, Lumi,
Ruoste, Pulsari, Kolme kappaletta, Morse, Mannerlaatta, Sanelukone) on toteutettu 1.12.2026: moottorit
`include/syntikat/`, pluginit [newstuff](https://github.com/s2000591/newstuff)-repossa. Pulsarissa on lisäksi Pultsari-nappi.

Uudet ideat tähän.

- **Kellon äänet rumpusyntikoihin** (käyttäjä 3.12.2026, harkinnassa; tarkennus: tarkoitettu rumpusyntikoihin eli
  Pumiin, ei bassoon tai leadeihin): Kello-syntikan (modaaliresonaattori, s2000591/kello) eri muodot (kappaleiden
  osasävelrakenteet) kirjaston palikaksi, jota Pum voi käyttää rumpuäänenä (PERC-malli tai oma generaattori). Tarvittaessa sama metallisuuskäsittely kuin Pumin hi-hateissa (909-tyyppinen
  metallinen osasävelten sekoitus ja suodatus), jotta sävy saadaan kirkkaasta kellosta kohti symbaalia.

## Uusia rumpuideoita: taputus ja virveli (2.12.2026, toteutettu samana päivänä)

Tila: kaikki kymmenen on toteutettu. Virveli on `include/Snares.h` (`kdrum::Snare`, testit `tests/snares_test.cpp`),
metallitaputuksen kohina on `NoiseGen`-tyyppi 8 (`ensureMetalNoise()`), ja loput taputusominaisuudet ovat Pumin
moottorissa (`Source/Engine.h`: sointuresonaattorit, VEL > CROWD). Kimpoava ja imevä taputus onnistuivat jo olemassa
olevilla säätimillä (SPACE SKEW, LEN SKEW, TONE SHIFT; SWELL), joten niistä tehtiin lähtöpisteet. Kuuntelukoe tekemättä.


Tavoite: jotain, mitä muissa rumpusyntetisaattoreissa ei ole, mutta joka on silti tunnistettavasti taputus tai virveli.

Taputus:

1. **Metallitaputus:** purskeiden sisältö ei ole kohinaa vaan symbaali-ROM (`RomCymbal`). Rytmi ja verho ovat
   taputuksen, sävy 909-hatin metallia. Halpa toteuttaa, koska molemmat osat ovat jo olemassa.
2. **Sointutaputus:** jokainen purske herättää viritetyn resonaattoripankin, joka seuraa MIDI-nuottia tai sointua.
   Taputus, jolla voi soittaa melodian tai joka soi kappaleen sävellajissa.
3. **Kimpoava taputus:** purskeiden väli lyhenee kuin pomppivalla pallolla, ja jokainen purske on edellistä lyhyempi
   ja kirkkaampi. Tempoon lukittuna viimeinen purske osuu seuraavalle kuudestoistaosalle.
4. **Väkijoukko velocitystä:** hiljainen isku on yksi käsipari, kova isku kokonainen sali (taputtajien määrä,
   hajonta ja huone kasvavat yhdessä).
5. **Imevä taputus:** ennen iskua kuuluu lyhyt käänteinen imaisu samasta purskeesta (ei erillinen efekti, vaan
   generaattori laskee purskeen etukäteen ja soittaa sen takaperin ennen iskua).

Virveli (Pumissa ei ole vielä virveligeneraattoria):

1. **Ehdollinen matto:** virvelimatto rämisee vain silloin, kun kalvon liike ylittää kynnyksen, kuten oikeassa
   rummussa. Kova isku rämisee pitkään, hiljainen tuskin lainkaan, ja räminä seuraa kalvon värähtelyä.
2. **ROM-virveli:** runko ja kohina renderöidään 6–8-bittiseen ROMiin kuten symbaalit: 80-luvun näytekoneen sointi
   ilman näytteitä, bittisyys ja näytetaajuus säädettävissä.
3. **Taputusvirveli:** virvelin runko, mutta kohina tulee taputuksen purskekuviona (2–4 nopeaa pursketta).
4. **Viritetty virveli:** rungon sävel seuraa nuottia ja matto pysyy paikallaan: melodiset fillit ja rullaukset.
5. **Lyöntikohta:** yksi säädin kehältä keskelle muuttaa moodien painotusta (kehällä soiva ja ohut, keskellä tumma
   ja kuiva), toinen säädin kantista (rimshot) kalvoon.


## Psytrance-kick ja basso (YouTube-video, 3.12.2026)

- **Tehty:** vaiheenkiertäjä `Phase.h` (ROTATE, DISPERSE, BAND).
- **Tehty / työn alla:** oskillaattorien aloitusvaihe bassosyntikoihin (FREE / RESET / AT EDGE): Happo, Juniper.
- **Idea:** Monikaistaan valinnainen vaihekierto alakaistalle (kickin ja basson yhteinen alue).
- **Idea:** "kick-basso-kohdistin": analysoi kickin hännän vaiheen nuotin alussa ja ehdottaa basson kulmaa.
- Videon pointti: kick viritetään kappaleen sävellajiin 45–50 Hz:n tienoille, jotta häntä ja basso eivät riitele.
  Vaihtoehto on lyhentää kickin häntä ja antaa basson hoitaa alapää (pää ja häntä erillään).

## Mikrotonaalisuus (käyttäjä 3.12.2026: "haluaisin kovasti kokeilla sitä")

- **MTS-ESP-asiakas kirjastoon:** yhteinen palanen (ODDSound MTS-ESP, avoin C/C++-kirjasto, github.com/ODDSound/MTS-ESP),
  jolla jokainen syntikka kysyy nuotin taajuuden virityksen isännältä 12-TET-kaavan sijaan. Kun isäntä (esim. MTS-ESP Mini
  tai Surge XT) on ladattuna, kaikki omat syntikat seuraavat samaa viritystä missä tahansa DAW:ssa, myös Renoisessa
  (Renoisen oma sampleri ei MTS-ESP:tä tue). Ilman isäntää: normaali viritys.
- **Scala-tuki (.scl ja .kbm) ilman isäntää:** asteikko ladataan suoraan pluginiin. Sama kirjastoluokka kuin yllä
  (taulukko nuotti -> taajuus), MTS-ESP vain täyttää taulukon.
- Ensimmäiset kohteet: Happo ja Juniper (sävelelliset). Pumissa sävelellisiä ovat tomit, kick (KEY TRACK -idea) ja
  kello-ideat, joten se myöhemmin.
- Huom. glide ja pitch bend: liu'un pitää kulkea taajuuksien välillä, ei nuottinumeroiden (muuten epätasavireisessä
  asteikossa liuku vääristyy).
- **Ajoitus:** käyttäjä 3.12.2026: mikrotonaalisuuskokeilut siirtyvät todennäköisesti vuodelle 2027 muun työn takia.
- **Piano roll Renoiseen (3.12.2026):** muokataan Simple Pianoroll -työkalua (dufte/toimp, lähdekoodi GitHubissa:
  ryrun/com.dufte.SimplePianoroll.xrnx, Lua) asteikkoviritteiseksi. Viritys tapahtuu syntikassa (MTS-ESP tai Scala),
  joten piano roll vain näyttää sen: oktaavin pituus (esim. 19 tai 31 riviä), koskettimiston kuvio ja värit .scl:stä,
  nuottien nimet (asteet tai sentit) ja moodin korostus. Syöttö, siirto ja kuuntelu toimivat sellaisinaan, koska ne
  käsittelevät vain nuottinumeroita. Rajoitus: Renoisen nuottialue on 120 askelta (C-0…B-9), eli 19-EDO ≈ 6 oktaavia,
  31-EDO ≈ 3,9 oktaavia. Tarkista lisenssi ennen kuin muokattu versio julkaistaan. Järjestys: ensin MTS-ESP/Scala
  kirjastoon ja Juniperiin, sitten piano roll.
- Taustaa (3.12.2026): Ableton Live 12 tekee tämän valmiiksi (Scala-viritys muuttaa piano rollin), Reaperin piano rollin
  nuottien nimet ja määrän voi muokata. Kohtuuhintaisin mikrotonaalinen ohjain on Intuitive Instruments Exquis (+ alk. 359 €,
  61 kuusikulmaista MPE-näppäintä); LinnStrument 128 ja Lumatone selvästi kalliimpia.
