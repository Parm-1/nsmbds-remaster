#version 440

layout(location = 0) in vec2 position;
layout(location = 1) in vec2 uv;
layout(location = 2) in vec2 uvLimit;
layout(location = 3) in float pixelLayout;

layout(location = 0) out vec2 sampleUv;
layout(location = 1) flat out vec2 sampleLimit;
layout(location = 2) flat out int sourceLayout;

void main()
{
    gl_Position = vec4(position, 0.0, 1.0);
    sampleUv = uv;
    sampleLimit = uvLimit;
    sourceLayout = int(pixelLayout);
}
