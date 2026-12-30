#pragma once
#include "runtime/reescrita/px21_enderecos.h"
#include <cstdint>
#include <cstddef>
#include <cstdio>
#include <cstdlib>
#include <cstring>

// Only the Bink asynchronous-read drain at this original callback loop.
// A pending read is completed by the existing file/SIF job. The native wait
// parks its caller so that job can run; it never clears a guest busy flag.
namespace b10or::movie::native {
inline constexpr uint32_t waitType=0x42333152u;
inline constexpr uint32_t pollPc=px21end::E_1A9120,callback=px21end::E_1B57D0;
inline bool enabled(){
    static const bool value=[] {
        const char*p=std::getenv("B10OR_NATIVE_MOVIE_WAIT_V31");
        return !p || std::strcmp(p,"0")!=0;
    }();
    return value;
}
inline uint32_t word(const uint8_t*ram,uint32_t at){
    uint32_t value=0;std::memcpy(&value,ram+at,4u);return value;
}
inline uint32_t target(const uint8_t*ram,const R5900Context&context){
    if(!enabled() || !ram || context.pc!=pollPc ||
       (getRegU32(&context,2)&0x1fffffffu)!=callback)return 0u;
    const uint32_t owner=getRegU32(&context,17)&0x1fffffffu;
    if(!owner || uint64_t(owner)+0xf0u+0xb0u>PS2_RAM_SIZE)return 0u;
    const uint32_t ring=owner+0xf0u;
    if((word(ram,owner+0x100u)&0x1fffffffu)!=callback)return 0u;
    if(word(ram,ring+0x20u) || !word(ram,ring+0x24u) || word(ram,px21end::E_271B68))return 0u;
    return ring;
}
inline unsigned ready(const uint8_t*ram,uint64_t ring){
    if(!ram || ring==0u || ring+0xb0u>PS2_RAM_SIZE)return 4u;
    if(word(ram,px21end::E_271B68))return 3u;
    if(word(ram,uint32_t(ring)+0x20u))return 2u;
    return word(ram,uint32_t(ring)+0x24u)?0u:1u;
}
inline void blocked(const uint8_t*ram,uint32_t ring,size_t depth,size_t pending){
}
inline void observe(const uint8_t*ram,const R5900Context&context,size_t depth,size_t pending){
    if(!enabled() || !ram || context.pc!=pollPc)return;
    static uint64_t hits=0;
    if(++hits>16u && (hits&255u)!=0u)return;
    const uint32_t owner=getRegU32(&context,17)&0x1fffffffu;
    if(!owner || uint64_t(owner)+0xf0u+0xb0u>PS2_RAM_SIZE)return;
    
}
inline void completed(uint64_t ring,unsigned reason){
}
} // namespace b10or::movie::native
