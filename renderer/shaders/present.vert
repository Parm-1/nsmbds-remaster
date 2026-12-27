#version 450
layout(location=0) out vec2 uv;
layout(push_constant) uniform Layout { float height, first, bias; uint pitch; } lcd;
#if defined(ACTORS) || defined(CHANGED)
#ifdef ACTORS
layout(location=1) flat out ivec4 tile;
#endif
layout(location=0) in uint id;
void main() {
    uvec2 corner=uvec2(gl_VertexIndex&1,(gl_VertexIndex>>1)&1);
#ifdef ACTORS
    uvec2 cell=uvec2(id&31u,(id>>5)&31u);
    // GPU-selected runs pack the width and wipe bit above the tile ID.
    // A direct presentation uses single tiles and vertices 4..7 for wipes.
    uint width=1u+((id>>10)&7u);
    tile=ivec4(cell,width,(id>>13)|uint(gl_VertexIndex>>2));
    uv=vec2(cell+corner*uvec2(width,1u))/vec2(32,24);
#else
    // Nearest sampling chooses the higher texel at a half-pixel tie.
    // Snap both edges to the first matching output pixel, so the quad
    // and the full viewport sample the same texels at fractional zoom.
    uvec2 shift=corner*16u+uvec2(0,8);
    uvec2 edge=((uvec2(id)>>shift)&255u)+corner;
    uvec2 pixel=(edge*lcd.pitch+3u)>>3;
    uv=vec2(pixel)/vec2(uvec2(32,24)*lcd.pitch);
#endif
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
