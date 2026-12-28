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
    // Initial internal energy, dissipated shock heat, last shock time, original body.
    V4 history;
};
struct alignas(16) Push {
    uint32_t n{}, mode{};
    float dt{}, h{0.26f}, eps{0.075f}, gamma{2.0f}, cooling{}, time{};
};
static_assert(sizeof(Particle)==64 && sizeof(Push)==32);
struct Setup { float angle{42}, speed{1.05f}, ratio{0.12f}, core{0.31f}, spin{0.0f}; uint32_t seed{71}; };
inline uint32_t mix(uint32_t x) {
    x ^= x >> 16; x *= 0x7feb352du; x ^= x >> 15; x *= 0x846ca68bu; return x ^ (x >> 16);
}
inline double random01(uint32_t x) { return (mix(x)+0.5)/4294967296.0; }
inline double massCoordinate(double fraction){
    // The n=1 Lane-Emden sphere has mass fraction (sin(x)-x*cos(x))/pi.
    constexpr double pi=3.14159265358979323846;
    double lo=0,hi=pi;
    for(int i=0;i<35;++i){
        const double x=(lo+hi)*0.5;
        if((std::sin(x)-x*std::cos(x))/pi<fraction) lo=x; else hi=x;
    }
    return (lo+hi)*0.5;
}
struct Approach { double separation, radial, transverse, contact, contactSpeed; };
inline Approach approach(Setup s){
    const double m=1.0+std::clamp(s.ratio,0.03f,0.6f), sep=3.1;
    const double contact=1.0+std::cbrt(std::clamp(s.ratio,0.03f,0.6f));
    const double vc=std::sqrt(2*m/contact)*s.speed;
    const double angular=contact*vc*std::sin(std::clamp(s.angle,0.0f,85.0f)*3.14159265358979323846/180);
    const double vy=angular/sep, v2=vc*vc+2*m*(1/sep-1/contact);
    // If an requested orbit cannot reach the initial separation, retain an inward start, not a reversed vector.
    const double vx=-std::sqrt(std::max(0.0001,v2-vy*vy));
    return {sep,vx,vy,contact,vc};
}
inline std::vector<Particle> makeInitial(uint32_t n, Setup s) {
    constexpr double pi=3.14159265358979323846;
    s.ratio=std::clamp(s.ratio,0.03f,0.6f);
    s.core=std::clamp(s.core,0.0f,0.95f);
    const double m[2]={1.0,s.ratio}, r[2]={1.0,std::cbrt(s.ratio)};
    const double total=m[0]+m[1];
    const auto orbit=approach(s);
    const double sep=orbit.separation, vx=orbit.radial, vy=orbit.transverse;
    const uint32_t n1=std::clamp(uint32_t(std::lround(n*m[1]/total)),1u,n-1);
    const uint32_t counts[2]={n-n1,n1};
    std::vector<Particle> p; p.reserve(n);
    for(uint32_t b=0;b<2;++b){
        const double sign=b?m[0]/total:-m[1]/total;
        const double cx=sep*sign, ux=vx*sign, uy=vy*sign;
        const double mass=m[b]/counts[b];
        // Each complete group has equal-radius points along three orthogonal axes. Its
        // mass quadrupole is exactly isotropic, independent of the seed and body size.
        // Randomly rotate the groups to avoid aligned radial spokes.
        const uint32_t remainder=counts[b]%6;
        for(uint32_t first=0;first<counts[b];){
            const uint32_t group=(first==0&&remainder)?remainder:6;
            const double fraction=(first+0.5*group)/counts[b];
            const double coord=massCoordinate(fraction), radial=r[b]*coord/pi;
            const uint32_t key=s.seed+100003*b+11*(first/6+(first?1:0));
            const double z=1-2*random01(key), phi=2*pi*random01(key+1), twist=2*pi*random01(key+2);
            const double xy=std::sqrt(std::max(0.0,1-z*z)), cp=std::cos(phi), sp=std::sin(phi);
            const std::array<double,3> normal{xy*cp,xy*sp,z}, tangent{-sp,cp,0}, bitangent{-z*cp,-z*sp,xy};
            std::array<double,3> axes[3]{normal,{},{}};
            for(int axis=0;axis<3;++axis){
                axes[1][axis]=std::cos(twist)*tangent[axis]+std::sin(twist)*bitangent[axis];
                axes[2][axis]=-std::sin(twist)*tangent[axis]+std::cos(twist)*bitangent[axis];
            }
            const double sinc=coord<1e-8?1.0:std::sin(coord)/coord;
            const float u=float(m[b]/(2*r[b])*sinc);
            for(uint32_t j=0;j<group;++j){
                std::array<double,3> direction{};
                if(group==6) {
                    for(int k=0;k<3;++k) direction[k]=(j%2?-1.0:1.0)*axes[j/2][k];
                } else if(group>1) {
                    for(int k=0;k<3;++k) direction[k]=std::cos(2*pi*j/group)*axes[1][k]+std::sin(2*pi*j/group)*axes[2][k];
                }
                const double x=radial*direction[0],y=radial*direction[1],zz=radial*direction[2],omega=b?0:s.spin;
                Particle q{};
                q.positionMass={float(cx+x),float(y),float(zz),float(mass)};
                q.velocityEnergy={float(ux-omega*y),float(uy+omega*x),0,u};
                q.originMaterial={q.positionMass.x,q.positionMass.y,q.positionMass.z,fraction<s.core?1.f:0.f};
                q.history={u,0,-1,float(b)};
                p.push_back(q);
            }
            first+=group;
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
