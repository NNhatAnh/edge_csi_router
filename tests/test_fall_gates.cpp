#include "fall/fall_detector.hpp"
#include <cassert>
#include <iostream>
int main(int argc,char **argv){
    assert(argc==2);
    fall::FallDetector d;
    std::atomic<unsigned> mode{3};
    fall::FallConfig cfg;
    cfg.runtime_gates=&mode;
    std::string error;
    assert(d.init(argv[1],cfg,error));
    fall::Amp amp{};
    for(auto &chain:amp)chain.fill(100);
    unsigned seen=0;
    d.setWindowCallback([&](const fall::WindowResult &r){
        if(!r.valid)return;
        const unsigned m=mode.load();
        assert(r.gated==bool(m&fall::Doppler));
        if(!r.gated){
            assert(r.coh_peak<0.30 && r.prob_raw>0);
            assert(r.score==((m&fall::Coherence)?0:r.prob_raw));
        }
        seen|=1u<<m;
        std::cout<<m<<" "<<r.gated<<" "<<r.prob_raw<<" "<<r.score<<std::endl;
    });
    int i=0;
    for(unsigned m:{3u,2u,0u,1u,3u}){
        mode=m;
        for(int n=0;n<(i<500?600:100);++n) d.pushSync(10.0+(i++)*.01,amp,false);
    }
    assert(seen==15);
}
