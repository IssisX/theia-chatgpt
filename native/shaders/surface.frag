#version 450
layout(set=0,binding=0) uniform sampler2D material;
layout(push_constant) uniform Resolve { vec4 projection; vec4 flags; } c;
layout(location=0) out vec4 color;
const ivec2 taps[13]=ivec2[13](ivec2(0),ivec2(1,0),ivec2(-1,0),ivec2(0,1),ivec2(0,-1),
    ivec2(1,1),ivec2(-1,1),ivec2(1,-1),ivec2(-1,-1),ivec2(2,0),ivec2(-2,0),ivec2(0,2),ivec2(0,-2));
vec4 fetch(ivec2 p){
    ivec2 size=textureSize(material,0);
    if(any(lessThan(p,ivec2(0)))||any(greaterThanEqual(p,size)))return vec4(0);
    return texelFetch(material,p,0);
}
vec3 tone(vec3 x){
    x=max(x,vec3(0));
    vec3 mapped=clamp((x*(2.51*x+0.03))/(x*(2.43*x+0.59)+0.14),0.0,1.0);
    if(c.flags.z>0.5)mapped=pow(max(mapped,vec3(0)),vec3(1.0/2.2));
    return mapped;
}
void main(){
    ivec2 px=ivec2(gl_FragCoord.xy);
    vec4 center=fetch(px);
    if(c.flags.x>0.5||center.a<0){
        color=vec4(tone(center.rgb),1);return;
    }
    float ref=center.a;
    if(ref<=0){
        int probe=int(clamp(c.projection.w*c.projection.y*0.09/(2.0*c.flags.w),2.0,24.0));
        // Most pixels are black; do not run the surface filter where no actual dense splat is nearby.
        float nearDepth=1e10;
        for(int i=1;i<=4;++i){float d=fetch(px+taps[i]*probe).a;if(d>0)nearDepth=min(nearDepth,d);}
        if(nearDepth>1e9){color=vec4(0,0,0,1);return;}
        ref=nearDepth;
    }
    int stride=int(clamp(round(c.projection.w*c.projection.y*0.09/(2.0*ref)),2.0,24.0));
    float sw=0.0,sx=0.0,sy=0.0,sz=0.0,sxx=0.0,syy=0.0,sxy=0.0,sxz=0.0,syz=0.0;
    float covered=0.0,total=0.0;
    vec3 pigment=vec3(0);
    for(int i=0;i<13;++i){
        vec2 off=vec2(taps[i]);float spatial=exp(-0.40*dot(off,off));
        total+=spatial;
        vec4 p=fetch(px+taps[i]*stride);
        if(p.a<=0)continue;
        float dd=abs(p.a-ref);
        // Reject unrelated foreground/background surfaces rather than join matter across depth gaps.
        float edge=1.0-smoothstep(0.23,0.58,dd);
        float w=spatial*edge;
        if(w<1e-5)continue;
        covered+=w;
        sw+=w;sx+=w*off.x;sy+=w*off.y;sz+=w*p.a;
        sxx+=w*off.x*off.x;syy+=w*off.y*off.y;sxy+=w*off.x*off.y;
        sxz+=w*off.x*p.a;syz+=w*off.y*p.a;pigment+=w*p.rgb;
    }
    if(sw<1e-5){color=vec4(0,0,0,1);return;}
    float coverage=covered/total;
    // Only interpolate a continuous visible surface when neighboring real material supports it.
    // Disconnected sparse debris was handled separately above.
    float mask=smoothstep(0.30,0.57,coverage);
    if(mask<=0.0){color=vec4(0,0,0,1);return;}
    float xx=sxx-sx*sx/sw,yy=syy-sy*sy/sw,xy=sxy-sx*sy/sw;
    float xz=sxz-sx*sz/sw,yz=syz-sy*sz/sw;
    float det=xx*yy-xy*xy;
    vec2 slope=det>1e-5?vec2(xz*yy-yz*xy,yz*xx-xz*xy)/det:vec2(0);
    float depth=sz/sw;
    float scaleX=c.projection.w*c.projection.z*c.projection.x/(2.0*depth*stride);
    float scaleY=c.projection.w*c.projection.y/(2.0*depth*stride);
    vec3 n=normalize(vec3(slope.x*scaleX,-slope.y*scaleY,1));
    vec3 sun=normalize(vec3(-0.55,0.6,0.8));
    float diffuse=max(dot(n,sun),0.0);
    float shine=pow(max(dot(n,normalize(sun+vec3(0,0,1))),0.0),28.0);
    vec3 base=pigment/sw;
    float lighting=c.flags.y<0.5?0.10+0.90*diffuse:0.55+0.45*diffuse;
    vec3 emission=max(base-vec3(1),vec3(0))*0.85;
    vec3 lit=base*lighting+emission+vec3(0.06)*shine;
    color=vec4(tone(lit)*mask,1);
}
