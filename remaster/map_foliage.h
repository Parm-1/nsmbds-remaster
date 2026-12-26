#pragma once

// The world map uses a bright green leaf palette distinct from the grass,
// water and route markers. Use a short reconstruction filter only around
// those leaves, with tighter weighting across contrasting colors.
inline constexpr char mapFoliageShader[] = R"GLSL(
float mapLeaf(vec3 c) {
 float saturated = smoothstep(.35,.5,c.g-c.r);
 float green = smoothstep(.24,.35,c.g);
 float blue = 1.-smoothstep(.10,.19,c.b);
 return saturated*green*blue*step(.015,c.r);
}
float mapLeafShadow(vec3 c) {
 return (1.-smoothstep(.54,.76,c.g))*smoothstep(.02,.07,c.r);
}
vec3 mapFoliage(vec2 q, ivec2 p, vec3 base) {
 int radius=max(1,scale*2/3);
 vec3 center=readAt(p);
 vec3 left=readAt(p-ivec2(radius,0));
 vec3 right=readAt(p+ivec2(radius,0));
 vec3 down=readAt(p-ivec2(0,radius));
 vec3 up=readAt(p+ivec2(0,radius));
 float leaves=mapLeaf(left)+mapLeaf(right)+mapLeaf(down)+mapLeaf(up);
 float amount=mapLeaf(center)*smoothstep(.75,2.3,leaves);
 if(amount<.01) return base;
 // A shrub contains dark greens next to its highlights. Look for a
 // pocket of shadow in the diagonal neighborhood to avoid tile borders.
 int reach=2*scale;
 vec3 nw=readAt(p+ivec2(-reach,reach));
 vec3 ne=readAt(p+ivec2(reach,reach));
 vec3 sw=readAt(p+ivec2(-reach,-reach));
 vec3 se=readAt(p+ivec2(reach,-reach));
 float shade=mapLeaf(nw)*mapLeafShadow(nw)+mapLeaf(ne)*mapLeafShadow(ne)+
             mapLeaf(sw)*mapLeafShadow(sw)+mapLeaf(se)*mapLeafShadow(se);
 amount*=smoothstep(.20,.80,shade);
 if(amount<.01) return base;
 // Round small edges without pulling in colors from outside the leaf.
 vec2 offset=fract(q)-.5;
 vec4 kernel=vec4(.5-offset.x,.5+offset.x,.5-offset.y,.5+offset.y);
 kernel *= 1.-smoothstep(vec4(.12),vec4(.36),
            vec4(diff(center,left),diff(center,right),diff(center,down),diff(center,up)));
 vec3 filtered=(center + kernel.x*left + kernel.y*right + kernel.z*down + kernel.w*up) /
               (1.+dot(kernel,vec4(1.)));
 return mix(base,filtered,amount);
}
)GLSL";
