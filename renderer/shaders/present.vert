#version 450
layout(location=0) out vec2 uv;
#ifdef ACTORS
layout(location=1) flat out ivec2 tile;
layout(location=0) in uint id;
void main() {
    // The indirect instance stream contains only occupied native tiles.
    tile=ivec2(id&31u,id>>5);
    vec2 corner=vec2(gl_VertexIndex&1,gl_VertexIndex>>1);
    uv=(vec2(tile)+corner)/vec2(32,24);
    gl_Position=vec4(2*uv-1,0,1);
}
#else
// The two 4:3 LCDs share a texture. A single triangle presents one or both.
layout(push_constant) uniform Layout { float height, first; } lcd;
void main() {
    vec2 p=vec2((gl_VertexIndex<<1)&2,gl_VertexIndex&2);
    uv=vec2(p.x, lcd.first+p.y*lcd.height);
    gl_Position=vec4(2*p-1,0,1);
}
#endif
