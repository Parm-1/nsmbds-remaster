#pragma once

// The compositor lights the scene before adding HUD ink. The two output
// functions then process the finished LCD in display-encoded RGB. Keep
// these functions local to one fragment to avoid halos around moving art.
inline constexpr char displayColorShader[] = R"GLSL(
// Outdoor light for premultiplied foreground coverage. Warm diffuse
// highlights and cool sky fill share a single curve across materials.
// Keep the alpha intact, including taps at subpixel silhouettes.
vec4 daylightInk(vec4 ink,float strength){
 if(ink.a<=0.) return ink;
 vec3 c=clamp(ink.rgb/ink.a,0.,1.);
 float luma=dot(c,vec3(.2126,.7152,.0722));
 float shade=1.-smoothstep(.11,.78,luma);
 vec3 fill=mix(vec3(.12,.085,.045),vec3(.072,.104,.145),shade);
 // Preserve local color through the midtones, soften near-black
 // terminators, and carry a warm key into the red and gold paint.
 fill*=1.-.36*smoothstep(.12,.55,c.r-max(c.g,c.b));
 vec3 lit=c+(1.-c)*fill*(.36+.64*shade);
 lit+=vec3(.32,.22,.14)*c*(1.-c);
 return vec4(mix(ink.rgb,lit*ink.a,strength),ink.a);
}

// Carry the masonry's violet skylight into bright bone and cloth.
// The same blurred lamp field lights the wall and the underside of
// the geometry above a flame. Fade taps that would leave the LCD.
vec4 towerInk(vec4 ink,vec2 pos){
 vec3 c=clamp(ink.rgb/ink.a,0.,1.);
 float y=dot(c,vec3(.2126,.7152,.0722));
 vec3 cool=c*vec3(.82,.84,.95)+vec3(.064,.065,.11)*(1.-c);
 float lamp=textureLod(torchField,pos,0.).r;
 for(int i=1;i<=3;i++){
   vec2 tap=pos+vec2(0.,float(i)/16.);
   lamp+=textureLod(torchField,tap,0.).r*(1.-smoothstep(.94,1.,tap.y))*(1.-.2*float(i));
 }
 float warm=smoothstep(0.,.48,lamp)*(glowLight ? 1. : .83);
 vec3 bounced=cool+vec3(.25,.091,-.055)*warm*(.58+.42*y);
 return vec4(clamp(bounced,0.,1.)*ink.a,ink.a);
}

// Grade the resolved fragment only. Neighbouring sceneArt taps would
// project silhouettes of blocks and sprites onto flat sky and cave walls.
vec3 lightScene(vec3 rgb){
 vec2 pos=gl_FragCoord.xy-lcdRect.xy;
 vec2 st=vec2(pos.x,lcdRect.w-pos.y)/lcdRect.zw;
 vec2 px=1./vec2(256.,192.);
 // CourseCounters can bake either strip directly into the painted
 // layer. Feather outside the strip.
 vec2 point=st/px;
 float strength=remaster;
 if(counterStrips!=0 && point.y<30.){
   float dx=256.;
   if((counterStrips&1)!=0) dx=abs(point.x-36.5)-21.5;
   if((counterStrips&2)!=0) dx=min(dx,abs(point.x-223.)-19.);
   float dist=length(max(vec2(dx,point.y-16.),vec2(0.)));
   strength*=smoothstep(.5,14.,dist);
 }
 vec3 c=clamp(rgb,0.,1.);
 const vec3 weights=vec3(.2126,.7152,.0722);
 float y=dot(c,weights);
 vec3 response=4.*c*(1.-c);
 // Keep the broad chroma response of a uniformly lit surface.
 // Only a gentle midtone curve softens the darkest paint.
 vec3 bounce=(c-y)*.052;
 float lift=.012*(1.-smoothstep(.09,.42,y));
 // The bonus room shares the cave filter but keeps its brick and pipe grade.
 vec3 key=(ashBackdrop==0 || ashBackdrop==4) ? vec3(.029,.009,-.022) : vec3(-.009,.003,.018);
 vec3 tint=mix(vec3(-.015,.001,.026),key,smoothstep(.1,.74,y));
 vec3 lit=c+response*(lift+bounce+tint);
 // A soft shoulder on the brightest saturated paint keeps the common
 // light visible even on colors with one channel already at its limit.
 float chroma=max(max(c.r,c.g),c.b)-min(min(c.r,c.g),c.b);
 lit=mix(lit,vec3(y),.065*smoothstep(.52,1.,chroma)*smoothstep(.30,.83,y));
 if(modernSDR==2){
   // The art already carries the room palette. Keep the light's luma
   // response stronger than its color cast. Limit the shared offset by
   // the darkest and brightest channels so it cannot clip a hue.
   vec3 delta=lit-c;
   vec3 tinted=c+.30*delta;
   float offset=.45*dot(delta,weights);
   float low=min(tinted.r,min(tinted.g,tinted.b));
   float high=max(tinted.r,max(tinted.g,tinted.b));
   lit=tinted+clamp(offset,-low,1.-high);
 }
 return mix(rgb,clamp(lit,0.,1.),strength);
}

// A stationary phosphor grille in physical output pixels. The beam
// follows the native row pitch. Fade out below adequate sampling density.
vec3 softCrtResponse(vec3 base){
 vec2 pixel=gl_FragCoord.xy-lcdRect.xy;
 float pitch=lcdRect.w/192.;
 float amount=smoothstep(2.5,7.,pitch);
 float beam=.5-.5*cos(6.2831853*pixel.y/pitch);
 vec3 grille=cos(2.0943951*(floor(pixel.x)-vec3(0.,1.,2.)));
 vec3 v=clamp(base,0.,1.);
 float light=dot(v,vec3(.2126,.7152,.0722));
 vec3 gain=vec3((beam-.56)*(.125-.055*light))+.027*grille;
 vec3 modulation=amount*v*gain*(1.-smoothstep(.84,1.,v)*.72);
 if(modernSDR==2){
   // Roll off bright beam peaks once they consume half the remaining
   // range. The excess approaches another quarter of that range.
   // Dark scanlines and midtones keep their original modulation.
   vec3 room=1.-v;
   vec3 excess=max(modulation-.5*room,vec3(0.));
   modulation-=excess*excess/max(excess+.25*room,vec3(1e-7));
 }
 return v+modulation;
}

// Display-encoded SDR. Use a single gain for the three channels so
// the DS hues survive the contrast adjustment. Leave room above 251
// for higher precision Wii highlights and preserve both endpoints.
vec3 gradeSdr(vec3 base){
 vec3 v=clamp(base,0.,1.);
 if(modernSDR==2){
   float peak=max(v.r,max(v.g,v.b));
   v*=1.+.16*(peak-.36)*(1.-peak);
 } else {
   v=min(v*(255./251.),vec3(1.));
   v+=.075*v*(1.-v)*(2.*v-1.);
 }
 float noise=fract(52.9829189*fract(dot(gl_FragCoord.xy,vec2(.06711056,.00583715))));
 return clamp(v+(noise-.5)/255.,0.,1.);
}
)GLSL";
