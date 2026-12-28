#pragma once
#include <array>
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>

namespace forge {
struct alignas(16) V4 { float x{}, y{}, z{}, w{}; };
struct alignas(16) Particle {
    V4 positionMass;
    V4 velocityEnergy;
    V4 originMaterial;
};
struct alignas(16) Push {
    uint32_t n{}, mode{};
    float dt{}, h{0.26f}, eps{0.075f}, gamma{1.6f}, cooling{}, pad{};
};
static_assert(sizeof(Particle)==48 && sizeof(Push)==32);
struct Setup { float angle{42}, speed{1.05f}, ratio{0.12f}, core{0.31f}, spin{0.0f}; uint32_t seed{71}; };
inline uint32_t mix(uint32_t x) {
    x ^= x >> 16; x *= 0x7feb352du; x ^= x >> 15; x *= 0x846ca68bu; return x ^ (x >> 16);
}
inline double random01(uint32_t x) { return (mix(x)+0.5)/4294967296.0; }
inline std::vector<Particle> makeInitial(uint32_t n, Setup s) {
    constexpr double pi=3.14159265358979323846;
    s.ratio=std::clamp(s.ratio,0.03f,0.6f);
    s.core=std::clamp(s.core,0.0f,0.95f);
    const double m[2]={1.0,s.ratio}, r[2]={1.0,std::cbrt(s.ratio)};
    const double total=m[0]+m[1], sep=3.1, contact=r[0]+r[1];
    const double vc=std::sqrt(2*total/contact)*s.speed;
    const double angular=contact*vc*std::sin(std::clamp(s.angle,0.0f,85.0f)*pi/180);
    const double vy=angular/sep, v2=vc*vc+2*total*(1/sep-1/contact);
    const double vx=-std::sqrt(std::max(0.01,v2-vy*vy));
    const uint32_t n1=std::clamp(uint32_t(std::lround(n*m[1]/total)),1u,n-1);
    const uint32_t counts[2]={n-n1,n1};
    std::vector<Particle> p; p.reserve(n);
    for(uint32_t b=0;b<2;++b){
        const double sign=b?m[0]/total:-m[1]/total;
        const double cx=sep*sign, ux=vx*sign, uy=vy*sign;
        const double mass=m[b]/counts[b];
        const double offset=2*pi*random01(s.seed+b);
        for(uint32_t i=0;i<counts[b];++i){
            const double radial=r[b]*std::cbrt((i+0.5)/counts[b]);
            const double z=1-2*random01(s.seed+31*i+100000*b);
            const double a=offset+i*2.399963229728653;
            const double xy=std::sqrt(std::max(0.0,1-z*z));
            const double x=radial*xy*std::cos(a), y=radial*xy*std::sin(a), zz=radial*z;
            const double omega=b?0:s.spin;
            Particle q{};
            q.positionMass={float(cx+x),float(y),float(zz),float(mass)};
            q.velocityEnergy={float(ux-omega*y),float(uy+omega*x),0,0.04f};
            q.originMaterial={q.positionMass.x,q.positionMass.y,q.positionMass.z,(i+0.5)/counts[b]<s.core?1.f:0.f};
            p.push_back(q);
        }
    }
    // Remove sampled center-of-mass velocity and position exactly enough for a floating point baseline.
    double pos[3]{}, vel[3]{};
    for(const auto& q:p){
        pos[0]+=q.positionMass.x*q.positionMass.w; pos[1]+=q.positionMass.y*q.positionMass.w; pos[2]+=q.positionMass.z*q.positionMass.w;
        vel[0]+=q.velocityEnergy.x*q.positionMass.w; vel[1]+=q.velocityEnergy.y*q.positionMass.w; vel[2]+=q.velocityEnergy.z*q.positionMass.w;
    }
    for(auto& q:p){
        q.positionMass.x-=float(pos[0]/total); q.positionMass.y-=float(pos[1]/total); q.positionMass.z-=float(pos[2]/total);
        q.velocityEnergy.x-=float(vel[0]/total); q.velocityEnergy.y-=float(vel[1]/total); q.velocityEnergy.z-=float(vel[2]/total);
        q.originMaterial.x=q.positionMass.x; q.originMaterial.y=q.positionMass.y; q.originMaterial.z=q.positionMass.z;
    }
    return p;
}
}
