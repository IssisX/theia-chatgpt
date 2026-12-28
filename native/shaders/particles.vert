#version 450
struct Particle { vec4 pos; vec4 vel; vec4 origin; vec4 history; };
layout(std430,set=0,binding=0) readonly buffer Particles { Particle p[]; };
layout(push_constant) uniform Camera { vec4 projection; vec4 angles; } c;
layout(location=0) out vec2 local;
layout(location=1) out vec3 tint;
layout(location=2) out float bare;
layout(location=3) out vec2 sphereDepth;
layout(location=4) out float glow;
const vec2 quad[6]=vec2[6](vec2(-1,-1),vec2(1,-1),vec2(1,1),vec2(-1,-1),vec2(1,1),vec2(-1,1));
void main(){
    Particle a=p[gl_InstanceIndex];
    vec3 v=a.pos.xyz;
    float sy=sin(c.angles.x), cy=cos(c.angles.x), sx=sin(c.angles.y), cx=cos(c.angles.y);
    v=vec3(cy*v.x+sy*v.z,v.y,-sy*v.x+cy*v.z);
    v=vec3(v.x,cx*v.y-sx*v.z,sx*v.y+cx*v.z);
    float z=c.projection.z-v.z;
    float f=c.projection.y/max(z,0.3);
    local=quad[gl_VertexIndex];
    // Equal-mass particles have physical volume; solid display splats join adjacent matter.
    float size=c.angles.w * clamp(pow(max(a.pos.w/0.00055,0.0),1.0/3.0),0.65,1.5);
    vec2 center=v.xy*f*vec2(c.projection.x,-1);
    vec2 radius=local*size*f*vec2(c.projection.x,1);
    float depth=clamp((z-0.1)/30.0,0.0,1.0);
    gl_Position=z>0.3?vec4(center+radius,depth,1):vec4(2,2,2,1);
    sphereDepth=vec2(z,size);
    float hot=1.0-exp(-max(a.history.y,0.0)*3.5);
    glow=hot;
    vec3 rock=mix(vec3(0.18,0.27,0.31),vec3(1.0,0.25,0.025),hot);
    vec3 iron=mix(vec3(0.29,0.22,0.16),vec3(1.0,0.64,0.12),hot);
    int viewMode=int(c.projection.w+0.5);
    tint=a.origin.w>0.5?iron:rock;
    if(viewMode==1) tint=mix(vec3(0.10,0.28,0.95),vec3(1,0.37,0.04),clamp(a.vel.w,0.0,1.0));
    if(viewMode==2) tint=mix(vec3(0.14,0.65,0.62),vec3(1,0.95,0.29),clamp(length(a.vel.xyz)/3.0,0.0,1.0));
    if(viewMode==3) tint=a.origin.w>0.5?vec3(0.95,0.59,0.22):vec3(0.2,0.7,0.87);
    bare=c.angles.z;
}
