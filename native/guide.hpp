#pragma once
#include "particle.hpp"
namespace forge {
struct Guide { std::vector<V4> lines; double contactTime{}, finalSeparation{}, radialAtContact{}; };
inline Guide makeGuide(Setup setup){
    const auto a=approach(setup);
    const double ratio=std::clamp(setup.ratio,0.03f,0.6f), total=1+ratio;
    double x=a.separation,y=0,vx=a.radial,vy=a.transverse;
    constexpr double dt=0.025;
    Guide g;g.lines.reserve(1024);
    auto segment=[&](double x0,double y0,double x1,double y1){
        for(int b=0;b<2;++b){
            const double k=b?1/total:-ratio/total;
            g.lines.push_back({float(x0*k),float(y0*k),0,float(b)});
            g.lines.push_back({float(x1*k),float(y1*k),0,float(b)});
        }
    };
    // Integrate the same initial relative point-mass orbit until geometric contact.
    // This is a preview only: deformable SPH bodies need not follow the point-mass orbit exactly.
    for(int i=0;i<240;++i){
        const double oldx=x,oldy=y,r=std::hypot(x,y),acc=total/(r*r*r);
        vx-=0.5*dt*acc*x;vy-=0.5*dt*acc*y;
        x+=dt*vx;y+=dt*vy;
        const double rr=std::hypot(x,y),acc2=total/(rr*rr*rr);
        vx-=0.5*dt*acc2*x;vy-=0.5*dt*acc2*y;
        if(i%2==0 || rr<=a.contact)segment(oldx,oldy,x,y);
        g.contactTime=(i+1)*dt;g.finalSeparation=rr;g.radialAtContact=(x*vx+y*vy)/rr;
        if(rr<=a.contact || g.radialAtContact>0)break;
    }
    // A velocity arrow at each initial center: two wings point backward from the true incoming direction.
    const double norm=std::hypot(a.radial,a.transverse),dx=a.radial/norm,dy=a.transverse/norm;
    for(int b=0;b<2;++b){
        const double k=b?1/total:-ratio/total, r=b?std::cbrt(ratio):1.0;
        const double sign=b?1:-1, px=a.separation*k, tipx=px+sign*dx*(r+0.33),tipy=sign*dy*(r+0.33);
        g.lines.push_back({float(px),0,0,float(b)});
        g.lines.push_back({float(tipx),float(tipy),0,float(b)});
        for(int side:{-1,1}){
            g.lines.push_back({float(tipx),float(tipy),0,float(b)});
            g.lines.push_back({float(tipx-sign*dx*.13-side*dy*.07),float(tipy-sign*dy*.13+side*dx*.07),0,float(b)});
        }
    }
    return g;
}
}
