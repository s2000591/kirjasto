#include "Suotimet.h"
int main(){
    kh::Suodin s;
    s.prepare(48000,1);
    for(int i=0;i<kh::Suodin::tCount;++i){
        s.setType(i);
        const bool direct=i==kh::Suodin::tAvaruusradio||(i>=kh::Suodin::tMuovi12&&i<=kh::Suodin::tMuoviMoog);
        if(direct?s.latency()!=0:s.latency()<31)return 1;
    }
    return 0;
}
