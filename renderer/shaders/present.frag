#version 450
layout(location=0) in vec2 uv;
layout(location=0) out vec4 color;
#ifdef SOFTWARE
// DS display-capture frames already arrive as two native BGRA planes.
layout(std430,binding=1) readonly buffer Scanout { uint bgra[]; };
void main() {
    uvec2 p=uvec2(uv*vec2(256,384));
    color=vec4(unpackUnorm4x8(bgra[p.y*256u+p.x]).bgr,1);
}
#elif defined(ACTORS)
layout(constant_id=0) const uint actorScale=1u;
layout(binding=0) uniform sampler2D scenery;
layout(binding=2) uniform sampler2D actors;
layout(location=1) flat in ivec4 tile;
void main() {
    // At fractional zoom a tile and the full-screen triangle can round
    // opposite ways on a texel boundary. Resolve both layers from the
    // same sample and stay inside the initialized tiles on an edge tie.
    // Keep the exact integer mapping at non-power-of-two scales too.
    ivec2 size=ivec2(256,192)*int(actorScale);
    int side=8*int(actorScale);
    ivec2 first=tile.xy*side;
    ivec2 p=clamp(ivec2(uv*size),first,first+ivec2(tile.z,1)*side-1);
    color=texelFetch(actors,p,0);
    bool blend=(tile.w&2)!=0;
    if (color.a==0.0 || tile.y<2 || (tile.w&1)!=0 || (blend && color.a<1.0)) {
        vec4 base=texelFetch(scenery,ivec2(uvec2(p)/actorScale),0);
        if (color.a==0.0 || base.a==0.0) color=vec4(base.rgb,1);
        else {
            color.rgb*=base.a;
            if (blend) color=vec4(color.rgb+base.rgb*(1.0-color.a),1);
        }
    }
}
#else
layout(binding=0) uniform sampler2D lcd;
void main() {
    color=vec4(texture(lcd,uv).rgb,1);
}
#endif
