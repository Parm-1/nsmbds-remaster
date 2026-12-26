#version 450
layout(location=0) out vec2 uv;
layout(push_constant) uniform Layout { float height, first, bias; } lcd;
#if defined(ACTORS) || defined(CHANGED)
#ifdef ACTORS
layout(location=1) flat out ivec3 tile;
#endif
layout(location=0) in uint id;
void main() {
    // The background draw joins adjacent tiles. The overlay needs
    // individual tile bounds to keep samples inside initialized data.
    uvec2 cell=uvec2(id&31u,(id>>5)&31u);
#ifdef ACTORS
    // The indirect draw selects vertices 4..7 during a screen wipe.
    tile=ivec3(cell,gl_VertexIndex>>2);
#endif
    vec2 corner=vec2(gl_VertexIndex&1,(gl_VertexIndex>>1)&1);
#ifdef CHANGED
    corner.x*=float(1u+(id>>10));
#endif
    uv=(vec2(cell)+corner)/vec2(32,24);
    gl_Position=vec4(2*uv-1,0,1);
    uv+=lcd.bias;
}
#else
// The two 4:3 LCDs share a texture. A single triangle presents one or both.
void main() {
    vec2 p=vec2((gl_VertexIndex<<1)&2,gl_VertexIndex&2);
    uv=vec2(p.x, lcd.first+p.y*lcd.height)+lcd.bias;
    gl_Position=vec4(2*p-1,0,1);
}
#endif
