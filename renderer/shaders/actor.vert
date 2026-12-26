#version 450
// Immutable, posed vertices in course pixel units. The host only supplies
// the screen-space transform and palette for each visible object.
layout(location=0) in vec4 position;
layout(location=1) in vec2 coord;
layout(location=2) in vec4 rgba;
layout(location=3) in uvec2 params;
layout(location=0) out vec2 uv;
layout(location=1) out vec4 color;
layout(location=2) flat out uvec2 material;
layout(location=4) in vec4 anchor;
layout(location=5) in float scaleY;
layout(location=6) in uint appearance;
layout(location=7) in ivec2 turn;
void main() {
    vec3 local = position.xyz;
    uv = coord;
    color = rgba;
    if ((appearance & 0x80000000u) != 0u) {
        vec2 cs = vec2(turn) / 4096.0;
        local.xy = mat2(cs.x,cs.y,-cs.y,cs.x) * local.xy;
    } else if (any(notEqual(turn,ivec2(0)))) {
        // Rigid rotation and normal-based UVs for the 16x16 coin material.
        // Each model shares one resident vertex buffer across all angles.
        vec2 cs = vec2(turn) / 4096.0;
        mat2 rotation = mat2(cs.x,-cs.y,cs.y,cs.x);
        local.xz = rotation * local.xz;
        vec3 normal = vec3(coord,position.w);
        normal.xz = rotation * normal.xz;
        uv = vec2(8.0) + normal.xy * vec2(8.0,-8.0);
        float diffuse = max(0.0,dot(normal,vec3(-260,310,310)/512.0));
        float light = min(1.0,16.0/31.0 + diffuse);
        color = vec4(vec3(floor(light*255.0+0.5)*(1.0/255.0)),1.0);
    }
    vec2 p = anchor.xy + local.xy * vec2(anchor.z,-scaleY);
    gl_Position = vec4(p / vec2(128,96) - 1.0, anchor.w - local.z/128.0, 1);
    material = params;
    // The eyes have their own compressed texture. Only 8-bit indexed
    // materials switch palette for power changes and enemy variants.
    if (((params.x>>26)&7u)==4u) material.y += appearance & 0x7fffffffu;
}
