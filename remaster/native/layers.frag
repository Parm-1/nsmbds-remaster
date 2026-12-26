#version 440

layout(binding = 0) uniform sampler2D layerTexture;
layout(location = 0) in vec2 sampleUv;
layout(location = 1) flat in vec2 sampleLimit;
layout(location = 2) flat in int sourceLayout;
layout(location = 0) out vec4 color;

void main()
{
    // Capacity may exceed the uploaded rectangle. Clamp to its last texel
    // centers so linear filtering cannot pick up stale pixels outside it.
    vec4 texel = texture(layerTexture, min(sampleUv, sampleLimit));
    if (sourceLayout != 0)
        texel = texel.bgra;
    if (sourceLayout == 2)
        texel.a = 1.0;
    color = texel;
}
