#version 450
#ifdef SPANS
// Each of the 24 tile rows supplies four independent eight-tile spans.
// Binding 1 starts at the camera in the native upload. The DS polygon
// path uses the same descriptor for a different pass.
layout(std430, binding=1) readonly buffer Coverage {
    uvec4 camera;
    uint rows[24];
};
#elif defined(RECTANGLES)
layout(location=0) in uint bounds;
#else
// One full word per instance, supplied as a vertex attribute.
layout(location=0) in uint mask;
#endif
void main() {
#ifdef RECTANGLES
    // Lower and upper tile coordinates are packed as x0,y0,x1,y1.
    uint x = (bounds >> ((gl_VertexIndex & 1) * 16)) & 255u;
    uint y = (bounds >> (8 + (gl_VertexIndex >> 1) * 16)) & 255u;
#else
#ifdef SPANS
    int row = gl_InstanceIndex >> 2;
    int column = (gl_InstanceIndex & 3) * 8;
    uint mask = (rows[row] >> column) & 255u;
#else
    int row = gl_InstanceIndex;
    const int column = 0;
#endif
    // An empty span produces four vertices on the same vertical line.
    int first = max(0, findLSB(mask));
    int end = 1 + findMSB(mask);
    int x = column + ((gl_VertexIndex & 1) == 0 ? first : end);
    int y = row + (gl_VertexIndex >> 1);
#endif
    gl_Position = vec4(vec2(x, y) / vec2(16, 12) - 1.0, 1.0, 1.0);
}
