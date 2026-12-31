#include "fall/fall13_engine.hpp"
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstring>
#include <fstream>
#include <numeric>

namespace fall {
namespace {
constexpr int networks = 9, stride = 60660;
using Vec = std::vector<float>;
using Values = std::vector<double>;

double median(Values &v) {
    std::sort(v.begin(), v.end());
    return (v[v.size()/2]+v[(v.size()-1)/2])*.5;
}

// F130 stores OIHW kernels with batch normalization folded into weights and bias.
Vec conv(const Vec &x, const float *&w, int in, int out, int h, int width, int pool) {
    int n = h*width, m = (h/pool)*(width/2);
    Vec y(out*m), plane(n);
    const float *bias = w+out*in*9;
    for (int o=0; o<out; ++o) {
        std::fill(plane.begin(),plane.end(),bias[o]);
        for (int c=0; c<in; ++c)
            for (int dy=-1; dy<=1; ++dy)
                for (int dx=-1; dx<=1; ++dx) {
                    float a = *w++;
                    for (int i=std::max(0,-dy); i<h-std::max(0,dy); ++i) {
                        auto src = x.data()+c*n+(i+dy)*width;
                        auto dst = plane.data()+i*width;
                        for (int j=std::max(0,-dx); j<width-std::max(0,dx); ++j)
                            dst[j] += a*src[j+dx];
                    }
                }
        for (int i=0; i<h; ++i)
            for (int j=0; j<2*(width/2); ++j) {
                float &v = y[o*m+(i/pool)*(width/2)+j/2];
                v = std::max(v,plane[i*width+j]);
            }
    }
    w = bias+out;
    return y;
}

Vec linear(const Vec &x, const float *&w, int out, bool relu) {
    auto bias = w+x.size()*out;
    Vec y(out);
    for (int i=0; i<out; ++i) {
        float a = std::inner_product(x.begin(),x.end(),w,bias[i]);
        y[i] = relu ? std::max(0.f,a) : a;
        w += x.size();
    }
    w += out;
    return y;
}

struct Basis {
    double re[50][50], im[50][50];
    Basis() {
        const double tau = 2*std::acos(-1.);
        for (int k=2; k<=49; ++k)
            for (int j=0; j<50; ++j) {
                float hann = .5*(1-std::cos(tau*(j+1)/51));
                re[k][j] = hann*std::cos(tau*k*j/100);
                im[k][j] = hann*std::sin(tau*k*j/100);
            }
    }
};
} // namespace

bool Fall13Model::load(const std::string &path, const std::string &profile, std::string &error) {
    // Little-endian header, nine doubles, nine networks, CRC32.
    constexpr size_t bytes = 148+networks*stride*4+4;
    std::ifstream in(path,std::ios::binary|std::ios::ate);
    error = "Invalid F130 model: "+path;
    if (!in || in.tellg()!=std::streamoff(bytes)) return false;
    std::vector<char> b(bytes);
    if (!in.seekg(0).read(b.data(),bytes) || std::memcmp(b.data(),"F130",4)) return false;
    auto word = [&](size_t i) { uint32_t v; std::memcpy(&v,&b[i],4); return v; };
    if (word(4)!=1 || word(8)!=networks) return false;
    uint32_t crc = ~0u;
    for (size_t i=0; i<bytes-4; ++i) {
        crc ^= static_cast<unsigned char>(b[i]);
        for (int j=0; j<8; ++j) crc = (crc>>1)^((crc&1)?0xedb88320u:0u);
    }
    if (~crc!=word(bytes-4)) return false;
    name.assign(b.data()+12,std::find(b.data()+12,b.data()+76,'\0'));
    double cfg[9];
    std::memcpy(cfg,&b[76],sizeof cfg);
    const bool burst = profile=="v131" || profile=="v131t";
    const char *expected = profile=="v131t" ? u8"Fall 1.3.1 (bản thử)" :
                           profile=="v131" ? "Fall 1.3.1" : u8"Fall 1.3 (giảm báo nhầm 10s)";
    if (name!=expected || (!burst && profile!="v13_10s") || !std::isfinite(cfg[0]) ||
        cfg[1]!=10 || cfg[2]!=10 || cfg[3]!=2 || cfg[4]!=.5 || cfg[5]!=3 ||
        cfg[6]!=(burst?6:0) || cfg[7]!=(burst?.5:0) || cfg[8]!=(burst?6:0)) return false;
    id=profile;
    tau=cfg[0]; silence=cfg[1]; delay=cfg[2]; still_start=cfg[3]; still_min=cfg[4];
    still_ratio=cfg[5]; rise=cfg[6]; hold=cfg[7]; moving=cfg[8];
    weights.resize(networks*stride);
    std::memcpy(weights.data(),&b[148],weights.size()*4);
    error.clear();
    return true;
}

double Fall13Model::score(const Vec &image) const {
    const float *w = weights.data();
    double z[4]{};
    for (int n=0; n<networks; ++n) {
        auto x = conv(image,w,3,16,20,53,2);
        x = conv(x,w,16,32,10,26,2);
        x = conv(x,w,32,32,5,13,1);
        x = linear(x,w,48,true);
        x = linear(x,w,4,false);
        for (int j=0; j<4; ++j) z[j] += double(x[j])/networks;
    }
    double m = *std::max_element(z,z+3);
    return z[3]-m-std::log(std::exp(z[0]-m)+std::exp(z[1]-m)+std::exp(z[2]-m));
}

// One 100-point DFT serves both paths. Even bins equal the 50-point DFT.
void Fall13Engine::makeFrame() {
    static const Basis dft;
    frames.emplace_back();
    Frame &f = frames.back();
    f.t = last-.24;
    Row mean{};
    for (auto &r:rows)
        for (int c=0; c<kCols; ++c) mean[c]+=r[c];
    double x[50][kCols];
    for (int j=0; j<50; ++j)
        for (int c=0; c<kCols; ++c) x[j][c]=rows[j][c]-mean[c]/50;
    double noise=0, signal=0;
    for (int k=2; k<=49; ++k) {
        double re[kCols]{}, im[kCols]{};
        for (int j=0; j<50; ++j)
            for (int c=0; c<kCols; ++c) {
                re[c]+=dft.re[k][j]*x[j][c];
                im[c]+=dft.im[k][j]*x[j][c];
            }
        double power=0;
        for (int c=0; c<kCols; ++c) {
            double v=re[c]*re[c]+im[c]*im[c];
            if (k<=40 && k%2==0) f.power[k/2-1][c]=v;
            power+=v/kCols;
        }
        if (k<=40 && k%2==0) f.total+=power;
        if (k>40) noise+=power*38/9;
        else if (k>=3) signal+=power;
    }
    f.energy=std::max(0.,signal-noise);
    f.snr=f.energy/(noise+1e-12);
    int k=(count-50)/5;
    if (k>=1) frame(k-1).smooth=(f.energy+frame(k-1).energy+(k>1?frame(k-2).energy:0))/(k>1?3:2);
    if (k>=11) findMovement(k-6);
    if (frames.size()>1201) { frames.pop_front(); ++base; }
}

void Fall13Engine::findMovement(int i) {
    auto hot=[&](int j){ return frame(j).snr>=3 && frame(j).smooth>0; };
    bool peak=i>=next && hot(i);
    for (int j=i-5; peak && j<=i+5; ++j) peak=frame(i).smooth>=frame(j).smooth;
    if (peak) {
        if (first<0) {
            first=best=i;
            while (first>std::max(next,base) && i-first<20 && hot(first-1)) --first;
        } else if (i<=first+20 && frame(i).smooth>frame(best).smooth) best=i;
    }
    if (first>=0 && i>=first+20) {
        if (best*5+25>=225) peaks.push_back(best*5+25);
        next=first+21;
        first=-1;
    }
}

Fall13Engine::Spectrum Fall13Engine::background(int p) const {
    int begin=std::max(0,p+350-6000);
    Values totals;
    for (int s=begin; s<=p+300; s+=10) totals.push_back(frames.at(s/5-base).total);
    std::sort(totals.begin(),totals.end());
    double limit=totals[(totals.size()-1)/10];
    Spectrum bg{};
    int n=0;
    for (int s=begin; s<=p+300; s+=10) {
        auto &f=frames.at(s/5-base);
        if (f.total>limit) continue;
        ++n;
        for (int k=0; k<20; ++k)
            for (int c=0; c<kCols; ++c) bg[k][c]+=f.power[k][c];
    }
    for (auto &bin:bg) for (float &v:bin) v/=n;
    return bg;
}

Vec Fall13Engine::picture(int p, const Spectrum &bg) const {
    auto q=[&](int t,int k,int c){return std::max(0.f,spec(p-225+t*10)[k][c]-bg[k][c]);};
    Row top{};
    for (int c=0; c<kCols; ++c) {
        float e[11]{};
        for (int k=0; k<20; ++k) {
            top[c]+=bg[k][c];
            for (int t=0; t<11; ++t) e[t]+=q(t+17,k,c);
        }
        std::sort(e,e+11);
        top[c]+=(e[8]+e[9]+e[10])/3+1e-6f;
    }
    Vec image(3*20*53);
    for (int k=0; k<20; ++k)
        for (int t=0; t<53; ++t) {
            Row v;
            for (int c=0; c<kCols; ++c) v[c]=q(t,k,c)/top[c];
            std::sort(v.begin(),v.end());
            for (int ch=0; ch<3; ++ch) {
                double pos=(ch+1)*.25*(kCols-1);
                int j=int(pos);
                double n=v[j]+(pos-j)*(v[j+1]-v[j]);
                double a=std::log10(std::clamp(n*20,1e-3,30.))/1.5+1;
                image[(ch*20+k)*53+t]=std::nearbyint((std::clamp(a,-1.,2.)+1)*85)/85.f-1;
            }
        }
    return image;
}

static double sumBins(const std::array<Row,20> &s, int c, int n=20) {
    double v=0;
    for (int k=0; k<n; ++k) v+=s[k][c];
    return v;
}

void Fall13Engine::burst(Candidate &c) const {
    int p=c.p, begin=std::max(0,p-500);
    if (!model.hold || p-125-begin<150) return;
    Values baseline(kCols), ratio(kCols), v;
    for (int j=0; j<kCols; ++j) {
        v.clear();
        for (int s=begin; s<=p-175; s+=10) v.push_back(sumBins(spec(s),j));
        double floor=sumBins(c.bg,j)+1e-6;
        baseline[j]=std::max(median(v),floor*.5);
        ratio[j]=baseline[j]/floor;
    }
    c.result.before_db=10*std::log10(median(ratio));
    int run=0, longest=0;
    for (int s=p-225; s<=p+275; s+=10) {
        for (int j=0; j<kCols; ++j)
            ratio[j]=10*std::log10(sumBins(spec(s),j)/baseline[j]+1e-9);
        run=median(ratio)>=model.rise ? run+1 : 0;
        longest=std::max(longest,run);
    }
    c.result.burst_s=longest*.1;
}

void Fall13Engine::decide(Candidate &c) {
    auto &r=c.result;
    int quiet=0, n=0;
    Values ratio(kCols);
    for (int s=c.p+int(model.still_start*100); s<=c.p+int(model.delay*100)-50; s+=10) {
        for (int j=0; j<kCols; ++j)
            ratio[j]=sumBins(spec(s),j,12)/(sumBins(c.bg,j,12)+1e-6);
        quiet+=median(ratio)<model.still_ratio;
        ++n;
    }
    r.still_share=double(quiet)/n;
    r.energy_gate=gate.load();
    if (r.still_share<model.still_min) r.reason="luat_nhe_bo";
    else if (r.burst_s>=0 && r.before_db<model.moving && r.burst_s<model.hold) r.reason="bung_yeu";
    else if (r.energy_gate && r.energy_peak_db<0) r.reason="energy_missing";
    else if (r.energy_gate && r.energy_peak_db<kEnergyDb) r.reason="energy_low";
    else if (r.peak_t-last_alarm+1e-6<model.silence) r.reason="im_lang";
    else {
        r.alarm=true;
        r.reason="NGA";
        last_alarm=r.peak_t;
    }
}

std::vector<WindowResult> Fall13Engine::push(double t, const Row &row, const EnergySamples &samples) {
    std::vector<WindowResult> out;
    if (!std::isfinite(t) || !std::all_of(row.begin(),row.end(),[](float v){return std::isfinite(v);}))
        return out;
    if (count && std::abs(t-last)<1e-6) return out;
    // Never splice two segments into one ten-second confirmation window.
    if (count && std::abs(t-last-.01)>.005) {
        for (auto &c:pending) {
            c.result.reason="thieu_tin_hieu";
            c.result.valid=false;
            c.result.energy_gate=gate.load();
            c.result.end=last;
            out.push_back(c.result);
        }
        rows.clear(); frames.clear(); peaks.clear(); pending.clear(); energy.clear();
        count=base=next=0;
        first=-1;
        if (t<last) last_alarm=-1e30;
    }
    last=t;
    energy.insert(energy.end(),samples.begin(),samples.end());
    while (!energy.empty() && energy.front().first<t-5) energy.pop_front();
    rows.push_back(row);
    if (rows.size()>50) rows.pop_front();
    ++count;
    if (count<50 || count%5) return out;
    makeFrame();
    while (!peaks.empty() && count>=peaks.front()+350) {
        int p=peaks.front();
        peaks.pop_front();
        auto start=std::chrono::steady_clock::now();
        Candidate c{p,{},background(p)};
        auto &r=c.result;
        r.peak_t=frame((p-25)/5).t;
        r.start=r.peak_t-2.25;
        r.end=r.peak_t+3.5;
        r.score=model.score(picture(p,c.bg));
        r.model_hit=r.score>=model.tau;
        for (auto [ts,db]:energy)
            if (std::abs(ts-r.peak_t)<=.500001 && db>r.energy_peak_db) r.energy_peak_db=db;
        if (r.model_hit) burst(c);
        r.infer_ms=std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-start).count();
        if (r.model_hit) pending.push_back(std::move(c));
        else { r.reason="duoi_nguong"; out.push_back(r); }
    }
    while (!pending.empty() && count>=pending.front().p+int(model.delay*100)) {
        auto &c=pending.front();
        c.result.end=c.result.peak_t+model.delay;
        decide(c);
        out.push_back(c.result);
        pending.pop_front();
    }
    return out;
}
} // namespace fall
