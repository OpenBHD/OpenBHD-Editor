#version 450
#ifdef OPENBHD_GL
#define INPUT(i)
uniform usampler2D atlas;
uint texelAt(int index) { return texelFetch(atlas, ivec2(index & 4095, index >> 12), 0).r; }
#else
#define INPUT(i) layout(location=i)
layout(std140,set=2,binding=0) readonly buffer Atlas { uvec4 texels[]; };
uint texelAt(int index) { return texels[index>>2][index&3]; }
#endif
INPUT(0) in vec3 uvDepth;
INPUT(1) flat in ivec2 material;
INPUT(2) flat in vec4 detail;
INPUT(3) flat in uvec4 patchColor;
INPUT(4) noperspective in vec3 bary;
INPUT(5) flat in vec4 heights;
layout(location=0) out uvec4 outputPixel;
#ifdef OPENBHD_GL
layout(std140) uniform Surface {
#else
layout(std140,set=3,binding=0) uniform Surface {
#endif
    int top, wire, selected, grid;
    int stepSize, spacing, atlasSize; float detailScale;
};
uint tint(uint a, uint b, float t) {
    uint k = uint(clamp(t,0.0,1.0)*256.0);
    return ((((a & 0xff00ffu)*(256u-k)+(b & 0xff00ffu)*k)>>8)&0xff00ffu) |
           ((((a & 0xff00u)*(256u-k)+(b & 0xff00u)*k)>>8)&0xff00u);
}
float wave(float x) {return 1.-2.*abs(fract(x)*2.-1.);}
uint filteredTap(int base, ivec2 pt, uint fallbackColor) {
    ivec2 wrapped = pt & 127;
    uint value = texelAt(base + wrapped.x + wrapped.y * 128);
    return value == 0u ? fallbackColor : value;
}
void main(){
    int tile = material.x;
    vec2 uv = uvDepth.xy;
    uint color = patchColor.x;
    if(tile == -2){
        color = tint(tint(color,patchColor.y,uv.x),tint(patchColor.z,patchColor.w,uv.x),uv.y);
        if(detailScale>0. && uvDepth.z<72.){
            vec2 world=detail.yz + uv*float(stepSize);
            ivec2 st=ivec2(floor(vec2(world.x,-world.y)*detailScale))&255;
            int offset=atlasSize*16384 - 65536 + st.y*256 + st.x;
            float relief=float(texelAt(offset))-128.;
            float gain=relief*clamp((72.-uvDepth.z)/40.,0.,1.);
            color=gain<0.?tint(color,0u,-gain*.004):tint(color,0xfff5dcu,gain*.0015);
        }
        float depth = mix(mix(heights.x,heights.y,uv.x),mix(heights.z,heights.w,uv.x),uv.y);
        if(depth>0){
            vec2 p=detail.yz + uv * float(stepSize);
            float warp=wave(.085*p.x-.161*p.y)+.6*wave(.44*p.x+.29*p.y);
            float a=wave(.133*p.x+.41*p.y);
            float b=wave(-.27*p.x+.69*p.y+a*.18);
            float n=wave(.38*p.x+1.56*p.y+b*.22+warp*.55)+.6*b+.4*a;
            float fade=clamp(1.3-uvDepth.z/100.,0.,1.);
            uint water=tint(0x569388u,0x184256u,depth/(depth+1.6));
            water=tint(water,0xbddeebu,.12+n*.055*fade+clamp((n-1.48)*.76,0.,.34)*fade);
            color=tint(color,water,.24+depth*1.25);
        }
        vec2 local = mod(detail.yz + uv * float(stepSize),float(spacing));
        if(grid != 0 && min(local.x,local.y) < .065 * stepSize)
            color = tint(color,0xe5f3ffu,0.5);
    } else if(tile>=0){
        if(tile>=atlasSize) discard;
        ivec2 p = ivec2(fract(uv)*128.0)&127;
        int index = tile*16384+p.y*128+p.x;
        color = texelAt(index);
        if(color==0u)discard;
        vec2 sampleAt = fract(uv) * 128.0 - 0.5;
        ivec2 corner = ivec2(floor(sampleAt));
        vec2 weight = fract(sampleAt);
        int base = tile * 16384;
        uint a = filteredTap(base, corner, color);
        uint b = filteredTap(base, corner + ivec2(1,0), color);
        uint c = filteredTap(base, corner + ivec2(0,1), color);
        uint d = filteredTap(base, corner + ivec2(1,1), color);
        color = tint(tint(a,b,weight.x), tint(c,d,weight.x), weight.y);
    }
    if(wire != 0 && min(bary.x,min(bary.y,bary.z)) < .033)
        color = 0x89eebau;
    else {
        if(tile!=-2)color=tint(0u,color,detail.x);
        if(material.y>=0 && material.y==selected)color=tint(color,0xffb542u,.3);
    }
    outputPixel=uvec4(color,uint(material.y),floatBitsToUint(uvDepth.z),1u);
}
