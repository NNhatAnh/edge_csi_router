#define main defall_service_main
#include "../tools/defall_multi_service.cpp"
#undef main
#include <cassert>
int main() {
    CSIData f; f.channel_bw = 2; f.chains.resize(3);
    for (size_t c=0;c<3;++c) {f.chains[c].amplitudes.resize(212); for(size_t t=0;t<212;++t) f.chains[c].amplitudes[t]=1+c*212+t;}
    fall::Amp a; assert(prepareAmp(f,a));
    for(size_t c=0;c<3;++c) for(size_t t=0;t<212;++t) assert(a[c][t]==f.chains[c].amplitudes[t]);
    f.channel_bw=0;f.chains.resize(2);
    for(size_t c=0;c<2;++c) {f.chains[c].amplitudes.resize(54);for(size_t t=0;t<54;++t) f.chains[c].amplitudes[t]=1+c*54+t;}
    assert(prepareAmp(f,a));
    for(size_t t=0;t<212;++t) {assert(a[2][t]==a[1][t]);assert(a[0][t]==a[0][t%53]);}
    assert(a[0][0]==1 && a[0][52]==54);
    f.chains[0].amplitudes[2]=NAN;assert(!prepareAmp(f,a));
    f.chains.clear();assert(!prepareAmp(f,a));
}
