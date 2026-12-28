#version 450
layout(location=0) in vec2 local;
layout(location=1) in vec3 tint;
layout(location=2) in float bare;
layout(location=3) in vec2 sphereDepth;
layout(location=4) in float glow;
layout(location=5) in vec4 surfaceNormal;
layout(location=0) out vec4 color;
void main(){
    float r2=dot(local,local); if(r2>1.0) discard;
    float z=sqrt(max(0.0,1.0-r2));
    gl_FragDepth=clamp((sphereDepth.x-sphereDepth.y*z-0.1)/30.0,0.0,1.0);
    // The continuum normal follows the actual SPH density gradient, including during breakup.
    // Individual dilute particles retain their sphere normal.
    vec3 sphere=vec3(local.x,-local.y,z);
    vec3 continuum=surfaceNormal.xyz;
    float blend=bare>0.5?0.0:surfaceNormal.w*0.88;
    vec3 normal=normalize(mix(sphere,continuum,blend)+vec3(0,0,1e-5));
    float light=max(0.0,dot(normal,normalize(vec3(-0.55,0.6,0.8))));
    vec3 linear=tint*(bare>0.5?0.85:0.12+0.88*light)+tint*glow*1.8;
    // Reinhard compression only for emissive highlights; no decorative light or synthetic debris.
    color=vec4(linear/(1.0+linear*0.4),1.0);
}
