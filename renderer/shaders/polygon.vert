#version 450
// Same std430 layout as g3::trace::Polygon. The DS geometry engine has
// already clipped and ordered vertices. Recover W for perspective correction.
struct Point { int x, y, z, w; uint st, rgb; };
struct Polygon { uint attr, texture, palette, count; Point points[10]; };
layout(std430, binding=1) readonly buffer Polygons { Polygon polys[]; };
layout(location=0) out vec2 uv;
layout(location=1) out vec4 color;
layout(location=2) flat out uvec2 material;

void main() {
    uint id=(uint(gl_VertexIndex)>>4)&2047u;
    Point v=polys[id].points[min(gl_VertexIndex&15,9)];
    uint attr=polys[id].attr;
    float w=float(max(v.w,1))/4096.;
    precise float z=float(clamp(v.z,0,0xffffff))/16777215.;
    precise vec3 clip=vec3(float(v.x)/128.-1.,1.-float(v.y)/96.,z*2.-1.)*w;
    gl_Position=vec4(clip.x,-clip.y,(clip.z+w)*.5,w);
    uv=vec2(bitfieldExtract(int(v.st),0,16),bitfieldExtract(int(v.st),16,16))/16.;
    uint alpha=(((attr>>16)&31u)*255u+15u)/31u;
    // Match the normalized byte vertex attribute conversion.
    color=vec4(v.rgb&255u,(v.rgb>>8)&255u,(v.rgb>>16)&255u,alpha)*(1./255.);
    material=uvec2(polys[id].texture,(polys[id].palette&8191u)|((attr&48u)<<12));
}
