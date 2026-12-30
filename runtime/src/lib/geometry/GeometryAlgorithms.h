#pragma once

#include "geometry/VectorMath.h"

namespace b10or::geometry::algorithms {

// A transformed position and the partial sum that a following transformation
// may reuse. Neither the interface nor this function executes VU instructions,
// maintains register files, publishes hardware flags, or advances a clock.
struct TransformResult {
    math::Vector position;
    math::Vector partial;
    std::array<std::uint32_t, 4> classifications{};
};

// Scalar dependencies of projection and normalization. Results are ordinary
// floats; their lifetime at a legacy input boundary belongs to the caller.
inline float divide(float numerator, float denominator) noexcept {
    numerator = math::normalize(numerator);
    denominator = math::normalize(denominator);
    if (denominator == 0.0f) {
        const auto maximum = std::numeric_limits<float>::max();
        return std::signbit(numerator) != std::signbit(denominator) ? -maximum : maximum;
    }
    return math::normalize(numerator / denominator);
}

inline float squareRootMagnitude(float value) noexcept {
    return std::sqrt(std::fabs(math::normalize(value)));
}

inline float scaleByInverseLength(float numerator, float squaredLength) noexcept {
    numerator = math::normalize(numerator);
    const float length = squareRootMagnitude(squaredLength);
    if (length == 0.0f) {
        const auto maximum = std::numeric_limits<float>::max();
        return std::signbit(numerator) ? -maximum : maximum;
    }
    return math::normalize(numerator / length);
}

// Keep the original x/y/z/w order and separate multiply/add rounding. Native
// fused FMA would change the input to clipping for vertices near a plane.
// ClassificationMask selects the four mathematical results actually observed
// by consumers; it is independent of the position's selected component mask.
template<unsigned Components, unsigned ClassificationMask>
inline TransformResult transform4x4(
    math::Vector columnX, math::Vector columnY,
    math::Vector columnZ, math::Vector columnW,
    math::Vector position, math::Vector partialBefore) noexcept {
    static_assert(Components < 16 && ClassificationMask < 16);
    const auto x = math::calculate<math::Arithmetic::Multiply, Components,
                                  bool(ClassificationMask & 1)>(
        columnX, math::broadcast<0>(position), partialBefore);
    const auto y = math::calculate<math::Arithmetic::MultiplyAdd, Components,
                                  bool(ClassificationMask & 2)>(
        columnY, math::broadcast<1>(position), x.value);
    const auto z = math::calculate<math::Arithmetic::MultiplyAdd, Components,
                                  bool(ClassificationMask & 4)>(
        columnZ, math::broadcast<2>(position), y.value);
    const auto w = math::calculate<math::Arithmetic::MultiplyAdd, Components,
                                  bool(ClassificationMask & 8)>(
        columnW, math::broadcast<3>(position), z.value);
    return {w.value, math::merge<Components>(partialBefore, z.value),
            {x.mac, y.mac, z.mac, w.mac}};
}

// A polygon's clipping classification is a value, not a hardware status
// register. These functions keep the six plane bits used by the original
// packet consumers; they do not discard geometry based on an epsilon.
struct ClipClassification {
    std::uint32_t history = 0;
    void append(math::Vector position, math::Vector reference) noexcept {
        history = ((history << 6u) | math::clipBits(position, reference)) & 0xffffffu;
    }
    bool any(std::uint32_t planes) const noexcept {
        return (history & planes) != 0;
    }
    bool all(std::uint32_t planes) const noexcept {
        return (history | planes) == 0xffffffu;
    }
};

} // namespace b10or::geometry::algorithms
