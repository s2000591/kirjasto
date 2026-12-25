# Kuikka LP 1.0

**Yksi cutoff, kaksi resonanssia ja niistä syntyvä matala erotusääni.** Kuikka on kokeellinen alipäästösuodin. Sitä voi käyttää tavallisena neljännen asteen alipäästönä, laulavana kaksoisresonaattorina tai soivan materiaalin mukana syttyvänä bassovärinä.

[Kuikka.h](../include/Kuikka.h) on itsenäinen C++17-otsake. Käytä luokkia `kh::KuikkaFilter` ja `kh::KuikkaParams`. Alkuperäisen prototyypin nimet toimivat myös. Suodin ei vaadi JUCEa.

## Nopea kokeilu

Kokeile kahta yhtäaikaista säveltä D ja A (noin 294 ja 440 Hz). Aseta cutoff 440 Hz, Resonance 0,81, Pair 1, Drive ja Glide 0. Nosta Shadow nollasta yhteen. Kuuntele, ilmestyykö mukaan matalampi D. Kohinalla voit tutkia Kaartoa avaamalla ja sulkemalla suodinta.

## Mistä sointi tulee?

### 1. Bassolle oma reitti

Halusin, että voimakkaankin resonanssin alla voi tunnistaa alkuperäisen basson. Siksi pääreitillä on kaksi peräkkäistä toisen asteen alipäästöä. Niiden välissä otetaan signaali resonansseille ja palautetaan niiden tuottama ääni. Matalimmat taajuudet kulkevat myös suoraan vaiheesta toiseen. Ensimmäinen alipäästö vähentää korkeiden taajuuksien pääsyä kertolaskuun. Viimeinen pehmentää syntyneitä ylätaajuuksia.

Kun Resonance ja Drive ovat nollassa, kokonaisuus on neljännen asteen Butterworth-alipäästö. Valitsin sen tasaisen päästökaistan takia. Kun cutoff on 440 Hz, mittaus antoi tasolla 0 Hz noin 0 dB, 440 Hz −3,01 dB, 880 Hz −24,11 dB ja 1 760 Hz −48,20 dB. Resonanssit lisäävät tähän omat korostuksensa. Cutoff tarkoittaa silloin ylemmän resonanssin viritystä, eikä enää välttämättä −3 dB:n kohtaa.

### 2. Miksi juuri kvintti?

Aseta cutoff 600 hertsiin. Ylempi resonanssi on 600 Hz ja alempi kaksi kolmasosaa siitä eli 400 Hz. Erotus on 200 Hz. Näillä kolmella on yhteinen suhde 1, 2, 3. Siksi uusi matala ääni voi tuntua saman soittimen puuttuvalta pohjalta.

Oktaaviparilla 600 ja 300 Hz erotus olisi taas 300 Hz. Uutta alempaa porrasta ei syntyisi. Hyvin lähekkäisillä huipuilla, kuten 600 ja 590 Hz, erotus olisi 10 Hz. Se tuottaisi helposti hidasta huojuntaa. Kvintissä erotus on täsmälleen oktaavin alemman resonanssin alapuolella. Trackerilla sama intervalli on likimain +7 puolisävelaskelta. Koodissa käytetään tarkkaa suhdetta 3/2.

Resonaattorit vahvistavat lähelleen sattuvaa ääntä. Niistä ei tule automaattisesti tarkkoja siniaaltoja. Vakaan soinnun voimakkaat osasävelet säilyttävät oman taajuutensa, ja lyhyen iskun jälkeen voi kuulla resonaattorien omaa jälkisointia.

### 3. Varjo kuuntelee molempia yhtä aikaa

Kun 400 Hz ja 600 Hz kerrotaan keskenään, tavallisessa kertolaskussa syntyy sekä erotus 200 Hz että summa 1 000 Hz. Halusin minimoida ylimääräisen kirkkaan kilahduksen, joten kummastakin resonanssista tehdään myös vaiheeltaan neljännesjakson verran siirretty kopio. Kerrotaan ensin alkuperäiset keskenään, sitten kopiot keskenään ja lasketaan tulokset yhteen.

Matemaattinen syy löytyy kaavasta `cos(a) cos(b) + sin(a) sin(b) = cos(a − b)`. Siinä a ja b kuvaavat kahden värähtelyn vaiheita. Yhteenlaskussa summataajuuden osat kumoavat toisensa ja erotustaajuuden osat tukevat toisiaan.

Vaihesiirrin on tarkka kunkin huipun keskitaajuudella. Kaukana siitä tai nopeassa liikkeessä vaimennus on epätäydellinen. Siksi Varjossa on vielä kaistanpäästö, jonka keskus on kolmasosa cutoffista. Vain sen tulos sekoitetaan takaisin signaaliin. Kahden eri osasävelen energiaa tarvitaan yhtä aikaa, jotta vahva erotusääni pääsee esiin. Tiheissä soinnuissa osaäänet voivat myös olla peräisin eri soittimista.

### 4. Miksi pyyhkäisyllä on suunta?

Kaarto vertaa cutoffin nopeaa ja hidasta seurantaa. Kun avaat suodinta, ylempi huippu korostuu. Kun suljet, alemman paino kasvaa. Pysäytyksen jälkeen molemmat palaavat tavalliseen tasapainoon. Näin samalla cutoff-lukemalla voi saada hieman erilaisen vokaalimaisen värin sen mukaan, kummasta suunnasta tullaan. Keskitaajuuksien suhde pysyy koko ajan samana.

Taajuutta seurataan oktaaveina, jotta kaksinkertaistuminen vaikuttaa samalla tavoin sekä bassossa että korkealla. Nopea aikavakio on 2 ms ja hidas 55 ms. Muiden nuppien aikavakio on 6 ms. Hidas seuranta antaa painotukselle hetken aikaa palata liikkeen pysähtyessä.

### 5. Miksi erillinen Drive?

Ihanteellisesta kanttiaallosta puuttuvat parilliset harmoniset. Jos cutoff on kolmannen harmonisen kohdalla, kvinttiparin alempi huippu osuu toiseen harmoniseen. Se voi jäädä kantilla tyhjäksi. Hieman epäsymmetrinen pehmeä särö ennen suodatusta auttaa antamalla myös parillisia osasäveliä. Sahalla niitä on jo valmiiksi. Silloin pieni Drive riittää usein hyvin. Epäsymmetria voi aiheuttaa myös tasajännitekomponentin.

## Säädöt

| C++-kenttä | Alue | Mitä kannattaa kokeilla |
|---|---|---|
| hz | 36 Hz – 0,40 × näytetaajuus | Aseta ensin noin kolmeen kertaan tavoitellun pohjaäänen taajuus. |
| resonance | 0–1 | Nosta noin arvoon 0,8. Suuremmalla asetuksella huippujen kohdalle pitää osua tarkemmin. |
| pair | 0–1 | Tuo alempi resonanssi mukaan. Nolla kytkee myös Varjon ja Kaarron vaikutuksen pois. |
| shadow | 0–1 | Annostelee matalan erotusäänen. Kokeile ensin ääripäät samalla otoksella. |
| drive | 0–1 | Lisää harmonisia ennen suodatusta. Aloita nollasta ja kokeile kantille arvoa 0,4. |
| glide | 0–1 | Kaarron voimakkuus. Liikuta cutoffia molempiin suuntiin. Staattisessa vertailussa käytä nollaa. |

Jos syötät 78 Hz:n tuntumassa soivan sahabasson, kokeile cutoffia noin 234 Hz. Alempi resonanssi osuu 156 Hz:iin ja ylähuippu 234 Hz:iin. Varjo voi vahvistaa jo olemassa olevaa pohjaa tai myös heikentää sitä vaiheesta riippuen. Jos haluat selvästi uuden basson, etsi ääni, jossa kyseinen pohja on aluksi heikko ja ylemmät kaksi osasäveltä vahvoja.

## Käyttö suodinvalitsimessa (lisätty 25.12.2026)

`kh::Suodin` (Suotimet.h) tuntee Kuikan tyyppinä `tKuikka` (21, nimi "Kuikka LP"). `set (cutoff, reso, drive, luonne, analog)`:
LUONNE on Varjo, pari on aina 1 ja kaarto 0,5. ANALOG ei vaikuta. Viive on 31 näytettä kuten klassikoilla.

- **Taso on sovitettu muihin suotimiin.** Paljas `KuikkaFilter` vahvistaa hiljaista ääntä resonanssin kohdalla 13–20 dB.
  Valitsin kertoo lähdön luvulla `kuikkaMakeup (reso)` = 0,58 / (1 + 0,9 · reso²). Mitattu sahalla (110 Hz, huippu 0,5):
  vertailuasetuksella (cutoff 1,2 kHz, reso 0,3) −16,1 dB rms eli sama kuin muiden mediaani, ja täydellä resonanssilla suurin
  huippu on 0,76. Jos käytät `KuikkaFilter`ia suoraan, käytä samaa kerrointa.
- **Varjo kuuluu vain osumakohdissa.** Mitattu 78 Hz:n sahalla: kun cutoff on 3 × nuotin taajuus, pohja nousee 5–12 dB
  (ohuella äänellä eniten). Kohdissa 2×, 2,5×, 3,5× ja 4,5× Varjon osuus on −28…−38 dB eli käytännössä kuulumaton;
  6×:ssä se vahvistaa toista osasäveltä. Vapaassa pyyhkäisyssä Varjo siis vain välähtää. Syntikassa: cutoff seuraamaan
  nuottia (keytrack 100 %) ja perustaso `kh::Suodin::kuikkaCutoff (nuottiHz)` eli +19 puolisävelaskelta.
- **Varjon taso riippuu tulon tasosta.** Hiljaisella tulolla se putoaa kaksi desibeliä jokaista tulon desibeliä kohden
  (kahden tason tulo), joten nuotin häipyessä Varjo häipyy nopeammin kuin muu ääni.
- Kuorma on noin 0,7–0,8 % yhdestä ytimestä instanssia kohden (48 kHz, mitattu Linuxilla).

Näyte: [samples/kuikka_demo.mp3](../samples/kuikka_demo.mp3). Pätkät: 0 s tavallinen alipäästö pyyhkäisten, 5,5 s Kuikka
pyyhkäisten, 11 s ohut basso ja cutoff = 3 × nuotti ilman Varjoa, 16,5 s sama Varjolla, 22 s D + A, 26 s sama Varjolla.
Näyte on tehty paljaalla suotimella ennen tasonsovitusta, joten sen tasot eivät ole vertailukelpoisia muihin näytteisiin.

## Asetukset ja automaatio

Taulukossa ovat alkuperäisten kuuntelukokeiden asetukset. Äänitiedostot ja erillinen tiedostotyökalu eivät sisälly kirjastoon. R tarkoittaa resonanssia, P paria, S varjoa, D säröä ja G kaartoa. Taajuusliikkeet skaalautuvat otoksen kestoon. E seuraa lähdeäänen voimakkuutta välillä 0–1.

| Nro | Ääni | Cutoff (Hz) | R | P | S | D | G |
|---|---|---|---|---|---|---|---|
| 0 | 01 Saha | 115 → 6 300 → 115 | 0,88 | 0,97 | 1 | 0,28 | 0,84 |
| 1 | 02 Kohina | 170 → 9 650 → 170 | 0,97 | 0,99 | 0,96 | 0,16 | 0,84 |
| 2 | 03 Happo | Kaksi kaarta 142–620, kerroin 0,54 + 1,75 E² | 0,83 | 0,80 | 0,85 | 0,82 | 0,94 |
| 3 | 04 Pulssi | Kaksi kaarta 185–2 020, kerroin 0,86 + 0,51 E | 0,85 | 0,99 | 0,96 | 0,53 | 0,91 |
| 4 | 05 Sukellus | Pysähdykset 233 ja 278, lopussa 64 | 0,88 | 0,97 | 1 | 0,84 | 0,74 |
| 5 | 06 Kiertorata | Pysähdykset 440 ja 990 | 0,77 | 1 | 0,85 | 0,12 | 0,43 |
| 6 | 07 Pikselit | Kaksi kaarta 660–3 200 | 0,84 | 0,91 | 0,93 | 0,32 | 0,94 |
| 7 | 08 Kone | Kaksi kaarta 250–4 980, kerroin 0,84 + 0,56 E | 0,95 | 0,96 | 0,98 | 0,46 | 0,72 |

Äänenvoimakkuutta seuraavien asetusten 2, 3 ja 7 palautumisajat ovat 34, 67 ja 52 ms. Tämä ohjaus lasketaan tiedostotyökalussa. C++-ydin vastaanottaa halutun cutoffin näyte kerrallaan.

## Varjo-koe

Vertailu käyttää 06 Kiertorata -otoksen kohtaa 2,60–5,85 s. Cutoff pysyy 440 hertsissä, R on 0,81, D ja G ovat nollassa. Erillisen kuuntelukoosteen vaiheet ovat seuraavat.

| Alku sekunteina | Mitä kuuluu |
|---|---|
| 0 | Kuiva lähde |
| 3,50 | Alipäästö ja ylempi resonanssi |
| 7,00 | Molemmat resonanssit |
| 10,50 | Molemmat resonanssit ja täysi Varjo |
| 14,00 | Pelkkä Varjo. Edellisen kahden version erotus on laskettu ennen kuuntelutasojen tasausta. |

Viimeinen katkelma on nostettu omalle kuuntelutasolleen. Se näyttää millainen ääni lisättiin, ei sen tarkkaa osuutta miksauksessa.

![Varjo saman näytteen spektrissä](kuikka-spektri.png)

Spektrissä on 3,00–5,00 s lähteestä, Hann-ikkuna ja 0,1 Hz:n välein laskettu FFT nollatäytöllä. Näytepituus rajoittaa taajuuksien todellista erottelukykyä. Vertailutaso on kummankin version oma huippu noin 440 hertsissä. Alueen 143–149 Hz korkein kohta muuttui −38,5 dB:stä −1,2 dB:iin. Aluehuippujen ero on siis 37,3 dB juuri tässä otoksessa. Uusi 146,1 Hz:n huippu vastaa mitattujen 439,9 ja 293,8 Hz:n erotusta. 293,8 Hz:n huippu pysyi arvossa +0,3 dB.

## C++17-käyttö

Lisää include/ kääntäjän hakupolkuun. Luo joka kanavalle oma olio. Kutsu prepare-metodia alussa ja näytetaajuuden muuttuessa. Säilytä olio äänilohkojen välillä.

```cpp
#include "Kuikka.h"

kh::KuikkaFilter left;
kh::KuikkaParams controls{440.0, 0.81, 1.0, 1.0, 0.0, 0.0};

void prepare(double sampleRate) {
    left.prepare(sampleRate);
}
float processOne(float input) {
    return 0.125f * left.process(input, controls);
}
```

Esimerkissä on noin 18 dB vaimennusta lähtöön. Aloita pienellä monitoritasolla ja aja kirjaston kh::SafetyChain aina viimeisenä processBlockissa. Resonanssit voivat ylittää digitaalisen täyden tason. Sisäinen ±4:n hätäraja ei suojaa 0 dBFS:n ylitykseltä. Mahdollisen DC-komponentin poistoon voi käyttää erillistä hyvin matalaa ylipäästöä.

- Kaksi TPT-tilamuuttujasuodinta muodostaa pääreitin. Vaimennuskertoimet ovat 1,847759 ja 0,765367. Kaikkien kolmen viritystaajuuden kertoimet lasketaan erikseen, jotta taajuussuhteet säilyvät myös yläpäässä.
- Kummankin resonaattorin Q on 1,6 + 37 R³. Kuutiokäyrä jättää säätimen alkupuolelle tilaa leveille korostuksille. Kummankin vaihesignaalin yhteinen pehmeä tasonsäätö hillitsee huippuja muuttamatta keskinäistä suhdetta. Varjohaaran kaistanpäästön Q on 1 / (0,30 − 0,235 R).
- Sisäinen 2× ylinäytteistys ja 63-kertoimiset FIR-suodattimet vähentävät epälineaarisen käsittelyn synnyttämää laskostumista. Ne lisäävät 31 näytteen kiinteän viiveen, noin 0,65 ms taajuudella 48 kHz. Kysy se metodilla kh::KuikkaFilter::latencySamples(). Suotimen taajuudesta riippuva vaiheviive tulee tämän päälle. Laskostumista voi edelleen esiintyä kovalla säröllä.
- Prosessointi ei varaa muistia eikä käytä lukkoja. Säilytä suotimen tila lohkojen välillä.
- Koodi käsittelee näytetaajuuksia 8–384 kHz. Epäkelpo tulonäyte korvataan nollalla. Erillistä sävelentunnistinta, itsestään soivaa oskillaattoria tai nuottitietoa ei käytetä.

## Tarkistukset

Aja [testi](../tests/kuikka_test.cpp) repon juuresta Linuxilla. Testi tarkistaa dokumentin mitatut väitteet (Butterworth-vaste, erotusääni, summaäänen vaimennus), Varjo-haaran vaikutuksen, SafetyChain-yhteiskäytön, hiljaisuuden, virhesyötteet, parametrimuutokset, vaimenemisen ja nollauksen kahdeksalla näytetaajuudella.

```sh
g++ -std=c++17 -O3 -Iinclude tests/kuikka_test.cpp -o /tmp/kuikka_test
/tmp/kuikka_test
```

## Taustaa

Kaksoisresonansseja käytetään esimerkiksi [Nekyia Circuitsin Ceremonyssa](https://nekyiacircuits.com/product/ceremony/). [Harald Bode kuvaa vaiheensiirtoon ja kertolaskuun perustuvaa sivukaistan vaimennusta](https://electroacoustique.ca/en/econtact/13_4/bode_history/). Kuikan oma ratkaisu yhdistää kiinteän kvintin, kumpaakin syötekaistaa käyttävän erotusäänen, sen mukana liikkuvan kaistanpäästön ja pyyhkäisyn suunnan. Maailmanlaajuista ainutlaatuisuutta ei ole varmistettu.
