#version 450
// Immutable, posed vertices in course pixel units. The host only supplies
// the screen-space anchor and facing for each visible object.
layout(location=0) in vec4 position;
layout(location=1) in vec2 coord;
layout(location=2) in vec4 rgba;
layout(location=3) in uvec2 params;
layout(location=0) out vec2 uv;
layout(location=1) out vec4 color;
layout(location=2) flat out uvec2 material;
layout(push_constant) uniform Instance { vec4 anchor; };
void main() {
    vec2 p = anchor.xy + position.xy * vec2(anchor.z,-1.0);
    gl_Position = vec4(p / vec2(128,96) - 1.0, anchor.w - position.z/128.0, 1);
    uv = coord;
    color = rgba;
    material = params;
}
