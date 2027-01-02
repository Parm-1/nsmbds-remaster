#version 450
// Immutable, posed vertices in course pixel units. The host only supplies
// the screen-space transform and palette for each visible object.
#ifdef COMPACT_ATTRIBUTES
layout(location=0) in uvec4 point;
// Scalar fields give a 20-byte std430 stride in both SPIR-V and Metal.
struct Attribute { uint w, s, t, tex, mode; };
layout(std430,binding=1) readonly buffer Attributes { Attribute values[]; };
#elif defined(SHARED_ATTRIBUTES)
layout(location=0) in uvec4 point;
layout(std430,binding=1) readonly buffer Attributes { uvec4 values[]; };
#else
layout(location=0) in vec4 position;
layout(location=1) in vec2 coord;
layout(location=3) in uvec2 params;
#endif
layout(location=2) in vec4 rgba;
layout(location=0) out vec2 uv;
layout(location=1) out vec4 color;
layout(location=2) flat out uvec2 material;
layout(location=4) in vec4 anchor;
layout(location=5) in float scaleY;
layout(location=6) in uint appearance;
layout(location=7) in ivec2 turn;
void main() {
#ifdef COMPACT_ATTRIBUTES
    // Location 2 reads the same last word as normalized RGBA8. Use
    // the device's vertex conversion for both the tint and the alpha.
    bool fullColor = (point.z >> 16) == 65535u;
    Attribute record = values[(fullColor ? point.z : point.w) & 65535u];
    vec4 position = uintBitsToFloat(uvec4(point.xy, fullColor ? 0u : point.z, record.w));
    vec2 coord = uintBitsToFloat(uvec2(record.s, record.t));
    uvec2 params = uvec2(record.tex, record.mode);
#elif defined(SHARED_ATTRIBUTES)
    uvec4 record = values[point.w & 65535u];
    vec4 position = uintBitsToFloat(uvec4(point.xyz, record.x));
    vec2 coord = uintBitsToFloat(record.yz);
    uvec2 params = uvec2(record.w, point.w >> 16);
#endif
    vec3 local = position.xyz;
    float horizontal = anchor.z;
    float vertical = scaleY;
    uv = coord;
#ifdef COMPACT_ATTRIBUTES
    color = fullColor ? rgba : rgba.bbba;
#else
    color = rgba;
#endif
    material = params;
    if ((appearance & 0x80000000u) != 0u) {
        vec2 cs = vec2(turn) / 4096.0;
        mat2 rotation = mat2(cs.x,cs.y,-cs.y,cs.x);
        if ((appearance & 0x04000000u) != 0u) {
            // ExtendedCurveBand. The shared mesh holds eight steps of
            // the quadratic between adjacent segment midpoints.
            vec2 a = vec2(anchor.z, scaleY);
            vec2 b = vec2(turn) / 128.0;
            float t = position.x, u = 1.0 - t;
            vec2 tangent = t*b - u*a;
            if (dot(tangent,tangent) == 0.0) tangent = b-a;
            vec2 normal = normalize(vec2(-tangent.y, tangent.x));
            local.xy = u*u*a + t*t*b + position.y*normal;
            horizontal = vertical = 1.0;
            // Interpolate by distance along the two legs. A collapsed
            // leading leg at the ceiling must not stretch the texture.
            float start = float(appearance & 4095u) / 16.0;
            float end = float((appearance >> 12) & 4095u) / 16.0;
            float weight = length(a) / (length(a) + length(b));
            uv.x = mix(start, end, weight*(1.0-u*u) + (1.0-weight)*t*t);
        } else if ((appearance & 0x40000000u) != 0u) {
            // The cap and its flexible stem share one instance. Bend
            // the resident ribbon using the three StalkBand points.
            vertical = 1.0;
            vec2 pivot = vec2(0.0,0.5*scaleY);
            if (position.z < 0.0) {
                float t = position.w;
                vec2 tip = rotation * pivot;
                vec2 base = vec2(0.0,-pivot.y-1.0);
                vec2 tangent = t*base - (1.0-t)*tip;
                vec2 normal = normalize(vec2(-tangent.y,tangent.x));
                local.xy = pivot + (1.0-t)*(1.0-t)*tip + t*t*base + position.x*normal;
                uv.x = t*scaleY;
            } else {
                local.xy = pivot + rotation*(local.xy+pivot);
            }
        } else {
            local.xy = rotation * local.xy;
            if ((appearance & 0x20000000u) != 0u) {
                // A side-on swimmer turning in depth. Its two scale
                // slots carry the yaw cosine and sine after pitch.
                local.xz = mat2(horizontal,-vertical,vertical,horizontal) * local.xz;
                horizontal = 1.0;
                vertical = 1.0;
            }
            if ((params.x >> 30) == 2u) {
                // The rolling core reflects a 32x32 environment map.
                // Geometry::normal stores its local XY normal divided by 16.
                vec2 normal = rotation * (coord * 16.0);
                uv = vec2(16.0) + normal * vec2(16.0,-16.0);
            }
        }
    } else if ((appearance & 0x08000000u) != 0u) {
        // A fully submerged constant-color quad needs no wave evaluation.
        if (params.y != 0u) {
            // SurfaceWaves adds two fixed12 waves at two-pixel intervals.
            // Recreate the 12-bit phase lookup and round each column once.
            vec2 phase = floor((position.zw + vec2(turn)) / 16.0);
            vec2 wave = roundEven(sin(phase * (6.28318530718 / 4096.0)) * 4096.0);
            float crest = floor((dot(floor(wave * coord + 0.5),vec2(1.0)) + 2048.0) / 4096.0);
            local.y = position.y > 0.0 ? crest : position.y;
            local.z = 0.0;
            float rate = (appearance & 0x04000000u) != 0u ? 1.0 : 0.75;
            uv = vec2(position.x, (crest - local.y) * rate);
            material.x += appearance & 0xffffu;
        }
    } else if ((appearance & 0x04000000u) != 0u) {
        // End pins stay fixed. Preserve the horizontal texture rate
        // as the point underneath the player moves along the line.
        if ((appearance & 0x40000000u) != 0u) {
            // SurfaceDrawer uses four quadratic samples per eight pixels.
            // Accumulate three independently rounded terms, then truncate
            // the height to 1/64 pixel as the DS vertex command does.
            if (params.x == 0u) {
                if (params.y == 1u) {
                    // WaveSurface packs a half-cycle of sine samples in
                    // one instance. The resident weights pin both edges.
                    vec4 wave = vec4(vec2(turn), scaleY, float(appearance & 0x1fffu) - 4096.0);
                    local.y = floor((coord.x + coord.y * wave[int(position.w)]) * 64.0) / 64.0;
                } else if (position.y == 0.0) {
                    // Each half of DippingSurface uses one depth twice
                    // and its neighbour once. Preserve the DS rounding
                    // of the three negative Y terms.
                    float right = float(appearance & 0x01ffffffu);
                    vec3 h = vec3(scaleY, position.x < 0.0 ? scaleY : right, right);
                    vec3 terms = floor(vec3(0.5) - h * vec3(coord, position.w));
                    local.y = floor((terms.x+terms.y+terms.z)/64.0)/64.0;
                }
            } else {
                uint start = appearance & 63u;
                uv.x += float(start);
                material.y -= start; // strip U replaces the palette shift
                if (position.y > 0.0) {
                    float t = position.x * 0.125, u = 1.0 - t;
                    vec3 weights = vec3(0.5*u*u, 0.5+u*t, 0.5*t*t);
                    vec3 heights = vec3(65536.0) - vec3(float(turn.x),scaleY,float(turn.y));
                    vec3 terms = floor(heights*weights+0.5);
                    local.y = floor((terms.x+terms.y+terms.z)/64.0)/64.0;
                }
            }
            vertical = 1.0;
        } else {
            local.xy += vec2(turn) * (position.w / 128.0);
            uv.x += 2.0 * float(turn.x) * (position.w / 128.0);
        }
    } else if (any(notEqual(turn,ivec2(0)))) {
        // Share one resident mesh across every angle.
        vec2 cs = vec2(turn) / 4096.0;
        mat2 rotation = mat2(cs.x,-cs.y,cs.y,cs.x);
        local.xz = rotation * local.xz;
        if ((appearance & 0x60000000u) == 0x60000000u) {
            // RotatedStrip::UpdateStripVertices. The strip uses the
            // same 256 pixel projection as the carried player.
            local.xy *= 256.0 / (256.0 - local.z);
            local.z *= 0.125;
        } else if ((appearance & 0x20000000u) == 0u) {
            // The Star Coin spins about Y with its own environment map.
            vec3 normal = vec3(coord,position.w);
            normal.xz = rotation * normal.xz;
            uv = vec2(8.0) + normal.xy * vec2(8.0,-8.0);
            float diffuse = max(0.0,dot(normal,vec3(-260,310,310)/512.0));
            float light = min(1.0,16.0/31.0 + diffuse);
            color = vec4(vec3(floor(light*255.0+0.5)*(1.0/255.0)),1.0);
        }
    }
    if ((appearance & 0x10000000u) != 0u) {
        // The launcher top moves as one piece. The mushroom has
        // opposing edge weights and a stationary stem.
        local.y += position.w * scaleY;
        vertical = 1.0;
    }
    if ((appearance & 0x02000000u) != 0u) local.xy = local.yx;
    vec2 p = anchor.xy + local.xy * vec2(horizontal,-vertical);
    gl_Position = vec4(p / vec2(128,96) - 1.0, anchor.w - local.z/128.0, 1);
    // Indexed 16- and 256-colour materials can share a mesh across
    // palettes. Compressed textures such as the eyes keep their own.
    uint format=(params.x>>26)&7u;
    if (format==3u || format==4u) material.y += appearance & 0x01ffffffu;
}
