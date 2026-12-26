#version 450
layout(std430, binding=0) readonly buffer OutputPixels { uint rgba[]; };
layout(push_constant) uniform Layout {
    vec2 offset;
    float texelsPerPixel;
    uint width;
    uint first;
    uint software;
} lcd;
layout(location=0) out vec4 color;

void main() {
    // Pixel-center nearest sampling, including the seam between native LCDs.
    uvec2 src=uvec2((gl_FragCoord.xy-lcd.offset)*lcd.texelsPerPixel);
    vec4 sampleColor=unpackUnorm4x8(rgba[lcd.first+src.y*lcd.width+src.x]);
    color=vec4(lcd.software!=0 ? sampleColor.bgr : sampleColor.rgb,1);
}
