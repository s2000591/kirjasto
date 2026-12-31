# Miksaus ja analyysi C++17

Ota include-hakemisto hakupolulle. Kolme ensimmäistä otsaketta käyttävät nimiavaruutta `kfx::inspect`. Älä alusta puskureita audiokutsussa. Kutsu prepare uudelleen näytetaajuuden vaihtuessa.

| Tiedosto | Käyttö |
|---|---|
| Inspection.h | History(rate, seconds) tallentaa stereopareja 64-bittisillä atomisilla operaatioilla. Yksi kirjoittaja kutsuu tick joka näytteellä ja publish lohkon lopussa. Lukija saa written-laskurista loppukohdan. Lue vain valmiita ikkunoita ennen ylikirjoitusta. Spectrum.prepare(rate) ja analyse(history,end) kuuluvat käyttöliittymään tai työjonoon. Band ja Isolate jakavat äänestä kaistan ja jäännöksen. |
| Mastering.h | Loudness.tick palauttaa uuden tuloksen noin 100 ms välein alun 400 ms jälkeen. Anna monolippu yhdellä kanavalla. TruePeak.tick käyttää kerrointa 4 tai 8 ja 16 näytteen tutkintaviivettä. Ceiling.tick tarvitsee lineaarisen rajan sekä palautuskertoimen 1−exp(−1/(sr·sekunnit)). Ilmoita delay.size() isännälle. |
| MixTools.h | Duck ohjautuu toisesta stereoparista. overlap arvioi yhteistä energiaa. Match seuraa kahden lähteen tehosuhdetta. Clip käyttää 4× ylinäytteistystä ja viivästää 32 näytettä. |
| MixAutoGain.h | mixdsp::AutoGain on Effectsistä siirretty kuivan ja käsitellyn äänen tasonsovitus. Kohdista viiveet ennen process-kutsua. Lisää käsisäätö vasta paluukertoimen jälkeen. |

Mittarit ovat arvioita. LUFS-I käyttää 0,1 LU:n histogrammia. Interpoloitu huippu riippuu suotimesta. Testaa myös ulkoisella mittarilla.

Aja jokaiselle testeistä InspectionTest, MasteringTest ja MixToolsTest esimerkiksi `g++ -std=c++17 -O2 -Iinclude tests/InspectionTest.cpp -o /tmp/inspection && /tmp/inspection`. Effects ajaa ne lisäksi CTestillä.
