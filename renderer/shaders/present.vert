#version 450
layout(location=0) out vec2 uv;
#ifdef ACTORS
layout(location=1) flat out ivec2 tile;
layout(std140,binding=3) uniform Camera {
    uvec2 origin;
    uint frame, options;
    uvec4 rows[6];
} view;
void main() {
    // Each instance covers one native 8x8 tile. Offscreen degenerate
    // strips cost no fragments and need no host-side list of rectangles.
    uint x=gl_InstanceIndex&31u, y=gl_InstanceIndex>>5;
    if ((view.rows[y>>2][y&3u] & (1u<<x))==0u) {
        gl_Position=vec4(2,2,0,1);
        return;
    }
    tile=ivec2(x,y);
    vec2 corner=vec2(gl_VertexIndex&1,gl_VertexIndex>>1);
    uv=(vec2(x,y)+corner)/vec2(32,24);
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
