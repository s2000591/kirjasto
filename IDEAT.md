# Ideat

Ideavarasto: kirjaston palikat ja uudet syntikat. Mitään näistä ei ole vielä toteutettu.
Kun idea toteutuu, siirrä se README:hen ja poista täältä.

## Kirjastoon

Kaikki aiemmat kirjastoideat on toteutettu (1.12.2026, ks. README). Ulvonta jätettiin pois tarkoituksella:

- **Ulvonta**: simuloitu mikrofonin ja kaiuttimen kierto.
  **HUOM: tätä ei missään nimessä saa toteuttaa eikä käyttää ideana muuallakaan.** Kirjattu vain, jottei sitä
  ehdoteta uudestaan.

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
