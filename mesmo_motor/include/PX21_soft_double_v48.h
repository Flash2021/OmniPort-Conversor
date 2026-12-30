#pragma once

// PX21 V48: ABI de double por software do EE (gcc -msingle-float da newlib).
// As funcoes double do jogo (tan, sqrt, log, floor, ceil, fabs) recebem os 64
// bits IEEE do argumento em $a0 e devolvem os 64 bits do resultado em $v0; os
// chamadores convertem float->double em 0x1a5bb8/0x1a5070 e double->float em
// 0x1a58c8/0x1a5760. Os stubs genericos ps2_stubs::tan/... liam $f12 e
// escreviam $f0 (ABI de float): $v0 voltava intacto e o jogo recebia o proprio
// argumento (tan(x)=x, floor(x)=x, sqrt(x)=x...). Aqui o calculo e feito em
// double do host com arredondamento ao mais proximo, o mesmo do double por
// software do jogo; floor/ceil/sqrt sao exatos (IEEE), tan/log podem diferir da
// fdlibm da newlib no ultimo bit do double, abaixo do que sobrevive ao float.
#include "ps2_runtime_macros.h"
#include "ps2_runtime.h"
#include <bit>
#include <cfenv>
#include <cstdint>

namespace px21SoftDoubleV48 {
template<typename Function>
inline void call(R5900Context* ctx,Function function) noexcept {
    const double argument=std::bit_cast<double>(static_cast<std::uint64_t>(GPR_U64(ctx,4)));
    const int previous=std::fegetround();
    const bool restore=previous!=FE_TONEAREST && std::fesetround(FE_TONEAREST)==0;
    const double result=function(argument);
    if(restore)std::fesetround(previous);
    SET_GPR_U64(ctx,2,std::bit_cast<std::uint64_t>(result));
    ctx->pc=getRegU32(ctx,31);
}
} // namespace px21SoftDoubleV48
