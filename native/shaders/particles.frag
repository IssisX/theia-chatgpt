#version 450
layout(location=0) in vec2 local;
layout(location=1) in vec3 tint;
layout(location=2) in float bare;
layout(location=3) in vec2 sphereDepth;
layout(location=4) in float glow;
layout(location=5) in vec4 surfaceNormal;
layout(location=6) in float localDensity;
layout(location=0) out vec4 material;
void main(){
    float r2=dot(local,local); if(r2>1.0) discard;
    float z=sqrt(max(0.0,1.0-r2));
    float depth=sphereDepth.x-sphereDepth.y*z;
    gl_FragDepth=clamp((depth-0.1)/30.0,0.0,1.0);
    vec3 sphere=vec3(local.x,-local.y,z);
    float light=max(0.0,dot(sphere,normalize(vec3(-0.55,0.6,0.8))));
    // Dense material supplies unlit color and geometric depth for the surface resolve.
    // A negative depth tags individually visible dilute particles, not missing matter.
    bool dilute=bare>0.5||localDensity<0.035;
    vec3 linear=dilute?tint*(bare>0.5?0.85:0.12+0.88*light)+tint*glow*1.8:tint*(1.0+2.0*glow);
    material=vec4(linear,dilute?-depth:depth);
}
