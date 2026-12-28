# Ruutu 0.1 · Windows-koesoitin

Neljä MIDI-raitaa (kanavat 1–4), 32 riviä. Sovellus käynnistyy tyhjänä.
Muokkaukset ovat tilapäisiä ja häviävät suljettaessa.

- Napsauta ruutua. Z S X D C V G B H N J M vastaa kromaattista oktaavia,
  Q aloittaa ylemmän oktaavin. +/- vaihtaa oktaavia. Nuolilla siirrytään.
  Shift lisää äänen samalle riville. Delete tyhjentää solun.
- Tab vaihtaa näkymää. Pianorullassa piirrä tyhjään, siirrä keskeltä
  ja venytä reunasta. Rulla vierittää sävelkorkeutta. Ctrl+Z ja Ctrl+Y
  kumoavat ja palauttavat.
- F5 aloittaa alusta, F6 valitun raidan riviltä ja F8 pysäyttää.
  Lyhyt raita kiertää pituutensa mukaan. Rivien värit ilmaisevat
  nimellisen askelpaikan ennen ajoitussiirtoja.
- Oikealla painikkeella valitset työkalun, raidan pituuden, nopeuden,
  swingin tai hajonnan. Riville saa todennäköisyyden, kierrosehdon,
  ajoitussiirron, toistoja, sävelmuutoksen toistoa kohti ja katkaisun.
  96 pulssia = 1/16. Esimerkiksi 48 soittaa kaksinkertaisella nopeudella.
- MIDI IN syöttää nuotit askelittain. OUT valitsee sisäisen testiäänen
  tai ulkoisen laitteen. Alareuna lähettää piirrettyä CC 74 -automaatiota
  MIDI-lähdöstä. Testiääni on siniaalto ilman suodinta.
- Käyttöliittymäajastin palvelee kokeilua. DAW:ssa kutsu Clock::tick
  äänilohkosta ja sijoita tapahtumat oikeille näytepaikoille. Säilytä
  Clock lohkosta toiseen ja lähetä stop ennen kelausta. Käytä vakaata
  Clip-näkymää. Yleinen lukitus on CC-arvo, jonka seuraava komento korvaa.
  Groove-taulukko on käytettävissä C++-rajapinnassa.

Kääntäminen repon juuresta Windowsissa (Visual Studio ja CMake 3.22+)

    cmake -S tools/ruutu -B build -A x64
    cmake --build build --config Release --parallel
