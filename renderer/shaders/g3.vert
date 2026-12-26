#version 450
layout(location=0) in vec4 position;
layout(location=1) in vec2 coord;
layout(location=2) in vec4 rgba;
layout(location=3) in uvec2 params;
layout(location=0) out vec2 uv;
layout(location=1) out vec4 color;
layout(location=2) flat out uvec2 material;

void main() {
    gl_Position = vec4(position.x, -position.y, (position.z + position.w) * 0.5, position.w);
    uv = coord;
    color = rgba;
    material = params;
}
