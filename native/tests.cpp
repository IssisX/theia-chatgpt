#include "gpu.hpp"
#include <cmath>
#include <iostream>
#include <stdexcept>
#include <cstring>

using namespace forge;
struct Totals { double mass{}, energy{}, px{},py{},pz{},lx{},ly{},lz{}; };
Totals totals(const Particle* p,uint32_t n){
    Totals t;
    for(uint32_t i=0;i<n;++i){
        const auto& a=p[i]; const auto& x=a.positionMass; const auto& v=a.velocityEnergy;
        const float fields[]={x.x,x.y,x.z,x.w,v.x,v.y,v.z,v.w,a.originMaterial.x,a.originMaterial.y,a.originMaterial.z,a.originMaterial.w};
        for(float f:fields) if(!std::isfinite(f)) throw std::runtime_error("Uninitialized or nonfinite particle");
        if(x.w<=0 || v.w<0) throw std::runtime_error("Invalid mass or internal energy");
        double m=x.w; t.mass+=m; t.energy+=m*(0.5*(v.x*v.x+v.y*v.y+v.z*v.z)+v.w);
        t.px+=m*v.x; t.py+=m*v.y; t.pz+=m*v.z;
        t.lx+=m*(x.y*v.z-x.z*v.y); t.ly+=m*(x.z*v.x-x.x*v.z); t.lz+=m*(x.x*v.y-x.y*v.x);
        for(uint32_t j=0;j<i;++j){
            const auto& b=p[j].positionMass;
            double dx=x.x-b.x,dy=x.y-b.y,dz=x.z-b.z;
            t.energy-=m*b.w/std::sqrt(dx*dx+dy*dy+dz*dz+0.075*0.075);
        }
    }
    return t;
}
int main(int argc,char** argv){
    try{
        constexpr uint32_t n=512;
        const Setup s{};
        auto a=makeInitial(n,s), b=makeInitial(n,s);
        if(std::memcmp(a.data(),b.data(),n*sizeof(Particle))!=0) throw std::runtime_error("Nondeterministic seed");
        Gpu gpu; gpu.init(n,argc>1?argv[1]:"sync"); gpu.reset(s);
        auto before=totals(gpu.particles(),n);
        for(int i=0;i<32;++i){
            gpu.poisonOutputs(); gpu.step(0.001f);
            for(uint32_t j=0;j<n;++j){
                const V4 f=gpu.forces()[j],d=gpu.density()[j];
                for(float x:{f.x,f.y,f.z,f.w,d.x,d.y,d.z,d.w}) if(!std::isfinite(x)) throw std::runtime_error("Poisoned solver output");
                if(d.x<=0) throw std::runtime_error("Density not positive");
            }
        }
        auto after=totals(gpu.particles(),n);
        double e=std::abs((after.energy-before.energy)/before.energy);
        double p=std::hypot(std::hypot(after.px-before.px,after.py-before.py),after.pz-before.pz);
        double l=std::hypot(std::hypot(after.lx-before.lx,after.ly-before.ly),after.lz-before.lz);
        std::cout<<"particles="<<n<<" steps=32 mass="<<after.mass<<" energy_relative_drift="<<e<<" momentum_drift="<<p<<" angular_momentum_drift="<<l<<" validation_errors="<<gpu.errors()<<"\n";
        if(after.mass!=before.mass||e>0.02||p>0.0001||l>0.0001||gpu.errors()) throw std::runtime_error("Conservation or validation threshold exceeded");
        return 0;
    }catch(const std::exception& e){std::cerr<<e.what()<<"\n"; return 1;}
}
