#version 450
layout(location=0) in vec2 local;
layout(location=1) in vec3 tint;
layout(location=2) in float bare;
layout(location=3) in vec2 sphereDepth;
layout(location=4) in float glow;
layout(location=0) out vec4 color;
void main(){
    float r2=dot(local,local); if(r2>1.0) discard;
    float z=sqrt(max(0.0,1.0-r2));
    // Depth belongs to the front of the particle sphere rather than the flat billboard.
    gl_FragDepth=clamp((sphereDepth.x-sphereDepth.y*z-0.1)/30.0,0.0,1.0);
    vec3 normal=vec3(local,z);
    float light=max(0.0,dot(normal,normalize(vec3(-0.55,-0.6,0.8))));
    color=vec4(tint*(bare>0.5?1.0:0.10+0.90*light)+tint*glow*0.5,1.0);
}
