// kirjasto/LogicRhythm.h — rytmejä Boolen logiikalla (klogic::Machine)
//
// Ajatus lainattu kahdesta Eurorack-järjestelmästä (ei kopio kummastakaan):
//   - Biopower Audio Cerebellum: kolme riviä × neljä saraketta. Sarakkeen signaali syntyy rivien AND- tai
//     XOR-yhdistelmästä, kulkee kellojakajan läpi ja voidaan kääntää (NOT). Rivit lukevat oletuksena sarakkeiden
//     edellisen askeleen arvoja, joten yhdestä kellosta syntyy toisiinsa kytkeytyneiden signaalien verkko.
//   - Xaoc Devices Leibniz: kahdeksanbittinen sana. Laskuri lisää joka kellolla vakion (vaihekertymä, kuten
//     Erfurt), sanaa kierretään, bittejä käännetään (Lipsk) ja maskataan (Gera). Jokainen bitti on yksi rytmi.
//
// Kaikki on deterministististä: samoilla asetuksilla sama kuvio, ja koko kuvion voi laskea etukäteen
// (preview). Ei varauksia, ei JUCEa: step() on turvallinen äänisäikeessä.
//
// Askeleen järjestys (yksi askel = yksi kellopulssi):
//   1. kohina (LFSR) ja sana lasketaan nykyisestä tilasta
//   2. rivit luetaan (sarakelähteistä edellisen askeleen arvo = takaisinkytkentä)
//   3. sarakkeet: IN ALL, rivien AND / XOR, jakaja, NOT
//   4. kaistat (lähdöt): A (op) B, taso tai nouseva reuna, aksentti
//   5. tila etenee: laskuri, jakajat, sarakkeiden muisti; LENGTH-askeleen kohdalla kaikki alkaa alusta
#pragma once
#include <algorithm>
#include <cstdint>

namespace klogic
{
constexpr int kRows = 3, kCols = 4, kLanes = 8, kBits = 8;

// Signaalilähteet (rivit, kaistat, laskurin kello, aksentti)
enum Src : int
{
    sOff = 0, sClock,
    sBit0, sBit1, sBit2, sBit3, sBit4, sBit5, sBit6, sBit7,
    sCol1, sCol2, sCol3, sCol4,
    sRowA, sRowB, sRowC,
    sNoise, sBar, sBeat,
    sCount
};
inline const char* srcName (int s)
{
    static const char* n[sCount] = { "OFF", "CLOCK", "BIT 0", "BIT 1", "BIT 2", "BIT 3", "BIT 4", "BIT 5", "BIT 6", "BIT 7",
                                     "COL 1", "COL 2", "COL 3", "COL 4", "ROW A", "ROW B", "ROW C", "NOISE", "BAR", "BEAT" };
    return n[std::clamp (s, 0, sCount - 1)];
}
// lyhyt nimi kapeisiin soluihin
inline const char* srcShort (int s)
{
    static const char* n[sCount] = { "--", "CLK", "B0", "B1", "B2", "B3", "B4", "B5", "B6", "B7",
                                     "C1", "C2", "C3", "C4", "RA", "RB", "RC", "NZ", "BAR", "BT" };
    return n[std::clamp (s, 0, sCount - 1)];
}

enum ColOp { opAnd = 0, opXor, opOr, opCount };
inline const char* colOpName (int o) { static const char* n[] = { "AND", "XOR", "OR" }; return n[std::clamp (o, 0, opCount - 1)]; }

// jakajan tila: BIN = binäärilaskuri (neliöaalto, jakso 2^k pulssia), DIV = joka N:s pulssi, LATCH = vaihtaa
// tilaa joka N:nnellä pulssilla (neliöaalto, jakso 2N)
enum DivMode { dBin = 0, dDiv, dLatch, dCount };
inline const char* divModeName (int m) { static const char* n[] = { "BIN", "DIV", "LATCH" }; return n[std::clamp (m, 0, dCount - 1)]; }

// kaistan operaatio
enum LaneOp { lA = 0, lAnd, lOr, lXor, lAndNot, lCount };
inline const char* laneOpName (int o) { static const char* n[] = { "A", "AND", "OR", "XOR", "A&!B" }; return n[std::clamp (o, 0, lCount - 1)]; }

struct Params
{
    int length = 0;               // askelta ennen kokonaan alusta aloittamista (0 = ei koskaan)
    int barSteps = 16;            // BAR-lähteen jakso (askelia)
    // kohina: maksimijaksoinen LFSR, pituus 3..16 bittiä (jakso 2^n - 1)
    int noiseBits = 16; uint32_t seed = 1;
    // sana (Leibniz)
    int wordClock = sClock;       // laskuri etenee, kun tämä lähde on päällä
    int add = 1;                  // lisäys joka kellolla 1..255
    bool down = false;            // vähennä lisäämisen sijaan
    int rotate = 0;               // kierto vasemmalle 0..7
    uint8_t invert = 0;           // käännettävät bitit (XOR)
    uint8_t keep = 0xFF;          // säilytettävät bitit (AND)
    // matriisi (Cerebellum)
    int inAll = sClock;
    int row[kRows] { sCol1, sCol2, sCol3 };
    bool node[kRows][kCols] {};
    int op[kCols] { opAnd, opAnd, opAnd, opAnd };
    int divMode[kCols] { dBin, dBin, dBin, dBin };
    int div[kCols] { 2, 4, 8, 16 };        // BIN: 1, 2, 4 .. 128 (muut pyöristetään alas kahden potenssiin); DIV/LATCH: 1..16
    bool invertCol[kCols] {};
    bool free[kCols] {};                    // sarake laskee jokaisen kellon (rivit ohitetaan)
    // kaistat (lähdöt)
    struct Lane
    {
        int a = sOff, op = lA, b = sOff;
        bool edge = false;                  // false = soi joka askeleella kun päällä, true = vain nousevalla reunalla
        int accent = sOff;
        bool mute = false;
    } lane[kLanes];
};

// yhden askeleen tulos (näyttö ja soitto)
struct StepInfo
{
    uint8_t trig = 0, accent = 0;   // bitti per kaista
    uint8_t word = 0;               // sana bitteinä
    uint8_t cols = 0, rows = 0;     // sarakkeet (bitit 0..3), rivit (bitit 0..2)
    bool noise = false;
    int pos = 0;                    // askel jakson sisällä
};

class Machine
{
public:
    void setParams (const Params& prm) { p = prm; }
    const Params& params() const { return p; }

    void reset()
    {
        acc = 0; pos = 0; prevCols = 0; prevTrig = 0;
        for (auto& c : cnt) c = 0;
        for (auto& l : latch) l = true;
        const int n = std::clamp (p.noiseBits, 3, 16);
        lfsr = (p.seed * 2654435761u >> 7) & ((1u << n) - 1u);
        if (lfsr == 0) lfsr = 1;
    }

    StepInfo step()
    {
        StepInfo o;
        o.pos = pos;
        // 1. kohina ja sana
        const int nb = std::clamp (p.noiseBits, 3, 16);
        const bool noise = (lfsr & 1u) != 0;
        const uint8_t word = makeWord();
        o.word = word; o.noise = noise;
        const int barN = std::max (1, p.barSteps);
        Ctx cx { word, prevCols, 0, noise, pos % barN == 0, pos % 4 == 0, false };
        // 2. rivit (sarakelähteet = edellinen askel)
        uint8_t rows = 0;
        for (int i = 0; i < kRows; ++i) if (val (p.row[i], cx, true)) rows |= (uint8_t) (1u << i);
        cx.rows = rows; cx.rowsReady = true;
        // 3. sarakkeet
        const bool in = val (p.inAll, cx, true);
        uint8_t cols = 0;
        bool fired[kCols] {};
        for (int j = 0; j < kCols; ++j)
        {
            bool x = in;
            if (p.free[j]) x = true;
            else
                for (int i = 0; i < kRows; ++i)
                {
                    if (! p.node[i][j]) continue;
                    const bool r = (rows >> i) & 1u;
                    x = p.op[j] == opAnd ? (x && r) : p.op[j] == opXor ? (x != r) : (x || r);
                }
            fired[j] = x;
            bool y = divOut (j, x);
            if (p.invertCol[j]) y = ! y;
            if (y) cols |= (uint8_t) (1u << j);
        }
        // 4. kaistat (sarakkeet tältä askeleelta)
        cx.cols = cols;
        uint8_t trig = 0, accent = 0, level = 0;
        for (int k = 0; k < kLanes; ++k)
        {
            const auto& L = p.lane[k];
            if (L.a == sOff) continue;
            const bool a = val (L.a, cx, false), b = val (L.b, cx, false);
            bool v;
            switch (L.op)
            {
                case lAnd: v = a && b; break;
                case lOr: v = a || b; break;
                case lXor: v = a != b; break;
                case lAndNot: v = a && ! b; break;
                default: v = a; break;
            }
            if (v) level |= (uint8_t) (1u << k);
            const bool t = L.edge ? (v && ! ((prevTrig >> k) & 1u)) : v;
            if (t && ! L.mute)
            {
                trig |= (uint8_t) (1u << k);
                if (L.accent != sOff && val (L.accent, cx, false)) accent |= (uint8_t) (1u << k);
            }
        }
        o.trig = trig; o.accent = accent; o.cols = cols; o.rows = rows;
        // 5. tila etenee
        prevTrig = level;
        prevCols = cols;
        for (int j = 0; j < kCols; ++j) if (fired[j]) advanceDiv (j);
        if (val (p.wordClock, cx, false))
        {
            const int a = std::clamp (p.add, 0, 255);
            acc = (uint8_t) (p.down ? acc - a : acc + a);
        }
        {   // Galois-LFSR, maksimijaksoiset väliotot
            static const uint32_t taps[17] = { 0, 0, 0, 0x6, 0xC, 0x14, 0x30, 0x60, 0xB8, 0x110, 0x240, 0x500, 0xE08, 0x1C80, 0x3802, 0x6000, 0xD008 };
            const uint32_t lsb = lfsr & 1u;
            lfsr >>= 1;
            if (lsb) lfsr ^= taps[nb];
        }
        if (++pos >= p.length && p.length > 0) reset();
        return o;
    }

    // Laskee kuvion etukäteen (näyttö): count askelta tyhjästä alkaen
    static void preview (const Params& prm, StepInfo* out, int count)
    {
        Machine m; m.setParams (prm); m.reset();
        for (int i = 0; i < count; ++i) out[i] = m.step();
    }

private:
    struct Ctx { uint8_t word, cols; uint8_t rows; bool noise, bar, beat, rowsReady; };

    uint8_t makeWord() const
    {
        const int r = std::clamp (p.rotate, 0, 7);
        const uint8_t w = (uint8_t) ((acc << r) | (acc >> ((8 - r) & 7)));
        return (uint8_t) ((w ^ p.invert) & p.keep);
    }
    // forRows: sarakkeet tarkoittavat edellistä askelta, rivit eivät voi lukea rivejä
    static bool val (int s, const Ctx& c, bool forRows)
    {
        if (s >= sBit0 && s <= sBit7) return (c.word >> (s - sBit0)) & 1u;
        if (s >= sCol1 && s <= sCol4) return (c.cols >> (s - sCol1)) & 1u;
        if (s >= sRowA && s <= sRowC) return ! forRows && c.rowsReady && ((c.rows >> (s - sRowA)) & 1u);
        switch (s)
        {
            case sClock: return true;
            case sNoise: return c.noise;
            case sBar: return c.bar;
            case sBeat: return c.beat;
            default: return false;
        }
    }
    static int binDiv (int n)
    {
        int d = 1; while (d * 2 <= std::clamp (n, 1, 128)) d *= 2;
        return d;
    }
    // jakajan lähtö tällä askeleella (x = tuleeko pulssi). Ensimmäinen pulssi = päällä.
    bool divOut (int j, bool x) const
    {
        const uint32_t c = cnt[j];
        switch (p.divMode[j])
        {
            case dDiv:
            {
                const int n = std::clamp (p.div[j], 1, 16);
                return x && (c % (uint32_t) n) == 0;
            }
            case dLatch:
            {
                const int n = std::clamp (p.div[j], 1, 16);
                // tila vaihtuu, kun pulssi osuu jakson alkuun (ensimmäinen pulssi pitää alkutilan); ennen
                // ensimmäistä pulssia lähtö on pois, kuten BIN-tilassa
                if (! x && c == 0) return false;
                return (x && c > 0 && (c % (uint32_t) n) == 0) ? ! latch[j] : latch[j];
            }
            default:
            {
                const int n = binDiv (p.div[j]);
                if (n == 1) return x;
                // neliöaalto pulssien laskurista: ensimmäinen puolisko päällä; pito, kun pulssia ei tule
                const uint32_t h = (uint32_t) n / 2;
                const uint32_t cc = x ? c : (c == 0 ? 0 : c - 1);
                if (! x && c == 0) return false;   // ei vielä yhtään pulssia
                return ((cc / h) & 1u) == 0;
            }
        }
    }
    void advanceDiv (int j)
    {
        if (p.divMode[j] == dLatch)
        {
            const int n = std::clamp (p.div[j], 1, 16);
            if (cnt[j] > 0 && (cnt[j] % (uint32_t) n) == 0) latch[j] = ! latch[j];
        }
        ++cnt[j];
    }

    Params p;
    uint8_t acc = 0, prevCols = 0, prevTrig = 0;
    uint32_t cnt[kCols] {};
    bool latch[kCols] { true, true, true, true };
    uint32_t lfsr = 1;
    int pos = 0;
};
} // namespace klogic
