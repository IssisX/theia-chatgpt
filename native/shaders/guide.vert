#version 450
layout(location=0) in vec4 point;
layout(location=0) out vec3 tint;
layout(push_constant) uniform Camera { vec4 projection; vec4 angles; vec4 target; } c;
void main(){
    vec3 v=point.xyz-c.target.xyz;
    float sy=sin(c.angles.x),cy=cos(c.angles.x),sx=sin(c.angles.y),cx=cos(c.angles.y);
    v=vec3(cy*v.x+sy*v.z,v.y,-sy*v.x+cy*v.z);
    v=vec3(v.x,cx*v.y-sx*v.z,sx*v.y+cx*v.z);
    float z=c.projection.z-v.z;
    float f=c.projection.y/max(z,0.3);
    gl_Position=z>0.3?vec4(v.xy*f*vec2(c.projection.x,-1),0,1):vec4(2,2,2,1);
    tint=point.w<0.5?vec3(0.25,0.43,0.44):vec3(0.47,0.58,0.58);
}
