# MRG LPF/a: mittaus demovideosta (5.12.2026)

Malli: `kh::MrgLpfA` (`include/Classics.h`), `ClassicFilter`in tyyppi `cMrgLpfA`. Testit: `tests/classics_test.cpp`.
Näytteet: `samples/c19_mrg_lpfa_acid.mp3`, `samples/c20_mrg_lpfa_gain.mp3`.

## Lähde

- Moduuli: MRG Synthesizers MRG LPF/a, AS3320 (CEM3320-klooni), "18 dB + 6 dB": valmistajan mukaan yksi neljästä navasta
  on siirretty kauemmas, GAIN-säädin kyllästyy nopeasti.
- Äänite: `MRG-lpf-a.wav`, 3 min 45 s, 48 kHz, 16 bit, käytännössä mono. Saha-bassolinja (perussävelet 52,6–211 Hz)
  suotimen läpi; cutoffia, resonanssia ja GAINia käännellään soiton aikana. Erillisiä testisignaaleja ei ole, ja
  äänityksessä on ylipäästö (aaltomuoto on vaihekiertynyt), joten aaltomuodoista ei voi lukea leikkaustasoja suoraan.
- Äänitettä ei ole repossa, vain luvut.

## Menetelmä

Jokaisesta vakaasta nuotista poimittiin harmonisten tasot (8192 näytteen Hann-ikkuna) ja niihin sovitettiin
`H = G / (1 + k G)`, `G = 1 / ((1 + s)^3 (1 + s / a))`, lähteenä ideaalinen saha (1/n). Vapaat: tulon taso, cutoff, k ja a.

## Tulokset

| Havainto | Arvo | Mallissa |
|---|---|---|
| Lähde | saha, harmoniset 1/n ±1 dB | – |
| Sovitusvirhe | 1,1–1,5 dB (RMS) | – |
| Resonanssin kompensaatio | ei ole: tulon taso pysyy −26 dB:ssä, kun k = 0 → 3,6 | päästökaista 1 / (1 + k) |
| Kokonaistaso, kun resonanssi nostetaan (matala GAIN) | −9 dB (−29,5 → −38,5 dBFS) | −9,5…−11,6 dB (GAIN 0,25…0) |
| Demon resonanssiasetukset | k ≈ 2,7 ja 3,3–3,6 (a = 2) | k = 4,62 × reso |
| Kova GAIN: lähtötaso | lukittuu, RMS vaihtelee alle 1 dB nuotista toiseen | tuloasteen kyllästys |
| Kova GAIN: taso suhteessa puhtaaseen sahaan | noin +3,5 dB resonanssilla, noin +7 dB ilman | +0,2 / +4,4 dB (GAIN 1) |
| Kova GAIN: päästökaistan lasku resonanssilla | noin −4 dB (matalalla GAINilla −13 dB) | −2,3 dB |
| Kyllästyksen symmetria | epäsymmetrinen (toinen puoli tasoittuu) | kynnykset +1,6 / −2,2 |

## Mitä ei saatu

- **Neljännen navan etäisyys a.** Sovitusvirhe on sama, oli a mitä tahansa väliltä 1–30 (ero alle 0,1 dB), koska
  a ja k korvaavat toisiaan ja äänityksen virheet ovat isompia. Heikko vihje: kun resonanssi nostettiin koskematta
  cutoffiin (15,5–17 s), cutoff ja tulon taso pysyvät samoina parhaiten, kun a = 1,5–2. Valittu a = 2 (`kFar`).
  Piirikaaviosta (kondensaattorien arvot) tämän näkisi suoraan; silloin myös `kRing` ja `kCrit` pitää laskea uudestaan.
- **Nuppien asennot.** Äänestä saa hertsit ja k:n, ei asentoja. GAINin ja resonanssin käyrät ovat siis arvioita.
- **Itseoskilloinnin raja ja 172–178 s:n jakso** (leveä kohinainen kirkuna, luultavasti resonanssi täysillä ja
  cutoffin nopea modulaatio): ei mallinnettu erikseen.
- Kuuntelemalla ei ole tarkistettu mitään: sovitus on tehty luvuilla.
