#pragma once

#include "runtime/reescrita/px21_chaves.h" // V81v
#include "geometry/VectorMath.h"
#include <cstdlib>
#include <cstring>

namespace b10or::geometry::algorithms {
inline bool tailConditionsEnabledV41() noexcept {
    return true;
}

// These selected MAC classifications have no in-loop consumer. The numeric
// result still uses the same SSE2 arithmetic, exceptional-lane normalization,
// rounding and non-fused product as V40. Compute the exit condition only on
// the last item. Conditions used by a vertex or next iteration never use this
// helper. The same binary can retain V40 behavior with the environment switch.
template<math::Arithmetic Kind,unsigned Mask>
inline math::ArithmeticResult calculateExitConditionsV41(
        math::Vector left,math::Vector right,math::Vector acc,bool publish) noexcept {
    if(publish)return math::calculate<Kind,Mask,true>(left,right,acc);
    return math::calculate<Kind,Mask,false>(left,right,acc);
}
} // namespace b10or::geometry::algorithms
