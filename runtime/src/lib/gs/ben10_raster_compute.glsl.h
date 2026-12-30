#pragma once

static constexpr const char *ben10RasterComputeSource = R"BEN10GLSL(
#version 430 core
layout(local_size_x=8, local_size_y=8) in;
layout(std430,binding=0) coherent buffer LocalMemory { uint memoryWords[]; };
layout(std430,binding=1) readonly buffer AddressLookup { uint lookup[]; };
layout(std430,binding=2) readonly buffer Commands { uint commands[]; };
layout(std430,binding=3) readonly buffer TileCommands { uint tileCommands[]; };
layout(std430,binding=4) readonly buffer NativePalettesV13 { uint nativePaletteWordsV13[]; }; // Consulta versoes de paleta residentes sem copiar sua memoria em cada record.
uniform uint commandBaseInput;
uniform uint recordStrideV13; // Conserva o passo real dos records com ou sem a paleta duplicada.
uniform uint tileMode;
uniform uint tilesX;
uniform uint tileOriginV44;
uniform uint orderedTilesV54; // PX21 V54: 1 = leitura atomica do destino/Z e barreira entre camadas do tile.
uint commandBase;
uint d(uint i) { return commands[commandBase+i]; }
float f(uint i) { return uintBitsToFloat(d(i)); }
uint paletteWordV13(uint index) { return d(127u)==0u?d(128u+index):nativePaletteWordsV13[(d(127u)-1u)*512u+index]; } // Mantem o caminho anterior e seleciona a versao latched exata no caminho nativo.
bool flag(uint mask) { return (d(1u)&mask)!=0u; }
uint bitsAt(uint psm, uint base, uint bw, uvec2 xy) {
    uint meta=psm*6u, w=lookup[meta+1u], h=lookup[meta+2u];
    uint page=(xy.y/h)*((bw*64u)/w)+(xy.x/w);
    return (base*2048u+page*65536u+lookup[lookup[meta]+(xy.y%h)*w+xy.x%w])&33554431u;
}
uint readPixel(uint psm, uint base, uint bw, ivec2 xy) {
    uint bits=bitsAt(psm,base,bw,uvec2(xy));
    uint n=lookup[psm*6u+4u];
    uint mask=n==32u ? 0xffffffffu : (1u<<n)-1u;
    return (memoryWords[bits>>5u]>>(bits&31u))&mask;
}
// PX21 V54: no modo tile o mesmo invocador le e escreve o mesmo endereco em
// varias camadas seguidas; a leitura atomica devolve sempre o valor mais
// recente (a escrita ja e atomicCompSwap), como no modo serial.
uint readPixelLatest(uint psm, uint base, uint bw, ivec2 xy) {
    if(orderedTilesV54==0u) return readPixel(psm,base,bw,xy);
    uint bits=bitsAt(psm,base,bw,uvec2(xy));
    uint n=lookup[psm*6u+4u];
    uint mask=n==32u ? 0xffffffffu : (1u<<n)-1u;
    return (atomicAdd(memoryWords[bits>>5u],0u)>>(bits&31u))&mask;
}
void writePixel(uint psm, uint base, uint bw, ivec2 xy, uint value) {
    uint bits=bitsAt(psm,base,bw,uvec2(xy));
    uint n=lookup[psm*6u+4u];
    uint mask=n==32u ? 0xffffffffu : ((1u<<n)-1u)<<(bits&31u);
    uint shifted=value<<(bits&31u), at=bits>>5u;
    // RGBA16 neighbors share a 32-bit SSBO word. CAS preserves both pixels.
    uint old=atomicAdd(memoryWords[at],0u);
    for (;;) {
        uint actual=atomicCompSwap(memoryWords[at],old,(old&~mask)|(shifted&mask));
        if(actual==old) break;
        old=actual;
    }
}
uvec4 channels(uint c) { return uvec4(c&255u,(c>>8u)&255u,(c>>16u)&255u,c>>24u); }
uint packColor(uvec4 c) { return c.r|(c.g<<8u)|(c.b<<16u)|(c.a<<24u); }
uvec4 from16(uint c) { return uvec4((c&31u)<<3u,((c>>5u)&31u)<<3u,((c>>10u)&31u)<<3u,((c>>15u)&1u)<<7u); }
uint to16(uvec4 c) { return (c.r>>3u)|((c.g>>3u)<<5u)|((c.b>>3u)<<10u)|((c.a>>7u)<<15u); }
uvec4 texa(uvec4 c, uint psm) {
    bool zero=(c.r|c.g|c.b)==0u;
    if(psm==1u) c.a=(d(26u)!=0u && zero) ? 0u : d(24u);
    if(psm==2u || psm==10u) c.a=(c.a&128u)!=0u ? d(25u) : ((d(26u)!=0u && zero) ? 0u : d(24u));
    return c;
}
int wrapped(int x,int size,uint mode,uint lo,uint hi) {
    if(mode==0u) return int(uint(x)&uint(size-1));
    if(mode==1u) return clamp(x,0,size-1);
    if(mode==2u) return min(max(x,int(lo)),int(hi));
    return int((uint(x)&lo)|hi);
}
uvec4 pointSample(ivec2 xy) {
    xy.x=wrapped(xy.x,int(d(22u)),d(27u),d(29u),d(30u));
    xy.y=wrapped(xy.y,int(d(23u)),d(28u),d(31u),d(32u));
    uint psm=d(16u), raw=readPixel(psm,d(14u),d(15u),xy);
    if(psm==0u || psm==1u || psm==48u || psm==49u) return texa(channels(raw),psm);
    if(psm==2u || psm==10u || psm==50u || psm==58u) return texa(from16(raw),psm);
    bool four=psm==20u || psm==36u || psm==44u;
    bool sixteen=d(17u)==2u || d(17u)==10u;
    uint source=four ? raw&15u : raw;
    uint base=(d(19u)&(sixteen?31u:15u))<<4u;
    uint index=(base+source)&(sixteen?511u:255u);
    if(!sixteen && d(18u)==0u && !four) index=min((source&240u)+base,240u)+(source&15u);
    raw=paletteWordV13(index); // Le a metade baixa da mesma paleta latched usada na emissao do desenho.
    if(sixteen) return texa(from16(raw),d(17u));
    raw|=paletteWordV13(index+256u)<<16u; // Reconstroi a metade alta das paletas de 32 bits sem leitura pelo host.
    return texa(channels(raw),d(17u));
}
uvec4 sampleTexture(vec2 uv) {
    if(!flag(64u)) return pointSample(ivec2(uv));
    precise vec2 center=uv-vec2(0.5);
    ivec2 lo=ivec2(floor(center));
    precise vec2 factor=center-vec2(lo);
    vec4 c00=vec4(pointSample(lo)),c10=vec4(pointSample(lo+ivec2(1,0)));
    vec4 c01=vec4(pointSample(lo+ivec2(0,1))),c11=vec4(pointSample(lo+ivec2(1,1)));
    precise vec4 top=c00+(c10-c00)*factor.x;
    precise vec4 bottom=c01+(c11-c01)*factor.x;
    precise vec4 color=top+(bottom-top)*factor.y;
    return uvec4(clamp(floor(color+vec4(0.5)),vec4(0),vec4(255)));
}
uvec4 combine(uvec4 vertex,uvec4 textureColor) {
    uvec4 c=textureColor;
    c.a=d(20u)!=0u ? textureColor.a : vertex.a;
    if(d(21u)==0u) { c.rgb=min((textureColor.rgb*vertex.rgb)>>7u,uvec3(255)); c.a=d(20u)!=0u ? min((textureColor.a*vertex.a)>>7u,255u) : vertex.a; }
    if(d(21u)==2u || d(21u)==3u) { c.rgb=min(((textureColor.rgb*vertex.rgb)>>7u)+uvec3(vertex.a),uvec3(255)); if(d(21u)==2u && d(20u)!=0u) c.a=min(textureColor.a+vertex.a,255u); }
    return c;
}
bool alphaPass(uint alpha) {
    uint test=d(9u);
    if((test&1u)==0u) return true;
    uint op=(test>>1u)&7u, ref=(test>>4u)&255u;
    if(op==0u) return false; if(op==1u) return true;
    if(op==2u) return alpha<ref; if(op==3u) return alpha<=ref;
    if(op==4u) return alpha==ref; if(op==5u) return alpha>=ref;
    if(op==6u) return alpha>ref; return alpha!=ref;
}
int rgbPick(uint select,int source,int destination) { return select==0u?source:(select==1u?destination:0); }
void shade(ivec2 xy,uint z,uvec4 color,uint fog) {
    uint fpsm=d(4u),test=d(9u);
    if(flag(4u)) color.rgb=((uvec3(fog)*color.rgb)>>8u)+((uvec3(255u-fog)*channels(d(13u)).rgb)>>8u);
    bool writeRgb=true,writeAlpha=true,writeDepth=true;
    if(!alphaPass(color.a)) {
        uint fail=(test>>12u)&3u;
        if(fail==0u) return;
        if(fail==1u || fail==3u) { writeDepth=false; if(fail==3u && fpsm==0u) writeAlpha=false; }
        if(fail==2u) { writeRgb=false; writeAlpha=false; }
    }
    uint raw=readPixelLatest(fpsm,d(2u),d(3u),xy);
    bool sixteen=fpsm==2u || fpsm==10u;
    uvec4 destination=sixteen ? from16(raw) : channels(raw);
    if(fpsm==1u) destination.a=128u;
    if((test&16384u)!=0u && fpsm!=1u) {
        uint bit=sixteen ? (raw>>15u)&1u : raw>>31u;
        if(bit!=((test>>15u)&1u)) return;
    }
    bool zEnabled=(test&65536u)!=0u; // Respeita a habilitacao original do teste de profundidade.
    if((test&16384u)!=0u && fpsm==1u) return; // DATE descarta framebuffer RGB24, conforme a referencia de hardware.
    uint zop=zEnabled ? (test>>17u)&3u : 1u; // Ignora o comparador quando ZTE esta desativado.
    if(zop==0u) return;
    if(zop>=2u) {
        uint oldZ=readPixelLatest(d(7u),d(6u),d(3u),xy);
        if(zop==2u ? z<oldZ : z<=oldZ) return;
    }
    if(writeRgb || writeAlpha) {
        if(flag(8u) && !(flag(32u) && (color.a&128u)==0u)) {
            uint ar=d(10u); int a=int(((ar>>4u)&3u)==0u ? color.a : (((ar>>4u)&3u)==1u ? destination.a : d(11u)));
            for(int i=0;i<3;i++) color[i]=uint(clamp(((rgbPick(ar&3u,int(color[i]),int(destination[i]))-rgbPick((ar>>2u)&3u,int(color[i]),int(destination[i])))*a>>7)+rgbPick((ar>>6u)&3u,int(color[i]),int(destination[i])),0,255));
        }
        if(writeAlpha && d(12u)!=0u && fpsm!=1u) color.a|=128u;
        uint value=packColor(color), dest=packColor(destination);
        value=(value&~d(5u))|(dest&d(5u));
        if(!writeAlpha && fpsm==0u) value=(value&16777215u)|(dest&4278190080u);
        if(sixteen) value=to16(channels(value));
        writePixel(fpsm,d(2u),d(3u),xy,value);
    }
    if(zEnabled && writeDepth && d(8u)==0u) writePixel(d(7u),d(6u),d(3u),xy,z); // Mantem o Z-buffer intacto quando ZTE esta desativado.
}
vec2 position(uint vertex) { uint at=48u+vertex*16u; return vec2(f(at),f(at+1u)); }
double depth(uint vertex) { uint at=48u+vertex*16u; return packDouble2x32(uvec2(d(at+2u),d(at+3u))); }
uvec4 vertexColor(uint vertex) { return channels(d(52u+vertex*16u)); }
float safeQ(float q) { return abs(q)>1e-8 ? q : 1.0; }
void drawAt(ivec2 xy) {
    if(xy.x<int(d(33u)) || xy.y<int(d(34u)) ||
       xy.x>=int(d(33u)+d(35u)) || xy.y>=int(d(34u)+d(36u))) return;
    if(d(0u)==7u) {
        uint value=d(41u), psm=d(4u), mask=d(5u);
        if(d(12u)!=0u && psm!=1u) value|=2147483648u;
        if(psm==2u || psm==10u) { value=to16(channels(value)); mask&=65535u; }
        uint old=readPixelLatest(psm,d(2u),d(3u),xy);
        writePixel(psm,d(2u),d(3u),xy,(value&~mask)|(old&mask));
        return;
    }
    uvec4 color; uint z,fog; vec2 uv=vec2(0);
    if(d(0u)==6u) {
        color=vertexColor(1u); z=uint(depth(1u)); fog=d(73u);
        if(flag(2u)) {
            vec2 low,high;
            if(flag(16u)) { uint a=d(56u),b=d(72u); low=vec2((a&65535u)>>4u,(a>>16u)>>4u); high=vec2((b&65535u)>>4u,(b>>16u)>>4u); }
            else { low=vec2(f(54u),f(55u))/safeQ(f(53u))*vec2(d(22u),d(23u)); high=vec2(f(70u),f(71u))/safeQ(f(69u))*vec2(d(22u),d(23u)); }
            precise vec2 factor=(vec2(xy-ivec2(int(d(37u)),int(d(38u))))+vec2(0.5))/vec2(d(39u),d(40u));
            precise vec2 interpolated=low+(high-low)*factor;
            uv=interpolated;
            if(flag(16u)) uv=vec2(clamp(ivec2(interpolated*16.0+vec2(0.5)),ivec2(0),ivec2(65535)))/16.0;
            color=combine(color,sampleTexture(uv));
        }
    } else if(d(0u)==0u) { color=vertexColor(0u); z=uint(depth(0u)); fog=d(57u); }
    else {
        vec2 v0=position(0u),v1=position(1u),v2=position(2u),p=vec2(xy)+vec2(0.5);
        precise float denom=(v1.y-v2.y)*(v0.x-v2.x)+(v2.x-v1.x)*(v0.y-v2.y);
        if(abs(denom)<0.001) return;
        float winding=denom<0.0 ? -1.0 : 1.0, inverse=1.0/abs(denom);
        precise float w0=(((v1.y-v2.y)*(p.x-v2.x)+(v2.x-v1.x)*(p.y-v2.y))*winding)*inverse;
        precise float w1=(((v2.y-v0.y)*(p.x-v2.x)+(v0.x-v2.x)*(p.y-v2.y))*winding)*inverse;
        precise float w2=1.0-w0-w1;
        if(w0 < -1e-4 || w1 < -1e-4 || w2 < -1e-4) return;
        z=uint(depth(0u)*double(w0)+depth(1u)*double(w1)+depth(2u)*double(w2)+0.5);
        color=vertexColor(2u);
        if(flag(1u)) { precise vec4 c=vec4(vertexColor(0u))*w0+vec4(vertexColor(1u))*w1+vec4(vertexColor(2u))*w2; color=uvec4(clamp(c,vec4(0),vec4(255))); }
        precise float gf=float(d(57u))*w0+float(d(73u))*w1+float(d(89u))*w2;
        fog=uint(clamp(gf,0.0,255.0));
        if(flag(2u)) {
            if(flag(16u)) { uint a=d(56u),b=d(72u),c=d(88u); precise vec2 fixedUv=vec2(a&65535u,a>>16u)*w0+vec2(b&65535u,b>>16u)*w1+vec2(c&65535u,c>>16u)*w2; uv=vec2(uvec2(fixedUv)&uvec2(65535u))/16.0; }
            else { precise float q=f(53u)*w0+f(69u)*w1+f(85u)*w2; precise vec2 st=vec2(f(54u),f(55u))*w0+vec2(f(70u),f(71u))*w1+vec2(f(86u),f(87u))*w2; uv=st*(1.0/safeQ(q))*vec2(d(22u),d(23u)); }
            color=combine(color,sampleTexture(uv));
        }
    }
    shade(xy,z,color,fog);
}
// BEN10-OPENGL-TILES-V2: one invocation owns each destination pixel and
// visits its primitives in original issue order. The host enables this only
// for disjoint render/depth/texture footprints with one address mapping.
void main() {
    if(tileMode==0u) {
        commandBase=commandBaseInput;
        drawAt(ivec2(gl_GlobalInvocationID.xy)+ivec2(int(d(33u)),int(d(34u))));
        return;
    }
    // The original table and primitive order are unchanged. Mode 2
    // omits only empty tile rows/columns before the first per-record bound.
    uvec2 origin=tileMode==2u?uvec2(tileOriginV44&65535u,tileOriginV44>>16u):uvec2(0u);
    uvec2 group=gl_WorkGroupID.xy+origin;
    uint tile=group.y*tilesX+group.x;
    ivec2 xy=ivec2(gl_GlobalInvocationID.xy+origin*8u);
    for(uint i=tileCommands[tile];i<tileCommands[tile+1u];++i) {
        commandBase=tileCommands[i]*recordStrideV13; // Preserva a selecao do mesmo comando no armazenamento compacto ou original.
        drawAt(xy);
        if(orderedTilesV54!=0u) memoryBarrierBuffer(); // PX21 V54: a proxima camada ve esta escrita.
    }
}
)BEN10GLSL";
