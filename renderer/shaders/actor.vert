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
layout(location=6) in uint paletteShift;
void main() {
    vec2 p = anchor.xy + position.xy * vec2(anchor.z,-scaleY);
    gl_Position = vec4(p / vec2(128,96) - 1.0, anchor.w - position.z/128.0, 1);
    uv = coord;
    color = rgba;
    material = params;
    // The eyes have their own compressed texture. Only indexed body
    // and cap materials switch palette during a power change.
    if (((params.x>>26)&7u)==4u) material.y += paletteShift;
}
