#include "Takaisku.h"
#include <iostream>
#include <cstdlib>
#include <limits>
void require(bool ok){if(!ok)std::abort();}
int main(){
    using namespace kfx;
    Kuvavirhe image;
    for(int i=0;i<1024;++i)
        require(std::abs(image.process(std::sin(i*.1),0)-(i<64?0:std::sin((i-64)*.1)))<1e-10);
    double worst=0;
    for(double fs:{44100.,48000.,96000.}) {
        for(double f:{55.,220.,440.,880.})for(double mat:{0.,.5,1.}){
            ResonanssiSilmukka ring; ring.prepare(fs); ring.set(fs,f,mat,.25);
            double sum=0,cosine=0,previous=0;
            for(int i=0;i<2*int(fs);++i){
                double a=isku::tau*i*f/fs,y=ring.process(previous);previous=std::sin(a); // feedback register
                if(i>=fs){sum+=y*std::sin(a);cosine+=y*std::cos(a);}
            }
            worst=std::max(worst,std::abs(1200.*std::log2(1.+std::atan2(cosine,sum)/isku::tau)));
        }
        Takaisku fx; fx.prepare(fs);
        for(int b=0;b<5;++b)for(int c=0;c<7;++c)for(int route=0;route<3;++route){
            Takaisku::Params p; p.body=b;p.colour=c;p.position=route;
            p.feed=(c%2?-.999:.999);p.drive=.8;p.orbit=-.63;p.speed=25;
            fx.reset();fx.set(p);
            double power=0;
            for(int j=0;j<int(fs*.25);++j){
                double l=.2*std::sin(.03*j),r=.13*std::cos(.17*j);
                if(j==200)l=std::numeric_limits<double>::quiet_NaN();
                fx.process(l,r);power+=l*l+r*r;
                require(std::abs(l)<9 && std::abs(r)<9);
            }
            require(power>.001);
            p.freeze=true;fx.set(p);
            double a=0,d=0;fx.process(a,d);
            for(int j=1;j<=int(fs*.2);++j){
                double l=1,r=-1;fx.process(l,r);
                if(j==int(fs*.2))require(l==a && r==d);
            }
        }
    }
    std::cout<<"315 routing cases, DCT roundtrip, freeze OK. Max one-pass phase error (cents) "<<worst<<std::endl;
    require(worst<.1);
}
