#pragma once
#include "runtime/reescrita/px21_enderecos.h"
#include "runtime/reescrita/px21_confere_codigo.h"
#include "ps2_runtime_macros.h"
#include <array>
#include <cstdio>
#include <cstring>

// BEN10-IOP-HEAP-V7: the paired allocator at 1C9AD8 already uses the host
// IOP heap. The exact SDK free routine must reach the same allocator even
// when its unused legacy RPC initialization flag at 2292FC remains negative.
// Keep the generated table and SDK state untouched; select only this code.
namespace ben10_iop_heap_bridge {
inline bool matches(const uint8_t *ram) {
    return px21::codigoConfere<px21end::E_1C9B48, 30u, 0x689eb4b418eb44b5ull>(ram); // V80zs: pela soma
}
inline void freeIopHeap(uint8_t *,R5900Context *ctx,PS2Runtime *runtime) {
    const uint32_t address=GPR_U32(ctx,4);
    const int32_t result=runtime && runtime->freeIopMemory(address)?0:-1;
    SET_GPR_S32(ctx,2,result);
    ctx->pc=GPR_U32(ctx,31);
    
}
inline PS2Runtime::RecompiledFunction lookup(uint32_t pc,const uint8_t *ram) {
    return pc==px21end::E_1C9B48 && matches(ram)?freeIopHeap:nullptr;
}
}
