# Takaisku

C++17, stereo, märkä signaali. Valmistele yksi instanssi per signaalipari. Kutakin silmukkaa voi käyttää myös erikseen. Aloitusarvot on tarkoitettu ulkoiselle äänelle.

```cpp
#include "Takaisku.h"
kfx::Takaisku fx;
fx.prepare(48000);
kfx::Takaisku::Params p;
p.hz=220;
p.body=kfx::Takaisku::Lasi;
p.material=.7;
fx.set(p); // lohkon rajalla
double l=.25, r=.25;
fx.process(l,r); // näytteittäin
```

- Kieli ja Lasi käyttävät murto-osaviivettä ja neljää vaiheensiirrintä. Lasi säätää dispersiota. Perustaajuuden vaihekorjaus olettaa yhden näytteen palauterekisterin. Suora positiivinen palaute, keskellä oleva stereokierto ja puhdas silmukka ovat virityksen vertailukohta. Käänteinen palaute, stereokierto ja silmukan sisäiset muunnokset muuttavat resonansseja.
- Solut portittaa 16 moodia kuudella solusäännöllä. Kilpailu vähentää pitkään soineiden moodien painoa ja säätää yhteisen silmukan energiaa. Hengitys seuraa neljän kaistan voimakkainta aluetta ja lukee siitä kaksi päällekkäistä raetta. Se on karkea spektriseuranta.
- colour valitsee puhtaan, kyllästyksen, purkausmallin, aaltojakson, 8 × 8 DCT-kvantisoinnin, rengasmodulaation tai rajatun vaiheenseurannan. position 0 ennen, 1 silmukassa, 2 jälkeen. drive sekoittaa käsittelyä, shape säätää luonnetta. Kuvavirhe viivästyttää muunnoshaaraa 64 näytettä. Aaltojakso käyttää edellistä nousevien nollakohtien väliä.
- freeze kierrättää 200 ms märästä historiasta 10 ms ristihäivytyksellä. Vapautus jatkaa pysäytettyä mallia. reset tyhjentää tilan. Käytä lopussa SafetyChainia.
- Testi: g++ -std=c++17 -O2 -Iinclude tests/takaisku_test.cpp -o testi && ./testi

Innoitus: [Isobar Serratus](https://isobar.studio/serratus). Algoritmit ovat omia toteutuksia. Parametrit ja signaalitie poikkeavat esikuvasta.
