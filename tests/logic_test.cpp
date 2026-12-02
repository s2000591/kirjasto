// klogic::Machine: jakajat, matriisin AND / XOR, takaisinkytkentä, sana (lisäys, kierto, maskit), reuna,
// LENGTH-jakso, LFSR:n jakso ja preview = soitto
//   g++ -std=c++17 -O2 -Iinclude tests/logic_test.cpp -o logic_test && ./logic_test
#include <cstdio>
#include <string>
#include "LogicRhythm.h"
using namespace klogic;

static int fails = 0;
static void check (bool ok, const char* what, const std::string& got)
{
    std::printf ("%s %s  [%s]\n", ok ? "  ok  " : "  FAIL", what, got.c_str()); if (! ok) ++fails;
}
// n askelta: kaistan k iskut merkkijonona (x = isku, X = aksentti)
static std::string lane (const Params& p, int k, int n)
{
    Machine m; m.setParams (p); m.reset(); std::string s;
    for (int i = 0; i < n; ++i) { const auto o = m.step(); s += ((o.trig >> k) & 1) ? (((o.accent >> k) & 1) ? 'X' : 'x') : '.'; }
    return s;
}
static std::string col (const Params& p, int j, int n)
{
    Machine m; m.setParams (p); m.reset(); std::string s;
    for (int i = 0; i < n; ++i) s += ((m.step().cols >> j) & 1) ? '1' : '0';
    return s;
}

int main()
{
    { // jakajat suoraan kellosta
        Params p;
        check (col (p, 0, 8) == "10101010", "BIN 2", col (p, 0, 8));
        check (col (p, 1, 8) == "11001100", "BIN 4", col (p, 1, 8));
        p.divMode[2] = dDiv; p.div[2] = 3;
        check (col (p, 2, 9) == "100100100", "DIV 3", col (p, 2, 9));
        p.divMode[3] = dLatch; p.div[3] = 3;
        check (col (p, 3, 12) == "111000111000", "LATCH 3 (jakso 6)", col (p, 3, 12));
        p.div[0] = 1;
        check (col (p, 0, 4) == "1111", "BIN 1 = läpi", col (p, 0, 4));
    }
    { // kaista: taso ja reuna
        Params p; p.lane[0].a = sCol2;
        check (lane (p, 0, 8) == "xx..xx..", "kaista: taso", lane (p, 0, 8));
        p.lane[0].edge = true;
        check (lane (p, 0, 8) == "x...x...", "kaista: nouseva reuna", lane (p, 0, 8));
        p.lane[0].op = lXor; p.lane[0].b = sCol1; p.lane[0].edge = false;   // 1100 xor 1010 = 0110
        check (lane (p, 0, 8) == ".xx..xx.", "kaista: XOR", lane (p, 0, 8));
        p.lane[0].op = lA; p.lane[0].accent = sBar; p.barSteps = 4;
        check (lane (p, 0, 8) == "Xx..Xx..", "aksentti BARista", lane (p, 0, 8));
    }
    { // matriisi: sarake 2 saa kellon vain kun rivi A (= sarake 1 edellisellä askeleella) on päällä
        Params p; p.node[0][1] = true; p.op[1] = opAnd; p.div[1] = 1;      // col1 = 1010.., col2 = AND(prev col1)
        check (col (p, 1, 8) == "01010101", "matriisi: AND edellisen askeleen sarakkeeseen (viive)", col (p, 1, 8));
        p.op[1] = opXor;                                                   // kello XOR rivi = NOT rivi
        check (col (p, 1, 8) == "10101010", "matriisi: XOR kellon kanssa = kääntö", col (p, 1, 8));
        p.invertCol[1] = true;
        check (col (p, 1, 8) == "01010101", "matriisi: NOT", col (p, 1, 8));
        p.free[1] = true; p.invertCol[1] = false;
        check (col (p, 1, 4) == "1111", "FREE ohittaa rivit", col (p, 1, 4));
    }
    { // takaisinkytkentä: sarake 1 jakaa itseään (rivi A = sarake 1) -> epäsäännöllinen mutta jaksollinen kuvio
        Params p; p.node[0][0] = true; p.op[0] = opXor; p.divMode[0] = dDiv; p.div[0] = 3;
        const auto s = col (p, 0, 24);
        bool any = s.find ('1') != std::string::npos && s.find ('0') != std::string::npos;
        check (any, "takaisinkytkentä tuottaa kuvion", s);
    }
    { // sana: lisäys 3, bitti 0 = 0,1,0,1.. (3 on pariton); bitti 1 lisäyksellä 3: 0,3,6,9,12 -> 0,1,1,0,0
        Params p; p.add = 3; p.lane[0].a = sBit1;
        check (lane (p, 0, 8) == ".xx..xx.", "sana: lisäys 3, bitti 1", lane (p, 0, 8));
        p.add = 1; p.invert = 0x01; p.lane[0].a = sBit0;
        check (lane (p, 0, 4) == "x.x.", "sana: kääntö", lane (p, 0, 4));
        p.invert = 0; p.rotate = 1; p.lane[0].a = sBit1;                   // kierto 1: bitti 1 = alkuperäinen bitti 0
        check (lane (p, 0, 4) == ".x.x", "sana: kierto", lane (p, 0, 4));
        p.rotate = 0; p.keep = 0xFE; p.lane[0].a = sBit0;
        check (lane (p, 0, 4) == "....", "sana: maski", lane (p, 0, 4));
        p.keep = 0xFF; p.down = true; p.lane[0].a = sBit7;                 // 0, 255, 254 ..: bitti 7 päällä heti toisesta askeleesta
        check (lane (p, 0, 4) == ".xxx", "sana: alaspäin", lane (p, 0, 4));
    }
    { // laskurin kello sarakkeesta: laskuri etenee vain joka toisella askeleella
        Params p; p.wordClock = sCol1; p.lane[0].a = sBit0;
        check (lane (p, 0, 8) == ".xx..xx.", "sana: kello sarakkeesta", lane (p, 0, 8));
    }
    { // LENGTH: kuvio alkaa alusta
        Params p; p.add = 5; p.lane[0].a = sBit2; p.length = 6;
        const auto s = lane (p, 0, 18);
        check (s.substr (0, 6) == s.substr (6, 6) && s.substr (0, 6) == s.substr (12, 6), "LENGTH 6 toistaa", s);
    }
    { // LFSR: jakso 2^n - 1
        for (int nb : { 4, 7, 11 })
        {
            Params p; p.noiseBits = nb; p.lane[0].a = sNoise;
            Machine m; m.setParams (p); m.reset();
            std::string a, b; const int per = (1 << nb) - 1;
            for (int i = 0; i < per; ++i) a += (m.step().trig & 1) ? 'x' : '.';
            for (int i = 0; i < per; ++i) b += (m.step().trig & 1) ? 'x' : '.';
            int ones = 0; for (char c : a) ones += c == 'x';
            char what[64]; std::snprintf (what, sizeof what, "LFSR %d bittiä: jakso %d, ykkösiä %d", nb, per, ones);
            check (a == b && ones == (1 << (nb - 1)), what, std::to_string (ones));
        }
    }
    { // preview = soitto
        Params p; p.add = 7; p.rotate = 3; p.node[0][2] = true; p.node[2][1] = true; p.op[1] = opXor; p.lane[0].a = sCol3; p.lane[1].a = sBit5; p.lane[1].op = lAnd; p.lane[1].b = sNoise;
        StepInfo pv[64]; Machine::preview (p, pv, 64);
        Machine m; m.setParams (p); m.reset(); bool same = true;
        for (int i = 0; i < 64; ++i) { const auto o = m.step(); same = same && o.trig == pv[i].trig && o.cols == pv[i].cols && o.word == pv[i].word; }
        check (same, "preview = soitto", same ? "sama" : "eri");
    }
    std::printf (fails ? "%d VIRHETTÄ\n" : "KAIKKI OK\n", fails);
    return fails ? 1 : 0;
}
