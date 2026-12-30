#pragma once
static constexpr const char *px21PresentComputeV12=R"PX21GLSL(
#version 430 core
layout(local_size_x=8,local_size_y=8) in;
layout(std430,binding=0) readonly buffer LocalMemory { uint memoryWords[]; };
layout(std430,binding=1) readonly buffer AddressLookup { uint lookup[]; };
layout(std430,binding=5) readonly buffer Plan { uint plan[]; };
layout(std430,binding=6) buffer Stats { uint stats[]; };
layout(rgba8,binding=0) writeonly uniform image2D outputImage;
uniform uint scanPass;
shared uint groupNonBlack[6];
uint s(uint n,uint field) {return plan[16u+n*8u+field];}
uvec4 source(uint n,uvec2 xy,bool preserveAlpha) {
    if(s(n,7u)==0u || xy.x>=s(n,3u) || xy.y>=s(n,4u)) return uvec4(0);
    uint psm=s(n,2u),meta=psm*6u,w=lookup[meta+1u],h=lookup[meta+2u];
    uvec2 at=xy+uvec2(s(n,5u),s(n,6u));
    uint page=(at.y/h)*((s(n,1u)*64u)/w)+(at.x/w);
    uint bits=(s(n,0u)*2048u+page*65536u+lookup[lookup[meta]+(at.y%h)*w+at.x%w])&33554431u;
    uint raw=memoryWords[bits>>5u]>>(bits&31u);
    if(psm==2u || psm==10u) {
        uvec3 c=uvec3(raw&31u,(raw>>5u)&31u,(raw>>10u)&31u);
        return uvec4((c<<3u)|(c>>2u),preserveAlpha?((raw>>15u)&1u)*128u:255u);
    }
    return uvec4(raw&255u,(raw>>8u)&255u,(raw>>16u)&255u,preserveAlpha && psm==0u?raw>>24u:255u);
}
uint selected(uint first) {
    if((s(first,7u)&2u)!=0u && stats[first]==0u)
        for(uint n=first+1u;n<first+3u;++n)
            if(s(n,7u)!=0u && stats[n]!=0u) return n;
    return first;
}
void main() {
    uvec2 xy=gl_GlobalInvocationID.xy;
    if(scanPass!=0u) {
        if(gl_LocalInvocationIndex<6u) groupNonBlack[gl_LocalInvocationIndex]=0u;
        barrier();
        for(uint n=0u;n<6u;++n)
            if(s(n,7u)!=0u && (s((n/3u)*3u,7u)&2u)!=0u) {
                uvec4 c=source(n,xy,false);
                if((c.r|c.g|c.b)!=0u) atomicOr(groupNonBlack[n],1u);
            }
        barrier();
        if(gl_LocalInvocationIndex<6u && groupNonBlack[gl_LocalInvocationIndex]!=0u)
            atomicOr(stats[gl_LocalInvocationIndex],1u);
        return;
    }
    uint a=selected(0u),b=selected(3u);
    if(all(equal(xy,uvec2(0)))) {stats[6]=a;stats[7]=b;}
    if(xy.x>=640u || xy.y>=512u) return;
    if(xy.x>=plan[0] || xy.y>=plan[1]) {imageStore(outputImage,ivec2(xy),vec4(0));return;}
    uvec2 at=xy;
    if(plan[5]!=0u) at.y=min(((xy.y>>1u)<<1u)+plan[6],plan[1]-1u);
    uvec4 c;
    if(plan[2]==0u) c=source(a,at,false);
    else {
        uint pmode=plan[3];
        c=uvec4(plan[4]&255u,(plan[4]>>8u)&255u,(plan[4]>>16u)&255u,(pmode>>8u)&255u);
        if((pmode&128u)==0u && at.x<s(3u,3u) && at.y<s(3u,4u)) c=source(b,at,true);
        if(at.x<s(0u,3u) && at.y<s(0u,4u)) {
            uvec4 top=source(a,at,true);
            uint factor=(pmode&32u)!=0u?(pmode>>8u)&255u:min(255u,top.a*2u);
            // CPU reference uses signed division with truncation toward zero.
            c.rgb=uvec3(ivec3(c.rgb)+(ivec3(top.rgb)-ivec3(c.rgb))*int(factor)/255);
            if((pmode&64u)==0u) c.a=top.a;
        }
    }
    c.a=255u;imageStore(outputImage,ivec2(xy),vec4(c)/255.0);
}
)PX21GLSL";
