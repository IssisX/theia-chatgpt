#pragma once
#include "gpu.hpp"
namespace forge {
struct Metrics { double mass{},energy{},lx{},ly{},lz{},separation{},radial{},shock{}; };
inline Metrics measure(const Gpu& gpu){
    Metrics m;
    double bm[2]{},x[2]{},y[2]{},z[2]{},vx[2]{},vy[2]{},vz[2]{};
    const auto* p=gpu.particles();const auto* force=gpu.forces();
    for(uint32_t i=0;i<gpu.size();++i){
        const auto& a=p[i];const auto& r=a.positionMass;const auto& v=a.velocityEnergy;
        const double mass=r.w;const int b=a.history.w>0.5f?1:0;
        m.mass+=mass;
        m.energy+=mass*(0.5*(double(v.x)*v.x+double(v.y)*v.y+double(v.z)*v.z)+v.w+0.5*force[2*i+1].y);
        m.lx+=mass*(double(r.y)*v.z-double(r.z)*v.y);
        m.ly+=mass*(double(r.z)*v.x-double(r.x)*v.z);
        m.lz+=mass*(double(r.x)*v.y-double(r.y)*v.x);
        m.shock+=mass*a.history.y;
        bm[b]+=mass;x[b]+=mass*r.x;y[b]+=mass*r.y;z[b]+=mass*r.z;vx[b]+=mass*v.x;vy[b]+=mass*v.y;vz[b]+=mass*v.z;
    }
    const double dx=x[1]/bm[1]-x[0]/bm[0],dy=y[1]/bm[1]-y[0]/bm[0],dz=z[1]/bm[1]-z[0]/bm[0];
    m.separation=std::hypot(std::hypot(dx,dy),dz);
    if(m.separation>1e-8)m.radial=(dx*(vx[1]/bm[1]-vx[0]/bm[0])+dy*(vy[1]/bm[1]-vy[0]/bm[0])+dz*(vz[1]/bm[1]-vz[0]/bm[0]))/m.separation;
    return m;
}
inline double angularNorm(const Metrics& m){return std::hypot(std::hypot(m.lx,m.ly),m.lz);}
}
