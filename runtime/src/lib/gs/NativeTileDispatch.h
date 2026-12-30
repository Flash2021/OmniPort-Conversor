#pragma once
// Host planning only; no OpenGL/Vulkan types or geometry approximation.
#include "runtime/reescrita/px21_chaves.h" // V81v
#include <cstdint>
#include <cstdlib>
#include <cstring>
namespace b10or::render {
inline bool tightTileDispatchEnabledV44() noexcept {
    return true;
}
struct TileDispatchV44 {
    std::uint32_t columns,rows,origin,mode;
    std::uint64_t denseGroups,issuedGroups;
};
inline TileDispatchV44 planTileDispatchV44(std::uint32_t columns,std::uint32_t rows,
        std::uint32_t left,std::uint32_t top,bool enabled) noexcept {
    const auto dense=std::uint64_t(columns)*rows;
    // The caller supplies minima of the unchanged per-record tile boxes.
    // Invalid metadata keeps the old dense route rather than dropping work.
    if(!enabled || left>=columns || top>=rows || left>65535u || top>65535u || (!left && !top))
        return {columns,rows,0u,1u,dense,dense};
    const auto width=columns-left,height=rows-top;
    return {width,height,left|(top<<16u),2u,dense,std::uint64_t(width)*height};
}
} // namespace b10or::render
