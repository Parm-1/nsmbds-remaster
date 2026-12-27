#version 450
layout(constant_id=0) const uint formatHint = 8u;
layout(location=0) in vec2 uv;
layout(location=1) in vec4 color;
layout(location=2) flat in uvec2 material;
layout(location=0) out vec4 result;

// Byte offsets into 512 KiB texture memory followed by 96 KiB palette memory.
layout(set=0, binding=0, std430) readonly buffer Vram { uint data[]; };

uint readTex(uint addr) {
    return data[(addr & 0x7ffffu) >> 2] >> ((addr & 3u) * 8u);
}

vec3 rgb555(uint c) {
    return vec3((uvec3(c) >> uvec3(0,5,10)) & 31u) / 31.0;
}

vec3 palette(uint addr) {
    if (addr >= 0x18000u) return vec3(0);
    uint c = data[0x20000u + (addr >> 2)] >> ((addr & 2u) * 8u);
    return rgb555(c);
}

int wrapCoord(int coord, int size, uint flags) {
    if ((flags & 1u) == 0u) return clamp(coord, 0, size - 1);
    if ((flags & 4u) != 0u && (coord & size) != 0) coord = ~coord;
    return coord & (size - 1);
}

vec4 compressed(uint base, uint pal, uint x, uint y, uint width) {
    uint block = base + ((y >> 2) * width) + (x & ~3u);
    uint index = (readTex(block + (y & 3u)) >> (2u * (x & 3u))) & 3u;
    uint info = readTex(0x20000u + ((block & 0x40000u) >> 2) + ((block & 0x1ffffu) >> 1)) & 65535u;
    uint mode = info >> 14;
    pal += (info & 0x3fffu) * 4u;
    if (index == 3u && mode < 2u) return vec4(0);
    if (index < 2u || (mode & 1u) == 0u) return vec4(palette(pal + index * 2u), 1);
    float f = mode == 1u ? 0.5 : (index == 2u ? 0.375 : 0.625);
    return vec4(mix(palette(pal), palette(pal + 2u), f), 1);
}

vec4 sampleDS(uint p, uint fmt) {
    int width = 8 << ((p >> 20) & 7u);
    int height = 8 << ((p >> 23) & 7u);
    ivec2 st = ivec2(floor(uv));
    uint x = uint(wrapCoord(st.x, width, p >> 16));
    uint y = uint(wrapCoord(st.y, height, p >> 17));
    uint pixel = y * uint(width) + x;
    uint base = (p & 65535u) * 8u;
    uint pal = (material.y & 0x1fffu) << (fmt == 2u ? 3u : 4u);
    if (fmt == 7u) {
        uint c = readTex(base + 2u * pixel);
        return vec4(rgb555(c), float((c >> 15) & 1u));
    }
    if (fmt == 5u) return compressed(base, pal, x, y, uint(width));
    uint index;
    float alpha = 1.0;
    if (fmt == 1u || fmt == 6u) {
        uint c = readTex(base + pixel) & 255u;
        index = fmt == 1u ? c & 31u : c & 7u;
        alpha = fmt == 1u ? float(c >> 5) / 7.0 : float(c >> 3) / 31.0;
    } else {
        uint bits = 1u << (fmt - 1u);
        uint bitPos = pixel * bits;
        index = (readTex(base + (bitPos >> 3)) >> (bitPos & 7u)) & ((1u << bits) - 1u);
        if (index == 0u && (p & (1u << 29)) != 0u) alpha = 0.0;
    }
    return vec4(palette(pal + 2u * index), alpha);
}

void main() {
    // Standalone OBJ materials use clamped 16- or 32-wide indexed
    // textures and an RGBA8 palette. Two fetches include alpha.
    if (formatHint == 9u && (material.y & 0x8000u) != 0u) {
        uint width = 8u << ((material.x >> 20) & 7u);
        uint height = 8u << ((material.x >> 23) & 7u);
        uvec2 st = uvec2(clamp(uv, vec2(0), vec2(width - 1u, height - 1u)));
        uint base = (material.x & 65535u) * 8u;
        uint index = readTex(base + width * st.y + st.x) & 255u;
        uint pal = (material.y & 0x1fffu) * 4u;
        if (index == 0u || pal > 0x5f00u) discard;
        result = unpackUnorm4x8(data[0x20000u + pal + index]);
        return;
    }
    uint fmt = formatHint < 8u ? formatHint : (material.x >> 26) & 7u;
    result = color;
    if (fmt != 0u) {
        vec4 texel = sampleDS(material.x, fmt);
        if ((material.y >> 16) == 1u) result.rgb = mix(color.rgb, texel.rgb, texel.a);
        else result *= texel;
    } else if (formatHint == 9u && (material.y & 0x4000u) != 0u) {
        // Native RGBA8 tiles repeat in X. Bit zero selects Y repeat
        // for walls, while animated surface frames clamp at the edge.
        ivec2 st = ivec2(floor(uv));
        uint row = (material.y & 1u) != 0u ? uint(st.y) & 15u : uint(clamp(st.y, 0, 15));
        uint pixel = row * 16u + (uint(st.x) & 15u);
        result = unpackUnorm4x8(data[(material.x * 2u + pixel) & 0x1ffffu]);
    }
    if (result.a == 0.0) discard;
}
