# Ideat

Ideavarasto: kirjaston palikat ja uudet syntikat. Mitään näistä ei ole vielä toteutettu.
Kun idea toteutuu, siirrä se README:hen ja poista täältä.

## Kirjastoon

### Luvattuja mutta tekemättä

- **Lo-fi ja aliasointi suotimiin** (Katkarapu, Villapaita, Kumiankka): bittimurska, näytetaajuuden pudotus ja
  säädin, josta kuulee digitaalisen aliasoinnin. Kiinnostavin versio on suotimen ytimen sisällä, jolloin itse
  resonanssi särkyy digitaalisesti.
- **Morph-makro**: nuppitilojen A/B/C-morphaus yhteiseksi palikaksi (pyydetty Kulmahiomakoneeseen ja Mehiläispesään).

### Puuttuvat perusefektit

- **Flanger**: through-zero, jet ja loputtomasti nouseva barberpole (Riserin pari).
- **Trancegate**: tahdistettu portti kuvioineen.
- **Ketjuverho**: neljä ketjutettua decay-verhoa modulaattorina (Doepfer A-143-1 / Verbos-henkinen): kynnys, skew, tilt.
- **Kompressori ja sidechain-pumppu**, transienttimuotoilija. Mahdollisimman vähän nuppeja.

### Oudompaa (erä 1)

- **Piirrettävä waveshaper**: oma siirtokäyrä spline-pisteillä, morph kahden käyrän välillä.
- **Kaaosmodulaattorit**: kaksoisheiluri, Lorenz, Rungler (itseään syöttävä siirtorekisteri).
- **Logiikkakohina**: CMOS-henkiset XOR-portit, jakajat ja siirtorekisterit äänilähteenä (Paratek-suunta).
- **Spektrimorph**: kahden äänen spektrien ristiinsulatus ja vokooderi Spektrikaiun STFT-ytimestä.
- **Chip-palikat**: SID-tyylinen oskillaattori (sync, rengasmodulaatio), NES- ja Game Boy -aallot, trackerien nopea arpeggio.
- **Binauraalipanoroija**: Mehiläispesän "pään ympärillä" -tila yleiseksi efektiksi.

### Vielä oudompaa (erä 2)

- **Pakkaus**: huonon MP3:n artefaktit efektinä. Spektrin karkea kvantisointi, esikaiku, "linnut" ja
  yläpään katoaminen. Bittinopeus-nuppi 320 → 8 kbps.
- **Hajoava silmukka**: nauhasilmukka, joka kuluu joka kierroksella. Oksidi varisee: katkoja tulee lisää ja
  diskantti katoaa, kunnes jäljellä on kohinaa (Disintegration Loops -henkinen). Kulumisnopeus säädettävä.
- **Elämä**: Conwayn Game of Life ajetaan spektrogrammin päällä. Taajuuskaistat syntyvät ja kuolevat naapuriensa
  mukaan, joten ääni alkaa elää omaa elämäänsä.
- **Varjo**: soittaa vain sen, mitä tulossa ei ole. Kohina muotoillaan tulon spektrin aukkoihin: äänen negatiivi.
- **Kuiskaaja**: korvaa yläsävelet kohinalla mutta säilyttää spektrin verhon. Mikä tahansa ääni muuttuu
  kuiskaukseksi (Avaruusradion sukulainen).
- **Ulvonta**: simuloitu mikrofonin ja kaiuttimen kierto. Mikä tahansa ääni alkaa kiertää, ja kierto
  viritetään säveleen (etäisyys = sävel).
  **HUOM: tätä ei missään nimessä saa toteuttaa eikä käyttää ideana muuallakaan.** Kirjattu vain, jottei sitä
  ehdoteta uudestaan.
- **Modeemi**: ääni koodataan modeemin piipitykseksi (FSK) ja puretaan takaisin. Linjan laatu -nuppi lisää
  virheitä, jolloin purettu ääni hajoaa palasiksi.
- **Kiertorata**: äänilähde kiertää kuulijaa ellipsiradalla. Nopeus tekee Dopplerin, etäisyys tason ja sävyn.
  Usea kappale, radat tahdistettavissa tempoon.
- **Kolmen kappaleen LFO**: kolme toisiaan vetävää kappaletta modulaattorina. Välillä lähes jaksollinen,
  välillä joku sinkoutuu ulos.
- **Pakkovire**: resonaattoripankki seuraa soitettua melodiaa, joten rummut, puhe tai kohina "laulavat" sävelmän.

## Uusia syntikoita

### Erä 1

1. **Kupla**: fysikaalinen kuplamalli. Jokainen nuotti on virta resonoivia kuplia: "pulputtavasta" goa-bassosta
   vesipisaroihin ja kiehuvaan kattilaan.
2. **Jää**: järven jään laulu. Halkeama on sama ilmiö kuin laser-"piu" (dispersio), joten sama syntikka tekee
   jääpingit ja goa-zapit. Dispersiokoodi on jo Jousi-kaiussa.
3. **Usva**: atmosfäärisen black metalin tremolokitaraseinä koskettimilta. Soinnusta monta tremolopikattua kieltä
   (KsString), HM-2 ja vahvistin, päälle etäinen kylmä tila. Yksi nuppi siististä kellarinauhoitukseen.
4. **Myrsky**: tuuli, sade ja ukkonen morphaavat soitettavaksi. Tuuli viheltää sävelen, sadepisarat järjestyvät
   arpeggioksi, ukkonen on basso.
5. **Puhuja**: 80-luvun puhesyntetisaattori (SAM-henkinen), joka laulaa kirjoitetun suomenkielisen tekstin.
6. **Voimala**: muuntajan 50 Hz:n hurina, valokaari, releet ja Geiger-rätinä viritettyinä soittimeksi.
7. **Skanneri**: scanned synthesis. Hitaasti heiluva jousi-massa-ketju luetaan aaltomuodoksi, ja ketjua voi
   tönäistä kesken nuotin.
8. **Putki**: aaltojohdepilli, joka ylipuhalletaan kirkumaan: huilu, didgeridoo, feedback-saksofoni.

### Erä 2 (oudommat)

9. **Numeroasema**: lyhytaaltojen vakoiluasema soittimena. Koskettimet laukaisevat suomeksi luettuja numeroita,
   tunnusmelodian ja häirintälähettimen. Kaikki kulkee huonon radiokelin läpi (RadioFx).
10. **Korva**: ääni, joka syntyy vasta kuulijan korvassa. Kaksi korkeaa sävelää tuottavat erotussävelen, jota ei
    ole signaalissa. Lisäksi binauraalihuojunta ja Shepard-soinnut. Melodia soitetaan erotussävelillä.
11. **Sauna**: löyly on luonnon oma riser (kohinapyyhkäisy), kiuas naksuu, lauteet narisevat ja vihta on virveli.
    Lämpötila-nuppi muuttaa kaiken sävyä.
12. **Lumi**: askeleet lumella. Pakkasella lumi narisee korkeammalta, joten lämpötila on sävelkorkeus.
    Rakeinen perkussio- ja tekstuurisoitin.
13. **Ruoste**: syntikka, joka vanhenee. Jokainen soitettu nuotti kuluttaa sitä: viritys alkaa ajelehtia, suodin
    takertelee, kontaktit rätisevät. Tila tallentuu projektiin, ja Huolto-nappi palauttaa uudeksi.
14. **Pulsari**: pulsarisynteesi (Curtis Roads). Pulssijono, jonka tahti liukuu rytmistä säveleksi ja takaisin:
    sama nuppi vie potkurummusta bassoon. Pulsseja voi pudottaa pois kuvion mukaan.
15. **Kolme kappaletta**: kolme toisiaan kiertävää kappaletta, joista jokainen on oskillaattori. Etäisyydet
    määräävät FM:n ja panoroinnin. Vakaa rata = sointu, kaaos = kohina.
16. **Morse**: kirjoitettu sana soi morsena nuotin korkeudella. Jokainen kosketin lähettää saman viestin omalla
    sävelellään, joten sointu on kolme lennätintä päällekkäin. Rytmi tulee tekstistä.
17. **Mannerlaatta**: droonisyntikka geologisella aikaskaalalla. Nuotin muutos kestää minuutteja, ja
    yläsävelet nousevat ja vajoavat kuin vuoristot. Yksi sointu riittää koko biisiin.
18. **Sanelukone**: äänittää kaksi sekuntia tulosta ja soittaa sen koskettimilta kuluneelta nauhalta
    (oma Mellotron mistä tahansa äänestä).
