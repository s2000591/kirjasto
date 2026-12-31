# Säästötila soitossa, täysi laatu renderöinnissä

Ohje kaikille plugineille, kun niissä on ylinäytteistystä tai muuta raskasta laskentaa.

**Käyttäjän linjaus 31.12.2026:** pluginissa voi olla erillinen säästötila livesoittoon, ja renderöinti tehdään aina 100 %:n laadulla. Varo tapauksia, joissa huonompi laatu on osa soundia.

Loput tästä ohjeesta ovat Clauden tarkennuksia.

## Ensin optimointi

Lisää säästötila vasta, kun turha työ on poistettu ja [kuorma](Kuorma.md) on mitattu. Säästötila tuo aina riskin, että soitto ja renderöinti kuulostavat eri tavalla. Kevyt plugini ei tarvitse sitä.

## Kaksi eri asiaa

| | Soundin laatu | Säästötila |
|---|---|---|
| Kysymys | Miltä tämän pitää kuulostaa? | Paljonko kone jaksaa juuri nyt? |
| Tallennus | Projekti ja presetti | Koneen asetus, ei presettiin |
| Renderöinnissä | Sama kuin soitossa | Aina pois |

**Säästötila ei saa koskaan nostaa eikä muuttaa valittua soundin laatua.** Jos käyttäjä on valinnut Kulmahiomakoneen Laatu-säätimestä 1x sen rosoisuuden takia, renderöidään 1x. Täysi laatu tarkoittaa sitä, mitä käyttäjä valitsi, ei suurinta mahdollista.

## Milloin huono laatu on osa soundia

Näihin säästötila ei koske, eikä renderöinti "paranna" niitä:

- tarkoituksellinen laskostuminen, bitit ja näytetaajuuden pudotus: Bittimurska, Digiviive, lofi-ytimet, chip-palikat
- vanhan digitaalisen laitteen tai pluginin mallit: Muovi 12 / 24 / Moog (2002), Amiga-tilat
- käyttäjän valitsema 1x tai muu karkea laatu

Ole varovainen näissä, koska kellon muutos voi muuttaa soundia, vaikkei se olisi tarkoitus:

- suotimen itseoskillointi ja takaisinkytketyt silmukat: viritys, taso ja kirkumisen kynnys
- kova särö ja taitto: laskostuminen kuuluu osana sävyä
- kaaottiset tai satunnaiset äänet: pienikin ero vie eri polulle

Jos ero kuuluu, jätä säästötila pois siltä osalta tai kerro siitä käyttöliittymässä.

## Mitä säästötila saa keventää

- ylinäytteistyksen kerrointa, epälineaaristen ratkaisujen kierroksia ja interpolointia
- ohjausnopeutta ja analyysin tiheyttä, jos liike pysyy sileänä
- näyttöjen piirtoa ja mittareita ensimmäisenä, koska ne eivät kuulu

Se ei saa muuttaa tasoa, virettä, verhojen aikoja, kaiun pituutta, äänien enimmäismäärää, satunnaislukujen järjestystä eikä parametrien arvoja.

## Toteutus

1. Tehollinen laatu lasketaan yhdessä paikassa: `säästö päällä && ! isNonRealtime()`. JUCE kertoo renderöinnistä kutsulla `setNonRealtime`. Se voi tulla kesken kaiken, joten lue tila lohkon alussa.
2. **Viive on sama molemmissa tiloissa.** Täytä kevyen tilan puuttuva viive viivelinjalla. Muuten raidat siirtyvät renderöinnissä.
3. Varaa molempien tilojen muisti `prepareToPlay`-kutsussa. Älä varaa mitään ääniketjussa.
4. Vaihda tila hiljaisuudessa tai lyhyellä ristiinhäivytyksellä. Nollaa heräävän tilan vanha sisältö.
5. Kaikki isännät eivät ilmoita renderöinnistä, ja reaaliaikainen vienti näyttää tavalliselta soitolta. Tarjoa siksi asetus **Täysi aina**.
6. Näytä tila käyttöliittymässä pienellä merkillä, esimerkiksi SÄÄSTÖ. Oletus on täysi laatu.

## Testit ennen julkaisua

- Renderöinti säästö päällä on bitilleen sama kuin säästö pois.
- Ilmoitettu ja mitattu viive ovat samat molemmissa tiloissa.
- Taso eroaa enintään 0,5 dB ja vire enintään sentin, myös kovalla särö- ja resoasetuksella.
- Vaihto kesken soivan nuotin ei naksahda eikä jätä ääntä jumiin.
- Kuorma mitataan molemmissa tiloissa. Jos säästöä on alle neljännes, tila ei ole vaivan arvoinen.
- Kuuntele tehdaspresetit molemmilla. Kirjaa ne, joissa ero kuuluu.

Kirjaston suotimien `setHq` ja `setOversampling` sopivat vaihtoon vain, kun viive tasataan: 2x on 31 ja 4x 37 näytettä. Kutsu myös nollaa suotimen tilan.
