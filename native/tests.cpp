#include "gpu.hpp"
#include "guide.hpp"
#include "measure.hpp"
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
        const float fields[]={x.x,x.y,x.z,x.w,v.x,v.y,v.z,v.w,a.originMaterial.x,a.originMaterial.y,a.originMaterial.z,a.originMaterial.w,a.history.x,a.history.y,a.history.z,a.history.w};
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
struct Body { double m{},x{},y{},z{},vx{},vy{},vz{},rms{},xx{},yy{},zz{}; };
std::array<Body,2> bodies(const Particle* p,uint32_t n){
    std::array<Body,2> out{};
    for(uint32_t i=0;i<n;++i){
        auto& b=out[p[i].history.w>0.5f?1:0]; const auto& x=p[i].positionMass; const auto& v=p[i].velocityEnergy;
        b.m+=x.w; b.x+=x.w*x.x; b.y+=x.w*x.y; b.z+=x.w*x.z;
        b.vx+=x.w*v.x; b.vy+=x.w*v.y; b.vz+=x.w*v.z;
    }
    for(auto& b:out){b.x/=b.m;b.y/=b.m;b.z/=b.m;b.vx/=b.m;b.vy/=b.m;b.vz/=b.m;}
    for(uint32_t i=0;i<n;++i){
        auto& b=out[p[i].history.w>0.5f?1:0]; const auto& x=p[i].positionMass;
        b.xx+=x.w*(x.x-b.x)*(x.x-b.x); b.yy+=x.w*(x.y-b.y)*(x.y-b.y); b.zz+=x.w*(x.z-b.z)*(x.z-b.z);
    }
    for(auto& b:out){b.xx/=b.m;b.yy/=b.m;b.zz/=b.m;b.rms=std::sqrt(b.xx+b.yy+b.zz);}
    return out;
}
double separation(const std::array<Body,2>& b){return std::hypot(std::hypot(b[1].x-b[0].x,b[1].y-b[0].y),b[1].z-b[0].z);}
double approachRate(const std::array<Body,2>& b){
    return ((b[1].x-b[0].x)*(b[1].vx-b[0].vx)+(b[1].y-b[0].y)*(b[1].vy-b[0].vy)+(b[1].z-b[0].z)*(b[1].vz-b[0].vz))/separation(b);
}
void geometryTest(){
    for(float angle:{0.f,42.f,80.f}) for(float speed:{0.95f,1.05f,1.5f}) for(float ratio:{0.05f,0.12f,0.30f}){
        Setup s{}; s.angle=angle;s.speed=speed;s.ratio=ratio;
        auto p=makeInitial(2048,s); auto b=bodies(p.data(),uint32_t(p.size()));
        auto a=approach(s);
        auto guide=makeGuide(s);
        if(guide.lines.empty()||guide.lines.size()>1024||guide.radialAtContact>=0||std::abs(guide.finalSeparation-a.contact)>0.06)
            throw std::runtime_error("Two-body guide did not reach contact");
        if(std::abs(separation(b)-a.separation)>1e-5 || approachRate(b)>=0 || std::abs(approachRate(b)-a.radial)>1e-5)
            throw std::runtime_error("Incorrect initial approach vector");
        if(std::abs((b[1].vy-b[0].vy)-a.transverse)>1e-5) throw std::runtime_error("Incorrect transverse velocity");
        for(const auto& v:b){
            const double lo=std::min({v.xx,v.yy,v.zz}),hi=std::max({v.xx,v.yy,v.zz});
            if(hi/lo>1.15) throw std::runtime_error("Initial planet not spherical");
        }
    }
    std::cout<<"27 setup geometry and incoming-vector cases passed\n";
}
int main(int argc,char** argv){
    try{
        constexpr uint32_t n=512;
        geometryTest();
        const Setup s{};
        auto a=makeInitial(n,s), b=makeInitial(n,s);
        if(std::memcmp(a.data(),b.data(),n*sizeof(Particle))!=0) throw std::runtime_error("Nondeterministic seed");
        Gpu gpu; gpu.init(n,argc>1?argv[1]:"sync"); gpu.reset(s);
        auto before=totals(gpu.particles(),n);
        for(int i=0;i<32;++i){
            gpu.poisonOutputs(); gpu.step(0.001f);
            for(uint32_t j=0;j<n;++j){
                const V4 f=gpu.forces()[2*j],shock=gpu.forces()[2*j+1],d=gpu.density()[j];
                for(float x:{f.x,f.y,f.z,f.w,d.x,d.y,d.z,d.w,shock.x,shock.y,shock.z,shock.w}) if(!std::isfinite(x)) throw std::runtime_error("Poisoned solver output");
                if(d.x<=0) throw std::runtime_error("Density not positive");
            }
        }
        auto after=totals(gpu.particles(),n);
        auto measured=measure(gpu);
        if(std::abs(measured.energy-after.energy)>0.00005||std::abs(measured.lz-after.lz)>0.000001)
            throw std::runtime_error("Live energy or momentum report disagrees with independent pair sum");
        double e=std::abs((after.energy-before.energy)/before.energy);
        double p=std::hypot(std::hypot(after.px-before.px,after.py-before.py),after.pz-before.pz);
        double l=std::hypot(std::hypot(after.lx-before.lx,after.ly-before.ly),after.lz-before.lz);
        std::cout<<"particles="<<n<<" steps=32 mass="<<after.mass<<" energy_relative_drift="<<e<<" momentum_drift="<<p<<" angular_momentum_drift="<<l<<" validation_errors="<<gpu.errors()<<"\n";
        if(after.mass!=before.mass||e>0.02||p>0.0001||l>0.0001||gpu.errors()) throw std::runtime_error("Conservation or validation threshold exceeded");
        // The earlier 32-step test ended long before the collision. Exercise the incoming bodies over one full unit.
        // Run this longer numerical test on the synchronization path; GPU-assisted instrumentation is exercised above.
        if(argc<2 || std::string(argv[1])!="gpu"){
            gpu.reset(s);
            const auto start=bodies(gpu.particles(),n);
            for(int i=0;i<200;++i) gpu.step(0.005f);
            const auto later=bodies(gpu.particles(),n);
            const double earth=later[0].rms/start[0].rms, impactor=later[1].rms/start[1].rms;
            std::cout<<"approach separation="<<separation(later)<<" rate="<<approachRate(later)
                <<" earth_radius_ratio="<<earth<<" impactor_radius_ratio="<<impactor<<"\n";
            if(separation(later)>=separation(start)||approachRate(later)>=0||earth<0.80||earth>1.2||impactor<0.75||impactor>1.25)
                throw std::runtime_error("Pre-impact collapse or incorrect approach");
            const auto middle=totals(gpu.particles(),n);
            for(int i=0;i<360;++i) gpu.step(0.005f);
            const auto end=totals(gpu.particles(),n);
            double shock=0;
            for(uint32_t i=0;i<n;++i) shock+=gpu.particles()[i].positionMass.w*gpu.particles()[i].history.y;
            const double drift=std::abs((end.energy-before.energy)/before.energy);
            std::cout<<"encounter t="<<gpu.time()<<" dissipated_heat="<<shock<<" energy_relative_drift="<<drift<<"\n";
            if(!std::isfinite(middle.energy)||end.mass!=before.mass||shock<=0||drift>0.05||gpu.errors())
                throw std::runtime_error("Encounter stability threshold exceeded");
        }
        return 0;
    }catch(const std::exception& e){std::cerr<<e.what()<<"\n"; return 1;}
}
