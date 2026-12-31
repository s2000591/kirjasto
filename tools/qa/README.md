# Äänenlaadun ja VST3-yhteensopivuuden testit

C++17 ja JUCE 8. Testit eivät tarvitse äänilaitetta. Windowsin VST3-mittauksille tarvitaan Python 3.12 ja NumPy 2.2.6. Käytä vain luotettavia plugineja. Työkalut lataavat niiden suoritettavan koodin.

## Ota käyttöön

Lisää CMakeen JUCE-määrityksen jälkeen `add_subdirectory(lib/kirjasto/tools/qa)`. Esimerkki effects-repon juuresta Windowsissa, PowerShell 7. Oletuksena dist sisältää yhden tai useamman kootun .vst3-paketin, yksi luokka per paketti, stereotulo ja -lähtö.

```powershell
$qa = "lib/kirjasto/tools/qa"
cmake -B build -A x64 -DFX_BUILD_TESTS=ON
cmake --build build --config Release --target AudioProbe --parallel 3
python -m pip install numpy==2.2.6
& "$qa/pluginval.ps1" -Destination validators
$probe = "build/$qa/AudioProbe_artefacts/Release/AudioProbe.exe"
python "$qa/run.py" --dir dist --pluginval validators/pluginval.exe --probe $probe --out results
```

[pluginval 1.0.4](https://github.com/Tracktion/pluginval/releases/tag/v1.0.4) ladataan alkuperäisestä Windows-julkaisusta ja ZIP tarkistetaan SHA-256:lla. Työkalua ei jaella pluginpaketissa. Taso 5, satunnaissiemen 421, käyttöliittymä mukana. Syvempään ajoon lisää `--strictness 10`. pluginvalin oma aikakatkaisu on 60 s ilman tulostetta. Kunkin aliohjelman enimmäisaika on 300 s per plugini. Aja uudessa tuloshakemistossa. `--expected N` vaatii tasan N pakettia.

## Mitä mitataan

- Kirjaston CI ajaa C++-testit myös ilman JUCEa. `tests/audioqa_test.cpp` käyttää samaa EQ:ta viidellä nopeudella, mittaa oikeat lähtönäytteet sekä tarkistaa automaattisen tasonkorjauksen. Leikkurin sivutaajuus raportoidaan neljällä muodolla. InspectionTest, MasteringTest ja MixToolsTest mittaavat mm. resonanssien paikannusta, sävelen eristystä, äänekkyyttä, huippuja ja sivuketjuvaimennusta.
- AudioProbe avaa jokaiselle kokeelle uuden instanssin tehdasasetuksilla. Erilliset prosessit per paketti. Tulot ja lähdöt käsitellään liukulukuina väliaikaishakemistossa. Raportti sisältää VST3-binaarin tiivisteen, Git-version, testikohtaiset asetukset ja tulokset. Säilytä myös pluginval.log ja probe.log.
- Oletus on 48 kHz ja 256 näytettä. Normal on sekunnin stereomonisävel, repeat täsmälleen sama uudestaan. Bounce asettaa offline-lipun, large käyttää 2048 näytettä ja odd vaihtelee lohkoja 1–256 näytteen välillä. Null on erotuksen RMS suhteessa normaalin lähdön RMS:ään. Alle −180 dB rajataan. Muuttuvien efektien toistoero voi peittää lohkokoon vaikutuksen. Keskiarvo DC sisältää myös käynnistymisen. CPU on käsittelyajan osuus yhden ytimen reaaliaikabudjetista ja max_us pisin mitattu kutsu. Pilvikoneen kuorma vaihtelee.
- Impulssi vasemmalle 250 ms kohdalla 44,1/48/96 kHz. Latency on ilmoitus, peak_at on suurimman vasemman näytteen paikka suhteessa impulssiin. Oikean lähdön taso voi kertoa tarkoituksellisesta stereolevityksestä. Bypass vertaa yksittäistä impulssia ilmoitetun viiveen mukaan siirrettyyn kuivaan impulssiin. Kaikuhännän huippu ei yksin osoita latenssivirhettä.
- 1 kHz:n sinin perusääni ja monisävelen vasemman kanavan 113/999/6101 Hz mitataan kolmella näytetaajuudella. H2–H5 ilmoitetaan suhteessa perusääneen. IMD on 19 ja 20 kHz:n synnyttämä 1 kHz:n komponentti dBFS. HF on 6,3 kHz 0,8 amplitudilla. Jäännökseen sisältyvät muut kuin perusääni, sen harmoniset ja DC. Se sisältää myös kohinaa ja modulaatiota. Erittäin heikolla perusäänellä suhdeluku on epäluotettava. Leikkurille mitataan lisäksi 3,3 kHz:n laskostumistuote +18 dB:n ajolla.
- Tasoportaat −36…0 dBFS, yksi sekunti per askel. Mitataan viimeisen 250 ms:n RMS-suhde. Resonanssitestin kohinassa neljä yhtä voimakasta siniaaltoa. Mittaus kertoo käsittelyn vaikutuksen niiden tasoon. Analysoiva työkalu voi tarkoituksella päästää kaikki läpi.
- Viiden miksauspluginin Auto Gain pois/päällä, kuusi sekuntia ja viimeisen sekunnin RMS. Tehdasasetus voi käsitellä vain vähän. Katolle 12 kHz:n sini 45 asteen vaiheessa, noin +4 dBFS. Sample on näytehuippu ja sine_peak vakaan sinin huippuarvio. Toisessa kokeessa käytetään 19,2 kHz:n siniääntä lähtövaiheella 0 ja mitataan vakaan jakson huippu 64-kertaisella Fourier-interpoloinnilla (edge). Molemmat ovat rajattuja kokeita.
- Rivit, joiden pluginval tai probe on eri kuin 0, pysäyttävät testityön kaikkien ajojen jälkeen. Myös tyhjä lista, puuttuvat mittaukset ja ei-äärelliset lähtönäytteet aiheuttavat virheen. Flags ovat tutkittavia havaintoja. Rajat löytyvät metrics.py:n observations-funktiosta. Älä tee kuultavuuspäätelmiä yksin luvuista. Pitkäaikainen muistivuoto, kaikki presetit, eri DAW:t ja kaikki automaatioyhdistelmät jäävät tämän ajon ulkopuolelle.

Aja `python tools/qa/test_metrics.py` kirjastorepossa tarkistaaksesi, että vertailu tunnistaa tunnetun vaimennuksen ja rikkinäisen lähtödatan.

Effects käyttää lisäksi valintaa `--deep`. Se ajaa jokaiselle paketille erillisen tason 10 tarkistuksen ja tallentaa sen tuloksen sarakkeeseen level10 sekä lokiin level10.log. Tämä lisäkoe on neuvoa antava. Tason 5 ja varsinaisen mittauksen epäonnistumiset pysäyttävät edelleen julkaisun. Uusinta-ajossa commit on testatun binäärin käännösversio ja qa_commit mittaustyön versio.

### Toistettavat DSP-tarkistukset

- MasteringTest tarkistaa rajan −1 dBFS neljällä näytetaajuudella, kahdella interpolointikertoimella ja 12 lähtövaiheella. Lisätaajuudet ovat fs/3, 0,4 fs ja 0,45 fs. Vakaan sinin amplitudi lasketaan kokonaisista jaksoista RMS-arvon avulla. Erillinen koe syöttää katkottua siniääntä ja laajakaistaista kohinaa. Lähdön huiput arvioidaan pidemmällä, 512 kertoimen suotimella vaihetta kohti ja 16× interpoloinnilla. Kokeet eivät takaa rajaa kaikille signaaleille.
- audioqa_test edellyttää alle −70 dBc:n tasoa 3,3 kHz:n sivuäänelle kaikilla neljällä leikkauskäyrällä. Seuraa myös koko jäännöstä AudioProben drive18_*_residual_dbc-sarakkeista, sillä yksittäinen laskostumistuote voi hävitä muiden jäädessä kuuluviin.
