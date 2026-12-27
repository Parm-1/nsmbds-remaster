#version 450
// One instanced strip per native tile row. Read the compositor's mask
// directly from the upload ring. Empty rows collapse to zero width.
layout(location=0) in uint mask;
void main() {
    int first = max(0, findLSB(mask));
    int end = 1 + findMSB(mask);
    int x = (gl_VertexIndex & 1) == 0 ? first : end;
    int y = gl_InstanceIndex + (gl_VertexIndex >> 1);
    gl_Position = vec4(vec2(x, y) / vec2(16, 12) - 1.0, 1.0, 1.0);
}
