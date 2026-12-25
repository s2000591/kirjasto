# Z-plane 3 · toteutus ja ideat

## Miksi

Miaun ääntöväylän kokeilu toi esiin kaksi rajoitusta. Yleinen Suodin välitti aina
mallin 0, ja mallien kaksi tilaa riittivät vain yhteen ennalta määrättyyn liikkeeseen.
Esimerkiksi suun avautumista ja soinnin terävyyttä on hyödyllistä liikuttaa erikseen.
Sama rakenne palvelee sointujen, materiaalien ja epätavallisten resonanssien kokeiluja.

## Rajapinta

```cpp
#include "Suotimet.h"
kh::Suodin s;
s.prepare (48000, 1);
s.setType (kh::Suodin::tZPlane);
s.setZPlane (15, 0.6);           // Haamukuoro, Y
s.set (1000, 0.45, 0, 0.25, 0); // Hz, resonanssi, drive, X, analogisuus
float out = s.process (0.1f);
```

Aseta malli ja Y ennen set-kutsua. Suorassa kh::ZPlane-luokassa käytä setMode,
setMorph ja setY. ClassicFilter käyttää set-kutsun mode- ja morph-arvoja
sekä setZPlaneY-metodia. Mallien nimet saa ZPlane::cube(i).name-kentästä.
Omassa valikossa käytä numCubes()-määrää. Vanha mallinumerointi 0–10 ja oletus
Vokaali A-U säilyvät. Vanhat mallit eivät reagoi Y-akseliin.

X ja Y ovat välillä 0–1. X kulkee A:sta B:hen alareunalla ja C:stä D:hen
yläreunalla. Y siirtää alareunalta ylös. Seitsemän sarjaan kytketyn osan
taajuudet ja Q sekä lopun alipäästön taajuus interpoloidaan logaritmisesti,
vahvistukset desibeleinä. Siirto 1 kHz säilyttää nimellistaajuudet.
Resonanssi vaikuttaa edelleen Q-arvoon ja korostusten sekä lovien syvyyteen.
Käytä hitaasti muuttuvia ohjauskäyriä, koska käyränvaihtoon ei sisälly
ristihäivytystä. Jatkuvia arvoja päivitetään 16 näytteen välein, FM:llä
joka näytteellä. Sisäinen näytetaajuus on kaksinkertainen. Kuivassa
rinnakkaisreitissä huomioi 31 näytteen viive ja jätä korostuksille tilaa.
Aja yhteinen turvaketju pluginin viimeisenä vaiheena.

## Kaikki 29 ideaa

Numero tarkoittaa toteutettua mallia. Muut ovat jatkoideoita. Nykyiset vasteet
on suunniteltu käsin. Nimet kuvaavat tavoiteltua sointia ja liikettä.

### Musikaaliset ja oudot

| Malli | X | Y tai jatkoidea |
|---|---|---|
| 15 Haamukuoro | Vokaalin tapaan siirtyvät piikkiparit | Parit erkanevat ja ylempi rekisteri avautuu |
| 16 Spektrihissi | Seitsemän kiertävää kaistaa nousee tai laskee | Laajuus 5–7 oktaavia ja kasvava terävyys |
| 17 Särkyvä harmonia | Harmoninen sarja hajoaa epäsäännöllisesti | Lähtösarja vaihtuu kohti parittomia osasäveliä |
| 18 Sointupilvi | Alhaalla a-mollista A-duuriseptimin säveliin (A–C♯–E–G♯) | Ylhäällä avoimempia kvartti- ja kvinttipinoja |
| 19 Musta aukko | Erilliset kaistat kerääntyvät samaan kohtaan | Piikit vaihtuvat syveneviksi loviksi, keskus 700–1450 Hz |
| 20 Käänteinen vokaali | A–U lovina | Yläreunassa E–I. Alkuperäisen vokaalin kanssa vastakkaiset painotukset |
| 21 Ruostuminen | Harmonisesta epäsäännölliseksi metalliksi | Terävämpi yläpää ja piikkien vaihtuminen loviksi |
| 22 Unikone | Leveät, vaeltavat painotukset | Korostusten ja varjojen paikat vaihtuvat |
| 23 Magneettinauha | Alapään korostus siirtyy ja yläpää vaimenee | Kuluminen syventää keskialueen lovia. Huojunta tulee erikseen Jousen Patinasta |
| 27 Putkiradio | Lämpimästä kotelosta kapeaan radiokaistaan | Keskialueen resonanssit erottuvat |
| 28 Aavejouset | Harmonisen sarjan pohja nousee 110 → 165 Hz | Parittomien osasävelten korostukset muuttuvat loviksi |
| 29 Revontulet | Alhaalla kaistat nousevat, ylhäällä laskevat | Korostukset vaihtuvat loviksi lähes neutraalin keskikohdan kautta |
| Radioteleskooppi | Kapeat resonanssit etsivät signaalia | Pysäytä haku hetkeksi, kun kaistan energia kasvaa |

Spektrihissi on erikoistapaus. X on vaihe. Aja saha 0–1 esimerkiksi kahdeksassa
sekunnissa. Seitsemän kaistaa on porrastettu tasaisesti logaritmisella akselilla.
Kunkin kaistan dB-korostus vaimenee sinin neliöllä nollaan ennen paluuta.
X:n arvot 0 ja 1 tuottavat saman vasteen. Vaihetta voi liikuttaa myös taaksepäin.
Hissi ei siirrä tulosignaalin virettä. Kohina tuo liikkeen esiin parhaiten.

Särkyvä harmonia ja Sointupilvi käyttävät 220 Hz:n pohjaa. Kokeile
cutoff = 1000 × nuotin taajuus / 220. Vanhan Harmonisen kamman pohja on 1000 Hz,
joten sille cutoff on suoraan nuotin taajuus. Resonanssit tarvitsevat energiaa
tulosta. Kokeile myös kohinaa, jousipadia ja sointujen jälkikaikua.

### Ääntöväylät ja eläimet

| Malli | Liike ja kokeilu |
|---|---|
| 11 Kissan suu | X avaa suun suljetusta mouruun. Y vie pehmeästä voimakkaampaan ja kirkkaampaan |
| 12 Nenäontelo | X lisää vuorottelevia piikkejä ja lovia. Y nostaa ja terävöittää nenäsointia |
| Kuono | Lyhyestä pitkään, eri resonanssit liikkuvat eri suhteissa |
| Kurkunpää | Pehmeästä puristuneeseen, seuraa äänihuulten painetta |
| Petoeläin | Pennusta suureksi kuvitteelliseksi pedoksi |
| Sähinä | Hengityksestä vihaiseksi sihinäksi kohinan avulla |
| Kidukset | Ilmasta vedenalaiseksi, liikkuvia onteloresonansseja |
| 24 Kaksoiskurkku | X avaa suuta. Y tuo toisen, vastakkaiseen suuntaan liikkuvan resonanssiryhmän |

Miaussa kokeile X-ohjausta suun avautumisesta ja Y-ohjausta paineesta tai
äänekkyydestä. Vertaa suodatusta ennen nykyisiä formantteja ja niiden jälkeen
sekä säädä kuivan äänen osuutta. Liian voimakas kaksinkertainen suodatus voi
peittää jo mitatun sävyn. Jatkossa sovita Kissan suu oikeista äänitteistä.
Mahdolliset neljä kulmaa ovat kehräävä suu, pehmeä miau, murina ja raivokas
mouru. Kahdeksan kulman versiossa kolmas akseli voisi muuttaa eläimen kokoa.
Miaun omaan koodiin ei tehty muutoksia tässä kokeessa.

### Akustiset materiaalit

| Malli | Liike ja kokeilu |
|---|---|
| 13 Peltipurkki | Pienestä purkista öljytynnyriin. Y tuo lommoja, lovia ja vaimennusta |
| 14 Ontto puu | Kuivasta kapulasta onttoon runkoon. Y kirkastaa ja pidentää sointia |
| 25 Lasimalja | X vaihtaa paksusta ohueen lasiin. Y erottaa kaksi lähekkäistä resonanssiparia |
| Jousiteräs | Jäykästä levystä värähteleväksi jouseksi |
| Keramiikka | Saviruukusta posliinikuppiin |
| 26 Jää | X nostaa painotusta jääkentästä ohueen jäähän. Y terävöittää vuorottelevia lovia ja piikkejä |
| Kalvo | Löysästä rummunkalvosta kireäksi |
| Simpukankuori | Pienestä ontelosta suureen humisevaan onteloon |

Kokeile samoja pisaroita Sateessa, hyönteisten ääniä Suossa ja lyhyitä iskuja
Rumpusyntikassa. Lyhyisiin iskuihin sopii myös jälkivasteen mittaus eri Q-arvoilla.

## Seuraavat moottorikokeet

- Lisää kahdeksan riippumatonta kulmaa ja kolmas interpolointisuunta.
  Säilytä taajuussiirto ja resonanssi erillään kulmien valinnasta.
- Salli omat neljä kulmaa. Pudota esimerkiksi maukaisu, haukahdus, vokaali ja
  nariseva ovi eri kulmiin. Arvioi spektrin verhokäyrä äänen perustaajuuden
  huomioivalla tasoituksella, sovita seitsemän piikkiä tai lovea sekä alipäästö.
  Kohdista vastaavat resonanssit kulmien välillä ennen interpolointia.
  Näytä sovitusvirhe ja salli käsikorjaus. Tee analyysi äänisäikeen ulkopuolella.
- Tutki erillistä efektipluginia, jossa on XY-ohjaus, kulmien tallennus,
  sävelkorkeuden ja voimakkuuden seuranta sekä reititys automaatioon.
  Esikokeeksi ristiin eri eläinten ääniä ja epäorgaanisia materiaaleja.

## Toistettavat demot ja testit

```sh
g++ -std=c++17 -O3 -Iinclude demos/render_zplane3.cpp -o render_z3
./render_z3 16 > hissi.f32
ffmpeg -f f32le -ar 48000 -ac 2 -i hissi.f32 -b:a 320k hissi.mp3
g++ -std=c++17 -O2 -Iinclude tests/zplane3_test.cpp -o z3test
./z3test
```

Käytä POSIX-kuorta. Tilat 15–22 käyttävät samaa 16 sekunnin kohinaa ja sahaa.
Tilat 13–14 käyttävät puolen sekunnin välein toistuvia iskuja. Tilat 10–12
lukevat vakiosyötteestä 48 kHz:n stereoääntä (float32, lomitettu, 9,6 s).
Vain tässä demo-ohjelmassa 10 on kuiva vertailu. Kirjastossa 10 on Radiokaaos.
Miau 0.8:n tools/mouru.cpp tilassa 2 tuotti lähtöäänen. Soittimeen vietäessä
jokaiselle tiedostolle asetettiin yksi vakiokerroin ennen MP3-pakkausta,
RMS 0,052 tai huippu 0,77 sen mukaan kumpi rajoitti ensin.

Testi vertaa valitsinta suoraan toteutukseen, tarkistaa vanhojen mallien
riippumattomuuden Y:stä, uusien akselit, hissin päätepisteet ja moduloinnin
22,05–192 kHz:n näytetaajuuksilla. Aiempi classics_test kattaa myös FM:n.

## Jousivertailu 23–29

`g++ -std=c++17 -O3 -Iinclude demos/render_patina.cpp -o render_patina`
ja `./render_patina 27 < jousi.f32 > radio.f32` (POSIX, 48 kHz, lomitettu
stereo, float32). Sama puhdas Jousi-otto jokaiselle suotimelle. X kulkee
kosinikäyrällä edestakaisin ja Y alhaalta ylös koko otoksen aikana.
Viive poistetaan alusta ja loppuun syötetään vastaava määrä nollia.
Kaikki seitsemän mallia muokkaavat lähteen spektriä. Aavejouset ei lisää
uusia soittajia eikä Putkiradio generoi asemakohinaa.
